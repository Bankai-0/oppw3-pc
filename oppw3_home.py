"""Home-screen style front end for the port launcher. Needs Pillow.

Optional art: put your own picture at art/background.png (or .jpg) next to the launcher.
"""
import tkinter as tk
from tkinter import ttk

from PIL import Image, ImageDraw, ImageOps, ImageTk

import oppw3_launcher as core

W, H = 1100, 640
CREAM, INK, SEA, CORAL, SUN = "#fff6e0", "#0b2233", "#12445c", "#e8503a", "#ffc445"
CARD_Y = (150, 250, 350)


def background():
    """The player's own art if present, otherwise a drawn sunset sea."""
    for name in ("background.png", "background.jpg"):
        path = core.ROOT / "art" / name
        if path.is_file():
            image = ImageOps.fit(Image.open(path).convert("RGBA"), (W, H))
            break
    else:
        image = Image.new("RGBA", (W, H))
        draw = ImageDraw.Draw(image)
        for y in range(H):
            t = min(y / 420, 1)
            draw.line((0, y, W, y), fill=(int(24 + 220 * t), int(52 + 100 * t), int(92 - 10 * t), 255))
        draw.ellipse((500, 250, 760, 510), fill=SUN)
        draw.rectangle((0, 400, W, H), fill=SEA)
        for row, y in enumerate(range(415, H, 24)):
            for x in range(-60 + row % 2 * 40, W, 80):
                draw.arc((x, y, x + 80, y + 26), 200, 340, fill="#3c7f93", width=2)
    shade = Image.new("RGBA", (W, H))
    draw = ImageDraw.Draw(shade)
    for x in range(640):   # darken the left side so the text stays readable
        draw.line((x, 0, x, H), fill=(5, 18, 30, int(210 * (1 - x / 640))))
    draw.rounded_rectangle((24, 18, 420, 68), 25, fill=(5, 18, 30, 190))
    for y in CARD_Y:
        draw.rounded_rectangle((760, y, 1070, y + 84), 14, fill=(5, 18, 30, 180))
    return Image.alpha_composite(image, shade)


class Home(core.Launcher):
    def __init__(self):
        super().__init__()
        self.geometry("")
        self.resizable(False, False)

    def build_header(self):
        pass   # the title is drawn on the home screen

    def build_tabs(self):
        self.canvas = tk.Canvas(self, width=W, height=H, highlightthickness=0, bg=INK)
        self.canvas.pack()
        self.picture = ImageTk.PhotoImage(background())
        self.canvas.create_image(0, 0, image=self.picture, anchor="nw")
        text = self.canvas.create_text
        text(60, 160, text="One Piece", fill=SUN, font=("Georgia", 22, "italic"), anchor="w")
        text(56, 222, text="Pirate\nWarriors 3", fill=CREAM, font=("Georgia", 44, "bold"), anchor="nw")
        text(60, 390, text="Unofficial PC port. Bring your own game dump.", fill=CREAM,
             font=("Segoe UI", 12), anchor="w")

        style = ttk.Style(self)
        style.configure("Play.TButton", background=CORAL, foreground="white")
        self.play_button = ttk.Button(self, text="▶  Play", style="Play.TButton",
                                      command=lambda: self.start(self.play))
        self.canvas.create_window(60, 440, window=self.play_button, anchor="w")
        install = ttk.Button(self, text="Install / Update", command=lambda: self.start(self.install))
        self.canvas.create_window(270, 440, window=install, anchor="w")

        self.cards = []
        for y in CARD_Y:
            title = text(780, y + 26, fill=CREAM, font=("Segoe UI", 12, "bold"), anchor="w")
            state = text(780, y + 56, font=("Segoe UI", 10), anchor="w")
            self.cards.append((title, state))
        choose = ttk.Button(self, text="Choose game folder", command=self.browse)
        self.canvas.create_window(1070, 468, window=choose, anchor="e")

        self.pages = {name: ttk.Frame(self, padding=20) for name in ("Settings", "Report a bug", "Log")}
        self.build_settings(self.pages["Settings"])
        self.build_report(self.pages["Report a bug"])
        self.output = tk.Text(self.pages["Log"], bg=INK, fg=CREAM, relief="flat", font=("Consolas", 9))
        self.output.pack(fill="both", expand=True)

        nav = tk.Frame(self, bg="#08151f")
        for name in ("Home", *self.pages):
            ttk.Button(nav, text=name, command=lambda n=name: self.show(n)).pack(side="left", padx=2)
        self.canvas.create_window(36, 43, window=nav, anchor="w")
        self.bind("<Escape>", lambda _: self.show("Home"))

    def show(self, name):
        for page in self.pages.values():
            page.place_forget()
        if name in self.pages:
            self.pages[name].place(x=40, y=86, width=W - 80, height=H - 106)
            self.pages[name].lift()

    def start(self, task):
        if not self.busy:
            self.show("Log")
            self.run_task(task)

    def browse(self):
        super().browse()
        self.refresh_checks()

    def refresh_checks(self):
        folder = self.source.get().strip()
        game = (core.GAME / "eboot.bin").exists()
        rows = (("Game files", game, "Set up" if game else "Folder chosen" if folder else "Choose your dump folder"),
                ("Compiler (MSYS2)", not (core.PORT / "build.sh").exists() or (core.MSYS / "usr/bin/bash.exe").exists(),
                 "Found" if (core.PORT / "build.sh").exists() else "Not needed"),
                ("Port build", self.built(), "Built"))
        for (title, state), (name, ok, note) in zip(self.cards, rows):
            self.canvas.itemconfig(title, text=name)
            self.canvas.itemconfig(state, text=note if ok or name == "Game files" else "Press Install / Update",
                                   fill="#7fe0a0" if ok else SUN)


if __name__ == "__main__":
    Home().mainloop()
