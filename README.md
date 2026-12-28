# Eight Reds

*[English version](README.en.md)*

Um projeto de fãs, gratuito e não oficial: uma versão para computador do clássico de plataformas de 1996, com gráficos novos em Metal para Mac, tempo e outros efeitos, e comandos de jogo de PC.

> **Aqui só há código.** Não há ROM, nem imagens, sons, músicas ou modelos do jogo, nem o jogo compilado. Cada pessoa compila no seu computador, com a sua própria cópia legal do jogo original.
>
> Este projeto não é afiliado, patrocinado nem aprovado pela Nintendo. Super Mario 64 e as suas personagens são propriedade da Nintendo.

## O que tem

| | Mac | Windows |
|---|---|---|
| Teclado, rato e comando configuráveis, câmara livre | Sim | Sim |
| 60 FPS, ecrã inteiro, menu de opções | Sim | Sim |
| Motor gráfico | Metal | DirectX 11, DirectX 12, OpenGL ou Vulkan |
| Chuva, neve, vento e folhas, ícones animados, ver mais longe | Sim | Sim |
| Texturas realistas com relevo e personagens em HD (opcionais) | Sim | Sim |
| Relva, flores, árvores e corrimões em 3D, água realista, sombras reais | Sim | Sim |
| Grades de metal em 3D | Sim | Não |
| Dia e noite, poças e lama, pegadas, luz e cores vivas | Sim | Não |

Os efeitos que faltam no Windows foram feitos em Metal, que só existe em aparelhos da Apple. No Windows, o motor escolhe-se em Opções > Gráficos, e as texturas, as personagens, o relevo, a relva, as árvores, a água e as sombras em "Mais: cenário". O "OpenGL antigo" só mostra os originais.

**A versão de Windows é experimental:** ainda só foi testada num PC, com Windows 11 e uma placa AMD. Se a experimentares, conta como correu nos *Issues*.

## Compilar

Precisas da tua ROM, versão US, tirada de uma cópia legal do jogo. Não peças nem partilhes ROMs aqui.

Descarrega este projeto em **Code > Download ZIP** e abre o ZIP.

### Mac

Requisitos: Apple silicon (M1 ou mais recente), Internet e cerca de 3 GB livres enquanto compila.

1. Abre `compilar_mac.command`. Da primeira vez o Mac bloqueia-o: vai a Definições do Sistema > Privacidade e segurança e carrega em "Abrir mesmo assim".
2. Escolhe a tua ROM e espera.
3. O jogo fica na pasta Aplicações da tua conta.

No Terminal há opções para ficar com o aspeto original: `./compilar_mac.command --sem-texturas --sem-modelos`

Quem preferir uma janela pode compilar também o launcher com `lancador/fazer_lancador.sh`.

### Windows

Requisitos: Windows 10 ou 11 de 64 bits, Internet e cerca de 5 GB livres enquanto compila.

1. Instala o [MSYS2](https://www.msys2.org), na pasta proposta (`C:\msys64`).
2. Arrasta a tua ROM para cima de `compilar_windows.bat`.
3. O MSYS2 mostra as ferramentas que faltam e pede confirmação. Depois espera uns minutos.
4. No fim são descarregadas e feitas as texturas e personagens em HD (503 MB). Ficam em `%APPDATA%\Eight Reds`.
5. O jogo fica em `jogo\Eight Reds.exe`.

Para ficar com o aspeto original, corre na janela UCRT64 do MSYS2: `lancador/construir_windows.sh ROM --sem-texturas --sem-modelos`

Se falhar, vê `compilar_windows.log`.

#### Alterar o código no Windows

1. `abrir_codigo_windows.bat` junta o código completo em `C:\eight-reds-codigo`. Da primeira vez, arrasta a tua ROM para cima dele. Repete-o depois de cada Pull.
2. Altera o código nessa pasta e compila com `compilar_codigo_windows.bat`.
3. `guardar_codigo_windows.bat` traz as mudanças para `codigo/` e `alteracoes.patch`. Depois faz o commit.

### O que é descarregado

Sempre dos sítios oficiais, e nunca a partir daqui: o código do [sm64-port](https://github.com/sm64-port/sm64-port) e as ferramentas de compilação. Se quiseres, também as fotografias do [Poly Haven](https://polyhaven.com), as imagens do [SM64 Reloaded](https://github.com/GhostlyDark/SM64-Reloaded-PC) e o [Render96 ModelPack](https://github.com/Render96/ModelPack).

## Comandos

Tudo se muda em **Comandos**, no menu. Cada ação pode ter duas teclas.

| Ação | Teclado e rato | Comando |
|---|---|---|
| Andar | W A S D | Manípulo esquerdo |
| Saltar | Espaço | A |
| Atacar e agarrar | Botão esquerdo ou E | X ou B |
| Agachar | Shift ou Ctrl esquerdo | LT ou LB |
| Câmara | Rato ou setas | Manípulo direito |
| Afastar a câmara | R ou botão do meio | RT ou RB |
| Pausa | Enter ou Esc | Start |
| Menu, na pausa | R | RT |

O esquema "Original" usa as teclas do sm64-port e as câmaras do jogo de 1996.

## Onde ficam os jogos gravados

- Mac: `~/Library/Application Support/sm64-port`
- Windows: `%APPDATA%\Eight Reds`

## Como está organizado

- `codigo/`: os ficheiros novos, feitos para este projeto
- `alteracoes.patch`: o que muda nos ficheiros do sm64-port
- `lancador/`: os programas que descarregam, aplicam as alterações e compilam

## Contribuir

Erros e melhorias são bem-vindos. Não envies ROMs, ficheiros tirados do jogo, o jogo compilado, nem ligações para nada disso: serão apagados.

## Licença e créditos

O código próprio deste projeto tem licença MIT ([LICENSE](LICENSE)). A licença não cobre o sm64-port, que não indica licença, nem nada que pertença à Nintendo ou a outros autores. Todos os créditos estão em [CREDITOS.txt](CREDITOS.txt).

Não vendas isto nem peças dinheiro por isto, e não partilhes o jogo compilado: tem dados da tua ROM.
