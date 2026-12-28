# Dynasty Warriors 3 PC port: making mods

A data mod is a folder in `mods\` beside `DW3.exe`. Players switch mods on and off in the game: **F2 > Data mods**.
A change takes effect the next time the game starts.

```
mods\
  my_mod\
    mod.toml            what the mod is (required)
    media\...           files in place of the game's own media files
    linkdata\1258.bin   files in place of linkdataUS.bns archive files, by number
    textures\...        texture replacements
    readme.txt          anything for players (optional)
```

Mods carry only what you made or changed. Never put the game's own files in a mod you share. Every player has their
own copy of the game.

## mod.toml

```toml
name = "Louder Lu Bu"
author = "Your name"
version = "1.0"
description = "Lu Bu's battle music plays at Hu Lao Gate."
requires_xl = false   # true: the mod only loads when Xtreme Legends is installed
priority = 0          # optional: when two mods replace the same file, the higher number wins
```

When two mods have the same priority, the folder name decides: A wins over B. Players see the name, version, author
and description in the F2 list.

## media\: movies, music, sounds, voices

Any file the game opens from its `media` folder can be replaced: put a file with the same path under your mod's
`media\` folder. Look in `assets\media` for the names.

| Kind | Example | Format |
|---|---|---|
| Music | `media\sounds\bg03.wav` (the title music) | the game's own format: Xbox ADPCM WAV, stereo |
| Movies | `media\movie\OPENING.XMV` | Xbox XMV (WMV2 video) |
| Sound and voice banks | `media\sounds\*.xwb`, `*.bns` | the game's banks |

Converting audio and video into the Xbox formats needs tools; the port's own are in `tools\xmv` (movies) and
`tools\xl\port_music.py` (music). With Xtreme Legends on, a mod's file still wins over XL's version of the same file.

## linkdata\: models, textures, menus, stage data

Most of the game is inside `assets\media\linkdataUS.bns`, an archive of 2006 numbered files. To change one:

1. Copy it out of your own game. In the game folder, run:
   `python\python.exe tools\modding\extract.py 1258` (gives `extracted\1258.bin`; `--list` shows every file's size).
2. Edit it. Any size is fine: the game reads your file from past the archive's end.
3. Put it in your mod as `linkdata\1258.bin`.

Knowing what is in which file is the hard part. The port's tools in `tools\xl` name many of them (menus, models,
stage files), and `tools\xl\arch.py` reads the archive.

A mod's file always wins, also over Xtreme Legends' version of the same file. Replacing a file XL changes means
your mod replaces XL's change too: for example, file 1258 holds the title screen and main menu, so a mod that
replaces it brings its own title screen even with XL content on. Start from XL's version if you want to keep XL's
look (with XL content on, `tools\xl\arch.py` and the XL tools show where XL's files come from).

## textures\: texture replacements

These work exactly like `textures\replacement` (a texture pack):
1. Turn on F1 > Dump the game's textures and play. The game saves its textures into `textures\dumps`.
2. Edit the ones you want, at any resolution, keeping the file name (the hash in it).
3. Put them in your mod's `textures\` folder, in any subfolders.

A mod's textures load whenever the mod is on, even with "Use replacement textures" off. A player's own
`textures\replacement` pack wins where both replace the same texture.

## Sharing

`python\python.exe tools\modding\make_mod.py mods\my_mod` checks the folder and makes `mods\my_mod.zip`. Players
extract it into their `mods\` folder.

## Not yet

- Programs of your own (DLLs) can't be loaded. Mods that change how the game plays are Lua scripts and opcode changes: see CODE_MODS.md.
- Saves and settings can't be changed by a mod.
