#!/bin/bash
# Para alterar o jogo: junta o codigo do sm64-port com o nosso numa pasta, e devolve as alteracoes a este projecto.
#   codigo.sh abrir [ROM]   cria a pasta do codigo, ou traz para la o que mudou neste projecto (junta com o que la foi feito)
#   codigo.sh compilar      compila essa pasta (so Windows; no Mac: gmake app)
#   codigo.sh guardar       leva o que foi mudado nessa pasta para "codigo" e "alteracoes.patch" deste projecto
# A pasta e C:\eight-reds-codigo no Windows e ~/eight-reds-codigo no Mac. Para usar outra: ER_CODIGO=PASTA
# Nao faz commit nem envia nada. O estado da ultima vez fica em PASTA/.git/eight-reds.
set -euo pipefail

ORIGEM=https://github.com/sm64-port/sm64-port.git
falha() { echo "[ERRO] $1" >&2; exit 1; }
windows() { [ -n "${MSYSTEM:-}" ]; }
caminho() { if windows; then cygpath -u "$1"; else echo "$1"; fi; }

AQUI=$(cd "$(dirname "$(caminho "$0")")" && pwd)
PROJECTO=$(caminho "${ER_PROJECTO:-$(dirname "$AQUI")}")
if windows; then CODIGO=/c/eight-reds-codigo; else CODIGO=$HOME/eight-reds-codigo; fi
CODIGO=$(caminho "${ER_CODIGO:-$CODIGO}")
BASE=$(sed -n 's/^VERSAO_DO_CODIGO=//p' "$AQUI/construir.sh" | tr -d '\r')
ESTADO=$CODIGO/.git/eight-reds
[ -n "$BASE" ] || falha "O ficheiro construir.sh não está completo."
[ -f "$PROJECTO/alteracoes.patch" ] && [ -d "$PROJECTO/codigo" ] || falha "Falta o código do Eight Reds em $PROJECTO"
case "$CODIGO" in *[[:space:]]*) falha "A pasta do código não pode ter espaços no caminho: $CODIGO" ;; esac

preparar_git() { # O que o git escreve aqui e temporario, menos os ficheiros da pasta
    temp=$(mktemp -d)
    trap 'rm -rf "$temp"' EXIT
    mkdir "$temp/objectos"
    export GIT_DIR=$CODIGO/.git GIT_WORK_TREE=$CODIGO GIT_INDEX_FILE=$temp/indice
    export GIT_ALTERNATE_OBJECT_DIRECTORIES=$CODIGO/.git/objects GIT_OBJECT_DIRECTORY=$temp/objectos
    export GIT_AUTHOR_NAME="Eight Reds" GIT_AUTHOR_EMAIL=eight-reds@localhost GIT_COMMITTER_NAME="Eight Reds" GIT_COMMITTER_EMAIL=eight-reds@localhost
}
g() { git -c core.autocrlf=false -c core.safecrlf=false "$@"; }
arvore_de() { # sm64-port + codigo + alteracoes de uma pasta
    rm -f "$GIT_INDEX_FILE"
    g read-tree "$BASE"
    g apply --cached --unidiff-zero --whitespace=nowarn "$1/alteracoes.patch" || falha "Não foi possível aplicar $1/alteracoes.patch"
    (cd "$1/codigo" && GIT_WORK_TREE=$PWD g add -f --ignore-removal -- . ':(exclude,glob)**/.DS_Store' ':(exclude,glob)**/Thumbs.db')
    com_permissao "$1/codigo"
    g write-tree
}
com_permissao() { # O Windows nao guarda a permissao para correr: tem-na os nossos ficheiros que comecam por #!
    local f
    g diff --cached --name-only --diff-filter=A -z "$BASE" | while IFS= read -r -d '' f; do
        if [ "$(head -c 2 "$1/$f" 2>/dev/null | tr -d '\0')" = "#!" ]; then printf '100755 %s\t%s\0' "$(g rev-parse ":$f")" "$f"; fi
    done | g update-index -z --index-info
}
arvore_actual() {
    rm -f "$GIT_INDEX_FILE"
    g read-tree "$BASE"
    (cd "$CODIGO" && g add -A -- . ':(exclude,glob)**/.DS_Store' ':(exclude,glob)**/Thumbs.db' ':(exclude)lancador' ':(exclude)github' ':(exclude)README.md' ':(exclude).gitignore' ':(exclude)compilar_mac.command')
    com_permissao "$CODIGO"
    g write-tree
}
guardar_estado() {
    rm -rf "$ESTADO.novo"
    mkdir -p "$ESTADO.novo"
    cp -R "$PROJECTO/codigo" "$PROJECTO/alteracoes.patch" "$ESTADO.novo/"
    rm -rf "$ESTADO"
    mv "$ESTADO.novo" "$ESTADO"
}

