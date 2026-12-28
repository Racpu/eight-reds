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
        -*) falha "Unknown option: $a" ;;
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
etapa "Checking the Mac and the ROM"
[ "$(uname -s)" = Darwin ] || falha "This only works on macOS."
[ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] || falha "A Mac with Apple silicon (M1 or newer) is needed."
[ -f "$ROM" ] || falha "Choose your ROM first."
[ "$(/usr/bin/shasum -a 1 <"$ROM" | cut -d' ' -f1)" = "$ROM_SHA1" ] || falha "This ROM is not the original US version (.z64). The SHA-1 code doesn't match."
xcode-select -p >/dev/null 2>&1 || falha "Apple's developer tools are missing. Install them with: xcode-select --install"
teste=$(mktemp -d) || falha "Could not create a temporary folder."
echo 'int main(void) { return 0; }' >"$teste/a.c"
if ! saida=$(clang "$teste/a.c" -o "$teste/a" 2>&1); then
    rm -r "$teste"
    echo "$saida"
    case "$saida" in
        *license*) falha "The Xcode license hasn't been accepted. Open Xcode once, accept it, and try again." ;;
        *) falha "Apple's developer tools don't work. Reinstall them with: xcode-select --install" ;;
    esac
fi
rm -r "$teste"

app="$APPS/$NOME"
if [ -e "$app" ] && [ "$(defaults read "$app/Contents/Info" CFBundleIdentifier 2>/dev/null)" != io.github.eight-reds ]; then
    falha "There is another application at $app. Rename it and try again."
fi

mkdir -p "$TRABALHO" "$TRANSF" "$FERRAMENTAS" "$APPS" "$DADOS" || falha "Could not create the folders."
if ! mkdir "$TRABALHO/em-uso" 2>/dev/null; then
    outro=$(cat "$TRABALHO/em-uso/pid" 2>/dev/null)
    if [ -n "$outro" ] && kill -0 "$outro" 2>/dev/null; then
        falha "The game is already being built in another window."
    fi
fi
echo $$ >"$TRABALHO/em-uso/pid"
trap 'rm -rf "$TRABALHO/em-uso"' EXIT
trap 'kill $(jobs -p) 2>/dev/null; exit 130' INT TERM

livre=$(df -k "$TRABALHO" | awk 'NR == 2 { print int($4 / 1024) }')
precisa=1200
[ "$TEXTURAS" = 1 ] && precisa=3000
[ "$livre" -ge "$precisa" ] || falha "Not enough disk space: about $((precisa / 1000)) GB free are needed."

# --- Descarregar
descarregar() { python3 -I "$AQUI/transferir.py" "$AQUI/transferencias.txt" "$TRANSF" "$@" || falha "A download failed. Check your Internet connection and try again: what was already downloaded is kept."; }
etapa "Downloading the build tools"
descarregar ferramentas
if [ "$MODELOS" = 1 ]; then
    etapa "Downloading the HD characters (Render96)"
    descarregar modelos
fi
if [ "$TEXTURAS" = 1 ]; then
    etapa "Downloading the textures (Poly Haven and SM64 Reloaded)"
    descarregar fotos imagens
fi

# --- Ferramentas
etapa "Preparing the tools"
MAKE=$FERRAMENTAS/make/gmake
if [ ! -x "$MAKE" ]; then
    rm -rf "$FERRAMENTAS/make" && mkdir -p "$FERRAMENTAS/make"
    tar -xzf "$TRANSF/ferramentas/make-4.4.1.tar.gz" -C "$FERRAMENTAS/make" --strip-components 1 || falha "Could not open GNU Make."
    (cd "$FERRAMENTAS/make" && ./configure --disable-dependency-tracking --disable-nls && sh build.sh && mv make gmake) || falha "Could not build GNU Make."
