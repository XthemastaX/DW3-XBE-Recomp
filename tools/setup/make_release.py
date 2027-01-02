r"""The release folder: what a player extracts and runs Setup.bat in. No game data: the setup makes it from the
player's discs.

    py -3 make_release.py <out folder> [--zip --version <1.1.0>] [--build <folder>]

--zip: the zip beside the out folder, named for what it is: DW3_PC_Port-v1.1.0-Windows-x64.zip (--version: the release's tag).
The README's download step names the zip: change it with the release.

--build: the game (DW3.exe, compiler, OPTIONS.md, MODDING.md, CODE_MODS.md) from another folder than dw3\out\build\release, such as
a tested install: repackages an accepted build while the working tree has unfinished work in it.

  DW3.exe, compiler\ (no work folder), the Visual C++ runtime DLLs   from dw3\out\build\release (build it first)
  README.md, OPTIONS.md, MODDING.md, CODE_MODS.md, THIRD_PARTY.txt, SETUP.txt, Setup.bat
  recomplauncher.json          the discs, settings and saves, for game launchers; its setup step is tools\setup\launcher_setup.py
  python\                     make_python_bundle.py (this machine's Python and the packages the tools use)
  tools\setup, tools\xl (+ models, runnan), tools\xmv, tools\music, tools\icons   the setup and the XL tools (.py only)
  + tools\voices fix_slots.py, xbox_adpcm.py (port_korean.py), tools\xl\fonts (the Korean label font, SIL OFL)
  assets\                    empty: the setup extracts the Xbox disc into it
Refuses to package a file that names this machine's user (a development path left in a tool)."""
import getpass
import os
import re
import shutil
import subprocess
import sys
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
DW3 = os.path.join(ROOT, 'dw3')
BUILD = os.path.join(DW3, 'out', 'build', 'release')
TOOLS = os.path.join(ROOT, 'tools')

# tools folders shipped (.py files only), and single files
TOOL_DIRS = ['setup', 'xl', os.path.join('xl', 'models'), 'xmv', 'modding', 'music']
TOOL_FILES = [os.path.join('icons', 'make_ps_icons.py'), os.path.join('setup', 'fingerprints.json'),
              # port_korean.py (the Korean XL disc) imports these two from tools\voices (its clips are not shipped)
              os.path.join('voices', 'fix_slots.py'), os.path.join('voices', 'xbox_adpcm.py'),
              # port_japanese_xl.py's Hangul labels (SIL OFL: shipped with its licence)
              os.path.join('xl', 'fonts', 'NanumMyeongjo-ExtraBold.ttf'), os.path.join('xl', 'fonts', 'OFL.txt')]
RUNNAN = [os.path.join(ROOT, 'imports', 'runnan_test6', f) for f in ('apply_ru_nan_test.py', 'make_payload.py')]
VC_RUNTIME = ['msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll']

SETUP_TXT = r"""Dynasty Warriors 3 PC port
==========================

You need your own discs, as disc images (.iso). Exactly these releases:

  - Dynasty Warriors 3 (USA) for the original Xbox                  (required)
  - Dynasty Warriors 3: Xtreme Legends (USA) for the PS2, SLUS-20617  (optional: the XL content)
    A plain XL disc works, and so does an image that also has the base game on it.

Optional, for languages (the setup window has a row for each; skip them for English only):
  - Shin Sangoku Musou 2 Moushouden (Japan) for the PS2, SLPM-65170    with the XL disc: XL's text in Japanese
  - Jin Samguk Mussang 2 Maengjangjeon (Korea) for the PS2, SLPM-67550    the Korean language pack

Other releases of the two required discs (European / PAL, Japanese, modded or translated images) are refused: the
port is made from the USA releases and nothing else would work. The setup tells you what it found.

1. Extract this whole zip into a new folder of its own (right-click it, Extract All...). Any drive and any folder
   name works, for example D:\Games\DW3. It needs about 10 GB free during the setup. Good to know:
     - the game is installed into the folder Setup.bat is in; your disc images can be anywhere;
     - use only English letters and numbers in the folder's path, and keep it short;
     - not inside Program Files or OneDrive;
     - you can move or rename the whole folder later, also after the setup.
2. Double-click Setup.bat and pick your Xbox image, then your XL image (or Cancel for the base game only), and any
   of the optional discs.
   The base game takes a minute; with XL it takes about 10 minutes (it converts XL's stages, voices and movies).
   If it stops, fix what it says and run it again: it continues where it stopped.
3. Start DW3.exe. The first start builds the game code (a few minutes; a window shows the progress), then the game
   runs. After that it starts straight away.

Options: F1 (settings) and F2 (mods). OPTIONS.md lists them all.
Languages and voices: Options > Settings > LANGUAGE switches the text, VOCALS the voices, each on its own. Language
packs (German, French, Japanese, Korean, Chinese) and voice packs are separate add-on downloads: extract one into
this folder and it appears on those rows.
Saves: hdd\E\UDATA. Logs for bug reports: logs\ and setup.log.
Adding XL later: run Setup.bat again with both images.
"""


