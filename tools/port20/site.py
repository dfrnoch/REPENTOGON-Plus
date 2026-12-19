#!/usr/bin/env python3
"""Inspect one patch site in the old (1.9.7.12) and new (1.9.7.20) game builds.

  python site.py show  (--asm NAME | --pattern P | --va12 0x...) [--va20 0x...] [--before 0x20] [--len 0x60]
  python site.py find  PATTERN                 # matches of PATTERN in .12 and .20 (first match = what SigScan returns)
  python site.py locate (--asm NAME | --pattern P | --va12 0x...)   # fuzzy counterpart candidates in .20
  python site.py func  12|20 0xVA              # Ghidra function containing VA (+ zhl names at that entry)
  python site.py decomp 12|20 0xVA[,0xVA...]   # Ghidra decompilation of the containing function(s)
  python site.py dis   12|20 0xVA [len]        # plain disassembly

Patterns use libzhl SigScan syntax (hex, ?? wildcards, optional ( ) . !).
"""
import argparse, json, os, re, subprocess, sys, time, tempfile
from pathlib import Path
from p20lib import *

GHIDRA = Path(os.environ.get("GHIDRA_HEADLESS", "analyzeHeadless.bat"))  # Ghidra supportnalyzeHeadless.bat
GPROJ = PORT / "ghidra"
DECOMP_CACHE = PORT / "port-work" / "decomp"
_imgs = {}


def img(tag):
    if tag not in _imgs:
        _imgs[tag] = Img(OLD_EXE if tag == "12" else NEW_EXE)
        _imgs[tag].load_funcs(GPROJ / f"funcs{tag}.jsonl")
    return _imgs[tag]


def asm_pattern(name):
    for l in (ROOT / "libzhl/functions/ASM.zhl").read_text().splitlines():
        m = re.match(r'\s*asm\s+(\w+)\s+"([^"]+)"', l)
        if m and m.group(1) == name:
            return m.group(2)
    raise SystemExit(f"no asm def {name}")


def zhl_names(tag):
    p = PORT / ("zhl-1.9.7.12-rgon.json" if tag == "12" else "zhl-1.9.7.20.json")
    out = {}
    if p.is_file():
        for k, v in json.loads(p.read_text()).items():
            if v.get("va") is not None:
                # the json stores RAW FILE OFFSETS; .text raw 0x400 <-> rva 0x1000
                out.setdefault(v["va"] + 0x400C00, []).append(k)
    return out


def site_from(args):
    if args.asm:
        args.pattern = asm_pattern(args.asm)
    o = img("12")
    if args.pattern:
        sig, flags = parse_sig(args.pattern)
        m = find(o, sig)
        if not m:
            raise SystemExit("pattern has no match in .12")
        return m[0], sig
    return int(args.va12, 16) - o.base, None


def heuristic_entry(tag, va):
    """Nearest preceding 16-aligned address that follows int3 padding (MSVC function layout)."""
    i = img(tag)
    r = va - i.base
    p = r & ~0xF
    while p > i.text[0] and r - p < 0x20000:
        if i.mem[p - 1] == 0xCC and i.mem[p] != 0xCC:
            return i.va(p)
        p -= 0x10
    return None


def func_entry(tag, va):
    f = img(tag).func_containing(va)
    return (f["entry"], f["name"]) if f else (heuristic_entry(tag, va), "heuristic")


def func_desc(tag, va):
    names = zhl_names(tag)
    entry, name = func_entry(tag, va)
    if entry is None:
        return "(function unknown)"
    zn = names.get(entry, [])
    return f"{name} @ {entry:#x} (+{va - entry:#x}) {'zhl: ' + ', '.join(zn) if zn else ''}"


def cmd_show(args):
    o, n = img("12"), img("20")
    rva, sig = site_from(args)
    if sig:
        m12 = find(o, sig, limit=10); m20 = find(n, sig, limit=10)
        print(f"pattern: {args.pattern}  len={len(sig)}")
        print(f".12 matches ({len(m12)}): {[hex(o.va(x)) for x in m12]}")
        print(f".20 matches ({len(m20)}): {[hex(n.va(x)) for x in m20]}")
    if args.va20:
        nrva = int(args.va20, 16) - n.base
    elif sig and find(n, sig, limit=1):
        nrva = find(n, sig, limit=1)[0]
    else:
        from locate import Locator
        loc = Locator().locate(rva)
        print("locator candidates:", json.dumps(loc.get("cands"), indent=0))
        if not loc.get("cands"):
            nrva = None
        else:
            nrva = loc["cands"][0]["rva"]
    B, L = args.before, args.len
    print(f"\n=== .12 site {o.va(rva):#x}   {func_desc('12', o.va(rva))}")
    s0 = boundary_before(o, rva, B) if B else rva
    print(fmt_insns(o, s0, rva - s0 + L, site=rva))
    if nrva is not None:
        print(f"\n=== .20 site {n.va(nrva):#x}   {func_desc('20', n.va(nrva))}")
        s1 = boundary_before(n, nrva, B) if B else nrva
        print(fmt_insns(n, s1, nrva - s1 + L, site=nrva))
        c = compare(o, rva, n, nrva, L)
        print("\ncompare from site:", json.dumps(c, indent=0))


