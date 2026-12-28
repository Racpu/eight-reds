#!/bin/bash
# Compila o jogo em Linux a partir da ROM de quem o usa:
#   lancador/construir_linux.sh ROM.z64 [--sem-texturas] [--sem-modelos] [--guardar]
#
#   --sem-texturas  fica com as texturas originais
#   --sem-modelos   fica com as personagens originais
#   --guardar       nao apaga o codigo e as transferencias no fim
set -uo pipefail

CODIGO=https://github.com/sm64-port/sm64-port.git
AQUI=$(cd "$(dirname "$0")" && pwd)
NOSSO=$(dirname "$AQUI")
VERSAO_DO_CODIGO=$(sed -n 's/^VERSAO_DO_CODIGO=//p' "$AQUI/construir.sh" | tr -d '\r')
JOGO=$NOSSO/jogo
DADOS=${XDG_DATA_HOME:-$HOME/.local/share}/Eight Reds

etapa() { echo; echo "== $1"; }
falha() {
    echo
    echo "[ERROR] $1" >&2
    exit 1
}

ROM= TEXTURAS=1 MODELOS=1 GUARDAR=0
for a in "$@"; do
    case "$a" in
        --sem-texturas) TEXTURAS=0 ;;
        --sem-modelos) MODELOS=0 ;;
        --guardar) GUARDAR=1 ;;
        -*) falha "Unknown option: $a" ;;
        *) ROM=$a ;;
    esac
done
[ "$(uname -s)" = Linux ] || falha "This script is for Linux."
[ -n "$ROM" ] || falha "Usage: $0 ROM.z64 [--sem-texturas] [--sem-modelos] [--guardar]"
[ -f "$ROM" ] || falha "ROM not found: $ROM"
[ -n "$VERSAO_DO_CODIGO" ] || falha "The file construir.sh is incomplete."

etapa "1/5 Build tools"
for cmd in gcc g++ make python3 git sdl2-config pkg-config; do
    command -v "$cmd" >/dev/null 2>&1 || falha "Missing required tool: $cmd"
done
pkg-config --exists libusb-1.0 || falha "Missing libusb-1.0 development package."

TRABALHO=${ER_TRABALHO:-${XDG_CACHE_HOME:-$HOME/.cache}/eight-reds-compilar}
case "$TRABALHO" in *[[:space:]]*) TRABALHO=/tmp/eight-reds-compilar-$(id -u) ;; esac
FONTE=$TRABALHO/codigo
BGFX=${ER_BGFX:-$TRABALHO/bgfx}
TRANSF=$TRABALHO/transferencias
mkdir -p "$TRABALHO" "$TRANSF" "$DADOS" || falha "Could not create build folders."

etapa "2/5 Game code"
if [ ! -d "$TRABALHO/codigo.git" ]; then
    git init -q --bare "$TRABALHO/codigo.git" || falha "Could not set up git."
fi
if ! git -C "$TRABALHO/codigo.git" cat-file -e "$VERSAO_DO_CODIGO^{tree}" 2>/dev/null; then
    git -C "$TRABALHO/codigo.git" fetch -q --depth 1 "$CODIGO" "$VERSAO_DO_CODIGO" || falha "Could not download the code from github.com/sm64-port."
fi
rm -rf "$FONTE" && mkdir -p "$FONTE" || falha "Could not set up the code folder."
git -C "$TRABALHO/codigo.git" archive "$VERSAO_DO_CODIGO" | tar -x -C "$FONTE" || falha "Could not copy the code."
cd "$FONTE" || falha "The code folder is missing."
cp -R "$NOSSO/codigo/." . || falha "Could not copy the Eight Reds code."
GIT_CEILING_DIRECTORIES=$TRABALHO git apply --unidiff-zero --whitespace=nowarn "$NOSSO/alteracoes.patch" || falha "Could not apply the changes to the code."
python3 -I "$AQUI/preparar_rom.py" "$ROM" baserom.us.z64 || falha "The game can't be built without the right ROM."

etapa "3/5 Building bgfx and the game (takes a few minutes)"
. "$AQUI/bgfx_unix.sh"
preparar_bgfx "$BGFX" make || falha "Could not prepare bgfx."
registo=$NOSSO/compilar_linux.log
if ! make -j"$(nproc)" COLOR=0 VERSION=us ENABLE_OPENGL=1 "BGFX_DIR=$BGFX" >"$registo" 2>&1; then
    grep -nE 'error:|\*\*\*|undefined reference|No rule' "$registo" | head -20
    falha "The build failed. The log is in compilar_linux.log"
