#!/bin/bash
# Abre a janela que compila o Eight Reds. Faz primeiro o launcher neste Mac, em poucos segundos.
cd "$(dirname "$0")" || exit 1
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install
    echo "Apple's developer tools are missing. Install them in the window that opened, then open this again."
    exit 1
fi
echo "Preparing the launcher..."
if bash lancador/fazer_lancador.sh --abrir; then
    echo "The launcher is open. You can close this window."
else
    echo "[ERROR] Could not prepare the launcher."
    exit 1
fi
