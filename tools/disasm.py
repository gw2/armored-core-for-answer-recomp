"""Disassemble a range of the unpacked game image.

Usage: python disasm.py <start-hex> [length-hex | end-hex] [--calls]
  --calls  only print branch-and-link instructions and string/data references
Annotates function starts (from the codegen partition file), lis+addi/ori
addresses, and any ASCII string those addresses point at.
"""
import json
import os
import struct
import sys

import capstone

import gameimg

ROOT = gameimg.ROOT
IMG = open(gameimg.IMG_PATH, "rb").read()
BASE = 0x82000000
KNOWN = set(int(k, 16) for k in json.load(
    open(gameimg.PARTITION))["assignments"])


def cstr(addr):
    off = addr - BASE
    if not (0 <= off < len(IMG)):
        return None
    end = IMG.find(b"\0", off, off + 120)
    s = IMG[off:end]
    if len(s) >= 4 and all(32 <= c < 127 for c in s):
        return s.decode()
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    only_calls = "--calls" in sys.argv
    start = int(args[0], 16)
    n = int(args[1], 16) if len(args) > 1 else 0x100
    end = n if n > start else start + n
    md = capstone.Cs(capstone.CS_ARCH_PPC, capstone.CS_MODE_32 | capstone.CS_MODE_BIG_ENDIAN)
    lis = {}
    for a in range(start, end, 4):
        raw = IMG[a - BASE:a - BASE + 4]
        w = struct.unpack(">I", raw)[0]
        ins = next(md.disasm(raw, a), None)
        text = f"{ins.mnemonic} {ins.op_str}" if ins else f".long 0x{w:08X}"
        note = ""
        op, rd, ra, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm
        if op == 15 and ra == 0:
            lis[rd] = imm << 16
        elif op == 14 and ra in lis:
            v = (lis[ra] + simm) & 0xFFFFFFFF
            lis[rd] = v
            s = cstr(v)
            note = f"  ; 0x{v:08X}" + (f' "{s}"' if s else "")
        elif op == 24 and rd in lis:
            v = lis[rd] | imm
            s = cstr(v)
            note = f"  ; 0x{v:08X}" + (f' "{s}"' if s else "")
        elif op in (32, 34, 36, 38, 40, 44, 48, 50) and ra in lis:
            note = f"  ; [0x{(lis[ra] + simm) & 0xFFFFFFFF:08X}]"
        is_call = op == 18 and (w & 1)
        if a in KNOWN:
            print(f"\n; ---- sub_{a:08X} ----")
        if only_calls and not (is_call or note):
            continue
        print(f"{a:08X}  {text}{note}")


if __name__ == "__main__":
    main()
