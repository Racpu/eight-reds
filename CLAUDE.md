# Eight Reds: contexto para o Claude

Port de fãs do SM64 para Mac (Metal) e Windows (experimental), feito sobre o [sm64-port](https://github.com/sm64-port/sm64-port). Responde em português de Portugal, de forma simples e curta.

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
- Windows: OpenGL + SDL. Ainda não foi compilado nem testado num PC. **É o primeiro passo:** compilar, corrigir erros, e confirmar imagem, som, 60 FPS, teclado, rato, câmara livre, ecrã inteiro, comando e se as definições se mantêm.
- Não há no Windows: texturas e modelos HD, relevo, relva e árvores 3D, água realista, sombras reais, dia e noite, poças, pegadas, brilho.

## A seguir, depois do teste

Motor novo com [bgfx](https://github.com/bkaradzic/bgfx), para DirectX 11, DirectX 12, OpenGL 4.3 e Vulkan:

1. Jogo base nos quatro, com "Motor gráfico" no menu. A troca aplica-se ao reiniciar, e passa para outro se um falhar.
2. Texturas e modelos HD. 3. Relva, árvores, sombras e água. 4. Céu, dia e noite, poças, partículas, brilho. 5. Velocidade e comparação com o Mac.

O bgfx ainda não foi descarregado. A versão de Mac continua com o Metal actual.
