"""Armored Core: For Answer: put saves copied off an Xbox 360 into one of the
port's player folders.

A console keeps each save as a package (GAMEDAT0000 = game progress No. 1,
ASSMBLY0000 = AC schematics, PAINT0000 = paint data) under
Content\\<profile>\\465307DA\\00000001. This unpacks the packages given into

  <Saved Games>\\Armored Core For Answer\\<profile>\\465307DA\\00000001\\<name>\\...
  <Saved Games>\\Armored Core For Answer\\<profile>\\465307DA\\Headers\\00000001\\<name>.header

Usage: python fa_console_save.py <profile> <package> [<package> ...] [--root <player folder>] [--force]

<profile> is the port's profile folder: B13EBABEBABEBABE is player 1,
B13EBABEBABEBABF player 2, ...BAC0 player 3, ...BAC1 player 4.
A save that is already there is left alone unless --force is given.
The packages are only read.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fa_regulation import TITLE, stfs_files  # noqa: E402


def main():
    args = sys.argv[1:]
    force = "--force" in args
    args = [a for a in args if a != "--force"]
    root = os.path.join(os.environ["USERPROFILE"], "Saved Games", "Armored Core For Answer")
    if "--root" in args:
        i = args.index("--root")
        root = args[i + 1]
        del args[i:i + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    profile, packages = args[0].upper(), args[1:]
    if len(profile) != 16 or any(c not in "0123456789ABCDEF" for c in profile):
        sys.exit("the profile is 16 hex digits, like B13EBABEBABEBABF")
    for path in packages:
        d = open(path, "rb").read()
        if d[:4] not in (b"CON ", b"LIVE", b"PIRS"):
            sys.exit(f"{path}: not an Xbox 360 content package")
        title = d[0x360:0x364].hex().upper()
        content_type = struct.unpack_from(">I", d, 0x344)[0]
        if title != TITLE or content_type != 1:
            sys.exit(f"{path}: not a For Answer save (title {title}, type {content_type})")
        name = os.path.basename(path)
        display = d[0x411:0x411 + 0x100].decode("utf-16-be").split("\0")[0]
        content = os.path.join(root, profile, TITLE, "00000001", name)
        headers = os.path.join(root, profile, TITLE, "Headers", "00000001")
        if os.path.exists(content) and not force:
            print(f"{name}: already there for {profile}, left alone")
            continue
        os.makedirs(content, exist_ok=True)
        os.makedirs(headers, exist_ok=True)
        files = stfs_files(d)
        for fname, data in files:
            open(os.path.join(content, fname), "wb").write(data)
        # The SDK's record of a save: device 1, content type 1, the name shown (UTF-16BE, 128 characters),
        # the file name (42 bytes), flags, the title.
        header = struct.pack(">II", 1, 1) + display.encode("utf-16-be").ljust(0x100, b"\0")[:0x100]
        header += name.encode("ascii").ljust(0x2A, b"\0") + b"\0\0" + bytes.fromhex("d8000000") + bytes(8)
        header += bytes.fromhex(TITLE) + bytes(4)
        open(os.path.join(headers, name + ".header"), "wb").write(header)
        print(f"{name}: '{display}' ({', '.join(n for n, _ in files)}) installed for {profile}")


if __name__ == "__main__":
    main()
