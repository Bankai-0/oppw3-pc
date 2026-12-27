# One Piece: Pirate Warriors 3 - unofficial PC port (Windows)

Runs the PS4 version (CUSA01742) natively on Windows with Vulkan graphics. It is **early and buggy**, and bug reports are very welcome.

**No game files are included, and none will be.** You need a decrypted dump of a copy you own. Please don't ask for game files.

This project is not affiliated with or endorsed by Bandai Namco, Koei Tecmo, Toei Animation, Shueisha or Sony.

## Features

* Launcher with Play, settings and bug report in one window
* Borderless, windowed and fullscreen modes
* 30 or 60 FPS, VSync and sharpening
* Mouse camera and controller vibration
* Bug reports that remove your Windows user name from paths

## Status

| Area | State |
|---|---|
| Boot, menus, save loading | Works |
| First mission | Finished on the developer's PC without a game-breaking bug |
| Sound effects, battle voices | Work |
| Video voices | Missing |
| Hit and charge effects | Large white flashes; some ground lighting missing |
| Attack animations | Sometimes look too fast |
| Online features | Not supported |

Only tested on one PC (NVIDIA GeForce RTX 5060, Intel CPU). Later missions are untested.

## Requirements

* Windows 10 or 11, 64-bit
* A graphics card with a recent Vulkan driver
* [Python 3](https://www.python.org/) and [Git](https://git-scm.com/)
* About 15 GB of free disk space
* Your game dump: `eboot.elf` or `eboot.bin` (decrypted), `sce_module/`, `sce_sys/` and the game data

## Install

```
git clone --recursive -c core.autocrlf=false https://github.com/YOUR_NAME/oppw3-pc.git
```

1. Double-click `Launch OPPW3.bat`, or run `BUILD_EXE.bat` once and open `OPPW3.exe`.
2. Choose your game folder.
3. Press **Install / Update**. The first time installs MSYS2 (or updates the one you have) and builds the port.
4. Press **PLAY**.

## Reporting bugs

In the launcher open **Report a bug**, describe what happened, and press **Create bug report**. Attach the zip to a [new issue](../../issues/new). It holds logs, settings and your GPU/Windows version, with your user name removed. Have a look inside before you upload it.

## Credits and licence

GPL-2.0-or-later, like the projects it is built on (see `LICENSE`).

* [HayatoG/iss_pc](https://github.com/HayatoG/iss_pc) - the base this port is built on, and the projects it credits
* [HayatoG/gr2_pc](https://github.com/HayatoG/gr2_pc) - the NGS2 audio mixer
* [shadPS4](https://github.com/shadps4-emu/shadPS4) - the graphics layer
* [LibAtrac9](https://github.com/Thealexbarney/LibAtrac9) and [minimp3](https://github.com/lieff/minimp3) - audio decoding
