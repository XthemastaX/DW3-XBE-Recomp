# Dynasty Warriors 3 - XBE Recomp

An unofficial native PC port of **Dynasty Warriors 3**, statically recompiled from the original Xbox version, with
the content of **Xtreme Legends** ported over from the PS2. It runs as a normal Windows program, with no emulator.

> [!NOTE]
> No game files are included. You need your own disc images: Dynasty Warriors 3 (USA, Xbox) and, optionally,
> Dynasty Warriors 3: Xtreme Legends (USA, PS2). The setup does the rest.

> [!TIP]
> **Have an Xtreme Legends save on the PS2?** Bring it over with **Gate Captain**'s
> [PS2 save converter](https://github.com/GateCaptainDW4/dw3-recomp-save-converter), a separate tool. It works with
> saves from the USA version and is still in beta, so back up your saves first.

## Highlights

- **Xtreme Legends on top of the Xbox game:** its stages, Musou stories, challenges, items, bodyguards, 5th weapons
  and Very Hard. Play XTREME or ORIGINAL from the main menu.
- **Modern display:** any resolution, true 16:9 with menus and HUD laid out for it, high refresh rates, and
  rendering at up to 200% of your screen's resolution.
- **Better visuals:** dynamic shadows, sharp text, texture filtering and support for texture packs.
- **Up to four players on one PC:** co-op in Free, Musou and Challenge Mode, and Versus Mode as teams or free-for-all, with a
  screen for each player.
- **Play your way:** Xbox, PlayStation and Switch controllers, or keyboard and mouse with your own key bindings.
  Button prompts can match what you use. The right stick turns the camera.
- **Built-in mods:** gameplay changes, fixes, battle music and CPU officer costumes, all switchable in the game.
  There's even a loading screen minigame, rebuilt from pictures the original left unused.
- **Mods by other players:** new models, textures and music, and code mods written in Lua or as opcode changes.
- **Optional add-ons:** language packs (German, French, Japanese, Korean and Chinese), voice packs and extra
  costumes, as separate downloads. Extract them into the game folder.

> [!NOTE]
> Installing Xtreme Legends doesn't unlock everything right away. Its Musou stories belong to the "Other" characters
> (Diao Chan, Lu Bu, Dong Zhuo, Yuan Shao, Zhang Jiao, Meng Huo and Zhu Rong), and each of them must be unlocked in the
> game before you can play them, like in the 2026 Remaster. Until you have one of them, choosing XTREME in Musou Mode or
> Free Mode tells you to play ORIGINAL first.

Press **F1** for settings and **F2** for mods. Every option is explained in [OPTIONS.md](OPTIONS.md). To make your own
mods, see [MODDING.md](MODDING.md) and, for code mods, [CODE_MODS.md](CODE_MODS.md).

*This is a fan project, not affiliated with or endorsed by Koei Tecmo.*

## What you need

- **Dynasty Warriors 3 (USA)** for the original Xbox (required).
- **Dynasty Warriors 3: Xtreme Legends (USA)** for the PS2, SLUS-20617 (optional: the Xtreme Legends content). A
  plain XL disc works, and so does an image that also has the base game on it.

Only these releases work: the port is made from them. European (PAL), Japanese, translated or modded images are
refused, and the setup names what it found.

## Installation

**With RecompLauncher:** install the port from [its page there](https://recomplauncher.com/game/dw3-xbe-recomp) and pick your disc images. It does the setup for you. To install it yourself instead:

1. Download `DW3_PC_Port-v1.1.0-Windows-x64.zip` from the [latest release](https://github.com/XthemastaX/DW3-XBE-Recomp/releases/latest) (not "Source code") and extract it whole into a folder of its own. Any drive and folder name works, for example `D:\Games\DW3`
   (about 10 GB free space needed during setup). Keep the path short and in English letters, and outside Program Files
   and OneDrive. You can move or rename the folder later.
2. Run `Setup.bat`. In its window, pick your Xbox image and, for Xtreme Legends, your XL image, then **Install**.
   The base game takes a minute; with Xtreme Legends about 10 minutes (it converts XL's stages, voices and movies).
   If it stops, fix what it says and run it again: it continues where it stopped.
3. Run `DW3.exe`. The first start compiles the game's code for your PC (a few minutes, once).

Nothing else needs installing: the setup brings its own Python. To add Xtreme Legends later, run the setup again
with both images.

## Extras
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.
- **Window icon** - The setup makes `DW3.ico` from your disc's save icon; replace it with any icon you like.

## System Requirements

### Minimum
- **OS:** Windows 10 or 11, 64-bit.
- **Processor:** 64-bit with SSE4.2: Intel Core from about 2009, AMD from about 2011.
- **Graphics:** a card or chip with Direct3D 12 support. The built-in graphics of Intel processors before the 5th
  generation (2015) don't have it: those PCs need a graphics card.
- **Disk:** during the setup about 3 GB free for the base game, 10 GB with Xtreme Legends. Once installed it takes about
  2.5 GB, or 3 to 4 GB with Xtreme Legends.

### For the best performance
- Battles with big crowds lean on one processor core more than on the number of cores, so a faster processor helps most.
- High Refresh Rate, render scaling above 100% and the higher shadow settings are work for the graphics card. If the
  game slows down, lower those first (F1, or PC Options in the game).
- The log in the `logs` folder beside `DW3.exe` starts with your PC's processor, memory and graphics card: please send
  it along when you report a problem.

## Source code

- `dw3`: the game's code (C++) and its configs. `dw3\sdk` is [Xbox XBE Recomp](https://github.com/TGP482/XboxXBERecomp)
  (MIT) with this port's changes.
- `tools`: the setup and the scripts that convert the Xtreme Legends content from your disc.

To build it you need Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and
**C++ CMake tools for Windows**, and [Git](https://git-scm.com/download/win).

1. Install the port from its [latest release](https://github.com/XthemastaX/DW3-XBE-Recomp/releases/latest), with both
   your discs.
2. Copy the `assets` folder of that installation to `dw3\assets`. The code is built from its `default.xbe`.
3. Run `dw3\build.bat`. `DW3.exe`, `DW3.dll` and the `compiler` folder are written to `dw3\out\build\release`.
4. To play your build, copy those three over the ones in the installation.

Forks are welcome. Please don't put game files or anything made from them into a fork, and keep the licence texts.

## Licence

The port's own code is under the [MIT licence](LICENSE). The parts by others keep their own licences, listed in
[THIRD_PARTY.txt](THIRD_PARTY.txt). None of this covers the game itself: Dynasty Warriors 3 and Xtreme Legends belong to
Koei Tecmo.

## Credits

- Concept and direction: XthemastaX. Built with Claude (Anthropic).
- **Michael** for his DW3 and XL PS2 codes, ported here with his permission.
- **Gate Captain** for More Free Mode Battles and the 16:9 menu layout, ported here with his permission, and for the
  [PS2 save converter](https://github.com/GateCaptainDW4/dw3-recomp-save-converter), a separate tool that brings your
  Xtreme Legends progress from the PS2 to this port.
- **Duwang** for the full-height menus, without the black bar at the bottom, added here with their permission.
- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay, [Lua](https://www.lua.org) for the code mods and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
- The setup's Python packages: [NumPy](https://numpy.org), [SciPy](https://scipy.org), [Pillow](https://python-pillow.org), [OpenCV](https://opencv.org) (with FFmpeg) and [Capstone](https://www.capstone-engine.org).
