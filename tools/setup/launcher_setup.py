r"""The setup for RecompLauncher (recomplauncher.json's prepare step): setup.py without a window or questions.

    python.exe -s -E -X utf8 launcher_setup.py [--game=<Xbox image or folder>] [--xl=<XL image>] [--jp=<Japanese XL image>]
                                               [--kr=<Korean XL image>] [--dw4=<DW4 Xbox image>]

The game folder is the one this file is in (tools\setup\ below it). What the launcher reads from the output:
  progress <0-1> <text>       how far it is
  wrong-input <id> <reason>   a disc that is not the right one; the launcher asks for that disc again
  the last lines              why it stopped, when the exit code is not 0
The launcher runs this again after every update. setup_done.json (setup.py) says what the folder was made from: when
the setup's tools still make the same files and no disc was added, it ends at once ("Already built"). Otherwise the
setup runs again. The Xbox disc is not needed for that (its files are in assets\), the XL disc is.
A disc that is not given is no reason to take XL away: when XL has to be made again and its image is gone, the player is
asked for it. Without the Japanese or Korean disc, that language is as Setup.bat leaves it (no Japanese XL text, the
Korean pack stays)."""
import hashlib
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import discs  # noqa: E402
import setup  # noqa: E402

GAME = os.path.normpath(os.path.join(HERE, '..', '..'))
IDS = ('game', 'xl', 'jp', 'kr', 'dw4')   # the ids in recomplauncher.json
# how long each step takes against the others (seconds on the developer's PC), and for the slow ones how many of the
# lines their tools print stand for a converted movie
SECONDS = {'extract_xbox': 4, 'base_pictures': 6, 'icon': 1, 'extract_xl': 6, 'patch_xbe': 8, 'work_copy': 2, 'ru_nan_inputs': 10,
           'ru_nan': 1, 'stages': 234, 'overlay': 19, 'features': 12, 'celebrations': 4, 'gallery_movies': 26,
           'japanese': 71, 'japanese_text': 20, 'korean': 60, 'ps_icons': 1, 'dw4_music': 20}
MOVIES = {'stages': 26, 'japanese': 28}
MOVIE_LINE = re.compile(r'\d+ frames, extradata|Japanese audio patch')


class WrongInput(Exception):
    def __init__(self, which, reason):
        super().__init__(reason)
        self.which = which


def one_line(text):
    return ' '.join(str(text).split())


class Progress:
    """the launcher's progress lines, from the setup's steps, its percentages and its tools' output"""

    def __init__(self):
        self.steps, self.at, self.label, self.movies, self.last = [], 0, '', 0, None

    def show(self, part=0.0):
        total = sum(SECONDS.get(s, 5) for s in self.steps) or 1
        before = sum(SECONDS.get(s, 5) for s in self.steps[:self.at])
        now = SECONDS.get(self.steps[self.at], 5) * min(part, 1) if self.at < len(self.steps) else 0
        line = f'progress {min((before + now) / total, 0.99):.2f} {self.label}'
        if line != self.last:
            self.last = line
            print(line, flush=True)

    def step(self, i, n, label):
        self.at, self.label, self.movies = i, label, 0
        if i < n:
            self.show()

    def line(self, text):
        want = MOVIES.get(self.steps[self.at]) if self.at < len(self.steps) else None
        if want and MOVIE_LINE.search(text):
            self.movies += 1
            self.show(self.movies / want)

    def say(self, text):
        m = re.match(r'\s+(\d+)% \(', text)
        if m:
            self.show(int(m[1]) / 100)


class LauncherSetup(setup.Setup):
    """setup.py's setup, which knows the disc a problem is with and can start from the Xbox files it already has"""

    def check(self):
        def of(which, fn, src):
            try:
                return fn(src)
            except (discs.DiscError, OSError) as e:
                raise WrongInput(which, e)
        if self.xbox_src:
            self.xbox_img, _ = of('game', discs.check_xbox, self.xbox_src)
        else:
            self.done.add('extract_xbox')
        if self.xl_src:
            self.xl_img, self.has_dw3 = of('xl', discs.check_ps2, self.xl_src)
        if self.jp_src:
            of('jp', discs.check_jp_xl, self.jp_src)
        if self.kr_src:
            of('kr', discs.check_kr_xl, self.kr_src)
        if self.dw4_src:
            of('dw4', check_dw4, self.dw4_src)

    def extract_xl(self):
        try:
            super().extract_xl()
        except SystemExit as e:   # a file with the right size and other contents
            raise WrongInput('xl', e.code)


def check_dw4(src):
    sys.path.insert(0, setup.MUSIC)
    import import_dw4_music
    return import_dw4_music.check(src)


