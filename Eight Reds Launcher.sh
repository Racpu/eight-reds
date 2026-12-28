#!/bin/bash
# Abre a janela do launcher para compilar o Eight Reds em Linux.
set -uo pipefail
cd "$(dirname "$0")" || exit 1

[ "$(uname -s)" = Linux ] || {
    echo "[ERROR] This is for Linux. On macOS use Eight Reds Launcher.command; on Windows use Eight Reds Launcher.bat." >&2
    exit 1
}

[ -f lancador/launcher_linux.py ] || {
    echo '[ERROR] The "lancador" folder is missing. First extract the whole ZIP to a folder, then open this file from there.' >&2
    exit 1
}

command -v python3 >/dev/null 2>&1 || {
    echo "[ERROR] python3 is missing. Install python3 and python3-tk, or use ./compilar_linux.sh." >&2
    exit 1
}

if ! python3 -I -c "import tkinter" >/dev/null 2>&1; then
    echo "[ERROR] Tkinter (the graphical window library for Python) is missing." >&2
    echo >&2
    echo "Install it with your package manager:" >&2
    echo "  Debian / Ubuntu: sudo apt install python3-tk" >&2
    echo "  Fedora:          sudo dnf install python3-tkinter" >&2
    echo "  Arch / SteamOS:  sudo pacman -S tk" >&2
    echo >&2
    echo "Or build in the terminal without a window: ./compilar_linux.sh" >&2
    exit 1
fi

exec python3 -I lancador/launcher_linux.py "$@"
