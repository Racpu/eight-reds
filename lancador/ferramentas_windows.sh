# Instala no MSYS2 o que falta para compilar. Usado por construir_windows.sh e codigo.sh, com ". ferramentas_windows.sh".
case "${MSYSTEM:-}" in
    UCRT64 | MINGW64) ;;
    *) echo "[ERRO] Isto tem de correr no MSYS2, na janela UCRT64. Usa os ficheiros .bat." >&2; exit 1 ;;
esac
export OS=Windows_NT # O Makefile do jogo so assim sabe que e Windows, e algumas consolas nao o dizem
pacotes=(git make python "$MINGW_PACKAGE_PREFIX-gcc" "$MINGW_PACKAGE_PREFIX-SDL2" "$MINGW_PACKAGE_PREFIX-glew")
if ! pacman -Q "${pacotes[@]}" >/dev/null 2>&1; then
    confirmar=()
    if [ -n "${ER_LANCADOR:-}" ]; then # A janela ja disse o que se instala, e nao ha onde responder
        confirmar=(--noconfirm)
        echo "@passo A instalar as ferramentas de compilação no MSYS2"
        echo "@parte -1"
        echo "@cancelar 0" # Parar o pacman a meio estragava o MSYS2
    else
        echo "O MSYS2 vai mostrar o que falta instalar e pedir confirmação:"
    fi
    # Um MSYS2 acabado de instalar pode ainda nao ter a lista de pacotes
    ls /var/lib/pacman/sync/*.db >/dev/null 2>&1 || pacman -Sy
    pacman -S --needed ${confirmar[@]+"${confirmar[@]}"} "${pacotes[@]}" || { echo "[ERRO] Não foi possível instalar as ferramentas. Actualiza o MSYS2 com: pacman -Syu" >&2; exit 1; }
    [ -z "${ER_LANCADOR:-}" ] || echo "@cancelar 1"
fi
