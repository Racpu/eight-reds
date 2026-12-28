#!/bin/bash
# Compiles src/pc/gfx/shaders for all the renderers of bgfx into src/pc/gfx/gfx_bgfx_shaders.h
# usage: compile_shaders.sh BGFX_DIR   (the folder with bgfx, bx and bimg, where shaderc was built)
set -euo pipefail
cd "$(dirname "$0")/.."
bgfx=$1/bgfx
shaderc=$(ls "$bgfx"/.build/*/bin/shaderc*Release* 2>/dev/null | grep -vE '\.(pdb|map|debug)$' | head -1)
[ -n "$shaderc" ] || { echo "shaderc was not built in $bgfx" >&2; exit 1; }
dir=src/pc/gfx/shaders
out=src/pc/gfx/gfx_bgfx_shaders.h
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT

one() { # name, type, suffix, platform, profile
    "$shaderc" -f "$dir/$1.sc" -o "$temp/$1_$3.h" --type "$2" --platform "$4" -p "$5" -O 3 \
        --varyingdef "$dir/varying.def.sc" -i "$bgfx/src" -i "$dir" --bin2c "$1_$3" >"$temp/$1_$3.log" 2>&1 || { cat "$temp/$1_$3.log" >&2; return 1; }
}
pids=()
for file in "$dir"/*s_*.sc; do
    name=$(basename "$file" .sc)
    case $name in vs_*) type=vertex ;; *) type=fragment ;; esac
    one "$name" $type dxbc windows s_5_0 & pids+=($!)
    one "$name" $type glsl linux 430 & pids+=($!)
    one "$name" $type spv linux spirv & pids+=($!)
done
for pid in "${pids[@]}"; do wait "$pid"; done
{
    echo "// Made by tools/compile_shaders.sh from src/pc/gfx/shaders. Not to be changed by hand."
    for file in "$temp"/*.h; do tr -d '\r' <"$file" | sed -E 's|[[:space:]]*//.*$||; s/^[[:space:]]+//; s/, +/,/g' | grep -v '^$'; done
} >"$temp/out"
mv "$temp/out" "$out"
echo "$out: $(wc -c <"$out") bytes"
