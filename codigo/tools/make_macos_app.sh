#!/bin/bash
# Wraps the macOS executable and its SDL2 library in a self-contained .app bundle.
set -euo pipefail
if [ $# -ne 4 ]; then
    echo "usage: $0 EXECUTABLE OUT.app SDL2_LIB_DIR MIN_MACOS_VERSION" >&2
    exit 1
fi
exe=$1 app=$2 sdl_lib_dir=$3 min_version=$4

rm -rf "$app"
# Raises min_version to what the given library requires
require_version_of() {
    local v
    v=$(otool -l "$1" | awk '$1 == "minos" { print $2; exit }')
    min_version=$(printf '%s\n' "$min_version" ${v:+"$v"} | sort -V | tail -1)
}

mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks"
bin="$app/Contents/MacOS/sm64"
cp "$exe" "$bin"

# Bundle SDL2, wherever it was linked from
ref=$(otool -L "$bin" | awk '/libSDL2/ { print $1; exit }')
if [ -n "$ref" ]; then
    name=$(basename "$ref")
    case "$ref" in
        /*) src=$ref ;;
        *) src="$sdl_lib_dir/$name" ;;
    esac
    cp -L "$src" "$app/Contents/Frameworks/$name"
    chmod u+w "$app/Contents/Frameworks/$name"
    install_name_tool -id "@rpath/$name" "$app/Contents/Frameworks/$name" 2>/dev/null
    install_name_tool -change "$ref" "@executable_path/../Frameworks/$name" "$bin" 2>/dev/null
    install_name_tool -delete_rpath "$sdl_lib_dir" "$bin" 2>/dev/null || true
    require_version_of "$app/Contents/Frameworks/$name"

    # sdl2-compat (what Homebrew ships as SDL2) loads SDL3 at runtime from its own folder
    if grep -q '@loader_path/libSDL3.dylib' "$src"; then
        sdl3="$app/Contents/Frameworks/libSDL3.dylib"
        sdl3_src=
        for dir in "$sdl_lib_dir" "$(dirname "$src")" /opt/homebrew/opt/sdl3/lib /usr/local/opt/sdl3/lib; do
            if [ -e "$dir/libSDL3.dylib" ]; then
                sdl3_src="$dir/libSDL3.dylib"
                break
            fi
        done
        if [ -z "$sdl3_src" ]; then
            echo "$0: $src needs libSDL3.dylib, which was not found" >&2
            exit 1
        fi
        cp -L "$sdl3_src" "$sdl3"
        chmod u+w "$sdl3"
        install_name_tool -id "@rpath/libSDL3.dylib" "$sdl3" 2>/dev/null
        require_version_of "$sdl3"
        codesign --force --sign - "$sdl3"
    fi
    codesign --force --sign - "$app/Contents/Frameworks/$name"
fi

cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Eight Reds</string>
    <key>CFBundleExecutable</key><string>sm64</string>
    <key>CFBundleIdentifier</key><string>io.github.eight-reds</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>1.0</string>
    <key>CFBundleVersion</key><string>1</string>
    <key>LSMinimumSystemVersion</key><string>$min_version</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.games</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

codesign --force --sign - "$app"
