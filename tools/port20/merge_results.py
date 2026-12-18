#!/usr/bin/env python3
"""Merge the per-group results.

  python merge_results.py

* port-work/asm-proposals/*.zhl  ->  port/ASM.zhl.1.9.7.20 (full proposed replacement of
  libzhl/functions/ASM.zhl: every line kept, changed patterns substituted, REMOVEd defs commented out)
  and port/asm-zhl-changes.tsv
* port-work/table/*.tsv -> port/patch-table.tsv
* validation: every def left active must match in the 1.9.7.20 exe; reports match counts.
"""
import json, re, sys
from pathlib import Path
from p20lib import *

W = PORT / "port-work"
OUT = ROOT / "port"


def main():
    OUT.mkdir(exist_ok=True)
    asm_path = ROOT / "libzhl" / "functions" / "ASM.zhl"
    lines = asm_path.read_text(encoding="utf8").splitlines()
    props = {}
    removes = {}
    for f in sorted((W / "asm-proposals").glob("*.zhl")):
        for raw in f.read_text(encoding="utf8", errors="replace").splitlines():
            l = raw.strip()
            if not l or l.startswith("//") or l.startswith("#"):
                continue
            m = re.match(r'asm\s+(\w+)\s+"([^"]+)"\s*;?\s*(?://\s*(.*))?$', l)
            if m:
                name, pat, note = m.group(1), m.group(2), (m.group(3) or "")
                if name in props and props[name][0] != pat:
                    print(f"CONFLICT {name}: {props[name][0]} ({props[name][2]}) vs {pat} ({f.stem})")
                props[name] = (pat, note, f.stem)
                continue
            m = re.match(r'REMOVE\s+(\w+)\s*(?://\s*(.*))?$', l)
            if m:
                removes[m.group(1)] = (m.group(2) or "", f.stem)
                continue
            print(f"unparsed line in {f.name}: {l}")
    new = Img(NEW_EXE)
    out_lines = []
    changes = []
    seen = set()
    for l in lines:
        m = re.match(r'(\s*)asm\s+(\w+)\s+"([^"]+)";(.*)$', l)
        if not m:
            out_lines.append(l)
            continue
        ind, name, pat, rest = m.groups()
        seen.add(name)
        if name in removes and name in props:
            print(f"CONFLICT {name}: both REMOVE ({removes[name][1]}) and new pattern ({props[name][2]})")
        if name in removes:
            out_lines.append(f'{ind}// 1.9.7.20 REMOVED ({removes[name][0]}): asm {name} "{pat}";{rest}')
            changes.append((name, pat, "REMOVE", removes[name][0], removes[name][1]))
        elif name in props:
            np_, note, g = props[name]
            out_lines.append(f'{ind}asm {name} "{np_}";{rest}')
            if np_ != pat:
                changes.append((name, pat, np_, note, g))
        else:
            out_lines.append(l)
    for name in set(props) - seen:
        print(f"proposal for unknown def {name}")
    for name in set(removes) - seen:
        print(f"REMOVE for unknown def {name}")
    (OUT / "ASM.zhl.1.9.7.20").write_text("\n".join(out_lines) + "\n", encoding="utf8")
    # validate
    bad = 0
    val = []
    for l in out_lines:
        m = re.match(r'\s*asm\s+(\w+)\s+"([^"]+)";', l)
        if not m:
            continue
        sig, _ = parse_sig(m.group(2))
        hits = find(new, sig, limit=5)
        val.append((m.group(1), len(hits), hex(new.va(hits[0])) if hits else ""))
        if len(hits) != 1:
            bad += 1
    with open(OUT / "asm-zhl-changes.tsv", "w", encoding="utf8") as f:
        f.write("def\told pattern\tnew pattern\tnote\tgroup\n")
        for c in changes:
            f.write("\t".join(c) + "\n")
    with open(OUT / "asm-zhl-validation.tsv", "w", encoding="utf8") as f:
        f.write("def\tmatches in 1.9.7.20\tfirst match\n")
        for v in val:
            f.write(f"{v[0]}\t{v[1]}\t{v[2]}\n")
    print(f"ASM.zhl: {len(changes)} changes ({sum(1 for c in changes if c[2]=='REMOVE')} removals); "
          f"{len(val)} active defs, {bad} not matching exactly once in 1.9.7.20")
    for v in val:
        if v[1] != 1:
            print("   ", v)
    # table
    rows = []
    for f in sorted((W / "table").glob("*.tsv")):
        for raw in f.read_text(encoding="utf8", errors="replace").splitlines():
            if not raw.strip() or raw.lower().startswith("file\t"):
                continue
            cols = raw.split("\t")
            while len(cols) < 7:
                cols.append("")
            rows.append([f.stem] + cols[:7])
    with open(OUT / "patch-table.tsv", "w", encoding="utf8") as f:
        f.write("group\tfile\tname\tpurpose\t.12 addr\t.20 addr\tstatus\tnote\n")
        for r in rows:
            f.write("\t".join(c.replace("\t", " ") for c in r) + "\n")
    from collections import Counter
    print("table rows:", len(rows), dict(Counter(r[6].strip().upper() for r in rows)))


if __name__ == "__main__":
    main()
