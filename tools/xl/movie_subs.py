r"""Movie subtitles in Japanese and Korean from Dynasty Warriors 3: Complete Edition Remastered (the player's own
copy: its localization exported, Content\Localization\Game\<culture>\Game.locres), as file 94 for the language
packs (src/game/xl_ru_nan.cpp: a pack that serves file 94 with a movie's lines has it drawn in the Japanese form).

The Remaster's movie subtitles (namespace EPRMLabel, keys PRMss_gg_ll: stage ss, group gg (00 the base game's movie,
01 on XL's), line ll) are the PS2 XL disc's English subtitle file (LINKDAT2 2021: lines 0-72 the Xbox's base movies',
73-170 XL's) retouched: a word or punctuation changed, a line split or joined, a line added where the movie had none.
Each Remaster group is paired with one of 2021's (the best average likeness, one to one), and their lines aligned
in order (one to one, or two of one side to one of the other); a Remaster line the PS2 never timed is left out.
The game's file 95 (the XL overlay's: the Xbox's 73 lines, then XL's from 2021 in its own order,
tools\xl\port_musou_battles.py) gives each line's frames and place, so the language's file has the same lines at the
same indices:
  - Japanese (日本語, the Japanese pack): the Xbox's own Japanese for lines 0-72 (file 94), the Remaster's for XL's
  - Korean (한국어, the Korean menus): the Remaster's Korean for every line, in the Korean pack's codes

    py -3 movie_subs.py <Remaster Localization\Game folder>        (prints the alignment)"""
import collections
import difflib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
import arch
import subtitles

SUBS_EN, SUBS_JA, XL_SUBS = 95, 94, 2021
BASE_LINES = 73
LOCRES_MAGIC = bytes.fromhex('0E147475674A03FC4A15909DC3377F1B')


def locres(path):
    """an Unreal .locres (versions 0-3): {(namespace, key): text}"""
    d = open(path, 'rb').read()
    o = 0

    def u32():
        nonlocal o
        v, = struct.unpack_from('<I', d, o)
        o += 4
        return v

    def fstr():
        nonlocal o
        ln, = struct.unpack_from('<i', d, o)
        o += 4
        if ln < 0:
            s = d[o:o - 2 * ln].decode('utf-16-le')
            o += -2 * ln
        else:
            s = d[o:o + ln].decode('utf-8', 'replace')
            o += ln
        return s.rstrip('\0')
    ver = 0
    if d[:16] == LOCRES_MAGIC:
        ver, o = d[16], 17
    strings = None
    if ver >= 1:
        off, = struct.unpack_from('<q', d, o)
        o += 8
        keep, o = o, off
        strings = []
        for _ in range(u32()):
            strings.append(fstr())
            if ver >= 2:
                u32()
        o = keep
    if ver >= 2:
        u32()
    out = {}
    for _ in range(u32()):
        if ver >= 2:
            u32()
        ns = fstr()
        for _ in range(u32()):
            if ver >= 2:
                u32()
            key = fstr()
            u32()
            if ver >= 1:
                i, = struct.unpack_from('<i', d, o)
                o += 4
                out[(ns, key)] = strings[i]
            else:
                out[(ns, key)] = fstr()
    return out


def _likeness(a, b):
    return difflib.SequenceMatcher(None, a.lower(), b.lower()).ratio()


def _text(line):
    return line.split(b'\t', 2)[-1].decode('latin-1').replace('\r', '').replace('\n', ' ').strip()


def _align(ev, xt):
    """ev (Remaster) against xt (2021): [(ev indices, xt indices)], steps 1-1, 2-1, 1-2, or one side alone"""
    n, m = len(ev), len(xt)
    best = [[None] * (m + 1) for _ in range(n + 1)]
    back = [[None] * (m + 1) for _ in range(n + 1)]
    best[0][0] = 0.0
    for i in range(n + 1):
        for j in range(m + 1):
            if best[i][j] is None:
                continue
            for di, dj in ((1, 1), (2, 1), (1, 2), (1, 0), (0, 1)):
                if i + di > n or j + dj > m:
                    continue
                s = (_likeness(' '.join(ev[i:i + di]), ' '.join(xt[j:j + dj])) - (0.05 if di + dj > 2 else 0)
                     if di and dj else -0.6)
                if best[i + di][j + dj] is None or best[i][j] + s > best[i + di][j + dj]:
                    best[i + di][j + dj] = best[i][j] + s
                    back[i + di][j + dj] = (di, dj)
    out, i, j = [], n, m
    while i or j:
        di, dj = back[i][j]
        out.append((list(range(i - di, i)), list(range(j - dj, j))))
        i, j = i - di, j - dj
    return out[::-1]


