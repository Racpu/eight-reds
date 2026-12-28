#!/usr/bin/env python3
"""Tira dos modelos Render96 as imagens das portas, que o conjunto de texturas melhora.
uso: imagens_dos_modelos.py PASTA_DOS_MODELOS PASTA_DE_SAIDA
"""
import glob
import os
import sys

NAMES = ["door_door_%s_rgba32" % n for n in ("polish", "wood", "metal", "sand", "scary")]
START, END = b"\x89PNG\r\n\x1a\n", b"IEND\xaeB`\x82"


def main():
    models, out = sys.argv[1:]
    left = set(NAMES)
    os.makedirs(out, exist_ok=True)
    for path in sorted(glob.glob(os.path.join(models, "*door*.bin"))):
        with open(path, "rb") as f:
            data = f.read()
        for name in sorted(left):
            # O nome, o tamanho (4 bytes) e a imagem
            at = data.find(name.encode())
            while at >= 0:
                start = at + len(name) + 4
                if data.startswith(START, start):
                    end = data.index(END, start) + len(END)
                    with open(os.path.join(out, name + ".png"), "wb") as f:
                        f.write(data[start:end])
                    left.discard(name)
                    break
                at = data.find(name.encode(), at + 1)
    if left:
        sys.exit("imagens que faltam nos modelos: " + ", ".join(sorted(left)))


main()