def place_problem():
    """why the game can't be set up where the launcher put it, or None"""
    missing = [f for f in setup.RELEASE_FILES if not os.path.exists(os.path.join(GAME, f))]
    if missing:
        return (f'{missing[0]} is missing from the game\'s folder. An antivirus may have removed it: check there, then '
                'install the game again.')
    if not GAME.isascii():
        return ('The game is in a folder whose path has letters the game\'s code builder may not be able to read: '
                f'{GAME}. Use a library folder with only English letters and numbers in its path, such as D:\\Games.')
    if len(GAME) > setup.MAX_FOLDER:
        return (f'The game\'s folder has too long a path for Windows ({len(GAME)} characters, {setup.MAX_FOLDER} at '
                f'most): {GAME}. Use a library folder with a shorter path, such as D:\\Games.')
    return setup.folder_problem(GAME)


def finished():
    """what the folder's finished setup was made from ({} when there is none)"""
    try:
        with open(os.path.join(GAME, setup.DONE_FILE), encoding='utf-8') as f:
            have = json.load(f)
        return have if isinstance(have, dict) and os.path.exists(os.path.join(GAME, 'assets', 'default.xbe')) else {}
    except (OSError, ValueError):
        return {}


def kept_xbox():
    """True when assets\\ still has the Xbox disc's files, with its own default.xbe"""
    try:
        with open(os.path.join(GAME, 'assets', 'default.xbe.stock'), 'rb') as f:
            return hashlib.sha1(f.read()).hexdigest() == discs.XBOX_SHA1
    except OSError:
        return False


def leftover_work(data):
    """an unfinished run's work folder goes when other tools made it: its finished steps are not this release's"""
    work, mark = os.path.join(GAME, 'setup_work'), os.path.join(GAME, 'setup_work', 'made_by.txt')
    try:
        with open(mark, encoding='utf-8') as f:
            same = f.read().strip() == data
    except OSError:
        same = False
    if not same and os.path.isdir(work):
        shutil.rmtree(work)
    os.makedirs(work, exist_ok=True)
    with open(mark, 'w', encoding='utf-8') as f:
        f.write(data + '\n')


def run(given):
    data, have = setup.data_id(), finished()
    current = have.get('data') == data
    added = [i for i in IDS[1:] if given.get(i) and not have.get(i)]
    if 'xl' not in added and not given.get('xl') and not have.get('xl') and 'jp' in added:
        raise WrongInput('jp', 'The Japanese disc only adds to the Xtreme Legends content: choose your Xtreme Legends '
                               '(USA) disc too, or remove this one.')
    if current and not added:
        print('progress 1 Already built', flush=True)
        return
    problem = place_problem()
    if problem:
        raise SystemExit(problem)
    p = Progress()
    if current and added == ['dw4']:   # its own step, nothing else is made again
        p.steps, p.label = ['dw4_music'], setup.Setup.LABELS['dw4_music']
        try:
            check_dw4(given['dw4'])
        except (discs.DiscError, OSError) as e:
            raise WrongInput('dw4', e)
        p.show()
        s = setup.Setup(GAME, None, None, dw4_disc=given['dw4'])
        s.dw4_music()
        s.log.close()
        shutil.rmtree(s.work, ignore_errors=True)
        with open(os.path.join(GAME, setup.DONE_FILE), 'w') as f:
            json.dump(dict(have, dw4=True), f, indent=1)
        return
    if have.get('xl') and not given.get('xl'):
        raise WrongInput('xl', 'The Xtreme Legends content has to be made again, which needs your Xtreme Legends (USA) '
                               'disc image: choose it again.')
    if not given.get('game') and not kept_xbox():
        raise WrongInput('game', 'The Xbox game\'s files are not in the game folder any more: choose your Dynasty '
                                 'Warriors 3 (USA) disc image again.')
    leftover_work(data)
    s = LauncherSetup(GAME, given.get('game'), given.get('xl'), jp_disc=given.get('jp'), kr_disc=given.get('kr'),
                      dw4_disc=given.get('dw4'), on_say=p.say, on_step=p.step, on_line=p.line)
    p.steps = s.plan()
    s.run()


def main(argv):
    given = {}
    for a in argv:
        m = re.fullmatch(r'--(\w+)=(.*)', a, re.S)
        if not m or m[1] not in IDS:
            print(f'Unknown argument: {a}')
            return 2
        if m[2]:
            given[m[1]] = m[2]
    try:
        run(given)
    except WrongInput as e:
        print(f'wrong-input {e.which} {one_line(e)}', flush=True)
        return 1
    except SystemExit as e:
        # (setup.py's own words are for a player who started Setup.bat)
        print(re.sub(r',? and run Setup\.bat there', ' and set the game up again', str(e.code)), flush=True)
        return 1
    except Exception as e:   # a full drive, a locked file: said in one line, the launcher shows the last ones
        print(f'The setup stopped: {type(e).__name__}: {one_line(e)}', flush=True)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
