#!/usr/bin/env python3
"""Locate the NEW-build counterpart of an OLD-build code site by fuzzy instruction matching.

  python locate.py --va 0x5a1234 [--before 0x60 --after 0x60] [--len N]
  python locate.py --asm AsmDefName            (site = OLD first match of the ASM.zhl pattern)
  python locate.py --pattern "8b45??..."       (site = OLD first match of the pattern)
  python locate.py --batch scan.json --out located.json   (every missing / shape-diff entry)

Method: both .text sections are linearly disassembled once (cached). Each instruction gets a
"shape" token (mnemonic + operand kinds, general registers kept, displacements/immediates/targets
dropped). The OLD context around the site votes, per 4-gram of shape tokens, for diagonals
(new_index - old_index) where the same 4-gram occurs in NEW, weighted by 1/frequency. The best
diagonals are refined with a local alignment (Smith-Waterman on shape tokens, +bonus when the
exact values also agree) and the site instruction is mapped through the alignment.
"""
import argparse, json, pickle, re, sys, bisect, collections, hashlib
from pathlib import Path
from p20lib import *
import capstone

CACHE = PORT / "port-work" / "sweep-cache"


def sweep(img, tag):
    CACHE.mkdir(parents=True, exist_ok=True)
    p = CACHE / f"{tag}.pickle"
    if p.is_file():
        return pickle.loads(p.read_bytes())
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    lo, hi = img.text
    addrs, shapes, exacts = [], [], []
    pos = lo
    mem = img.mem
    while pos < hi:
        got = False
        for ins in md.disasm(mem[pos:min(hi, pos + 0x4000)], img.va(pos)):
            a = ins.address - img.base
            if a + ins.size > hi:
                break
            sh = shape(img, ins)
            vals = values(img, ins)
            addrs.append(a)
            shapes.append(sh)
            exacts.append(sh + "|" + ",".join(str(v[1]) for v in vals))
            pos = a + ins.size
            got = True
        if not got:
            pos += 1  # undecodable byte
    # intern tokens
    tok = {}
    S = [tok.setdefault(s, len(tok)) for s in shapes]
    ex = {}
    E = [ex.setdefault(s, len(ex)) for s in exacts]
    d = {"addrs": addrs, "S": S, "E": E, "tok": tok, "ex": ex}
    p.write_bytes(pickle.dumps(d))
    return d


class Index:
    def __init__(self, img, tag, need_grams=False):
        self.img = img
        d = sweep(img, tag)
        self.addrs, self.S, self.E = d["addrs"], d["S"], d["E"]
        self.grams = None
        if need_grams:
            g = collections.defaultdict(list)
            S = self.S
            for i in range(len(S) - 3):
                g[(S[i], S[i + 1], S[i + 2], S[i + 3])].append(i)
            self.grams = g

    def idx_of(self, rva):
        i = bisect.bisect_left(self.addrs, rva)
        return i if i < len(self.addrs) and self.addrs[i] == rva else None


def tokens_at(img, rva, before, after, oldidx):
    """Shape tokens for an OLD context, decoded directly so the site is on a boundary."""
    # start from an instruction boundary of the sweep at or before rva-before
    i0 = bisect.bisect_left(oldidx.addrs, rva - before)
    start = oldidx.addrs[i0] if i0 < len(oldidx.addrs) else rva
    if start > rva:
        start = rva
    ins = img.disasm(start, (rva - start) + after)
    # make sure rva is an instruction boundary; if not, re-decode from rva
    if not any(i.address - img.base == rva for i in ins):
        ins = img.disasm(rva, after)
    return ins


def smith_waterman(a, b, ae, be, match=3, exact_bonus=1, mismatch=-2, gap=-2):
    n, m = len(a), len(b)
    H = [[0] * (m + 1) for _ in range(n + 1)]
    best = (0, 0, 0)
    for i in range(1, n + 1):
        ai = a[i - 1]
        Hi, Hp = H[i], H[i - 1]
        for j in range(1, m + 1):
            s = (match + (exact_bonus if ae[i - 1] == be[j - 1] else 0)) if ai == b[j - 1] else mismatch
            v = max(0, Hp[j - 1] + s, Hp[j] + gap, Hi[j - 1] + gap)
            Hi[j] = v
            if v > best[0]:
                best = (v, i, j)
    # traceback
    pairs = {}
    v, i, j = best
    while i > 0 and j > 0 and H[i][j] > 0:
        ai = a[i - 1]
        s = (match + (exact_bonus if ae[i - 1] == be[j - 1] else 0)) if ai == b[j - 1] else mismatch
        if H[i][j] == H[i - 1][j - 1] + s:
            if ai == b[j - 1]:
                pairs[i - 1] = j - 1
            i, j = i - 1, j - 1
        elif H[i][j] == H[i - 1][j] + gap:
            i -= 1
        else:
            j -= 1
    return best[0], pairs


