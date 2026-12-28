# Descarrega e faz as texturas realistas e as personagens em HD, e poe-nas ao pe do jogo gravado. Usado por construir_windows.sh.
#   preparar_conjuntos TRABALHO CODIGO TEXTURAS MODELOS   (os dois ultimos: 1 ou 0). So faz o que faltar ou tiver mudado
# Nada disto entra na pasta do jogo nem no projecto.

# Troca uma pasta por outra. A anterior so e apagada depois de a nova estar no lugar.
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

preparar_conjuntos() {
    local trabalho=$1 codigo=$2 texturas=$3 modelos=$4 dados transf marca grupos=() receita=tools/realista.txt livre
    dados=$(cygpath -u "$APPDATA")/Eight\ Reds
    transf=$trabalho/transferencias
    marca="texturas=$texturas modelos=$modelos $(cat "$AQUI/transferencias.txt" "$AQUI/imagens_dos_modelos.py" "$codigo/tools/realista.txt" "$codigo/tools/make_texture_pack.c" | sha256sum | cut -d' ' -f1)"
    if [ "$(cat "$trabalho/conjuntos.txt" 2>/dev/null)" = "$marca" ] &&
        { [ "$texturas" = 0 ] || [ -f "$dados/texturas/Realista/materiais.txt" ]; } &&
        { [ "$modelos" = 0 ] || [ -f "$dados/personagens/Render96/mario_geo.bin" ]; }; then
        echo "As texturas e as personagens em HD já estão feitas."
        return 0
    fi
    [ "$modelos" = 1 ] && grupos+=(modelos)
    [ "$texturas" = 1 ] && grupos+=(fotos imagens)
    livre=$(df -Pm "$trabalho" | awk 'NR == 2 { print $4 }')
    [ "$livre" -ge 2500 ] || { echo "Falta espaço no disco: são precisos cerca de 2,5 GB livres." >&2; return 1; }
    passo "A descarregar de polyhaven.com e github.com (até 503 MB). O que já veio não se perde"
    python3 -I "$AQUI/transferir.py" "$AQUI/transferencias.txt" "$transf" "${grupos[@]}" | partes || { echo "Uma transferência falhou. Verifica a Internet e tenta de novo." >&2; return 1; }

    parte -1
    rm -rf "$trabalho/modelos" "$trabalho/texturas"
    if [ "$modelos" = 1 ]; then
        # O tar do Windows abre os .7z. O do MSYS2 nao
        mkdir -p "$trabalho/modelos" &&
            "$(cygpath -u "$SYSTEMROOT")/System32/tar.exe" -xf "$(cygpath -m "$transf/modelos/Render96_DynOs_v3.2.7z")" -C "$(cygpath -m "$trabalho/modelos")" --strip-components 1 ||
            { echo "Não foi possível abrir as personagens." >&2; return 1; }
    fi
    if [ "$texturas" = 1 ]; then
        passo "A fazer as texturas realistas"
        rm -rf "$transf/imagens/gfx/modelos"
        if [ "$modelos" = 1 ]; then
            python3 -I "$AQUI/imagens_dos_modelos.py" "$trabalho/modelos" "$transf/imagens/gfx/modelos" || { echo "As personagens não são as esperadas." >&2; return 1; }
        else
            grep -v '^modelos/' "$codigo/tools/realista.txt" >"$trabalho/receita.txt"
            receita=$trabalho/receita.txt
        fi
        (cd "$codigo" && gcc -O2 -pthread tools/make_texture_pack.c -o "$trabalho/make_texture_pack.exe" -lm &&
            "$trabalho/make_texture_pack.exe" "$receita" "$transf/fotos" "$trabalho/texturas" "$transf/imagens/gfx") && [ -f "$trabalho/texturas/materiais.txt" ] ||
            { echo "Não foi possível fazer as texturas." >&2; return 1; }
    fi

    if [ "$texturas" = 1 ]; then trocar "$trabalho/texturas" "$dados/texturas/Realista" || { echo "Não foi possível instalar as texturas. O jogo está aberto?" >&2; return 1; }; fi
    if [ "$modelos" = 1 ]; then trocar "$trabalho/modelos" "$dados/personagens/Render96" || { echo "Não foi possível instalar as personagens. O jogo está aberto?" >&2; return 1; }; fi
    # So da primeira vez, para nao mudar o que a pessoa ja escolheu no menu
    if [ ! -e "$dados/sm64config.txt" ]; then
        {
            [ "$texturas" = 1 ] && echo "gfx_textures Realista"
            [ "$modelos" = 1 ] && echo "gfx_models Render96"
            true
        } >"$dados/sm64config.txt"
    else
        echo "Para as usar: Opções > Gráficos > Mais: cenário"
    fi
    rm -rf "$trabalho/modelos" "$trabalho/texturas" "$trabalho/receita.txt"
    echo "$marca" >"$trabalho/conjuntos.txt"
}
