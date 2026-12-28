#!/bin/bash
# Compila o jogo no Windows, dentro do MSYS2, a partir da ROM de quem o usa. E chamado por compilar_windows.bat:
#   construir_windows.sh ROM [--sem-texturas] [--sem-modelos] [--guardar]
#
#   --sem-texturas  fica com as texturas originais
#   --sem-modelos   fica com as personagens originais
#   --guardar       nao apaga o codigo e as transferencias no fim
#
# Com ER_LANCADOR=1 (usado por launcher_windows.cs) diz tambem "@passo TEXTO" e "@parte 0..1", ou "@parte -1" se nao sabe quanto falta.
# A ROM pode vir em ER_ROM.
#
#   --pasta P       compila so o codigo que esta em P, sem ROM (usado por codigo.sh)
#
# Usa SDL e o bgfx (DirectX 11, DirectX 12, OpenGL e Vulkan). O jogo fica na pasta "jogo", ao lado do compilar_windows.bat.
set -uo pipefail

CODIGO=https://github.com/sm64-port/sm64-port.git
AQUI=$(cd "$(dirname "$(cygpath -u "$0")")" && pwd)
NOSSO=$(dirname "$AQUI")
VERSAO_DO_CODIGO=$(sed -n 's/^VERSAO_DO_CODIGO=//p' "$AQUI/construir.sh" | tr -d '\r')
JOGO=$NOSSO/jogo

etapa() { echo; echo "== $1"; }
falha() {
    echo
    echo "[ERRO] $1" >&2
    exit 1
}

passo() { # O que esta a fazer, dentro de uma etapa
    echo "$1"
    [ -z "${ER_LANCADOR:-}" ] || echo "@passo $1"
}
parte() { [ -z "${ER_LANCADOR:-}" ] || echo "@parte $1"; }
partes() { if [ -n "${ER_LANCADOR:-}" ]; then cat; else cat >/dev/null; fi; }

ROM=${ER_ROM:-} GUARDAR=0 PASTA= TEXTURAS=1 MODELOS=1
while [ $# -gt 0 ]; do
    a=$1
    shift
    case "$a" in
        --pasta) PASTA=${1:-}; shift; [ -d "$PASTA" ] || falha "Não encontro a pasta: $PASTA" ;;
        --sem-texturas) TEXTURAS=0 ;;
        --sem-modelos) MODELOS=0 ;;
        --guardar) GUARDAR=1 ;;
        -*) falha "Opção desconhecida: $a" ;;
        *) ROM=$a ;;
    esac
done
if [ -n "$PASTA" ]; then
    ROM=$PASTA/baserom.us.z64
fi
[ -n "$ROM" ] || falha "Falta a ROM. Arrasta-a para cima de compilar_windows.bat."
case "$ROM" in *\\* | ?:*) ROM=$(cygpath -u "$ROM") ;; esac
[ -f "$ROM" ] || falha "Não encontro a ROM: $ROM"
[ -n "$VERSAO_DO_CODIGO" ] || falha "O ficheiro construir.sh não está completo. Descarrega o projeto outra vez."

etapa "1/5 Ferramentas de compilação"
. "$AQUI/ferramentas_windows.sh"
. "$AQUI/bgfx_windows.sh"
. "$AQUI/texturas_windows.sh"

if [ -n "$PASTA" ]; then
    TRABALHO=$PASTA GUARDAR=1
    BGFX=${ER_BGFX:-$(dirname "$PASTA")/eight-reds-bgfx}
    cd "$PASTA" || exit 1
else
# O make nao aceita espacos nos caminhos
TRABALHO=$HOME/eight-reds-compilar
case "$TRABALHO" in *[[:space:]]*) TRABALHO=/var/tmp/eight-reds-compilar ;; esac
FONTE=$TRABALHO/codigo
BGFX=${ER_BGFX:-$TRABALHO/bgfx}
mkdir -p "$TRABALHO" || falha "Não foi possível criar $TRABALHO"

etapa "2/5 Código do jogo"
if [ ! -d "$TRABALHO/codigo.git" ]; then
    git init -q --bare "$TRABALHO/codigo.git" || falha "Não foi possível preparar o git."
fi
if ! git -C "$TRABALHO/codigo.git" cat-file -e "$VERSAO_DO_CODIGO^{tree}" 2>/dev/null; then
    git -C "$TRABALHO/codigo.git" fetch -q --depth 1 "$CODIGO" "$VERSAO_DO_CODIGO" || falha "Não foi possível descarregar o código de github.com/sm64-port. Verifica a Internet."
