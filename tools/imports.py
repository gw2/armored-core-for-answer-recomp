"""Pair the two games' wrappers around system imports (XamInputGetState and so
on). The wrappers are too small to match by their code, but each one's import
has a name in the generated code.

Usage: python imports.py [name-filter]    AC4 wrapper -> For Answer wrapper, import name
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def wrappers(proj):
    """import name -> [functions that call it]"""
    out = {}
    for path in glob.glob(os.path.join(ROOT, proj, "generated", "default", f"{proj}_recomp.*.cpp")):
        cur = None
        for line in open(path, errors="replace"):
            m = re.match(r"(?:PPC_FUNC_IMPL|DEFINE_REX_FUNC|REX_FUNC)\w*\((?:__imp__)?(sub_[0-9A-F]{8})\)", line)
            if m:
                cur = m.group(1)
                continue
            m = re.search(r"__imp__([A-Za-z_][A-Za-z0-9_]*)\(ctx, base\)", line)
            if m and cur and not m.group(1).startswith("sub_"):
                out.setdefault(m.group(1), [])
                if cur not in out[m.group(1)]:
                    out[m.group(1)].append(cur)
    return out


a, b = wrappers("ac4"), wrappers("acfa")
flt = sys.argv[1].lower() if len(sys.argv) > 1 else ""
for name in sorted(a):
    if flt in name.lower():
        print(f"{name:40} {', '.join(a[name]):30} -> {', '.join(b.get(name, ['?']))}")
