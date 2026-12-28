#!/usr/bin/env python3
"""Confirma que a ROM e a versao US e escreve-a na ordem .z64.  uso: preparar_rom.py ROM SAIDA.z64"""
import hashlib
import sys

SHA1 = "9bef1128717f958171a4afac3ed78ee2bb4e86ce"
SIZE = 8 * 1024 * 1024


def main():
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    with open(sys.argv[1], "rb") as f:
        data = bytearray(f.read(SIZE + 1))
    if len(data) == SIZE:
        if data[:4] == b"\x37\x80\x40\x12":  # .v64: pares trocados
            data[0::2], data[1::2] = data[1::2], data[0::2]
        elif data[:4] == b"\x40\x12\x37\x80":  # .n64: grupos de quatro ao contrario
            data[0::4], data[1::4], data[2::4], data[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
    if hashlib.sha1(data).hexdigest() != SHA1:
        sys.exit("This ROM is not the original US version of the game. The SHA-1 code doesn't match.")
    with open(sys.argv[2], "wb") as f:
        f.write(data)


main()
