#!/bin/bash
# Compila o jogo neste Mac a partir da ROM de quem o usa. E chamado pelo lancador, mas tambem funciona no Terminal:
#   construir.sh ROM.z64 [--sem-texturas] [--sem-modelos] [--guardar]
#
#   --sem-texturas  fica com as texturas originais
#   --sem-modelos   fica com as personagens originais
#   --guardar       nao apaga o codigo e as transferencias no fim
#
# O que escreve para o lancador: "@etapa TEXTO", "@parte 0..1" (da etapa), "@erro TEXTO" e "@fim APLICACAO".
# Pastas: L64_TRABALHO (temporaria), L64_APPS (onde fica o jogo) e L64_DADOS (texturas, modelos e definicoes).
set -uo pipefail

ROM_SHA1=9bef1128717f958171a4afac3ed78ee2bb4e86ce # Versao US, .z64
CODIGO=https://github.com/sm64-port/sm64-port.git
VERSAO_DO_CODIGO=2b17d081c9798b31b91dc71f37994b0da28cffc9
AQUI=$(cd "$(dirname "$0")" && pwd)
# Dentro do launcher esta tudo junto. No repositorio, o codigo esta na pasta de cima.
NOSSO=$AQUI
[ -d "$NOSSO/codigo" ] || NOSSO=$(dirname "$AQUI")
NOME="Eight Reds.app"

etapa() { echo "@etapa $1"; }
falha() {
    echo "@erro $1"
    exit 1
}

ROM= TEXTURAS=1 MODELOS=1 GUARDAR=0
for a in "$@"; do
    case "$a" in
        --sem-texturas) TEXTURAS=0 ;;
        --sem-modelos) MODELOS=0 ;;
        --guardar) GUARDAR=1 ;;
        -*) falha "Opção desconhecida: $a" ;;
        *) ROM=$a ;;
    esac
done

# Nada do que a pessoa tenha instalado entra na compilacao, para dar o mesmo resultado em todos os Macs
export PATH=/usr/bin:/bin:/usr/sbin:/sbin LC_ALL=en_US.UTF-8
unset MAKEFLAGS CFLAGS LDFLAGS CPATH LIBRARY_PATH SDKROOT PYTHONPATH PYTHONHOME GIT_DIR GIT_WORK_TREE

DADOS=${L64_DADOS:-$HOME/Library/Application Support/sm64-port}
if [ -n "${L64_APPS:-}" ]; then
    APPS=$L64_APPS
else
    APPS=$HOME/Applications
fi
TRABALHO=${L64_TRABALHO:-$HOME/Library/Caches/sm64-port-lancador}
case "$TRABALHO" in # O make nao aceita espacos nos caminhos
    *[[:space:]]*) TRABALHO=/Users/Shared/sm64-port-lancador-$(id -u) ;;
esac
FERRAMENTAS=$TRABALHO/ferramentas
TRANSF=$TRABALHO/transferencias
FONTE=$TRABALHO/codigo

# --- Verificar
etapa "A verificar o Mac e a ROM"
[ "$(uname -s)" = Darwin ] || falha "Isto só funciona no macOS."
[ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] || falha "É preciso um Mac com Apple silicon (M1 ou mais recente)."
[ -f "$ROM" ] || falha "Escolhe primeiro a tua ROM."
[ "$(/usr/bin/shasum -a 1 <"$ROM" | cut -d' ' -f1)" = "$ROM_SHA1" ] || falha "Esta ROM não é a versão US original (.z64). O código SHA-1 não corresponde."
xcode-select -p >/dev/null 2>&1 || falha "Faltam as ferramentas de programação da Apple. Instala-as com: xcode-select --install"
teste=$(mktemp -d) || falha "Não foi possível criar uma pasta temporária."
echo 'int main(void) { return 0; }' >"$teste/a.c"
if ! saida=$(clang "$teste/a.c" -o "$teste/a" 2>&1); then
    rm -r "$teste"
    echo "$saida"
    case "$saida" in
        *license*) falha "Falta aceitar a licença do Xcode. Abre o Xcode uma vez, aceita, e tenta de novo." ;;
        *) falha "As ferramentas de programação da Apple não funcionam. Reinstala-as com: xcode-select --install" ;;
    esac
fi
rm -r "$teste"

app="$APPS/$NOME"
if [ -e "$app" ] && [ "$(defaults read "$app/Contents/Info" CFBundleIdentifier 2>/dev/null)" != io.github.eight-reds ]; then
    falha "Já existe outra aplicação em $app. Muda-lhe o nome e tenta de novo."
fi

