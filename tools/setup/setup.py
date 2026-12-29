r"""The DW3 PC port's setup: makes a game folder playable from the player's own discs.

    py -3 setup.py <game folder> <Xbox image or folder> [<XL image or folder>] [--jp <Japanese XL image or folder>]
                   [--kr <Korean XL image or folder>] [--dw4 <DW4 Xbox image or folder>] [--no-movies] [--keep-work]

<game folder> is the folder with DW3.exe (the release zip, extracted): any drive, any name (folder_problem below says what
can't work). The discs must be the USA releases (discs.py:
Dynasty Warriors 3 (USA) for Xbox; Dynasty Warriors 3: Xtreme Legends (USA), SLUS-20617, for PS2, plain or a merged
image that also has PS2 DW3's files).

Xbox disc alone (the base game):
  - the disc's files into <game>\assets (the stock default.xbe stays as it is: the game compiles its code from it);
  - QUIT GAME's base-game pictures into <game>\data (make_quit.py --base);
  - compiler\config\DW3.config -> game_base.toml (the port without XL's hooks).
With the XL disc too, also (the order the XL tools need, notes in tools\xl):
  - XL's files from the PS2 image into <work>\xldisc;
  - XL's table patches into assets\default.xbe (items_xbe.py, weapons_xbe.py, and the room for 48
    people, more_units_xbe.py; checked: SHA-1 495c87de...);
  - a work copy of the game (<work>\xl) given XL's stages: the Ru Nan install (its inputs made from the disc), then
    port_musou_battles.py;
  - the overlay <game>\xl\runan (build_overlay.py) and every XL feature's files (make_*.py), the celebrations, the
    movies (port_gallery_movies.py; --no-movies leaves them out: hours of conversion) and Japanese voices last;
  - PlayStation button icons into <game>\icons\playstation;
  - compiler\config\DW3.config -> game.toml, and xl\runan\setup.json (what was built, for the game to check).
Optional, with the XL disc: the Japanese XL disc (Shin Sangoku Musou 2 Moushouden, Japan, SLPM-65170; discs.py
check_jp_xl), read in place: XL's text in Japanese for Subtitles: Japanese (tools\xl\port_japanese_text.py, after the
Japanese voices). Without it XL's content keeps its English text there, as before.
Optional: the Korean XL disc (Jin Samguk Mussang 2 Maengjangjeon, Korea, SLPM-67550; discs.py check_kr_xl), read in
place: the Korean language pack into <game>\lang\korean (tools\xl\port_korean.py; the same folder as the add-on pack:
F1 > Language > Korean). With the XL disc too it has XL's text and voices; without, the base game's. A pack already
there stays when no Korean disc is given.
Optional: the Dynasty Warriors 4 Xbox disc (any region; its folder or .iso), read in place: DW4's music into
<game>\music\dw4 for the Mods screen's Battle music (tools\music\import_dw4_music.py).
Each step is remembered in <work>\steps.txt; running again continues after the last finished one. The work folder
(<game>\setup_work, about 5 GB at most) goes at the end unless --keep-work."""
import ast
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
XL = os.path.join(TOOLS, 'xl')
MODELS = os.path.join(XL, 'models')
# the Ru Nan install (and its make_payload.py): tools\xl\runnan in the release, imports\runnan_test6 in development
RUNAN_INSTALLER = next((p for p in (os.path.join(XL, 'runnan', 'apply_ru_nan_test.py'),
                                    os.path.join(TOOLS, '..', 'imports', 'runnan_test6', 'apply_ru_nan_test.py'))
                        if os.path.exists(p)), os.path.join(XL, 'runnan', 'apply_ru_nan_test.py'))
sys.path.insert(0, HERE)
import discs  # noqa: E402
MUSIC = os.path.join(TOOLS, 'music')

# a release that was not extracted whole misses one of these
RELEASE_FILES = ('DW3.exe', os.path.join('compiler', 'xbe_recomp.exe'), os.path.join('compiler', 'clang.exe'),
                 os.path.join('compiler', 'lld-link.exe'), os.path.join('compiler', 'DW3.lib'))
