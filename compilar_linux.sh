#!/bin/bash
# Compila o Eight Reds em Linux. No Terminal:
#   ./compilar_linux.sh [ROM] [--sem-texturas] [--sem-modelos] [--guardar]
set -uo pipefail
cd "$(dirname "$0")" || exit 1

falha() {
    echo
    echo "[ERROR] $1" >&2
    exit 1
}

ROM=
OPCOES=()
MODELOS=1
for a in "$@"; do
    case "$a" in
        --sem-modelos) MODELOS=0; OPCOES+=("$a") ;;
        -*) OPCOES+=("$a") ;;
        *) ROM=$a ;;
    esac
done

[ "$(uname -s)" = Linux ] || falha "This is for Linux. On macOS use compilar_mac.command; on Windows use compilar_windows.bat."

# Verifica dependencias e mostra o comando de instalacao mais comum se faltar alguma
faltam=()
for cmd in gcc g++ make python3 git sdl2-config pkg-config; do
    command -v "$cmd" >/dev/null 2>&1 || faltam+=("$cmd")
done
if command -v pkg-config >/dev/null 2>&1; then
    for lib in libusb-1.0 alsa libpulse gl x11 xrandr; do
        pkg-config --exists "$lib" 2>/dev/null || faltam+=("$lib")
    done
fi
if [ "$MODELOS" = 1 ] && ! command -v 7z >/dev/null 2>&1 && ! command -v bsdtar >/dev/null 2>&1; then
    faltam+=("7z/bsdtar")
fi
if [ "${#faltam[@]}" -gt 0 ]; then
    echo "Missing build dependencies: ${faltam[*]}" >&2
    echo >&2
    echo "Install them with your package manager, for example:" >&2
    echo "  Debian / Ubuntu: sudo apt install build-essential git python3 pkg-config libsdl2-dev libusb-1.0-0-dev libasound2-dev libpulse-dev libgl-dev libx11-dev libxrandr-dev p7zip-full" >&2
    echo "  Fedora:          sudo dnf install gcc gcc-c++ make git python3 pkgconf-pkg-config SDL2-devel libusb1-devel alsa-lib-devel pulseaudio-libs-devel mesa-libGL-devel libX11-devel libXrandr-devel p7zip-plugins" >&2
    echo "  Arch / SteamOS:  sudo pacman -S base-devel git python pkgconf sdl2 libusb alsa-lib libpulse libgl libx11 libxrandr p7zip" >&2
    falha "Install the missing dependencies and try again."
fi

if [ -z "$ROM" ]; then
    if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
        if command -v zenity >/dev/null 2>&1; then
            ROM=$(zenity --file-selection --title="Choose your US ROM (.z64, .n64, .v64)" 2>/dev/null) || falha "No ROM was chosen."
        elif command -v kdialog >/dev/null 2>&1; then
            ROM=$(kdialog --getopenfilename "$HOME" "*.z64 *.n64 *.v64|N64 ROMs" --title "Choose your US ROM" 2>/dev/null) || falha "No ROM was chosen."
        fi
    fi
    if [ -z "$ROM" ]; then
        read -r -p "Path to your US ROM (.z64, .n64, .v64): " ROM || falha "No ROM was chosen."
        ROM=${ROM%\"}
        ROM=${ROM#\"}
        ROM=${ROM%\'}
        ROM=${ROM#\'}
    fi
fi
[ -n "$ROM" ] || falha "No ROM was chosen."

bash lancador/construir_linux.sh "$ROM" ${OPCOES[@]+"${OPCOES[@]}"}