mkdir -p "$TRABALHO" "$TRANSF" "$FERRAMENTAS" "$APPS" "$DADOS" || falha "Não foi possível criar as pastas."
if ! mkdir "$TRABALHO/em-uso" 2>/dev/null; then
    outro=$(cat "$TRABALHO/em-uso/pid" 2>/dev/null)
    if [ -n "$outro" ] && kill -0 "$outro" 2>/dev/null; then
        falha "O jogo já está a ser compilado noutra janela."
    fi
fi
echo $$ >"$TRABALHO/em-uso/pid"
trap 'rm -rf "$TRABALHO/em-uso"' EXIT
trap 'kill $(jobs -p) 2>/dev/null; exit 130' INT TERM

livre=$(df -k "$TRABALHO" | awk 'NR == 2 { print int($4 / 1024) }')
precisa=1200
[ "$TEXTURAS" = 1 ] && precisa=3000
[ "$livre" -ge "$precisa" ] || falha "Falta espaço no disco: são precisos cerca de $((precisa / 1000)) GB livres."

# --- Descarregar
descarregar() { python3 -I "$AQUI/transferir.py" "$AQUI/transferencias.txt" "$TRANSF" "$@" || falha "Uma transferência falhou. Verifica a Internet e tenta de novo: o que já veio não se perde."; }
etapa "A descarregar as ferramentas de compilação"
descarregar ferramentas
if [ "$MODELOS" = 1 ]; then
    etapa "A descarregar as personagens em HD (Render96)"
    descarregar modelos
fi
if [ "$TEXTURAS" = 1 ]; then
    etapa "A descarregar as texturas (Poly Haven e SM64 Reloaded)"
    descarregar fotos imagens
fi

# --- Ferramentas
etapa "A preparar as ferramentas"
MAKE=$FERRAMENTAS/make/gmake
if [ ! -x "$MAKE" ]; then
    rm -rf "$FERRAMENTAS/make" && mkdir -p "$FERRAMENTAS/make"
    tar -xzf "$TRANSF/ferramentas/make-4.4.1.tar.gz" -C "$FERRAMENTAS/make" --strip-components 1 || falha "Não foi possível abrir o GNU Make."
    (cd "$FERRAMENTAS/make" && ./configure --disable-dependency-tracking --disable-nls && sh build.sh && mv make gmake) || falha "Não foi possível compilar o GNU Make."
fi
echo "@parte 0.7"
SDL=$FERRAMENTAS/sdl
if [ ! -x "$SDL/bin/sdl2-config" ]; then
    rm -rf "$SDL" && mkdir -p "$SDL/bin" "$SDL/lib" "$SDL/include" "$SDL/disco"
    hdiutil attach -quiet -nobrowse -readonly -mountpoint "$SDL/disco" "$TRANSF/ferramentas/SDL2-2.32.10.dmg" || falha "Não foi possível abrir o SDL."
    cp -RL "$SDL/disco/SDL2.framework/Headers" "$SDL/include/SDL2" && cp -L "$SDL/disco/SDL2.framework/SDL2" "$SDL/lib/libSDL2-2.0.0.dylib"
    copiado=$?
    hdiutil detach -quiet "$SDL/disco" || hdiutil detach -quiet -force "$SDL/disco"
    [ "$copiado" = 0 ] || falha "Não foi possível copiar o SDL."
    chmod u+w "$SDL/lib/libSDL2-2.0.0.dylib"
    install_name_tool -id @rpath/libSDL2-2.0.0.dylib "$SDL/lib/libSDL2-2.0.0.dylib" && codesign --force --sign - "$SDL/lib/libSDL2-2.0.0.dylib" || falha "Não foi possível preparar o SDL."
    ln -s libSDL2-2.0.0.dylib "$SDL/lib/libSDL2.dylib"
    cat >"$SDL/bin/sdl2-config" <<FIM
#!/bin/sh
for a in "\$@"; do
    case "\$a" in
        --prefix) echo "$SDL" ;;
        --cflags) echo "-I$SDL/include/SDL2 -D_THREAD_SAFE" ;;
        --libs) echo "-L$SDL/lib -lSDL2" ;;
        --version) echo 2.32.10 ;;
    esac
done
FIM
    chmod +x "$SDL/bin/sdl2-config"
fi

# --- Codigo
etapa "A descarregar o código do jogo e a aplicar as alterações"
rm -rf "$FONTE" && mkdir -p "$FONTE" || falha "Não foi possível preparar a pasta do código."
if [ ! -d "$TRANSF/codigo.git" ]; then
    git init -q --bare "$TRANSF/codigo.git" || falha "Não foi possível preparar o git."
fi
if ! git -C "$TRANSF/codigo.git" cat-file -e "$VERSAO_DO_CODIGO^{tree}" 2>/dev/null; then
    git -C "$TRANSF/codigo.git" fetch -q --depth 1 "$CODIGO" "$VERSAO_DO_CODIGO" || falha "Não foi possível descarregar o código de github.com/sm64-port. Verifica a Internet e tenta de novo."
