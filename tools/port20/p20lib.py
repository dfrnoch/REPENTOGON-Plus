"""Shared helpers for porting REPENTOGON's hand-written binary patches between game builds."""
import json, re
from pathlib import Path
import pefile
import capstone
from capstone import x86

ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT.parent  # the folder that holds the repo checkout
OLD_EXE = PORT / "isaac-ng-1.9.7.12-rgon.exe.unpacked.exe"
NEW_EXE = PORT / "isaac-ng-1.9.7.20.exe.unpacked.exe"


class Img:
    def __init__(self, path):
        pe = pefile.PE(str(path), fast_load=True)
        self.path = str(path)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        self.size = pe.OPTIONAL_HEADER.SizeOfImage
        mem = bytearray(self.size)
        hdr = pe.get_data(0, pe.OPTIONAL_HEADER.SizeOfHeaders)
        mem[0:len(hdr)] = hdr
        self.sections = []
        for s in pe.sections:
            d = s.get_data()
            vs = s.Misc_VirtualSize or len(d)
            d = d[:vs]
            mem[s.VirtualAddress:s.VirtualAddress + len(d)] = d
            self.sections.append((s.Name.rstrip(b"\0").decode(), s.VirtualAddress, vs, s.Characteristics))
        self.mem = bytes(mem)
        text = [s for s in self.sections if s[0] == ".text"][0]
        self.text = (text[1], text[1] + text[2])
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        self._funcs = None

    # address helpers ------------------------------------------------------
    def va(self, rva):
        return self.base + rva

    def rva(self, va):
        return va - self.base

    def in_image(self, v):
        v &= 0xFFFFFFFF
        return self.base <= v < self.base + self.size

    def disasm(self, rva, nbytes, max_insns=600):
        out = []
        for i in self.md.disasm(self.mem[rva:rva + nbytes + 16], self.va(rva)):
            if i.address - self.va(rva) >= nbytes:
                break
            out.append(i)
            if len(out) >= max_insns:
                break
        return out

    # functions (Ghidra export) -------------------------------------------
    def load_funcs(self, path):
        fs = []
        p = Path(path)
        if not p.is_file():
            return
        for line in p.read_text().splitlines():
            if line.strip():
                fs.append(json.loads(line))
        fs.sort(key=lambda f: f["entry"])
        self._funcs = fs
        self._entries = [f["entry"] for f in fs]

    def func_containing(self, va):
        if not self._funcs:
            return None
        import bisect
        best = None
        i = bisect.bisect_right(self._entries, va) - 1
        # walk back a little: bodies may be non-contiguous
        for j in range(i, max(-1, i - 60), -1):
            f = self._funcs[j]
            for lo, hi in f["ranges"]:
                if lo <= va <= hi:
                    return f
        return best


def parse_sig(sig):
    flags = set()
    out = []
    i = 0
    while i < len(sig):
        c = sig[i]
        if c == ".":
            flags.add("startFromLast"); i += 1; continue
        if c == "!":
            flags.add("noReturnSeek"); i += 1; continue
        if c in "()":
            flags.add("capture"); i += 1; continue
        pair = sig[i:i + 2]
        i += 2
        if len(pair) < 2:
            break
        out.append(int(pair, 16) if re.fullmatch(r"[0-9a-fA-F]{2}", pair) else None)
    return out, flags


def sig_to_text(sig):
    return "".join("??" if b is None else f"{b:02x}" for b in sig)


def sig_regex(sig):
    return re.compile(b"(?=" + b"".join(b"." if b is None else re.escape(bytes([b])) for b in sig) + b")", re.S)


def find(img, sig, limit=50, lo=0, hi=None):
    rx = sig_regex(sig)
    res = []
    for m in rx.finditer(img.mem, lo, hi if hi is not None else len(img.mem)):
        res.append(m.start())
        if len(res) >= limit:
            break
    return res


def _imm_is_target(ins):
    return ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_CALL)


