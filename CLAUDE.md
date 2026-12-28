# Eight Reds: contexto para o Claude

Port de fãs do SM64 para Mac (Metal) e Windows (bgfx, experimental), feito sobre o [sm64-port](https://github.com/sm64-port/sm64-port). Responde em português de Portugal, de forma simples e curta.

## Regras

- **Nunca** pôr no repositório: ROM, jogo compilado, texturas, sons ou modelos tirados do jogo, nem ligações para isso. O `.gitignore` e o `lancador/confirmar_limpo.py` ajudam, mas confirma sempre.
- Não fazer commit, push nem publicar sem o utilizador pedir. Pedir autorização antes de descarregar ou instalar o que quer que seja, com nome, origem e tamanho.
- Não pôr nomes, emails nem caminhos pessoais nos ficheiros.
- Nomes novos sem "mario" (usar `player`). Ficam os nomes do código original, os avisos e os créditos.
- Cores vivas e fiéis ao original, efeitos sem exagero, texto e HUD nítidos.
- Dizer com clareza o que foi testado e o que não foi.

## Como está organizado

Este repositório não tem o jogo completo, só o que é nosso:

- `codigo/`: ficheiros novos. `alteracoes.patch`: linhas mudadas nos ficheiros do sm64-port. **Não editar estes dois à mão:** são gerados.
- `lancador/`: scripts que descarregam o sm64-port, aplicam as alterações e compilam. Estes editam-se aqui.

- `Eight Reds Launcher.bat` e `.command`: abrem a janela que compila. A do Windows é `lancador/launcher_windows.cs` (o próprio Windows compila-a ao abrir: só C# 5) e a do Mac é `lancador/lancador.m`. Ambas correm os scripts de sempre e lêem as linhas `@parte`, `@erro`, `@passo`, `== ` e `[ERRO]`.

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

- `src/pc/`: a parte de PC. `gfx/gfx_pc.c` traduz os gráficos da N64, `gfx/gfx_rendering_api.h` é o que cada motor gráfico implementa, `gfx/gfx_metal.m` é o do Mac, com todos os efeitos.
- `gfx/gfx_sdl2.c` (janela, rato, 60 FPS), `controls.c` (teclas, rato, comando), `options_menu.c` (menu), `configfile.c` (definições), `weather.c` (tempo). A câmara livre está em `src/game/camera.c`.
- Definições e jogo gravado no Windows: `%APPDATA%\Eight Reds`.
- Não usar `atan2` nem `atan2f` no código C de `src/pc`.
- Um símbolo só de Metal precisa de alternativa: os `gCan...` dizem o que o motor sabe fazer.

## Estado

- Mac: completo e testado.
- Windows: SDL + bgfx (`gfx/gfx_bgfx.c`), com DirectX 11, DirectX 12, OpenGL e Vulkan, e "Motor grafico" no menu. "OpenGL antigo" usa o `gfx_opengl.c`. Feito e testado num PC com Windows 11 e placa AMD.
- O bgfx é descarregado e compilado por `lancador/bgfx_windows.sh`, em `C:\eight-reds-bgfx`. Os shaders estão em `gfx/shaders`; depois de os mudar, correr `tools/compile_shaders.sh`.
- Texturas, modelos HD e relevo no Windows: `gfx/texture_packs.c` (igual ao `hd_textures.m` do Mac: uma mudança num pede a mesma no outro) e `gfx/shaders/material.sh`. Os conjuntos são feitos por `tools/make_texture_pack.c` e `lancador/texturas_windows.sh` e ficam em `%APPDATA%\Eight Reds`. O "OpenGL antigo" não os mostra.
- Relva, árvores, corrimões, água e sombras no Windows: `gfx/gfx_bgfx_plants.h` e `gfx/gfx_bgfx_scene.h`, incluídos por `gfx_bgfx.c`. A cena é desenhada num alvo próprio (com 1, 2 ou 4 amostras) e só no fim vai para a janela, com as sombras; o HUD vem depois. No alfa da cena, 0 é o que faz sombra e 1 é o resto. Os dados de cada cópia (`i_data0`...) têm de ficar em TEXCOORD31, 30, 29, ou os DirectX não os lêem.
- Os efeitos no Windows, incluídos por `gfx_bgfx.c`: `gfx_bgfx_sky.h` (céu, dia e noite, candeeiros), `gfx_bgfx_effects.h` (pegadas, sombras de contacto, brilho), `gfx_bgfx_particles.h`, `gfx_bgfx_objects.h` (personagem com o tempo, moedas, canhões, transparências) e `gfx_bgfx_bars.h` (grades e correntes). Poças e lama estão em `gfx/shaders/puddles.sh`; neblina, cores vivas e a junção de tudo em `fs_final.sc`.
- No bgfx, o fragment shader tem de declarar exactamente as mesmas variáveis que saem do vertex shader, mesmo as que não usa, ou não desenha e não avisa.
- Cada vértice é enviado à placa em cada imagem, por isso o tamanho de `struct Vertex` pesa muito: as cores vão em 8 bits.
- `smooth_edges.c` (arestas suavizadas e mistura entre texturas vizinhas) só trata o que faz parte do próprio programa. `smooth_edges_wanted` tem uma versão para cada sistema: se devolver sempre `false`, o efeito desaparece sem aviso.
- A janela do bgfx tem 4 amostras quando a suavização e os "Icones animados" estão ligados, para os contornos dos ícones 3D do HUD (`sSmoothHud`).
- No Windows, quem limita a velocidade é quase sempre o processador, não a placa: o trabalho por triângulo está em `gfx_sp_tri1` (`gfx_pc.c`) e na relva (`grass.c`).
- `clear_all_surfaces` (`src/engine/surface_load.c`), comum ao Mac, evita que o jogo feche ao sair do deserto.
- Resolução 3D no Windows: a cena e os efeitos usam `sScene.width/height`, que pode ser menor do que a janela (`sWidth/sHeight`). No fim, `fs_enlarge.sc` amplia-a e o HUD é desenhado por cima, na resolução total. Janelas até 1000 pixéis de altura usam sempre tudo. Começa em 100% e grava-se em `gfx_scene_resolution` (no Mac, `gfx_resolution`, a começar em 75%).
- Filtro das texturas no Windows: o bgfx só tem 16x, por isso 4x e 8x são limitados nos shaders, em `filtered` (`game.sh`). As texturas da cena que seguem a escolha do jogador têm de ser lidas por aí.

## A seguir

As cinco fases da versão de Windows estão feitas: jogo base nos quatro motores, texturas e modelos HD, relva e água, céu e efeitos, velocidade e comparação com o Mac.

A comparação com o Mac foi feita pelo código (shaders e valores), sem fotografias. Falta comparar imagens das mesmas cenas nos dois computadores, e confirmar no Mac as mudanças de `gfx_pc.c`, `quicksand.c` e `smooth_edges.c`, que são comuns.

A janela do Windows foi escrita no Mac e **ainda não foi aberta em nenhum PC**. Falta testar: abrir, escolher e arrastar a ROM (certa e errada), compilar com e sem texturas, cancelar a meio, fechar a meio, um PC sem MSYS2, e o tamanho do texto com o ecrã a 100% e a 150%.

A versão de Mac continua com o Metal actual.
