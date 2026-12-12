"""Armored Core: For Answer: compares Armored Core 4's saves with what For
Answer has after SYSTEM > IMPORT DATA.

Usage: python fa_import_check.py <AC4 00000001 folder> <For Answer 00000001 folder>

Prints the AC schematics of both (name, designer) and says whether every one
of Armored Core 4's is in For Answer's list and whether For Answer has Armored
Core 4's emblem data in its paint data. Exit code 0 = all there.

DESDOC.DAT: 2 bytes version, 2 unknown, 2 bytes number of schematics, then
(from 0x008 in Armored Core 4, 0x148 in For Answer) one record for each, 0x1EB0
and 0x5ED8 bytes; the name is UTF-16 at + 0, the designer at + 0x60.
"""
import os
import struct
import sys


def text(d, at):
    out = ""
    while d[at:at + 2] not in (b"\0\0", b""):
        out += d[at:at + 2].decode("utf-16-be", "replace")
        at += 2
    return out


def schematics(folder, first, size):
    path = os.path.join(folder, "ASSMBLY0000", "DESDOC.DAT")
    if not os.path.exists(path):
        return []
    d = open(path, "rb").read()
    count = struct.unpack_from(">H", d, 4)[0]
    return [(text(d, first + i * size), text(d, first + i * size + 0x60)) for i in range(count)]


def paint(folder):
    path = os.path.join(folder, "PAINT0000", "PAINT.DAT")
    return open(path, "rb").read() if os.path.exists(path) else b""


ac4, fa = sys.argv[1], sys.argv[2]
old, new = schematics(ac4, 0x8, 0x1EB0), schematics(fa, 0x148, 0x5ED8)
print("Armored Core 4:", old)
print("For Answer:    ", new)
missing = [s for s in old if s not in new]
print("schematics:", "all there" if not missing else f"missing {missing}")
a, b = paint(ac4), paint(fa)
same = sum(x == y for x, y in zip(a, b))
print(f"paint data: {len(a)} and {len(b)} bytes, {same} the same")
sys.exit(1 if missing else 0)
