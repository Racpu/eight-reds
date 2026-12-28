# Eight Reds

*[Versão portuguesa](README.md)*

A free, unofficial fan project: a computer version of the 1996 platforming classic, with new Metal graphics for Mac, weather and other effects, and PC game controls. The menu of the game is in Portuguese.

> **There is only code here.** There is no ROM, no images, sounds, music or models from the game, and no compiled game. Everyone builds it on their own computer, from their own legal copy of the original game.
>
> This project is not affiliated with, sponsored or endorsed by Nintendo. Super Mario 64 and its characters are the property of Nintendo.

## Features

| | Mac | Windows | Linux |
|---|---|---|---|
| Configurable keyboard, mouse and gamepad, free camera | Yes | Yes | Yes |
| 60 FPS, fullscreen, options menu | Yes | Yes | Yes |
| Graphics engine (via bgfx) | Metal | DirectX 11, DirectX 12, OpenGL or Vulkan | Vulkan or OpenGL |
| Rain, snow, wind and leaves, animated icons, longer view distance | Yes | Yes | Yes |
| Realistic textures with relief and HD characters (optional) | Yes | Yes | Yes |
| 3D grass, flowers, trees and railings, realistic water, real shadows | Yes | Yes | Yes |
| 3D metal grilles | Yes | Yes | Yes |
| Day and night, puddles and mud, footprints, light and vivid colors | Yes | Yes | Yes |
| Choice of texture filter and 3D resolution | Yes | Yes | Yes |

Choose the engine in the Graphics page of the options menu. "Old OpenGL" shows only the originals.

**Windows and Linux are experimental:** Windows was tested on one PC with Windows 11 and an AMD GPU; Linux still needs real hardware testing. If you try either, please report how it went in the Issues.

## Building

You need your own ROM, US version, from a legal copy of the game. Don't ask for or share ROMs here.

Download this project with **Code > Download ZIP** and open the ZIP.

### Mac

Requirements: Apple silicon (M1 or newer), Internet, and about 3 GB free while it builds.

1. Open `Eight Reds Launcher.command`. The first time, the Mac blocks it: go to System Settings > Privacy & Security and choose "Open Anyway".
2. In the window, choose your ROM and whether you want the realistic textures and HD characters.
3. Click "Build" and wait. At the end, click "Play".

The game is put in the Applications folder of your account. If you prefer the Terminal, use `./compilar_mac.command`, with `--sem-texturas --sem-modelos` to keep the original look.

### Windows

Requirements: 64-bit Windows 10 or 11, Internet, and about 5 GB free while it builds.

1. Extract the whole ZIP and open `Eight Reds Launcher.bat`. If Windows warns you, choose "More info" and "Run anyway".
2. In the window, choose your ROM and whether you want the realistic textures and HD characters.
3. Click "Build". If [MSYS2](https://www.msys2.org), which brings the tools, is missing, the launcher offers to install it.
4. Wait a few minutes. At the end, click "Play".

The game is `jogo\Eight Reds.exe`, and the textures and characters go in `%APPDATA%\Eight Reds`. If it fails, click "Show log".

Without the window: with MSYS2 already installed, drag your ROM onto `compilar_windows.bat`.

### Linux

Requirements: 64-bit Linux, `gcc`, `g++`, `make`, `python3`, `git`, `SDL2` (`sdl2-config`), `pkg-config`, `libusb-1.0`, and `7z` or `bsdtar` (for HD characters).

```bash
./compilar_linux.sh /path/to/baserom.us.z64
```

If you omit the path, the script opens a file picker (or prompts in the terminal) and shows the install command for any missing dependencies. The game is built at `jogo/eight-reds` and data is stored in `~/.local/share/Eight Reds`. Pass `--sem-texturas --sem-modelos` for the original look.

## Controls

Everything can be changed in **Controls**, in the menu.

| Action | Keyboard and mouse | Gamepad |
|---|---|---|
| Move | W A S D | Left stick |
| Jump | Space | A |
| Attack, grab | Left button or E | X or B |
| Crouch | Left Shift or Ctrl | LT or LB |
| Camera | Mouse or arrows | Right stick |
| Camera distance | R or middle button | RT or RB |
| Pause | Enter or Esc | Start |
| Menu, while paused | R | RT |

## Contributing

Bug reports and improvements are welcome. Don't send ROMs, files taken from the game, the compiled game, or links to any of them: they will be deleted.

## License and credits

The code made for this project has the MIT license ([LICENSE](LICENSE)). It does not cover sm64-port, which states no license, or anything that belongs to Nintendo or to other authors. All credits are in [CREDITOS.txt](CREDITOS.txt).

Don't sell this or ask for money for it, and don't share the compiled game: it has data from your ROM.
