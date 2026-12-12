"""Dumps a menu layout file (.drb, big-endian).

Layout (all big-endian):
  header "\\0BRD" + 12 zero bytes, then sections: tag (reversed, 4 bytes), size,
  count, 0, data padded to 16 bytes.
  STR   NUL-terminated strings referenced by offset: Shift-JIS in the
        Japanese layouts under menu/, UTF-16BE in the localised ones
  SHAP  count x (type-name STR offset, SHPR offset)   -- what an object draws
  CTRL  count x (type-name STR offset, CTPR offset)   -- how it behaves
  DLGO  count x 32 bytes: name, SHAP offset, CTRL offset, 5 unknown
  DLG   count x 64 bytes: name, SHAP offset, CTRL offset, ..., object count
        (word 8), DLGO offset (word 9), packed size (word 11) ...

usage: drb_dump.py <file.drb> [dialog-name]
"""
import struct
import sys


class Drb:
    def __init__(self, path):
        self.d = d = open(path, "rb").read()
        self.secs = {}
        o = 0x10
        while o < len(d):
            tag = d[o:o + 4][::-1].strip(b"\0").decode()
            size, count = struct.unpack_from(">II", d, o + 4)
            self.secs[tag] = (o + 16, size, count)
            if tag == "END":
                break
            o += 16 + ((size + 15) & ~15)

    def s(self, off):
        base, size, _ = self.secs["STR"]
        if off >= size:
            return f"?{off:X}"
        # UTF-16BE strings (localised builds): most high bytes are zero. (For
        # Answer's files start with a Japanese name, so the first byte is not.)
        if self.d[base] == 0 or sum(self.d[base + i] == 0 for i in range(0, min(size, 400), 2)) > min(size, 400) // 6:
            e = base + off
            while self.d[e:e + 2] != b"\0\0":
                e += 2
            return self.d[base + off:e].decode("utf-16-be", "replace")
        e = self.d.index(b"\0", base + off)
        return self.d[base + off:e].decode("shift-jis", "replace")

    def words(self, sec, off, n):
        return struct.unpack_from(f">{n}I", self.d, self.secs[sec][0] + off)

    def raw(self, sec, off, n):
        b = self.secs[sec][0] + off
        return self.d[b:b + n]

    def dialogs(self):
        _, _, count = self.secs["DLG"]
        for i in range(count):
            yield i, self.words("DLG", i * 64, 16)

    def objects(self, dlg_words):
        count, first = dlg_words[8], dlg_words[9]
        for i in range(count):
            yield i, first + i * 32, self.words("DLGO", first + i * 32, 8)

    def shape(self, shap_off):
        t, p = self.words("SHAP", shap_off, 2)
        return self.s(t), p

    def control(self, ctrl_off):
        t, p = self.words("CTRL", ctrl_off, 2)
        return self.s(t), p

    def next_offset(self, sec, index_sec, off):
        """Length of a parameter block = distance to the next block start."""
        base, size, count = self.secs[index_sec]
        starts = sorted({struct.unpack_from(">I", self.d, base + i * 8 + 4)[0] for i in range(count)})
        for s in starts:
            if s > off:
                return s - off
        return self.secs[sec][1] - off


def main():
    drb = Drb(sys.argv[1])
    want = sys.argv[2] if len(sys.argv) > 2 else None
    out = []
    for i, w in drb.dialogs():
        name = drb.s(w[0])
        if want is None:
            out.append(f"dialog {i} {name!r}: {w[8]} objects, size {w[11] >> 16}x{w[11] & 0xFFFF}")
            continue
        if name != want:
            continue
        out.append(f"dialog {i} {name!r} words: " + " ".join(f"{x:X}" for x in w))
        st, sp = drb.shape(w[1])
        ct, cp = drb.control(w[2])
        out.append(f"  dialog shape {st} control {ct} "
                   f"ctpr={drb.raw('CTPR', cp, drb.next_offset('CTPR', 'CTRL', cp)).hex()}")
        for j, off, o in drb.objects(w):
            st, sp = drb.shape(o[1])
            ct, cp = drb.control(o[2])
            sl = drb.next_offset("SHPR", "SHAP", sp)
            cl = drb.next_offset("CTPR", "CTRL", cp)
            out.append(f"  [{j:2}] {drb.s(o[0])!r} dlgo@{off:X} rest={' '.join(f'{x:X}' for x in o[3:])}")
            out.append(f"       shape {st:12} shpr@{sp:X} {drb.raw('SHPR', sp, sl).hex()}")
            out.append(f"       ctrl  {ct:12} ctpr@{cp:X} {drb.raw('CTPR', cp, cl).hex()}")
    sys.stdout.buffer.write(("\n".join(out) + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
