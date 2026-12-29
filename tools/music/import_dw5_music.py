r"""Dynasty Warriors 5's music (Xbox) for DW3's Battle music (src/game/battle_music.cpp): from the player's own disc.

    py -3 import_dw5_music.py <DW5 Xbox disc: folder or .iso> <game folder> [--keep-volume]

Writes <game>\music\dw5\BGnn.wav and tracks.toml. DW5's BGM2\BGnn.bin are WAV files (Xbox ADPCM, stereo, 44100 Hz,
DW3's music format, with a wsmp loop start: the loop runs to the file's end, as DW3's do), BGM4 the same tracks in 5.1
at 48000 Hz (left out: DW3 plays stereo). The names: default.xbe's music list, 12-byte records (place, title, title's
second line) from "Yellow Turban Rebellion" on, 44 of them, and each entry's file in a byte table (entry_files: Chang Ban,
the 4th, is BG10). BG27 isn't in the list. Tracks quieter than DW3's music are raised to its loudness as DW4's are (import_dw4_music.write, loudness.py).
Tested: Dynasty Warriors 5 (USA). Nothing ships with the port."""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import import_dw4_music as dw4  # noqa: E402   # (sets up the paths: tools/setup, tools/xl)
import procpool  # noqa: E402
import discs  # noqa: E402

FIRST_PLACE = b'Yellow Turban Rebellion\0'


def music_list(x, data):
    """[(place, title)] from the xbe's music list"""
    at = data.find(FIRST_PLACE)
    while at >= 0:
        ptr = struct.pack('<I', x.va(at))
        k = data.find(ptr)
        while k >= 0:
            out = []
            while k + 12 <= len(data):
                try:
                    p, t, l = (x.cstr(v) for v in struct.unpack_from('<3I', data, k))
                except Exception:
                    break
                if not p or not t or not re.fullmatch(r'[ -~]+', p + t + (l or ' ')):
                    break
                out.append((p, ' '.join(s.strip() for s in (t, l) if s and s.strip())))
                k += 12
            if len(out) >= 20:
                return out
            k = data.find(ptr, k + 4)
        at = data.find(FIRST_PLACE, at + 1)
    return []


def entry_files(data, n, count):
    """each entry's file number: the one byte table of n different numbers below count that starts at 0 and isn't just
    counting up (on a word); None if there is no single one"""
    hits = {tuple(data[o:o + n]) for o in range(0, len(data) - n, 4)
            if data[o] == 0 and data[o + 1] and data[o + n - 1] < count and len(set(data[o:o + n])) == n
            and max(data[o:o + n]) < count and any(a > b for a, b in zip(data[o:o + n], data[o + 1:o + n]))}
    return list(hits.pop()) if len(hits) == 1 else None


def read(src):
    img = discs.XboxImage(src)
    names = [p for p, _, _ in img.walk()]
    files = {os.path.basename(p).lower(): p for p in names if re.fullmatch(r'bgm2\\bg\d\d\.bin', p, re.I)}
    if 'bg00.bin' not in files:
        raise discs.DiscError(f'{os.path.basename(src)} has no BGM2\\BG00.bin: not the Dynasty Warriors 5 Xbox disc '
                              '(its folder or .iso).')
    xbe = next((p for p in names if p.lower() == 'default.xbe'), None)
    data = img.read(xbe) if xbe else b''
    music = music_list(dw4.Xbe(data), data) if data else []
    order = entry_files(data, len(music), len(files)) if music else None
    # {file number: (number in the list, place, title)}; without the table none: a title on the wrong track is worse
    return img, files, {f: (i + 1, *music[i]) for i, f in enumerate(order or [])}


def check(src):
    """the setup's check of a picked disc: its track count"""
    return len(read(src)[1])


def main(argv, say=print):
    level = '--keep-volume' not in argv
    argv = [a for a in argv if a != '--keep-volume']
    if len(argv) != 2:
        print(__doc__)
        return 2
    src, game = argv
    img, files, music = read(src)
    say(f'DW5: {len(files)} tracks, music list of {len(music)}')
    out = os.path.join(game, 'music', 'dw5')
    os.makedirs(out, exist_ok=True)
    if not music:
        say('  (its music list could not be matched to the files: tracks named by file)')
    rows, jobs = [], []
    rest = [n for n in sorted(int(key[2:4]) for key in files) if n not in music]
    extra = {n: (len(music) + 1 + i, 'Not in the music list', f'BG{n:02}') for i, n in enumerate(rest)}
    for n, (number, place, title) in sorted({**music, **extra}.items(), key=lambda x: x[1][0]):
        key = f'bg{n:02}.bin'
        fmt, body, loop = dw4.wave(img.read(files[key]))
        name = f'BG{n:02}.wav'
        rows.append((number, place, title, name, loop, len(body)))
        jobs.append((fmt, body, os.path.join(out, name), level))
    if level:
        say(f'matching {len(jobs)} tracks to DW3\'s loudness ...')
    gains = procpool.run(dw4.write, jobs, dw4.TRACK_MB, max(1, min(8, (os.cpu_count() or 2) - 1)))
    lines = ['# Dynasty Warriors 5 (Xbox), from your disc by tools\\music\\import_dw5_music.py: DW3\'s Battle music',
             '# lists these (number, title, where it plays in DW5; loop = the loop start, in 64-sample blocks)',
             'game = "Dynasty Warriors 5"', '']
    for (num, place, title, name, loop, size), gain in zip(rows, gains):
        lines += ['[[track]]', f'file = {dw4.toml_str(name)}', f'number = {num}', f'title = {dw4.toml_str(title)}',
                  f'where = {dw4.toml_str(place)}', f'loop = {loop}', '']
        say(f'  {num:2}. {title} ({place}): {name}, {size / 72 * 64 / 44100:.0f} s, loop at {loop * 64 / 44100:.1f} s'
            + (f', raised {gain:.1f} dB' if gain else ''))
    with open(os.path.join(out, 'tracks.toml'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    say(f'DW5 music: {out}')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except (discs.DiscError, ValueError) as e:
        print(f'\n{e}')
        sys.exit(1)
