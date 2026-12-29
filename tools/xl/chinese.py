r"""Traditional Chinese text for the Xbox's text code: the codec and fonts the two Chinese language packs share
(中文 PS2: tools\xl\port_chinese_ps2.py, the Taiwanese PS2 release with XL from the Remaster; 中文 RE: all from DW3
Complete Edition Remastered). notes\chinese_tw.md has the plan.

The Xbox's text code reads Shift-JIS: a lead byte 0x81-0x9F / 0xE0-0xFC takes the next byte, and each double-byte
code is drawn from the font picture slot its index in the sorted code table gives (VA 0x222E60, 2128 codes, 0x7ED50;
codes past them through src/game/xl_japanese_text.cpp's added codes, slots 2128 on). As the Korean pack does
(tools\xl\korean.py), the Chinese text is re-encoded into Shift-JIS shaped codes the Xbox already reads as
double-byte: character k of CHARS (tools\xl\chinese_chars.py, a fixed list) is lead 0x88 + k // 186, trail
TRAILS[k % 186]. The list's order never changes (characters are only added at its end), so a character has the same
code in both packs and in every build: a name saved with one Chinese pack reads the same with the other.

Two codes the program itself makes keep their Shift-JIS values: the ideographic space 0x8140 (0x7FF38) and the
full-width digits 0x824F-0x8258 (numbers drawn by 0x7F77E); the text's spaces and digits are written as those.
ASCII letters and punctuation become full-width forms (the Xbox's Japanese drawer skips single-byte letters), except
inside colour codes (ESC 'G' n), page timings ("\r" + three digits: 0x600BD reads them with atoi) and printf
specifiers.

Each pack's font (font_tables): the characters its text uses, the ones in program strings (names: the name cache's
own search, 0x7FFB0, sees only the table's 2128) and the most used first in the table, the rest past it
(font_more.bin); glyphs from the Taiwanese disc's KANJI.TM2 (the Xbox's own layout: 1024 x 640, 4-bit, two 2-bit
glyphs a pixel, 42 pairs of 24 x 24 a row) where it has them, else drawn from a TrueType font (render_glyph)."""
import collections
import os
import re
import struct

import numpy as np

TRAILS = [t for t in range(0x40, 0x7F) if t != 0x5C] + list(range(0x80, 0xFD))
LEAD0, LEAD_END = 0x88, 0x9F
ROOM = 186 * (LEAD_END - LEAD0 + 1)          # 4464 codes
SJIS_SPACE, SJIS_DIGIT0 = 0x8140, 0x824F
SPACE = '\u3000'
FULL_DIGITS = '\uff10\uff11\uff12\uff13\uff14\uff15\uff16\uff17\uff18\uff19'
TABLE_SLOTS = 2128                           # the code table the game searches (0x222E60)
ROOM_640, ROOM_768 = 26 * 42 * 2, 32 * 42 * 2   # the font picture's glyph slots, 640 / 768 rows
SPEC = re.compile(rb'%[-+ #0]*\d*(?:\.\d+)?[hlL]?[diouxXcsfeEgGp%]')
# the game's $tokens ($player, $ko, $son, $force, $boss ...: the endings' and stage texts' names put in by the game),
# kept ASCII: widened (＄ｐｌａｙｅｒ) the game no longer knows them (the Chinese packs' endings, 3 Dec)
TOKEN = re.compile(rb'\$[a-z]+')
TW_FONT, TW_FONT_N = 0x1D1360, 2179          # SLPM_651.63: the Taiwanese disc's sorted Big5 code table


def big5_char(code):
    """a Big5 code's character (the Taiwanese disc's: cp950, which has the ETEN extensions it uses)"""
    return bytes([code >> 8, code & 0xFF]).decode('cp950')


