"""Extracts the files of an Xbox 360 STFS package (CON / LIVE / PIRS) into a folder.
   python tools/stfs_extract.py <package> <out folder>   (read-only on the package)
   Small packages only (level 0 hash tables; up to 0x70E4 blocks)."""
import struct, sys, os

BLOCK = 0x1000
NUL = bytes([0])


def main(path, out):
    d = open(path, 'rb').read()
    header_size = struct.unpack('>I', d[0x340:0x344])[0]
    first = (header_size + 0xFFF) & 0xF000
    vd = 0x379
    ft_blocks = struct.unpack('<H', d[vd + 3:vd + 5])[0]
    ft_start = int.from_bytes(d[vd + 5:vd + 8], 'little')
    alloc = struct.unpack('>I', d[vd + 0x1C:vd + 0x20])[0]

    # Block 0 (the file table) of these packages starts two pages after the first hash table's page (measured on real saves);
    # a further hash table sits before every 0xAA data blocks.
    def off(b):
        return first + (2 + b + b // 0xAA) * BLOCK

    def next_block(b):
        t = b // 0xAA
        e = first + (t * 0xAB) * BLOCK + (b % 0xAA) * 0x18
        return int.from_bytes(d[e + 0x15:e + 0x18], 'big')

    ft = b''.join(d[off(ft_start + i):off(ft_start + i) + BLOCK] for i in range(ft_blocks))
    entries = []
    for i in range(len(ft) // 0x40):
        e = ft[i * 0x40:(i + 1) * 0x40]
        name = e[:0x28].split(NUL)[0].decode('ascii', 'replace')
        if not name:
            break
        flags = e[0x28]
        blocks = int.from_bytes(e[0x29:0x2C], 'little')
        start = int.from_bytes(e[0x2F:0x32], 'little')
        parent = struct.unpack('>h', e[0x32:0x34])[0]
        size = struct.unpack('>I', e[0x34:0x38])[0]
        entries.append((name, bool(flags & 0x80), bool(flags & 0x40), blocks, start, parent, size))
    os.makedirs(out, exist_ok=True)

    def full(i):
        n, _, _, _, _, p, _ = entries[i]
        return n if p < 0 or p >= len(entries) else os.path.join(full(p), n)

    for i, (name, isdir, consec, blocks, start, parent, size) in enumerate(entries):
        p = os.path.join(out, full(i))
        if isdir:
            os.makedirs(p, exist_ok=True)
            print('dir ', full(i))
            continue
        os.makedirs(os.path.dirname(p), exist_ok=True)
        data = b''
        b = start
        for k in range(blocks):
            data += d[off(b):off(b) + BLOCK]
            b = b + 1 if consec else next_block(b)
        open(p, 'wb').write(data[:size])
        print('file', full(i), size, 'bytes', 'consecutive' if consec else 'chained')
    print('allocated blocks', alloc, 'file table block', ft_start, 'x', ft_blocks)


main(sys.argv[1], sys.argv[2])
