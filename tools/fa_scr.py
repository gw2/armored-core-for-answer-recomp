"""Armored Core: For Answer: where a script call ends up in the game's code.

The game registers each script method ("Scr_SetFocus") with the function that
performs it. This finds the registration and prints the function's address.

Usage: python fa_scr.py <Scr_Name> [...]
"""
import os
import re
import struct
import subprocess
import sys

sys.argv.insert(1, "--fa")
import gameimg  # noqa: E402

img = open(gameimg.IMG_PATH, "rb").read()
BASE = 0x82000000


def word(a):
    return struct.unpack_from(">I", img, a - BASE)[0]


def find_all(name):
    raw = name.encode() + b"\0"
    out, pos = [], img.find(raw)
    while pos >= 0:
        if img[pos - 1] == 0:
            out.append(BASE + pos)
        pos = img.find(raw, pos + 1)
    return out


for name in sys.argv[2:]:
    for addr in find_all(name):
        hi, lo = (addr + 0x8000) >> 16, addr & 0xFFFF
        # addi r5, r11, lo  preceded within a few instructions by lis r11, hi
        for a in range(gameimg.CODE_START, gameimg.CODE_END, 4):
            w = word(a)
            if w >> 26 == 14 and (w & 0xFFFF) == lo and ((w >> 21) & 31) == 5:
                src = (w >> 16) & 31
                ok = any(word(a - 4 * k) == (0x3C000000 | src << 21 | (hi & 0xFFFF)) for k in range(1, 6))
                if not ok:
                    continue
                # the function pointer is the value given to r4 nearby: addi r4, rX, imm after lis rX
                target = None
                for b in range(a - 24, a + 28, 4):
                    v = word(b)
                    if v >> 26 == 14 and ((v >> 21) & 31) == 4:
                        s2 = (v >> 16) & 31
                        for k in range(1, 8):
                            u = word(b - 4 * k)
                            if u >> 26 == 15 and ((u >> 21) & 31) == s2:
                                imm = v & 0xFFFF
                                target = ((u & 0xFFFF) << 16) + (imm - 0x10000 if imm & 0x8000 else imm)
                                break
                if target is None:
                    continue
                target &= 0xFFFFFFFF
                if gameimg.CODE_START <= target < gameimg.CODE_END:
                    print(f"{name}: registered at {a:08X} -> function {target:08X}")
                else:
                    # a descriptor {x, function}
                    print(f"{name}: registered at {a:08X} -> descriptor {target:08X} = "
                          f"{word(target):08X} {word(target + 4):08X}")