MAX_FOLDER = 120            # the longest game folder: the files below it need the rest of Windows' 260 characters
NEED_GB = {False: 3, True: 10}   # free space: the base game, with XL (its work folder included)


def folder_problem(game):
    """why the game can't be set up in this folder (what to do about it included), or None. Any drive and any folder
    name is fine otherwise: nothing depends on where the folder is (Gate Captain, 20 Dec)"""
    game = os.path.abspath(game)
    better = 'a short, plain one such as D:\\Games\\DW3 (any drive works)'
    missing = [f for f in RELEASE_FILES if not os.path.exists(os.path.join(game, f))]
    if missing:
        return (f'This folder is not the whole release: {missing[0]} is missing.\n\nExtract the whole zip into a '
                'folder (right-click it, Extract All...) and run Setup.bat in that folder, not inside the zip.')
    if not game.isascii():
        return (f'The folder\'s path has letters the game\'s code builder may not be able to read:\n{game}\n\nMove the whole '
                f'folder to one with only English letters and numbers in its path, {better}, and run Setup.bat there.')
    if len(game) > MAX_FOLDER:
        return (f'The folder\'s path is too long for Windows ({len(game)} characters, {MAX_FOLDER} at most):\n{game}'
                f'\n\nMove the whole folder to {better} and run Setup.bat there.')
    probe = os.path.join(game, 'setup_write_test.tmp')
    try:
        with open(probe, 'w') as f:
            f.write('x')
        os.remove(probe)
    except OSError:
        return (f'Windows does not let the setup write into this folder:\n{game}\n\nMove the whole folder out of '
                f'protected places such as Program Files, to {better}, and run Setup.bat there.')
    return None


def folder_warning(game):
    """a folder that works but is a poor place, or None"""
    parts = [p.lower() for p in os.path.abspath(game).split(os.sep)]
    if any(p.startswith('onedrive') for p in parts):
        return ('This folder is inside OneDrive, which would upload several GB of game files and can lock them during '
                'the setup. A folder outside OneDrive is better.')
    if any(p in ('program files', 'program files (x86)') for p in parts):
        return ('This folder is inside Program Files, where Windows can stop the game from saving. A folder such as '
                'D:\\Games\\DW3 is better.')
    return None


def space_problem(game, xl):
    """too little free space for the setup, or None; what an earlier run already made counts"""
    have = sum(os.path.getsize(os.path.join(d, f)) for part in ('assets', 'xl', 'setup_work')
               for d, _, fs in os.walk(os.path.join(game, part)) for f in fs)
    need = NEED_GB[bool(xl)] * 2 ** 30 - have
    free = shutil.disk_usage(game).free
    if free < need:
        drive = os.path.splitdrive(os.path.abspath(game))[0] or 'this drive'
        return (f'Not enough free space on {drive} The setup needs about {need / 2 ** 30:.0f} GB more, '
                f'{free / 2 ** 30:.1f} GB is free.\n\nFree some space, or move the whole folder to another drive and '
                'run Setup.bat there.')
    return None


def memory_error(code, output):
    """whether a tool stopped because Windows had no memory left for it (its exit code, what it printed)"""
    output = '\n'.join(output.splitlines()[-25:])   # its end: a step that got through with fewer workers names them earlier
    return code & 0xFFFFFFFF in (0xC0000017, 0xC000012D) or any(s in output for s in (   # (STATUS_NO_MEMORY, _COMMITMENT_LIMIT)
        'MemoryError', 'WinError 1455', 'WinError 1450', 'WinError 14]', 'paging file is too small',
        'OpenBLAS error: Memory allocation'))