def remaster_lines(loc_dir, cultures):
    """{2021 line index: {culture: text}} from the Remaster's EPRMLabel lines (and a report of what was left out)"""
    loc = {c: locres(os.path.join(loc_dir, c, 'Game.locres')) for c in set(cultures) | {'en-US'}}
    en = loc['en-US']
    xl = subtitles.lines_of(arch.xl().get(XL_SUBS))
    xt = [_text(l) for l in xl]
    xg = subtitles.groups([b'\t'.join(l.split(b'\t', 2)[:2] + [b'']) for l in xl])
    prm = collections.defaultdict(list)
    for (ns, k), v in sorted(en.items()):
        if ns == 'EPRMLabel' and v != k:
            prm[k[:8]].append(k)
    pairs = []
    for g, keys in prm.items():
        ev = [en[('EPRMLabel', k)].replace('\n', ' ') for k in keys]
        for gi, (a, b) in enumerate(xg):
            pairs.append((sum(max(_likeness(v, xt[j]) for j in range(a, b)) for v in ev) / len(ev), g, gi))
    pairs.sort(reverse=True)
    match, used = {}, set()
    for sc, g, gi in pairs:
        if g not in match and gi not in used:
            match[g] = gi
            used.add(gi)
    out, report = {}, []
    for g, keys in prm.items():
        a, b = xg[match[g]]
        ev = [en[('EPRMLabel', k)].replace('\n', ' ') for k in keys]
        for ri, xi in _align(ev, xt[a:b]):
            if not ri or not xi:
                report.append(f'{g}: left out {[keys[i] for i in ri]} / 2021 lines {[a + j for j in xi]}')
                continue
            if len(ri) > 1:   # (lines the Remaster added, which the PS2 never timed: only the matching one)
                xs = ' '.join(xt[a + j] for j in xi)
                kept = max(ri, key=lambda i: _likeness(ev[i], xs))
                report.append(f'{g}: left out {[keys[i] for i in ri if i != kept]} (no PS2 timing)')
                ri = [kept]
            text = {c: ' '.join(loc[c][('EPRMLabel', keys[i])] for i in ri) for c in cultures}
            # (a PS2 line the Remaster splits over two of ours: all of it on the first, the second blank)
            for n_, j in enumerate(xi):
                out[a + j] = text if n_ == 0 else {c: '' for c in cultures}
    return out, report


def game_lines(V=None):
    """the XL overlay's file 95 (the lines the game reads): [(line bytes, 2021 index or None)]"""
    if V is None:
        import port_japanese_text as PJ
        V = PJ.View(arch.XBOX, arch.RUNAN)
    ov = subtitles.lines_of(V.get(SUBS_EN))
    xl = subtitles.lines_of(arch.xl().get(XL_SUBS))
    frames = collections.defaultdict(list)
    for j, l in enumerate(xl):
        frames[tuple(l.split(b'\t')[:2])].append(j)
    out = []
    for i, l in enumerate(ov):
        if i < BASE_LINES:   # (the Xbox's base lines: 2021's first 73, in the same order, some reworded)
            out.append((l, i))
            continue
        js = [j for j in frames.get(tuple(l.split(b'\t')[:2]), []) if j >= BASE_LINES]
        if not js:   # (a line timed otherwise: XL's line with the same words)
            t = _text(l)
            js = [max(range(BASE_LINES, len(xl)), key=lambda j: _likeness(t, _text(xl[j])))]
        out.append((l, js[0]))
    return out


WRAP = 22   # cells a line at most: the Xbox's own Japanese lines are 23 at most, inside the 4:3 movie


