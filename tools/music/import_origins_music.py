r"""Dynasty Warriors: Origins' music (Steam) for DW3's Battle music (src/game/battle_music.cpp): from the player's own copy.

    py -3 import_origins_music.py <DWORIGINS folder> <game folder> --vgmstream <vgmstream-cli.exe> [--keep-volume]

Writes <game>\music\dworigins\*.wav and tracks.toml: the main game's tracks and, where installed, the Visions of Four
Heroes expansion's. The sound is decoded by vgmstream (github.com/vgmstream/vgmstream, r2168 or later), which is not
part of this tool.
- A bank is an index (KTSR in an "ASRS" resource, type BBD39F2D, in some .fdata package) and its streams (a .file).
  vgmstream wants them as NAME.srsa and NAME.srst: the index resource unpacked (zlib chunks, each a u16 size and 8
  bytes before it) and the .file without its 56-byte resource header. Both are made in a temporary folder.
- The battle themes are 12 channels: a silent stereo pair and five that play together (the game's layers). A track here
  is their sum, the full mix. Their layers go to layers\*.lay too: the game mixes them as the battle goes
  (src/game/music_layers.cpp). LAYER: "DW3LAY1\0", u32 layers, u32 blocks, u32 loop block, f32 gain (what makes their sum
  as loud as the full mix, before a limiter), then block by block each layer's 72 bytes (as the track's own blocks).
  The silent pair, which Origins drives its songs without versions by, is left out.
- 48000 Hz -> DW3's music format (Xbox ADPCM, stereo, 44100 Hz), looping where Origins loops, by the same resampling as
  Dynasty Warriors 6's (import_ps2_music.resample). A track with no loop in Origins starts over at its end.
- The files hold no titles, only names such as bgm002: the titles are TITLES, from the official soundtrack, in its order.
  0.4 s placeholders are left out.
A track is raised to LOUDER dB above DW3's loudness (loudness.py): matched to it, Origins' dense and wide mixes still sounded
too quiet in a battle. More than 2 dB and the limiter works most of the time. --keep-volume leaves it as Origins has it.
The Origins folder is only read. Nothing ships with the port."""
import concurrent.futures
import ctypes
import glob
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
from import_ps2_music import resample, toml_str   # (sets the paths for port_music too)

TITLE = 'Dynasty Warriors: Origins'
DEV = r'File\ASSET\FDataPackage\Dev'
# (index resource, stream file, file prefix, where)
BANKS = [(0xEDA82CC0, DEV + r'\data\0xdabe9293.file', '', ''),
         (0xC71ABFAC, r'File\DLC\4038930\data\0xb431257f.file', 'fh_', 'Visions of Four Heroes')]
