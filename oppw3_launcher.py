"""Launcher for the One Piece: Pirate Warriors 3 PC port (unofficial). Standard library only.

It installs and builds the port from your own game dump, edits the port's settings, starts the
game, and packs a bug report that players can attach to a GitHub issue. No game files are included.
"""
import os
import platform
import re
import shutil
import subprocess
import sys
import threading
import time
import webbrowser
import zipfile
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

# Inside a PyInstaller exe __file__ points at a temp folder, so use the folder the exe is in.
ROOT = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
PORT = ROOT / "port"
GAME = ROOT / "game"
LOGS = ROOT / "logs"
INI = PORT / "tlg.ini"
MSYS = Path(os.environ.get("MSYS2_ROOT") or Path(os.environ.get("SystemDrive", "C:") + "/") / "msys64")
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)
PACKAGES = ("git patch mingw-w64-clang-x86_64-{toolchain,cmake,ninja,pkgconf,python,vulkan-headers,"
            "vulkan-loader,vulkan-memory-allocator,glslang,sdl3,fmt,boost,robin-map,xxhash,ffmpeg,"
            "zydis,spirv-tools,spirv-headers,spirv-cross}")

BG, PANEL, TEXT, MUTED, RED, GOLD = "#0f1b2d", "#172a45", "#f4f1e8", "#8fa3bf", "#d7322f", "#f2b632"
LANGUAGES = {"English": 1, "Japanese": 0, "French": 2, "Spanish": 3, "German": 4, "Italian": 5}
DISPLAY = {"Borderless": "borderless", "Window": "windowed", "Fullscreen": "fullscreen",
           "Exclusive fullscreen": "exclusive"}


def python_exe():
    """python.exe even when the launcher itself runs under pythonw.exe."""
    if getattr(sys, "frozen", False):   # the exe is not a Python interpreter
        found = shutil.which("python")
        if not found:
            raise RuntimeError("install Python 3 from python.org first")
        return found
    exe = Path(sys.executable)
    console = exe.with_name("python.exe")
    return str(console if console.exists() else exe)


def read_pairs(path):
    values = {}
    if path.exists():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            key, sep, value = line.partition("=")
            if sep:
                values[key] = value
    return values


def write_pairs(path, changes):
    """Change only the given keys; everything else in the file stays as it is."""
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines() if path.exists() else []
    left = dict(changes)
    for i, line in enumerate(lines):
        key, sep, _ = line.partition("=")
        if sep and key in left:
            lines[i] = f"{key}={left.pop(key)}"
    lines += [f"{key}={value}" for key, value in left.items()]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def scrub(text):
    """Remove the Windows user name from paths before a log is shared."""
    return re.sub(r"(?i)([A-Z]:[\\/]+Users[\\/]+|/[a-z]/Users/)[^\\/\r\n\"']+", r"\1<user>", text)


