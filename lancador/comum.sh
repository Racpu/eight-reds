#!/bin/bash
# Funcoes partilhadas por construir.sh, construir_linux.sh e construir_windows.sh.
# Protocolo unificado (ativo quando ER_LANCADOR=1):
#   @etapa TEXTO | @passo TEXTO | @parte 0..1 (ou -1) | @erro TEXTO | @fim CAMINHO

etapa() {
    if [ "${ER_MODO_MAC:-0}" = 1 ]; then
        echo "@etapa $1"
    else
        echo
        echo "== $1"
        [ -z "${ER_LANCADOR:-}" ] || echo "@etapa $1"
    fi
}

passo() {
    echo "$1"
    [ -z "${ER_LANCADOR:-}" ] || echo "@passo $1"
}

parte() {
    [ -z "${ER_LANCADOR:-}" ] || echo "@parte $1"
}

partes() {
    if [ -n "${ER_LANCADOR:-}" ]; then
        cat
    else
        cat >/dev/null
    fi
}

falha() {
    echo >&2
    echo "[ERROR] $1" >&2
    [ -z "${ER_LANCADOR:-}" ] || echo "@erro $1"
    exit 1
}

fim() {
    parte 1
    [ -z "${ER_LANCADOR:-}" ] || echo "@fim $1"
}

# Troca atomica de pastas: so apaga a anterior depois da nova estar no sitio
trocar() {
    local nova=$1 lugar=$2
    mkdir -p "$(dirname "$lugar")" && rm -rf "$lugar.nova" "$lugar.anterior" && cp -R "$nova" "$lugar.nova" || return 1
    if [ -e "$lugar" ]; then
        mv "$lugar" "$lugar.anterior" || return 1
    fi
    if ! mv "$lugar.nova" "$lugar"; then
        [ -e "$lugar.anterior" ] && mv "$lugar.anterior" "$lugar"
        return 1
    fi
    rm -rf "$lugar.anterior"
}

# Impede duas compilacoes em paralelo e limpa processos filhos em cancelamento
adquirir_bloqueio() {
    local dir=$1
    local lock="$dir/em-uso"
    if ! mkdir "$lock" 2>/dev/null; then
        local outro
        outro=$(cat "$lock/pid" 2>/dev/null)
        if [ -n "$outro" ] && kill -0 "$outro" 2>/dev/null; then
            falha "The game is already being built in another window."
        fi
        rm -rf "$lock"
        mkdir "$lock" || falha "Could not acquire build lock."
    fi
    echo $$ >"$lock/pid"
    trap 'rm -rf "'"$lock"'"' EXIT
    trap 'kill $(jobs -p) 2>/dev/null; rm -rf "'"$lock"'"; exit 130' INT TERM
}

verificar_espaco() {
    local dir=$1 precisa_mb=$2
    local livre
    livre=$(df -k "$dir" 2>/dev/null | awk 'NR == 2 { print int($4 / 1024) }')
    if [ -n "$livre" ] && [ "$livre" -lt "$precisa_mb" ]; then
        falha "Not enough disk space: about $((precisa_mb / 1000)) GB free are needed."
    fi
}
