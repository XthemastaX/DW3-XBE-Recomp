r"""The name editor in Chinese characters for 中文 PS2 / 中文 RE (lang\<pack>\xlm: name_lists.bin, random_names.bin,
opt_body.bin; src/game/xl_options.cpp's kana page, which a slot pack with 53 lists gets in Moushouden's layout).

Moushouden's kana page as it is laid out: its keyboard picture (LINKDAT2 2032 #0, 384 x 220: the keys, then the same
lit) with the kana taken out and the 37 注音 symbols in the kana cells, row by row (ㄅㄆㄇㄈㄉ | ㄊㄋㄌㄍㄎ ...; its four
empty cells kept empty), its last column 姓氏 / 英數 / 記號 / 空白 / 決定. A symbol's key opens the characters read with
it first (the pack's font's 2128 table characters: tools\xl\zh_readings.py, Unihan's readings), by reading, tone and
strokes; 姓氏 the officers' and the random names' surnames; 英數 the digits and letters; 記號 the marks. Lists:
"XLNL", u32 53, per list u16 rows, u16 0, rows x 16 u16 codes (0x8140 blank), in Moushouden's numbering (cell (c, r):
25 (c / 5) + 5 r + c % 5; 50-52 the last column's first three).
□ ランダム's names: Moushouden's table (xl\runan\jp\random_names.bin: its 513 names, its ranges) put to Chinese
(the Remaster's EBGRandomNameID and the other names it has, kanji names in their Traditional forms)."""
import os
import re
import struct
import sys
import unicodedata

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

BOPOMOFO = 'ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦㄧㄨㄩ'
# the cells (c, r) of the 37 symbols: row by row over Moushouden's 10 x 5 kana cells, its four gaps left out
GAPS = {(6, 2), (8, 2), (6, 4), (8, 4)}
CELLS = [(c, r) for r in range(5) for c in range(10) if (c, r) not in GAPS][:len(BOPOMOFO)]
LAST = ['姓氏', '英數', '記號', '空白', '決定']   # (the last column, rows 0-4)
INITIALS = [('zh', 'ㄓ'), ('ch', 'ㄔ'), ('sh', 'ㄕ'), ('b', 'ㄅ'), ('p', 'ㄆ'), ('m', 'ㄇ'), ('f', 'ㄈ'), ('d', 'ㄉ'),
            ('t', 'ㄊ'), ('n', 'ㄋ'), ('l', 'ㄌ'), ('g', 'ㄍ'), ('k', 'ㄎ'), ('h', 'ㄏ'), ('j', 'ㄐ'), ('q', 'ㄑ'),
            ('x', 'ㄒ'), ('r', 'ㄖ'), ('z', 'ㄗ'), ('c', 'ㄘ'), ('s', 'ㄙ')]
FINALS = [('ang', 'ㄤ'), ('eng', 'ㄥ'), ('ai', 'ㄞ'), ('ei', 'ㄟ'), ('ao', 'ㄠ'), ('ou', 'ㄡ'), ('an', 'ㄢ'),
          ('en', 'ㄣ'), ('er', 'ㄦ'), ('a', 'ㄚ'), ('o', 'ㄛ'), ('e', 'ㄜ'), ('ê', 'ㄝ')]
MARKS = '、。，！？～…「」『』（）：；．－＾ー◎▽★αβγω∞≦≧'


def plain(py):
    """pinyin without its tone mark: (letters, tone 1-5)"""
    tone = 5
    out = ''
    for ch in unicodedata.normalize('NFD', py):
        if ch in '̄́̌̀':
            tone = {'̄': 1, '́': 2, '̌': 3, '̀': 4}[ch]
        elif ch == '̈':
            out = out[:-1] + 'v' if out.endswith('u') else out
        else:
            out += ch
    return out.replace('ü', 'v'), tone


def first_symbol(py):
    """the 注音 symbol a reading starts with"""
    s, _ = plain(py)
    for p, b in INITIALS:
        if s.startswith(p):
            return b
    if s.startswith('yu') or s.startswith('yv') or s.startswith('v'):
        return 'ㄩ'
    if s.startswith('y') or s.startswith('i'):
        return 'ㄧ'
    if s.startswith('w') or s.startswith('u'):
        return 'ㄨ'
    for p, b in FINALS:
        if s.startswith(p):
            return b
    return None