def memory_help(game):
    """what to do about it, in plain words"""
    drive = os.environ.get('SystemDrive', 'C:')
    try:
        free = f' ({shutil.disk_usage(drive + os.sep).free / 2 ** 30:.0f} GB is free now)'
    except OSError:
        free = ''
    return ('Windows ran out of memory during this step. Your discs and the files made so far are fine.\n\n'
            '1. Close other programs, browsers and games first, or restart the PC.\n'
            f'2. Make sure drive {drive} has at least 10 GB free{free}: Windows keeps its paging file there.\n'
            '3. Let Windows manage the paging file: Start > "View advanced system settings" > Performance: Settings > '
            'Advanced > Virtual memory: Change > tick "Automatically manage paging file size for all drives", then '
            'restart the PC.\n\n'
            f'Then run the setup again: it goes on from this step. Details: {os.path.join(game, "setup.log")}')


TRIES = 3   # of a step whose tool failed in a way another try can get past
MORE_TRIES = {'japanese': 10}   # it keeps each finished clip and movie: every try has less left to do


class ToolFailed(SystemExit):
    """a tool crashed or stopped with a Python error (not with words of its own, nor for want of memory)"""


DONE_FILE = 'setup_done.json'   # in the game folder while its setup is whole: what it was made from


def data_id():
    """a short name for what the setup's tools make: it changes when the code of one of them does (comments and layout
    don't count), so a new release knows whether an earlier setup's files are still the right ones"""
    files = [RUNAN_INSTALLER, os.path.join(os.path.dirname(RUNAN_INSTALLER), 'make_payload.py'),
             os.path.join(TOOLS, 'icons', 'make_ps_icons.py'), os.path.join(HERE, 'xbe_icon.py')]
    for d in (XL, MODELS, os.path.join(TOOLS, 'xmv')):
        files += [os.path.join(d, f) for f in os.listdir(d) if f.endswith('.py')]
    h = hashlib.sha1(f'{DATA_VERSION} {discs.XBOX_PATCHED_SHA1}'.encode())
    for name, f in sorted((os.path.basename(f), f) for f in files):
        with open(f, encoding='utf-8') as src:
            h.update(f'{name} {ast.dump(ast.parse(src.read()))}'.encode())
    return h.hexdigest()[:16]


DATA_VERSION = 1   # xl\runan's layout: the game refuses an older one (stale XL data crashed challenges, 2026-11-03)