class Codec:
    def __init__(self, chars=None):
        if chars is None:
            import chinese_chars
            chars = chinese_chars.CHARS
        self.chars = chars
        assert len(chars) <= ROOM and len(set(chars)) == len(chars)
        self.index = {ch: i for i, ch in enumerate(chars)}
        self.missing = collections.Counter()
        self.used = collections.Counter()

    def code(self, ch):
        """a character's code (None: not in the list)"""
        if ch == SPACE:
            return SJIS_SPACE
        if ch in FULL_DIGITS:
            return SJIS_DIGIT0 + FULL_DIGITS.index(ch)
        k = self.index.get(ch)
        if k is None:
            return None
        return ((LEAD0 + k // 186) << 8) | TRAILS[k % 186]

    def _put(self, ch, out):
        c = self.code(ch)
        if c is None:
            self.missing[ch] += 1
            c = SJIS_SPACE
        else:
            self.used[ch] += 1
        out += bytes([c >> 8, c & 0xFF])

    def _ascii(self, c, out):
        if c == 0x20:
            self._put(SPACE, out)
        elif 0x30 <= c <= 0x39:
            self._put(FULL_DIGITS[c - 0x30], out)
        elif 0x21 <= c <= 0x7E:
            ch = chr(0xFF01 + c - 0x21)
            if self.code(ch) is None:
                out.append(c)
            else:
                self._put(ch, out)
        else:
            out.append(c)

    def encode(self, b, src='big5'):
        """text -> the pack's codes: b Big5 bytes (the Taiwanese disc's; src 'big5') or a str (the Remaster's, src 'str');
        colour codes, page timings, specifiers and control bytes kept"""
        if isinstance(b, str):
            return self.encode_str(b)
        out, i = bytearray(), 0
        while i < len(b):
            c = b[i]
            if c == 0x1B:
                out += b[i:i + 3]
                i += 3
            elif c == 0x0D:   # a page break and the next page's time: ASCII digits (0x600BD reads 3 with atoi)
                out.append(c)
                i += 1
                while i < len(b) and 0x30 <= b[i] <= 0x39:
                    out.append(b[i])
                    i += 1
            elif c == 0x25 and (m := SPEC.match(b, i)):
                out += m.group()
                i = m.end()
            elif c == 0x24 and (m := TOKEN.match(b, i)):
                out += m.group()
                i = m.end()
            elif 0xA1 <= c <= 0xF9 and i + 1 < len(b) and (0x40 <= b[i + 1] <= 0x7E or 0xA1 <= b[i + 1] <= 0xFE):
                try:
                    ch = big5_char((c << 8) | b[i + 1])
                except UnicodeDecodeError:
                    ch = None
                if ch is None:
                    self.missing['<big5 %04X>' % ((c << 8) | b[i + 1])] += 1
                    self._put(SPACE, out)
                else:
                    self._put(ch, out)
                i += 2
            else:
                self._ascii(c, out)
                i += 1
        return bytes(out)

    def encode_str(self, s):
        """a Unicode text (the Remaster's, or a hand-written line) -> the pack's codes: colour and button codes (ESC +
        two characters), page timings ("\r" + digits), printf specifiers and "\n" kept as bytes, as encode keeps them
        (the Remaster's own tags are the caller's to turn into colour codes first)"""
        out, i = bytearray(), 0
        while i < len(s):
            ch = s[i]
            o = ord(ch)
            if ch == '\x1b':
                out += s[i:i + 3].encode('latin-1')
                i += 3
            elif ch == '\r':
                out.append(0x0D)
                i += 1
                while i < len(s) and s[i].isascii() and s[i].isdigit():
                    out.append(ord(s[i]))
                    i += 1
            elif ch == '%' and (m := SPEC.match(s[i:].encode('latin-1', 'replace'))):
                out += m.group()
                i += len(m.group())
            elif ch == '$' and (m := TOKEN.match(s[i:].encode('latin-1', 'replace'))):
                out += m.group()
                i += len(m.group())
            elif o < 0x80:
                self._ascii(o, out)
                i += 1
            else:
                self._put(ch, out)
                i += 1
        return bytes(out)

    def decode(self, b):
        """the pack's codes -> text (for review tables)"""
        rev = {self.code(ch): ch for ch in self.chars}
        rev[SJIS_SPACE] = SPACE
        for d in range(10):
            rev[SJIS_DIGIT0 + d] = FULL_DIGITS[d]
        out, i = [], 0
        while i < len(b):
            c = b[i]
            if 0x81 <= c <= 0x9F and i + 1 < len(b):
                out.append(rev.get((c << 8) | b[i + 1], '\ufffd'))
                i += 2
            else:
                out.append(chr(c) if c >= 0x20 or c in (0x0A, 0x0D) else '\\x%02x' % c)
                i += 1
        return ''.join(out)


# ------------------------------------------------------------------------------------------- the list itself ---

def chinese_text_char(ch):
    """a character Chinese game text draws: han, bopomofo (the Taiwanese Database's index tabs ㄅㄆㄇ...), CJK and
    general punctuation, full-width forms, common symbols (the Remaster's zh-Hant file also has other scripts'
    strings, its language names and credits, which take no code)"""
    o = ord(ch)
    return (0x3400 <= o <= 0x9FFF or 0xF900 <= o <= 0xFAFF or 0x3000 <= o <= 0x303F or 0xFF00 <= o <= 0xFFEF or
            0x3100 <= o <= 0x312F or
            0x2010 <= o <= 0x205E or 0x2190 <= o <= 0x21FF or 0x2460 <= o <= 0x24FF or 0x2500 <= o <= 0x26FF or
            0xFE30 <= o <= 0xFE4F or o in (0xB7, 0xD7, 0xF7, 0x2027))


def make_chars(tw_elf, remaster_zh=None, extra=''):
    """the canonical list (written once into chinese_chars.py; only ever extended at its end): the Taiwanese font's
    characters in its Big5 order, then the Remaster's zh-Hant characters it lacks in code point order, then extra;
    the space and full-width digits left out (their codes are Shift-JIS's)"""
    tw = [big5_char(c) for c in struct.unpack_from('<%dI' % TW_FONT_N, tw_elf, TW_FONT)]
    chars = [ch for ch in tw if ch != SPACE and ch not in FULL_DIGITS]
    have = set(chars)
    more = set()
    for t in (remaster_zh or {}).values():
        for ch in re.sub(r'<[^>]*>', '', t):
            if ch not in have and ch != SPACE and ch not in FULL_DIGITS and chinese_text_char(ch):
                more.add(ch)
    chars += sorted(more)
    have |= more
    chars += [ch for ch in extra if ch not in have]
    return ''.join(chars)


def write_chars(chars, path):
    lines = [chars[i:i + 100] for i in range(0, len(chars), 100)]
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('r"""The Chinese packs\' character list (tools\\xl\\chinese.py: character k is code k). Never reorder or '
                'remove:\nonly add at the end (saved names keep their codes)."""\n')
        f.write('CHARS = (\n' + ''.join('    %r\n' % l for l in lines) + ')\n')


# ------------------------------------------------------------------------------------------------ the fonts ---

def tm2_pixels(d):
    """a 4-bit, 32-colour KANJI.TM2's pixels (h x w, values 0-15), its pixel data's offset and size"""
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, 16)
    assert it == 4 and ncol == 32, 'not the 4-bit, 32-colour KANJI.TM2'
    raw = np.frombuffer(d[16 + hdr:16 + hdr + im], np.uint8).reshape(h, w // 2)
    px = np.empty((h, w), np.uint8)
    px[:, 0::2] = raw & 15
    px[:, 1::2] = raw >> 4
    return px, 16 + hdr, im


def glyph(px, i):
    p = i >> 1
    x, y = (p % 42) * 24, (p // 42) * 24
    return (px[y:y + 24, x:x + 24] >> ((i & 1) * 2)) & 3


def put_glyph(px, i, g):
    p = i >> 1
    x, y = (p % 42) * 24, (p // 42) * 24
    sh = (i & 1) * 2
    blk = px[y:y + 24, x:x + 24]
    blk &= np.uint8(15 & ~(3 << sh))
    blk |= (g.astype(np.uint8) << sh)


FONT_DIRS = [os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fonts'),
             os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts')]
TTF_NAMES = ['NotoSerifTC-Bold.otf', 'NotoSerifTC-Bold.ttf', 'NotoSerifTC-SemiBold.ttf', 'msjhbd.ttc', 'msjh.ttc',
             'mingliub.ttc']   # (mingliub: MingLiU's Extension B only, the rare han: the last resort)


def ttf_path(name=None):
    p = ttf_paths(name)
    if not p:
        raise SystemExit(f'no Traditional Chinese font found (looked for {TTF_NAMES} in {FONT_DIRS})')
    return p[0]


def ttf_paths(name=None):
    """the fonts to draw from, in order (name first when given)"""
    out = []
    for n in ([name] if name else []) + TTF_NAMES:
        for d in FONT_DIRS:
            p = n if os.path.isabs(n) else os.path.join(d, n)
            if os.path.isfile(p) and p not in out:
                out.append(p)
                break
    return out


class GlyphDrawer:
    """characters drawn from the first of the fonts that has them (a font without one draws its missing-glyph box:
    told by drawing a code no font has, U+10FFFD, and comparing)"""

    def __init__(self, name=None, size=21):
        from PIL import ImageFont
        self.fonts = [ImageFont.truetype(p, size * 4) for p in ttf_paths(name)]
        if not self.fonts:
            raise SystemExit(f'no Traditional Chinese font found (looked for {TTF_NAMES} in {FONT_DIRS})')
        self.tofu = [render_glyph('\U0010fffd', f) for f in self.fonts]

    def __call__(self, ch):
        for f, t in zip(self.fonts, self.tofu):
            g = render_glyph(ch, f)
            if g.any() and not np.array_equal(g, t):
                return g
        return None


def render_glyph(ch, font, size=21, weight=0.0):
    """a character drawn from a TrueType font into a 24 x 24 cell, 4 levels (0 clear .. 3 full), centred as the
    Taiwanese font's glyphs sit (about 21 pixels wide); weight > 0 thickens (a max filter blend) toward a bold disc"""
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    f = font if not isinstance(font, str) else ImageFont.truetype(font, size * 4)
    im = Image.new('L', (96, 96), 0)
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = d.textbbox((0, 0), ch, font=f)
    w, h = x1 - x0, y1 - y0
    d.text(((96 - w) // 2 - x0, (96 - h) // 2 - y0 + 2), ch, font=f, fill=255)
    if weight > 0:
        thick = im.filter(ImageFilter.MaxFilter(3))
        im = Image.blend(im, thick, min(1.0, weight))
    small = np.asarray(im.resize((24, 24), Image.LANCZOS), np.float64) / 255.0
    return np.clip(np.rint(small * 3.0 + 0.15), 0, 3).astype(np.uint8)


def font_tables(stock_tm2, chars_needed, names, codec, glyph_of, freq=None):
    """a pack's font: (font.tm2 bytes, font.bin bytes (2128 u32), font_more.bin bytes, report)
    chars_needed: every character the pack's text uses; names: the ones program strings use (kept in the table);
    glyph_of(ch): its 24 x 24 glyph (levels 0-3); freq: use counts (the most used in the table)"""
    freq = freq or {}
    need = sorted(set(chars_needed) - {SPACE} - set(FULL_DIGITS), key=codec.code)
    fixed = [(SJIS_SPACE, SPACE)] + [(SJIS_DIGIT0 + d, FULL_DIGITS[d]) for d in range(10)]
    room = TABLE_SLOTS - len(fixed)
    first = [ch for ch in need if ch in names]
    rest = sorted((ch for ch in need if ch not in names), key=lambda ch: (-freq.get(ch, 0), codec.code(ch)))
    in_table = set(first + rest[:max(0, room - len(first))])
    assert len(first) <= room, f'{len(first)} name characters, room for {room}'
    table = sorted(fixed + [(codec.code(ch), ch) for ch in need if ch in in_table])
    more = sorted((codec.code(ch), ch) for ch in need if ch not in in_table)
    total = TABLE_SLOTS + len(more)
    tall = total > ROOM_640
    assert total <= ROOM_768, f'{total} glyph slots, room for {ROOM_768}'
    xp, xo, xn = tm2_pixels(stock_tm2)
    assert xp.shape == (640, 1024), xp.shape
    xp = np.zeros_like(xp)
    if tall:
        xp = np.concatenate([xp, np.zeros((128, 1024), np.uint8)], 0)
    for slot, (_, ch) in enumerate(table):
        put_glyph(xp, slot, glyph_of(ch))
    for k, (_, ch) in enumerate(more):
        put_glyph(xp, TABLE_SLOTS + k, glyph_of(ch))
    raw = (xp[:, 0::2] | (xp[:, 1::2] << 4)).astype(np.uint8).tobytes()
    head = bytearray(stock_tm2[:xo])
    if tall:   # (the header: the picture's total size, its image size and its height grow by 128 rows' bytes)
        grow = len(raw) - xn
        struct.pack_into('<I', head, 16, struct.unpack_from('<I', head, 16)[0] + grow)
        struct.pack_into('<I', head, 24, struct.unpack_from('<I', head, 24)[0] + grow)
        struct.pack_into('<H', head, 16 + 0x16, 768)
    tm2 = bytes(head) + raw + stock_tm2[xo + xn:]
    codes = [c for c, _ in table] + [0xFFFFFFFF] * (TABLE_SLOTS - len(table))
    font_bin = struct.pack('<%dI' % TABLE_SLOTS, *codes)
    font_more = b'XLKJ' + struct.pack('<II', TABLE_SLOTS, len(more)) + b''.join(struct.pack('<I', c) for c, _ in more)
    report = dict(table=len(table), more=len(more), tall=tall, names=len(first))
    return tm2, font_bin, font_more, report


def tw_glyphs(tw_elf, tw_tm2):
    """{character: glyph} of the Taiwanese disc's font (its table's index = its slot)"""
    px, _, _ = tm2_pixels(tw_tm2)
    out = {}
    for i, c in enumerate(struct.unpack_from('<%dI' % TW_FONT_N, tw_elf, TW_FONT)):
        out.setdefault(big5_char(c), glyph(px, i))
    return out


# ------------------------------------------------------------------------------------------- the text formats ---
# (the Korean pack's file walkers: the same formats, the text in another encoding)

def encode_file(codec, d):
    """a text file of korean.py's kinds with every string re-encoded (korean.encode_file with this codec)"""
    import korean as K
    return K.encode_file(codec, d)


# --------------------------------------------------------------------------------------------- line breaking ---
NO_START = set('，。、．；：？！…‥」』）〉》】〕’”‧·')   # (never opening a line)
NO_END = set('「『（〈《【〔‘“')                         # (never closing one)
TOKEN_CELLS = {b'$player': 3, b'$ko': 4, b'$force': 2, b'$son': 2}   # (a token's usual width once filled in)


def wrap_big5(b, cols, hang=False):
    """Big5 text (the Taiwanese disc's, one line) broken into lines of at most cols cells with "\n": a han, a
    full-width form or an ASCII letter one cell (ASCII is drawn full-width), colour codes none, a $token its usual
    width; a closing mark never opens a line (the character before it goes down with it), an opening one never
    ends one. Existing line feeds are kept. hang: a closing mark past the line's end stays on it, one cell over (the
    PS2 ending's drawer: 20 to a line, 關羽's "...曾千里走單騎尋兄，" 21, the user's shot 4 Dec)"""
    toks, i = [], 0   # (bytes, cells, character or None)
    while i < len(b):
        c = b[i]
        if c == 0x1B:
            toks.append((b[i:i + 3], 0, None))
            i += 3
        elif c == 0x0A:
            toks.append((b'\n', -1, None))
            i += 1
        elif c == 0x24:   # $token
            j = i + 1
            while j < len(b) and (0x61 <= b[j] <= 0x7A):
                j += 1
            toks.append((b[i:j], TOKEN_CELLS.get(b[i:j], 3), None))
            i = j
        elif 0xA1 <= c <= 0xF9 and i + 1 < len(b):
            ch = b[i:i + 2].decode('cp950', 'replace')
            toks.append((b[i:i + 2], 1, ch))
            i += 2
        else:
            toks.append((b[i:i + 1], 1, chr(c)))
            i += 1
    lines, cur, w = [], [], 0
    for t in toks:
        if t[1] < 0:
            lines.append(cur)
            cur, w = [], 0
            continue
        if hang and t[2] in NO_START and w == cols and cur and cur[-1][2] not in NO_START:
            cur.append(t)   # (hung: one mark only, the line is then full)
            w = cols + 1
            continue
        if w + t[1] > cols and cur:
            carry = []
            if t[2] in NO_START:   # (the last character goes down with the mark)
                while cur and cur[-1][1] == 0:
                    carry.insert(0, cur.pop())
                if cur:
                    carry.insert(0, cur.pop())
            while cur and cur[-1][2] in NO_END:
                carry.insert(0, cur.pop())
            lines.append(cur)
            cur = carry
            w = sum(x[1] for x in cur)
        cur.append(t)
        w += t[1]
    lines.append(cur)
    return b'\n'.join(b''.join(x[0] for x in l) for l in lines)


def wrap_str(s, cols, hang=False):
    """wrap_big5 for a Unicode text (the Remaster's: 中文 RE), the same cells and rules; returns a str"""
    import re
    b = bytearray()
    subs = {}
    used = set()
    for t in s:
        try:
            used.add(t.encode('cp950'))
        except UnicodeEncodeError:
            pass
    free = (bytes([0xC9, lo]) for lo in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)))
    free = [c for c in free if c not in used]
    # (each character as a two-byte stand-in wrap_big5 reads as one cell, its own character for the marks' rules)
    for m in re.finditer(r'\x1b..|\$[a-z]+|.', s, re.S):
        t = m.group()
        if t[0] == '\x1b' or t[0] == '$' and len(t) > 1 or t == '\n' or ord(t) < 0x80:
            b += t.encode('latin-1')
            continue
        try:
            e = t.encode('cp950')
            if len(e) == 2 and e.decode('cp950') == t:
                b += e
                continue
        except UnicodeEncodeError:
            pass
        if t not in subs:   # (not in Big5: a stand-in from Big5's row C9 the text doesn't use, put back after)
            subs[t] = free[len(subs)]
        b += subs[t]
    out = wrap_big5(bytes(b), cols, hang)
    back = {c: t for t, c in subs.items()}
    r, i = [], 0
    while i < len(out):
        c = out[i]
        if c == 0x1B:
            r.append(out[i:i + 3].decode('latin-1'))
            i += 3
        elif 0xA1 <= c <= 0xF9 and i + 1 < len(out):
            two = out[i:i + 2]
            r.append(back[two] if two in back else two.decode('cp950'))
            i += 2
        else:
            r.append(chr(c))
            i += 1
    return ''.join(r)
