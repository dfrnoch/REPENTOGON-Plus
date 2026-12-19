#!/usr/bin/env python3
"""Verify the libzhl signatures against the 1.9.7.20 executable (Python 3.8+, standard library only).

For every signature string in libzhl/functions/*.zhl (ASM.zhl's `asm` patterns are checked separately) this
  * scans the whole mapped image (SizeOfImage, like libzhl's SigScan) and counts the matches, overlaps included;
  * checks a ported entry matches exactly once, at the expected place: the function's .20 address, or, for a
    `reference`, the expected global captured at the expected site;
  * checks an unresolved entry matches nowhere (libzhl then reports it missing instead of hooking a wrong address);
  * prints the confidence class (confirmed / probable / unresolved) from zhl_1.9.7.20.json, cross-checked with the
    "// PORT 1.9.7.20:" note above the signature.

Use the decrypted image: the Steam exe is SteamStub-wrapped, so its .text is only readable after Steamless
(isaac-ng.exe.unpacked.exe) or in memory.

  python tools/port/verify_1.9.7.20.py --exe C:/path/isaac-ng.exe.unpacked.exe [-v]
Exit status 0 when every check passes."""
import argparse
import collections
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
DEFAULT_EXE = os.environ.get('ISAAC_EXE_1_9_7_20', 'isaac-ng-1.9.7.20.exe.unpacked.exe')  # Steamless-unpacked v1.9.7.20 exe


def map_pe(path):
    raw = open(path, 'rb').read()
    pe = struct.unpack_from('<I', raw, 0x3c)[0]
    assert raw[pe:pe + 4] == b'PE\0\0', 'not a PE file'
    nsec = struct.unpack_from('<H', raw, pe + 6)[0]
    optsz = struct.unpack_from('<H', raw, pe + 20)[0]
    opt = pe + 24
    base = struct.unpack_from('<I', raw, opt + 28)[0]
    size = struct.unpack_from('<I', raw, opt + 56)[0]
    hdrs = struct.unpack_from('<I', raw, opt + 60)[0]
    img = bytearray(size)
    img[:hdrs] = raw[:hdrs]
    sh = opt + optsz
    for i in range(nsec):
        vsz, va, rsz, rptr = struct.unpack_from('<IIII', raw, sh + 40 * i + 8)
        n = min(rsz, vsz if vsz else rsz, len(raw) - rptr)
        img[va:va + n] = raw[rptr:rptr + n]
    return base, bytes(img)


def strip_comments(t):
    """Blank comments (same length) so offsets stay valid; string contents are kept."""
    out, i, n = [], 0, len(t)
    while i < n:
        if t.startswith('//', i):
            j = t.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i)); i = j
        elif t.startswith('/*', i):
            j = t.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', t[i:j])); i = j
        elif t[i] == '"':
            j = t.find('"', i + 1)
            j = n if j < 0 else j + 1
            out.append(t[i:j]); i = j
        else:
            out.append(t[i]); i += 1
    return ''.join(out)


def blank_code_blocks(t):
    return re.sub(r'\{\{.*?\}\}', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), t, flags=re.S)


SIG_RE = re.compile(r'"([^"]*)"\s*:')
NOTE_RE = re.compile(r'//\s*PORT 1\.9\.7\.20:\s*(confirmed|probable|UNRESOLVED)')


def zhl_signatures(fdir):
    """-> {file: [(pattern, note_grade or None, line)]} in file order (ASM.zhl excluded)."""
    out = {}
    for fn in sorted(os.listdir(fdir)):
        if not fn.endswith('.zhl') or fn == 'ASM.zhl':
            continue
        raw = open(os.path.join(fdir, fn), encoding='utf-8', errors='replace').read().replace('\r\n', '\n')
        t = blank_code_blocks(strip_comments(raw))
        lst = []
        for m in SIG_RE.finditer(t):
            line = raw.count('\n', 0, m.start()) + 1
            # the PORT note sits on one of the few lines above the signature
            ls = raw.rfind('\n', 0, m.start())
            prev = raw[max(0, raw.rfind('\n', 0, max(ls - 1, 0)) - 400):ls]
            notes = NOTE_RE.findall(prev.split('"')[-1])
            lst.append((m.group(1), notes[-1].lower() if notes else None, line))
        out[fn] = lst
    return out


def asm_patterns(path):
    t = open(path, encoding='utf-8', errors='replace').read()
    return re.findall(r'^\s*asm\s+([A-Za-z_0-9]+)\s+"([^"]*)"', t, flags=re.M)


