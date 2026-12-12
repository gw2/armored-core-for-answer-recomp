"""Which game's unpacked image the analysis tools read.

Armored Core: For Answer's. A --fa flag on the command line is accepted (the
tools were first written with it) and removed from sys.argv.
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if "--fa" in sys.argv:
    sys.argv.remove("--fa")

IMG_PATH = os.path.join(ROOT, "work", "fa_default.img")
PARTITION = os.path.join(ROOT, "acfa", "generated", "default", "codegen.partition.json")
CODE_START, CODE_END = 0x821B0000, 0x82B8D000


def load():
    img = open(IMG_PATH, "rb").read()
    known = sorted(int(k, 16) for k in json.load(open(PARTITION))["assignments"])
    return img, known