# file -> (number and title on the official soundtrack (108 tracks, 2026-01-22), note). Matched by sound to the album's
# previews, by hand where two files hold one song. Its number 51, HELD HEAT, is not among these files.
TITLES = {
    'bgm056': (1, "OPENING -DW ORIGINS MIX-", ''),
    'bgm001': (2, "IGNITION -DW ORIGINS MIX-", ''),
    'bgm002': (3, "THE WALL OF FATE -DW ORIGINS MIX-", ''),
    'bgm003': (4, "STICK TO YOUR OWN BELIEF", ''),
    'bgm004': (5, "VANISH -DW ORIGINS MIX-", ''),
    'bgm005': (6, "ENDLESS FIGHT -DW ORIGINS MIX-", ''),
    'bgm006': (7, "IN FULL BLOOM -DW ORIGINS MIX-", ''),
    'bgm007': (8, "ARENA -DW ORIGINS MIX-", ''),
    'bgm008': (9, "ENCHANTER OF STRATAGEM", ''),
    'bgm009': (10, "UNDER THE BANNER OF HONOR", ''),
    'bgm010': (11, "FLYING CLOUD -DW ORIGINS MIX-", ''),
    'bgm011': (12, "FLAME AND RAPIDITY -DW ORIGINS MIX-", ''),
    'bgm012': (13, "CAPRICIOUS WIND -DW ORIGINS MIX-", ''),
    'bgm013': (14, "THOUSAND SUNS -DW ORIGINS MIX-", ''),
    'bgm014': (15, "RISE AND FALL", ''),
    'bgm015': (16, "THE NEVER ENDING WARRIORS", ''),
    'bgm017': (17, "VERMILION VEIN", ''),
    'bgm029': (18, "EVE -DW ORIGINS MIX-", ''),
    'bgm016': (19, "THEME OF LU BU -DW ORIGINS MIX-", ''),
    'bgm039': (20, "DEATHBLOW -DW ORIGINS MIX-", ''),
    'bgm038': (21, "IN CONCLUSION -DW ORIGINS MIX-", ''),
    'bgm037': (22, "VICTORY JUBILEE -DW ORIGINS MIX-", ''),
    'bgm096': (23, "VICTORY JUBILEE -DW ORIGINS MIX- Ver.2", ''),
    'bgm034': (24, "TALES OF WEI -DW ORIGINS MIX-", ''),
    'bgm035': (25, "TALES OF WU -DW ORIGINS MIX-", ''),
    'bgm036': (26, "TALES OF SHU -DW ORIGINS MIX-", ''),
    'bgm020': (27, "MIGHTY STRIKER", ''),
    'bgm018': (28, "ENGRAVE MY JUSTICE", ''),
    'bgm019': (29, "IN VORTEX", ''),
    'bgm021': (30, "SIEGE IT; BEAT 'EM ALL", ''),
    'bgm022': (31, "PERFECT GUYS", ''),
    'bgm023': (32, "RAGE", ''),
    'bgm024': (33, "OPEN THE GATES!", ''),
    'bgm025': (34, "BRANDNEW ATTACK", ''),
    'bgm026': (35, "SWORD MASTER", ''),
    'bgm027': (36, "OPEN SPEED DIVISION", ''),
    'bgm028': (37, "RIGID MATRIX", ''),
    'bgm030': (38, "FAITH, OBLIGATION & VENGEANCE", ''),
    'bgm031': (39, "AGAINST THE DESTRUCTIVE TYRANNY", ''),
    'bgm032': (40, "DEADLY GENTLEMAN", ''),
    'bgm033': (41, "THAT'S A GIANT STAR", ''),
    'bgm055': (42, "RETURNER'S PATH", ''),
    'bgm080': (43, "LIVING HOPES", ''),
    'bgm081': (44, "LIKE A PEONY", ''),
    'bgm082': (45, "CHANGE THE WORLD", ''),
    'bgm088': (46, "TALESBOX", ''),
    'bgm083': (47, "DATELESS DREAMS", ''),
    'bgm084': (48, "MAP OF THE THREE KINGDOMS", ''),
    'bgm085': (49, "ARCADIA VILLAGE OF NIGHT", ''),
    'bgm089': (50, "YOUR DYNASTIC LINE", ''),
    'bgm000': (52, "DAWN OF ORIGINS", ''),
    'bgm057': (53, "FORESHADOW", ''),
    'bgm087': (54, "WHISPER OF THE MOON", ''),
    'bgm040': (55, "SILENT LIGHT", ''),
    'bgm041': (56, "SILENT SOUL", ''),
    'bgm042': (57, "THEME OF WEI -OVERTURE-", ''),
    'bgm043': (58, "THEME OF WU -OVERTURE-", ''),
    'bgm044': (59, "THEME OF SHU -OVERTURE-", ''),
    'bgm045': (60, "SILENT FIRE", ''),
    'bgm048': (61, "EASTERN PATHWAYS", ''),
    'bgm049': (62, "EASTERN JUNCTIONS", ''),
    'bgm050': (63, "EASTERN CROSSROADS", ''),
    'bgm058': (64, "LASTING VEIN", ''),
    'bgm051': (65, "WAR COUNCIL", ''),
    'bgm052': (66, "GO FORWARD", ''),
    'bgm053': (67, "THE PERFECT STRATEGY", ''),
    'bgm054': (68, "THE CALM BEFORE THE STORM", ''),
    'bgm086': (69, "LASTING PAIN", ''),
    'bgm047': (70, "LEGACY LETTERS", ''),
    'bgm079': (71, "PARTNERS -DW ORIGINS MIX-", ''),
    'bgm059': (72, "DEEP BLUE -DW ORIGINS MIX-", ''),
    'bgm060': (73, "WARM RED -DW ORIGINS MIX-", ''),
    'bgm061': (74, "HUMANE GREEN -DW ORIGINS MIX-", ''),
    'bgm062': (75, "AWE", ''),
    'bgm063': (76, "THEME OF VALOR", ''),
    'bgm064': (77, "CLEVERNESS", ''),
    'bgm065': (78, "THEME OF THE HERO", ''),
    'bgm066': (79, "THE FLOWER OF SADNESS", ''),
    'bgm067': (80, "WILL", ''),
    'bgm068': (81, "BLAZE OF TEMPER", ''),
    'bgm069': (82, "SILENCE", ''),
    'bgm070': (83, "WITHDRAWAL", ''),
    'bgm077': (84, "AT THE GATE", ''),
    'bgm078': (85, "CATALYTIC CHANCE", ''),
    'bgm071': (86, "HERE COMES THE RED STORM", ''),
    'bgm073': (87, "BEYOND THE HIGH ROAD", ''),
    'bgm074': (88, "SUCCESSION", ''),
    'bgm075': (89, "REN", ''),
    'bgm093': (90, "TALES OF WEI (Jingle Cut Ver.)", ''),
    'bgm094': (91, "TALES OF WU (Jingle Cut Ver.)", ''),
    'bgm095': (92, "TALES OF SHU (Jingle Cut Ver.)", ''),
    'bgm072': (93, "PEACEFUL SKY", ''),
    'bgm076': (94, "VERMILION SKY", ''),
    'bgm090': (95, "THX 4 YOUR PLAY -DW ORIGINS MIX-", ''),
    'bgm091': (96, "LASTING ORIGINS", ''),
    'bgm092': (97, "DAWN OF ORIGINS (Straight Cut Ver.)", ''),
    'fh_bgm400': (98, "STEEL AGAINST FEEL", ''),
    'fh_bgm401': (99, "THE LAST WARCRY", ''),
    'fh_bgm402': (100, "ECHOES OF LEGION", ''),
    'fh_bgm403': (101, "TRUST OUR FORCE!", ''),
    'fh_bgm404': (102, "WAYSIDE INN", ''),
    'fh_bgm405': (103, "STRATEGY: ON THE BACK FOOT", ''),
    'fh_bgm406': (104, "STRATEGY: UPPER HAND", ''),
    'fh_bgm407': (105, "JOURNEY: MIRAGE", ''),
    'fh_bgm408': (106, "THE FINAL ACT OF THE EVENT", ''),
    'fh_bgm409': (107, "PHANTOM END CREDITS", ''),
    'fh_bgm410': (108, "STRATEGIC VICTORY", ''),
    'bgm290': (0, "LASTING PAIN", 'short, quieter in Origins'),
    'bgm600': (0, "FORESHADOW", 'short copy'),
    'bgm601': (0, "HERE COMES THE RED STORM", 'second copy'),
    'bgm602': (0, "PEACEFUL SKY", 'second copy'),
    'bgm603': (0, "BEYOND THE HIGH ROAD", 'second copy'),
    'bgm604': (0, "SUCCESSION", 'second copy'),
    'bgm605': (0, "REN", 'second copy'),
    'bgm606': (0, "THE FLOWER OF SADNESS", 'second copy'),
    'bgm608': (0, "OPENING -DW ORIGINS MIX-", 'second copy'),
    'bgm609': (0, "VERMILION SKY", 'second copy'),
    'bgm610': (0, "THX 4 YOUR PLAY -DW ORIGINS MIX-", 'second copy'),
}
INDEX_TYPE = 0xBBD39F2D
RES_HEADER = 56
LOUDER = 2.0   # dB above DW3's music
LAYERED = 12   # channels of a battle theme with layers
WORKERS = 6
WORKER_RAM = 2 << 30   # a layered track is some 400 MB decoded, worked on in several copies


