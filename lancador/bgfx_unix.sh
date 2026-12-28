# Descarrega e compila o bgfx em macOS e Linux. Usado por construir.sh e construir_linux.sh.
#   preparar_bgfx PASTA [MAKE_BIN]   deixa em PASTA o bgfx, o bx e o bimg, nas versoes certas. So faz o que faltar
BGFX_VERSOES="bgfx=9c4e632e52d4b6691807b917c790f43a7a362e6e bx=c2be5e0797dcca980bbaa9cd78ad55b643108f6f bimg=a5c0eb2f4fbbdc65f9e985231c6c2b5329cebf39"

descarregar_bgfx() { # PASTA NOME VERSAO
    local dir=$1/$2
    [ "$(git -C "$dir" rev-parse -q --verify HEAD 2>/dev/null)" = "$3" ] && return 0
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir" && git -C "$dir" remote add origin "https://github.com/bkaradzic/$2.git" || return 1
        # Os exemplos sao a maior parte e nao sao precisos
        git -C "$dir" config core.autocrlf false
        git -C "$dir" sparse-checkout set --no-cone '/*' '!/examples/' '!/docs/' || return 1
    fi
    git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$3" && git -C "$dir" checkout -q --detach "$3"
}

preparar_bgfx() {
    local pasta=$1 make_bin=${2:-make} os alvo genie config jobs v pids=() p certo=1 feito
    os=$(uname -s)
    if [ "$os" = Darwin ]; then
        if [ "$(uname -m)" = arm64 ]; then alvo=osx-arm64; else alvo=osx-x64; fi
        genie=../bx/tools/bin/darwin/genie
        config=release
        jobs=$(sysctl -n hw.ncpu)
    else
        alvo=linux-gcc
        genie=../bx/tools/bin/linux/genie
        config=release64
        jobs=$(nproc)
    fi
    feito=$pasta/feito-$alvo.txt
    [ -f "$feito" ] && [ "$(cat "$feito")" = "$BGFX_VERSOES" ] && return 0
    mkdir -p "$pasta" || return 1
    for v in $BGFX_VERSOES; do
        descarregar_bgfx "$pasta" "${v%%=*}" "${v#*=}" & pids+=($!)
    done
    for p in "${pids[@]}"; do wait "$p" || certo=0; done
    [ $certo = 1 ] || { echo "Could not download bgfx. Check your Internet connection." >&2; return 1; }
    if ! (
        cd "$pasta/bgfx" &&
        if [ "$os" = Darwin ]; then export MACOSX_DEPLOYMENT_TARGET=11.0; fi &&
        "$genie" --gcc="$alvo" gmake &&
        "$make_bin" -R -C ".build/projects/gmake-$alvo" "config=$config" -j"$jobs" bx bimg bgfx
    ) >"$pasta/compilar.log" 2>&1; then
        grep -nE 'error|\*\*\*' "$pasta/compilar.log" | head -10
        echo "Could not build bgfx. The log is in $pasta/compilar.log" >&2
        return 1
    fi
    echo "$BGFX_VERSOES" >"$feito"
}
