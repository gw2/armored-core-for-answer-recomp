"""List / extract / rebuild BND3 archives of FromSoftware's Xbox 360 games (big-endian, format 0xE4).

Header (0x20 bytes): "BND3" + 8-char version, format byte, big-endian flag,
2 unknown bytes, file count (u32), 12 more bytes.
Entry (0x18 bytes, format 0xE4): flags byte (0xC0 = zlib-compressed) + 3 zero,
stored size, data offset, id, name offset, uncompressed size.

usage:
  bnd3.py list <archive>
  bnd3.py extract <archive> <out-dir>
"""
import os
import struct
import sys
import zlib


class Entry:
    def __init__(self, flags, eid, name, data):
        self.flags, self.id, self.name, self.data = flags, eid, name, data


class Bnd3:
    def __init__(self, raw):
        if raw[:4] != b"BND3":
            raise ValueError("not a BND3 archive")
        self.header = bytes(raw[:0x20])
        self.format = raw[0x0C]
        (count,) = struct.unpack_from(">I", raw, 0x10)
        self.entries = []
        for i in range(count):
            flags, stored, off, eid, name_off, size = struct.unpack_from(">B3xIIIII", raw, 0x20 + i * 0x18)
            end = raw.index(b"\0", name_off)
            name = raw[name_off:end].decode("shift-jis")
            data = raw[off:off + stored]
            if flags & 0x80 or (flags & 0x40 and stored != size):
                try:
                    data = zlib.decompress(data)
                except zlib.error:
                    pass
            self.entries.append(Entry(flags, eid, name, data))
        self.raw_flags_note = None

    def build(self):
        count = len(self.entries)
        names = b""
        name_offs = []
        table_end = 0x20 + count * 0x18
        for e in self.entries:
            name_offs.append(table_end + len(names))
            names += e.name.encode("shift-jis") + b"\0"
        data_start = (table_end + len(names) + 15) & ~15
        blobs, pos = [], data_start
        rows = []
        for e, name_off in zip(self.entries, name_offs):
            stored = zlib.compress(e.data, 9) if e.flags & 0x80 else e.data
            rows.append(struct.pack(">B3xIIIII", e.flags, len(stored), pos, e.id, name_off, len(e.data)))
            blobs.append(stored + b"\0" * (-len(stored) % 16))
            pos += len(blobs[-1])
        out = bytearray(self.header)
        struct.pack_into(">I", out, 0x10, count)
        out += b"".join(rows) + names
        out += b"\0" * (data_start - len(out))
        out += b"".join(blobs)
        return bytes(out)


def main():
    cmd, path = sys.argv[1], sys.argv[2]
    bnd = Bnd3(open(path, "rb").read())
    if cmd == "list":
        print(f"format {bnd.format:#x}, {len(bnd.entries)} entries, header {bnd.header.hex()}")
        for e in bnd.entries:
            print(f"  id {e.id:4} flags {e.flags:#04x} size {len(e.data):8}  {e.name}")
    elif cmd == "extract":
        out = sys.argv[3]
        os.makedirs(out, exist_ok=True)
        for e in bnd.entries:
            dest = os.path.join(out, os.path.basename(e.name.replace("\\", "/")))
            open(dest, "wb").write(e.data)
            print(dest, len(e.data))


if __name__ == "__main__":
    main()