def workers():
    """how many tracks to convert at once: by the processor and the memory that is free now"""
    class Status(ctypes.Structure):
        _fields_ = [('size', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(n, ctypes.c_uint64) for n in (
            'total', 'free', 'total_page', 'free_page', 'total_virtual', 'free_virtual', 'extended')]
    s = Status(size=ctypes.sizeof(Status))
    free = s.free if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s)) else 0
    return max(1, min(WORKERS, (os.cpu_count() or 2) - 1, free // WORKER_RAM))


def find_index(path, wanted):
    """{resource: unpacked bytes} of the wanted indexes in one .fdata package"""
    out, size = {}, os.path.getsize(path)
    with open(path, 'rb', buffering=4096) as f:
        o = 16
        while o + RES_HEADER <= size:
            f.seek(o)
            h = f.read(48)
            if h[:4] != b'IDRK':
                break
            entry, packed, full = struct.unpack_from('<3Q', h, 8)
            res, kind = struct.unpack_from('<2I', h, 36)
            if kind == INDEX_TYPE and res in wanted:
                f.seek(o + entry - packed)
                d, k, b = f.read(packed), 0, b''
                while len(b) < full:
                    n = struct.unpack_from('<H', d, k)[0]
                    b += zlib.decompress(d[k + 10:k + 10 + n])
                    k += 10 + n
                out[res] = b
            o = (o + entry + 15) & ~15
    return out


def info(vgm, bank, k):
    r = subprocess.run([vgm, '-I', '-s', str(k), bank], capture_output=True, text=True)
    try:
        return json.loads(r.stdout)
    except ValueError:
        raise SystemExit(f'vgmstream could not read track {k} of {os.path.basename(bank)}: {(r.stdout + r.stderr)[-300:]}')


def convert(job):
    """one track -> its file; (seconds, loop block, gain dB, peak of the mix); runs in a worker"""
    vgm, bank, k, channels, rate, loop, out, level = job
    import numpy as np
    import loudness
    import port_music
    tmp = f'{bank}.{k}.wav'
    try:
        r = subprocess.run([vgm, '-i', '-W', '4', '-s', str(k), '-o', tmp, bank], capture_output=True, text=True)
        if r.returncode or not os.path.isfile(tmp):
            raise RuntimeError(f'vgmstream failed on track {k}: {(r.stdout + r.stderr)[-300:]}')
        with open(tmp, 'rb') as f:
            _, data = loudness.wav_data(f.read())
    finally:
        if os.path.isfile(tmp):
            os.remove(tmp)
    a = np.frombuffer(data, '<f4').reshape(-1, channels)
    start, end = loop or (0, len(a))
    if not 0 <= start < end <= len(a):
        raise RuntimeError(f'track {k}: loop {start}-{end} outside its {len(a)} samples')
    x = sum(a[:end, c:c + 2].astype(np.float64) for c in range(0, channels, 2))
    peak = float(np.abs(x).max())
    x *= 32767 / max(1.0, peak / 0.98)   # (never clipped: the loudness match raises it again)
    l, r, block, n = resample(x, start, rate)
    gain = 0.0
    if level:
        l0, r0, want = l, r, loudness.TARGET + LOUDER
        goal = want
        for _ in range(3):   # (the limiter takes some of it back: aim higher by what was lost)
            l, r, gain = loudness.match(l0, r0, goal)
            short = want - loudness.loudness(l, r)
            if not gain or short < 0.2:
                break
            goal += min(short, LOUDER)
    with open(out, 'wb') as w:
        w.write(port_music.stereo_wav(l, r))
    if channels == LAYERED:
        makeup = 32767 / max(1.0, peak / 0.98) * 10 ** (gain / 20)
        parts = [a[:end, c:c + 2].astype(np.float64) for c in range(2, channels, 2)]
        if np.abs(a[:end, :2]).max() > 1e-3:
            raise RuntimeError(f'track {k}: its first layer is not silent')
        scale = 32767 * 0.95 / max(float(np.abs(x).max()) for x in parts)
        blocks = []
        for x in parts:
            pl, pr, pb, pn = resample(x * scale, start, rate)
            if (pb, pn) != (block, n):
                raise RuntimeError(f'track {k}: a layer came out {pn} long, the mix {n}')
            blocks.append(np.frombuffer(loudness.wav_data(port_music.stereo_wav(pl, pr))[1], np.uint8).reshape(-1, 72))
        d = os.path.join(os.path.dirname(out), 'layers')
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, os.path.basename(out)[:-4] + '.lay'), 'wb') as w:
            w.write(b'DW3LAY1\0' + struct.pack('<3If', len(blocks), len(blocks[0]), block, makeup / scale))
            w.write(np.stack(blocks, 1).tobytes())
    return n / 44100, block, gain, peak


