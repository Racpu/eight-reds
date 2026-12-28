#!/bin/bash
# Compila o Eight Reds neste Mac. Duplo clique no Finder, ou no Terminal:
#   ./compilar_mac.command [ROM] [--sem-texturas] [--sem-modelos] [--guardar]
set -uo pipefail
cd "$(dirname "$0")" || exit 1

falha() {
    echo
    echo "[ERROR] $1" >&2
    exit 1
}

ROM=
OPCOES=()
for a in "$@"; do
    case "$a" in
        -*) OPCOES+=("$a") ;;
        *) ROM=$a ;;
    esac
done

[ "$(uname -s)" = Darwin ] || falha "This is for macOS. On Windows, use compilar_windows.bat."
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install
    falha "Apple's developer tools are missing. Install them in the window that opened and try again."
fi
if [ -z "$ROM" ]; then
    ROM=$(osascript -e 'POSIX path of (choose file with prompt "Choose your ROM, US version")' 2>/dev/null) || falha "No ROM was chosen."
fi

temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
python3 -I lancador/preparar_rom.py "$ROM" "$temp/rom.z64" || exit 1

registo=$PWD/compilar_mac.log
echo "Building. The log is in compilar_mac.log"
bash lancador/construir.sh "$temp/rom.z64" ${OPCOES[@]+"${OPCOES[@]}"} 2>&1 | tee "$registo" | while IFS= read -r linha; do
    case "$linha" in
        "@etapa "*) echo "== ${linha#@etapa }" ;;
        "@erro "*) echo "[ERROR] ${linha#@erro }" ;;
        "@fim "*)
            echo "Done: ${linha#@fim }"
            echo "It has data from your ROM: it's only for you, don't share it."
            ;;
    esac
done
exit "${PIPESTATUS[0]}"
