#!/usr/bin/env python3
"""Janela do launcher para Linux: escolhe a ROM, confirma-a, corre construir_linux.sh e abre o jogo.
O trabalho esta todo em construir_linux.sh, que comunica o progresso atraves de linhas "== ", "@passo", "@parte", "[ERROR]" e "[WARNING]".
"""
import fcntl
import hashlib
import os
import queue
import shutil
import signal
import subprocess
import sys
import threading

ROM_SIZE = 8 * 1024 * 1024
ROM_SHA1 = "9bef1128717f958171a4afac3ed78ee2bb4e86ce"  # Versao US, .z64

REQUIRED_CMDS = ("gcc", "g++", "make", "python3", "git", "sdl2-config", "pkg-config")
REQUIRED_LIBS = ("libusb-1.0", "alsa", "libpulse", "gl", "x11", "xrandr")

INSTALL_HINTS = (
    "Debian / Ubuntu / Mint:\n"
    "  sudo apt install build-essential git python3 python3-tk pkg-config libsdl2-dev "
    "libusb-1.0-0-dev libasound2-dev libpulse-dev libgl-dev libx11-dev libxrandr-dev p7zip-full\n\n"
    "Fedora:\n"
    "  sudo dnf install gcc gcc-c++ make git python3 python3-tkinter pkgconf-pkg-config SDL2-devel "
    "libusb1-devel alsa-lib-devel pulseaudio-libs-devel mesa-libGL-devel libX11-devel libXrandr-devel p7zip-plugins\n\n"
    "Arch / Manjaro / SteamOS:\n"
    "  sudo pacman -S base-devel git python tk pkgconf sdl2 libusb alsa-lib libpulse libgl libx11 libxrandr p7zip"
)


