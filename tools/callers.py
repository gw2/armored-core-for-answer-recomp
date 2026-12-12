"""List direct callers (b / bl) of the given function addresses.

Usage: python callers.py <addr-hex> [<addr-hex> ...]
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
for a in range(gameimg.CODE_START, gameimg.CODE_END, 4):
    w = struct.unpack_from(">I", img, a - BASE)[0]
    if w >> 26 != 18:
        continue
    off = w & 0x03FFFFFC
    if off & 0x02000000:
        off -= 0x04000000
    t = (a + off) & 0xFFFFFFFF
    if t in targets:
        f = known[bisect.bisect_right(known, a) - 1]
        kind = "bl" if w & 1 else "b"
        print(f"sub_{t:08X} <- {kind} at {a:08X} in sub_{f:08X}")
