# Eight Reds

*[English version](README.md)*

Um projeto de fãs, gratuito e não oficial: uma versão para computador do clássico de plataformas de 1996, com motor gráfico unificado em **bgfx** (Metal no Mac, DirectX 11/12, OpenGL e Vulkan no Windows, Vulkan e OpenGL em Linux), texturas realistas com relevo, tempo dinâmico, ciclo de dia e noite, e controlos modernos de PC.

> [!IMPORTANT]
> **Aqui só há código.** Não existe ROM, nem imagens, sons, músicas, modelos do jogo ou o executável compilado. Cada utilizador compila o jogo no seu computador a partir da sua própria cópia legal do jogo original.
>
> Este projeto não é afiliado, patrocinado nem aprovado pela Nintendo. *Super Mario 64* e as suas personagens são propriedade da Nintendo.

---

## Índice

- [O que inclui](#o-que-inclui)
- [Antes de começar (requisitos)](#antes-de-começar-requisitos)
- [Compilar passo a passo](#compilar-passo-a-passo)
  - [macOS](#macos)
  - [Windows](#windows)
  - [Linux](#linux)
- [Como jogar e configurar](#como-jogar-e-configurar)
- [Onde ficam os jogos gravados e as texturas](#onde-ficam-os-jogos-gravados-e-as-texturas)
- [Resolução de problemas](#resolução-de-problemas)
- [Para programadores (alterar o código)](#para-programadores-alterar-o-código)
- [O que é descarregado automaticamente](#o-que-é-descarregado-automaticamente)
- [Contribuir, licença e créditos](#contribuir-licença-e-créditos)

---

## O que inclui

| Funcionalidade | macOS | Windows | Linux |
|---|:---:|:---:|:---:|
| Teclado, rato e comando configuráveis, câmara livre | Sim | Sim | Sim |
| 60 FPS, ecrã inteiro, menu de opções | Sim | Sim | Sim |
| Motor gráfico (via `bgfx`) | Metal | DirectX 11, DirectX 12, OpenGL, Vulkan | Vulkan, OpenGL |
| Alternativa clássica (`Old OpenGL`) | Sim | Sim | Sim |
| Chuva, neve, vento, folhas, ícones 3D animados, ver mais longe | Sim | Sim | Sim |
| Texturas realistas com relevo e personagens HD (opcionais) | Sim | Sim | Sim |
| Relva 3D reativa aos passos, flores, árvores, corrimões, pontes de corda 3D, engrenagens do TTC e grades metálicas | Sim | Sim | Sim |
| Água realista com ondas do Mario, cascatas procedurais, poças com drenagem, lama e pegadas | Sim | Sim | Sim |
| Dia/noite com Via Láctea e estrelas cadentes, ACES Filmic + exposição adaptativa, *god rays* (céu/castelo/água) e luzes dinâmicas | Sim | Sim | Sim |
| Metal Mario cromado líquido, Vanish Mario cristalino, rastos do Wing Cap, neve cintilante ao sol e faíscas em chamas | Sim | Sim | Sim |
| Portal 3D com paralaxe na porta do castelo e quadros com paralaxe 3D viva | Sim | Sim | Sim |
| Borboletas de dia, gaivotas costeiras, pirilampos, folhas no vento e a voar sob os pés | Sim | Sim | Sim |
| Vapor de respiração na neve, poeira/cinzas em derrapagens, bolas 3D em metal forjado e estuque clássico no castelo | Sim | Sim | Sim |
| Escolha do filtro das texturas, resolução 3D e 4 perfis de Qualidade (Baixo / Médio / Alto / Ultra) | Sim | Sim | Sim |
| Modo `Classic` / `Enhanced` (`F2`), Modo Fotografia (`F3`: hora/clima, *bokeh*, exportar PNG) e contador de Moedas Vermelhas | Sim | Sim | Sim |
| Relâmpagos e trovões, passos por superfície, eco em interiores/cavernas, biomas sonoros (mar/neve/BBH), *Speedrun* e QoL | Sim | Sim | Sim |

### Clássico (1996) vs. Eight Reds

| Aspeto | Modo Clássico (`F2`) | Eight Reds Melhorado |
|---|---|---|
| Iluminação e Céu | Iluminação original | Ciclo dia/noite, Via Láctea e estrelas cadentes, ACES Filmic + adaptação de exposição, *god rays* (céu/castelo/água), luzes pontuais e sombras de contacto suaves |
| Água e Neve | Texturas planas clássicas | Ondas e espuma à volta do Mario, cascatas procedurais, poças com drenagem em pontes, neve cintilante ao sol e pegadas persistentes |
| Mundo e Personagens | Sprites 2D estáticos | Relva 3D reativa, pontes de corda e engrenagens do TTC em 3D, Metal Cap cromado, Vanish Cap cristalino, rastos do Wing Cap, borboletas, gaivotas e pirilampos |
| Detalhes do Castelo | Porta preta e quadros planos | Portal 3D com paralaxe (ponte/átrio), quadros com paralaxe 3D viva, paredes em estuque clássico e bolas 3D |
| Câmara, HUD e Áudio | HUD e som originais de 1996 | Câmara livre 360°, Modo Fotografia (`P`/`F12` PNG), contador de Moedas Vermelhas, Temporizador *Speedrun*, passos por superfície, eco interior e biomas sonoros |

> [!NOTE]
> **Estado das plataformas:** o motor unificado `bgfx` substituiu o código duplicado antigo. Windows e Linux ainda são experimentais — se encontrares algum erro, abre um *Issue* com o ficheiro de log e o modelo da tua placa gráfica.

---

## Antes de começar (requisitos)

1. **A tua ROM original (versão US)**:
   - Aceita `.z64`, `.n64` ou `.v64` (o script converte automaticamente a ordem de bytes se for preciso).
   - O programa valida o código SHA-1 da ROM US antes de compilar. **Não peças nem partilhes ROMs aqui.**
2. **Ligação à Internet** (para descarregar o `sm64-port`, o `bgfx`, as ferramentas de compilação e, opcionalmente, os pacotes de texturas e modelos HD).
3. **Espaço livre em disco durante a compilação**:
   - ~1,5 GB sem texturas/modelos HD, ou **3 a 5 GB** com texturas realistas e personagens HD.
4. **Descarregar este repositório**:
   - Carrega em **Code > Download ZIP** aqui no GitHub e extrai o ZIP inteiro para uma pasta **sem caracteres especiais** (evita caminhos demasiado longos), **ou** clona com Git:
     ```bash
     git clone https://github.com/Racpu/eight-reds.git
     cd eight-reds
     ```

---

## Compilar passo a passo

### macOS

**Requisitos:** macOS 11 ou mais recente (Apple silicon recomendado), ferramentas de linha de comandos da Apple (`xcode-select --install`) e Internet.

#### Opção A — Com janela gráfica (mais simples)
1. Abre `Eight Reds Launcher.command`.
   - Da primeira vez o macOS pode bloquear o ficheiro: vai a **Definições do Sistema > Privacidade e segurança**, desliza para baixo e carrega em **Abrir mesmo assim**.
2. Escolhe (ou arrasta) a tua ROM US.
3. Marca ou desmarca as caixas de **texturas realistas** e **personagens em HD**.
4. Carrega em **Build** e aguarda alguns minutos (na primeira vez compila também o `bgfx`, o `gmake` e o `SDL2`).
5. Quando terminar, carrega em **Play**.

O jogo fica instalado em `~/Applications/Eight Reds.app`.

#### Opção B — Pelo Terminal
```bash
# Abre um seletor para escolher a ROM e compila com tudo:
./compilar_mac.command

# Ou indicando logo a ROM:
./compilar_mac.command /caminho/para/baserom.us.z64

# Aspeto original (sem texturas realistas nem personagens HD, mais rápido):
./compilar_mac.command /caminho/para/baserom.us.z64 --sem-texturas --sem-modelos
```

O registo completo fica em `compilar_mac.log`.

---

### Windows

**Requisitos:** Windows 10 ou 11 de 64 bits, Internet e ~5 GB livres durante a compilação.

#### Opção A — Com janela gráfica (mais simples)
1. **Extrai o ZIP inteiro** para uma pasta (não corras o ficheiro de dentro do ZIP).
2. Abre `Eight Reds Launcher.bat`.
   - Se o Windows SmartScreen avisar, carrega em **Mais informações > Executar mesmo assim**.
3. Escolhe (ou arrasta) a tua ROM US e escolhe se queres as texturas realistas e as personagens HD.
4. Carrega em **Build**.
   - Se o [MSYS2](https://www.msys2.org) ainda não estiver instalado em `C:\msys64`, o launcher propõe instalá-lo automaticamente.
5. Aguarda alguns minutos e carrega em **Play**.

O jogo fica em `jogo\Eight Reds.exe`. Em caso de erro, carrega em **Show log** (ou abre `compilar_windows.log`).

#### Opção B — Sem janela gráfica
Com o [MSYS2](https://www.msys2.org) já instalado, basta **arrastar a tua ROM** para cima de `compilar_windows.bat` (ou abrir `compilar_windows.bat` e colar o caminho da ROM).

---

### Linux

**Requisitos:** Linux de 64 bits, ligação à Internet e pacotes de compilação (`gcc`, `g++`, `make`, `python3`, `git`, `SDL2`, `libusb-1.0`, `ALSA`, `PulseAudio`, `OpenGL`, `X11`, `Xrandr`, e `7z` ou `bsdtar` para modelos HD).

#### 1. Instalar as dependências do sistema

* **Debian / Ubuntu / Linux Mint / Pop!_OS:**
  ```bash
  sudo apt update
  sudo apt install build-essential git python3 python3-tk pkg-config libsdl2-dev libusb-1.0-0-dev libasound2-dev libpulse-dev libgl-dev libx11-dev libxrandr-dev p7zip-full
  ```
* **Fedora:**
  ```bash
  sudo dnf install gcc gcc-c++ make git python3 python3-tkinter pkgconf-pkg-config SDL2-devel libusb1-devel alsa-lib-devel pulseaudio-libs-devel mesa-libGL-devel libX11-devel libXrandr-devel p7zip-plugins
  ```
* **Arch Linux / Manjaro / SteamOS:**
  ```bash
  sudo pacman -S base-devel git python tk pkgconf sdl2 libusb alsa-lib libpulse libgl libx11 libxrandr p7zip
  ```

#### 2. Compilar e jogar

##### Opção A — Com janela gráfica (mais simples)
```bash
chmod +x "Eight Reds Launcher.sh"
./"Eight Reds Launcher.sh"
```
1. Na janela, carrega em **Choose ROM...** e seleciona a tua ROM US.
2. Escolhe se queres as texturas realistas e as personagens em HD.
3. Carrega em **Build** e aguarda alguns minutos. No fim, carrega em **Play**.

##### Opção B — Pelo Terminal
```bash
chmod +x compilar_linux.sh

# Com caminho direto para a ROM:
./compilar_linux.sh /caminho/para/baserom.us.z64

# Ou sem argumentos (abre seletor zenity/kdialog ou pede o caminho no Terminal):
./compilar_linux.sh

# Opcional — compilar sem texturas realistas nem personagens HD:
./compilar_linux.sh /caminho/para/baserom.us.z64 --sem-texturas --sem-modelos
```

Para jogar depois pelo Terminal:
```bash
./jogo/eight-reds
```

O registo completo fica em `compilar_linux.log`.

---

## Como jogar e configurar

O menu do jogo está em inglês. Ao arrancar (ou a partir da pausa com `R` / `RT`), podes personalizar tudo.

### Comandos predefinidos (`PC game`)

Tudo pode ser alterado em **Controls** (cada ação aceita até duas teclas/botões).

| Ação | Teclado e rato | Comando (Gamepad) |
|---|---|---|
| Andar | `W` `A` `S` `D` | Manípulo esquerdo |
| Saltar | `Espaço` | `A` |
| Atacar e agarrar | Botão esquerdo do rato ou `E` | `X` ou `B` |
| Agachar | `Shift` ou `Ctrl` esquerdo | `LT` ou `LB` |
| Rodar a câmara | Rato ou setas | Manípulo direito |
| Afastar/modo da câmara | `R` ou botão do meio | `RT` ou `RB` |
| Recentragem rápida da câmara | `Tab` ou duplo toque em `R` | `R3` ou duplo toque em `RT` |
| Pausa | `Enter` ou `Esc` | `Start` |
| Abrir menu (na pausa) | `R` | `RT` |
| Alternar Classic / Enhanced | `F2` | Menu > Visuals |
| Modo Fotografia (câmara livre) | `F3` (`WASD` voar, roda zoom, `Esc` sair) | Menu pausa > Photo mode |
| Ecrã inteiro | `Cmd + F` (Mac) / `F10` (Windows e Linux) | Menu > Graphics |

> O esquema **Original** em **Controls > Scheme** repõe as teclas clássicas do `sm64-port` e a câmara de 1996.

### Menu de opções

- **Visuals**: alterna todas as melhorias de uma vez entre **Classic** (aspeto original de 1996) e **Enhanced** (todas as melhorias ligadas) — ou em tempo real com `F2`. Podes continuar a personalizar cada opção individualmente (`Custom`).
- **Graphics**: escolhe o nível geral (**Quality**: `Low` / `Medium` / `High` / `Maximum`), **Full screen**, **Graphics engine** (requer reiniciar o jogo), **FPS** (`30` ou `60`), **3D resolution** (`100%`, `75%`, `60%` ou `50%` — mantém o HUD e o texto sempre nítidos), **Weather** e **Day and night**.
- **Controls**: **Scheme**, **Free camera**, **Camera speed**, **Invert up and down**, **Rumble** (vibração háptica do comando) e remapeamento completo de teclado/rato e comando.
- **Gameplay**: opções opcionais de conforto — **Stay in level** (continuar no nível depois de apanhar uma estrela), **No Game Over** (as vidas nunca descem abaixo de 1) e **Wall slide** (deslizamento suave em paredes para facilitar *wall kicks*).
- **Photo mode** (menu de pausa ou `F3`): congela o jogo, esconde o HUD e permite voar livremente com a câmara e ajustar o zoom/FOV.
- **More: screen**: **Texture filter** (`Pixels`, `Smooth`, `Sharp 4x/8x/16x`), **Smooth edges** (anti-aliasing 1x/2x/4x), **See farther**, **Animated icons**, **Auto-hide HUD** (esconde o HUD automaticamente) e contador de FPS/resolução.
- **More: scenery**: ativa/desativa **Textures** (`Realistic` / `original`), **Characters** (`Render96` / `original`), relevo (**Relief**), relva 3D (com cache de CPU), árvores reais, sombras reais, pegadas, poças e lama, brilho nas estrelas/moedas, **Player and weather** (sacudir água/neve, limpar lama, bafo no frio e gotas) e água realista.
- **More: weather and effects**: chuva, nuvens em movimento, vento, **Ambient audio** (relâmpagos e trovões, pássaros de dia, grilos de noite, crepitar vulcânico e som abafado debaixo de água), partículas, neblina distante, sombras de contacto (AO), brilho (bloom) e cores vivas.

---

## Onde ficam os jogos gravados e as texturas

Os jogos gravados (`sm64_save_file.bin`), a configuração (`sm64config.txt`), as texturas (`texturas/`) e as personagens (`personagens/`) ficam na pasta de dados do teu utilizador:

| Sistema | Pasta de dados | Executável |
|---|---|---|
| **macOS** | `~/Library/Application Support/sm64-port` | `~/Applications/Eight Reds.app` |
| **Windows** | `%APPDATA%\Eight Reds` | `jogo\Eight Reds.exe` |
| **Linux** | `~/.local/share/Eight Reds` | `jogo/eight-reds` |

---

## Resolução de problemas

<details>
<summary><strong>A ROM é rejeitada ("SHA-1 doesn't match")</strong></summary>

Apenas a versão **US (NTSC-U)** original de 8 MB é suportada (`.z64`, `.n64` ou `.v64`). ROMs europeias (PAL), japonesas, modificadas ou comprimidas (`.zip`/`.7z`) não funcionam — extrai o ficheiro antes de o escolheres.
</details>

<details>
<summary><strong>O jogo fecha ao abrir ou o ecrã fica preto</strong></summary>

O jogo deteta automaticamente se o motor gráfico escolhido falhar ao iniciar e tenta o seguinte na vez seguinte. Se quiseres forçar outro motor manualmente:
- Abre o jogo > **Graphics > Graphics engine** e muda para outro motor (ex.: `DirectX 11`, `Vulkan`, `OpenGL` ou `Old OpenGL`), depois fecha e volta a abrir.
- Em último recurso, apaga ou edita a linha `gfx_renderer` em `sm64config.txt` na tua pasta de dados.
</details>

<details>
<summary><strong>O jogo corre lento (menos de 60 FPS)</strong></summary>

1. Em **Graphics > Quality**, muda para `Medium` ou `Low`.
2. Em **Graphics > 3D resolution**, escolhe `75%`, `60%` ou `50%` (melhora muito o desempenho mantendo os textos nítidos).
3. Em **More: screen > Smooth edges**, reduz para `2x` ou `Off`, ou em **More: scenery > 3D grass** escolhe `Normal` ou `Off`.
</details>

<details>
<summary><strong>macOS: erro de licença do Xcode ou "developer tools don't work"</strong></summary>

Corre no Terminal:
```bash
xcode-select --install
```
Se já tiveres o Xcode instalado, abre-o uma vez para aceitar a licença (ou corre `sudo xcodebuild -license accept`).
</details>

<details>
<summary><strong>Linux: erro ao abrir em Wayland ou bibliotecas em falta</strong></summary>

Se o teu driver tiver problemas em Wayland, podes testar com XWayland/X11:
```bash
SDL_VIDEODRIVER=x11 ./jogo/eight-reds
```
</details>

---

## Para programadores (alterar o código)

Este repositório guarda apenas o código próprio (`codigo/`), o diff sobre o `sm64-port` (`alteracoes.patch`) e os scripts (`lancador/`). **Não edites `codigo/` nem `alteracoes.patch` à mão** — usa o fluxo de pasta de trabalho:

### macOS e Linux
```bash
# 1. Cria/atualiza a pasta de trabalho completa em ~/eight-reds-codigo
./lancador/codigo.sh abrir /caminho/para/baserom.us.z64

# 2. Altera os ficheiros em ~/eight-reds-codigo e compila lá
#    (passa BGFX_DIR com o caminho onde o bgfx foi compilado)

# 3. Se alterares shaders em src/pc/gfx/shaders/:
bash tools/compile_shaders.sh "$BGFX_DIR"          # Windows/Linux -> gfx_bgfx_shaders.h
bash tools/compile_shaders.sh "$BGFX_DIR" metal    # macOS         -> gfx_bgfx_shaders_mtl.h

# 4. Exporta as tuas alterações de volta para codigo/ e alteracoes.patch (com validação automática)
./lancador/codigo.sh guardar
```

### Windows
1. Corre `abrir_codigo_windows.bat` (da primeira vez arrasta a ROM para cima dele) — junta o código completo em `C:\eight-reds-codigo`. Repete depois de cada `git pull`.
2. Edita o código em `C:\eight-reds-codigo` e compila apenas o que mudou com `compilar_codigo_windows.bat`.
3. Corre `guardar_codigo_windows.bat` para atualizar `codigo/` e `alteracoes.patch` e confirmar que nada da ROM entrou no repositório.

### Estrutura do repositório
- `codigo/` — ficheiros novos do Eight Reds (`src/pc/`, shaders `bgfx`, ferramentas).
- `alteracoes.patch` — alterações mínimas aplicadas sobre o commit fixo do `sm64-port`.
- `lancador/` — scripts de transferência, compilação do `bgfx`, verificação legal (`confirmar_limpo.py`) e launchers nativos.
- `compilar_mac.command`, `compilar_windows.bat`, `compilar_linux.sh` — atalhos de compilação por plataforma.

---

## O que é descarregado automaticamente

Sempre dos repositórios e sites oficiais, nunca a partir deste repositório:
- Código base: [sm64-port](https://github.com/sm64-port/sm64-port)
- Motor gráfico: [bgfx](https://github.com/bkaradzic/bgfx), [bx](https://github.com/bkaradzic/bx) e [bimg](https://github.com/bkaradzic/bimg)
- Ferramentas (no Mac): GNU Make e [SDL2](https://github.com/libsdl-org/SDL)
- Opcionais (nunca alojados nem redistribuídos aqui; descarregados diretamente das origens apenas se o utilizador escolher): fotografias CC0 do [Poly Haven](https://polyhaven.com), imagens do [SM64 Reloaded](https://github.com/GhostlyDark/SM64-Reloaded-PC) *(sem licença explícita — apenas uso pessoal)* e modelos do [Render96 ModelPack](https://github.com/Render96/ModelPack) *(sem licença explícita — apenas uso pessoal)*

---

## Contribuir, licença e créditos

Erros, sugestões e *Pull Requests* são bem-vindos. **Nunca envies ROMs, assets extraídos do jogo, binários compilados do jogo nem links para nada disso** — serão removidos de imediato.

O código próprio deste projeto tem licença **MIT** ([LICENSE](LICENSE)). A licença não cobre o `sm64-port` (que não indica licença) nem qualquer conteúdo pertencente à Nintendo ou a terceiros. Todos os créditos completos estão em [CREDITOS.txt](CREDITOS.txt).

Não vendas isto, não peças dinheiro por isto e não partilhes o jogo compilado nem a pasta de texturas gerada: contêm dados extraídos da tua ROM e de pacotes de terceiros. Qualquer titular de direitos que tenha alguma questão pode abrir um *Issue* para resolução imediata.
