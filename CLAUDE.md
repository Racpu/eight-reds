# Eight Reds: contexto para o Claude

Port de fãs do SM64 para Mac (Metal via bgfx), Windows (bgfx: DX11/DX12/OpenGL/Vulkan) e Linux (bgfx: Vulkan/OpenGL, experimental), feito sobre o [sm64-port](https://github.com/sm64-port/sm64-port). Responde em português de Portugal, de forma simples e curta.

## Regras

- **Nunca** pôr no repositório: ROM, jogo compilado, texturas, sons ou modelos tirados do jogo, nem ligações para isso. O `.gitignore` e o `lancador/confirmar_limpo.py` ajudam, mas confirma sempre.
- Não fazer commit, push nem publicar sem o utilizador pedir. Pedir autorização antes de descarregar ou instalar o que quer que seja, com nome, origem e tamanho.
- Não pôr nomes, emails nem caminhos pessoais nos ficheiros.
- Nomes novos sem "mario" (usar `player`). Ficam os nomes do código original, os avisos e os créditos.
- Cores vivas e fiéis ao original, efeitos sem exagero, texto e HUD nítidos.
- O menu do jogo, os launchers e os scripts que compilam falam **inglês**: manter textos novos em inglês, curtos e só com letras sem acento no menu (`print_ascii` não tem apóstrofo). Ficam em português os guias, os comentários e os scripts de alterar o código (`codigo.sh`). O conjunto de texturas chama-se "Realista" no disco e "Realistic" só no ecrã.
- Dizer com clareza o que foi testado e o que não foi.

## Como está organizado

Este repositório não tem o jogo completo, só o que é nosso:

- `codigo/`: ficheiros novos. `alteracoes.patch`: linhas mudadas nos ficheiros do sm64-port. **Não editar estes dois à mão:** são gerados.
- `lancador/`: scripts que descarregam o sm64-port, aplicam as alterações e compilam. Estes editam-se aqui.

- `Eight Reds Launcher.bat`, `.command` e `.sh`: abrem a janela que compila. A do Windows é `lancador/launcher_windows.cs` (C# 5), a do Mac é `lancador/lancador.m` e a de Linux é `lancador/launcher_linux.py` (Python 3 + Tkinter). Todas correm os scripts de sempre e lêem as linhas `@parte`, `@erro`, `@passo`, `== `, `[ERROR]` e `[WARNING]`.

O código completo, para ler e alterar, fica noutra pasta: `C:\eight-reds-codigo` no Windows.

## Trabalhar no Windows

Requisitos: MSYS2 em `C:\msys64`. Os `.bat` abrem o MSYS2 sozinhos.

1. Depois de cada Pull: `abrir_codigo_windows.bat` (da primeira vez, arrastar a ROM para cima dele). Junta o que veio de novo com o que já lá estava.
2. Alterar o código em `C:\eight-reds-codigo`.
3. `compilar_codigo_windows.bat`: compila só o que mudou. Resultado em `jogo\Eight Reds.exe`, erros em `compilar_windows.log`.
4. `guardar_codigo_windows.bat`: actualiza `codigo/` e `alteracoes.patch`. Depois, o utilizador faz Commit e Push.

Sem janela, no PowerShell (`$env:MSYSTEM="UCRT64"` primeiro):
`C:\msys64\usr\bin\bash.exe -l "<caminho>\lancador\codigo.sh" abrir|compilar|guardar`

A instalação das ferramentas pede confirmação na janela: da primeira vez, é o utilizador que corre o `.bat`.

No Mac, a pasta de trabalho tem scripts próprios que geram este repositório e recebem o que vem do PC. Fazer sempre Push num computador e Pull no outro antes de começar.

## Código

- `src/pc/`: a parte de PC. `gfx/gfx_pc.c` traduz os gráficos da N64, `gfx/gfx_rendering_api.h` é o que cada motor gráfico implementa, `gfx/gfx_bgfx.c` é o motor único para Mac, Windows e Linux (via bgfx), e `gfx/texture_packs.c` gere as texturas e materiais HD em todas as plataformas.
- `gfx/gfx_sdl2.c` (janela, rato, 60 FPS), `controls.c` (teclas, rato, comando, rumble e hotkeys), `options_menu.c` (menu, `Visuals` Classic/Enhanced e `F2`), `photo_mode.c` (Modo Fotografia `F3`), `configfile.c` (definições), `weather.c` (tempo, relâmpagos/trovões e áudio ambiente), `player_weather.c` (água/neve/lama, animações de limpeza, bafo no frio e gotas). A câmara livre e recentragem estão em `src/game/camera.c`.
- CI automático em `.github/workflows/ci.yml` (verifica limpeza, sintaxe dos scripts, aplicação de `alteracoes.patch` sobre o `sm64-port`, compilação do launcher macOS e de `make_texture_pack.c`, sem precisar de ROM).
- Definições e jogo gravado: Mac `~/Library/Application Support/sm64-port`, Windows `%APPDATA%\Eight Reds`, Linux `~/.local/share/Eight Reds`.
- Não usar `atan2` nem `atan2f` no código C de `src/pc`.
- Os `gCan...` dizem o que o motor sabe fazer (o "Old OpenGL" não ativa os efeitos).

## Estado

- Motor gráfico unificado: SDL2 + bgfx (`gfx/gfx_bgfx.c`) em Mac (Metal), Windows (DirectX 11, DirectX 12, OpenGL e Vulkan) e Linux (Vulkan e OpenGL), com "Old OpenGL" (`gfx_opengl.c`) como alternativa.
- O bgfx é descarregado e compilado por `lancador/bgfx_unix.sh` (Mac e Linux) e `lancador/bgfx_windows.sh` (Windows). Os shaders estão em `gfx/shaders`; depois de os mudar, correr `tools/compile_shaders.sh BGFX_DIR` (Windows/Linux -> `gfx_bgfx_shaders.h`) e `tools/compile_shaders.sh BGFX_DIR metal` (Mac -> `gfx_bgfx_shaders_mtl.h`).
- Texturas, modelos HD e relevo: `gfx/texture_packs.c` e `tools/make_texture_pack.c` são comuns a Mac, Windows e Linux, e os materiais estão em `gfx/shaders/material.sh`.
- Relva, árvores, corrimões, água e sombras: `gfx/gfx_bgfx_plants.h` e `gfx/gfx_bgfx_scene.h`, incluídos por `gfx_bgfx.c`. A cena é desenhada num alvo próprio (com 1, 2 ou 4 amostras, escalado conforme `configResolution`) e no fim vai para a janela, com as sombras; o HUD vem depois à resolução nativa. No alfa da cena, 0 é o que faz sombra e 1 é o resto. Os dados de cada cópia (`i_data0`...) têm de ficar em TEXCOORD31, 30, 29, ou os DirectX não os lêem.
- Os efeitos, incluídos por `gfx_bgfx.c`: `gfx_bgfx_sky.h` (céu, dia e noite, candeeiros), `gfx_bgfx_effects.h` (pegadas, sombras de contacto, brilho), `gfx_bgfx_particles.h`, `gfx_bgfx_objects.h` (personagem com o tempo, moedas, canhões, transparências) e `gfx_bgfx_bars.h` (grades e correntes). Poças e lama estão em `gfx/shaders/puddles.sh`; neblina, cores vivas e a junção de tudo em `fs_final.sc`.
- No bgfx, o fragment shader tem de declarar exactamente as mesmas variáveis que saem do vertex shader, mesmo as que não usa, ou não desenha e não avisa.
- Cada vértice é enviado à placa em cada imagem, por isso o tamanho de `struct Vertex` pesa muito: as cores vão em 8 bits.
- `smooth_edges.c` (arestas suavizadas e mistura entre texturas vizinhas) só trata o que faz parte do próprio programa, com suporte em macOS (Mach-O), Windows (PE) e Linux (ELF).
- A janela do bgfx tem 4 amostras quando a suavização e os "Animated icons" estão ligados, para os contornos dos ícones 3D do HUD (`sSmoothHud`).
- Escolha do filtro das texturas (`configFilter`) e da resolução 3D (`configResolution`) estão disponíveis em todas as plataformas via `gfx_bgfx.c`.
- `clear_all_surfaces` (`src/engine/surface_load.c`) evita que o jogo feche ao sair do deserto.

## A seguir

- Testar no Mac uma compilação completa com a ROM US (`./compilar_mac.command` ou `gmake ENABLE_OPENGL=1 BGFX_DIR=~/eight-reds-bgfx app`) para validar visualmente o bgfx com Metal no jogo completo.
- Testar no Windows a janela do launcher e as novas opções de filtro de texturas e resolução 3D no bgfx.
- Testar em Linux (`./compilar_linux.sh`) numa máquina real (X11 e Wayland).