def shape(img, ins):
    ops = []
    for op in ins.operands:
        if op.type == x86.X86_OP_IMM:
            v = op.imm & 0xFFFFFFFF
            ops.append("TGT" if _imm_is_target(ins) else ("ABS" if img.in_image(v) else "IMM"))
        elif op.type == x86.X86_OP_MEM:
            m = op.mem
            base = ins.reg_name(m.base) if m.base else ""
            idx = ins.reg_name(m.index) if m.index else ""
            seg = ins.reg_name(m.segment) + ":" if m.segment else ""
            ops.append(f"{op.size}[{seg}{base}+{idx}*{m.scale}]")
        elif op.type == x86.X86_OP_REG:
            ops.append(ins.reg_name(op.reg))
    mn = ins.mnemonic
    return mn + " " + ",".join(ops)


def values(img, ins):
    """(kind, value) for every disp/imm that is not a branch target or absolute address."""
    vals = []
    for op in ins.operands:
        if op.type == x86.X86_OP_IMM:
            v = op.imm & 0xFFFFFFFF
            vals.append(("imm", None if (_imm_is_target(ins) or img.in_image(v)) else op.imm))
        elif op.type == x86.X86_OP_MEM:
            d = op.mem.disp & 0xFFFFFFFF
            vals.append(("disp", None if img.in_image(d) else op.mem.disp))
    return vals


def compare(old, orva, new, nrva, nbytes):
    """Instruction-aligned comparison. Returns dict with shape divergence offset and value diffs."""
    a = old.disasm(orva, nbytes)
    b = new.disasm(nrva, nbytes)
    vd = []
    for k in range(min(len(a), len(b))):
        if shape(old, a[k]) != shape(new, b[k]):
            return {"shape_same": False, "div_off": a[k].address - old.va(orva), "ninsn": k,
                    "old": f"{a[k].mnemonic} {a[k].op_str}", "new": f"{b[k].mnemonic} {b[k].op_str}", "valdiffs": vd}
        va_, vb_ = values(old, a[k]), values(new, b[k])
        if va_ != vb_:
            vd.append({"off": a[k].address - old.va(orva), "old": f"{a[k].mnemonic} {a[k].op_str}",
                       "new": f"{b[k].mnemonic} {b[k].op_str}"})
    return {"shape_same": True, "ninsn": min(len(a), len(b)), "valdiffs": vd}


def relaxed_sig(img, rva, nbytes):
    sig = []
    for ins in img.disasm(rva, nbytes):
        b = list(ins.bytes)
        mask = [True] * ins.size
        try:
            if ins.disp_size:
                for k in range(ins.disp_offset, ins.disp_offset + ins.disp_size): mask[k] = False
            if ins.imm_size:
                for k in range(ins.imm_offset, ins.imm_offset + ins.imm_size): mask[k] = False
        except Exception:
            pass
        sig.extend(b[k] if mask[k] else None for k in range(ins.size))
        if len(sig) >= nbytes:
            break
    return sig


def derive_pattern(oldsig, new, c):
    """Old pattern's fixed positions filled with NEW's bytes at c (wildcards kept)."""
    return [None if b is None else new.mem[c + i] for i, b in enumerate(oldsig)]


def boundary_before(img, rva, before):
    """A start address <= rva-before (roughly) whose linear decode lands exactly on rva."""
    for back in range(before, before + 24):
        s = rva - back
        p = s
        for i in img.disasm(s, back + 1):
            p = i.address - img.base + i.size
            if i.address - img.base == rva:
                return s
            if i.address - img.base > rva:
                break
    for back in range(before, 0, -1):
        s = rva - back
        for i in img.disasm(s, back + 1):
            if i.address - img.base == rva:
                return s
            if i.address - img.base > rva:
                break
    return rva


def fmt_insns(img, rva, nbytes, site=None):
    """Disassemble [rva, rva+nbytes). Offsets are shown relative to `site` (default rva)."""
    site = rva if site is None else site
    lines = []
    for i in img.disasm(rva, nbytes):
        off = i.address - img.va(site)
        mark = ">>" if off == 0 else "  "
        lines.append(f"{mark}{i.address:08x} {off:+#06x}  {i.bytes.hex():<24} {i.mnemonic} {i.op_str}")
    return "\n".join(lines)