def validate_rom(path):
    """Confirma que o ficheiro e a ROM US (.z64, .v64 ou .n64). Devolve (ok, mensagem)."""
    if not path or not os.path.isfile(path):
        return False, "File not found."
    lower = path.lower()
    if lower.endswith((".zip", ".7z", ".rar", ".tar", ".gz")):
        return False, "Extract the compressed archive first, then choose the .z64/.v64/.n64 file."
    try:
        with open(path, "rb") as f:
            data = bytearray(f.read(ROM_SIZE + 1))
    except OSError as exc:
        return False, f"Could not read file: {exc.strerror or exc}"
    if len(data) != ROM_SIZE:
        return False, "Wrong file size: expected an 8 MB US ROM (.z64, .v64 or .n64)."
    if data[:4] == b"\x37\x80\x40\x12":
        data[0::2], data[1::2] = data[1::2], data[0::2]
    elif data[:4] == b"\x40\x12\x37\x80":
        data[0::4], data[1::4], data[2::4], data[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
    if hashlib.sha1(data).hexdigest() != ROM_SHA1:
        return False, "This ROM is not the original US version of the game. The SHA-1 code doesn't match."
    return True, os.path.basename(path)


def missing_dependencies(need_models=True):
    """Lista ferramentas ou bibliotecas de desenvolvimento em falta no sistema."""
    missing = [cmd for cmd in REQUIRED_CMDS if shutil.which(cmd) is None]
    if shutil.which("pkg-config") is not None:
        for lib in REQUIRED_LIBS:
            res = subprocess.run(["pkg-config", "--exists", lib], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if res.returncode != 0:
                missing.append(lib)
    if need_models and shutil.which("7z") is None and shutil.which("bsdtar") is None:
        missing.append("7z or bsdtar")
    return missing


def parse_progress_line(line):
    """Interpreta uma linha do construir_linux.sh e devolve (tipo, valor)."""
    if line.startswith("@parte "):
        try:
            return "part", float(line[7:].strip())
        except ValueError:
            return "text", line
    if line.startswith("@passo "):
        return "step", line[7:].strip()
    if line.startswith("== "):
        return "stage", line[3:].strip()
    if line.startswith("[ERROR] "):
        return "error", line[8:].strip()
    if line.startswith("[WARNING] "):
        return "warning", line[10:].strip()
    return "text", line


def run_gui(initial_rom=""):
    import tkinter as tk
    from tkinter import filedialog, messagebox, scrolledtext, ttk

    script_dir = os.path.dirname(os.path.abspath(__file__))
    project_dir = os.path.dirname(script_dir)
    game_path = os.path.join(project_dir, "jogo", "eight-reds")
    log_path = os.path.join(project_dir, "compilar_linux.log")

    # Impede abrir duas janelas do launcher ao mesmo tempo
    lock_path = f"/tmp/eight-reds-launcher-{os.getuid()}.lock"
    lock_file = open(lock_path, "w")
    try:
        fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        root = tk.Tk()
        root.withdraw()
        messagebox.showinfo("Eight Reds Launcher", "The launcher is already open.")
        root.destroy()
        return 0

    root = tk.Tk()
    root.title("Eight Reds Launcher")
    root.resizable(False, False)

    style = ttk.Style(root)
    for theme in ("clam", "alt", "default"):
        if theme in style.theme_names():
            style.theme_use(theme)
            break

    bg = style.lookup("TFrame", "background") or "#f2f2f2"
    root.configure(background=bg)

    soft = "#555555"
    good = "#107c10"
    bad = "#c42b1c"

    style.configure("Title.TLabel", font=("TkDefaultFont", 18, "bold"))
    style.configure("Section.TLabel", font=("TkDefaultFont", 11, "bold"))
    style.configure("Soft.TLabel", font=("TkDefaultFont", 9), foreground=soft)
    style.configure("Tiny.TLabel", font=("TkDefaultFont", 8), foreground=soft)
    style.configure("Status.TLabel", font=("TkDefaultFont", 10))
    style.configure("Good.TLabel", font=("TkDefaultFont", 10), foreground=good)
    style.configure("Bad.TLabel", font=("TkDefaultFont", 10), foreground=bad)

    main = ttk.Frame(root, padding=(24, 20, 24, 18))
    main.grid(sticky="nsew")

    wrap = 540

    ttk.Label(main, text="Eight Reds Launcher", style="Title.TLabel").grid(row=0, column=0, sticky="w")
    ttk.Label(
        main,
        text="Builds the game on this computer, from your own copy. It doesn't include the ROM or anything taken from it.",
        style="Soft.TLabel",
        wraplength=wrap,
        justify="left",
    ).grid(row=1, column=0, sticky="w", pady=(4, 14))

    # 1. ROM
    ttk.Label(main, text="1. Your ROM", style="Section.TLabel").grid(row=2, column=0, sticky="w")
    ttk.Label(
        main,
        text="US version, as .z64, .v64 or .n64. It stays on your computer and isn't sent anywhere.",
        style="Soft.TLabel",
        wraplength=wrap,
        justify="left",
    ).grid(row=3, column=0, sticky="w", pady=(2, 8))

    rom_row = ttk.Frame(main)
    rom_row.grid(row=4, column=0, sticky="ew", pady=(0, 14))
    rom_row.columnconfigure(1, weight=1)

    rom_state = {"path": ""}
    rom_label = ttk.Label(rom_row, text="No ROM chosen.", style="Soft.TLabel", wraplength=410, justify="left")

    # 2. Options
    ttk.Label(main, text="2. What to install", style="Section.TLabel").grid(row=5, column=0, sticky="w")

    var_textures = tk.BooleanVar(value=True)
    var_models = tk.BooleanVar(value=True)
    var_cleanup = tk.BooleanVar(value=True)

    chk_textures = ttk.Checkbutton(main, text="Realistic textures (440 MB, Poly Haven and SM64 Reloaded)", variable=var_textures)
    chk_models = ttk.Checkbutton(main, text="HD characters (64 MB, Render96)", variable=var_models)
    chk_cleanup = ttk.Checkbutton(main, text="Delete the temporary files at the end", variable=var_cleanup)
    chk_textures.grid(row=6, column=0, sticky="w", pady=(6, 2))
    chk_models.grid(row=7, column=0, sticky="w", pady=2)
    chk_cleanup.grid(row=8, column=0, sticky="w", pady=(2, 6))

    ttk.Label(
        main,
        text="The textures and characters are downloaded from their authors' sites. SM64 Reloaded and Render96 state no license: they are for personal use only.",
        style="Soft.TLabel",
        wraplength=wrap,
        justify="left",
    ).grid(row=9, column=0, sticky="w", pady=(0, 14))

    # 3. Build
    ttk.Label(main, text="3. Build", style="Section.TLabel").grid(row=10, column=0, sticky="w")

    progress = ttk.Progressbar(main, orient="horizontal", length=wrap, mode="determinate", maximum=1.0)
    progress.grid(row=11, column=0, sticky="ew", pady=(8, 6))

    status_label = ttk.Label(main, text="", style="Status.TLabel", wraplength=wrap, justify="left")
    status_label.grid(row=12, column=0, sticky="w", pady=(0, 12))

    btn_row = ttk.Frame(main)
    btn_row.grid(row=13, column=0, sticky="ew", pady=(0, 14))
    btn_row.columnconfigure(2, weight=1)

    ttk.Label(
        main,
        text="Free fan project. Not affiliated with, sponsored or endorsed by Nintendo. You need a legal copy of the original game.",
        style="Tiny.TLabel",
        wraplength=wrap,
        justify="left",
    ).grid(row=14, column=0, sticky="w")

    state = {
        "proc": None,
        "queue": queue.Queue(),
        "log_lines": [],
        "stage": "",
        "error": "",
        "warning": "",
        "cancelled": False,
        "indeterminate": False,
    }

    def set_progress(value):
        if value < 0:
            if not state["indeterminate"]:
                progress.configure(mode="indeterminate")
                progress.start(12)
                state["indeterminate"] = True
        else:
            if state["indeterminate"]:
                progress.stop()
                progress.configure(mode="determinate")
                state["indeterminate"] = False
            progress["value"] = max(0.0, min(1.0, value))

    def set_status(text, style_name="Status.TLabel"):
        status_label.configure(text=text, style=style_name)

    def refresh_buttons():
        running = state["proc"] is not None
        choose_btn.configure(state="disabled" if running else "normal")
        chk_textures.configure(state="disabled" if running else "normal")
        chk_models.configure(state="disabled" if running else "normal")
        chk_cleanup.configure(state="disabled" if running else "normal")
        play_btn.configure(state="normal" if (not running and os.path.isfile(game_path)) else "disabled")
        has_log = bool(state["log_lines"]) or os.path.isfile(log_path)
        log_btn.configure(state="normal" if has_log else "disabled")
        if running:
            main_btn.configure(text="Cancel", state="normal")
        else:
            main_btn.configure(text="Build", state="normal" if rom_state["path"] else "disabled")

    def use_rom(path):
        ok, msg = validate_rom(path)
        if ok:
            rom_state["path"] = os.path.abspath(path)
            rom_label.configure(text=msg, style="Good.TLabel")
            if state["proc"] is None:
                set_status("Ready to build.", "Status.TLabel")
        else:
            rom_state["path"] = ""
            rom_label.configure(text=msg, style="Bad.TLabel")
        refresh_buttons()

    def choose_rom():
        path = filedialog.askopenfilename(
            parent=root,
            title="Choose your US ROM (.z64, .v64, .n64)",
            filetypes=[("N64 ROMs", "*.z64 *.v64 *.n64"), ("All files", "*.*")],
        )
        if path:
            use_rom(path)

    def show_text_window(title, content):
        win = tk.Toplevel(root)
        win.title(title)
        win.geometry("680x460")
        frame = ttk.Frame(win, padding=12)
        frame.pack(fill="both", expand=True)
        txt = scrolledtext.ScrolledText(frame, wrap="word", font=("TkFixedFont", 9))
        txt.insert("1.0", content)
        txt.configure(state="disabled")
        txt.pack(fill="both", expand=True)
        bar = ttk.Frame(frame)
        bar.pack(fill="x", pady=(8, 0))

        def copy_all():
            root.clipboard_clear()
            root.clipboard_append(content)

        ttk.Button(bar, text="Copy", command=copy_all).pack(side="left")
        ttk.Button(bar, text="Close", command=win.destroy).pack(side="right")

    def show_credits():
        parts = []
        for candidate in (
            os.path.join(project_dir, "CREDITOS.txt"),
            os.path.join(script_dir, "CREDITOS.txt"),
            os.path.join(project_dir, "LICENSE"),
            os.path.join(script_dir, "LICENCA.txt"),
        ):
            if os.path.isfile(candidate):
                with open(candidate, "r", encoding="utf-8", errors="replace") as f:
                    parts.append(f.read().strip())
                if len(parts) == 2:
                    break
        show_text_window("Credits and licenses", "\n\n" + ("\n\n" + "-" * 60 + "\n\n").join(parts))

    def show_log():
        chunks = []
        if state["log_lines"]:
            chunks.append("=== Launcher output ===\n" + "\n".join(state["log_lines"]))
        if os.path.isfile(log_path):
            with open(log_path, "r", encoding="utf-8", errors="replace") as f:
                data = f.read().strip()
            if data:
                chunks.append("=== Compiler log (compilar_linux.log) ===\n" + data[-60000:])
        show_text_window("Build log", "\n\n".join(chunks) if chunks else "No log yet.")

    def play_game():
        if not os.path.isfile(game_path):
            refresh_buttons()
            return
        try:
            subprocess.Popen([game_path], cwd=os.path.dirname(game_path), start_new_session=True)
        except OSError as exc:
            messagebox.showerror("Eight Reds Launcher", f"Could not open the game:\n{exc}")

    def kill_build():
        proc = state["proc"]
        if proc is None:
            return
        state["cancelled"] = True
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGTERM)
        except OSError:
            pass

    def reader_thread(proc, out_queue):
        try:
            for raw in iter(proc.stdout.readline, ""):
                out_queue.put(("line", raw.rstrip("\r\n")))
        finally:
            proc.stdout.close()
            code = proc.wait()
            out_queue.put(("done", code))

    def poll_output():
        if state["proc"] is None:
            return
        finished_code = None
        while True:
            try:
                kind, payload = state["queue"].get_nowait()
            except queue.Empty:
                break
            if kind == "done":
                finished_code = payload
                break
            line = payload
            state["log_lines"].append(line)
            ltype, val = parse_progress_line(line)
            if ltype == "part":
                set_progress(val)
            elif ltype == "stage":
                state["stage"] = val
                set_status(val, "Status.TLabel")
            elif ltype == "step":
                prefix = f"{state['stage']}: " if state["stage"] else ""
                set_status(prefix + val, "Status.TLabel")
            elif ltype == "error":
                state["error"] = val
            elif ltype == "warning":
                state["warning"] = val

        if finished_code is not None:
            state["proc"] = None
            if state["cancelled"]:
                set_progress(0.0)
                set_status("Build cancelled.", "Soft.TLabel")
            elif finished_code == 0:
                set_progress(1.0)
                if state["warning"]:
                    set_status(f"Ready to play. Note: {state['warning']}", "Good.TLabel")
                else:
                    set_status("Done! Click Play to start the game.", "Good.TLabel")
            else:
                set_progress(0.0)
                msg = state["error"] or "The build failed. Click 'Show log' for details."
                set_status(msg, "Bad.TLabel")
            refresh_buttons()
            return
        root.after(80, poll_output)

    def start_or_cancel():
        if state["proc"] is not None:
            if messagebox.askyesno("Cancel build", "Stop the current build?"):
                set_status("Cancelling...", "Soft.TLabel")
                kill_build()
            return
        if not rom_state["path"]:
            return
        missing = missing_dependencies(need_models=var_models.get())
        if missing:
            text = (
                "Missing build dependencies:\n  "
                + ", ".join(missing)
                + "\n\nInstall them in a terminal and try again:\n\n"
                + INSTALL_HINTS
            )
            show_text_window("Missing build dependencies", text)
            set_status("Missing build dependencies. Install them and try again.", "Bad.TLabel")
            return

        cmd = ["bash", os.path.join(script_dir, "construir_linux.sh")]
        if not var_textures.get():
            cmd.append("--sem-texturas")
        if not var_models.get():
            cmd.append("--sem-modelos")
        if not var_cleanup.get():
            cmd.append("--guardar")

        env = os.environ.copy()
        env["ER_LANCADOR"] = "1"
        env["ER_ROM"] = rom_state["path"]

        state["log_lines"] = []
        state["stage"] = ""
        state["error"] = ""
        state["warning"] = ""
        state["cancelled"] = False
        set_progress(-1.0)
        set_status("Starting build...", "Status.TLabel")

        try:
            proc = subprocess.Popen(
                cmd,
                cwd=project_dir,
                env=env,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                bufsize=1,
                start_new_session=True,
            )
        except OSError as exc:
            set_progress(0.0)
            set_status(f"Could not start build: {exc}", "Bad.TLabel")
            refresh_buttons()
            return

        state["proc"] = proc
        refresh_buttons()
        threading.Thread(target=reader_thread, args=(proc, state["queue"]), daemon=True).start()
        root.after(80, poll_output)

    def on_close():
        if state["proc"] is not None:
            if not messagebox.askyesno("Close launcher", "A build is in progress. Cancel it and close?"):
                return
            kill_build()
        root.destroy()

    choose_btn = ttk.Button(rom_row, text="Choose ROM...", command=choose_rom)
    choose_btn.grid(row=0, column=0, padx=(0, 10))
    rom_label.grid(row=0, column=1, sticky="w")

    ttk.Button(btn_row, text="Credits and licenses", command=show_credits).grid(row=0, column=0, padx=(0, 8))
    log_btn = ttk.Button(btn_row, text="Show log", command=show_log)
    log_btn.grid(row=0, column=1)
    play_btn = ttk.Button(btn_row, text="Play", command=play_game)
    play_btn.grid(row=0, column=3, padx=(0, 8))
    main_btn = ttk.Button(btn_row, text="Build", command=start_or_cancel)
    main_btn.grid(row=0, column=4)

    root.protocol("WM_DELETE_WINDOW", on_close)

    if initial_rom:
        use_rom(initial_rom)
    else:
        if os.path.isfile(game_path):
            set_status("The game is already built. Click Play, or choose a ROM to rebuild.", "Good.TLabel")
        refresh_buttons()

    root.mainloop()
    lock_file.close()
    return 0


def main():
    if sys.platform != "linux":
        sys.exit("This launcher is for Linux. Use Eight Reds Launcher.command on macOS or Eight Reds Launcher.bat on Windows.")
    initial_rom = sys.argv[1] if len(sys.argv) > 1 else ""
    return run_gui(initial_rom)


if __name__ == "__main__":
    raise SystemExit(main())