def add_licences(path, sdk):
    """the recompiler and runtime's own licence, Zydis' (in xbe_recomp.exe) and Lua's (in DW3.exe, the code mods) after the
    SDK's THIRD_PARTY.txt: all are MIT, whose notice goes with every copy"""
    z = os.path.join(DW3, 'out', 'build', 'release', '_deps', 'zydis-src')
    text = open(path, encoding='utf-8').read().rstrip()
    for name, f in (('Xbox XBE Recomp (https://github.com/TGP482/XboxXBERecomp), the recompiler and runtime, changed for this '
                     'port', os.path.join(sdk, 'LICENSE')),
                    ('Zydis v4.1.1 (https://github.com/zyantific/zydis)', os.path.join(z, 'LICENSE')),
                    ('Zycore (https://github.com/zyantific/zycore-c)', os.path.join(z, 'dependencies', 'zycore', 'LICENSE'))):
        text += f'\n\n\n{name}\n\n' + open(f, encoding='utf-8').read().strip()
    lua = os.path.join(DW3, 'third_party', 'lua', 'lua.h')   # its notice is the comment at the end
    if os.path.exists(lua):
        notice = open(lua, encoding='utf-8').read()
        notice = notice[notice.index('* Copyright (C)'):notice.rindex('*****/')]
        lines = [l.lstrip('*').strip() for l in notice.splitlines()]
        text += '\n\n\nLua 5.4.8 (https://www.lua.org)\n\n' + '\n'.join(lines).strip()
    open(path, 'w', encoding='utf-8').write(text + '\n')


def without_comments(path):
    """a hook list without its comments. The list itself stays the same"""
    text = open(path, encoding='utf-8').read()
    lines = []
    for line in text.splitlines():
        quote = ''
        for i, c in enumerate(line):
            if quote:
                quote = '' if c == quote else quote
            elif c in '"\'':
                quote = c
            elif c == '#':
                line = line[:i]
                break
        if line.strip():
            lines.append(line.rstrip())
    short = '\n'.join(lines) + '\n'
    if tomllib.loads(short) != tomllib.loads(text):
        sys.exit(f'{path}: not the same without its comments')
    open(path, 'w', encoding='utf-8', newline='\n').write(short)


def copy_py(src, dst):
    os.makedirs(dst, exist_ok=True)
    for f in os.listdir(src):
        if f.endswith('.py'):
            shutil.copy2(os.path.join(src, f), dst)


