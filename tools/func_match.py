"""Match functions (and the data they refer to) between two builds of the same
engine, here Armored Core 4 and Armored Core: For Answer.

Usage:
    python func_match.py build            work out the map and write work/fa_match.json
    python func_match.py q <addr-hex>...  look up AC4 addresses (functions or data)
    python func_match.py r <addr-hex>...  reverse: look up For Answer addresses
    python func_match.py src <file>...    list every guest address in the given
                                          source files with its For Answer match

How it matches:
  1. every function is reduced to its instructions with the parts that move
     between builds masked out (branch targets, addresses built with lis);
     functions whose masked code is unique and identical in both are paired;
  2. functions that refer to a string only one function refers to are paired;
  3. from every pair, the calls and data references are lined up (directly if
     the code has the same shape, with a sequence alignment if not) and vote
     for further pairs; tables of code pointers reached that way (vtables) are
     walked entry by entry. Repeated until nothing new is found.
"""
import bisect
import difflib
import hashlib
import json
import os
import re
import struct
import sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = 0x82000000
OUT = os.path.join(ROOT, "work", "fa_match.json")
SIDES = {
    "a": (os.path.join(ROOT, "work", "default.img"),
          os.path.join(ROOT, "ac4", "generated", "default", "codegen.partition.json")),
    "b": (os.path.join(ROOT, "work", "fa_default.img"),
          os.path.join(ROOT, "acfa", "generated", "default", "codegen.partition.json")),
}


