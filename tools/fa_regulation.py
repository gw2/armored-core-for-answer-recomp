"""Armored Core: For Answer: put a regulation update where the port's game looks
for it.

On the console the regulation updates (1.10 ... 1.40) came from Xbox Live and
were kept as a save, "Regulations Data vX.XX" (content REGULAT0000 of title
465307DA, holding REGU.DAT). This takes such a package, as copied off a
console (or a .zip holding it), and unpacks it into the port's player folder
the way the SDK keeps saves:

  <Saved Games>\\Armored Core For Answer\\<profile>\\465307DA\\00000001\\REGULAT0000\\REGU.DAT ...
  <Saved Games>\\Armored Core For Answer\\<profile>\\465307DA\\Headers\\00000001\\REGULAT0000.header

Usage: python fa_regulation.py <package file or .zip> [player folder]
"""
import io
import os
import struct
import sys
import zipfile

TITLE = "465307DA"
BLOCK = 0x1000


def read_package(path):
    data = open(path, "rb").read()
    if data[:2] == b"PK":
        z = zipfile.ZipFile(io.BytesIO(data))
        names = [n for n in z.namelist() if n.upper().endswith("REGULAT0000")]
        if not names:
            sys.exit("no REGULAT0000 package in the zip")
        data = z.read(names[0])
    if data[:4] not in (b"CON ", b"LIVE", b"PIRS"):
        sys.exit("not an Xbox 360 content package")
    return data


def stfs_files(d):
    """(name, bytes) of every file in an STFS package (read-only layout, consecutive or chained blocks)."""
    header_size = struct.unpack_from(">I", d, 0x340)[0]
    base = (header_size + 0xFFF) & ~0xFFF
    shift = 0 if d[0x37B] & 1 else 1   # block separation flag: 1 hash table per level (0) or 2 (1)
    table_blocks = struct.unpack_from("<H", d, 0x37C)[0]
    table_block = int.from_bytes(d[0x37E:0x381], "little")

    def block_offset(n):
        # data blocks are interleaved with hash tables: one (or two) after every 170 blocks, and more above
        per = 1 << shift
        adjust = (n // 170 + 1) * per
        if n >= 170:
            adjust += (n // (170 * 170) + 1) * per
        if n >= 170 * 170:
            adjust += per
        return base + (n + adjust) * BLOCK

    def next_block(n):
        per = 1 << shift
        table = base + ((n // 170) * (170 + per) + (per * ((n // (170 * 170)) + (1 if n >= 170 else 0)) if n >= 170 else 0)) * BLOCK
        entry = table + (n % 170) * 0x18
        return int.from_bytes(d[entry + 0x15:entry + 0x18], "big")

    out = []
    for t in range(table_blocks):
        tb = block_offset(table_block + t)
        for i in range(BLOCK // 0x40):
            e = d[tb + i * 0x40:tb + (i + 1) * 0x40]
            if not e[0]:
                continue
            name_len = e[0x28] & 0x3F
            if e[0x28] & 0x80:      # a folder
                continue
            name = e[:name_len].decode("ascii", "replace")
            consecutive = bool(e[0x28] & 0x40)
            start = int.from_bytes(e[0x2F:0x32], "little")
            size = struct.unpack_from(">I", e, 0x34)[0]
            buf = bytearray()
            n = start
            while len(buf) < size:
                o = block_offset(n)
                buf += d[o:o + BLOCK]
                n = n + 1 if consecutive else next_block(n)
            out.append((name, bytes(buf[:size])))
    return out


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    d = read_package(sys.argv[1])
    display = d[0x411:0x411 + 0x100].decode("utf-16-be").split("\0")[0]
    title = d[0x360:0x364].hex().upper()
    content_type = struct.unpack_from(">I", d, 0x344)[0]
    if title != TITLE or content_type != 1:
        sys.exit(f"this is not a For Answer save package (title {title}, type {content_type})")
    files = stfs_files(d)
    if not any(n.upper() == "REGU.DAT" for n, _ in files):
        sys.exit("the package has no REGU.DAT")

    root = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        os.environ["USERPROFILE"], "Saved Games", "Armored Core For Answer")
    profiles = [p for p in os.listdir(root) if len(p) == 16 and all(c in "0123456789ABCDEFabcdef" for c in p)]
    if not profiles:
        sys.exit(f"no profile folder in {root}: start the game once first")
    for profile in profiles:
        content = os.path.join(root, profile, TITLE, "00000001", "REGULAT0000")
        headers = os.path.join(root, profile, TITLE, "Headers", "00000001")
        os.makedirs(content, exist_ok=True)
        os.makedirs(headers, exist_ok=True)
        for name, data in files:
            open(os.path.join(content, name), "wb").write(data)
        # The SDK's record of a save: device 1, content type 1, the name shown (UTF-16BE, 128 characters),
        # the file name (42 bytes), flags, the title.
        header = struct.pack(">II", 1, 1) + display.encode("utf-16-be").ljust(0x100, b"\0")[:0x100]
        header += b"REGULAT0000".ljust(0x2A, b"\0") + b"\0\0" + bytes.fromhex("d8000000") + bytes(8)
        header += bytes.fromhex(TITLE) + bytes(4)
        open(os.path.join(headers, "REGULAT0000.header"), "wb").write(header)
        print(f"installed '{display}' ({', '.join(n for n, _ in files)}) for profile {profile}")


if __name__ == "__main__":
    main()
