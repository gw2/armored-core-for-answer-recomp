"""Search the unpacked game image for text (ASCII and UTF-16BE).

Usage: python strs.py [--fa] <regex> [...]     prints address and string
"""
import re
import sys

import gameimg

img = open(gameimg.IMG_PATH, "rb").read()
BASE = 0x82000000
pats = [re.compile(a, re.I) for a in sys.argv[1:]]
for m in re.finditer(rb"[\x20-\x7e]{4,}", img):
    s = m.group().decode()
    if any(p.search(s) for p in pats):
        print(f"{BASE + m.start():08X}  {s}")
for m in re.finditer(rb"(?:\x00[\x20-\x7e]){4,}", img):
    s = m.group().decode("utf-16-be")
    if any(p.search(s) for p in pats):
        print(f"{BASE + m.start():08X}  L\"{s}\"")
