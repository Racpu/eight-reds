#!/usr/bin/env python3
"""Dump one section of a little-endian ELF64 object to a raw binary file.

Stands in for `objcopy -j SECTION -O binary` on hosts without GNU binutils (macOS).
"""
import struct
import sys


def extract(data, wanted):
    if data[:6] != b"\x7fELF\x02\x01":
        raise ValueError("not a little-endian ELF64 file")
    shoff = struct.unpack_from("<Q", data, 0x28)[0]
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x3A)
    # name, type, flags, addr, offset, size, link, info, addralign, entsize
    sections = [
        struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shentsize) for i in range(shnum)
    ]
    names = sections[shstrndx][4]
    found = None
    for sec in sections:
        start = names + sec[0]
        name = data[start : data.index(b"\0", start)].decode()
        if name == ".rela" + wanted and sec[5]:
            raise ValueError("%s has unresolved relocations" % wanted)
        if name == wanted:
            found = data[sec[4] : sec[4] + sec[5]]
    if not found:
        raise ValueError("section %s is missing or empty" % wanted)
    return found


def main():
    if len(sys.argv) != 4:
        sys.exit("usage: %s SECTION IN.o OUT.bin" % sys.argv[0])
    section, src, dst = sys.argv[1:]
    with open(src, "rb") as f:
        data = f.read()
    try:
        out = extract(data, section)
    except ValueError as e:
        sys.exit("%s: %s" % (src, e))
    with open(dst, "wb") as f:
        f.write(out)


if __name__ == "__main__":
    main()
