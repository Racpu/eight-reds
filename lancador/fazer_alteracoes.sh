#!/bin/bash
# Escreve numa pasta o que e nosso: "codigo" (ficheiros novos) e "alteracoes.patch" (o que muda nos ficheiros do sm64-port).
# uso: fazer_alteracoes.sh PASTA [CODIGO]   (CODIGO: a pasta com o codigo completo; sem ela, a que esta acima desta)
# O patch so tem as linhas mudadas, sem as que estao a volta, para levar o minimo possivel de codigo que nao e nosso.
# Nao mexe no repositorio: usa um indice e uma pasta de objectos temporarios.
set -euo pipefail
saida=$(cd "$1" && pwd)
aqui=$(cd "$(dirname "$0")" && pwd)
base=$(sed -n 's/^VERSAO_DO_CODIGO=//p' "$aqui/construir.sh" | tr -d '\r')
cd "${2:-$aqui/..}"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
export GIT_INDEX_FILE=$temp/indice GIT_ALTERNATE_OBJECT_DIRECTORIES=$PWD/.git/objects GIT_OBJECT_DIRECTORY=$temp/objectos
mkdir "$temp/objectos"
git read-tree "$base"
git -c core.autocrlf=false add -A -- . ':(exclude,glob)**/.DS_Store' ':(exclude,glob)**/Thumbs.db' ':(exclude)lancador' ':(exclude)github' ':(exclude)README.md' ':(exclude).gitignore' ':(exclude)compilar_mac.command'
git diff --cached --no-renames --diff-filter=M -U0 --no-color --no-ext-diff --src-prefix=a/ --dst-prefix=b/ "$base" >"$saida/alteracoes.patch"
[ -z "$(git diff --cached --no-renames --name-only --diff-filter=am "$base")" ] || { echo "Ha ficheiros apagados, que nao iriam nas alteracoes" >&2; exit 1; }
rm -rf "$saida/codigo"
mkdir "$saida/codigo"
git diff --cached --no-renames --name-only --diff-filter=A -z "$base" | xargs -0 git -c core.autocrlf=false checkout-index --prefix="$saida/codigo/" --