def compile_pattern(p):
    """ZHL pattern -> (regex with a lookahead so overlapping hits count, capture offsets)."""
    parts, caps, cs, n, i = [], [], None, 0, 0
    while i < len(p):
        c = p[i]
        if c in '.! \t':
            i += 1; continue
        if c == '(':
            cs = n; i += 1; continue
        if c == ')':
            caps.append((cs, n - cs)); i += 1; continue
        pair = p[i:i + 2]
        if '?' in pair:
            parts.append(b'.')
        else:
            parts.append(re.escape(bytes([int(pair, 16)])))
        n += 1; i += 2
    return re.compile(b'(?=(' + b''.join(parts) + b'))', re.S), caps


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', default=DEFAULT_EXE)
    ap.add_argument('--data', default=os.path.join(HERE, 'zhl_1.9.7.20.json'))
    ap.add_argument('--zhl', default=os.path.join(REPO, 'libzhl', 'functions'))
    ap.add_argument('-v', '--verbose', action='store_true', help='one line per entry')
    a = ap.parse_args()

    base, img = map_pe(a.exe)
    data = json.load(open(a.data))
    entries = collections.defaultdict(dict)
    for e in data['entries']:
        entries[e['file']][e['index']] = e
    sigs = zhl_signatures(a.zhl)

    tally = collections.Counter()
    problems = []
    for fn, lst in sigs.items():
        for k, (pat, note, line) in enumerate(lst):
            e = entries.get(fn, {}).get(k)
            where = '%s:%d' % (fn, line)
            if e is None:
                problems.append('%s: no data entry (file changed since the port?)' % where)
                continue
            rx, caps = compile_pattern(pat)
            hits = [base + m.start() for m in rx.finditer(img)]
            grade = e['grade']
            ok, why = True, ''
            if note and note != grade:
                ok, why = False, 'PORT note says %s, data says %s' % (note, grade)
            elif grade == 'unresolved':
                if hits:
                    ok, why = False, 'unresolved entry still matches %d place(s)' % len(hits)
            elif len(hits) != 1:
                ok, why = False, '%d matches' % len(hits)
            elif e['kind'] == 'function':
                if hits[0] != int(e['va20'], 16):
                    ok, why = False, 'matches 0x%x, expected %s' % (hits[0], e['va20'])
            else:
                if hits[0] != int(e['site20'], 16):
                    ok, why = False, 'matches 0x%x, expected site %s' % (hits[0], e['site20'])
                elif e.get('capture_is_address', True):
                    off = hits[0] - base + caps[0][0]
                    got = struct.unpack_from('<I', img, off)[0]
                    if got != int(e['global20'], 16):
                        ok, why = False, 'captures 0x%x, expected %s' % (got, e['global20'])
            tally[(e['kind'], grade, ok)] += 1
            if not ok:
                problems.append('%s %s [%s]: %s' % (where, e['name'], grade, why))
            if a.verbose:
                addr = e.get('va20') or e.get('global20') or '-'
                print('%-10s %-10s %-4s %-60s %-12s %s' % (e['kind'], grade, 'ok' if ok else 'FAIL', e['name'], addr,
                                                          '; '.join(map(str, e.get('evidence', [])))[:120]))
    # Two different .12 functions ported to the same .20 address: one of them is wrong (aliases, i.e. names that
    # already shared one .12 address, are fine). Found the hard way: PostFamiliarRender had been mapped onto
    # PostKnifeRender, so MC_POST_FAMILIAR_RENDER received knives.
    by20 = collections.defaultdict(set)
    for e in data['entries']:
        if e['kind'] == 'function' and e.get('va20') and e.get('va12') and e['grade'] != 'unresolved':
            by20[e['va20']].add((e['va12'], e['name']))
    collisions = 0
    for va20, s in sorted(by20.items()):
        if len({v12 for v12, _ in s}) > 1:
            collisions += 1
            problems.append('%s is the port target of different .12 functions: %s'
                            % (va20, ', '.join('%s (.12 %s)' % (n, v) for v, n in sorted(s))))
    nsig = sum(len(v) for v in sigs.values())
    asm = asm_patterns(os.path.join(a.zhl, 'ASM.zhl'))
    asm_count = collections.Counter()
    asm_bad = []
    for name, pat in asm:
        rx, _ = compile_pattern(pat)
        n = sum(1 for _ in rx.finditer(img))
        asm_count['unique' if n == 1 else ('missing' if n == 0 else 'ambiguous')] += 1
        if n != 1:
            asm_bad.append('%s: %d matches' % (name, n))

    print('image %s  base 0x%x  size 0x%x' % (os.path.basename(a.exe), base, len(img)))
    print('signatures checked: %d (data entries: %d)' % (nsig, len(data['entries'])))
    for kind in ('function', 'reference'):
        for grade in ('confirmed', 'probable', 'unresolved'):
            okn, bad = tally[(kind, grade, True)], tally[(kind, grade, False)]
            if okn or bad:
                what = 'unique at the expected address' if grade != 'unresolved' else 'no match (reported missing at load)'
                print('  %-9s %-10s %5d  %s%s' % (kind, grade, okn + bad, '%d %s' % (okn, what), ', %d FAILED' % bad if bad else ''))
    ported = sum(v for (k, g, o), v in tally.items() if g != 'unresolved')
    ported_ok = sum(v for (k, g, o), v in tally.items() if g != 'unresolved' and o)
    print('ported entries unique and in place: %d / %d' % (ported_ok, ported))
    print('.20 addresses shared by different .12 functions: %d' % collisions)
    print('ASM.zhl patterns (informational, owned by the patch port): %d unique, %d missing, %d ambiguous'
          % (asm_count['unique'], asm_count['missing'], asm_count['ambiguous']))
    for p in asm_bad:
        print('  asm ' + p)
    if problems:
        print('PROBLEMS (%d):' % len(problems))
        for p in problems:
            print('  ' + p)
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