def font_codes(out_pack):
    """the codes of the pack's font table (font.bin: the 2128 a name may use)"""
    d = open(os.path.join(out_pack, 'font.bin'), 'rb').read()
    return {c for c in struct.unpack_from('<%dI' % (len(d) // 4), d) if c != 0xFFFFFFFF}


def lists(codec, codes, surnames):
    """the 53 lists, Moushouden's numbering"""
    import zh_readings
    R = zh_readings.READINGS
    by = {b: [] for b in BOPOMOFO}
    for ch, (py, strokes) in R.items():
        c = codec.code(ch)
        if c is None or c not in codes:
            continue
        b = first_symbol(py)
        if b:
            s, tone = plain(py)
            by[b].append(((s, tone, strokes, ch), c))
    L = [[] for _ in range(53)]
    for b, (col, row) in zip(BOPOMOFO, CELLS):
        L[25 * (col // 5) + 5 * row + col % 5] = [c for _, c in sorted(by[b])]
    sur = sorted((ch for ch in surnames if ch in R and codec.code(ch) in codes),
                 key=lambda ch: (plain(R[ch][0]), R[ch][1]))
    L[50] = [codec.code(ch) for ch in sur]
    alnum = []
    for ch in '０１２３４５６７８９ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚ':
        c = codec.code(ch)
        if c is not None:
            alnum.append(c)
    L[51] = alnum
    L[52] = [c for c in (codec.code(ch) for ch in MARKS) if c is not None]
    return L


def lists_bin(L):
    out = b'XLNL' + struct.pack('<I', len(L))
    for l in L:
        rows = (len(l) + 15) // 16
        codes = list(l) + [0x8140] * (rows * 16 - len(l))
        out += struct.pack('<HH', rows, 0) + struct.pack('<%dH' % len(codes), *codes)
    return out


# ---- □ ランダム's names ----------------------------------------------------------------------------------------------
# Moushouden's 513 (units 0-144: 0-50 bare words, 51-144 the Remaster's EBGRandomTeamNameID 0-93; members 145-512: its
# EBGRandomNameID 0-367), the Remaster's zh-Hant where it has the slot (its own wording: 討魔隊 驅魔隊, the
# katakana names put to Chinese), else the Japanese in Traditional forms (KYUJI; a bare word as its 隊's
# Remaster wording without 隊). The Remaster dropped the 卍 units: ★ in its place.
KYUJI = {'気': '氣', '焼': '燒', '関': '關', '黄': '黃', '呉': '吳', '蛮': '蠻', '戦': '戰', '猫': '貓', '国': '國',
         '卍': '★'}
TEAM0, MEMBER0 = 51, 145


def random_names(loc, jp_bin):
    """[(Chinese name)] in Moushouden's order, and its header (starts, counts)"""
    from movie_subs import locres
    ja = locres(os.path.join(loc, 'ja-JP', 'Game.locres'))
    zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
    d = open(jp_bin, 'rb').read()
    n, = struct.unpack_from('<I', d, 4)
    starts, counts = struct.unpack_from('<4I', d, 8), struct.unpack_from('<4I', d, 24)
    offs = struct.unpack_from('<%dI' % n, d, 40)
    jp = [d[o:d.index(b'\0', o)].decode('cp932') for o in offs]
    team = {ja[k]: zh[k] for k in ja if k[0] == 'EBGRandomTeamNameID' and not zh[k].startswith('BGRandom')}

    def slot(table, i):
        k = (table, '%s_%03d' % (table[1:], i))
        z = zh.get(k)
        return None if z is None or z.startswith(k[1][:8]) else z

    def kyuji(s):
        return ''.join(KYUJI.get(ch, ch) for ch in s.replace('チーム', '小隊'))

    names = []
    for i, s in enumerate(jp):
        z = None
        if i >= MEMBER0:
            z = slot('EBGRandomNameID', i - MEMBER0)
        elif i >= TEAM0:
            z = slot('EBGRandomTeamNameID', i - TEAM0)
        elif s + '隊' in team:
            z = team[s + '隊'][:-1]
        names.append(z or kyuji(s))
    return names, starts, counts


def random_bin(codec, names, starts, counts):
    enc = [codec.encode(s) + bytes(1) for s in names]
    n = len(enc)
    at, offs = 8 + 32 + 4 * n, []
    for e in enc:
        offs.append(at)
        at += len(e)
    return (b'XLRN' + struct.pack('<I', n) + struct.pack('<4I', *starts) + struct.pack('<4I', *counts)
            + struct.pack('<%dI' % n, *offs) + b''.join(enc))


def surnames(loc, names):
    """姓氏's characters: the officers' (the Remaster's EDispNameID, not its soldiers') and the member names' first characters (both of a
    two-character surname's)"""
    from movie_subs import locres
    zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
    two = ('夏侯', '諸葛', '司馬', '公孫', '太史', '毌丘', '毋丘', '皇甫', '司徒', '令狐', '上官', '歐陽')
    out = []
    officers = [zh[k] for k in sorted(zh) if k[0] == 'EDispNameID' and not k[1][-3:].isdigit()]
    for s in officers + names[MEMBER0:]:
        s = s.strip()
        if not s or not all('\u4e00' <= ch <= '\u9fff' for ch in s):
            continue
        out += list(s[:2]) if s[:2] in two else [s[0]]
    return list(dict.fromkeys(out))


# ---- the keyboard (Moushouden's 2032 #0 with the 注音 symbols) --------------------------------------------------------
FONT = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'msjhbd.ttc')


def cell_box(c, r):
    """(y0, x0, y1, x1) of key (c, r) in the picture's top half"""
    if c == 10:
        return 22 * r, 288, 22 * r + 22, 384
    x = 24 * c if c < 5 else 144 + 24 * (c - 5)
    return 22 * r, x, 22 * r + 22, x + 24


def keyboard(t):
    """Moushouden's keyboard TIM2 (384 x 220, 8-bit) with the 注音 symbols and the last column in Chinese"""
    import cv2
    from PIL import Image, ImageDraw, ImageFont
    from scipy import ndimage
    from zh_xl_pictures import Pic, _lum
    P = Pic(t)
    assert (P.w, P.h) == (384, 220), (P.w, P.h)
    a = P.rgba()
    L = _lum(a)
    halves = [a[:110].copy(), a[110:].copy()]
    letters = [L[:110] > 0.4, L[110:] > 0.4]
    gap_cells = [cell_box(c, r) for c, r in GAPS]
    for g in gap_cells:   # (the lit gaps' squares: no letters there)
        letters[1][g[0]:g[2], g[1]:g[3]] = False
    # each half's letters' colours row by row (y in the key), their dark edge, the lit half's glow
    def rows_of(h, m):
        rows = np.zeros((22, 4), np.float32)
        ys = np.arange(110) % 22
        for y in range(22):
            px = h[m & (ys[:, None] == y)]
            rows[y] = np.median(px, 0) if len(px) else rows[y - 1]
        rows[:, 3] = 1
        return rows
    fills = [rows_of(halves[k], letters[k]) for k in range(2)]
    edge = ndimage.binary_dilation(letters[0], iterations=1) & ~letters[0]
    edge_c = np.median(halves[0][edge], 0)
    ring = ndimage.binary_dilation(letters[1], iterations=4) & ~ndimage.binary_dilation(letters[1], iterations=2)
    lit = halves[1][ring]
    glow_c = np.median(lit[lit[:, 0] + lit[:, 1] - 2 * lit[:, 2] > 0.15], 0)
    # the kana and words out of both halves
    keep = [halves[1][g[0]:g[2], g[1]:g[3]].copy() for g in gap_cells]
    for k, grow in ((0, 3), (1, 6)):
        m = ndimage.binary_dilation(letters[k], iterations=grow).astype(np.uint8)
        rgb = (np.clip(halves[k][..., :3], 0, 1) * 255).astype(np.uint8)
        halves[k][..., :3] = cv2.inpaint(rgb, m, 4, cv2.INPAINT_TELEA).astype(np.float32) / 255
        halves[k][..., 3] = 1
    for g, px in zip(gap_cells, keep):
        halves[1][g[0]:g[2], g[1]:g[3]] = px
    # the kana's ink: its height, its centre in the key
    ys, xs = np.nonzero(letters[0][:22, :120])
    H = int(ys.max() - ys.min() + 1)
    cy = (ys.min() + ys.max()) / 2

    S = 4   # (drawn 4x, then reduced)
    probe = Image.new('L', (200, 200))
    ImageDraw.Draw(probe).text((100, 100), 'ㄅ', fill=255, font=ImageFont.truetype(FONT, 100), anchor='mm')
    pb = np.nonzero(np.array(probe).any(1))[0]
    size = 100 * H / (pb.max() - pb.min() + 1)

    def ink(s, box, align='center'):
        """s's ink (0-1) in the top half's frame, drawn in box"""
        y0, x0, y1, x1 = box
        w, h = (x1 - x0) * S, (y1 - y0) * S
        im = Image.new('L', (w, h))
        fnt = ImageFont.truetype(FONT, int(round(size * S)))
        y = (cy + 0.5) * S
        if align == 'center':
            ImageDraw.Draw(im).text((w / 2, y), s, fill=255, font=fnt, anchor='mm')
        else:
            bb = ImageDraw.Draw(im).textbbox((0, 0), s, font=fnt, anchor='lm')
            tw = bb[2] - bb[0]
            x = w - tw - 4 * S if align == 'right' else 4 * S
            ImageDraw.Draw(im).text((x - bb[0], y), s, fill=255, font=fnt, anchor='lm')
        g = np.array(im.resize((x1 - x0, y1 - y0), Image.LANCZOS), np.float32) / 255
        out = np.zeros((110, 384), np.float32)
        out[y0:y1, x0:x1] = g
        return out

    canvas = np.zeros((110, 384), np.float32)
    for b, (c, r) in zip(BOPOMOFO, CELLS):
        canvas = np.maximum(canvas, ink(b, cell_box(c, r)))
    for r, (w, al) in enumerate(zip(LAST, ('right', 'right', 'right', 'left', 'right'))):
        canvas = np.maximum(canvas, ink(w, cell_box(10, r), al))
    edge_m = np.clip(ndimage.grey_dilation(canvas, size=(3, 3)), 0, 1)
    glow_m = np.clip(ndimage.gaussian_filter(ndimage.grey_dilation(canvas, size=(7, 7)), 1.0) * 1.2, 0, 1)
    ys = (np.arange(110) % 22)
    for k in range(2):
        h = halves[k]
        if k:
            g = glow_m[..., None] * 0.85
            h[..., :3] = h[..., :3] * (1 - g) + glow_c[None, None, :3] * g
        e = edge_m[..., None]
        h[..., :3] = h[..., :3] * (1 - e) + edge_c[None, None, :3] * e
        m = canvas[..., None]
        h[..., :3] = h[..., :3] * (1 - m) + fills[k][ys][:, None, :3] * m
    # the empty keys (row 4, the last of row 3): lit as the gaps are
    used = set(CELLS) | GAPS
    for c in range(10):
        for r in range(5):
            if (c, r) not in used:
                y0, x0, y1, x1 = cell_box(c, r)
                halves[1][y0:y1, x0:x1] = keep[0]
    P.put((0, 0, 220, 384), np.concatenate(halves, 0))
    return bytes(P.t)


def keyboard_body(body):
    """opt_body.bin (make_options' pack: u32 n, n x (offset, size)) with entry 0 the 注音 keyboard"""
    import make_options as MOP
    n, = struct.unpack_from('<I', body, 0)
    files = [body[o:o + s] for o, s in (struct.unpack_from('<II', body, 4 + 8 * i) for i in range(n))]
    files[0] = keyboard(files[0])
    return MOP.pack(files)


def main(out, codec, names, starts, counts, loc):
    """name_lists.bin and random_names.bin into out (the pack's xlm; its font.bin one level up)"""
    codes = font_codes(os.path.dirname(os.path.normpath(out)))
    L = lists(codec, codes, surnames(loc, names))
    open(os.path.join(out, 'name_lists.bin'), 'wb').write(lists_bin(L))
    open(os.path.join(out, 'random_names.bin'), 'wb').write(random_bin(codec, names, starts, counts))
    n = sum(len(l) for l in L[:50])
    print(f'  name editor: 37 注音 keys ({n} characters), 姓氏 {len(L[50])}, 英數 {len(L[51])}, 記號 {len(L[52])}; '
          f'{len(names)} random names')