class Image:
    def __init__(self, img_path, part_path):
        self.img = open(img_path, "rb").read()
        img = self.img
        pe = struct.unpack_from("<I", img, 0x3C)[0]
        nsec = struct.unpack_from("<H", img, pe + 6)[0]
        sec_off = pe + 24 + struct.unpack_from("<H", img, pe + 20)[0]
        self.sections = []
        for i in range(nsec):
            o = sec_off + i * 40
            name = img[o:o + 8].rstrip(b"\0").decode()
            vsize, va = struct.unpack_from("<II", img, o + 8)
            flags = struct.unpack_from("<I", img, o + 36)[0]
            self.sections.append((name, BASE + va, vsize, flags))
        self.code = [(va, va + sz) for n, va, sz, fl in self.sections if fl & 0x20000000]
        self.code_lo = min(a for a, _ in self.code)
        self.code_hi = max(b for _, b in self.code)
        self.end = BASE + len(img)
        starts = sorted(int(k, 16) for k in json.load(open(part_path))["assignments"])
        self.starts = [s for s in starts if self.code_lo <= s < self.code_hi]
        self.start_set = set(self.starts)
        self.funcs = {}
        self.analyse()

    def in_code(self, a):
        return self.code_lo <= a < self.code_hi and any(lo <= a < hi for lo, hi in self.code)

    def word(self, a):
        return struct.unpack_from(">I", self.img, a - BASE)[0]

    def cstr(self, a):
        off = a - BASE
        if not (0 <= off < len(self.img)) or self.in_code(a):
            return None
        end = self.img.find(b"\0", off, off + 200)
        if end < 0:
            return None
        s = self.img[off:end]
        if len(s) >= 6 and all(32 <= c < 127 for c in s):
            return s.decode()
        return None

    def wstr(self, a):
        off = a - BASE
        if not (0 <= off < len(self.img) - 16) or self.in_code(a):
            return None
        out = []
        for i in range(0, 160, 2):
            hi, lo = self.img[off + i], self.img[off + i + 1]
            if hi == 0 and lo == 0:
                break
            if hi != 0 or not (32 <= lo < 127):
                return None
            out.append(chr(lo))
        return "L:" + "".join(out) if len(out) >= 5 else None

    def func_of(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        return self.starts[i] if i >= 0 else None

    def analyse(self):
        img, starts = self.img, self.starts
        n = len(starts)
        for i, s in enumerate(starts):
            e = starts[i + 1] if i + 1 < n else self.code_hi
            for lo, hi in self.code:
                if lo <= s < hi:
                    e = min(e, hi)
            e = min(e, self.end)
            words = list(struct.unpack_from(">%dI" % ((e - s) // 4), img, s - BASE))
            while words and words[-1] == 0:
                words.pop()
            if not words:
                continue
            masked = []
            ops = []
            calls = []   # (index, target)
            drefs = []   # (index, address)
            lis = {}
            for k, w in enumerate(words):
                op = w >> 26
                if op == 18:
                    li = w & 0x03FFFFFC
                    if li & 0x02000000:
                        li -= 0x04000000
                    t = (s + k * 4 + li) & 0xFFFFFFFF if not (w & 2) else li & 0xFFFFFFFF
                    if (w & 1) or not (s <= t < e):
                        calls.append((k, t))
                        masked.append(w & 0xFC000003)
                    else:
                        masked.append(w)
                    ops.append(op << 11 | (w & 1))
                    continue
                rd, ra, imm = (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
                if op == 15 and ra == 0:
                    lis[rd] = (imm << 16, k)
                    masked.append(w & 0xFFFF0000)
                    ops.append(op << 11)
                    continue
                m = w
                if op == 14 or op == 24 or 32 <= op <= 55 or op == 58 or op == 62:
                    src = rd if op == 24 else ra
                    if src in lis and k - lis[src][1] <= 24:
                        if op == 24:
                            v = lis[src][0] | imm
                        else:
                            d = imm
                            if op in (58, 62):
                                d &= 0xFFFC
                            v = (lis[src][0] + (d - 0x10000 if d & 0x8000 else d)) & 0xFFFFFFFF
                        if BASE <= v < self.end:
                            m = w & 0xFFFF0000
                            drefs.append((k, v))
                    if op == 14 and rd in lis and rd != ra:
                        del lis[rd]
                elif op in (31, 19, 59, 63, 30, 4):
                    ops.append(op << 11 | ((w >> 1) & 0x3FF))
                    masked.append(m)
                    continue
                masked.append(m)
                ops.append(op << 11)
            self.funcs[s] = {
                "n": len(words),
                "h": hashlib.blake2b(struct.pack(">%dI" % len(masked), *masked), digest_size=10).digest(),
                "ops": ops,
                "calls": calls,
                "drefs": drefs,
            }


def build():
    A = Image(*SIDES["a"])
    B = Image(*SIDES["b"])
    print(f"AC4: {len(A.funcs)} functions, For Answer: {len(B.funcs)} functions")
    fm = {}      # a -> b
    rm = {}      # b -> a
    how = {}
    dvotes = defaultdict(Counter)   # data a -> Counter(data b)

    def accept(a, b, why):
        if a in fm or b in rm or a not in A.funcs or b not in B.funcs:
            return False
        fm[a] = b
        rm[b] = a
        how[a] = why
        return True

    # 1. identical masked code, unique on both sides
    ha, hb = defaultdict(list), defaultdict(list)
    for s, f in A.funcs.items():
        if f["n"] >= 6:
            ha[f["h"]].append(s)
    for s, f in B.funcs.items():
        if f["n"] >= 6:
            hb[f["h"]].append(s)
    for h, la in ha.items():
        lb = hb.get(h)
        if lb and len(la) == 1 and len(lb) == 1:
            accept(la[0], lb[0], "same code")
    print(f"identical code: {len(fm)}")

    # 2. unique strings
    def string_owners(I):
        owners = defaultdict(set)
        for s, f in I.funcs.items():
            for _, v in f["drefs"]:
                t = I.cstr(v) or I.wstr(v)
                if t:
                    owners[t].add(s)
        return owners
    sa, sb = string_owners(A), string_owners(B)
    n0 = len(fm)
    for t, oa in sa.items():
        ob = sb.get(t)
        if ob and len(oa) == 1 and len(ob) == 1:
            accept(next(iter(oa)), next(iter(ob)), "unique string")
    print(f"unique strings: {len(fm) - n0}")

    def similar(a, b):
        fa, fb = A.funcs[a], B.funcs[b]
        if fa["ops"] == fb["ops"]:
            return 1.0
        na, nb = fa["n"], fb["n"]
        if min(na, nb) / max(na, nb) < 0.5:
            return 0.0
        if max(na, nb) > 6000:
            return 0.0
        return difflib.SequenceMatcher(None, fa["ops"], fb["ops"], autojunk=False).ratio()

    def is_table(I, v):
        return not I.in_code(v) and v % 4 == 0 and BASE <= v < I.end - 4 and I.word(v) in I.start_set

    done = set()
    rounds = 0
    while True:
        rounds += 1
        votes = defaultdict(Counter)
        todo = [a for a in fm if a not in done]
        if not todo:
            break
        tables = []
        for a in todo:
            done.add(a)
            b = fm[a]
            fa, fb = A.funcs[a], B.funcs[b]
            if fa["ops"] == fb["ops"]:
                idx = {k: k for k in range(fa["n"])}
            else:
                if max(fa["n"], fb["n"]) > 6000:
                    continue
                idx = {}
                sm = difflib.SequenceMatcher(None, fa["ops"], fb["ops"], autojunk=False)
                for i, j, n in sm.get_matching_blocks():
                    if n >= 3:
                        for k in range(n):
                            idx[i + k] = j + k
            cb = dict(fb["calls"])
            for k, t in fa["calls"]:
                j = idx.get(k)
                if j is not None and j in cb:
                    if t in A.funcs and cb[j] in B.funcs:
                        votes[t][cb[j]] += 1
            db = dict(fb["drefs"])
            for k, v in fa["drefs"]:
                j = idx.get(k)
                if j is not None and j in db:
                    dvotes[v][db[j]] += 1
                    tables.append((v, db[j]))
        # pointer tables (vtables, callback lists) reached from paired code
        seen_tables = set()
        for va, vb in tables:
            if (va, vb) in seen_tables or not is_table(A, va) or not is_table(B, vb):
                continue
            seen_tables.add((va, vb))
            for k in range(0, 4 * 400, 4):
                if va + k >= A.end - 4 or vb + k >= B.end - 4:
                    break
                wa, wb = A.word(va + k), B.word(vb + k)
                if wa not in A.start_set or wb not in B.start_set:
                    break
                votes[wa][wb] += 2
                if k:
                    dvotes[va + k][vb + k] += 1
        new = 0
        back = defaultdict(Counter)
        for a, c in votes.items():
            for b, n in c.items():
                back[b][a] += n
        for a, c in votes.items():
            if a in fm:
                continue
            b, n = c.most_common(1)[0]
            if b in rm:
                continue
            if back[b].most_common(1)[0][0] != a:
                continue
            total = sum(c.values())
            if n * 2 <= total and n < 3:
                continue
            r = similar(a, b)
            if r >= 0.55 or (A.funcs[a]["n"] <= 5 and B.funcs[b]["n"] <= 5 and r > 0):
                if accept(a, b, "same code shape" if r == 1.0 else f"similar {r:.2f}"):
                    new += 1
        print(f"round {rounds}: +{new} (total {len(fm)})")
        if new == 0:
            # 4. order: the two builds keep most functions in the same order, so
            # an unmatched function between two matched neighbours is looked for
            # between those neighbours' partners.
            got = 0
            a_sorted = A.starts
            b_unmatched = [b for b in B.starts if b in B.funcs and b not in rm]
            prev_b = None
            pend = []
            proposals = []
            for a in a_sorted:
                if a not in A.funcs:
                    continue
                if a in fm:
                    b_here = fm[a]
                    if pend and prev_b is not None and prev_b < b_here and b_here - prev_b < 0x20000:
                        lo = bisect.bisect_right(b_unmatched, prev_b)
                        hi = bisect.bisect_left(b_unmatched, b_here)
                        cands = b_unmatched[lo:hi]
                        if cands and len(cands) <= 60 and len(pend) <= 60:
                            proposals.append((pend, cands))
                    pend = []
                    prev_b = b_here
                else:
                    pend.append(a)
            for pa, cb in proposals:
                best_a = {}
                score = {}
                for a in pa:
                    for b in cb:
                        r = similar(a, b)
                        if r >= 0.8 and A.funcs[a]["n"] >= 4:
                            score[(a, b)] = r
                for (a, b), r in sorted(score.items(), key=lambda kv: -kv[1]):
                    # unambiguous: nothing else in the gap scores as well for a or b
                    rivals = [r2 for (a2, b2), r2 in score.items()
                              if (a2 == a) != (b2 == b) and r2 >= r - 0.02]
                    if rivals:
                        continue
                    if accept(a, b, "order, same code shape" if r == 1.0 else f"order, similar {r:.2f}"):
                        got += 1
            print(f"order pass: +{got} (total {len(fm)})")
            if got == 0:
                break

    data = {}
    for v, c in dvotes.items():
        b, n = c.most_common(1)[0]
        if n * 3 >= sum(c.values()) * 2:
            data[f"{v:08X}"] = [f"{b:08X}", n]
    out = {
        "functions": {f"{a:08X}": [f"{b:08X}", how[a]] for a, b in sorted(fm.items())},
        "data": dict(sorted(data.items())),
    }
    json.dump(out, open(OUT, "w"), indent=0)
    print(f"matched {len(fm)} of {len(A.funcs)} AC4 functions; {len(data)} data addresses; wrote {OUT}")


def by_content(addr, fn):
    """A table of code pointers (vtable) or a string, found again by what it holds."""
    A = by_content.A = getattr(by_content, "A", None) or RawImage(SIDES["a"][0])
    B = by_content.B = getattr(by_content, "B", None) or RawImage(SIDES["b"][0])
    if not (BASE <= addr < BASE + len(A.img) - 8):
        return None
    for getter in (A.cstr, A.wstr):
        s = getter(addr)
        if s and len(s) >= 8:
            raw = s[2:].encode("utf-16-be") + b"\0\0" if s.startswith("L:") else s.encode() + b"\0"
            hits = []
            pos = B.img.find(raw)
            while pos >= 0 and len(hits) < 3:
                if not s.startswith("L:") or pos % 2 == 0:
                    hits.append(pos)
                pos = B.img.find(raw, pos + 1)
            if len(hits) == 1:
                return f"{BASE + hits[0]:08X}", "same string " + repr(s[:40])
            return None
    ptrs = []
    for k in range(0, 4 * 64, 4):
        w = A.word(addr + k)
        key = f"{w:08X}"
        if key not in fn:
            if not (0x82100000 <= w < 0x82C00000):
                break
            ptrs.append(None)
        else:
            ptrs.append(int(fn[key][0], 16))
    known = [(i, p) for i, p in enumerate(ptrs) if p is not None]
    if len(known) < 2:
        return None
    i0, p0 = known[0]
    needle = struct.pack(">I", p0)
    hits = []
    pos = B.img.find(needle)
    while pos >= 0:
        if pos % 4 == 0:
            start = pos - i0 * 4
            ok = sum(1 for i, p in known if B.img[start + i * 4:start + i * 4 + 4] == struct.pack(">I", p))
            if ok >= max(2, len(known) * 2 // 3):
                hits.append((ok, start))
        pos = B.img.find(needle, pos + 1)
    hits.sort(reverse=True)
    if hits and (len(hits) == 1 or hits[0][0] > hits[1][0]):
        return f"{BASE + hits[0][1]:08X}", f"table, {hits[0][0]} of {len(known)} known entries agree"
    return None


class RawImage:
    def __init__(self, path):
        self.img = open(path, "rb").read()

    def word(self, a):
        return struct.unpack_from(">I", self.img, a - BASE)[0]

    def cstr(self, a):
        off = a - BASE
        end = self.img.find(b"\0", off, off + 200)
        s = self.img[off:end] if end > 0 else b""
        return s.decode() if len(s) >= 6 and all(32 <= c < 127 for c in s) else None

    def wstr(self, a):
        off = a - BASE
        out = []
        for i in range(0, 160, 2):
            hi, lo = self.img[off + i], self.img[off + i + 1]
            if hi == 0 and lo == 0:
                break
            if hi != 0 or not (32 <= lo < 127):
                return None
            out.append(chr(lo))
        return "L:" + "".join(out) if len(out) >= 5 else None


def lookup(addrs, reverse=False):
    m = json.load(open(OUT))
    fn, data = m["functions"], m["data"]
    fn_fwd = fn
    if reverse:
        fn = {v[0]: [k, v[1]] for k, v in fn.items()}
        data = {v[0]: [k, v[1]] for k, v in data.items()}
    keys = sorted(int(k, 16) for k in fn)
    res = []
    for a in addrs:
        k = f"{int(a, 16):08X}"
        if k in fn:
            res.append((k, fn[k][0], "function, " + fn[k][1]))
        elif k in data:
            res.append((k, data[k][0], f"data, {data[k][1]} votes"))
        elif not reverse and by_content(int(k, 16), fn_fwd):
            b, why = by_content(int(k, 16), fn_fwd)
            res.append((k, b, "data, " + why))
        else:
            # nearest matched function below, as a hint
            i = bisect.bisect_right(keys, int(k, 16)) - 1
            near = f"{keys[i]:08X}" if i >= 0 else None
            hint = f"no match (previous matched function {near} -> {fn[near][0]})" if near else "no match"
            res.append((k, None, hint))
    return res


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == "build":
        build()
    elif cmd in ("q", "r"):
        for k, v, why in lookup(sys.argv[2:], cmd == "r"):
            print(f"{k} -> {v or '--------'}  {why}")
    elif cmd == "find":
        # python func_match.py find <ac4-func-hex>...: the For Answer functions whose
        # instruction sequence is most like the given AC4 function's (slow, thorough)
        A, B = Image(*SIDES["a"]), Image(*SIDES["b"])
        m = json.load(open(OUT))["functions"]
        taken = {v[0]: k for k, v in m.items()}
        for arg in sys.argv[2:]:
            a = A.func_of(int(arg, 16))
            fa = A.funcs[a]
            print(f"{a:08X} ({fa['n']} instructions), map says {m.get(f'{a:08X}')}")
            sm = difflib.SequenceMatcher(None, autojunk=False)
            sm.set_seq2(fa["ops"])
            scored = []
            for b, fb in B.funcs.items():
                if not (0.6 <= fb["n"] / fa["n"] <= 1.7):
                    continue
                sm.set_seq1(fb["ops"])
                if sm.real_quick_ratio() < 0.6 or sm.quick_ratio() < 0.6:
                    continue
                scored.append((sm.ratio(), b))
            for r, b in sorted(scored, reverse=True)[:6]:
                owner = taken.get(f"{b:08X}")
                print(f"   {b:08X}  {r:.2f}  {B.funcs[b]['n']} instructions" + (f"  (already paired with {owner})" if owner else ""))
    elif cmd == "src":
        found = {}
        for path in sys.argv[2:]:
            for m in re.finditer(r"(?:sub_|0x)(8[2-9A-Fa-f][0-9A-Fa-f]{6})\b", open(path, errors="replace").read()):
                found.setdefault(m.group(1).upper(), set()).add(os.path.basename(path))
        miss = 0
        for (k, v, why), files in zip(lookup(sorted(found)), [found[k] for k in sorted(found)]):
            miss += v is None
            print(f"{k} -> {v or '--------'}  {why}  [{', '.join(sorted(files))}]")
        print(f"{len(found)} addresses, {miss} without a match")


if __name__ == "__main__":
    main()
