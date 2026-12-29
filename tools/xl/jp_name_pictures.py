r"""The battle's names in Japanese for the Japanese pack (lang\japanese\name_us.tm2, served for d:\media\name_us.tm2 with
the LANGUAGE row's 日本語: src/game/xl_mode.cpp).

The US program draws every name on the name plates, the labels over the units and the target panel from
media\name_us.tm2 (1024 x 640, 4-bit: 128 x 24 cells, 8 a row; two names a cell, each in 2 bits: CLUT 0 shows bits
0-1, CLUT 1 bits 2-3; name n in cell n / 2, its low bits when n is even), by the officer name number (the table at
0x237568: 256 English names, then the same names in Shift-JIS). The Japanese program has no such picture: it draws
names as kanji text. Here each name's cell gets its Japanese name, drawn with the game's own font (media\KANJI.TM2:
24 x 24 2-bit glyphs, two a 4-bit pixel, 42 pairs a row, a glyph's slot its code's index in the sorted table at
0x222E60), scaled to the US letters' height, narrowed where it is wider than the cell. A code the font lacks is drawn
with MS Gothic.

Below the names (from line 384) the picture holds Unit Info's side headers (cells 94.25 wide, 10 a row, CLUT 0 / 1 as
the names): their Japanese names, the same way."""
import os
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFont

NAMES_VA, NAMES_N = 0x237568, 256
FONT_VA, FONT_N = 0x222E60, 2128
CELL_W, CELL_H = 128, 24
GLYPH = 24
# the kanji in a cell: the font's own 24 x 24 glyphs, copied as they are (17 high, scaled and drawn larger again,
# looked blurry: the user 18 Nov); src/game/jp_names.cpp draws each place's cells at the Japanese program's size
HEIGHT = 24
TOP = 0
# the target panel's leader with 軍団: the panel draws that line at about 0.77 of its cell's height; the PS2
# release's line is kanji 18 wide and 15.5 high (the user's captures, 18 Nov): glyphs 18 x 20 in the cell
LEADER_HEIGHT, LEADER_WIDTH = 20, 18
SIDE_Y, SIDE_STEP, SIDE_W = 384, 94.25, 94
# (cell, layer): the side headers' Japanese (the US picture: Han Wei Shu - Nanman Sun Jian Sun Quan Guan Yu Yuan Shao
# Liu Biao Bandits / Pirates; Allies Wu - Turbans Cao Cao Sun Ce Liu Bei Dong Zhuo Zhang Xiu Liu Zhang Rogues)
SIDES = {(0, 0): '討伐軍', (1, 0): '魏軍', (2, 0): '蜀軍', (3, 0): '南蛮軍', (4, 0): '孫堅軍', (5, 0): '孫権軍',
         (6, 0): '関羽軍', (7, 0): '袁紹軍', (8, 0): '劉表軍', (9, 0): '盗賊', (10, 0): '海賊',
         (0, 1): '連合軍', (1, 1): '呉軍', (2, 1): '黄巾党', (3, 1): '曹操軍', (4, 1): '孫策軍', (5, 1): '劉備軍',
         (6, 1): '董卓軍', (7, 1): '張繍軍', (8, 1): '劉璋軍', (9, 1): '山賊'}
# The target panel's line of the unit's leader: the Japanese program writes the leader's name and 軍団 after it (its
# 0x59444: the name's glyphs, then the glyphs of 0x8C52 and 0x9263). The US one draws the name's cell there, the cell
# every other place draws too, so the name with 軍団 is a cell of its own: lang\japanese\name_leaders.bin holds them all
# ("JPLD", u32 names, u32 width, u32 height, then each name's cell, a 2-bit level a byte), and src/game/jp_names.cpp
# writes the leaders shown into the picture's spare cells as they come.
LEADER_SUFFIX = '軍団'
# A name's reading (furigana) over it where the US program draws the name from this picture (Unit Info's leader):
# the Japanese program writes it in 12 x 12 kana; lang\japanese\name_readings.bin holds each name's reading as a
# cell ("JPRC", as name_leaders.bin), the kana READING_HEIGHT high and centred, drawn at 0.75 by
# src/game/jp_names.cpp
READING_HEIGHT = 16
# Unit Info's lists and officers (20 x 20 kanji in the Japanese program): each name drawn 20 x 20 in a cell of its own
# (lang\japanese\name_small.bin, "JPSM", as name_leaders.bin; the glyphs 2 down), shown 1:1 by src/game/jp_names.cpp
# (the 24 x 24 cell drawn at 20 looked pixelated: the user 18 Nov)
SMALL = 20
# a fixed cell (name number 287: row 17, past the side headers, below the spare cells): 人, which
# src/game/jp_names.cpp draws after the results' bodyguard count
PERSON_CELL = 287


