"""List / extract / rebuild Armored Core: For Answer BND3 archives (big-endian,
formats 0x24 and 0x2C: no file ids).

Header (0x20 bytes): "BND3" + 8-char version ("JP100"), format byte, 3 bytes,
file count (u32), end of the name table (u32), 8 zero bytes.
Entry (0x14 bytes): flags byte (bit 0 = zlib-compressed) + 3 zero, stored
size, data offset, name offset, uncompressed size.

usage:
  fa_bnd.py list <archive> [name-filter]
  fa_bnd.py extract <archive> <out-dir> [name-filter ...]
  fa_bnd.py tree <archive> <out-dir> [name-filter ...]     extract, keeping folders
  fa_bnd.py check <archive>           rebuild in memory and compare the contents
"""
import os
import struct
import sys
import zlib


class Entry:
    def __init__(self, flags, name, data, stored=None):
        self.flags, self.name, self.data, self.stored = flags, name, data, stored


class FaBnd:
    def __init__(self, raw):
        if raw[:4] != b"BND3":
            raise ValueError("not a BND3 archive")
        self.header = bytes(raw[:0x20])
        self.format = raw[0x0C]
        if self.format not in (0x24, 0x2C):
            raise ValueError(f"format {self.format:#x} is not a For Answer archive")
        (count,) = struct.unpack_from(">I", raw, 0x10)
        self.entries = []
        for i in range(count):
            flags, stored, off, name_off, size = struct.unpack_from(">B3xIIII", raw, 0x20 + i * 0x14)
            end = raw.index(b"\0", name_off)
            name = raw[name_off:end].decode("shift-jis", errors="replace")
            blob = raw[off:off + stored]
            data = zlib.decompress(blob) if flags & 1 else blob
            if len(data) != size:
                raise ValueError(f"{name}: size {len(data)} but the table says {size}")
            self.entries.append(Entry(flags, name, data, blob))

    def find(self, name):
        name = name.lower()
        for e in self.entries:
            if e.name.lower().endswith(name):
                return e
        return None

    def build(self):
        """Entries whose data was not touched keep their stored bytes."""
        count = len(self.entries)
        names = b""
        name_offs = []
        table_end = 0x20 + count * 0x14
        for e in self.entries:
            name_offs.append(table_end + len(names))
            names += e.name.encode("shift-jis") + b"\0"
        names_end = table_end + len(names)
        data_start = (names_end + 15) & ~15
        blobs, pos, rows = [], data_start, []
        for e, name_off in zip(self.entries, name_offs):
            stored = e.stored
            if stored is None:
                stored = zlib.compress(e.data, 9) if e.flags & 1 else e.data
            rows.append(struct.pack(">B3xIIII", e.flags, len(stored), pos, name_off, len(e.data)))
            blobs.append(stored + b"\0" * (-len(stored) % 16))
            pos += len(blobs[-1])
        out = bytearray(self.header)
        struct.pack_into(">II", out, 0x10, count, names_end)
        out += b"".join(rows) + names
        out += b"\0" * (data_start - len(out))
        out += b"".join(blobs)
        return bytes(out)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    cmd, path = sys.argv[1], sys.argv[2]
    raw = open(path, "rb").read()
    bnd = FaBnd(raw)
    if cmd == "list":
        flt = [f.lower() for f in sys.argv[3:]]
        print(f"format {bnd.format:#x}, {len(bnd.entries)} entries, header {bnd.header.hex()}")
        for e in bnd.entries:
            if not flt or any(f in e.name.lower() for f in flt):
                print(f"  flags {e.flags:#04x} size {len(e.data):9}  {e.name}")
    elif cmd in ("extract", "tree"):
        out = sys.argv[3]
        flt = [f.lower() for f in sys.argv[4:]]
        os.makedirs(out, exist_ok=True)
        for e in bnd.entries:
            if flt and not any(f in e.name.lower() for f in flt):
                continue
            # "tree" keeps the archive's folders (needed when two files share a name)
            rel = e.name.replace("\\", "/").lstrip("/")
            dest = os.path.join(out, rel if cmd == "tree" else os.path.basename(rel))
            os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
            open(dest, "wb").write(e.data)
            print(dest, len(e.data))
    elif cmd == "check":
        again = FaBnd(bnd.build())
        same = len(again.entries) == len(bnd.entries) and all(
            a.name == b.name and a.data == b.data and a.flags == b.flags
            for a, b in zip(again.entries, bnd.entries))
        print("rebuild", "identical file" if bnd.build() == raw else
              ("same contents, different layout" if same else "DIFFERS"))


if __name__ == "__main__":
    main()
