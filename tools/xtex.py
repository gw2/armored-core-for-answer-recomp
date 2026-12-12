"""Xbox 360 texture helpers for the XPR2 bundles: untile + DXT decode/encode (no external libraries)."""
import struct, zlib

# The Xbox 360 GPU's 2D tiled texture layout. The address calculation is the one long known from the XDK's XGAddress2DTiledOffset,
# as published in the public-domain crunch library (BinomialLLC/crunch, inc/crn_decomp.h) and used by Xenia (BSD); it is listed in
# CREDITS.md.
def tiled_offset(x, y, width, log2_bpp):
    width = (width + 31) & ~31
    macro = ((x >> 5) + (y >> 5) * (width >> 5)) << (log2_bpp + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bpp
    off = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return ((off & ~0x1FF) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F)

def swap16(b):
    a = bytearray(b)
    a[0::2], a[1::2] = b[1::2], b[0::2]
    return bytes(a)

def untile_blocks(data, wb, hb, bsize):
    lb = {8: 3, 16: 4}[bsize]
    out = bytearray(wb * hb * bsize)
    for y in range(hb):
        for x in range(wb):
            o = tiled_offset(x, y, wb, lb)
            out[(y * wb + x) * bsize:(y * wb + x + 1) * bsize] = data[o:o + bsize]
    return bytes(out)

def tile_blocks(lin, wb, hb, bsize, total):
    lb = {8: 3, 16: 4}[bsize]
    out = bytearray(total)
    for y in range(hb):
        for x in range(wb):
            o = tiled_offset(x, y, wb, lb)
            out[o:o + bsize] = lin[(y * wb + x) * bsize:(y * wb + x + 1) * bsize]
    return bytes(out)

def c565(v):
    r = (v >> 11) & 31; g = (v >> 5) & 63; b = v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))

def dxt_color(block8):
    c0, c1, bits = struct.unpack("<HHI", block8)
    p0, p1 = c565(c0), c565(c1)
    if c0 > c1:
        pal = [p0, p1, tuple((2 * a + b) // 3 for a, b in zip(p0, p1)), tuple((a + 2 * b) // 3 for a, b in zip(p0, p1))]
    else:
        pal = [p0, p1, tuple((a + b) // 2 for a, b in zip(p0, p1)), (0, 0, 0)]
    return [pal[(bits >> (2 * i)) & 3] for i in range(16)]

def dxt5_alpha(block8):
    a0, a1 = block8[0], block8[1]
    bits = int.from_bytes(block8[2:8], "little")
    if a0 > a1:
        pal = [a0, a1] + [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
    else:
        pal = [a0, a1] + [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255]
    return [pal[(bits >> (3 * i)) & 7] for i in range(16)]

def decode(lin, w, h, fmt):
    """fmt 'dxt1' | 'dxt3' | 'dxt5' -> RGBA bytes (w*h*4)."""
    bsize = 8 if fmt == "dxt1" else 16
    wb, hb = w // 4, h // 4
    out = bytearray(w * h * 4)
    for by in range(hb):
        for bx in range(wb):
            blk = lin[(by * wb + bx) * bsize:(by * wb + bx + 1) * bsize]
            if fmt == "dxt1":
                col = dxt_color(blk); al = [255] * 16
            elif fmt == "dxt3":
                col = dxt_color(blk[8:16])
                al = []
                for i in range(16):
                    n = (blk[i // 2] >> (4 * (i & 1))) & 15
                    al.append(n * 17)
            else:
                col = dxt_color(blk[8:16]); al = dxt5_alpha(blk[0:8])
            for i in range(16):
                px, py = bx * 4 + (i & 3), by * 4 + (i >> 2)
                o = (py * w + px) * 4
                out[o:o + 3] = bytes(col[i]); out[o + 3] = al[i]
    return bytes(out)

def write_png(path, rgba, w, h):
    raw = b"".join(b"\0" + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))

FMT = {0x12: "dxt1", 0x13: "dxt3", 0x14: "dxt5"}
def textures(xpr):
    cnt = struct.unpack(">I", xpr[12:16])[0]
    hdr = struct.unpack(">I", xpr[4:8])[0] + 12   # (data starts after the 12-byte preamble too)
    res = []
    for i in range(cnt):
        tag, off, sz, nm = struct.unpack(">4sIII", xpr[16 + i * 16:32 + i * 16])
        w = struct.unpack(">13I", xpr[off:off + 52])
        d1, d2 = w[11], w[12]
        fmt = FMT.get(d1 & 0x3f)
        width = (d2 & 0x1fff) + 1; height = ((d2 >> 13) & 0x1fff) + 1
        base = (d1 >> 12) << 12
        res.append(dict(i=i, off=off, fmt=fmt, w=width, h=height, base=base, hdr=hdr, d1=d1))
    return res
