r"""Dynasty Warriors 4's music (Xbox) for DW3's Battle music (src/game/battle_music.cpp): from the player's own disc.

    py -3 import_dw4_music.py <DW4 Xbox disc: folder or .iso> <game folder> [--keep-volume]

Writes <game>\music\dw4\BGnn.wav (DW4's stereo music, BGM\2) and tracks.toml (the music player's numbers, titles and
places, and each track's loop). The files are DW3's music format already (Xbox ADPCM, stereo, 44100 Hz); they are
written with DW3's own layout (RIFF, fmt, data; DW4's wsmp chunk dropped) and its loop start (wsmp, in samples) kept
as the loop block (64 samples) tracks.toml gives the game. DW4's music is about 4 dB quieter than DW3's: a track quieter
than DW3's music is raised to its loudness (loudness.py: decoded, raised, limited so it never clips, encoded again;
same length, so the loop stays); --keep-volume copies every track as it is.
The music player's list is read from the disc's xbe (default.xbe, or the Europe disc's default_GER / default_FRA): 16
byte records (number, place, title, second title line), and the byte table of each entry's track (the files' order,
D:\bgm\2\BGnn.wav). The Europe disc's places are German or French; for DW4's list of 42 they are given in English here.
Nothing of DW4 ships with the port: this reads the player's disc."""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for _p in (os.path.join(os.path.dirname(HERE), 'setup'), os.path.join(os.path.dirname(HERE), 'xl'), HERE):
    if _p not in sys.path:
        sys.path.insert(0, _p)
os.environ.setdefault('DW3_XL_DIR', HERE)   # (arch.py, imported by port_music's encoder, wants its folders named)
import procpool  # noqa: E402   # (before numpy: its memory setting)
import discs  # noqa: E402

# DW4's music player places in English, by number (the Europe disc has German and French only)
PLACES_EN = {
    1: 'Yellow Turban Rebellion', 2: 'Hu Lao Gate', 3: 'Guan Du', 4: 'Chi Bi', 5: 'He Fei', 6: 'Wu Zhang Plains',
    7: 'Occupation', 8: 'Yi Ling', 9: 'Xu Chang', 10: 'Jian Ye', 11: 'Cheng Du', 12: "Lu Bu's Theme",
    13: 'Nanman Theme', 14: 'March', 15: 'Assault', 16: 'Skirmish', 17: 'Winning', 18: 'Dominating', 19: 'Losing',
    20: 'Routed', 21: 'Pursuit', 22: 'Narrow Escape', 23: 'Rival', 24: 'Influence', 25: 'Commander', 26: 'Duel',
    27: 'Stage Select', 28: 'Briefing', 29: 'Results', 30: 'Ending', 31: 'Image Song', 32: 'Character Select',
    33: 'Act Title', 34: 'Victory!', 35: 'Defeat...Death', 36: 'Defeat...Death of Commander', 37: 'Game Over',
    38: 'Mode Select', 39: 'Edit Mode', 40: 'Database', 41: 'Opening - Three Kingdoms', 42: 'Opening - Characters',
}
FIRST_TITLE = 'DANCING WIZARD'   # DW4's track 1: the list PLACES_EN is for


class Xbe:
    def __init__(self, data):
        self.d = data
        base = struct.unpack_from('<I', data, 0x104)[0]
        n = struct.unpack_from('<I', data, 0x11C)[0]
        sh = struct.unpack_from('<I', data, 0x120)[0] - base
        self.secs = [struct.unpack_from('<5I', data, sh + i * 56)[1:] for i in range(n)]

    def off(self, va):
        for v, vs, r, rs in self.secs:
            if v <= va < v + rs:
                return r + va - v
        return None

    def va(self, o):
        for v, vs, r, rs in self.secs:
            if r <= o < r + rs:
                return v + o - r
        return None

    def u32(self, va):
        o = self.off(va)
        return None if o is None else struct.unpack_from('<I', self.d, o)[0]

    def cstr(self, va):
        o = self.off(va) if va else None
        if o is None:
            return ''
        return self.d[o:self.d.index(b'\0', o)].decode('latin-1')


def music_list(x):
    """[(number, place, title)] in the player's order, and the address after it"""
    for m in re.finditer(rb'\x00 *1\.\x00', x.d):
        num_va = x.va(m.start() + 1)
        if num_va is None:
            continue
        for r in re.finditer(re.escape(struct.pack('<I', num_va)), x.d):
            a = x.va(r.start())
            if a is None or a % 4:
                continue
            out = []
            while True:
                num = x.cstr(x.u32(a + 16 * len(out)) or 0).strip()
                if num != f'{len(out) + 1}.':
                    break
                p, t1, t2 = (x.cstr(x.u32(a + 16 * len(out) + 4 * k) or 0).strip() for k in (1, 2, 3))
                out.append((len(out) + 1, p, (t1 + ' ' + t2).strip()))
            if len(out) >= 10:
                return out, a
    return None, None


def track_files(x, n):
    """the music files in track order: the pointer table of D:\\bgm\\2\\BG00.wav's string"""
    m = re.search(rb'D:\\bgm\\2\\BG00\.wav\x00', x.d, re.I)
    if not m:
        return None
    va = x.va(m.start())
    r = re.search(re.escape(struct.pack('<I', va)), x.d)
    if not r:
        return None
    t = x.va(r.start())
    return [x.cstr(x.u32(t + 4 * i)).split('\\')[-1] for i in range(n)]


