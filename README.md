# Eight Reds

*[Versão em Português](README.pt.md)*

A free, unofficial fan project: a native desktop port of the 1996 platforming classic, featuring a unified **bgfx** graphics engine (Metal on Mac, DirectX 11/12, OpenGL and Vulkan on Windows, Vulkan and OpenGL on Linux), realistic relief textures, dynamic weather, a day-and-night cycle, and modern PC controls.

> [!IMPORTANT]
> **There is only code here.** There is no ROM, no images, sounds, music, or models from the game, and no precompiled game executable. Everyone builds it locally from their own legal copy of the original game.
>
> This project is not affiliated with, sponsored, or endorsed by Nintendo. *Super Mario 64* and its characters are the property of Nintendo.

---

## Contents

- [Features](#features)
- [Before you start (requirements)](#before-you-start-requirements)
- [Step-by-step build guide](#step-by-step-build-guide)
  - [macOS](#macos)
  - [Windows](#windows)
  - [Linux](#linux)
- [How to play and configure](#how-to-play-and-configure)
- [Save files and texture folders](#save-files-and-texture-folders)
- [Troubleshooting](#troubleshooting)
- [For developers (modifying the code)](#for-developers-modifying-the-code)
- [What gets downloaded automatically](#what-gets-downloaded-automatically)
- [Contributing, license and credits](#contributing-license-and-credits)

---

## Features

| Feature | macOS | Windows | Linux |
|---|:---:|:---:|:---:|
| Configurable keyboard, mouse and gamepad, free camera | Yes | Yes | Yes |
| 60 FPS, fullscreen, in-game options menu | Yes | Yes | Yes |
| Graphics engine (via `bgfx`) | Metal | DirectX 11, DirectX 12, OpenGL, Vulkan | Vulkan, OpenGL |
| Legacy fallback (`Old OpenGL`) | Yes | Yes | Yes |
| Rain, snow, wind, leaves, animated 3D HUD icons, extended draw distance | Yes | Yes | Yes |
| Realistic relief textures and HD characters (optional) | Yes | Yes | Yes |
| 3D grass (reactive to steps), flowers, trees, railings, CCM rope bridges, TTC gears & metal grilles | Yes | Yes | Yes |
| Realistic water, interactive swimming ripples, world-space waterfalls, puddles with drainage, mud & footprints | Yes | Yes | Yes |
| Day/night cycle with Milky Way & shooting stars, ACES Filmic exposure, god rays (sky/castle/underwater) & point lights | Yes | Yes | Yes |
| Liquid-chrome Metal Mario, crystal Vanish Mario, Wing Cap flight trails, sunlit snow micro-sparkles & flame sparks | Yes | Yes | Yes |
| 3D parallax Castle entrance doorway & living 3D parallax Castle paintings | Yes | Yes | Yes |
| Daytime butterflies, coastal seagulls, fireflies, wind-swept & swirling ground leaves | Yes | Yes | Yes |
| Cold breath vapor in snow, skid dust & ash, 3D forged-metal balls & classic plaster castle walls | Yes | Yes | Yes |
| Texture filter, 3D resolution scaling & 4 Quality presets (Low / Medium / High / Ultra) | Yes | Yes | Yes |
| `Classic` / `Enhanced` visual preset (`F2`), Photo Mode (`F3`: live time/weather, bokeh DoF, PNG export) & Red Coins HUD | Yes | Yes | Yes |
| Lightning & thunder, surface footsteps, indoor/cave reverb, biome audio (sea/snow/BBH), Speedrun Timer & QoL modes | Yes | Yes | Yes |

### Classic (1996) vs. Eight Reds

| Aspect | Classic Mode (`F2`) | Eight Reds Enhanced |
|---|---|---|
| Lighting & Sky | Original flat lighting | Day/night cycle, Milky Way & shooting stars, ACES Filmic exposure adaptation, god rays (sky/castle/underwater), real colored point lights & soft contact shadows |
| Water & Snow | Classic flat textures | Interactive ripples & foam around Mario, world-space rushing waterfalls, puddles with bridge runoff, sunlit snow micro-sparkles & persistent footprints |
| World & Characters | Static 2D billboards | Reactive 3D grass, 3D rope bridges & TTC clockwork gears, liquid-chrome Metal Cap, crystal Vanish Cap, Wing Cap trails, butterflies, seagulls & fireflies |
| Castle Details | Flat black doorway & paintings | 3D parallax entrance portal (showing bridge/hall), living 3D parallax paintings, classic plaster walls & 3D metal balls |
| Camera, HUD & Audio | Original 1996 HUD & audio | Free 360° camera, Photo Mode (`P`/`F12` PNG), Red Coins HUD counter, Speedrun Timer, surface-aware footsteps, indoor/cave reverb & biome soundscapes |

> [!NOTE]
> **Platform status:** the unified `bgfx` renderer replaced the old separate Mac renderer. Windows and Linux are still experimental — if you hit an issue, please open a GitHub Issue with your build log and GPU model.

---

## Before you start (requirements)

1. **Your own original US ROM**:
   - Supports `.z64`, `.n64`, and `.v64` (byte order is converted automatically if needed).
   - The script checks the US ROM's SHA-1 hash before building. **Do not ask for or share ROMs here.**
2. **Internet connection** (to download `sm64-port`, `bgfx`, build tools, and optionally the HD texture and character packs).
3. **Free disk space while building**:
   - ~1.5 GB without HD textures/models, or **3 to 5 GB** with realistic textures and HD characters.
4. **Download this repository**:
   - Click **Code > Download ZIP** on GitHub and extract the entire ZIP to a simple folder, **or** clone with Git:
     ```bash
     git clone https://github.com/Racpu/eight-reds.git
     cd eight-reds
     ```

---

## Step-by-step build guide

### macOS

**Requirements:** macOS 11 or newer (Apple silicon recommended), Apple Command Line Tools (`xcode-select --install`), and Internet.

#### Option A — Graphical Launcher (easiest)
1. Open `Eight Reds Launcher.command`.
   - The first time macOS blocks it: open **System Settings > Privacy & Security**, scroll down, and click **Open Anyway**.
2. Choose (or drag) your US ROM.
3. Choose whether to include **realistic textures** and **HD characters**.
4. Click **Build** and wait a few minutes (the first build also compiles `bgfx`, `gmake`, and `SDL2`).
5. When finished, click **Play**.

The app is installed at `~/Applications/Eight Reds.app`.

#### Option B — Terminal
```bash
# Opens a file picker for your ROM and builds everything:
./compilar_mac.command

# Or pass the ROM path directly:
./compilar_mac.command /path/to/baserom.us.z64

# Original look (skip realistic textures and HD models, faster build):
./compilar_mac.command /path/to/baserom.us.z64 --sem-texturas --sem-modelos
```

The full build log is saved in `compilar_mac.log`.

---

### Windows

**Requirements:** 64-bit Windows 10 or 11, Internet, and ~5 GB free while building.

#### Option A — Graphical Launcher (easiest)
1. **Extract the entire ZIP** to a folder (do not run from inside the ZIP).
2. Open `Eight Reds Launcher.bat`.
   - If Windows SmartScreen appears, click **More info > Run anyway**.
3. Choose (or drag) your US ROM and pick whether you want realistic textures and HD characters.
4. Click **Build**.
   - If [MSYS2](https://www.msys2.org) is not installed at `C:\msys64`, the launcher offers to install it for you.
5. Wait a few minutes, then click **Play**.

The executable is saved to `jogo\Eight Reds.exe`. If something fails, click **Show log** (or check `compilar_windows.log`).

#### Option B — Without the launcher window
With [MSYS2](https://www.msys2.org) installed, drag your ROM onto `compilar_windows.bat` (or run `compilar_windows.bat` and enter the ROM path).

---

### Linux

**Requirements:** 64-bit Linux, Internet, and standard build/dev packages (`gcc`, `g++`, `make`, `python3`, `git`, `SDL2`, `libusb-1.0`, `ALSA`, `PulseAudio`, `OpenGL`, `X11`, `Xrandr`, and `7z` or `bsdtar` for HD characters).

#### 1. Install dependencies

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

#### 2. Build and play

##### Option A — Graphical Launcher (easiest)
```bash
chmod +x "Eight Reds Launcher.sh"
./"Eight Reds Launcher.sh"
```
1. Click **Choose ROM...** and select your US ROM.
2. Choose whether to install realistic textures and HD characters.
3. Click **Build** and wait a few minutes. When done, click **Play**.

##### Option B — Terminal
```bash
chmod +x compilar_linux.sh

# Pass the ROM path directly:
./compilar_linux.sh /path/to/baserom.us.z64

# Or run without arguments (opens zenity/kdialog picker or prompts in terminal):
./compilar_linux.sh

# Optional — skip realistic textures and HD characters:
./compilar_linux.sh /path/to/baserom.us.z64 --sem-texturas --sem-modelos
```

To launch from the terminal later:
```bash
./jogo/eight-reds
```

The full build log is saved in `compilar_linux.log`.

---

## How to play and configure

The in-game menu is in English. It opens on startup (configurable) or from the pause screen with `R` / `RT`.

### Default controls (`PC game` scheme)

Every action can be rebound in **Controls** (two bindings per action).

| Action | Keyboard & mouse | Gamepad |
|---|---|---|
| Move | `W` `A` `S` `D` | Left stick |
| Jump | `Space` | `A` |
| Attack / grab | Left mouse button or `E` | `X` or `B` |
| Crouch | Left `Shift` or `Ctrl` | `LT` or `LB` |
| Camera | Mouse or arrow keys | Right stick |
| Camera distance / mode | `R` or middle mouse button | `RT` or `RB` |
| Recenter camera behind player | `Tab` or double-tap `R` | `R3` or double-tap `RT` |
| Pause | `Enter` or `Esc` | `Start` |
| Open menu (while paused) | `R` | `RT` |
| Toggle Classic / Enhanced visuals | `F2` | Menu > Visuals |
| Photo Mode (free camera) | `F3` (`WASD` fly, scroll zoom, `Esc` exit) | Pause menu > Photo mode |
| Toggle fullscreen | `Cmd + F` (Mac) / `F10` (Windows & Linux) | Menu > Graphics |

> Switching **Controls > Scheme** to **Original** restores the classic `sm64-port` keys and 1996 camera.

### Menu options overview

- **Visuals**: switch all mods, shaders, and enhancements at once between **Classic** (original 1996 look) and **Enhanced** (all features on) — or toggle any time during gameplay with `F2`. You can still customize any individual setting (`Custom`).
- **Graphics**: **Quality** presets (`Low` / `Medium` / `High` / `Maximum`), **Full screen**, **Graphics engine** (reopen the game to apply), **FPS** (`30` or `60`), **3D resolution** (`100%`, `75%`, `60%`, `50%` — HUD and text stay native resolution), **Weather**, and **Day and night**.
- **Controls**: **Scheme**, **Free camera**, **Camera speed**, **Invert up and down**, **Rumble** (gamepad vibration), plus full keyboard/mouse and gamepad rebinding.
- **Gameplay**: optional comfort & QoL settings — **Stay in level** (keep playing after collecting a course star), **No Game Over** (lives never drop below 1), and **Wall slide** (gentle wall slide for easier wall kicks).
- **Photo mode** (pause menu or `F3`): freezes gameplay, hides the HUD, and lets you fly freely with adjustable zoom/FOV.
- **More: screen**: **Texture filter** (`Pixels`, `Smooth`, `Sharp 4x/8x/16x`), **Smooth edges** (1x/2x/4x MSAA), **See farther**, **Animated icons**, **Auto-hide HUD**, and on-screen FPS/resolution display.
- **More: scenery**: **Textures** (`Realistic` / `original`), **Characters** (`Render96` / `original`), **Relief**, **3D grass** (with CPU tuft caching), **Real trees**, **Real shadows**, **Footprints**, **Puddles and mud**, **Stars and coins**, **Player and weather** (rain/snow/mud cleaning animations, cold breath, water drips), and **Realistic water**.
- **More: weather and effects**: rain, moving clouds, wind, **Ambient audio** (lightning & thunder, daytime birds, night crickets, volcano crackles, muffled underwater audio), particles, distant haze, contact shadows (AO), glow (bloom), and vivid colors.

---

## Save files and texture folders

Save data (`sm64_save_file.bin`), settings (`sm64config.txt`), texture packs (`texturas/`), and HD models (`personagens/`) live in your user data folder:

| Platform | User data folder | Executable |
|---|---|---|
| **macOS** | `~/Library/Application Support/sm64-port` | `~/Applications/Eight Reds.app` |
| **Windows** | `%APPDATA%\Eight Reds` | `jogo\Eight Reds.exe` |
| **Linux** | `~/.local/share/Eight Reds` | `jogo/eight-reds` |

---

## Troubleshooting

<details>
<summary><strong>ROM rejected ("SHA-1 doesn't match")</strong></summary>

Only the original 8 MB **US (NTSC-U)** ROM is supported (`.z64`, `.n64`, or `.v64`). European (PAL), Japanese, modified, or zipped ROMs will be rejected — extract compressed archives first.
</details>

<details>
<summary><strong>Game closes on startup or shows a black screen</strong></summary>

The game automatically detects if a graphics engine crashes during startup and falls back to the next engine on the next launch. You can also switch engines manually in **Graphics > Graphics engine** (or delete/edit `gfx_renderer` in `sm64config.txt`).
</details>

<details>
<summary><strong>Low framerate (below 60 FPS)</strong></summary>

1. Lower **Graphics > Quality** to `Medium` or `Low`.
2. Lower **Graphics > 3D resolution** to `75%`, `60%`, or `50%` (big speedup with sharp HUD/text).
3. Reduce **More: screen > Smooth edges** (`2x` or `Off`) or **More: scenery > 3D grass** (`Normal` or `Off`).
</details>

<details>
<summary><strong>macOS: Xcode license or developer tools error</strong></summary>

Run in Terminal:
```bash
xcode-select --install
```
If full Xcode is installed, open it once to accept its license (or run `sudo xcodebuild -license accept`).
</details>

<details>
<summary><strong>Linux: Wayland issues or missing libraries</strong></summary>

If your GPU driver has issues under Wayland, force XWayland/X11:
```bash
SDL_VIDEODRIVER=x11 ./jogo/eight-reds
```
</details>

---

## For developers (modifying the code)

This repository contains only project-authored files (`codigo/`), the minimal diff against `sm64-port` (`alteracoes.patch`), and build/launcher scripts (`lancador/`). **Do not hand-edit `codigo/` or `alteracoes.patch`** — use the working-folder workflow:

### macOS & Linux
```bash
# 1. Create or sync the full working source tree in ~/eight-reds-codigo
./lancador/codigo.sh abrir /path/to/baserom.us.z64

# 2. Edit code in ~/eight-reds-codigo and build there (pass BGFX_DIR)

# 3. If you modify shaders in src/pc/gfx/shaders/:
bash tools/compile_shaders.sh "$BGFX_DIR"          # Windows/Linux -> gfx_bgfx_shaders.h
bash tools/compile_shaders.sh "$BGFX_DIR" metal    # macOS         -> gfx_bgfx_shaders_mtl.h

# 4. Export changes back into codigo/ and alteracoes.patch (with automated cleanliness checks)
./lancador/codigo.sh guardar
```

### Windows
1. Run `abrir_codigo_windows.bat` (drag your ROM onto it the first time) to assemble the full source tree in `C:\eight-reds-codigo`. Re-run after every `git pull`.
2. Edit files in `C:\eight-reds-codigo` and rebuild incrementally with `compilar_codigo_windows.bat`.
3. Run `guardar_codigo_windows.bat` to update `codigo/` and `alteracoes.patch` and verify no ROM data is present.

### Repository layout
- `codigo/` — new Eight Reds source files (`src/pc/`, `bgfx` shaders, tools).
- `alteracoes.patch` — minimal patch applied onto the pinned `sm64-port` commit.
- `lancador/` — downloaders, `bgfx` build helpers, cleanliness checker (`confirmar_limpo.py`), and native launchers.
- `compilar_mac.command`, `compilar_windows.bat`, `compilar_linux.sh` — one-step platform build entry points.

---

## What gets downloaded automatically

Always fetched from official upstream sources, never hosted here:
- Base code: [sm64-port](https://github.com/sm64-port/sm64-port)
- Graphics library: [bgfx](https://github.com/bkaradzic/bgfx), [bx](https://github.com/bkaradzic/bx), and [bimg](https://github.com/bkaradzic/bimg)
- Build tools (macOS): GNU Make and [SDL2](https://github.com/libsdl-org/SDL)
- Optional HD packs (never hosted or redistributed here; downloaded directly from upstream only if enabled): CC0 photos from [Poly Haven](https://polyhaven.com), images from [SM64 Reloaded](https://github.com/GhostlyDark/SM64-Reloaded-PC) *(no stated license — personal use only)*, and models from [Render96 ModelPack](https://github.com/Render96/ModelPack) *(no stated license — personal use only)*

---

## Contributing, license and credits

Bug reports, suggestions, and Pull Requests are welcome. **Never upload ROMs, extracted game assets, compiled game binaries, or links to any of them** — they will be deleted immediately.

This project's own code is licensed under the **MIT License** ([LICENSE](LICENSE)). This license does not cover `sm64-port` (which specifies no license) or any content belonging to Nintendo or third-party authors. Full credits are listed in [CREDITOS.txt](CREDITOS.txt).

Do not sell this project, ask for money for it, or redistribute the compiled game or generated texture packs: they contain data derived from your ROM and third-party packs. Rights holders with any concern may open an issue for prompt resolution.
