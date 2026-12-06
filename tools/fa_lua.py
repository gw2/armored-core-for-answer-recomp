"""Print a For Answer scene script (scene.bnd, extracted with fa_bnd.py tree)
without the helper functions every script starts with and without blank lines.

Usage: python fa_lua.py <file.lua> [--all]
"""
import sys

text = open(sys.argv[1], "rb").read().decode("shift-jis", "replace")
lines = [l.rstrip() for l in text.splitlines() if l.strip()]
if "--all" not in sys.argv:
    # the shared prelude ends with Sys_DbgAssert
    for i, l in enumerate(lines):
        if l.startswith("function Sys_DbgAssert"):
            lines = lines[i + 5:]
            break
    lines = [l for l in lines if "Scr_ImportRuntimeClass" not in l]
print("\n".join(lines))