fi
echo "@parte 0.6"
git -C "$TRANSF/codigo.git" archive "$VERSAO_DO_CODIGO" | tar -x -C "$FONTE" || falha "Não foi possível copiar o código."
cd "$FONTE" || falha "Falta a pasta do código."
cp -R "$NOSSO/codigo/." . || falha "Não foi possível copiar o código do Eight Reds."
GIT_CEILING_DIRECTORIES=$TRABALHO git apply --unidiff-zero --whitespace=nowarn "$NOSSO/alteracoes.patch" || falha "Não foi possível aplicar as alterações ao código."
[ -f src/pc/gfx/gfx_metal.m ] || falha "As alterações não ficaram aplicadas."
cp "$ROM" baserom.us.z64 && chmod u+w baserom.us.z64 || falha "Não foi possível copiar a ROM."

# --- Compilar
etapa "A compilar o jogo com a tua ROM"
objetos=330
"$MAKE" -j"$(sysctl -n hw.ncpu)" COLOR=0 VERSION=us SDL2_CONFIG="$SDL/bin/sdl2-config" app &
compilador=$!
while kill -0 "$compilador" 2>/dev/null; do
    sleep 1
    find build/us_metal -name '*.o' 2>/dev/null | awk -v t="$objetos" 'END { p = NR / t; if (p > 0.99) p = 0.99; printf "@parte %.3f\n", p }'
done
wait "$compilador" || falha "A compilação falhou. Vê o registo."
codesign --verify --deep "build/us_metal/$NOME" || falha "O jogo compilado não ficou bem assinado."

# --- Texturas
if [ "$TEXTURAS" = 1 ] || [ "$MODELOS" = 1 ]; then
    etapa "A fazer as texturas realistas"
    rm -rf "$TRABALHO/modelos" "$TRABALHO/texturas"
fi
if [ "$MODELOS" = 1 ]; then
    mkdir -p "$TRABALHO/modelos"
    tar -xf "$TRANSF/modelos/Render96_DynOs_v3.2.7z" -C "$TRABALHO/modelos" --strip-components 1 || falha "Não foi possível abrir as personagens."
fi
if [ "$TEXTURAS" = 1 ]; then
    receita=tools/realista.txt
    rm -rf "$TRANSF/imagens/gfx/modelos"
    if [ "$MODELOS" = 1 ]; then
        python3 -I "$AQUI/imagens_dos_modelos.py" "$TRABALHO/modelos" "$TRANSF/imagens/gfx/modelos" || falha "As personagens não são as esperadas."
    else
        grep -v '^modelos/' tools/realista.txt >"$TRABALHO/receita.txt"
        receita=$TRABALHO/receita.txt
    fi
    clang -O2 -fobjc-arc -framework Foundation -framework CoreGraphics -framework ImageIO tools/make_texture_pack.m -o "$FERRAMENTAS/make_texture_pack" &&
        "$FERRAMENTAS/make_texture_pack" "$receita" "$TRANSF/fotos" "$TRABALHO/texturas" "$TRANSF/imagens/gfx" || falha "Não foi possível fazer as texturas."
    [ -f "$TRABALHO/texturas/materiais.txt" ] || falha "As texturas ficaram incompletas."
fi

# --- Instalar
etapa "A instalar"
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
if [ "$TEXTURAS" = 1 ]; then trocar "$TRABALHO/texturas" "$DADOS/texturas/Realista" || falha "Não foi possível instalar as texturas."; fi
if [ "$MODELOS" = 1 ]; then trocar "$TRABALHO/modelos" "$DADOS/personagens/Render96" || falha "Não foi possível instalar as personagens."; fi
trocar "build/us_metal/$NOME" "$app" || falha "Não foi possível instalar o jogo em $APPS."
# So da primeira vez, para nao mudar o que a pessoa ja escolheu no menu
if [ ! -e "$DADOS/sm64config.txt" ]; then
    {
        [ "$TEXTURAS" = 1 ] && echo "gfx_textures Realista"
        [ "$MODELOS" = 1 ] && echo "gfx_models Render96"
        true
    } >"$DADOS/sm64config.txt"
fi

cd "$TRABALHO" || exit 1
# O codigo tem uma copia da ROM e o que saiu dela, por isso nunca fica guardado sem ser pedido
if [ "$GUARDAR" = 0 ]; then
    rm -rf "$FONTE" "$TRABALHO/modelos" "$TRABALHO/texturas" "$TRABALHO/receita.txt" "$TRANSF" "$FERRAMENTAS"
fi
echo "@parte 1"
echo "@fim $app"