fi
echo "@parte 0.7"
SDL=$FERRAMENTAS/sdl
if [ ! -x "$SDL/bin/sdl2-config" ]; then
    rm -rf "$SDL" && mkdir -p "$SDL/bin" "$SDL/lib" "$SDL/include" "$SDL/disco"
    hdiutil attach -quiet -nobrowse -readonly -mountpoint "$SDL/disco" "$TRANSF/ferramentas/SDL2-2.32.10.dmg" || falha "Could not open SDL."
    cp -RL "$SDL/disco/SDL2.framework/Headers" "$SDL/include/SDL2" && cp -L "$SDL/disco/SDL2.framework/SDL2" "$SDL/lib/libSDL2-2.0.0.dylib"
    copiado=$?
    hdiutil detach -quiet "$SDL/disco" || hdiutil detach -quiet -force "$SDL/disco"
    [ "$copiado" = 0 ] || falha "Could not copy SDL."
    chmod u+w "$SDL/lib/libSDL2-2.0.0.dylib"
    install_name_tool -id @rpath/libSDL2-2.0.0.dylib "$SDL/lib/libSDL2-2.0.0.dylib" && codesign --force --sign - "$SDL/lib/libSDL2-2.0.0.dylib" || falha "Could not prepare SDL."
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
echo "@parte 0.85"
BGFX=$FERRAMENTAS/bgfx
. "$AQUI/bgfx_unix.sh"
preparar_bgfx "$BGFX" "$MAKE" || falha "Could not prepare bgfx."

# --- Codigo
etapa "Downloading the game code and applying the changes"
rm -rf "$FONTE" && mkdir -p "$FONTE" || falha "Could not set up the code folder."
if [ ! -d "$TRANSF/codigo.git" ]; then
    git init -q --bare "$TRANSF/codigo.git" || falha "Could not set up git."
fi
if ! git -C "$TRANSF/codigo.git" cat-file -e "$VERSAO_DO_CODIGO^{tree}" 2>/dev/null; then
    git -C "$TRANSF/codigo.git" fetch -q --depth 1 "$CODIGO" "$VERSAO_DO_CODIGO" || falha "Could not download the code from github.com/sm64-port. Check your Internet connection and try again."
fi
echo "@parte 0.6"
git -C "$TRANSF/codigo.git" archive "$VERSAO_DO_CODIGO" | tar -x -C "$FONTE" || falha "Could not copy the code."
cd "$FONTE" || falha "The code folder is missing."
cp -R "$NOSSO/codigo/." . || falha "Could not copy the Eight Reds code."
GIT_CEILING_DIRECTORIES=$TRABALHO git apply --unidiff-zero --whitespace=nowarn "$NOSSO/alteracoes.patch" || falha "Could not apply the changes to the code."
[ -f src/pc/gfx/gfx_bgfx.c ] || falha "The changes were not applied."
cp "$ROM" baserom.us.z64 && chmod u+w baserom.us.z64 || falha "Could not copy the ROM."

# --- Compilar
etapa "Building the game with your ROM"
objetos=330
"$MAKE" -j"$(sysctl -n hw.ncpu)" COLOR=0 VERSION=us ENABLE_OPENGL=1 BGFX_DIR="$BGFX" SDL2_CONFIG="$SDL/bin/sdl2-config" app &
compilador=$!
while kill -0 "$compilador" 2>/dev/null; do
    sleep 1
    find build/us_pc -name '*.o' 2>/dev/null | awk -v t="$objetos" 'END { p = NR / t; if (p > 0.99) p = 0.99; printf "@parte %.3f\n", p }'
done
wait "$compilador" || falha "The build failed. See the log."
codesign --verify --deep "build/us_pc/$NOME" || falha "The game was not signed correctly."

# --- Texturas
if [ "$TEXTURAS" = 1 ] || [ "$MODELOS" = 1 ]; then
    etapa "Making the realistic textures"
    rm -rf "$TRABALHO/modelos" "$TRABALHO/texturas"
fi
if [ "$MODELOS" = 1 ]; then
    mkdir -p "$TRABALHO/modelos"
    tar -xf "$TRANSF/modelos/Render96_DynOs_v3.2.7z" -C "$TRABALHO/modelos" --strip-components 1 || falha "Could not open the characters."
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
    clang -O2 -pthread tools/make_texture_pack.c -o "$FERRAMENTAS/make_texture_pack" -lm &&
        "$FERRAMENTAS/make_texture_pack" "$receita" "$TRANSF/fotos" "$TRABALHO/texturas" "$TRANSF/imagens/gfx" || falha "Could not make the textures."
    [ -f "$TRABALHO/texturas/materiais.txt" ] || falha "The textures are incomplete."
fi

# --- Instalar
etapa "Installing"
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
if [ "$TEXTURAS" = 1 ]; then trocar "$TRABALHO/texturas" "$DADOS/texturas/Realista" || falha "Could not install the textures."; fi
if [ "$MODELOS" = 1 ]; then trocar "$TRABALHO/modelos" "$DADOS/personagens/Render96" || falha "Could not install the characters."; fi
trocar "build/us_pc/$NOME" "$app" || falha "Could not install the game in $APPS."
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