fi
exe=build/us_pc/sm64.us
[ -f "$exe" ] || falha "The build finished, but the program is missing. The log is in compilar_linux.log"

etapa "4/5 Preparing the game folder"
mkdir -p "$JOGO" && strip -o "$JOGO/eight-reds" "$exe" || falha "Could not write to $JOGO."

trocar() {
    local nova=$1 lugar=$2
    mkdir -p "$(dirname "$lugar")" && rm -rf "$lugar.nova" "$lugar.anterior" && cp -R "$nova" "$lugar.nova" || return 1
    if [ -e "$lugar" ]; then mv "$lugar" "$lugar.anterior" || return 1; fi
    if ! mv "$lugar.nova" "$lugar"; then
        [ -e "$lugar.anterior" ] && mv "$lugar.anterior" "$lugar"
        return 1
    fi
    rm -rf "$lugar.anterior"
}

if [ "$TEXTURAS$MODELOS" != 00 ]; then
    etapa "5/5 HD textures and characters"
    grupos=()
    [ "$MODELOS" = 1 ] && grupos+=(modelos)
    [ "$TEXTURAS" = 1 ] && grupos+=(fotos imagens)
    python3 -I "$AQUI/transferir.py" "$AQUI/transferencias.txt" "$TRANSF" "${grupos[@]}" || falha "A download failed."
    rm -rf "$TRABALHO/modelos" "$TRABALHO/texturas"
    if [ "$MODELOS" = 1 ]; then
        mkdir -p "$TRABALHO/modelos"
        if command -v 7z >/dev/null 2>&1; then
            7z x -y "-o$TRABALHO/modelos" "$TRANSF/modelos/Render96_DynOs_v3.2.7z" >/dev/null || falha "Could not open the characters."
            sub=$(find "$TRABALHO/modelos" -mindepth 1 -maxdepth 1 -type d | head -1)
            if [ -n "$sub" ]; then mv "$sub"/* "$TRABALHO/modelos/" && rmdir "$sub"; fi
        else
            bsdtar -xf "$TRANSF/modelos/Render96_DynOs_v3.2.7z" -C "$TRABALHO/modelos" --strip-components 1 || falha "Could not open the characters (install 7z or bsdtar)."
        fi
    fi
    if [ "$TEXTURAS" = 1 ]; then
        receita=tools/realista.txt
        rm -rf "$TRANSF/imagens/gfx/modelos"
        if [ "$MODELOS" = 1 ]; then
            python3 -I "$AQUI/imagens_dos_modelos.py" "$TRABALHO/modelos" "$TRANSF/imagens/gfx/modelos" || falha "The characters are not the expected ones."
        else
            grep -v '^modelos/' tools/realista.txt >"$TRABALHO/receita.txt"
            receita=$TRABALHO/receita.txt
        fi
        gcc -O2 -pthread tools/make_texture_pack.c -o "$TRABALHO/make_texture_pack" -lm &&
            "$TRABALHO/make_texture_pack" "$receita" "$TRANSF/fotos" "$TRABALHO/texturas" "$TRANSF/imagens/gfx" || falha "Could not make the textures."
        [ -f "$TRABALHO/texturas/materiais.txt" ] || falha "The textures are incomplete."
    fi
    [ "$TEXTURAS" = 1 ] && { trocar "$TRABALHO/texturas" "$DADOS/texturas/Realista" || falha "Could not install the textures."; }
    [ "$MODELOS" = 1 ] && { trocar "$TRABALHO/modelos" "$DADOS/personagens/Render96" || falha "Could not install the characters."; }
    if [ ! -e "$DADOS/sm64config.txt" ]; then
        {
            [ "$TEXTURAS" = 1 ] && echo "gfx_textures Realista"
            [ "$MODELOS" = 1 ] && echo "gfx_models Render96"
            true
        } >"$DADOS/sm64config.txt"
    fi
fi

cd "$TRABALHO" || exit 1
[ "$GUARDAR" = 1 ] || rm -rf "$FONTE" "$TRABALHO/modelos" "$TRABALHO/texturas" "$TRABALHO/receita.txt" "$TRANSF"
echo
echo "Done: jogo/eight-reds"
echo "It has data from your ROM: it's only for you, don't share it."
