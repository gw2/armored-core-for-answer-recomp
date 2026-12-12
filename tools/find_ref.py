"""Find code that forms the given addresses with a lis/addi (or lis/ori) pair,
and data words equal to them.

Usage: python find_ref.py <addr-hex> [<addr-hex> ...]
"""
import bisect
import json
import os
import struct
import sys

import gameimg

ROOT = gameimg.ROOT
img = open(gameimg.IMG_PATH, "rb").read()
BASE = 0x82000000
known = sorted(int(k, 16) for k in json.load(
    open(gameimg.PARTITION))["assignments"])
targets = {int(a, 16) for a in sys.argv[1:]}
CODE_START, CODE_END = gameimg.CODE_START, gameimg.CODE_END


def word(a):
    return struct.unpack_from(">I", img, a - BASE)[0]


for a in range(CODE_START, CODE_END, 4):
    w = word(a)
    if w >> 26 != 15 or (w >> 16) & 0x1F != 0:  # lis rD, imm
        continue
    reg = (w >> 21) & 0x1F
    hi = (w & 0xFFFF) << 16
    for b in range(a + 4, min(a + 4 * 12, CODE_END), 4):
        v = word(b)
        op, rd, ra = v >> 26, (v >> 21) & 0x1F, (v >> 16) & 0x1F
        imm = v & 0xFFFF
        if op == 14 and ra == reg:  # addi
            t = (hi + (imm - 0x10000 if imm & 0x8000 else imm)) & 0xFFFFFFFF
            if t in targets:
                f = known[bisect.bisect_right(known, b) - 1]
                print(f"{t:08X} formed at {b:08X} in sub_{f:08X}")
        elif op == 24 and rd == reg:  # ori (rS is in the rD field)
            t = hi | imm
            if t in targets:
                f = known[bisect.bisect_right(known, b) - 1]
                print(f"{t:08X} formed at {b:08X} in sub_{f:08X}")
        # stop following once the register is overwritten by another lis
        if op == 15 and rd == reg:
            break

for o in range(0, len(img) - 4, 4):
    if struct.unpack_from(">I", img, o)[0] in targets:
        print(f"{struct.unpack_from('>I', img, o)[0]:08X} stored at {BASE + o:08X}")