def main(out, make_zip=False, build=None, version=None):
    if make_zip and not re.fullmatch(r'v?\d+(\.\d+)+', version or ''):
        sys.exit('--zip needs the release\'s version for the zip\'s name, such as --version 1.1.0')
    BUILD = build or globals()['BUILD']
    if not os.path.exists(os.path.join(BUILD, 'DW3.exe')):
        sys.exit('build dw3 first (out\\build\\release\\DW3.exe)')
    if build and os.path.abspath(build).lower().startswith(os.path.abspath(out).lower()):
        sys.exit('--build is inside the out folder, which is made anew')
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(os.path.join(out, 'assets'))
    shutil.copy2(os.path.join(BUILD, 'DW3.exe'), out)
    shutil.copytree(os.path.join(BUILD, 'compiler'), os.path.join(out, 'compiler'),
                    ignore=shutil.ignore_patterns('work', '*.pdb', 'DW3.config', 'accepted_xbe.txt',
                                                  'dw3_sign.toml'))   # (not for building the game)
    for f in ('game.toml', 'game_base.toml'):
        without_comments(os.path.join(out, 'compiler', 'config', f))
    # the runtime DLLs beside the exe and beside xbe_recomp.exe (Windows looks beside the exe it starts)
    vc = next((d for d in (BUILD, os.path.join(ROOT, 'basetest')) if os.path.exists(os.path.join(d, VC_RUNTIME[0]))),
              None)
    if not vc:
        sys.exit('the Visual C++ runtime DLLs: run dw3\\release.bat once, or copy them beside the build')
    for f in VC_RUNTIME:
        shutil.copy2(os.path.join(vc, f), out)
    for f in VC_RUNTIME[:2]:
        shutil.copy2(os.path.join(vc, f), os.path.join(out, 'compiler'))
    for f in ('README.md', 'OPTIONS.md', 'MODDING.md'):
        # an older build keeps its own lists of options and mods
        src = os.path.join(build, f) if build and f != 'README.md' else os.path.join(DW3, f)
        shutil.copy2(src, out)
    guide = os.path.join(build or DW3, 'CODE_MODS.md')   # a build from before the code mods has none
    if os.path.exists(guide):
        shutil.copy2(guide, out)
    sdk = open(os.path.join(BUILD, 'sdk_dir.txt')).read().strip() if os.path.exists(os.path.join(BUILD, 'sdk_dir.txt')) else ''
    if sdk and os.path.exists(os.path.join(sdk, 'THIRD_PARTY.txt')):
        shutil.copy2(os.path.join(sdk, 'THIRD_PARTY.txt'), out)
        add_licences(os.path.join(out, 'THIRD_PARTY.txt'), sdk)
    elif build:
        shutil.copy2(os.path.join(build, 'THIRD_PARTY.txt'), out)
    open(os.path.join(out, 'SETUP.txt'), 'w', newline='\r\n').write(SETUP_TXT)
    shutil.copy2(os.path.join(HERE, 'Setup.bat'), out)
    shutil.copy2(os.path.join(HERE, 'recomplauncher.json'), out)   # at the zip's root
    for d in TOOL_DIRS:
        copy_py(os.path.join(TOOLS, d), os.path.join(out, 'tools', d))
    os.remove(os.path.join(out, 'tools', 'setup', 'make_release.py'))   # players don't need this script
    importer = os.path.join(out, 'tools', 'music', 'music_importer.py')   # the importer add-on's window (its own pack)
    if os.path.exists(importer):
        os.remove(importer)
    for f in TOOL_FILES:
        os.makedirs(os.path.dirname(os.path.join(out, 'tools', f)), exist_ok=True)
        shutil.copy2(os.path.join(TOOLS, f), os.path.join(out, 'tools', f))
    os.makedirs(os.path.join(out, 'tools', 'xl', 'runnan'))
    for f in RUNNAN:
        shutil.copy2(f, os.path.join(out, 'tools', 'xl', 'runnan'))
    subprocess.run([sys.executable, os.path.join(HERE, 'make_python_bundle.py'), os.path.join(out, 'python')], check=True)
    # no development path naming this machine's user (the user's folder: \Users\<name>; a public handle in the
    # credits that happens to contain the name is fine)
    user = getpass.getuser().lower()
    paths = ['users\\' + user, 'users/' + user, 'users\\\\' + user]
    # nor this machine's project folder: a tool that looked there worked here and nowhere else (Gate Captain, 20 Dec)
    root = ROOT.lower()
    paths += [root, root.replace('\\', '/'), root.replace('\\', '\\\\')]
    bad = []
    for d, _, fs in os.walk(out):
        if os.path.join(out, 'python') in d:
            continue
        for f in fs:
            p = os.path.join(d, f)
            if f.endswith(('.py', '.txt', '.md', '.bat', '.json', '.toml')):
                text = open(p, encoding='utf-8', errors='replace').read().lower()
                if any(k in text for k in paths):
                    bad.append(os.path.relpath(p, out))
    if bad:
        sys.exit('these name a development path (the user "%s" or the project folder): %s' % (user, ', '.join(bad)))
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(out) for f in fs)
    print(f'{out}: {size / 2 ** 20:.0f} MB')
    if make_zip:
        z = os.path.join(os.path.dirname(os.path.abspath(out)), f'DW3_PC_Port-v{version.lstrip("v")}-Windows-x64.zip')
        if os.path.exists(z):
            os.remove(z)
        import zipfile   # Python's own: no 7-Zip needed; the folder's contents at the zip's root
        with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED, compresslevel=7) as zf:
            for d, _, fs in os.walk(out):
                for f in fs:
                    p = os.path.join(d, f)
                    zf.write(p, os.path.relpath(p, out))
        print(f'{z}: {os.path.getsize(z) / 2 ** 20:.0f} MB')


if __name__ == '__main__':
    main(sys.argv[1], '--zip' in sys.argv,
         sys.argv[sys.argv.index('--build') + 1] if '--build' in sys.argv else None,
         sys.argv[sys.argv.index('--version') + 1] if '--version' in sys.argv else None)