class Locator:
    def __init__(self):
        self.old = Img(OLD_EXE)
        self.new = Img(NEW_EXE)
        self.oi = Index(self.old, "old12")
        self.ni = Index(self.new, "new20", need_grams=True)
        # token-id spaces differ between the two sweeps: re-map OLD shapes to NEW ids via strings
        self._shape_cache = {}

    def _tok(self, img, ins):
        return shape(img, ins)

    def locate(self, rva, before=0x60, after=0x60, top=3):
        old, new = self.old, self.new
        ins = tokens_at(old, rva, before, after, self.oi)
        site_k = next((k for k, i in enumerate(ins) if i.address - old.base == rva), None)
        if site_k is None:
            return {"error": "site not decodable"}
        a_sh = [shape(old, i) for i in ins]
        a_ex = [s + "|" + ",".join(str(v[1]) for v in values(old, i)) for s, i in zip(a_sh, ins)]
        # map OLD shape strings to NEW token ids (via a reverse dict built lazily)
        if not hasattr(self, "_rev"):
            d = sweep(new, "new20")
            # rebuild string table for NEW ids
            self._rev = {}
            md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        S_new = self.ni.S
        # we need the shape-string -> id mapping of NEW; reconstruct once by decoding the first
        # occurrence of each id lazily is expensive, so instead keep a dict built at sweep time.
        if not hasattr(self, "_sid"):
            self._sid = self._shape_ids()
        sid, eid = self._sid
        a_ids = [sid.get(s, -1 - k) for k, s in enumerate(a_sh)]
        a_eids = [eid.get(e, -1 - k) for k, e in enumerate(a_ex)]
        votes = collections.Counter()
        grams = self.ni.grams
        for k in range(len(a_ids) - 3):
            g = tuple(a_ids[k:k + 4])
            hits = grams.get(g)
            if not hits or len(hits) > 2000:
                continue
            w = 1.0 / len(hits)
            for h in hits:
                votes[h - k] += w
        cands = []
        for diag, score in votes.most_common(top * 4):
            lo = max(0, diag - 20)
            hi = min(len(S_new), diag + len(a_ids) + 20)
            b_ids = S_new[lo:hi]
            b_eids = self.ni.E[lo:hi]
            sc, pairs = smith_waterman(a_ids, b_ids, a_eids, b_eids)
            # map the site: exact pair, else nearest aligned predecessor + offset
            if site_k in pairs:
                j = pairs[site_k]
                exact = True
            else:
                prev = [k for k in pairs if k < site_k]
                if not prev:
                    continue
                kp = max(prev)
                j = pairs[kp] + (site_k - kp)
                exact = False
            nrva = self.ni.addrs[lo + j]
            cov = len(pairs) / len(a_ids)
            cands.append({"va": hex(new.va(nrva)), "rva": nrva, "votes": round(score, 3), "sw": sc,
                          "coverage": round(cov, 2), "site_aligned": exact})
        # dedupe by address, best sw first
        seen = {}
        for c in sorted(cands, key=lambda c: -c["sw"]):
            seen.setdefault(c["va"], c)
        res = list(seen.values())[:top]
        return {"site": hex(old.va(rva)), "ninsn": len(a_ids), "cands": res}

    def _shape_ids(self):
        d = sweep(self.new, "new20")
        return (d["tok"], d["ex"])

    def _unused_shape_ids(self):
        p = CACHE / "new20.ids.pickle"
        # rebuild the string->id maps exactly as sweep() did
        new = self.new
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        md.detail = True
        lo, hi = new.text
        tok, ex = {}, {}
        pos = lo
        while pos < hi:
            got = False
            for ins in md.disasm(new.mem[pos:min(hi, pos + 0x4000)], new.va(pos)):
                a = ins.address - new.base
                if a + ins.size > hi:
                    break
                sh = shape(new, ins)
                tok.setdefault(sh, len(tok))
                ex.setdefault(sh + "|" + ",".join(str(v[1]) for v in values(new, ins)), len(ex))
                pos = a + ins.size
                got = True
            if not got:
                pos += 1
        res = (tok, ex)
        p.write_bytes(pickle.dumps(res))
        return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--va")
    ap.add_argument("--asm")
    ap.add_argument("--pattern")
    ap.add_argument("--before", type=lambda s: int(s, 0), default=0x60)
    ap.add_argument("--after", type=lambda s: int(s, 0), default=0x60)
    ap.add_argument("--batch")
    ap.add_argument("--out")
    args = ap.parse_args()
    L = Locator()
    if args.batch:
        data = json.loads(Path(args.batch).read_text())
        res = {}
        for r in data:
            if r["status"] in ("missing", "shape-diff", "ambiguous") and r["n_old"]:
                rva = int(r["old"][0], 16) - L.old.base
                loc = L.locate(rva, args.before, max(args.after, r["window"] + 0x20))
                # derive a pattern at the best candidate
                sig, _ = parse_sig(r["pattern"])
                for c in loc.get("cands", []):
                    d = derive_pattern(sig, L.new, c["rva"])
                    dm = find(L.new, d, limit=5)
                    c["derived"] = sig_to_text(d)
                    c["derived_n"] = len(dm)
                    c["derived_first_ok"] = bool(dm) and dm[0] == c["rva"]
                    cc = compare(L.old, rva, L.new, c["rva"], r["window"])
                    c["shape_same_window"] = cc["shape_same"]
                    c["div_off"] = cc.get("div_off")
                    c["nvaldiffs"] = len(cc["valdiffs"])
                res[r["name"]] = loc
                print(r["name"], json.dumps(loc.get("cands", [])[:1]))
        Path(args.out).write_text(json.dumps(res, indent=1))
        return
    if args.asm:
        line = [l for l in (ROOT / "libzhl/functions/ASM.zhl").read_text().splitlines() if re.match(rf'\s*asm\s+{args.asm}\s', l)][0]
        args.pattern = re.search(r'"([^"]+)"', line).group(1)
    if args.pattern:
        sig, _ = parse_sig(args.pattern)
        m = find(L.old, sig)
        rva = m[0]
    else:
        rva = int(args.va, 16) - L.old.base
    print(json.dumps(L.locate(rva, args.before, args.after), indent=1))


if __name__ == "__main__":
    main()
