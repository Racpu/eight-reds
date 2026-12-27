#!/bin/bash
# Compila o Eight Reds neste Mac. Duplo clique no Finder, ou no Terminal:
#   ./compilar_mac.command [ROM] [--sem-texturas] [--sem-modelos] [--guardar]
set -uo pipefail
cd "$(dirname "$0")" || exit 1

falha() {
    echo
    echo "[ERRO] $1" >&2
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

[ "$(uname -s)" = Darwin ] || falha "Isto é para macOS. No Windows usa o compilar_windows.bat."
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install
    falha "Faltam as ferramentas de programação da Apple. Instala-as na janela que abriu e tenta outra vez."
fi
if [ -z "$ROM" ]; then
    ROM=$(osascript -e 'POSIX path of (choose file with prompt "Escolhe a tua ROM, versão US")' 2>/dev/null) || falha "Não foi escolhida nenhuma ROM."
fi

temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
python3 -I lancador/preparar_rom.py "$ROM" "$temp/rom.z64" || exit 1

registo=$PWD/compilar_mac.log
echo "A compilar. O registo fica em compilar_mac.log"
bash lancador/construir.sh "$temp/rom.z64" ${OPCOES[@]+"${OPCOES[@]}"} 2>&1 | tee "$registo" | while IFS= read -r linha; do
    case "$linha" in
        "@etapa "*) echo "== ${linha#@etapa }" ;;
        "@erro "*) echo "[ERRO] ${linha#@erro }" ;;
        "@fim "*)
            echo "Pronto: ${linha#@fim }"
            echo "Tem dados da tua ROM: é só para ti, não o partilhes."
            ;;
    esac
done
exit "${PIPESTATUS[0]}"
