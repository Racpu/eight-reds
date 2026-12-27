#!/usr/bin/env python3
"""Write a C table from the contents of each texture to its file name.

Replacement textures are found through this table, so the game data doesn't have to change.
usage: gen_texture_names.py BUILD_DIR OUT.c
"""
import glob
import os
import re
import sys

BYTE = re.compile(r"0x([0-9A-Fa-f]{1,2})")


def fnv1a(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def parse(text):
    return bytes(int(x, 16) for x in BYTE.findall(text))


def main():
    build, out = sys.argv[1:]
    entries = []
    for top in ("textures", "levels", "actors"):
        for path in glob.glob(os.path.join(build, top, "**", "*.inc.c"), recursive=True):
            name = os.path.relpath(path, build)[: -len(".inc.c")]
            if os.path.exists(name + ".png"):
                with open(path) as f:
                    entries.append((fnv1a(parse(f.read())), name))

    # Skyboxes are cut in 8x8 tiles, listed row by row with the first two columns repeated
    for path in glob.glob(os.path.join(build, "bin", "*_skybox.c")):
        sky = os.path.basename(path)[: -len("_skybox.c")]
        with open(path) as f:
            text = f.read()
        tiles = {
            m.group(1): fnv1a(parse(m.group(2)))
            for m in re.finditer(r"Texture (\w+)\[\] = \{(.*?)\};", text, re.S)
        }
        order = re.findall(r"^\s*(\w+_texture_\w+),", text, re.M)
        for i, tile in enumerate(order[:80]):
            if i % 10 < 8:
                entries.append((tiles[tile], "sky:%s.%d.%d" % (sky, i // 10 * 8 + i % 10, i)))

    entries.sort()
    with open(out, "w") as f:
        f.write('#include "pc/gfx/texture_names.h"\n\nconst struct TextureName gTextureNames[] = {\n')
        for h, name in entries:
            f.write('    { 0x%016xULL, "%s" },\n' % (h, name))
        f.write("};\nconst size_t gTextureNamesCount = %d;\n" % len(entries))


if __name__ == "__main__":
    main()
