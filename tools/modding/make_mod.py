r"""Checks a data mod folder and packs it into a .zip to share (MODDING.md).

    python\python.exe tools\modding\make_mod.py <mod folder>          e.g. mods\my_mod

Checks: mod.toml (name, author, version, description; requires_xl and priority if given), linkdata\ holds only
<number>.bin files (0-2005), media\ paths name files the game has (warned, not refused: a mod may add a new music
file the code asks for), and nothing else is in the folder but textures\ and readme files. The zip holds the folder
itself, so players extract it into mods\."""
import os
import sys
import tomllib
import zipfile

FILES = 2006
ALLOWED_TOP = {'mod.toml', 'linkdata', 'media', 'textures'}


def main(argv):
    if len(argv) != 1:
        print(__doc__)
        return 2
    mod = os.path.normpath(argv[0])
    name = os.path.basename(mod)
    problems, warnings = [], []
    try:
        t = tomllib.load(open(os.path.join(mod, 'mod.toml'), 'rb'))
    except FileNotFoundError:
        print(f'{mod}: no mod.toml')
        return 1
    except tomllib.TOMLDecodeError as e:
        print(f'{mod}\\mod.toml: {e}')
        return 1
    for k in ('name', 'author', 'version', 'description'):
        if not isinstance(t.get(k), str) or not t[k].strip():
            problems.append(f'mod.toml: "{k}" missing (a text value)')
    if 'requires_xl' in t and not isinstance(t['requires_xl'], bool):
        problems.append('mod.toml: requires_xl must be true or false')
    if 'priority' in t and not isinstance(t['priority'], int):
        problems.append('mod.toml: priority must be a whole number')
    for f in os.listdir(mod):
        if f not in ALLOWED_TOP and not f.lower().startswith(('readme', 'license', 'credits', 'changelog')):
            warnings.append(f'{f}: not used by the game (only mod.toml, linkdata\\, media\\, textures\\ and readme '
                            'files are)')
    ld = os.path.join(mod, 'linkdata')
    if os.path.isdir(ld):
        for f in os.listdir(ld):
            stem, ext = os.path.splitext(f)
            if ext.lower() != '.bin' or not stem.isdigit() or not 0 <= int(stem) < FILES:
                problems.append(f'linkdata\\{f}: must be <file number>.bin, 0-{FILES - 1}')
    game_media = os.path.join(os.getcwd(), 'assets', 'media')
    md = os.path.join(mod, 'media')
    if os.path.isdir(md) and os.path.isdir(game_media):
        for d, _, fs in os.walk(md):
            for f in fs:
                rel = os.path.relpath(os.path.join(d, f), md)
                if not os.path.exists(os.path.join(game_media, rel)):
                    warnings.append(f'media\\{rel}: the game has no such file (it is only used if something opens it)')
    for w in warnings:
        print('note:', w)
    if problems:
        for p in problems:
            print('problem:', p)
        print('Not packed: fix the problems above.')
        return 1
    z = mod.rstrip('\\/') + '.zip'
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as out:
        for d, _, fs in os.walk(mod):
            for f in fs:
                p = os.path.join(d, f)
                out.write(p, os.path.join(name, os.path.relpath(p, mod)))
    print(f'{z}: {t["name"]} {t["version"]} by {t["author"]} ({os.path.getsize(z) // 1024} KB)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
