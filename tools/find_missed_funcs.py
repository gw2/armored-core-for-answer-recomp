"""Find code addresses that are referenced as pointers from data (or listed in
.pdata) but that the recompiler did not register as function entry points.

Usage: python find_missed_funcs.py <flat image> <codegen.partition.json> [probe-address-hex ...]
"""
import bisect
import json
import struct
import sys

img = open(sys.argv[1], "rb").read()
known = sorted(int(k, 16) for k in json.load(open(sys.argv[2]))["assignments"])
known_set = set(known)
probes = [int(a, 16) for a in sys.argv[3:]]

BASE = 0x82000000
pe = struct.unpack_from("<I", img, 0x3C)[0]
nsec = struct.unpack_from("<H", img, pe + 6)[0]
opt_size = struct.unpack_from("<H", img, pe + 20)[0]
sec_off = pe + 24 + opt_size
sections = []
for i in range(nsec):
    o = sec_off + i * 40
    name = img[o:o + 8].rstrip(b"\0").decode()
    vsize, va, rsize, _ = struct.unpack_from("<IIII", img, o + 8)
    flags = struct.unpack_from("<I", img, o + 36)[0]
    sections.append((name, BASE + va, vsize, flags))
    print(f"section {name:<8} 0x{BASE + va:08X} size 0x{vsize:X} flags 0x{flags:08X}")

code = [(va, va + sz) for n, va, sz, fl in sections if fl & 0x20000000]
code_lo, code_hi = min(a for a, _ in code), max(b for _, b in code)


def in_code(a):
    return any(lo <= a < hi for lo, hi in code)


def word(a):
    return struct.unpack_from(">I", img, a - BASE)[0]


# .pdata: 8-byte entries: begin address, packed (prolog len:8, func len:22, flags)
pdata = {}
for n, va, sz, fl in sections:
    if n == ".pdata":
        for a in range(va, va + sz, 8):
            begin, info = struct.unpack_from(">II", img, a - BASE)
            if begin == 0:
                continue
            pdata[begin] = ((info >> 8) & 0x3FFFFF) * 4
print(f"pdata entries: {len(pdata)}, known functions: {len(known)}")
pd_sorted = sorted(pdata)


def covering_pdata(a):
    i = bisect.bisect_right(pd_sorted, a) - 1
    if i >= 0 and pd_sorted[i] <= a < pd_sorted[i] + pdata[pd_sorted[i]]:
        return pd_sorted[i]
    return None


missing_pdata = [a for a in pd_sorted if a not in known_set]
print(f"pdata functions not registered: {len(missing_pdata)}")

# Pointers from non-code sections into code.
refs = {}
for n, va, sz, fl in sections:
    if fl & 0x20000000 or n in (".pdata", ".reloc"):
        continue
    end = min(va + sz, BASE + len(img)) - 3
    for a in range(va, end, 4):
        v = struct.unpack_from(">I", img, a - BASE)[0]
        if code_lo <= v < code_hi and v % 4 == 0 and in_code(v) and v not in known_set:
            refs.setdefault(v, []).append(a)

cands = []
for v, srcs in sorted(refs.items()):
    cover = covering_pdata(v)
    if cover is not None and cover != v:
        continue  # interior label (jump table target) of a pdata function
    prev = word(v - 4)
    first = word(v)
    # Function starts follow a return, a branch, or padding.
    after_end = prev in (0x4E800020, 0x00000000, 0x4E800420) or (prev >> 26) == 18
    cands.append((v, len(srcs), after_end, first, v in pdata))

# Addresses built in code with lis + addi/ori (callbacks, thread entry points).
code_refs = set()
for lo, hi in code:
    lis = {}
    for a in range(lo, min(hi, BASE + len(img)) - 3, 4):
        w = struct.unpack_from(">I", img, a - BASE)[0]
        op, rd, ra, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        if op == 15 and ra == 0:
            lis[rd] = (imm << 16, a)
            continue
        v = None
        if op == 14 and ra in lis and a - lis[ra][1] <= 32:
            v = (lis[ra][0] + (imm - 0x10000 if imm & 0x8000 else imm)) & 0xFFFFFFFF
        elif op == 24 and rd in lis and a - lis[rd][1] <= 32:
            v = lis[rd][0] | imm
        if v is not None and v % 4 == 0 and in_code(v) and v not in known_set and v not in refs:
            code_refs.add(v)
for v in sorted(code_refs):
    cover = covering_pdata(v)
    if cover is not None and cover != v:
        continue
    prev = word(v - 4)
    after_end = prev in (0x4E800020, 0x00000000, 0x4E800420) or (prev >> 26) == 18
    cands.append((v, 0, after_end, word(v), v in pdata))
print(f"code-materialised unregistered code addresses: {len(code_refs)}")

strong = [c for c in cands if c[2]]
print(f"data-referenced unregistered code addresses: {len(cands)} ({len(strong)} look like function starts)")

for p in probes:
    i = bisect.bisect_right(known, p) - 1
    print(f"probe 0x{p:08X}: prev known 0x{known[i]:08X}, next known 0x{known[i + 1]:08X}, "
          f"in pdata={p in pdata}, covering pdata={covering_pdata(p)}, "
          f"refs={[hex(x) for x in refs.get(p, [])][:4]}, "
          f"words={' '.join(f'{word(p + k):08X}' for k in range(-8, 16, 4))}")

out = sorted(set(a for a in missing_pdata) | set(c[0] for c in strong))
with open(sys.argv[1] + ".missed.txt", "w") as f:
    for a in out:
        f.write(f"0x{a:08X}\n")
print(f"wrote {len(out)} candidates")
weak = [c for c in cands if not c[2]]
print("weak (not written) sample:", [f"0x{c[0]:08X}:{c[3]:08X}" for c in weak[:12]])
