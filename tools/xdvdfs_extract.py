"""Minimal XDVDFS (Xbox / Xbox 360 disc image) lister and extractor.

Usage:
    python xdvdfs_extract.py <image.iso> list
    python xdvdfs_extract.py <image.iso> extract <out_dir> [name-filter ...]

With filters, only files whose path contains one of the filters
(case-insensitive) are extracted. Without filters, everything is.
"""
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
# Game partition offsets: plain XISO, XGD2, XGD3, XGD1
BASES = (0, 0xFD90000, 0x2080000, 0x18300000)


def find_base(f):
    for base in BASES:
        f.seek(base + 32 * SECTOR)
        if f.read(len(MAGIC)) == MAGIC:
            return base
    raise SystemExit("No XDVDFS volume descriptor found")


def walk(f, base, sector, size, prefix=""):
    """Yield (path, sector, size, is_dir) for every entry under a directory."""
    if size == 0:
        return
    f.seek(base + sector * SECTOR)
    table = f.read(size)
    stack = [0]
    seen = set()
    while stack:
        off = stack.pop()
        if off in seen or off + 14 > len(table):
            continue
        seen.add(off)
        left, right, esector, esize, attrs, nlen = struct.unpack_from("<HHIIBB", table, off)
        if left == 0xFFFF:
            continue
        name = table[off + 14:off + 14 + nlen].decode("latin-1")
        path = prefix + name
        is_dir = bool(attrs & 0x10)
        yield path, esector, esize, is_dir
        if is_dir:
            yield from walk(f, base, esector, esize, path + "/")
        if left:
            stack.append(left * 4)
        if right:
            stack.append(right * 4)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    image, mode = sys.argv[1], sys.argv[2]
    with open(image, "rb") as f:
        base = find_base(f)
        f.seek(base + 32 * SECTOR + 20)
        root_sector, root_size = struct.unpack("<II", f.read(8))
        entries = sorted(walk(f, base, root_sector, root_size))
        if mode == "list":
            print(f"# partition base 0x{base:X}, {len(entries)} entries")
            for path, _, size, is_dir in entries:
                print(f"{'<DIR>' if is_dir else size:>12}  {path}")
            return
        if mode != "extract" or len(sys.argv) < 4:
            raise SystemExit(__doc__)
        out = sys.argv[3]
        filters = [a.lower() for a in sys.argv[4:]]
        for path, sector, size, is_dir in entries:
            if is_dir:
                continue
            if filters and not any(x in path.lower() for x in filters):
                continue
            dest = os.path.join(out, *path.split("/"))
            os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
            f.seek(base + sector * SECTOR)
            remaining = size
            with open(dest, "wb") as o:
                while remaining:
                    chunk = f.read(min(remaining, 1 << 22))
                    if not chunk:
                        raise SystemExit(f"Unexpected end of image in {path}")
                    o.write(chunk)
                    remaining -= len(chunk)
            print(f"extracted {size:>12}  {path}")


if __name__ == "__main__":
    main()