class Launcher(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Pirate Warriors 3 - PC port launcher")
        self.geometry("860x690")
        self.minsize(760, 670)
        self.configure(bg=BG)
        LOGS.mkdir(exist_ok=True)
        self.own = LOGS / "launcher.ini"          # game folder and language (the port rewrites tlg.ini)
        self.busy = False
        self.source = tk.StringVar(value=read_pairs(self.own).get("game_folder", ""))
        self.status = tk.StringVar(value="Ready.")
        self.build_style()
        self.build_header()
        self.build_tabs()
        tk.Label(self, textvariable=self.status, bg=BG, fg=MUTED, anchor="w").pack(fill="x", padx=18, pady=(0, 8))
        self.refresh_checks()

    # ---------------------------------------------------------------- layout
    def build_style(self):
        style = ttk.Style(self)
        style.theme_use("clam")
        style.configure(".", background=PANEL, foreground=TEXT, fieldbackground=BG, font=("Segoe UI", 10))
        style.configure("TNotebook", background=BG, borderwidth=0)
        style.configure("TNotebook.Tab", background=BG, foreground=MUTED, padding=(18, 8))
        style.map("TNotebook.Tab", background=[("selected", PANEL)], foreground=[("selected", GOLD)])
        style.configure("TButton", background=BG, padding=(14, 7))
        style.map("TButton", background=[("active", "#22395c")])
        style.configure("Play.TButton", background=RED, foreground="white", font=("Segoe UI", 16, "bold"), padding=(40, 12))
        style.map("Play.TButton", background=[("disabled", "#6b3a3a"), ("active", "#f0453f")])
        style.map("TCombobox", fieldbackground=[("readonly", BG)], foreground=[("readonly", TEXT)])
        style.map("TCheckbutton", background=[("active", PANEL)])

    def build_header(self):
        header = tk.Frame(self, bg=BG)
        header.pack(fill="x", padx=18, pady=(14, 8))
        tk.Label(header, text="ONE PIECE", bg=BG, fg=GOLD, font=("Segoe UI", 12, "bold")).pack(anchor="w")
        tk.Label(header, text="PIRATE WARRIORS 3", bg=BG, fg=TEXT, font=("Segoe UI", 24, "bold")).pack(anchor="w")
        tk.Label(header, text="Unofficial PC port  -  bring your own game dump", bg=BG, fg=MUTED).pack(anchor="w")
        tk.Frame(self, bg=RED, height=3).pack(fill="x", padx=18)

    def build_tabs(self):
        tabs = ttk.Notebook(self)
        tabs.pack(fill="both", expand=True, padx=18, pady=10)
        play, settings, report = (ttk.Frame(tabs, padding=16) for _ in range(3))
        tabs.add(play, text="Play")
        tabs.add(settings, text="Settings")
        tabs.add(report, text="Report a bug")
        self.build_play(play)
        self.build_settings(settings)
        self.build_report(report)

    def build_play(self, frame):
        ttk.Label(frame, text="Your game folder (decrypted dump, CUSA01742):").pack(anchor="w")
        row = ttk.Frame(frame)
        row.pack(fill="x", pady=(4, 8))
        ttk.Entry(row, textvariable=self.source).pack(side="left", fill="x", expand=True)
        ttk.Button(row, text="Browse", command=self.browse).pack(side="left", padx=(8, 0))
        self.checks = ttk.Label(frame, justify="left")
        self.checks.pack(anchor="w", pady=(0, 8))
        buttons = ttk.Frame(frame)
        buttons.pack(anchor="w")
        self.play_button = ttk.Button(buttons, text="PLAY", style="Play.TButton", command=lambda: self.run_task(self.play))
        self.play_button.pack(side="left")
        ttk.Button(buttons, text="Install / Update", command=lambda: self.run_task(self.install)).pack(side="left", padx=12)
        self.output = tk.Text(frame, height=8, bg=BG, fg=MUTED, relief="flat", font=("Consolas", 9), wrap="none")
        self.output.pack(fill="both", expand=True, pady=(12, 0))

    def build_settings(self, frame):
        ini = read_pairs(INI)
        own = read_pairs(self.own)
        self.vars = {}

        def combo(row, label, key, choices, current):
            ttk.Label(frame, text=label).grid(row=row, column=0, sticky="w", pady=3)
            var = tk.StringVar(value=next((n for n, v in choices.items() if str(v) == str(current)), next(iter(choices))))
            ttk.Combobox(frame, textvariable=var, values=list(choices), state="readonly", width=24).grid(row=row, column=1, sticky="w")
            self.vars[key] = (var, choices)

        def check(row, label, key, default):
            var = tk.BooleanVar(value=ini.get(key, default) == "1")
            ttk.Checkbutton(frame, text=label, variable=var).grid(row=row, column=0, columnspan=2, sticky="w", pady=1)
            self.vars[key] = (var, None)

        def slider(row, label, key, low, high, default):
            ttk.Label(frame, text=label).grid(row=row, column=0, sticky="w", pady=3)
            var = tk.DoubleVar(value=float(ini.get(key) or default))
            box = ttk.Frame(frame)
            box.grid(row=row, column=1, sticky="w")
            shown = ttk.Label(box, width=6)
            update = lambda *_: shown.config(text=f"{var.get():.0f}" if high > 10 else f"{var.get():.2f}")
            ttk.Scale(box, variable=var, from_=low, to=high, length=180, command=update).pack(side="left")
            shown.pack(side="left", padx=6)
            update()
            self.vars[key] = (var, "int" if high > 10 else "float")

        combo(0, "Screen", "display_mode", DISPLAY, ini.get("display_mode", "borderless"))
        combo(1, "Frame rate", "fps_limit", {"60 FPS (normal)": 60, "30 FPS": 30}, ini.get("fps_limit", "60"))
        combo(2, "Game language", "language", LANGUAGES, own.get("language", "1"))
        check(3, "VSync (no tearing)", "vsync", "1")
        check(4, "Sharpen the picture", "rcas", "1")
        slider(5, "Sharpen strength", "rcas_strength", 0, 100, 60)
        check(6, "Show FPS", "show_fps", "0")
        check(7, "Mouse camera", "mouse_enabled", "1")
        slider(8, "Mouse sensitivity", "mouse_sensitivity", 0.1, 3.0, 1.0)
        check(9, "Invert mouse up/down", "mouse_invert_y", "0")
        check(10, "Controller vibration", "rumble", "1")
        ttk.Label(frame, text="Speed shortcuts (faster, but effects may flicker or go missing):").grid(
            row=11, column=0, columnspan=2, sticky="w", pady=(8, 2))
        check(12, "Compile effects in the background", "async_shaders", "0")
        check(13, "Delayed graphics read-back", "deferred_readback", "0")
        check(14, "Reuse previous frame's data", "stale_readback", "0")
        ttk.Button(frame, text="Save settings", command=self.save_settings).grid(row=15, column=0, sticky="w", pady=(8, 0))

    def build_report(self, frame):
        ttk.Label(frame, justify="left", wraplength=700, text=(
            "Found a bug? Play until it happens, close the game, then press the button below.\n\n"
            "It makes a zip with the last game log, the install log, your port settings and your GPU "
            "and Windows version. Your Windows user name is removed from paths. No game files are "
            "included. Attach the zip to a GitHub issue and say what you were doing when it happened.")).pack(anchor="w")
        ttk.Label(frame, text="What happened? (saved inside the report)").pack(anchor="w", pady=(12, 2))
        self.note = tk.Text(frame, height=6, bg=BG, fg=TEXT, insertbackground=TEXT, relief="flat", wrap="word")
        self.note.pack(fill="x")
        row = ttk.Frame(frame)
        row.pack(anchor="w", pady=12)
        ttk.Button(row, text="Create bug report", command=self.make_report).pack(side="left")
        ttk.Button(row, text="Open GitHub issues", command=self.open_issues).pack(side="left", padx=10)

    # ---------------------------------------------------------------- state
    def browse(self):
        folder = filedialog.askdirectory(title="Select your decrypted game folder")
        if folder:
            self.source.set(str(Path(folder)))
            write_pairs(self.own, {"game_folder": str(Path(folder))})

    def built(self):
        return any((PORT / "out").glob("tlg-probe*"))

    def refresh_checks(self):
        mark = lambda ok: "OK " if ok else "-- "
        self.checks.config(text="\n".join([
            mark((GAME / "eboot.bin").exists()) + "Game files set up",
            mark((MSYS / "usr/bin/bash.exe").exists()) + "Compiler (MSYS2)",
            mark(self.built()) + "Port built"]))

    def save_settings(self):
        values = {}
        for key, (var, kind) in self.vars.items():
            if isinstance(kind, dict):
                values[key] = kind[var.get()]
            elif kind == "int":
                values[key] = int(round(var.get()))
            elif kind == "float":
                values[key] = f"{var.get():.2f}"
            else:
                values[key] = int(var.get())
        write_pairs(self.own, {"language": values.pop("language")})
        write_pairs(INI, values)
        self.status.set("Settings saved.")

    # ---------------------------------------------------------------- tasks
    def say(self, line):
        def add():
            self.output.insert("end", line.rstrip() + "\n")
            if int(self.output.index("end-1c").split(".")[0]) > 300:
                self.output.delete("1.0", "100.0")
            self.output.see("end")
        self.after(0, add)

    def run_task(self, task):
        if self.busy:
            return
        self.save_settings()
        self.busy = True
        self.play_button.state(["disabled"])
        self.status.set("Working...")
        source = self.source.get().strip()
        language = read_pairs(self.own).get("language", "1")

        def work():
            try:
                task(source, language)
                self.after(0, self.status.set, "Done.")
            except Exception as error:  # shown to the player; details are in the logs folder
                self.say(f"FAILED: {error}")
                self.after(0, self.status.set, "Something failed. Use 'Report a bug'.")
            finally:
                self.busy = False
                self.after(0, lambda: (self.play_button.state(["!disabled"]), self.refresh_checks()))
        threading.Thread(target=work, daemon=True).start()

    def step(self, log, command, env=None, check=True):
        process = subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                   encoding="utf-8", errors="replace", creationflags=NO_WINDOW)
        for line in process.stdout:
            log.write(line)
            log.flush()
            self.say(line)
        if process.wait() and check:
            raise RuntimeError(f"step failed (exit {process.returncode}): {' '.join(map(str, command))[:120]}")
        return process.returncode

    def setup_game(self, source):
        if (GAME / "eboot.bin").exists() and (not source or Path(source).resolve() == GAME.resolve()):
            return
        src = Path(source) if source else None
        if not src or not src.is_dir():
            raise RuntimeError("choose your game folder first")
        for needed in ("sce_module/libc.prx", "sce_sys/param.sfo"):
            if not (src / needed).is_file():
                raise RuntimeError(f"not a complete dump, missing {needed}")
        eboot = next((src / n for n in ("eboot.elf", "eboot.bin") if (src / n).is_file()), None)
        if not eboot:
            raise RuntimeError("no eboot.elf or eboot.bin in that folder")
        GAME.mkdir(exist_ok=True)
        shutil.copy2(eboot, GAME / "eboot.bin")
        for item in src.iterdir():
            target = GAME / item.name
            if item.name.lower() in ("eboot.bin", "eboot.elf"):
                continue
            if item.name.lower() in ("sce_module", "sce_sys"):
                shutil.copytree(item, target, dirs_exist_ok=True)
            elif not target.exists():
                if item.is_dir():   # link large data instead of copying it
                    subprocess.run(["cmd", "/c", "mklink", "/J", str(target), str(item)], check=True, creationflags=NO_WINDOW)
                else:
                    try:
                        os.link(item, target)
                    except OSError:
                        shutil.copy2(item, target)

    def install(self, source, language):
        with open(LOGS / "install_log.txt", "w", encoding="utf-8") as log:
            self.say("Setting up game files...")
            self.setup_game(source)
            if not (PORT / "build.sh").exists():   # release folder: already built
                return
            git = shutil.which("git")
            marker = ROOT / ".lf_done"
            if not marker.exists():
                if not git or not (ROOT / ".git").exists():
                    raise RuntimeError("download this project with 'git clone', not as a zip")
                base = [git, "-c", "core.autocrlf=false", "-C", str(ROOT)]
                self.step(log, base + ["submodule", "update", "--init", "--recursive"])
                # The build applies patches that need LF line endings in the third-party submodules.
                self.step(log, base + ["submodule", "foreach", "--recursive",
                                       "git config core.autocrlf false && git rm -r -q --cached . && git reset --hard -q"])
                marker.write_text("done\n")
            bash = MSYS / "usr/bin/bash.exe"
            fresh = not self.built()
            if not bash.exists():
                self.say("Installing MSYS2 (several GB)...")
                self.step(log, ["winget", "install", "-e", "--id", "MSYS2.MSYS2",
                                "--accept-source-agreements", "--accept-package-agreements"])
            env = dict(os.environ, MSYSTEM="CLANG64", CHERE_INVOKING="1")
            if fresh:
                self.say("Updating MSYS2 and installing the compiler...")
                self.step(log, [str(bash), "-lc", "pacman -Syu --noconfirm"], env=env, check=False)
                self.step(log, [str(bash), "-lc", "pacman -Syu --noconfirm --ask=4"], env=env)
                self.step(log, [str(bash), "-lc", f"pacman -S --needed --noconfirm {PACKAGES}"], env=env)
            self.say("Building the port (the first time can take 30 minutes)...")
            self.step(log, [str(bash), "-lc", f"cd \"$(cygpath -u '{PORT}')\" && bash build.sh"], env=env)

    def play(self, source, language):
        if not self.built() or not (GAME / "eboot.bin").exists():
            self.install(source, language)
        python = python_exe()
        with open(LOGS / "run_log.txt", "w", encoding="utf-8") as log:
            if subprocess.run([python, "-c", "import iced_x86"], capture_output=True, creationflags=NO_WINDOW).returncode:
                self.step(log, [python, "-m", "pip", "install", "iced-x86"])
            env = dict(os.environ, TLG_GAME_DIR=str(GAME), PYTHONUNBUFFERED="1",
                       TLG_LANGUAGE=language, TLG_HITCH_REPORT_MS="8000")
            env["PATH"] = str(MSYS / "clang64/bin") + os.pathsep + env["PATH"]
            code = self.step(log, [python, str(PORT / "run.py")], env=env, check=False)
            log.write(f"\nGame process ended with exit code {code}\n")
            self.say(f"The game closed (exit code {code}).")

    # ---------------------------------------------------------------- bug report
    def system_info(self):
        lines = [f"Windows: {platform.platform()}", f"CPU: {platform.processor()}", f"Python: {platform.python_version()}"]
        try:
            gpu = subprocess.run(["powershell", "-NoProfile", "-Command",
                                  "Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name + ' driver ' + $_.DriverVersion }"],
                                 capture_output=True, text=True, timeout=20, creationflags=NO_WINDOW).stdout.strip()
            lines.append(f"GPU: {gpu}")
        except (OSError, subprocess.TimeoutExpired):
            lines.append("GPU: unknown")
        return "\n".join(lines)

    def make_report(self):
        target = LOGS / f"bug_report_{time.strftime('%Y%m%d_%H%M%S')}.zip"
        with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as bundle:
            bundle.writestr("description.txt", scrub(self.note.get("1.0", "end").strip()) + "\n\n" + self.system_info() + "\n")
            for path in (LOGS / "run_log.txt", LOGS / "install_log.txt", INI):
                if path.exists():
                    data = path.read_bytes()[-2_000_000:]   # the end of a log matters most
                    bundle.writestr(path.name, scrub(data.decode("utf-8", errors="replace")))
        self.status.set(f"Report saved: {target.name}")
        if hasattr(os, "startfile"):
            os.startfile(LOGS)

    def open_issues(self):
        try:
            url = subprocess.run(["git", "-C", str(ROOT), "remote", "get-url", "origin"],
                                 capture_output=True, text=True, creationflags=NO_WINDOW).stdout.strip()
        except OSError:
            url = ""
        url = url.removesuffix(".git")
        if url.startswith("https://github.com/") and "HayatoG/" not in url:
            webbrowser.open(url + "/issues/new")
        else:
            messagebox.showinfo("GitHub", "This copy has no GitHub page set. Open the page you downloaded it from.")


if __name__ == "__main__":
    Launcher().mainloop()