def entry_tracks(x, n, near):
    """each player entry's track: a byte table, a permutation of 0..n-1 starting at 0 (entry 1 plays track 0), near the
    list; None if there is no single one"""
    lo, hi = x.off(near) - 0x2000, x.off(near) + 0x2000
    hits = []
    for o in range(max(lo, 0), hi):
        v = list(x.d[o:o + n])
        if v[0] == 0 and sorted(v) == list(range(n)) and v != list(range(n)):
            hits.append(v)
    return hits[0] if len(hits) == 1 else None


def wave(data):
    """(fmt chunk, data chunk, loop block) of a music file"""
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError('not a WAV file')
    o, fmt, body, loop = 12, None, None, 0
    while o + 8 <= len(data):
        cid, size = data[o:o + 4], struct.unpack_from('<I', data, o + 4)[0]
        c = data[o + 8:o + 8 + size]
        if cid == b'fmt ':
            fmt = c
        elif cid == b'wsmp' and len(c) >= 36 and struct.unpack_from('<I', c, 16)[0]:
            loop = struct.unpack_from('<I', c, 28)[0] // 64
        elif cid == b'data':
            body = c
            break
        o += 8 + size + (size & 1)
    if fmt is None or body is None:
        raise ValueError('no fmt or data chunk')
    tag, ch, rate = struct.unpack_from('<HHI', fmt, 0)
    if (tag, ch, rate) != (0x69, 2, 44100):
        raise ValueError(f'format {tag:#x}, {ch} channels, {rate} Hz: not Xbox ADPCM stereo 44100 Hz')
    return fmt, body, loop


TRACK_MB = 1000   # what a worker raising one track's loudness needs (measured: 950 for DW4's longest)


def write(job):
    """one track's file (runs in a worker): raised to DW3's loudness when quieter; returns the gain in dB"""
    fmt, body, path, level = job
    gain = 0.0
    if level:
        import loudness
        l, r = loudness.decode_stereo(body)
        l, r, gain = loudness.match(l, r)
        if gain:
            import port_music
            fmt, body = loudness.wav_data(port_music.stereo_wav(l, r))
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + 8 + len(fmt) + 8 + len(body)) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(body)) + body)
    return gain


def toml_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def read_list(src):
    """the disc, its file names, the xbe with the music list, the list and where it ends; DiscError if not DW4's"""
    img = discs.XboxImage(src)
    names = [p for p, _, _ in img.walk()]
    if not any(p.lower() == 'bgm\\2\\bg00.wav' for p in names):
        raise discs.DiscError(f'{os.path.basename(src)} has no BGM\\2\\BG00.wav: not the Dynasty Warriors 4 Xbox disc '
                              '(its folder or .iso).')
    xbes = sorted((p for p in names if re.fullmatch(r'default(_[A-Za-z]+)?\.xbe', p, re.I)), key=len)
    for p in reversed(xbes):   # the Europe disc's default.xbe is a language picker: its default_GER / _FRA first
        x = Xbe(img.read(p))
        music, after = music_list(x)
        if music:
            return img, names, p, x, music, after
    raise discs.DiscError(f'{os.path.basename(src)}: no Dynasty Warriors 4 music list in its xbe. Is it the '
                          'Dynasty Warriors 4 Xbox disc?')


def check(src):
    """the setup's check of a picked disc: its track count"""
    return len(read_list(src)[4])


def main(argv, say=print):
    level = '--keep-volume' not in argv
    argv = [a for a in argv if a != '--keep-volume']
    if len(argv) != 2:
        print(__doc__)
        return 2
    src, game = argv
    img, names, p, x, music, after = read_list(src)
    say(f'DW4 music list: {len(music)} tracks in {p}')
    n = len(music)
    files = track_files(x, n)
    order = entry_tracks(x, n, after)
    if not files:
        files = sorted(os.path.basename(p) for p in names if re.fullmatch(r'bgm\\2\\bg\w+\.wav', p, re.I))[:n]
    if not order:
        say('  (no entry-to-track table found: entries in file order)')
        order = list(range(n))
    english = n == len(PLACES_EN) and music[0][2] == FIRST_TITLE
    out = os.path.join(game, 'music', 'dw4')
    os.makedirs(out, exist_ok=True)
    lines = ['# Dynasty Warriors 4 (Xbox), from your disc by tools\\music\\import_dw4_music.py: DW3\'s Battle music',
             '# lists these (number, title, where it plays in DW4; loop = the loop start, in 64-sample blocks)',
             'game = "Dynasty Warriors 4"', '']
    rows, jobs = [], []
    for (num, place, title), track in zip(music, order):
        name = files[track]
        disc_path = next((p for p in names if p.lower() == f'bgm\\2\\{name}'.lower()), None)
        if not disc_path:
            say(f'  {name}: not on the disc, left out')
            continue
        fmt, body, loop = wave(img.read(disc_path))
        rows.append((num, place, title, name, loop, len(body)))
        jobs.append((fmt, body, os.path.join(out, name), level))
    if level:
        say(f'matching {len(jobs)} tracks to DW3\'s loudness ...')
    gains = procpool.run(write, jobs, TRACK_MB, max(1, min(8, (os.cpu_count() or 2) - 1)))
    for (num, place, title, name, loop, size), gain in zip(rows, gains):
        where = PLACES_EN[num] if english else place
        lines += ['[[track]]', f'file = {toml_str(name)}', f'number = {num}', f'title = {toml_str(title)}',
                  f'where = {toml_str(where)}', f'loop = {loop}', '']
        say(f'  {num:2}. {title} ({where}): {name}, {size / 72 * 64 / 44100:.0f} s, loop at {loop * 64 / 44100:.1f} s'
            + (f', raised {gain:.1f} dB' if gain else ''))
    with open(os.path.join(out, 'tracks.toml'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    say(f'DW4 music: {out}')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except (discs.DiscError, ValueError) as e:
        print(f'\n{e}')
        sys.exit(1)
