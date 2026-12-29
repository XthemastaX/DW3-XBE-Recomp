r"""A PS2 Musou game's music (BGM.BNS, or LINKBGM.BIN/.IDX) for DW3's Battle music (src/game/battle_music.cpp): from the player's own disc.

    py -3 import_ps2_music.py <PS2 disc: .iso, raw .bin, folder, BGM.BNS or LINKBGM.BIN> <game folder> [--folder NAME] [--game TITLE] [--keep-volume]

Writes <game>\music\<folder>\NN.wav and tracks.toml. BGM.BNS (Koei's PS2 music, as XL's: tools\xl\port_music.py) is
the tracks one after another, each a 0x800 byte header (words: header size, rate, channels, interleave, end and loop
start in 28-sample frames) and PS-ADPCM stereo, the channels alternating every 16 bytes, padded to a sector. Each track
becomes DW3's music format (Xbox ADPCM, stereo, 44100 Hz), ending where the PS2 game ends it and looping where it
loops (port_music.track: the loop start on a 64-sample block, the loop length rounded to blocks with a crossfade).
From an .iso the names come too: the music player's list (number, place, title lines: a run of strings in the
executable or an overlay, OVL_*.BIN) and each entry's track (a byte table, a permutation starting at 0). Places in
Japanese are given in English for the lists known here (PLACES_EN); others keep the disc's. With BGM.BNS alone the
tracks are listed by number.
Dynasty Warriors 6 has LINKBGM.BIN: the same tracks at 48000 Hz, with their sectors in LINKBGM.IDX ("SM4L", count,
sectors, then 16 bytes a track: sector, sectors, bytes, 0). Resampled to 44100 Hz (resampled()), the loop to a whole
number of 64-sample blocks. Its names: a table of places in track order in the executable, then as many titles (two lines
each), and the list's order (entry_tracks).
Dynasty Warriors 4 Empires' names (numbered_list): "NN. place" strings, then the titles; each entry's music id in a byte
table before them, and the tracks' sectors by music id in the executable.
Dynasty Warriors 2's names (sound_test): the places in rows of one length, pointers to the titles and the tracks' sectors,
all three by music id.
Dynasty Warriors 5's names (record_list): three pointers an entry (place, title, its second line) and each entry's track in
a byte table, which leaves out tracks the list doesn't have.
A CD image with raw 2352 byte sectors (.bin, or an .iso that is one) is read through Raw.
Any other game with this music works too: numbered, or named if its list is laid out like one of these. --folder and
--game name it.
A track quieter than DW3's music is raised to its loudness (loudness.py, limited so it never clips); --keep-volume
leaves every track as the disc has it.
Tested: Dynasty Warriors 4, prototype of 2003-01-05 (SLPM-65248, "Ver. C"); Dynasty Warriors 6 (SLUS-21774);
Dynasty Warriors 4 Xtreme Legends (SLUS-20812), 4 Empires (SLUS-20938), 2 (SLUS-20079), 5 Xtreme
Legends (SLUS-21299), 5 Empires (SLUS-21398). Nothing ships with the port."""
import concurrent.futures
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
XL = os.path.join(os.path.dirname(HERE), 'xl')
XMV = os.path.join(os.path.dirname(HERE), 'xmv')
for p in (XL, XMV, HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
os.environ.setdefault('DW3_XL_DIR', HERE)   # (arch.py, imported by port_music, wants its folders named)

# English places by number, for music lists known by their first title
PLACES_EN = {
    'YELLOW SCHEME': {   # Dynasty Warriors 4 prototype, 2003-01-05 (Japanese)
        1: 'Yellow Turban Rebellion', 2: 'Battle of Hu Lao Gate', 3: 'Battle of Guan Du', 4: 'Battle of Chi Bi',
        5: 'Battle of He Fei', 6: 'Battle of Wu Zhang Plains', 7: 'Suppression Battle', 8: 'Battle of Yi Ling',
        9: 'Battle of Xu Chang', 10: 'Battle of Jian Ye', 11: 'Battle of Cheng Du', 12: "Lu Bu's Theme",
        13: 'Nanman Theme', 14: 'March', 15: 'Raid', 16: 'Fierce Battle', 17: 'Winning', 18: 'Overwhelming',
        19: 'Losing', 20: 'The Escape', 21: 'Pursuit', 22: 'Close Call', 23: 'Rival', 24: 'Veteran - Hot Pulse',
        25: 'Veteran - Heavy Pulse', 26: 'Duel', 27: 'Strategy Map', 28: 'Briefing', 29: 'Results',
        30: 'Battle Record Ending', 31: 'Staff Roll', 32: 'Character Select', 33: 'Campaign Title', 34: 'Victory',
        35: 'Defeat - Death', 36: 'Defeat - Commander', 37: 'Game Over', 38: 'Mode Select', 39: 'Officer Edit',
        40: 'Encyclopedia', 41: 'Opening Movie', 42: 'In-game Opening',
    },
}
GAMES = {'YELLOW SCHEME': ('dw4_beta', 'Dynasty Warriors 4 (prototype 2003-01-05)'),
         'IGNITION': ('dw6', 'Dynasty Warriors 6 (PS2)')}
SERIALS = {'SLUS_208.12': ('dw4xl', 'Dynasty Warriors 4 Xtreme Legends (PS2)'),   # known by the disc's executable
           'SLUS_209.38': ('dw4e', 'Dynasty Warriors 4 Empires (PS2)'),
           'SLUS_212.99': ('dw5xl', 'Dynasty Warriors 5 Xtreme Legends (PS2)'),
           'SLUS_213.98': ('dw5e', 'Dynasty Warriors 5 Empires (PS2)'),
           'SLUS_200.79': ('dw2', 'Dynasty Warriors 2 (PS2)')}
EXECUTABLES = ('SLPM', 'SLUS', 'SLES', 'SLKA', 'SCPS', 'SLPS')
ARCHIVES = ('BGM.BNS', 'LINKBGM.BIN')
RATES = (44100, 48000)


class Raw:
    """a CD image of raw 2352 byte sectors, read as its 2048 data bytes a sector"""
    SYNC = b'\0' + b'\xff' * 10 + b'\0'

    def __init__(self, f):
        self.f, self.at = f, 0
        f.seek(0)
        self.skip = 24 if f.read(16)[15] == 2 else 16

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.f.close()

    def seek(self, at):
        self.at = at

    def read(self, n):
        first, last = self.at // 2048, (self.at + n + 2047) // 2048
        self.f.seek(first * 2352)
        b = self.f.read((last - first) * 2352)
        d = b''.join(b[k + self.skip:k + self.skip + 2048] for k in range(0, len(b), 2352))
        d = d[self.at % 2048:self.at % 2048 + n]
        self.at += len(d)
        return d


def open_image(path):
    """a disc image (raw sectors or not) or any other file, open to read"""
    f = open(path, 'rb')
    raw = f.read(12) == Raw.SYNC
    f.seek(0)
    return Raw(f) if raw else f


class Iso:
    """an ISO 9660 PS2 disc's root files"""
    def __init__(self, path):
        self.f = open_image(path)
        self.f.seek(16 * 2048)
        pvd = self.f.read(2048)
        if pvd[1:6] != b'CD001':
            raise SystemExit(f'{os.path.basename(path)} is not a PS2 disc image (no ISO 9660 volume).')
        rl, rs = struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0]
        self.f.seek(rl * 2048)
        d = self.f.read(rs)
        self.files, i = {}, 0
        while i < len(d):
            n = d[i]
            if n == 0:
                i = (i // 2048 + 1) * 2048
                continue
            name = d[i + 33:i + 33 + d[i + 32]].decode('latin-1').split(';')[0]
            if not d[i + 25] & 2 and name not in ('\0', '\1'):
                self.files[name.upper()] = (struct.unpack_from('<I', d, i + 2)[0], struct.unpack_from('<I', d, i + 10)[0])
            i += n

    def read(self, name):
        lba, size = self.files[name]
        self.f.seek(lba * 2048)
        return self.f.read(size)


class Folder:
    """a disc's root files copied to a folder"""
    def __init__(self, path):
        self.path = {n.upper(): os.path.join(path, n) for n in os.listdir(path) if os.path.isfile(os.path.join(path, n))}
        self.files = {n: (0, os.path.getsize(p)) for n, p in self.path.items()}

    def read(self, name):
        with open(self.path[name], 'rb') as f:
            return f.read()


def index_tracks(idx, size):
    """LINKBGM.IDX -> the tracks' sector starts and one past the last"""
    magic, n, total = struct.unpack_from('<4s2I', idx, 0)
    if magic != b'SM4L' or len(idx) < 16 + 16 * n or total * 2048 > size:
        raise SystemExit('LINKBGM.IDX does not fit its LINKBGM.BIN.')
    return [struct.unpack_from('<I', idx, 16 + 16 * t)[0] for t in range(n)] + [total]


def tracks(f, base, size):
    """the tracks' sector starts (relative to base) and one past the last"""
    starts, o = [], 0
    while o < size:
        f.seek(base + o)
        hs, rate, ch, il, end, loop = struct.unpack('<6I', f.read(24))
        if hs != 0x800 or ch != 2 or il != 0x10 or rate not in RATES:
            if not starts:
                raise SystemExit('Not a PS2 Musou BGM.BNS (its first track header is not 0x800 bytes, 44100 or '
                                 '48000 Hz stereo, 16 byte interleave).')
            break
        starts.append(o // 2048)
        o = (o + 0x800 + end * 32 + 0x7FF) // 0x800 * 0x800
    return starts + [o // 2048]


NUM = re.compile(r'[ \u3000]*([0-9\uff10-\uff19]+)[.\uff0e]\Z')


def num(s):
    m = NUM.match(s) if s else None
    return int(m.group(1)) if m else None   # (int() reads full-width digits too)


def music_list(blob):
    """[(number, place, title)] from a run of strings: number, place, title lines, number, ..."""
    best = []
    strings = []
    for m in re.finditer(rb'[^\x00]+', blob):
        try:
            strings.append(m.group().decode('cp932'))
        except UnicodeDecodeError:
            strings.append(None)
    k = 0
    while k < len(strings):
        s = strings[k]
        if num(s) == 1:
            out, j = [], k
            while j < len(strings) and num(strings[j]) is not None:
                n = len(out) + 1
                if num(strings[j]) != n:
                    break
                if j + 2 >= len(strings) or not strings[j + 1] or not strings[j + 2]:
                    break
                place, lines, j = strings[j + 1], [], j + 2
                while j < len(strings) and strings[j] and num(strings[j]) is None and len(lines) < 3 \
                        and re.fullmatch(r'[ -~]+', strings[j]):
                    lines.append(strings[j].strip())
                    j += 1
                out.append((n, place.strip(' \u3000'), ' '.join(lines)))
            if len(out) > len(best):
                best = out
            k = max(j, k + 1)
        else:
            k += 1
    return best


def place_table(elf, n):
    """DW6's names from its executable: [(place, title)] in track order, or []: n pointers to places and a 0, then 2 n
    pointers to the titles' lines"""
    if elf[:4] != b'\x7fELF':
        return []
    ph, count = struct.unpack_from('<I', elf, 28)[0], struct.unpack_from('<H', elf, 44)[0]
    segs = [struct.unpack_from('<5I', elf, ph + 32 * k) for k in range(count)]
    segs = [(va, o, fs) for kind, o, va, _, fs in segs if kind == 1]

    def text(va):
        for v, o, fs in segs:
            if v <= va < v + fs:
                b = elf[o + va - v:elf.index(b'\0', o + va - v)]
                return b.decode('ascii') if len(b) < 64 and all(32 <= c < 127 for c in b) else None
        return None

    for m in re.finditer(rb'\0(?:The )?Yellow Turban Rebellion\0', elf):
        at = elf.index(b'Y', m.start()) - (4 if elf[m.start() + 1:m.start() + 5] == b'The ' else 0)
        for v, o, fs in segs:
            if not o <= at < o + fs:
                continue
            ptr = struct.pack('<I', at - o + v)
            k = elf.find(ptr)
            while k >= 0:
                w = struct.unpack_from(f'<{3 * n + 1}I', elf, k) if k + 12 * n + 4 <= len(elf) else ()
                if w and w[n] == 0:
                    t = [text(a) for a in w[:n] + w[n + 1:]]
                    if None not in t and all(t[:n]):
                        return [(t[i], ' '.join(x.strip() for x in t[n + 2 * i:n + 2 * i + 2] if x.strip()))
                                for i in range(n)]
                k = elf.find(ptr, k + 1)
    return []


def resampled(f, lba, starts, t, rate):
    """port_music.track for a track that isn't 44100 Hz: (left, right, loop block, samples)"""
    import numpy as np
    from pss_audio import adpcm
    f.seek((lba + starts[t]) * 2048)
    end, loop = struct.unpack_from('<2I', f.read(0x800), 16)
    body = f.read(end * 32)
    fr = np.frombuffer(body, np.uint8).reshape(-1, 2, 16)
    e, s = end * 28, loop * 28
    x = np.zeros((e, 2))
    for c in (0, 1):
        pcm = adpcm(fr[:, c].tobytes())[:e]
        x[:len(pcm), c] = pcm
    return resample(x, s, rate)


def resample(x, s, rate):
    """a sound x (n, 2) at rate that loops from sample s to its end -> (left, right, loop block, samples) at 44100 Hz. A
    windowed sinc read at each output sample's place in the loop's endless sound; the loop becomes the nearest whole
    number of blocks (its pitch moves by at most 0.13 cent on a loop of 10 s), so its end runs into its start as in
    the game it is from."""
    import numpy as np
    e = len(x)
    p = e - s
    q = max(1, round(p * 44100 / rate / 64)) * 64
    ratio = p / q                                      # PS2 samples per output sample
    first = -(-int(np.ceil(s / ratio)) // 64) * 64      # the loop's start: a block, silence before the sound if needed
    half, phases = 24, 1024
    d = np.arange(-half + 1, half + 1)[None, :] - np.arange(phases + 1)[:, None] / phases
    cut = 0.96 / max(1.0, ratio)
    table = cut * np.sinc(cut * d) * np.i0(9 * np.sqrt(np.clip(1 - (d / half) ** 2, 0, 1))) / np.i0(9)
    table /= table.sum(1, keepdims=True)
    ext = np.concatenate([np.zeros((half, 2)), x, x[s + np.arange(half + 1) % p]])
    n = first + q
    y = np.zeros((n, 2))
    for a in range(0, n, 1 << 16):
        k = np.arange(a, min(n, a + (1 << 16)))
        at = s + (k - first) * ratio
        ok = at > -1
        k, at = k[ok], at[ok]
        i = np.floor(at).astype(np.int64)
        u = (at - i) * phases
        j = u.astype(np.int64)
        u = (u - j)[:, None]
        w = table[j] * (1 - u) + table[np.minimum(j + 1, phases)] * u
        g = np.maximum(i[:, None] + half + np.arange(-half + 1, half + 1), 0)
        for c in (0, 1):
            y[k, c] = (ext[g, c] * w).sum(1)
    y = np.clip(np.round(y), -32768, 32767).astype(np.int16)
    return y[:, 0], y[:, 1], first // 64, n


def numbered_list(blobs, starts):
    """DW4 Empires' names: ([(number, place, title)], each one's track), or ([], None) unless every step fits: "01. place",
    "02. place", ... then as many titles, the entries' music ids (a byte each) just before, and the tracks' sectors by
    music id (words) in one of blobs"""
    track = {s: t for t, s in enumerate(starts[:-1])}
    for b in blobs:
        for m in re.finditer(rb'(?<=\0)0?1\. ?[ -~]+', b):
            places, at = [], m.start()
            for x in re.finditer(rb'[^\0]+', b[at:at + 0x4000]):
                e = re.fullmatch(rb'(\d+)\. ?([ -~]+)', x.group())
                if not e or int(e.group(1)) != len(places) + 1:
                    break
                places.append(e.group(2).decode().strip())
                end = at + x.end()
            n = len(places)
            if n < 5:
                continue
            titles = [x.group().decode().strip() for x in re.finditer(rb'(?<=\0)[ -~]{3,}(?=\0)', b[end:end + 0x2000])][:n]
            for k in range(max(0, at - n - 32), at - n + 1):
                ids = b[k:k + n]
                if ids[:2] != b'\0\1' or len(set(ids)) != n or len(titles) != n:
                    continue
                for e in blobs:
                    o = e.find(struct.pack('<2I', *starts[:2]))
                    while o >= 0:
                        if o + 4 * max(ids) + 4 <= len(e):
                            order = [track.get(struct.unpack_from('<I', e, o + 4 * i)[0]) for i in ids]
                            if None not in order and len(set(order)) == n:
                                return [(i + 1, places[i], titles[i]) for i in range(n)], order
                        o = e.find(struct.pack('<2I', *starts[:2]), o + 1)
    return [], None


def sound_test(blobs, starts):
    """DW2's names: ([(number, place, title)], each one's track), or ([], None) unless every step fits: the places by music
    id in rows of one length, one run of pointers to as many titles in capitals (a 0 at both ends), and the tracks'
    sectors by music id"""
    n = len(starts) - 1
    track = {s: t for t, s in enumerate(starts[:-1])}
    row = re.compile(rb'([ -~]+)\0+')
    for b in blobs:
        if b[:4] != b'\x7fELF':
            continue
        ph, count = struct.unpack_from('<I', b, 28)[0], struct.unpack_from('<H', b, 44)[0]
        segs = [struct.unpack_from('<5I', b, ph + 32 * k) for k in range(count)]
        orders, o = [], b.find(struct.pack('<2I', *starts[:2]))
        while o >= 0:
            if o + 4 * n <= len(b):
                w = [track.get(x) for x in struct.unpack_from(f'<{n}I', b, o)]
                if None not in w and len(set(w)) == n:
                    orders.append(w)
            o = b.find(struct.pack('<2I', *starts[:2]), o + 1)
        places = []
        for m in re.finditer(rb'The Yellow Turban Rebellion\0', b):
            for size in range(len(m.group()), 65):
                rows = [row.fullmatch(b[m.start() + size * k:m.start() + size * (k + 1)]) for k in range(n)]
                if all(rows):
                    places.append([r.group(1).decode().strip() for r in rows])
        titles = []
        for kind, off, va, _, size in segs:
            if kind != 1:
                continue
            off_end = min(off + size, len(b)) & ~3
            words = struct.unpack_from(f'<{(off_end - off) // 4}I', b, off)

            def title(a):
                at = a - va + off
                m = re.compile(rb"([A-Z][A-Z0-9 &'!?.,-]{3,47})\0").match(b, at) if off <= at < off_end else None
                return m and m.group(1).decode()

            k = 0
            while k < len(words):
                if not va <= words[k] < va + size:
                    k += 1
                    continue
                e = k
                while e < len(words) and va <= words[e] < va + size:
                    e += 1
                if e - k == n and k and not words[k - 1] and e < len(words) and not words[e]:
                    t = [title(a) for a in words[k:e]]
                    if None not in t and len(set(t)) == n:
                        titles.append(t)
                k = e
        if len(orders) == len(places) == len(titles) == 1:
            return [(i + 1, places[0][i], titles[0][i]) for i in range(n)], orders[0]
    return [], None


def listed_tracks(b, n, count):
    """each of n entries' track: the one byte table in b of n different numbers below count that starts at 0 and isn't just
    counting up (on a word, as the game has them); None if there is no single one"""
    hits = {tuple(b[o:o + n]) for o in range(0, len(b) - n, 4)
            if b[o] == 0 and b[o + 1] and b[o + n - 1] < count and len(set(b[o:o + n])) == n and max(b[o:o + n]) < count
            and any(x > y for x, y in zip(b[o:o + n], b[o + 1:o + n]))}
    return list(hits.pop()) if len(hits) == 1 else None


def record_list(blobs, starts):
    """DW5's names: ([(number, place, title)], each one's track), or ([], None): a run of pointers to strings, three an
    entry (place, title, its second line or an empty string), and listed_tracks"""
    count, found = len(starts) - 1, []
    for b in blobs:
        if b[:4] != b'\x7fELF':
            continue
        ph, k = struct.unpack_from('<I', b, 28)[0], struct.unpack_from('<H', b, 44)[0]
        for kind, off, va, _, size in (struct.unpack_from('<5I', b, ph + 32 * i) for i in range(k)):
            size = min(size, len(b) - off) & ~3
            if kind != 1 or size <= 0:
                continue
            words = struct.unpack_from(f'<{size // 4}I', b, off)

            def text(a):
                at = a - va + off
                if b[at] and at and b[at - 1]:   # (the middle of a string)
                    return None
                try:
                    s = b[at:b.index(b'\0', at, at + 65)].decode('cp932')
                except ValueError:
                    return None
                return s if all(c.isprintable() for c in s) else None

            i = 0
            while i < len(words):
                run = []
                while i < len(words) and va <= words[i] < va + size:
                    s = text(words[i])
                    if s is None:
                        break
                    run.append(s.strip(' \u3000'))
                    i += 1
                i += 1
                n = len(run) // 3
                if n < 20 or n > count or len(run) % 3 or not all(run[0::3]) \
                        or not all(re.fullmatch(r'[ -~]+', t) for t in run[1::3]) \
                        or sum(t.upper() == t for t in run[1::3]) < 0.8 * n:   # (nearly all in capitals: "CRISIS Ver.2")
                    continue
                order = listed_tracks(b, n, count)
                if order:
                    found.append(([(j + 1, run[3 * j], ' '.join(t for t in run[3 * j + 1:3 * j + 3] if t))
                                   for j in range(n)], order))
    return found[0] if len(found) == 1 else ([], None)


def entry_tracks(blobs, n):
    hits = []
    for b in blobs:
        for o in range(len(b) - n):
            v = b[o:o + n]
            if v[0] == 0 and sorted(v) == list(range(n)) and list(v) != list(range(n)):
                hits.append(list(v))
    return hits[0] if len(hits) == 1 else None


def workers():
    """how many tracks to convert at once: a long one takes up to 2 GB"""
    n = min(8, (os.cpu_count() or 2) - 1)
    try:
        import ctypes
        m = (ctypes.c_ulonglong * 8)(64)   # MEMORYSTATUSEX: its size and the load in the first, then total, free
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(m):
            n = min(n, m[2] >> 31)
    except (AttributeError, OSError):
        pass
    return max(1, n)


def convert(job):
    """one track -> its file, (seconds, loop block); runs in a worker"""
    src, base, starts, t, out, level = job
    import port_music
    import loudness
    with open_image(src) as f:
        if base % 2048:
            raise ValueError('BGM.BNS not on a sector')
        f.seek(base + starts[t] * 2048 + 4)
        rate = struct.unpack('<I', f.read(4))[0]
        if rate == 44100:
            l, r, block, n = port_music.track(f, base // 2048, starts, t)
        else:
            l, r, block, n = resampled(f, base // 2048, starts, t, rate)
    gain = 0.0
    if level:
        l, r, gain = loudness.match(l, r)
    with open(out, 'wb') as w:
        w.write(port_music.stereo_wav(l, r))
    return n / 44100, block, gain


def toml_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def names(disc):
    """the disc's executable and overlays, and the longest music list in them"""
    blobs = [disc.read(n) for n, (_, s) in disc.files.items()
             if s < 8 << 20 and (n.startswith(EXECUTABLES) or n.startswith('OVL'))]
    music = []
    for b in blobs:
        m = music_list(b)
        if len(m) > len(music):
            music = m
    return blobs, music


def check(src):
    """(folder, title) of a disc (.iso or folder) of a game in SERIALS or GAMES; None for any other"""
    disc = Folder(src) if os.path.isdir(src) else Iso(src)
    if not any(n in disc.files for n in ARCHIVES):
        return None
    for n in disc.files:
        if n in SERIALS:
            return SERIALS[n]
    blobs, music = names(disc)
    if music:
        return GAMES.get(music[0][2])
    if 'LINKBGM.IDX' not in disc.files:
        return None
    count = struct.unpack_from('<I', disc.read('LINKBGM.IDX'), 4)[0]
    places = next((p for p in (place_table(b, count) for b in blobs) if p), None)
    return GAMES.get(places[(entry_tracks(blobs, count) or [0])[0]][1]) if places else None


def open_music(src):
    """a disc's or a bare archive's music: (file it is in, its offset, size, disc or None, the tracks' sector starts and
    one past the last); SystemExit with the reason if it isn't music this reads"""
    starts = None
    if src.lower().endswith(('.bns', '.bin')) and os.path.isfile(src) and not isinstance(open_image(src), Raw):
        base, size, disc = 0, os.path.getsize(src), None
        if os.path.isfile(os.path.splitext(src)[0] + '.IDX'):
            disc = Folder(os.path.dirname(os.path.abspath(src)))
    else:
        disc = Folder(src) if os.path.isdir(src) else Iso(src)
        name = next((n for n in ARCHIVES if n in disc.files), None)
        if not name:
            raise SystemExit(f'{os.path.basename(src)} has no BGM.BNS or LINKBGM.BIN.')
        lba, size = disc.files[name]
        base = lba * 2048
        if os.path.isdir(src):
            src = disc.path[name]
    if disc and 'LINKBGM.BIN' in disc.files and 'LINKBGM.IDX' in disc.files:
        starts = index_tracks(disc.read('LINKBGM.IDX'), size)
    with open_image(src) as f:
        if not starts:
            starts = tracks(f, base, size)
        for t, s in enumerate(starts[:-1]):
            f.seek(base + s * 2048)
            hs, rate, ch, il, end, loop = struct.unpack('<6I', f.read(24))
            if hs != 0x800 or ch != 2 or il != 0x10 or rate not in RATES or loop >= end \
                    or 0x800 + end * 32 > (starts[t + 1] - s) * 2048:
                raise SystemExit(f'Track {t + 1} of its music is not in the PS2 Musou format.')
    return src, base, size, disc, starts


def track_list(disc, starts, say=lambda *a: None):
    """([(number, place, title)], each one's track, how many have the game's own title)"""
    blobs, music = names(disc) if disc else ([], [])
    count, order = len(starts) - 1, None
    if len(music) != count:
        music, order = numbered_list(blobs, starts)
        if not music:
            music, order = sound_test(blobs, starts)
        if not music:
            music, order = record_list(blobs, starts)
    places = [] if music else next((p for p in (place_table(b, count) for b in blobs) if p), [])
    if places:   # in track order: listed in the game's order, numbered by it
        order = entry_tracks(blobs, count) or list(range(count))
        music = [(k + 1, *places[t]) for k, t in enumerate(order)]
    say(f'{count} tracks' + (f'; music list of {len(music)}' if music else '; no music list (numbered)'))
    if music and len(music) == count and not order:
        order = entry_tracks(blobs, count)
        if not order and music[0][2] not in GAMES:   # a title on the wrong track is worse than a number
            say('  the list does not say which track is which: numbered')
            music = []
    named = len(music) if music else 0
    if order and len(order) < count:   # tracks the game's own list leaves out
        rest = [t for t in range(count) if t not in order]
        music += [(len(music) + 1 + k, 'not in the game\'s list', f'Track {t + 1:02}') for k, t in enumerate(rest)]
        order += rest
    if len(music) != count:
        music = [(t + 1, '', f'Track {t + 1:02}') for t in range(count)]
        order, named = None, 0
    return music, order or list(range(count)), named


def main(argv, say=print):
    opts = {}
    for flag in ('--folder', '--game'):
        if flag in argv:
            k = argv.index(flag)
            opts[flag] = argv[k + 1]
            argv = argv[:k] + argv[k + 2:]
    level = '--keep-volume' not in argv
    argv = [a for a in argv if a != '--keep-volume']
    if len(argv) != 2:
        print(__doc__)
        return 2
    src, game = argv
    src, base, size, disc, starts = open_music(src)
    known = next((SERIALS[n] for n in disc.files if n in SERIALS), None) if disc else None
    count = len(starts) - 1
    if starts[-1] * 2048 < size:
        say(f'only its first {count} tracks: what follows them is not in this format')
    music, order, _ = track_list(disc, starts, say)
    first = music[0][2]
    folder, title = known or GAMES.get(first, ('ps2_music', 'PS2 music'))
    folder, title = opts.get('--folder', folder), opts.get('--game', title)
    english = PLACES_EN.get(first, {})
    out = os.path.join(game, 'music', folder)
    os.makedirs(out, exist_ok=True)
    jobs = [(src, base, starts, t, os.path.join(out, f'{t:02}.wav'), level) for t in range(count)]
    say(f'converting {count} tracks into {out} ...')
    with concurrent.futures.ProcessPoolExecutor(max_workers=workers()) as ex:
        done = list(ex.map(convert, jobs))
    lines = [f'# {title}: from your disc by tools\\music\\import_ps2_music.py, for DW3\'s Battle music (number, title,',
             '# where it plays in that game; loop = the loop start, in 64-sample blocks)', f'game = {toml_str(title)}', '']
    for (num, place, name), track in zip(music, order):
        secs, block, gain = done[track]
        where = english.get(num, place)
        lines += ['[[track]]', f'file = "{track:02}.wav"', f'number = {num}', f'title = {toml_str(name)}',
                  f'where = {toml_str(where)}', f'loop = {block}', '']
        say(f'  {num:2}. {name} ({where}): {track:02}.wav, {secs:.0f} s, loop at {block * 64 / 44100:.1f} s'
            + (f', raised {gain:.1f} dB' if gain else ''))
    with open(os.path.join(out, 'tracks.toml'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    say(f'{title}: {out}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
