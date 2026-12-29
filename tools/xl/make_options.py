r"""XL's Options pictures for the PC port's XL Options (src/game/xl_options.cpp): the merged Options list, Character
Reset and Create Bodyguard Unit (research: side-session-notes xl_options_stage3.md).

XL's Options bank is LINKDAT2 2030 (14 TIM2s); the Xbox's is linkdataUS 1275 (13). Pictures 0-3, 8 and 10 are the
same in both and picture 5 has the same palette, but 4, 6, 7 and 9 have other palettes, so XL's new pieces are kept
in files of their own with XL's exact pixels and colours (no remapping):

- xl\runan\opt_bars.tm2: a 512 x 568 32-bit TIM2 (no palette: the Options screens have no free 256-colour palette
  slot; alpha doubled to the Xbox's 0xFF = opaque) with XL's 2030 #9 pieces: the CHARACTER RESET bar (0, 416, 272 x 40) at (0, 0), the CREATE BODYGUARD UNIT bar
  (0, 456, 272 x 40) at (0, 40), the CHARACTER RESET heading (272, 408, 224 x 32) at (272, 0) and the CREATE BODYGUARD
  UNIT heading (272, 440, 224 x 32) at (272, 40); and the Movie Gallery's film numbers 26-28 (2030 #7 (408 + 32k, 360),
  32 x 48: the Xbox's 1275 #7 stops at 25) at (32k, 80); Settings > Difficulty's NOVICE (2030 #4 (0, 288, 96 x 24),
  XL sprite 0x25) at (96, 80) and its highlighted word (2030 #6, the same place, XL sprite 0x2A) at (96, 104); VERY
  HARD (XL) (the port's, made of XL's letters: vh_xl) at (192, 80), highlighted at (192, 104), 160 x 24, text x 1-134.
- xl\runan\opt_bits.tm2: a 256 x 894 4-bit TIM2 with 10 16-colour palettes (palette k = the converter's id + k), the
  pieces at (x, y, w, h, palette):
    0 (0, 0, 256, 35, 0)    2030 #5 (0, 401): CHARACTER RESET's selection bar
    1 (0, 35, 256, 35, 0)   2030 #5 (0, 441): CREATE BODYGUARD UNIT's selection bar
    2 (0, 70, 192, 40, 0)   2030 #5 (0, 320): the bodyguard slot list's selection bar
    3 (200, 70, 32, 32, 3)  2030 #13: the arrow
    4 (0, 110, 256, 48, 1)  2030 #7 (0, 416): "Select officer to reset" (256 wide: the German line is longer)
    5 (0, 158, 168, 200, 2) 2030 #12: the bodyguard silhouette
    6 (168, 158, 40, 16, 5)  LINKDAT2 0 palette 0x3A (0x2F8, 0xE0): SEX
    7 (168, 174, 88, 16, 6)  LINKDAT2 0 palette 0x3B (0x2C8, 0xF0): MEMBERS
    8 (0, 358, 128, 16, 4)  2030 #11: the digits 1-8 (an 8-bit picture using 16 colours)
    9 (168, 190, 40, 40, 7)  2032 #1: the keyboard's cursor
    10 (208, 190, 32, 4, 8)  2032 #2: the name's text cursor
    11 (0, 374, 256, 240, 9) 2032 #3: the editor's prompts and member numbers
    12-19 (0, 614 + 35n, 256, 35, 0) 2030 #5 (0, 1 + 40n): the list's selection bars, rows 0-3 and 5-8
- xl\runan\opt_body.bin: the editor's 8-bit pictures, XL's TIM2 files as they are in LINKDAT2 2032 (#0 the keyboard
  384 x 288, #4 the name box 176 x 32, #5-#8 the four bodies, #9-#12 their dark versions): u32 count (10), count x
  (u32 offset, u32 size), files 16-aligned.
- xl\runan\gallery_prev.bin: the Movie Gallery's Xtreme set previews, XL's LINKDAT2 2031 entries 22-49 (288 x 200
  8-bit TIM2s, the same format as the Xbox's linkdataUS 1276, whose 22 entries are XL's 0-21), packed as opt_body.bin.
    py -3 make_options.py [out dir [preview .png]]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order of a 256-entry CLUT


def entries(d):
    """the TIM2 files of an XL picture archive (u32 count, count u32 sizes in 16-byte units, data 16-aligned)"""
    n, = struct.unpack_from('<I', d, 0)
    sizes = struct.unpack_from('<%dI' % n, d, 4)
    at = (4 + 4 * n + 15) & ~15
    out = []
    for s in sizes:
        out.append(bytes(d[at:at + 16 * s]))
        at += 16 * s
    return out


class Pic:
    """a CLUT TIM2 picture: palette entries as stored bytes (RGBA, PS2 alpha), index lookup"""
    def __init__(self, d, at=16):
        tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, at)
        assert it in (4, 5), it
        self.w, self.h, self.it = w, h, it
        base = at + hdr
        self.img = d[base:base + img]
        raw = d[base + img:base + img + clut]
        self.pal = [raw[4 * i:4 * i + 4] for i in range(len(raw) // 4)]

    def index(self, x, y):
        if self.it == 5:
            return self.img[y * self.w + x]
        b = self.img[(y * self.w + x) // 2]
        return (b >> 4) if x & 1 else (b & 15)

    def colour(self, i, pal_base=0):
        if self.it == 5:
            return self.pal[SWZ[i]]
        return self.pal[pal_base + i]


def pictures(d):
    out, k = [], -1
    while True:
        k = d.find(b'TIM2', k + 1)
        if k < 0:
            return out
        out.append(Pic(d, k + 16))


def header(w, h, img_type, ncol, img_len, clut_len):
    """a one-picture TIM2 (file header + 48-byte picture header); the converter (0xD8B50) reads the sizes, the
    mipmap count (1), the CLUT type and the image type"""
    fh = b'TIM2' + struct.pack('<BBH', 4, 0, 1) + bytes(8)
    ph = bytearray(48)
    struct.pack_into('<IIIHHBBBBHH', ph, 0, 48 + img_len + clut_len, clut_len, img_len, 48, ncol, 0, 1,
                     3 if ncol else 0, img_type, w, h)
    return fh + bytes(ph)


VH_XL_W = 160


def vh_xl(p, g=None):
    """"VERY HARD (XL)" in XL's value-word font from picture p's own pixels (2030 #4 white, #6 highlighted: the words
    sit at the same places in both): VERY HARD (0, 264); "(" the left side of NOVICE's O (x 14-18, y 288), ")" the
    same mirrored; X NOVICE's V (x 25-37) at half height over itself flipped; L ENGLISH's L (x 36-44, y 240). No
    picture of either game has an X or brackets in this font. 160 x 24, PS2 colours (alpha 0x80 opaque)"""
    W = VH_XL_W
    g = g or p   # (the brackets, X and L: from g, the US XL disc's picture when p is another language's)
    out = [b'\0\0\0\0'] * (W * 24)

    def put(c, x, y):
        if c[3] and 0 <= x < W and 0 <= y < 24 and c[3] >= out[y * W + x][3]:
            out[y * W + x] = c   # the more opaque wins (the letters' outlines meet)

    def glyph(u0, u1, v0, x, mirror=False, rows=None):
        for r in range(4, 20):   # the letters' rows (outline included)
            sy = rows(r) if rows else r
            for i in range(u1 - u0 + 1):
                put(g.colour(g.index((u1 - i) if mirror else (u0 + i), v0 + sy)), x + i, r)

    for y in range(24):
        for x in range(99):
            put(p.colour(p.index(x, 264 + y)), x, y)   # VERY HARD (its text x 1-96)
    glyph(14, 18, 288, 103)                                                                   # (
    glyph(25, 37, 288, 109, rows=lambda r: 4 + 2 * (r - 4) if r < 12 else 4 + 2 * (19 - r))   # X
    glyph(36, 44, 240, 120)                                                                   # L
    glyph(14, 18, 288, 130, mirror=True)                                                      # )
    return out


def vh_xl_jp(p, g):
    """日本語's VERY HARD (XL): Moushouden's 最強 (p #4 / #6 (0, 216), text x 2-48), then (猛将伝): Moushouden's own name
    for XL, so a Japanese player needn't know "Xtreme Legends" (the user 30 Nov). No value word of either disc has 猛将伝,
    so its kanji are the game's font's (KANJI.TM2's 24 x 24 glyphs, 4 levels) in the word's own colours, 20 x 20; the
    brackets vh_xl's, from the US XL disc's picture g. Text x 2-120: src/game/xl_options.cpp centres it by that"""
    import port_japanese_text as PJ
    W = VH_XL_W
    out = [bytes(4)] * (W * 24)
    for y in range(24):
        for x in range(50):
            c = p.colour(p.index(x, 216 + y))
            if c[3]:
                out[y * W + x] = c
    # the word's colours by brightness: the font's levels 1-3 take the dimmest, a middle and the brightest
    cols = sorted({p.colour(p.index(x, 216 + y)) for y in range(24) for x in range(50)
                   if p.colour(p.index(x, 216 + y))[3] >= 0x40}, key=lambda c: c[0] + c[1] + c[2])
    level = {1: cols[len(cols) // 4], 2: cols[len(cols) * 2 // 3], 3: cols[-1]}
    en = vh_xl(g, g)

    def bracket(x0, x1, at):   # vh_xl's "(" (x 103-107) or ")" (x 130-134)
        for y in range(24):
            for x in range(x0, x1 + 1):
                c = en[y * W + x]
                if c[3]:
                    out[y * W + at + x - x0] = c
    bracket(103, 107, 51)
    if VH_GLYPH is None:
        x_ = os.path.join(arch.XBOX, 'default.xbe')
        xb = open(x_, 'rb').read()
        secs = PJ.xbe_sections(xb)
        fo = next(va - v + raw for v, vs, raw, rs in secs for va in [PJ.FONT_VA] if v <= va < v + rs)
        codes = list(struct.unpack_from('<%dI' % PJ.FONT_N, xb, fo))
        px, *_ = PJ.font_pixels(open(os.path.join(arch.XBOX, 'media', 'KANJI.TM2'), 'rb').read())
        font = lambda ch: PJ.glyph(px, codes.index(int.from_bytes(ch.encode('cp932'), 'big')))
    else:
        font = VH_GLYPH
    at = 58
    for ch in VH_NAME:
        gl = font(ch)
        for y in range(20):   # 24 -> 20, nearest
            for x in range(20):
                v = int(gl[y * 24 // 20, x * 24 // 20])
                if v:
                    out[(y + 2) * W + at + x] = level[v]
        at += 19
    bracket(130, 134, at + 1)
    return out


# XL's list bars (2030 #9, 272 x 40) at (0, BAR_Y + 40k), drawn in place of the Xbox's with XL content on (the user,
# 11 Nov: the Options list as on the PS2, the Xbox's icons kept): 0 SETTINGS, 1 CONTROLLER (the Xbox's Controller S),
# 2 SOUND, 3 SCREEN ADJUST, 4 RANKING, 5 SAVE/LOAD (the Xbox's SAVE icon), 6 MOVIE GALLERY, 7 OPENING, 8 OPENING
# greyed, 9 SAVE/LOAD greyed (made as XL greys OPENING), 10 CONTROLLER with XL's DualShock (PlayStation button icons)
BAR_Y = 128
BAR_V = (0, 40, 80, 120, 160, 200, 240, 280, 320, 200, 40)


def erase_letters(bar, box):
    """a bar (rows of RGBA tuples) with the bright letters in box inpainted from the bar round them"""
    import numpy as np, cv2
    a = np.array(bar, np.uint8)
    x0, y0, x1, y1 = box
    rgb = np.ascontiguousarray(a[..., :3])
    lum = rgb.astype(int).sum(-1) / 3
    m = np.zeros(lum.shape, np.uint8)
    m[y0:y1, x0:x1] = lum[y0:y1, x0:x1] > 70
    m = cv2.dilate(m, np.ones((3, 3), np.uint8))
    rgb = cv2.inpaint(rgb, m, 3, cv2.INPAINT_TELEA)
    a[..., :3] = rgb
    return [[tuple(int(c) for c in a[y][x]) for x in range(a.shape[1])] for y in range(a.shape[0])]


def xbox_icon(xl_bar, xb_bar, box):
    """XL's bar with its icon in box (x0, y0, x1, y1) swapped for the Xbox bar's: the Xbox icon's pixels (its orange
    and the dark outline round it) over XL's, and XL's icon pixels the Xbox one doesn't cover filled with the bar's
    own texture from beside the icon. Pixels are RGBA, alpha 0..255"""
    x0, y0, x1, y1 = box

    def mask(b):
        m = set()
        for y in range(y0, y1):
            xs = [x for x in range(x0, x1) if b[y][x][3] and b[y][x][0] > 140 and 40 <= b[y][x][1] <= 160
                  and b[y][x][2] < 80]
            if xs:
                for x in range(min(xs) - 1, max(xs) + 2):
                    for yy in (y - 1, y, y + 1):
                        if 0 <= yy < 40:
                            m.add((x, yy))
        return m

    mx, ml = mask(xb_bar), mask(xl_bar)
    out = [row[:] for row in xl_bar]
    def light(c):   # the Xbox's own lettering beside its icon (its word sits elsewhere on XL's bar)
        return min(c[:3]) > 90 and max(c[:3]) - min(c[:3]) < 40

    for (x, y) in ml | mx:
        if (x, y) in mx and not light(xb_bar[y][x]):
            out[y][x] = xb_bar[y][x]
            continue
        for dx in (-44, 44, -88, 88, -132, 132):   # the bar's texture from beside the icon, same row
            sx = x + dx
            if 0 <= sx < 272 and (sx, y) not in ml and (sx, y) not in mx and xl_bar[y][sx][3] == 255 \
                    and not light(xl_bar[y][sx]):
                out[y][x] = xl_bar[y][sx]
                break
    return out


def list_bars(P):
    """BAR_V's bars as rows of RGBA tuples (alpha 0..255)"""
    sys.path.insert(0, os.path.join(HERE, '..', 'icons'))
    import make_ps_icons
    xb = make_ps_icons.Pic.find(XBOX_OPTIONS or arch.xbox().get(1275), 9).rgba()   # (472, 512, 4)
    p = P[9]

    def px(x, y):
        c = p.colour(p.index(x, y))
        return (c[0], c[1], c[2], min(255, c[3] * 2))

    def xl(v):
        return [[px(x, v + y) for x in range(272)] for y in range(40)]

    def xbox(v):
        return [[tuple(int(c) for c in xb[v + y][x]) for x in range(272)] for y in range(40)]

    out = [xl(v) for v in BAR_V]
    out[1] = xbox_icon(out[1], xbox(40), (20, 0, 72, 40))      # Controller S in place of the DualShock
    # SAVE in place of the 8MB card; with the Japanese Xbox's bank (XBOX_OPTIONS) its whole セーブ/ロード bar (the
    # Japanese XL disc's reads メモリーカード（PS2）)
    out[5] = xbox(200) if XBOX_OPTIONS and XBOX_WHOLE_BAR else xbox_icon(out[5], xbox(200), (206, 0, 252, 40))
    if BAR_ERASE:   # (한국어: the disc's 메모리 카드(PS2): its "(PS2)" taken out of XL's own bar, the bar's texture
        out[5] = erase_letters(out[5], BAR_ERASE)   # filled in, the user 1 Dec)
    # SAVE/LOAD greyed: each colour as XL's OPENING -> greyed OPENING turns it (the nearest one it has)
    grey = {}
    for y in range(40):
        for x in range(272):
            a, b = out[7][y][x], out[8][y][x]
            if a[3] == 255 and b[3] == 255:
                grey.setdefault(a, b)
    keys = list(grey)
    cache = {}

    def orange(c):
        return c[3] and c[0] > 100 and c[0] > c[2] + 60

    # the icon: dimmed as XL dims OPENING's camera (its orange's mean, channel by channel)
    pairs = [(out[7][y][x], out[8][y][x]) for y in range(40) for x in range(272) if orange(out[7][y][x])]
    dim = [sum(b[j] for a, b in pairs) / max(1, sum(a[j] for a, b in pairs)) for j in range(3)]

    def to_grey(c):
        if not c[3]:
            return c
        if orange(c):
            return tuple(min(255, int(c[j] * dim[j])) for j in range(3)) + (c[3],)
        if c not in cache:
            k = min(keys, key=lambda q: (q[0] - c[0]) ** 2 + (q[1] - c[1]) ** 2 + (q[2] - c[2]) ** 2)
            cache[c] = grey[k][:3] + (c[3],)
        return cache[c]

    out[9] = [[to_grey(c) for c in row] for row in out[5]]
    return out


US_P = None   # the US XL disc's 2030 pictures when main makes another language's (vh_xl's letters)
KANA_KEYBOARD = False   # (the Japanese XL disc's keyboard, 2032 #0, as the editor's: tools/xl/port_japanese_xl.py)
XBOX_WHOLE_BAR = True   # (with XBOX_OPTIONS: its whole SAVE/LOAD bar; False: XL's own bar, the Xbox's icon in it)
BAR_ERASE = None        # (x0, y0, x1, y1): letters taken out of the SAVE/LOAD bar (한국어's "(PS2)")
XBOX_OPTIONS = None   # the Xbox Options bank (1275) to take the bars' Xbox parts from: the Japanese pack's, else stock


VH_NAME = '猛将伝'   # (the disc's name for XL in VERY HARD (XL): 한국어 맹장전, tools/xl/port_japanese_xl.py)
VH_GLYPH = None     # (its letters, ch -> 24 x 24 levels 0-3: None the Xbox's KANJI.TM2; 한국어 the Korean disc's font)
MOUSHOUDEN = False  # (the disc's 2030 laid out as Moushouden's, without its note: the Korean disc)
JP_P = None    # the Japanese XL disc's own 2030 pictures (its value words: 初心者 (0, 240), 最強 (0, 216) in #4 / #6)
BLURB = None   # the Japanese XL disc's 2030 #14 (352 x 56): the Options list's Nobunaga Online note, under the bars


def bars(P):
    W, H = 512, BAR_Y + 40 * len(BAR_V) + (56 if BLURB else 0)
    px = bytearray(W * H * 4)
    pieces = [(P[9], (0, 416, 272, 40), (0, 0)), (P[9], (0, 456, 272, 40), (0, 40)),
              (P[9], (272, 408, 224, 32), (272, 0)), (P[9], (272, 440, 224, 32), (272, 40))]
    pieces += [(P[7], (408 + 32 * k, 360, 32, 48), (32 * k, 80)) for k in range(3)]   # the gallery's 26-28
    if JP_P:   # (日本語: Moushouden's 初心者, its sprite 0x28)
        pieces += [(JP_P[4], (0, 240, 96, 24), (96, 80)), (JP_P[6], (0, 240, 96, 24), (96, 104))]
    else:
        pieces += [(P[4], (0, 288, 96, 24), (96, 80)), (P[6], (0, 288, 96, 24), (96, 104))]   # NOVICE, highlighted

    def store(c, x, y):
        o = (y * W + x) * 4
        # the alpha as the Xbox's 32-bit textures take it (0xFF opaque): its CLUT pictures' PS2 alpha (0x80
        # opaque) is scaled when converted, a 32-bit one's isn't (at 0x80 the bars came out half see-through)
        px[o:o + 4] = c[:3] + bytes([min(255, c[3] * 2)])

    for p, (u, v, w, h), (ox, oy) in pieces:
        for y in range(h):
            for x in range(w):
                store(p.colour(p.index(u + x, v + y)), ox + x, oy + y)
    for k, b in enumerate(list_bars(P)):
        for y in range(40):
            o = ((BAR_Y + 40 * k + y) * W) * 4
            for x in range(272):
                px[o + 4 * x:o + 4 * x + 4] = bytes(b[y][x])
    for k, oy in ((4, 80), (6, 104)):   # VERY HARD (XL) at (192, 80), highlighted at (192, 104)
        w = vh_xl_jp(JP_P[k], US_P[k]) if JP_P else vh_xl(P[k], (US_P or P)[k])
        for y in range(24):
            for x in range(VH_XL_W):
                store(w[y * VH_XL_W + x], 192 + x, oy + y)
    if BLURB:   # (src/game/xl_options.cpp draws it on the list with 日本語 when opt_bars is this tall)
        for y in range(56):
            for x in range(352):
                store(BLURB.colour(BLURB.index(x, y)), x, BAR_Y + 40 * len(BAR_V) + y)
    return header(W, H, 3, 0, len(px), 0) + bytes(px)


def bits(P, hud, body):
    W, H = 256, 614 + 8 * 35
    ind = bytearray(W * H)   # 4-bit indices, packed at the end
    pals = []

    def put(src, u, v, w, h, ox, oy, pal_base=0, remap=None):
        for y in range(h):
            for x in range(w):
                i = src.index(u + x, v + y)
                ind[(oy + y) * W + ox + x] = remap[i] if remap else i

    def pal16(src, base=0):
        return [src.colour(i, base) for i in range(16)]

    p5, p7, p11, p12, p13 = P[5], P[7], P[11], P[12], P[13]
    pals.append(pal16(p5))                                       # 0
    put(p5, 0, 401, 256, 35, 0, 0)
    put(p5, 0, 441, 256, 35, 0, 35)
    put(p5, 0, 320, 192, 40, 0, 70)
    pals.append(pal16(p7))                                       # 1
    put(p7, 0, 416, 256, 48, 0, 110)
    pals.append(pal16(p12))                                      # 2
    put(p12, 0, 0, 168, 200, 0, 158)
    pals.append(pal16(p13))                                      # 3
    put(p13, 0, 0, 32, 32, 200, 70)
    used = sorted({p11.index(x, y) for y in range(16) for x in range(128)})   # 4: the digits' 16 colours
    assert len(used) <= 16, len(used)
    remap = {c: n for n, c in enumerate(used)}
    pals.append([p11.colour(c) for c in used] + [b'\0\0\0\0'] * (16 - len(used)))
    put(p11, 0, 0, 128, 16, 0, 358, remap=remap)
    pals.append(pal16(hud, 16 * 0x3A))                           # 5 SEX
    put(hud, 0x2F8, 0xE0, 40, 16, 168, 158)
    pals.append(pal16(hud, 16 * 0x3B))                           # 6 MEMBERS
    put(hud, 0x2C8, 0xF0, 88, 16, 168, 174)
    k1, k2, k3 = Pic(body[1]), Pic(body[2]), Pic(body[3])
    pals.append(pal16(k1))                                       # 7
    put(k1, 0, 0, 40, 40, 168, 190)
    pals.append(pal16(k2))                                       # 8
    put(k2, 0, 0, 32, 4, 208, 190)
    pals.append(pal16(k3))                                       # 9
    put(k3, 0, 0, 256, 240, 0, 374)
    for n in range(8):   # 12+n: rows 0-3 and 5-8's selection bars (2030 #5 (0, 1 + 40n)), palette 0
        put(p5, 0, 1 + 40 * n, 256, 35, 0, 614 + 35 * n)
    img = bytes((ind[i] & 15) | ((ind[i + 1] & 15) << 4) for i in range(0, len(ind), 2))
    clut = b''.join(c for p in pals for c in p)
    return header(W, H, 4, 16 * len(pals), len(img), len(clut)) + img + clut


def pack(files):
    n = len(files)
    at = (4 + 8 * n + 15) & ~15
    table, data = [], b''
    for f in files:
        table.append((at + len(data), len(f)))
        data += f + bytes((-len(f)) % 16)
    head = struct.pack('<I', n) + b''.join(struct.pack('<II', o, s) for o, s in table)
    return head + bytes(at - len(head)) + data


def main(outdir, preview=None, src=None):
    L = src or arch.xl()   # (src: another XL disc's LINKDAT2, the German pack's)
    global US_P, BLURB, JP_P
    US = getattr(src, 'U', None) or arch.xl()   # (the US XL disc's archive: a JpArchive keeps it as .U)
    US_P = pictures(US.get(2030)) if src else None
    P = pictures(L.get(2030))
    body = entries(L.get(2032))
    gallery = entries(L.get(2031))   # the Movie Gallery's 50 previews (22 Original, 28 Xtreme)
    BLURB = P[14] if src and len(P) > 14 and (P[14].w, P[14].h) == (352, 56) else None
    JP_P = P if BLURB or MOUSHOUDEN else None   # (the Japanese / Korean disc: its own words for NOVICE and VERY HARD (XL))
    if src and (len(P) != 14 or len(gallery) != 50 or
                any((p.w, p.h) != (q.w, q.h) for p, q in zip(P, pictures(US.get(2030))))):
        # (the Korean disc's 2030 has 14 pictures, some other sizes, and Moushouden's 51 previews)
        # a disc that lays its bank out otherwise (the Japanese XL disc's 2030: 15 pictures, #4 and #6 other sizes,
        # 2032 #0 its kana keyboard): each of its pictures at the US one's size, else the US one (the US layout's
        # pieces are cut from them), the keyboard and the previews the US ones
        U = pictures(US.get(2030))
        P = [p if (p.w, p.h) == (q.w, q.h) else q for p, q in zip(P, U)][:14]
        ub = entries(US.get(2032))
        body = [b if (k or KANA_KEYBOARD) and len(b) == len(c) and b[16:48] == c[16:48] else c
                for k, (b, c) in enumerate(zip(body, ub))]
        if KANA_KEYBOARD:   # (its kana keyboard, 384 x 220, and its name box, 128 x 32: src/game/xl_options.cpp
            # draws them with 日本語)
            body[0], body[4] = entries(L.get(2032))[0], entries(L.get(2032))[4]
        gallery = entries(US.get(2031))
    assert len(P) == 14, len(P)
    hud = Pic(L.get(0))
    assert (hud.w, hud.h) == (1024, 256)
    assert len(body) == 13, len(body)
    assert len(gallery) == 50 and all(len(g) == 58688 for g in gallery), len(gallery)
    os.makedirs(outdir, exist_ok=True)
    out = {
        'opt_bars.tm2': bars(P),
        'opt_bits.tm2': bits(P, hud, body),
        'opt_body.bin': pack([body[i] for i in (0, 4, 5, 6, 7, 8, 9, 10, 11, 12)]),
        'gallery_prev.bin': pack(gallery[22:50]),
    }
    for name, d in out.items():
        open(os.path.join(outdir, name), 'wb').write(d)
        print(os.path.join(outdir, name), len(d))
    if preview:   # opt_bars above opt_bits (each piece in its own palette), alpha over grey
        from PIL import Image
        b = out['opt_bars.tm2']
        BH = BAR_Y + 40 * len(BAR_V) + (56 if BLURB else 0)
        im = Image.new('RGB', (512, BH + 614 + 280), (64, 64, 64))
        def rgb(c, bars=False):
            a = c[3] if bars else min(255, c[3] * 2)
            return tuple((c[j] * a + 64 * (255 - a)) // 255 for j in range(3))
        for y in range(BH):
            for x in range(512):
                o = 64 + (y * 512 + x) * 4
                im.putpixel((x, y), rgb(b[o:o + 4], True))
        t = out['opt_bits.tm2']
        TH = 614 + 280
        img, clut = t[64:64 + 256 * TH // 2], t[64 + 256 * TH // 2:]
        regions = [(0, 0, 256, 35, 0), (0, 35, 256, 35, 0), (0, 70, 192, 40, 0), (200, 70, 32, 32, 3),
                   (0, 110, 256, 48, 1), (0, 158, 168, 200, 2), (168, 158, 40, 16, 5), (168, 174, 88, 16, 6),
                   (0, 358, 128, 16, 4), (168, 190, 40, 40, 7), (208, 190, 32, 4, 8), (0, 374, 256, 240, 9),
                   (0, 614, 256, 280, 0)]
        for rx, ry, rw, rh, p in regions:
            for y in range(ry, ry + rh):
                for x in range(rx, rx + rw):
                    v = img[(y * 256 + x) // 2]
                    i = (v >> 4) if x & 1 else (v & 15)
                    o = (16 * p + i) * 4
                    im.putpixel((x, BH + y), rgb(clut[o:o + 4]))
        im.save(preview)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN,
         sys.argv[2] if len(sys.argv) > 2 else None)