def wrap(text, cells, breaks):
    """text broken into lines of at most WRAP cells (cells(s): a string's width; breaks(s, i): a line may end before
    s[i]), each over-long line split where its parts come out most even; its own line breaks kept"""
    out = []
    for seg in text.replace('\r', '').split('\n'):
        todo = [seg.strip()]
        while todo:
            s = todo.pop(0)
            if cells(s) <= WRAP or len(s) < 2:
                out.append(s)
                continue
            spots = [i for i in range(1, len(s)) if breaks(s, i)] or list(range(1, len(s)))
            n = -(-cells(s) // WRAP)   # (lines needed)
            first = min(spots, key=lambda i: (cells(s[:i]) > WRAP, abs(cells(s[:i]) - cells(s) / n)))
            out.append(s[:first].rstrip())
            todo.insert(0, s[first:].lstrip())
    return '\n'.join(x for x in out if x)


def _ja_cells(s):
    return sum(1 if ord(c) > 0x7F else 0.5 for c in s)


def _ja_breaks(s, i):   # (after Japanese punctuation, or a space)
    return s[i - 1] in '、。！？…」）　 ' or s[i] in '　 '


def _ko_cells(s):   # (a space half a cell: src/game/lang_german.cpp Dw3KrKanjiSpace)
    return sum(0.5 if c == ' ' else 1 for c in s)


def _ko_breaks(s, i):   # (at a space)
    return s[i] == ' ' or s[i - 1] == ' '


def build(loc_dir, culture, encode, base_lines=None, V=None):
    """file 94 for one culture: the game's file 95 lines with its text (encode: str -> bytes); base_lines: the
    language's own lines 0-72 (the Xbox's Japanese), else the Remaster's"""
    tr, report = remaster_lines(loc_dir, [culture])
    lines, missing = [], 0
    for i, (l, j) in enumerate(game_lines(V)):
        st, en, x, y = l.split(b'\t')[:4]
        if base_lines is not None and i < BASE_LINES:
            lines.append(base_lines[i])
            continue
        t = tr.get(j, {}).get(culture) if j is not None else None
        if t is None:
            missing += 1
            t = ''
        body = encode(t.replace('\r', '')) if t else b' '
        lines.append(b'\t'.join([st, en, x, y, body]))
    return subtitles.pack(lines), report, missing


# characters the Xbox's font (with XL's added ones) lacks, written otherwise (巳: the Remaster's slip for 已, which the
# font lacks too: the slogan's reading)
JA_FIXES = {'蒼天巳死。黄天当立': '蒼天すでに死す。黄天まさに立つべし', '焦らず': 'あせらず'}


def japanese(loc_dir, V=None):
    """file 94 for 日本語: the Xbox's Japanese for the base movies, the Remaster's for XL's (Shift-JIS)"""
    base = subtitles.lines_of(arch.xbox().get(SUBS_JA))

    def enc(s):
        for a, b in JA_FIXES.items():
            s = s.replace(a, b)
        return wrap(s, _ja_cells, _ja_breaks).encode('cp932', 'replace')
    return build(loc_dir, 'ja-JP', enc, base, V)


def korean(loc_dir, codec, V=None):
    """file 94 for 한국어: the Remaster's Korean for every movie, in the Korean pack's codes (codec: the Korean XL
    menus', tools\\xl\\xl_src.KrSrc's: syllables past the font's are the name editor's, drawn from its glyphs)"""
    def enc(s):   # (its spaces single bytes, half a cell wide as the Korean program draws them)
        lines = wrap(' '.join(s.split(' ')), _ko_cells, _ko_breaks).split('\n')
        return b'\n'.join(b' '.join(codec.encode(w.encode('euc-kr', 'replace')) for w in l.split(' '))
                          for l in lines)
    return build(loc_dir, 'ko-KR', enc, None, V)


def _zh_cells(s):   # (every character a cell: the Chinese packs draw ASCII full-width too)
    return len(s)


def _zh_breaks(s, i):   # (after Chinese punctuation, or a space)
    return s[i - 1] in '，、。！？…」）；：　 ' or s[i] in '　 '


def chinese(loc_dir, codec, V=None):
    """file 94 for 中文 PS2 / 中文 RE: the Remaster's Traditional Chinese for every movie (the base game's over the
    Taiwanese dub too: the user, 2 Dec), in the Chinese packs' codes (codec: tools\\xl\\chinese.py's)"""
    import re

    def enc(s):
        s = re.sub(r'<[^>]*>', '', s)
        return codec.encode_str(wrap(s, _zh_cells, _zh_breaks))
    return build(loc_dir, 'zh-Hant', enc, None, V)


if __name__ == '__main__':
    tr, rep = remaster_lines(sys.argv[1], ['ja-JP', 'ko-KR'])
    print(f'{len(tr)} of 171 PS2 lines with the Remaster\'s text')
    for r in rep:
        print(' ', r)