def _tim2(d):
    o = 0x10
    tot, clut, img, hdr, ncol, fmt, nmip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o)
    if (w, h, it) != (1024, 640, 4):
        raise ValueError('not the 1024 x 640 4-bit picture')
    p0 = o + hdr
    pix = np.frombuffer(bytes(d[p0:p0 + img]), np.uint8)
    return p0, img, np.stack([pix & 15, pix >> 4], 1).reshape(h, w).copy()


def _va(x, va):
    base = struct.unpack_from('<I', x, 0x104)[0]
    n, sh = struct.unpack_from('<II', x, 0x11C)
    for i in range(n):
        f, v, vs, ra, rs = struct.unpack_from('<5I', x, sh - base + 56 * i)
        if v <= va < v + rs:
            return ra + va - v
    return None


def build(us_xbe, font_tm2, names_tm2, readings=None, names=None, letter=None, sides=None, suffix=None, person=None):
    """the Japanese name picture (bytes), how many names were drawn, ..., the leader, reading and 20 x 20 cells.
    Another language's (한국어: tools\\xl\\kr_base.py): names (256 str, or None), letter (a character -> its 24 x 24
    glyph, 0-255), sides (as SIDES), suffix (as LEADER_SUFFIX), person (as 人)"""
    codes = list(struct.unpack_from(f'<{FONT_N}I', us_xbe, _va(us_xbe, FONT_VA)))
    slot = {c: i for i, c in enumerate(codes)}
    _, _, font = _tim2(font_tm2)
    d = bytearray(names_tm2)
    p0, img, ind = _tim2(d)
    gothic = ImageFont.truetype(os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'msgothic.ttc'), 22)
    missing = set()

    def glyph(b):   # a character's Shift-JIS bytes: 24 x 24 floats 0-255
        if isinstance(b, str):
            return letter(b)
        code = (b[0] << 8 | b[1]) if len(b) == 2 else 0x821F + b[0] if b.isdigit() else None
        s = slot.get(code)
        if s is None:
            ch = b.decode('cp932', 'replace')
            missing.add(ch)
            im = Image.new('L', (GLYPH, GLYPH), 0)
            ImageDraw.Draw(im).text((1, 1), ch, fill=255, font=gothic)
            return np.array(im, np.float32)
        p = s // 2
        a = font[(p // 42) * GLYPH:(p // 42 + 1) * GLYPH, (p % 42) * GLYPH:(p % 42 + 1) * GLYPH]
        return (((a >> 2) & 3) if s & 1 else (a & 3)).astype(np.float32) * 85

    def chars(b):   # Shift-JIS bytes, character by character
        if isinstance(b, str):
            return list(b)
        out, i = [], 0
        while i < len(b):
            n = 2 if (0x81 <= b[i] <= 0x9F or 0xE0 <= b[i] <= 0xFC) and i + 1 < len(b) else 1
            out.append(b[i:i + n])
            i += n
        return out

    def text(t, room, height=HEIGHT, width=None):   # the line (Shift-JIS bytes), height high, glyphs width wide
        row = np.hstack([glyph(c) for c in chars(t)])
        w = max(1, round(row.shape[1] * (width or height) / GLYPH))
        if height == GLYPH and w <= room:   # (the font's glyphs as they are)
            return row
        return np.array(Image.fromarray(row.astype(np.uint8)).resize((min(w, room), height), Image.LANCZOS),
                        np.float32)

    def put(blk, layer, a, x0):
        c = np.zeros(blk.shape, np.float32)
        top = (CELL_H - a.shape[0]) // 2 if a.shape[0] < CELL_H else TOP
        c[top:top + a.shape[0], x0:x0 + a.shape[1]] = a
        lv = np.clip(np.rint(c / 255 * 3), 0, 3).astype(np.uint8)
        blk[:] = (blk & 0x3) | (lv << 2) if layer else (blk & 0xC) | lv
    drawn = 0
    leaders = bytearray(NAMES_N * CELL_W * CELL_H)   # each name + 軍団, 2-bit levels a byte (see LEADERS)
    reads = bytearray(NAMES_N * CELL_W * CELL_H)     # each name's reading (see READING_HEIGHT)
    small = bytearray(NAMES_N * CELL_W * CELL_H)     # each name at 20 x 20 (see SMALL)
    for n in range(NAMES_N):
        p = struct.unpack_from('<I', us_xbe, _va(us_xbe, NAMES_VA + 4 * (n + NAMES_N)))[0]
        q = _va(us_xbe, p) if p else None
        if q is None:
            continue
        jp = us_xbe[q:us_xbe.find(b'\0', q)] if names is None else names[n]
        if not jp:
            continue
        cx, cy = (n // 2) % (1024 // CELL_W) * CELL_W, (n // 2) // (1024 // CELL_W) * CELL_H
        put(ind[cy:cy + CELL_H, cx:cx + CELL_W], n & 1, text(jp, CELL_W - 2), 1)
        cell = np.zeros((CELL_H, CELL_W), np.uint8)
        put(cell, 0, text(jp + (suffix if names is not None else LEADER_SUFFIX.encode('cp932')), CELL_W - 2,
                          LEADER_HEIGHT, LEADER_WIDTH), 1)
        leaders[n * CELL_W * CELL_H:(n + 1) * CELL_W * CELL_H] = cell.tobytes()
        cell = np.zeros((CELL_H, CELL_W), np.uint8)
        put(cell, 0, text(jp, CELL_W - 2, SMALL, SMALL), 1)
        small[n * CELL_W * CELL_H:(n + 1) * CELL_W * CELL_H] = cell.tobytes()
        r = (readings or {}).get(jp)
        if r:
            a = text(r, CELL_W - 2, READING_HEIGHT)
            cell = np.zeros((CELL_H, CELL_W), np.uint8)
            put(cell, 0, a, (CELL_W - a.shape[1]) // 2)
            reads[n * CELL_W * CELL_H:(n + 1) * CELL_W * CELL_H] = cell.tobytes()
        drawn += 1
    leaders = b'JPLD' + struct.pack('<3I', NAMES_N, CELL_W, CELL_H) + bytes(leaders)
    reads = b'JPRC' + struct.pack('<3I', NAMES_N, CELL_W, CELL_H) + bytes(reads)
    small = b'JPSM' + struct.pack('<3I', NAMES_N, CELL_W, CELL_H) + bytes(small)
    for (i, layer), t in (sides or SIDES).items():
        cx, cy = int(round((i % 10) * SIDE_STEP)), SIDE_Y + (i // 10) * CELL_H
        if cx:   # (the US letters can start a column before the rounded cell)
            edge = ind[cy:cy + CELL_H, cx - 1:cx]
            edge[:] = edge & 0x3 if layer else edge & 0xC
        put(ind[cy:cy + CELL_H, cx:cx + SIDE_W], layer, text(t if sides else t.encode('cp932'), SIDE_W - 2), 1)
    pc = PERSON_CELL // 2   # (人, drawn after a count where the US program's draw has room for the digit only)
    cx, cy = pc % (1024 // CELL_W) * CELL_W, pc // (1024 // CELL_W) * CELL_H
    put(ind[cy:cy + CELL_H, cx:cx + CELL_W], PERSON_CELL & 1, text(person or '人'.encode('cp932'), CELL_W - 2), 1)
    d[p0:p0 + img] = (ind[:, 0::2] | (ind[:, 1::2] << 4)).astype(np.uint8).tobytes()
    return bytes(d), drawn, sorted(missing), ind, leaders, reads, small
