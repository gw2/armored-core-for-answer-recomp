"""Print the key header facts of an Xbox 360 XEX2 executable."""
import struct
import sys


def main():
    data = open(sys.argv[1], "rb").read()
    magic, mod_flags, pe_off, _, sec_off, count = struct.unpack_from(">4sIIIII", data, 0)
    print(f"magic={magic!r} module_flags=0x{mod_flags:X} pe_data_offset=0x{pe_off:X} "
          f"security_offset=0x{sec_off:X} optional_headers={count}")
    hdrs = {}
    for i in range(count):
        key, val = struct.unpack_from(">II", data, 24 + i * 8)
        hdrs[key] = val
    for key, val in sorted(hdrs.items()):
        print(f"  opt 0x{key:08X} -> 0x{val:08X}")

    if 0x00010100 in hdrs:
        print(f"entry_point=0x{hdrs[0x00010100]:08X}")
    if 0x00010201 in hdrs:
        print(f"image_base=0x{hdrs[0x00010201]:08X}")
    if 0x00040006 in hdrs:
        o = hdrs[0x00040006]
        media, ver, base_ver, title, plat, exe_t, disc, discs = struct.unpack_from(">IIIIBBBB", data, o)
        print(f"title_id={title:08X} media_id={media:08X} version=0x{ver:08X} "
              f"base_version=0x{base_ver:08X} disc={disc}/{discs}")
    if 0x000003FF in hdrs:
        o = hdrs[0x000003FF]
        size, enc, comp = struct.unpack_from(">IHH", data, o)
        print(f"encryption={['none', 'normal'][enc] if enc < 2 else enc} "
              f"compression={['none', 'basic', 'normal(LZX)', 'delta'][comp] if comp < 4 else comp}")
    if 0x000183FF in hdrs:
        o = hdrs[0x000183FF]
        size = struct.unpack_from(">I", data, o)[0]
        print(f"original_name={data[o + 4:o + 4 + size].split(b'\\0')[0].decode('latin-1')}")
    if 0x000200FF in hdrs:
        o = hdrs[0x000200FF]
        size = struct.unpack_from(">I", data, o)[0]
        print("static_libraries:")
        for p in range(o + 4, o + size, 16):
            name = data[p:p + 8].rstrip(b"\0").decode("latin-1")
            major, minor, build, qfe = struct.unpack_from(">HHHH", data, p + 8)
            print(f"  {name:<10} {major}.{minor}.{build}.{qfe & 0xFF}")
    if 0x000103FF in hdrs:
        o = hdrs[0x000103FF]
        size, str_size, lib_count = struct.unpack_from(">III", data, o)
        names = data[o + 12:o + 12 + str_size].split(b"\0")
        print("import_libraries:", ", ".join(n.decode("latin-1") for n in names if n))
    # security info
    img_size = struct.unpack_from(">I", data, sec_off + 4)[0]
    load_addr = struct.unpack_from(">I", data, sec_off + 0x110)[0]
    print(f"image_size=0x{img_size:X} load_address=0x{load_addr:08X}")


if __name__ == "__main__":
    main()
