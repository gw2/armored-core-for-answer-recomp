"""Find "li rN, <value>" instructions (and data words) for the given values.

Useful for locating code that uses a message id or other small constant.

Usage: python find_imm.py <value> [<value> ...]   (decimal, or 0x-prefixed hex)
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
values = {int(a, 0) for a in sys.argv[1:]}
for a in range(gameimg.CODE_START, gameimg.CODE_END, 4):
    w = struct.unpack_from(">I", img, a - BASE)[0]
    # addi rD, 0, imm  (li)
    if w >> 26 == 14 and (w >> 16) & 0x1F == 0 and (w & 0xFFFF) in values:
        f = known[bisect.bisect_right(known, a) - 1]
        print(f"li r{(w >> 21) & 0x1F}, {w & 0xFFFF} at {a:08X} in sub_{f:08X}")