def write_list(out, tracks):
    """tracks.toml: tracks = [(file, where, loop block)], put in the soundtrack's order"""
    rows = []
    for file, where, block in tracks:
        name = file[:-4]
        number, title, note = TITLES.get(name, (0, name.removeprefix('fh_'), ''))
        rows.append((number == 0, number, file, title, ', '.join(x for x in (where, note) if x), block))
    lines = [f"# {TITLE}: from your copy by tools\\music\\import_origins_music.py, for DW3's Battle music (number and title on",
             '# the official soundtrack, where it is from; loop = the loop start, in 64-sample blocks)',
             f'game = {toml_str(TITLE)}', '']
    for _, number, file, title, where, block in sorted(rows):
        lines += ['[[track]]', f'file = {toml_str(file)}'] + ([f'number = {number}'] if number else []) + \
                 [f'title = {toml_str(title)}', f'where = {toml_str(where)}', f'loop = {block}', '']
    with open(os.path.join(out, 'tracks.toml'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))


def main(argv, say=print):
    vgm = None
    if '--vgmstream' in argv:
        k = argv.index('--vgmstream')
        vgm = argv[k + 1]
        argv = argv[:k] + argv[k + 2:]
    level = '--keep-volume' not in argv
    argv = [a for a in argv if a != '--keep-volume']
    if len(argv) != 2 or not vgm:
        print(__doc__)
        return 2
    src, game = argv
    if not os.path.isfile(vgm):
        raise SystemExit(f'No vgmstream at {vgm}.')
    vgm = os.path.abspath(vgm)
    banks = [b for b in BANKS if os.path.isfile(os.path.join(src, b[1]))]
    if not banks:
        raise SystemExit(f"{src} is not Dynasty Warriors: Origins' folder (no {BANKS[0][1]}).")
    packs = glob.glob(os.path.join(src, 'File', '**', '*.fdata'), recursive=True)
    found = {}
    with concurrent.futures.ThreadPoolExecutor(16) as ex:
        for hit in ex.map(lambda p: find_index(p, {b[0] for b in banks}), packs):
            found.update(hit)
    out = os.path.join(game, 'music', 'dworigins')
    os.makedirs(out, exist_ok=True)
    jobs, rows = [], []
    with tempfile.TemporaryDirectory(prefix='dworigins_') as tmp:
        for res, stream, prefix, where in banks:
            if res not in found:
                say(f'the index {res:08x} of {os.path.basename(stream)} was not found: left out')
                continue
            bank = os.path.join(tmp, f'{res:08x}.srsa')
            with open(bank, 'wb') as f:
                f.write(found[res])
            with open(os.path.join(src, stream), 'rb') as f, open(bank[:-1] + 't', 'wb') as w:
                f.seek(RES_HEADER)
                shutil.copyfileobj(f, w, 1 << 24)
            total = info(vgm, bank, 1)['streamInfo']['total']
            with concurrent.futures.ThreadPoolExecutor(8) as ex:
                infos = list(ex.map(lambda k: info(vgm, bank, k), range(1, total + 1)))
            for k, d in enumerate(infos, 1):
                if d['numberOfSamples'] < d['sampleRate']:
                    continue   # a placeholder
                name, loop = d['streamInfo']['name'], d.get('loopingInfo')
                file = f'{prefix}{name}.wav'
                jobs.append((vgm, bank, k, d['channels'], d['sampleRate'],
                             (loop['start'], loop['end']) if loop else None, os.path.join(out, file), level))
                rows.append((file, name, where))
        say(f'converting {len(jobs)} tracks into {out} ...')
        # the longest first, so no worker is left with one at the end
        by = sorted(range(len(jobs)), key=lambda i: -jobs[i][3])
        done = [None] * len(jobs)
        with concurrent.futures.ProcessPoolExecutor(max_workers=workers()) as ex:
            for i, r in zip(by, ex.map(convert, [jobs[i] for i in by])):
                done[i] = r
    for (file, name, where), (secs, block, gain, peak), job in zip(rows, done, jobs):
        say(f'  {file}: {secs:.0f} s, ' + (f'loop at {block * 64 / 44100:.1f} s' if job[5] else 'no loop')
            + (', layered' if job[3] > 2 else '') + f', peak {peak:.2f}, raised {gain:.1f} dB')
    write_list(out, [(file, where, d[1]) for (file, _, where), d in zip(rows, done)])
    say(f'{TITLE}: {len(rows)} tracks in {out}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
