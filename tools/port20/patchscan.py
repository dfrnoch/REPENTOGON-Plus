#!/usr/bin/env python3
"""Inventory REPENTOGON's hand-written binary dependencies and check them against a new exe.

  python tools/port20/patchscan.py --out OUTDIR [--old OLD.exe --new NEW.exe]

Sources of patterns:
  * libzhl/functions/ASM.zhl   (`asm Name "pattern";`, used through sASMDefinitionHolder)
  * every hex string literal in repentogon/, libzhl/*.cpp, delirium/ (inline SigScan / PatchAt)

For each pattern: libzhl SigScan semantics (FIRST match scanning the whole mapped image from the
base), match counts in OLD and NEW, and an instruction-aligned comparison of the region the patch
code touches (pattern length, or the largest `(char*)addr + N` / AddAny(addr+N, len) used near the
use site, plus 8 bytes). Comparison masks branch targets and absolute addresses; displacement and
immediate changes are reported as value diffs (they matter when the patch re-emits them).

When NEW has no usable match, a relaxed pattern (disp/imm bytes wildcarded) is searched and, for
a unique shape-identical candidate, a new pattern is derived (OLD's fixed positions with NEW's bytes)
and checked for uniqueness / first-match.
"""
import argparse, json, re
from collections import Counter
from pathlib import Path
from p20lib import *


def collect_sources():
    items = []
    asm = ROOT / "libzhl" / "functions" / "ASM.zhl"
    for ln, line in enumerate(asm.read_text(encoding="utf8", errors="replace").splitlines(), 1):
        m = re.match(r'\s*asm\s+(\w+)\s+"([^"]+)";', line)
        if m:
            items.append({"kind": "asmdef", "name": m.group(1), "pattern": m.group(2),
                          "file": "libzhl/functions/ASM.zhl", "line": ln})
    rx = re.compile(r'"([0-9a-fA-F\?\(\)\.!]{8,})"')
    for sub in ("repentogon", "libzhl", "delirium"):
        for p in sorted((ROOT / sub).rglob("*")):
            if p.suffix.lower() not in (".cpp", ".h", ".hpp") or p.name.startswith("IsaacRepentance"):
                continue
            if "functions" in p.parts:
                continue
            txt = p.read_text(encoding="utf8", errors="replace").splitlines()
            for ln, line in enumerate(txt, 1):
                for m in rx.finditer(line):
                    pat = m.group(1)
                    if not re.search(r"[0-9a-fA-F]{2}", pat) or len(re.sub(r"[^0-9a-fA-F?]", "", pat)) % 2:
                        continue
                    commented = line.strip().startswith("//")
                    items.append({"kind": "inline", "name": f"{p.relative_to(ROOT).as_posix()}:{ln}",
                                  "pattern": pat, "file": p.relative_to(ROOT).as_posix(), "line": ln,
                                  "commented": commented, "src": line.strip()[:200]})
    return items


_cache = {}


def src_lines(rel):
    if rel not in _cache:
        _cache[rel] = (ROOT / rel).read_text(encoding="utf8", errors="replace").splitlines()
    return _cache[rel]


def body_after(rel, ln, maxlines=120):
    lines = src_lines(rel)
    out = []
    for k in range(ln - 1, min(len(lines), ln - 1 + maxlines)):
        out.append(lines[k])
        if k > ln - 1 and re.match(r"^\t?\}\s*;?\s*$", lines[k]):
            break
    return out


def offsets_in(lines):
    offs = []
    for l in lines:
        code = l.split("//")[0]
        for m in re.finditer(r"\(char\s*\*\)\s*\w+\s*\+\s*(0x[0-9a-fA-F]+|\d+)", code):
            offs.append(int(m.group(1), 0))
        for m in re.finditer(r"AddAny\(\s*\(char\s*\*\)\s*\w+\s*(?:\+\s*(0x[0-9a-fA-F]+|\d+))?\s*,\s*(0x[0-9a-fA-F]+|\d+)", code):
            offs.append(int(m.group(1) or "0", 0) + int(m.group(2), 0))
        for m in re.finditer(r"\(\s*\w+\s*\+\s*(0x[0-9a-fA-F]+|\d+)\s*\)", code):
            offs.append(int(m.group(1), 0))
    return offs


def asm_uses():
    uses = {}
    rxu = re.compile(r"AsmDefinitions::(\w+)")
    for p in sorted((ROOT / "repentogon").rglob("*.cpp")) + sorted((ROOT / "libzhl").glob("*.cpp")):
        rel = p.relative_to(ROOT).as_posix()
        for ln, line in enumerate(src_lines(rel), 1):
            for m in rxu.finditer(line):
                uses.setdefault(m.group(1), []).append((rel, ln))
    return uses


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--old", default=str(OLD_EXE))
    ap.add_argument("--new", default=str(NEW_EXE))
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    old, new = Img(args.old), Img(args.new)
    items = collect_sources()
    uses = asm_uses()
    out = []
    for it in items:
        sig, flags = parse_sig(it["pattern"])
        r = dict(it)
        r["flags"] = sorted(flags)
        r["len"] = len(sig)
        if it["kind"] == "asmdef":
            us = uses.get(it["name"], [])
            r["uses"] = [f"{a}:{b}" for a, b in us]
            offs = []
            for a, b in us:
                offs += offsets_in(body_after(a, b))
        else:
            offs = offsets_in(body_after(it["file"], it["line"]))
        offs = [o for o in offs if o < 0x400]
        r["max_off"] = max(offs) if offs else 0
        win = max(len(sig), r["max_off"]) + 8
        r["window"] = win
        mo = find(old, sig)
        mn = find(new, sig)
        r["n_old"], r["n_new"] = len(mo), len(mn)
        r["old"] = [hex(old.va(x)) for x in mo[:5]]
        r["new"] = [hex(new.va(x)) for x in mn[:5]]
        if mo and mn:
            r["cmp"] = compare(old, mo[0], new, mn[0], win)
        if mo and (not mn or not r["cmp"]["shape_same"]):
            rs = relaxed_sig(old, mo[0], len(sig))
            cand = find(new, rs, limit=12)
            r["relaxed_n"] = len(cand)
            r["relaxed"] = []
            for c in cand[:8]:
                cc = compare(old, mo[0], new, c, win)
                d = derive_pattern(sig, new, c)
                dm = find(new, d, limit=5)
                r["relaxed"].append({"va": hex(new.va(c)), "shape_same": cc["shape_same"], "div_off": cc.get("div_off"),
                                     "nvaldiffs": len(cc["valdiffs"]), "derived": sig_to_text(d),
                                     "derived_n": len(dm), "derived_first_ok": bool(dm) and dm[0] == c})
        # status
        if it.get("commented"):
            st = "commented"
        elif not mo:
            st = "no-old-match"
        elif mn and r["cmp"]["shape_same"] and mn[0] == mn[0]:
            st = "ok" if not r["cmp"]["valdiffs"] else "ok-valdiffs"
            if len(mn) > 1:
                st += "-multi"
        else:
            good = [c for c in r.get("relaxed", []) if c["shape_same"]]
            if len(good) == 1:
                st = "relocated" if mn else "relocated-missing"
            elif len(good) > 1:
                st = "ambiguous"
            else:
                st = "shape-diff" if mn else "missing"
        r["status"] = st
        out.append(r)
    Path(args.out).mkdir(parents=True, exist_ok=True)
    (Path(args.out) / "scan.json").write_text(json.dumps(out, indent=1))
    c = Counter(r["status"] for r in out)
    print(len(out), dict(c))


if __name__ == "__main__":
    main()
