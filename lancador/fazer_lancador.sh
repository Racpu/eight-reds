#!/bin/bash
# Compila o launcher para Mac: "build/lancador/Eight Reds Launcher.zip". Nao tem nada do jogo. uso: lancador/fazer_lancador.sh [--abrir]
#   --abrir  so para usar neste Mac: abre o launcher em vez de fazer o pacote para partilhar
set -euo pipefail
aqui=$(cd "$(dirname "$0")" && pwd)
saida=$aqui/../build/lancador
pasta="$saida/Eight Reds Launcher"
app="$pasta/Eight Reds Launcher.app"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT

mkdir -p "$saida"
rm -rf "$pasta" "$saida/Eight Reds Launcher.zip"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
clang -O2 -Wall -Wextra -fobjc-arc -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 -framework Cocoa -framework UniformTypeIdentifiers \
    "$aqui/lancador.m" -o "$app/Contents/MacOS/launcher"
strip -S "$app/Contents/MacOS/launcher"
clang -fobjc-arc -framework Cocoa "$aqui/icone.m" -o "$temp/icone"
"$temp/icone" "$temp/icone.iconset"
iconutil -c icns "$temp/icone.iconset" -o "$app/Contents/Resources/icone.icns"
cp "$aqui"/{construir.sh,bgfx_unix.sh,transferir.py,imagens_dos_modelos.py,transferencias.txt,CREDITOS.txt,LICENCA.txt} "$app/Contents/Resources/"
if [ -f "$aqui/../alteracoes.patch" ]; then # No repositorio ja estao feitas
    cp -R "$aqui/../alteracoes.patch" "$aqui/../codigo" "$app/Contents/Resources/"
else
    "$aqui/fazer_alteracoes.sh" "$app/Contents/Resources"
fi
cp "$aqui/LEIA-ME.txt" "$pasta/README.txt"
cp "$aqui/CREDITOS.txt" "$pasta/CREDITS.txt"
cp "$aqui/LICENCA.txt" "$pasta/LICENSE.txt"
cat >"$app/Contents/Info.plist" <<'FIM'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Eight Reds Launcher</string>
    <key>CFBundleExecutable</key><string>launcher</string>
    <key>CFBundleIconFile</key><string>icone</string>
    <key>CFBundleIdentifier</key><string>io.github.eight-reds-launcher</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleDevelopmentRegion</key><string>en</string>
    <key>CFBundleShortVersionString</key><string>1.0</string>
    <key>CFBundleVersion</key><string>1</string>
    <key>LSMinimumSystemVersion</key><string>11.0</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSHumanReadableCopyright</key><string>Fan project, not affiliated with Nintendo.</string>
</dict>
</plist>
FIM
xattr -cr "$pasta"
codesign --force --sign - "$app"

if [ "${1:-}" = --abrir ]; then
    open "$app"
    exit 0
fi

# Nada do jogo pode ir no pacote
find "$pasta" -name .DS_Store -delete # O Finder cria-o se a pasta estiver aberta
"$aqui/confirmar_limpo.py" launcher "$pasta" "$aqui/../baserom.us.z64"
(cd "$saida" && ditto -c -k --norsrc --keepParent "Eight Reds Launcher" "Eight Reds Launcher.zip")
echo "Pronto: build/lancador/Eight Reds Launcher.zip"
