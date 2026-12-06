"""Armored Core: For Answer: print texts from a text table (.fmg) inside an
archive, as "id<TAB>hex id<TAB>text".

Usage: python fa_fmg.py <table> [filter ...]
  <table>   dialog | menu | linehelp | patchdialog | patchmenu  (the English ones in bind/boot.bnd),
            or <archive>:<name ending>
  filters   a number or a range lo-hi selects ids; anything else is looked for in the text
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fa_bnd import FaBnd  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEP = chr(92)
SHORT = {n: (os.path.join(ROOT, "game_fa", "bind", "boot.bnd"), SEP.join(["us", "text", "menu", f]))
         for n, f in (("dialog", "dialog.fmg"), ("menu", "menu.fmg"), ("linehelp", "linehelp_xbox.fmg"),
                      ("patchdialog", "patchdialog.fmg"), ("patchmenu", "patchmenu.fmg"))}


def read_fmg(data):
    big = data[1] != 0 or struct.unpack_from(">I", data, 4)[0] == len(data)
    e = ">" if big else "<"
    group_count, _, offsets_off = struct.unpack_from(e + "III", data, 0x0C)
    entries = {}
    pos = 0x1C
    for _ in range(group_count):
        first_index, first_id, last_id = struct.unpack_from(e + "III", data, pos)
        pos += 12
        for i in range(last_id - first_id + 1):
            (off,) = struct.unpack_from(e + "I", data, offsets_off + 4 * (first_index + i))
            if off == 0:
                continue
            end = off
            while data[end:end + 2] != b"\0\0":
                end += 2
            entries[first_id + i] = data[off:end].decode("utf-16-be" if big else "utf-16-le", "replace")
    return entries


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    which = sys.argv[1]
    archive, suffix = SHORT[which] if which in SHORT else which.rsplit(":", 1)
    entry = FaBnd(open(archive, "rb").read()).find(suffix)
    if entry is None:
        sys.exit(f"no {suffix} in {archive}")
    texts = read_fmg(entry.data)
    ranges, words = [], []
    for f in sys.argv[2:]:
        parts = f.split("-")
        if all(p.isdigit() for p in parts) and 1 <= len(parts) <= 2:
            ranges.append((int(parts[0]), int(parts[-1])))
        else:
            words.append(f.lower())
    for key in sorted(texts):
        text = texts[key]
        if (not ranges and not words) or any(lo <= key <= hi for lo, hi in ranges) or any(w in text.lower() for w in words):
            print(f"{key}\t{key:#x}\t{text!r}")


if __name__ == "__main__":
    main()