fi
rm -rf "$FONTE" && mkdir -p "$FONTE" || falha "Não foi possível preparar a pasta do código."
git -C "$TRABALHO/codigo.git" -c core.autocrlf=false archive "$VERSAO_DO_CODIGO" | tar -x -C "$FONTE" || falha "Não foi possível copiar o código."
cd "$FONTE" || falha "Falta a pasta do código."
cp -R "$NOSSO/codigo/." . || falha "Não foi possível copiar o código do Eight Reds."
GIT_CEILING_DIRECTORIES=$TRABALHO git -c core.autocrlf=false apply --unidiff-zero --whitespace=nowarn "$NOSSO/alteracoes.patch" || falha "Não foi possível aplicar as alterações ao código."
python3 -I "$AQUI/preparar_rom.py" "$ROM" baserom.us.z64 || falha "Sem a ROM certa não é possível compilar."
fi

etapa "3/5 Compilar com a tua ROM (demora alguns minutos)"
preparar_bgfx "$BGFX" || falha "Falta o bgfx, que desenha o jogo."
registo=$NOSSO/compilar_windows.log
opcoes=(VERSION=us ENABLE_OPENGL=1 "BGFX_DIR=$BGFX")
# O make nao repara quando mudam as opcoes: nesse caso compila-se outra vez o que depende delas
if [ "$(cat build/opcoes.txt 2>/dev/null)" != "${opcoes[*]}" ]; then
    rm -rf build/us_pc/src/pc
    mkdir -p build && echo "${opcoes[*]}" >build/opcoes.txt
fi
compilar() { make -j"$(nproc)" COLOR=0 "${opcoes[@]}" >"$registo" 2>&1; }
if [ -n "${ER_LANCADOR:-}" ]; then # So aqui em segundo plano: numa janela de texto, o Ctrl+C deixava de o parar
    passo "A compilar o jogo com a tua ROM"
    parte 0
    compilar &
    compilador=$!
    while kill -0 "$compilador" 2>/dev/null; do
        sleep 1
        find build/us_pc -name '*.o' 2>/dev/null | awk '{ n++ } END { p = n / 330; if (p > 0.99) p = 0.99; printf "@parte %.3f\n", p }'
    done
    wait "$compilador"
else
    compilar
fi
if [ $? != 0 ]; then
    grep -nE 'error:|\*\*\*|undefined reference|No rule' "$registo" | head -20
    falha "A compilação falhou. O registo está em compilar_windows.log"
fi
exe=build/us_pc/sm64.us
[ -f "$exe.exe" ] && exe=$exe.exe
[ -f "$exe" ] || falha "A compilação acabou, mas falta o programa. O registo está em compilar_windows.log"

etapa "4/5 Preparar a pasta do jogo"
mkdir -p "$JOGO" && strip -o "$JOGO/Eight Reds.exe" "$exe" || falha "Não foi possível escrever em $JOGO. O jogo está aberto?"
# As bibliotecas do MSYS2 de que o programa precisa. O SDL2 pode ser o sdl2-compat, que so abre o SDL3 ao arrancar: o ldd nao o mostra
programas=("$exe")
if grep -q 'SDL3\.dll' "$MINGW_PREFIX/bin/SDL2.dll" 2>/dev/null; then
    programas+=("$MINGW_PREFIX/bin/SDL3.dll")
    cp "$MINGW_PREFIX/bin/SDL3.dll" "$JOGO/" || falha "Falta o SDL3.dll, de que o SDL2 precisa."
fi
for programa in "${programas[@]}"; do ldd "$programa"; done | awk -v p="$MINGW_PREFIX/" 'index($3, p) == 1 { print $3 }' | sort -u | while read -r dll; do
    cp "$dll" "$JOGO/" || exit 1
done || falha "Não foi possível copiar as bibliotecas."

# O jogo ja funciona sem isto, por isso uma falha aqui nao o estraga
conjuntos=1
if [ -z "$PASTA" ] && [ "$TEXTURAS$MODELOS" != 00 ]; then
    etapa "5/5 Texturas e personagens em HD"
    preparar_conjuntos "$TRABALHO" "$FONTE" "$TEXTURAS" "$MODELOS" || conjuntos=0
fi

cd "$TRABALHO" || exit 1
# O codigo tem uma copia da ROM e o que saiu dela, por isso nunca fica guardado sem ser pedido
[ "$GUARDAR" = 1 ] || rm -rf "$FONTE"
[ "$GUARDAR" = 1 ] || [ "$conjuntos" = 0 ] || rm -rf "$TRABALHO/transferencias"
echo
echo "Pronto: jogo\\Eight Reds.exe"
echo "Tem dados da tua ROM: é só para ti, não o partilhes."
if [ "$conjuntos" = 0 ]; then
    echo
    echo "[AVISO] O jogo está pronto, mas sem as texturas e personagens em HD. Tenta outra vez para as ter."
fi