def cmd_find(args):
    o, n = img("12"), img("20")
    sig, flags = parse_sig(args.p)
    m12 = find(o, sig, limit=20); m20 = find(n, sig, limit=20)
    print(f".12: {len(m12)} {[hex(o.va(x)) for x in m12]}")
    print(f".20: {len(m20)} {[hex(n.va(x)) for x in m20]}")


def cmd_locate(args):
    from locate import Locator
    rva, sig = site_from(args)
    L = Locator()
    loc = L.locate(rva, args.before or 0x60, args.len or 0x60)
    for c in loc.get("cands", []):
        if sig:
            d = derive_pattern(sig, L.new, c["rva"])
            dm = find(L.new, d, limit=5)
            c["derived"] = sig_to_text(d); c["derived_n"] = len(dm); c["derived_first_ok"] = bool(dm) and dm[0] == c["rva"]
        c["func20"] = func_desc("20", int(c["va"], 16))
    loc["func12"] = func_desc("12", L.old.va(rva))
    print(json.dumps(loc, indent=1))


def cmd_func(args):
    print(func_desc(args.tag, int(args.va, 16)))


def cmd_dis(args):
    i = img(args.tag)
    r = int(args.va, 16) - i.base
    s = boundary_before(i, r, 0x20)
    print(fmt_insns(i, s, r - s + int(args.n, 0), site=r))


def cmd_decomp(args):
    DECOMP_CACHE.mkdir(parents=True, exist_ok=True)
    i = img(args.tag)
    outs = []
    todo = []
    for v in args.vas.split(","):
        va = int(v, 16)
        entry, _ = func_entry(args.tag, va)
        key = f"{args.tag}_{(entry or va):08x}.c"
        p = DECOMP_CACHE / key
        if p.is_file():
            outs.append(p)
        else:
            todo.append((va, p, entry))
    if todo:
        lock = DECOMP_CACHE / "ghidra.lock"
        t0 = time.time()
        while True:
            try:
                fd = os.open(str(lock), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.close(fd)
                break
            except FileExistsError:
                if time.time() - t0 > 1800:
                    raise SystemExit("ghidra lock timeout")
                time.sleep(3)
        try:
            tmp = DECOMP_CACHE / f"tmp_{os.getpid()}.txt"
            proj = "v12" if args.tag == "12" else "v20"
            exe = "isaac-ng-1.9.7.12-rgon.exe.unpacked.exe" if args.tag == "12" else "isaac-ng-1.9.7.20.exe.unpacked.exe"
            subprocess.run([str(GHIDRA), str(GPROJ), proj, "-process", exe, "-noanalysis", "-readOnly",
                            "-scriptPath", str(Path(__file__).parent / "ghidra"), "-postScript", "Decompile.java",
                            str(tmp), ",".join(hex(v) + (("@" + hex(e)) if e else "") for v, _, e in todo)],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
            text = tmp.read_text(errors="replace") if tmp.is_file() else ""
            chunks = re.split(r"(?m)^// ===== ", text)[1:]
            for (va, p, _e), ch in zip(todo, chunks):
                p.write_text("// ===== " + ch)
                outs.append(p)
            if tmp.is_file():
                tmp.unlink()
        finally:
            lock.unlink(missing_ok=True)
    for p in outs:
        print(p.read_text(errors="replace"))


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    for name in ("show", "locate"):
        s = sp.add_parser(name)
        s.add_argument("--asm"); s.add_argument("--pattern"); s.add_argument("--va12"); s.add_argument("--va20")
        s.add_argument("--before", type=lambda x: int(x, 0), default=0x20)
        s.add_argument("--len", type=lambda x: int(x, 0), default=0x60)
    s = sp.add_parser("find"); s.add_argument("p")
    s = sp.add_parser("func"); s.add_argument("tag"); s.add_argument("va")
    s = sp.add_parser("dis"); s.add_argument("tag"); s.add_argument("va"); s.add_argument("n", nargs="?", default="0x60")
    s = sp.add_parser("decomp"); s.add_argument("tag"); s.add_argument("vas")
    args = ap.parse_args()
    {"show": cmd_show, "find": cmd_find, "locate": cmd_locate, "func": cmd_func, "dis": cmd_dis, "decomp": cmd_decomp}[args.cmd](args)


if __name__ == "__main__":
    main()
