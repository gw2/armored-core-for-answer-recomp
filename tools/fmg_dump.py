"""Dumps a FromSoftware FMG text table (big-endian, Xbox 360) as "id<TAB>text".

usage: fmg_dump.py <file.fmg> [substring-filter]
"""
import struct
import sys


def read_fmg(path):
    data = open(path, "rb").read()
    # header: u8 0, u8 bigendian(1), u8 version, u8 0, u32 filesize, u8 1, ...
    big = data[1] != 0 or struct.unpack_from(">I", data, 4)[0] == len(data)
    e = ">" if big else "<"
    group_count, string_count, offsets_off = struct.unpack_from(e + "III", data, 0x0C)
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
            text = data[off:end].decode("utf-16-be" if big else "utf-16-le", "replace")
            entries[first_id + i] = text
    return entries


if __name__ == "__main__":
    needle = sys.argv[2].lower() if len(sys.argv) > 2 else None
    for key, text in sorted(read_fmg(sys.argv[1]).items()):
        if needle and needle not in text.lower():
            continue
        sys.stdout.buffer.write(f"{key}\t{text!r}\n".encode("utf-8"))