abrir() {
    if windows; then . "$AQUI/ferramentas_windows.sh"; fi
    if [ ! -e "$CODIGO" ] || [ -z "$(ls -A "$CODIGO")" ]; then
        echo "A descarregar o código de github.com/sm64-port para $CODIGO"
        mkdir -p "$CODIGO"
        git init -q "$CODIGO"
        git -C "$CODIGO" config core.autocrlf false
        git -C "$CODIGO" fetch -q --depth 1 "$ORIGEM" "$BASE" || { rm -rf "$CODIGO"; falha "Não foi possível descarregar o código. Verifica a Internet."; }
        git -C "$CODIGO" checkout -q --detach "$BASE"
    fi
    git -C "$CODIGO" cat-file -e "$BASE^{tree}" 2>/dev/null && [ -f "$CODIGO/Makefile" ] || falha "$CODIGO tem outra coisa. Escolhe outra pasta com ER_CODIGO."
    local actual novo antes resultado a b o
    preparar_git
    actual=$(arvore_actual)
    novo=$(arvore_de "$PROJECTO")
    if [ -d "$ESTADO" ]; then antes=$(arvore_de "$ESTADO"); else antes=$(g rev-parse "$BASE^{tree}"); fi
    if [ "$actual" = "$antes" ] || [ "$actual" = "$novo" ]; then
        resultado=$novo
    elif [ "$novo" = "$antes" ]; then
        resultado=$actual
    else
        o=$(g commit-tree -m antes "$antes")
        a=$(g commit-tree -m pasta -p "$o" "$actual")
        b=$(g commit-tree -m projecto -p "$o" "$novo")
        if ! resultado=$(g merge-tree --write-tree --name-only --no-messages "$a" "$b"); then
            echo "$resultado" | tail -n +2 >&2
            falha "Estes ficheiros mudaram nos dois lados, nas mesmas linhas. Não mudei nada: é preciso juntá-los à mão."
        fi
    fi
    g diff-tree -r -z --name-only --diff-filter=D "$actual" "$resultado" | (cd "$CODIGO" && xargs -0 rm -f --)
    rm -f "$GIT_INDEX_FILE"
    g read-tree "$resultado"
    g diff-tree -r -z --name-only --diff-filter=d "$actual" "$resultado" | (cd "$CODIGO" && g checkout-index -f -z --stdin)
    guardar_estado
    if [ -n "${1:-}" ]; then
        python3 -I "$AQUI/preparar_rom.py" "$(caminho "$1")" "$CODIGO/baserom.us.z64" || exit 1
    fi
    echo "Pronto: $CODIGO"
    [ -f "$CODIGO/baserom.us.z64" ] || echo "Falta a ROM para compilar: abre outra vez com ela."
}

guardar() {
    [ -d "$ESTADO" ] || falha "Ainda não há código aberto em $CODIGO"
    preparar_git
    local novo antes
    novo=$(arvore_de "$PROJECTO")
    antes=$(arvore_de "$ESTADO")
    [ "$novo" = "$antes" ] || falha "Este projecto mudou desde que abriste o código (um Pull?). Abre-o outra vez, para juntar tudo, e volta a guardar."
    mkdir "$temp/saida"
    (unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES; "$AQUI/fazer_alteracoes.sh" "$temp/saida" "$CODIGO")
    python3 -I "$AQUI/confirmar_limpo.py" repositorio "$temp/saida" "$CODIGO/baserom.us.z64" || exit 1
    rm -rf "$PROJECTO/codigo"
    cp -R "$temp/saida/codigo" "$PROJECTO/codigo"
    cp "$temp/saida/alteracoes.patch" "$PROJECTO/alteracoes.patch"
    local lanc_res="$PROJECTO/build/lancador/Eight Reds Launcher/Eight Reds Launcher.app/Contents/Resources"
    if [ -d "$lanc_res" ]; then
        rm -rf "$lanc_res/codigo"
        cp -R "$PROJECTO/codigo" "$lanc_res/codigo"
        cp "$PROJECTO/alteracoes.patch" "$lanc_res/alteracoes.patch"
        codesign --force --sign - "$PROJECTO/build/lancador/Eight Reds Launcher/Eight Reds Launcher.app" >/dev/null 2>&1 || true
    fi
    guardar_estado
    echo "Guardado em $PROJECTO. Falta o Commit e o Push, no GitHub Desktop."
}

case "${1:-}" in
    abrir) abrir "${2:-}" ;;
    guardar) guardar ;;
    compilar)
        windows || falha "No Mac: cd $CODIGO && gmake app"
        exec bash "$AQUI/construir_windows.sh" --pasta "$CODIGO" ;;
    *) sed -n '2,7p' "$0"; exit 1 ;;
esac