class Setup:
    def __init__(self, game, xbox, xl_disc, movies=True, keep_work=False, on_say=None, on_step=None, jp_disc=None,
                 kr_disc=None, dw4_disc=None, on_line=None):
        """on_say(line): each message; on_step(index, count, label): a step starting (the setup window, setup_gui.py);
        on_line(line): each line a tool prints, as it does;
        jp_disc: the optional Japanese XL disc (XL's Japanese text; used with the XL disc only)"""
        self.on_say, self.on_step, self.on_line = on_say, on_step, on_line
        self.game = os.path.abspath(game)
        self.xbox_src, self.xl_src = xbox, xl_disc
        self.jp_src = jp_disc if xl_disc else None
        self.kr_src = kr_disc
        self.dw4_src = dw4_disc
        self.movies, self.keep_work = movies, keep_work
        self.assets = os.path.join(self.game, 'assets')
        self.work = os.path.join(self.game, 'setup_work')
        self.runan = os.path.join(self.game, 'xl', 'runan')
        self.xldisc = os.path.join(self.work, 'xldisc')
        os.makedirs(self.work, exist_ok=True)
        self.steps_file = os.path.join(self.work, 'steps.txt')
        self.done = set(open(self.steps_file).read().split()) if os.path.exists(self.steps_file) else set()
        self.log = open(os.path.join(self.game, 'setup.log'), 'a', encoding='utf-8')
        self.env = dict(os.environ, DW3_XL_DIR=self.xldisc, DW3_XBOX_DIR=self.assets, DW3_WORK=self.work,
                        DW3_RUNAN=self.runan, PYTHONIOENCODING='utf-8',
                        OPENBLAS_NUM_THREADS='1')   # numpy reserves 32 MB per processor thread otherwise (procpool.py)

    # ------------------------------------------------------------------------------------------------ plumbing ---
    def say(self, text):
        line = f'[{datetime.datetime.now():%H:%M:%S}] {text}'
        if sys.stdout:   # none under pythonw (the window)
            print(line, flush=True)
        self.log.write(line + '\n'); self.log.flush()
        if self.on_say:
            self.on_say(text)

    def step(self, name, fn):
        """runs fn once: a finished step is skipped on the next run"""
        if name in self.done:
            self.say(f'{name}: done before')
            return
        t = time.time()
        self.say(f'{name} ...')
        tries = MORE_TRIES.get(name, TRIES)
        for n in range(1, tries + 1):
            try:
                fn()
                break
            except ToolFailed as e:
                if n == tries:
                    raise
                why = str(e.code).strip().splitlines()
                self.say(f'  {name} failed, trying it again ({n + 1} of {tries}): {why[0]}')
        self.done.add(name)
        with open(self.steps_file, 'a') as f:
            f.write(name + '\n')
        self.say(f'{name}: done ({time.time() - t:.0f} s)')

    def py(self, script, *args, cwd=None):
        """a tool, with the folders it reads and writes set through arch.py's environment variables"""
        # -s -E: the release's own Python only, never a Python the player has installed (its packages, PYTHON* vars)
        exe = os.path.join(os.path.dirname(sys.executable), 'python.exe')   # pythonw.exe runs the window
        cmd = [exe if os.path.exists(exe) else sys.executable, '-u', '-s', '-E', '-X', 'utf8', script, *map(str, args)]
        self.log.write('  $ ' + ' '.join(cmd) + '\n'); self.log.flush()
        out = []
        with subprocess.Popen(cmd, cwd=cwd or os.path.dirname(script), env=self.env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, text=True, encoding='utf-8',
                              errors='replace', creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)) as r:
            for line in r.stdout:   # as it comes: a step can take minutes
                out.append(line)
                self.log.write(line); self.log.flush()   # (kept if the window is closed)
                if self.on_line:
                    self.on_line(line)
        self.log.flush()
        if r.returncode:
            self.log.write(f'  exit code {r.returncode & 0xFFFFFFFF:#x}\n'); self.log.flush()
            if memory_error(r.returncode, ''.join(out)):
                raise SystemExit(memory_help(self.game))
            tail = '\n'.join(''.join(out).strip().splitlines()[-15:])
            odd = r.returncode not in (1, 2) or any(s.startswith('Traceback (most recent') for s in out)
            raise (ToolFailed if odd else SystemExit)(
                             f'\n{os.path.basename(script)} failed (exit {r.returncode}):\n{tail}\n\n'
                             f'The whole output is in {os.path.join(self.game, "setup.log")}. Run the setup again '
                             'to retry from this step.')

    def xl_tool(self, name, *args):
        self.py(os.path.join(XL, name), *args)

    # ---------------------------------------------------------------------------------------------- base game ---
    def check(self):
        self.xbox_img, xbe = discs.check_xbox(self.xbox_src)
        self.say('Xbox disc: Dynasty Warriors 3 (USA) - OK')
        if self.xl_src:
            self.xl_img, self.has_dw3 = discs.check_ps2(self.xl_src)
            self.say('XL disc: Dynasty Warriors 3: Xtreme Legends (USA) - OK'
                     + (' (with PS2 DW3\'s files)' if self.has_dw3 else ''))
        if self.jp_src:
            discs.check_jp_xl(self.jp_src)
            self.say('Japanese XL disc: Shin Sangoku Musou 2 Moushouden (Japan) - OK')
        if self.kr_src:
            discs.check_kr_xl(self.kr_src)
            self.say('Korean XL disc: Jin Samguk Mussang 2 Maengjangjeon (Korea) - OK')
        if self.dw4_src:
            sys.path.insert(0, MUSIC)
            import import_dw4_music
            self.say(f'DW4 disc: Dynasty Warriors 4 (Xbox), {import_dw4_music.check(self.dw4_src)} music tracks - OK')

    def extract_xbox(self):
        os.makedirs(self.assets, exist_ok=True)
        last = [0]

        def progress(done, total, name):
            if time.time() - last[0] > 5:
                last[0] = time.time()
                self.say(f'  {100 * done // total}% ({name})')
        self.xbox_img.extract(self.assets, progress)
        # the stock xbe kept beside it: the XL step patches default.xbe, a later base-only setup puts this back
        shutil.copyfile(os.path.join(self.assets, 'default.xbe'), os.path.join(self.assets, 'default.xbe.stock'))

    def base_pictures(self):
        self.xl_tool('make_quit.py', '--base', os.path.join(self.game, 'data'))

    def icon(self):
        # the window icon: the game's own save icon from the player's xbe (xbe_icon.py); an icon already there (the
        # Lu Bu add-on, the player's own) stays
        ico = os.path.join(self.game, 'DW3.ico')
        if os.path.exists(ico):
            self.say('  DW3.ico already there: kept')
            return
        self.py(os.path.join(HERE, 'xbe_icon.py'), os.path.join(self.assets, 'default.xbe.stock'), ico)

    def configure(self, xl):
        cfg = os.path.join(self.game, 'compiler', 'config')
        os.makedirs(cfg, exist_ok=True)
        with open(os.path.join(cfg, 'DW3.config'), 'w') as f:
            f.write(('game.toml' if xl else 'game_base.toml') + '\n')
        with open(os.path.join(cfg, 'accepted_xbe.txt'), 'w') as f:
            f.write('# Dynasty Warriors 3 (USA), Xbox: default.xbe without Xtreme Legends installed\n'
                    f'{discs.XBOX_SHA1}\n')
        self.say(f'game code: {"with XL (game.toml)" if xl else "base game (game_base.toml)"}; the game builds it '
                 'on its first start')

    # ---------------------------------------------------------------------------------------------------- XL ---
    def extract_xl(self):
        names = list(discs.fingerprints()['xl'])
        if self.has_dw3:   # PS2 DW3's two files: the converters' self-checks and two Options icons use them
            names += list(discs.fingerprints()['dw3'])
        last = [0]

        def progress(done, total, name):
            if time.time() - last[0] > 5:
                last[0] = time.time()
                self.say(f'  {100 * done // total}% ({name})')
        self.xl_img.extract(self.xldisc, names, progress)
        self.say('  checking the XL files against the USA disc\'s ...')
        img = discs.Ps2Image(self.xldisc)
        for f, (size, md5) in discs.fingerprints()['xl'].items():
            if img.md5(f) != md5:
                raise SystemExit(f'{f} differs from the USA disc\'s: the XL image is modded or damaged.')

    def patch_xbe(self):
        x = os.path.join(self.assets, 'default.xbe')
        shutil.copyfile(os.path.join(self.assets, 'default.xbe.stock'), x)
        self.xl_tool('items_xbe.py', x)
        self.xl_tool('weapons_xbe.py', x)
        self.xl_tool('more_units_xbe.py', x)
        sha = hashlib.sha1(open(x, 'rb').read()).hexdigest()
        if sha != discs.XBOX_PATCHED_SHA1:
            raise SystemExit(f'default.xbe after XL\'s table patches has SHA-1 {sha}, expected '
                             f'{discs.XBOX_PATCHED_SHA1}: the patch tools and this build differ.')
        self.say('  default.xbe: XL\'s item and weapon tables in (SHA-1 matches this build)')

    def work_copy(self):
        dst = os.path.join(self.work, 'xl')
        if os.path.exists(dst):
            shutil.rmtree(dst)
        shutil.copytree(self.assets, dst, ignore=shutil.ignore_patterns('*.iso', 'default.xbe.stock'))

    def ru_nan_inputs(self):
        rn = os.path.join(self.work, 'runnan')
        os.makedirs(rn, exist_ok=True)
        self.py(os.path.join(os.path.dirname(RUNAN_INSTALLER), 'make_payload.py'),
                os.path.join(self.xldisc, 'LINKDAT2.BNS'), rn, os.path.join(self.xldisc, 'SLUS_206.17'))
        self.xl_tool('make_intro.py', os.path.join(rn, 'rn_intro.bin'), os.path.join(rn, 'rn_intro.json'))
        self.xl_tool('make_pictures.py', os.path.join(rn, 'rn_pictures.bin'), os.path.join(rn, 'rn_pictures.json'))
        self.xl_tool('make_select.py', os.path.join(rn, 'rn_select.bin'), os.path.join(rn, 'rn_select.json'))
        self.xl_tool('make_ru_nan_extras.py', rn)
        self.py(os.path.join(TOOLS, 'xmv', 'pss2xmv.py'), os.path.join(self.xldisc, 'MOVIE4', 'M00_00.PSS'),
                os.path.join(rn, 'movie_m00_00.xmv'))
        shutil.copyfile(RUNAN_INSTALLER, os.path.join(rn, 'apply_ru_nan_test.py'))

    def ru_nan(self):
        self.py(os.path.join(self.work, 'runnan', 'apply_ru_nan_test.py'), os.path.join(self.work, 'xl'))

    def stages(self):
        os.makedirs(self.runan, exist_ok=True)
        self.xl_tool('port_musou_battles.py', os.path.join(self.work, 'xl'))

    def overlay(self):
        self.xl_tool('build_overlay.py', self.assets, os.path.join(self.work, 'xl'), self.runan)

    def features(self):
        r = self.runan
        for name, args in [
                ('make_5th_unlocks.py', []), ('make_bios.py', []), ('make_soldier_tex.py', []),
                ('make_costume_tex.py', []), ('make_tactics_art.py', []), ('make_tactics_gameover.py', []),
                ('make_element_icons.py', [os.path.join(r, 'element_icons.bin')]),
                ('make_menu.py', [os.path.join(r, 'menu_xtreme.tm2'), 22]),
                ('make_menu.py', [os.path.join(r, 'menu_bodyguard.tm2'), 23]),
                ('make_select_label.py', [os.path.join(r, 'select_label.tm2')]),
                ('make_gauge_lightning.py', [os.path.join(r, 'gauge_lightning.tm2')]),
                ('make_bodyguards.py', []), ('make_bg_equip.py', []), ('make_getitem_bg.py', []),
                ('make_database.py', []), ('make_quit.py', [r]), ('make_options.py', []), ('make_lang_words.py', [r]), ('make_lang_labels.py', [r]),
                ('make_pc_options.py', [r]),
                ('make_save_list.py', []),
                ('make_difficulty.py', []), ('make_merged_free.py', []), ('make_notices.py', []),
                ('make_endings.py', [])]:
            self.say(f'  {name} {" ".join(os.path.basename(str(a)) for a in args)}')
            self.xl_tool(name, *args)
        self.say('  models: 5th weapons, the Tactics costumes')
        self.py(os.path.join(MODELS, 'wconvert.py'), 'build', r)
        for model, tex, ref, name in ((2129, 2127, 218, 'ryofu_tactics'), (2130, 2128, 220, 'shoukou_tactics')):
            self.py(os.path.join(MODELS, 'xkmd_convert.py'), model, tex, os.path.join(r, name + '.xkm'), '--ref', ref)
            self.py(os.path.join(MODELS, 'make_ini.py'), model, os.path.join(r, name + '.ini'))

    def celebrations(self):
        self.xl_tool('make_fireworks.py', 'build')
        self.py(os.path.join(MODELS, 'tmd2_convert.py'), 'build')
        self.xl_tool('make_celebrations.py', self.runan)

    def gallery_movies(self):
        self.xl_tool('port_gallery_movies.py', os.path.join(self.runan, 'movie'))

    def japanese(self):
        args = [self.assets, os.path.join(self.work, 'xl'), self.runan]
        self.xl_tool('port_japanese.py', *args, *([] if self.movies else ['--no-movies']))

    # XL's Japanese text, made from the Japanese XL disc (read in place) for this overlay; without the disc its files go
    JP_TEXT_FILES = ('text_jp.ovl', 'text_jp_xbe.ovl', 'text_jp.txt', 'kanji_jp.tm2', 'kanji_jp.bin', 'notices_jp.bin',
                     'conditions_jp.bin',
                     'msg_map8_side2_jp.bin', os.path.join('movie', 'opening_jp.xmv'))

    def japanese_text(self):
        self.xl_tool('port_japanese_text.py', self.jp_src, self.assets, self.runan)

    def no_japanese_text(self):
        gone = [f for f in self.JP_TEXT_FILES if os.path.exists(os.path.join(self.runan, f))]
        for f in gone:
            os.remove(os.path.join(self.runan, f))
        if os.path.isdir(os.path.join(self.runan, 'jp')):   # (XL's menus in Japanese: tools\xl\port_japanese_xl.py)
            shutil.rmtree(os.path.join(self.runan, 'jp'))
            gone.append('jp')
        if gone:
            self.say('  removed XL\'s Japanese text of an earlier setup (no Japanese XL disc this time)')

    def korean(self):
        args = [self.kr_src, os.path.join(self.game, 'lang', 'korean'), self.assets]
        if self.xl_src:
            args.append(self.runan)
        self.xl_tool('port_korean.py', *args)

    def dw4_music(self):
        self.py(os.path.join(MUSIC, 'import_dw4_music.py'), self.dw4_src, self.game)

    def ps_icons(self):
        self.py(os.path.join(TOOLS, 'icons', 'make_ps_icons.py'), os.path.join(self.game, 'icons', 'playstation'))

    def stamp(self):
        with open(os.path.join(self.runan, 'setup.json'), 'w') as f:
            json.dump({'data_version': DATA_VERSION, 'built': datetime.datetime.now().isoformat(timespec='seconds'),
                       'xbe_sha1': discs.XBOX_PATCHED_SHA1, 'movies': self.movies,
                       'ps2_dw3_files': bool(self.has_dw3), 'japanese_text': bool(self.jp_src)}, f, indent=1)

    # -------------------------------------------------------------------------------------------------- run ---
    LABELS = {'extract_xbox': 'Copying the Xbox game', 'base_pictures': 'Making the base game\'s pictures',
              'icon': 'Making the window icon', 'extract_xl': 'Copying and checking the XL files', 'patch_xbe': 'Adding XL\'s items and weapons',
              'work_copy': 'Preparing a work copy', 'ru_nan_inputs': 'Converting the Battle of Ru Nan',
              'ru_nan': 'Installing the Battle of Ru Nan', 'stages': 'Converting XL\'s stages, voices and movies',
              'overlay': 'Building the XL content', 'features': 'Converting XL\'s menus, models and features',
              'celebrations': 'Converting XL\'s endings', 'gallery_movies': 'Converting the gallery movies',
              'japanese': 'Converting the Japanese voices', 'japanese_text': 'Converting XL\'s Japanese text',
              'korean': 'Making the Korean language pack', 'ps_icons': 'Making the PlayStation button icons',
              'dw4_music': 'Copying the DW4 music'}

    def plan(self):
        steps = ['extract_xbox', 'base_pictures', 'icon']
        if self.kr_src and not self.xl_src:
            steps.append('korean')
        if self.xl_src:
            steps += ['extract_xl', 'patch_xbe', 'work_copy', 'ru_nan_inputs', 'ru_nan', 'stages', 'overlay',
                      'features', 'celebrations'] + (['gallery_movies'] if self.movies else []) + ['japanese'] + \
                     (['japanese_text'] if self.jp_src else []) + (['korean'] if self.kr_src else []) + ['ps_icons']
        if self.dw4_src:
            steps.append('dw4_music')
        return steps

    def step(self, name, fn, _step=step):
        if self.on_step:
            p = self.plan()
            self.on_step(p.index(name) if name in p else 0, len(p), self.LABELS.get(name, name))
        _step(self, name, fn)

    def run(self):
        self.say(f'DW3 PC port setup: {self.game}')
        problem = folder_problem(self.game) or space_problem(self.game, self.xl_src)
        if problem:
            raise SystemExit(problem)
        if folder_warning(self.game):
            self.say('Note: ' + folder_warning(self.game))
        self.check()
        done_file = os.path.join(self.game, DONE_FILE)
        if os.path.exists(done_file):   # from here until the end the folder is not a finished setup
            os.remove(done_file)
        self.step('extract_xbox', self.extract_xbox)
        self.step('base_pictures', self.base_pictures)
        self.step('icon', self.icon)
        if not self.xl_src:
            # base game: the stock xbe (a former XL setup's patched one goes) and no XL overlay
            shutil.copyfile(os.path.join(self.assets, 'default.xbe.stock'), os.path.join(self.assets, 'default.xbe'))
            if os.path.isdir(self.runan):
                shutil.rmtree(self.runan)
                self.say('  removed the XL overlay (xl\\runan) of an earlier XL setup')
            self.configure(False)
            if self.kr_src:
                self.step('korean', self.korean)
        else:
            if 'overlay' not in self.done:
                self.done.discard('japanese_text')   # made for one overlay: again after a new one
                self.done.discard('korean')
            for name, fn in [('extract_xl', self.extract_xl), ('patch_xbe', self.patch_xbe),
                             ('work_copy', self.work_copy), ('ru_nan_inputs', self.ru_nan_inputs),
                             ('ru_nan', self.ru_nan), ('stages', self.stages), ('overlay', self.overlay),
                             ('features', self.features), ('celebrations', self.celebrations)]:
                self.step(name, fn)
            if self.movies:
                if 'gallery_movies' not in self.done:
                    self.done.discard('japanese')   # it rewrites the movies' audio: again after new movies
                self.step('gallery_movies', self.gallery_movies)
            self.step('japanese', self.japanese)
            if self.jp_src:
                self.step('japanese_text', self.japanese_text)
            else:
                self.no_japanese_text()
            if self.kr_src:
                self.step('korean', self.korean)
            self.step('ps_icons', self.ps_icons)
            self.stamp()
            self.configure(True)
            # a fresh XL install starts with XL content on (the game's own default is off); a player's settings stay
            settings = os.path.join(self.game, 'settings.toml')
            if not os.path.exists(settings):
                with open(settings, 'w') as f:
                    f.write('xl_mode = true\n')
                self.say('  XL content on (F1 > Xtreme Legends switches it)')
        if self.dw4_src:
            self.done.discard('dw4_music')   # quick: again each time a disc is given (a new or other disc)
            self.step('dw4_music', self.dw4_music)
        if not self.keep_work:
            self.log.close()
            shutil.rmtree(self.work, ignore_errors=True)
            self.log = open(os.path.join(self.game, 'setup.log'), 'a', encoding='utf-8')
        with open(done_file, 'w') as f:
            json.dump({'data': data_id(), 'xl': bool(self.xl_src), 'movies': bool(self.xl_src and self.movies),
                       'jp': bool(self.jp_src), 'kr': bool(self.kr_src), 'dw4': bool(self.dw4_src)}, f, indent=1)
        if self.on_step:
            self.on_step(len(self.plan()), len(self.plan()), 'Finished')
        self.say('Setup finished. Start DW3.exe: its first start builds the game code (a few minutes), then the '
                 'game runs.')


def main(argv):
    opt = {}
    for flag in ('--jp', '--kr', '--dw4'):
        if flag in argv:
            k = argv.index(flag)
            if k + 1 >= len(argv):
                print(__doc__)
                return 2
            opt[flag] = argv[k + 1]
            argv = argv[:k] + argv[k + 2:]
    jp = opt.get('--jp')
    flags = {a for a in argv if a.startswith('--')}
    args = [a for a in argv if not a.startswith('--')]
    if len(args) not in (2, 3) or (jp and len(args) != 3):
        print(__doc__)
        return 2
    problem = folder_problem(args[0])
    if problem:
        print(f'\n{problem}')
        return 1
    try:
        Setup(args[0], args[1], args[2] if len(args) == 3 else None, movies='--no-movies' not in flags,
              keep_work='--keep-work' in flags, jp_disc=jp, kr_disc=opt.get('--kr'), dw4_disc=opt.get('--dw4')).run()
    except discs.DiscError as e:
        print(f'\n{e}')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
