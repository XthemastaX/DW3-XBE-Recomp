r"""The Options' PC OPTIONS page's pictures: py -3 make_pc_options.py <xl\runan> [preview.png]

xl\runan\pc_options.tm2, a 256 x 1016 4-bit TIM2 with 3 16-colour palettes (palette k = the converter's id + k), drawn
by src/game/xl_options.cpp (the Settings page's PC OPTIONS row and the page it opens; the user 4 Dec 2026):
- (0, 0) 256 x 32, palette 2: the heading, PC OPTIONS in the Options headings' letters (the Options bank, linkdataUS
  1275 picture 9, as SETTINGS / SOUND / CONTROLLER spell them), the CONTROLLER heading's pad before it.
- (0, 32 + 20k) 192 x 20, palette 0: label k (LABELS) in the Settings labels' letters (picture 4, its own palette),
  whole letters at their own width, centred in the strip (the page finds each label's columns and narrows the ones
  wider than their bar: the user 24 Dec 2026, the squeezed letters looked fan-made); PC OPTIONS, the Settings page's
  row, in its bar's part right of the ring and drawn at the row's bar y + 10 (the letters' top at + 13, as the stock ones').
- (128 * (k % 2), 32 + 20 * len(LABELS) + 24 * (k // 2)) 128 x 24, palette 1: value word k (VALUES) as the LANGUAGE
  row's words (tools\xl\make_lang_words.py word()), in 16 colours (the page writes its values in the game's own font
  since 24 Dec 2026: kept for the sheet's places).
- (0, 980) 256 x 32, palette 2: the keyboard and mouse page's heading, CONTROLS (the user 24 Dec 2026: 4 Hyper's page).
- MENU HEIGHT (29 Dec 2026) is the label after LABELS' last, over the first value words, as the sheet can't be higher than
  1024; 4 clear rows at the end tell the game that it is there.
The letters come out of the Xbox's own Options bank (the game folder's archive); the words from Windows' fonts. The
order of LABELS and VALUES is the game's (src/game/xl_options.cpp kPcLabel / kPcValue): append only."""
import os, struct, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

LABELS = ['ASPECT RATIO', 'GAUGE LAYOUT', 'VSYNC', 'STICK CAMERA', 'MOUSE BOW AIM', 'SOFT RESET', 'BUTTON ICONS',
          'CPU VOICES', 'BODYGUARDS', 'TOP DIFFICULTY', 'STAFF CREDITS', 'DESCRIPTIONS', 'ITEM GRID',
          'BATTLE NOTICES', 'GUARD GROWTH', 'MEMBER NAMES', 'FREE MODE', 'MUSOU MODE', 'SHI HUAN', 'LADY GUARDS',
          'PC OPTIONS', 'WARRIOR ITEMS', 'HIGH REFRESH', 'SHADOWS', 'SHADOW QUALITY',
          'CONTROLS', 'KEYS FOR', 'MOUSE SPEED', 'INVERT MOUSE', 'ACTION', 'PRIMARY', 'SECONDARY', 'DEFAULT']
OVER_WORDS = 'MENU HEIGHT'   # the label over the first two value words
VALUES = ['ON', 'OFF', 'AUTO', '4:3', '16:9', '16:9 WIDE', 'SCREEN EDGES', 'CENTRED', 'XBOX', 'PLAYSTATION',
          'FOLLOW XL', 'XL', 'PICK', 'SMALL', 'NORMAL', '8 x 5', 'SCROLLING', 'RESULTS', 'PANEL', 'ONE LIST', 'ASK',
          'HERO', 'PRIVATE', 'KEYBOARD']
SHEET_W, HEAD_H, LABEL_W, LABEL_H, WORD_W, WORD_H = 256, 32, 192, 20, 128, 24
LABEL_TOP = 3   # the strip's rows above the letters' top
LABEL_FIT, LABEL_CENTRE = 100, 126   # PC OPTIONS on the Settings page: the bar's lit part, right of the ring
SETTINGS_ROW = 'PC OPTIONS'

# the Settings labels' letters (picture 4): (text, x0, x1, line top, line bottom), each label's own line
P4_SOURCES = [
    ('DIFFICULTY', 130, 288, 61, 71), ('EVENTS', 130, 288, 101, 111), ('DEFAULT', 130, 288, 141, 151),
    ('SPEAKER', 130, 288, 181, 191), ('BGM VOLUME', 130, 288, 221, 231), ('SE VOLUME', 130, 288, 261, 271),
    ('SOUND TEST', 130, 288, 301, 311), ('SAVE', 130, 288, 341, 351), ('LOAD', 130, 288, 381, 391),
    ('VOCALS', 130, 288, 421, 431), ('SUBTITLES', 130, 288, 460, 471),
    ('VIBRATION', 290, 512, 13, 23), ('BOW CONTROL', 290, 512, 53, 63), ('SETUP', 290, 512, 93, 103),
    ('OPENING EDIT', 290, 512, 197, 207), ('VARIATION', 290, 512, 237, 247), ('REPEAT', 290, 512, 277, 287),
    ('REPLAY', 290, 512, 317, 327), ('BACK', 290, 512, 357, 367), ('MOVIES', 290, 512, 397, 408),
    ('ENDINGS', 290, 512, 436, 447),
]
# H, which no label of that size has but CHARACTER RESET (its letters touch): (x0, x1, line top)
P4_H = (150, 158, 499)
# the headings' letters (picture 9, 8-bit): (text, x0, x1, top, bottom); the CONTROLLER heading's pad
P9_SOURCES = [('SETTINGS', 330, 512, 2, 32), ('SOUND', 340, 512, 35, 64), ('CONTROLLER', 326, 512, 97, 127),
              ('OPENING', 326, 512, 194, 224)]
PAD = (278, 97, 322, 127)
SLANT = 0.25   # the headings' italic: a row's shift per row of height


def runs(on):
    out, x = [], 0
    while x < len(on):
        if on[x]:
            x0 = x
            while x < len(on) and on[x]:
                x += 1
            out.append((x0, x))
        x += 1
    return out


def shear(arr, slant, back=False, fill=0):
    """an italic picture's rows shifted upright (each row left by slant x its height over the bottom row), or back"""
    h, w = arr.shape
    pad = int(round(slant * (h - 1)))
    out = np.full((h, w + pad), fill, arr.dtype)
    for y in range(h):
        s = int(round(slant * (h - 1 - y)))
        if back:
            out[y, s:s + w] = arr[y]
        else:
            out[y, pad - s:pad - s + w] = arr[y]
    return out


def cut(ind, ink, sources, top, height, slant=0.0, clear=0):
    """{letter: (index columns, ink columns)} with the letter gap and space width, the letters cut where a source's
    runs of ink match its letters (touching letters split at the thinnest column, 5 times at most); slant: italic
    letters, cut upright (shear)"""
    cands, gaps, spaces = {}, [], []
    for text, x0, x1, t, b in sources:
        rows = slice(t - top, t - top + height)
        a = ink[rows, x0:x1].copy()
        src = ind[rows, x0:x1].copy()
        if slant:
            a, src = shear(a, slant), shear(src, slant, fill=clear)
        r = runs(a.any(0))
        letters = [c for c in text if c != ' ']
        splits = 0
        for _ in range(5):
            if len(r) >= len(letters):
                break
            splits += 1
            i = max(range(len(r)), key=lambda j: r[j][1] - r[j][0])
            s0, s1 = r[i]
            if s1 - s0 < 8:
                break
            col = a[:, s0:s1].sum(0)
            m = s0 + 3 + int(np.argmin(col[3:-3]))
            r[i:i + 1] = [(s0, m), (m + 1 if col[m - s0] else m, s1)]
        if len(r) != len(letters):
            print(f'  (letters of {text}: {len(r)} runs for {len(letters)} letters, left out)')
            continue
        n = 0
        for wi, w in enumerate(text.split(' ')):
            for ci, ch in enumerate(w):
                s0, s1 = r[n]
                cands.setdefault(ch, []).append(((x0 != 130, splits), (src[:, s0:s1].copy(), a[:, s0:s1].copy())))
                if ci:
                    gaps.append(s0 - r[n - 1][1])
                elif wi:
                    spaces.append(s0 - r[n - 1][1])
                n += 1
    found = {c: min(v, key=lambda t: t[0])[1] for c, v in cands.items()}   # (the Settings column's letters first)
    gap = int(np.median(gaps)) if gaps else 2
    return found, gap, int(np.median(spaces)) if spaces else 3 * gap


def heading(ind, ink, pal, clear, text, hh, grow=2):
    """a heading word in picture 9's italic letters: each letter cut upright where its grey fill's columns end (the
    letters' dark outlines touch), its outline with it (grow columns each side), laid at the fill's own spacing (the
    outlines overlapping as they do in the stock headings), slanted back"""
    fill = ink & (pal[:, :3].sum(1)[ind] > 300)
    glyphs, gaps = {}, []
    for word_text, x0, x1, t, _ in P9_SOURCES:
        rows = slice(t, t + hh)
        f = shear(fill[rows, x0:x1].copy(), SLANT)
        a = shear(ink[rows, x0:x1].copy(), SLANT)
        src = shear(ind[rows, x0:x1].copy(), SLANT, fill=clear)
        r = runs(f.any(0))
        letters = [c for c in word_text if c != ' ']
        while 0 < len(r) < len(letters):   # (letters whose fills touch: the widest run split at its thinnest column)
            i = max(range(len(r)), key=lambda j: r[j][1] - r[j][0])
            s0, s1 = r[i]
            if s1 - s0 < 20:
                break
            col = f[:, s0:s1].sum(0)
            m = s0 + 6 + int(np.argmin(col[6:-6]))
            r[i:i + 1] = [(s0, m), (m + 1, s1)]
        if len(r) != len(letters):
            print(f'  (heading letters of {word_text}: {len(r)} runs for {len(letters)} letters, left out)')
            continue
        for i, ch in enumerate(letters):
            s0, s1 = r[i]
            if i:
                gaps.append(s0 - r[i - 1][1])
            c0, c1 = max(0, s0 - grow), min(f.shape[1], s1 + grow)
            own = np.zeros_like(f)   # (its outline: the ink within grow of its own fill, not a neighbour's)
            own[:, s0:s1] = f[:, s0:s1]
            near = own.copy()
            for dy in range(-grow, grow + 1):
                for dx in range(-grow, grow + 1):
                    near |= np.roll(np.roll(own, dy, 0), dx, 1)
            gi = (a & near)[:, c0:c1]
            glyphs.setdefault(ch, (src[:, c0:c1].copy(), gi, s1 - s0))
    missing = sorted({c for c in text if c != ' ' and c not in glyphs})
    if missing:
        raise SystemExit(f'no {"".join(missing)} among the heading letters for {text}')
    gap = int(np.median(gaps)) if gaps else 2
    width = sum(glyphs[c][2] + gap if c != ' ' else 3 * gap + 6 for c in text) + 2 * grow
    out, oink = np.full((hh, width), clear), np.zeros((hh, width), bool)
    x = grow
    for c in text:
        if c == ' ':
            x += 3 * gap + 6
            continue
        g, gi, w = glyphs[c]
        at = x - grow
        sub, subi = out[:, at:at + g.shape[1]], oink[:, at:at + g.shape[1]]
        sub[gi] = g[gi]
        subi |= gi
        x += w + gap
    out, oink = out[:, :x - gap + grow], oink[:, :x - gap + grow]
    return shear(out, SLANT, True, clear), shear(oink, SLANT, True)


def word(glyphs, gap, space, text, clear, height):
    missing = sorted({c for c in text if c != ' ' and c not in glyphs})
    if missing:
        raise SystemExit(f'no {"".join(missing)} among the Options letters for {text}')
    cols, masks = [], []
    for i, c in enumerate(text):
        if c == ' ':
            cols.append(np.full((height, space - gap), clear)), masks.append(np.zeros((height, space - gap), bool))
            continue
        if i and text[i - 1] != ' ':
            cols.append(np.full((height, gap), clear)), masks.append(np.zeros((height, gap), bool))
        cols.append(glyphs[c][0]), masks.append(glyphs[c][1])
    return np.concatenate(cols, 1), np.concatenate(masks, 1)


def place(img, ink, clear, w, at):
    out = np.full((img.shape[0], w), clear)
    if img.shape[1] > w:
        raise SystemExit(f'a word {img.shape[1]} wide in {w}')
    x = max(0, min(w - img.shape[1], at - img.shape[1] // 2))
    out[:, x:x + img.shape[1]] = np.where(ink, img, clear)
    return out


def tidy(ind, ink, clear, g):
    """the letters the general cut gets badly or not at all: B out of BOW CONTROL (the Settings column's has a doubled stem), H (only
    in CHARACTER RESET's narrow letters) as wide as the others, I with room at its sides"""
    t, x0, x1, top, bot = next(s for s in P4_SOURCES if s[0] == 'BOW CONTROL')
    g['B'] = cut(ind, ink, [(t, x0, x1, top, bot)], LABEL_TOP, LABEL_H)[0]['B']
    hx0, hx1, ht = P4_H
    rows = slice(ht - LABEL_TOP, ht - LABEL_TOP + LABEL_H)
    h, hk = ind[rows, hx0:hx1].copy(), ink[rows, hx0:hx1].copy()
    h[:LABEL_TOP], hk[:LABEL_TOP] = clear, False   # (a neighbour's pixel)
    m = h.shape[1] // 2
    g['H'] = tuple(np.concatenate([q[:, :m], np.repeat(q[:, m:m + 1], 4, 1), q[:, m:]], 1) for q in (h, hk))
    i, ik = g['I']
    g['I'] = (np.pad(i, ((0, 0), (1, 1)), constant_values=clear), np.pad(ik, ((0, 0), (1, 1))))
    # Q, which no label has: O with a tail, in O's own shades
    o, ok = (q.copy() for q in g['O'])
    full, half, faint = np.bincount(o[ok]).argmax(), o[LABEL_TOP + 1, 1], o[LABEL_TOP, 2]
    for y, x, v in ((9, 7, faint), (10, 7, half), (10, 8, full), (11, 8, full), (11, 9, full), (11, 10, full), (12, 9, half),
                    (12, 10, full), (12, 11, full), (12, 12, faint), (13, 11, half), (13, 12, half)):
        o[y, x], ok[y, x] = v, True
    g['Q'] = (o, ok)


def quantize(rgba, n=16):
    """an RGBA picture as (indices, n palette rows RGBA 0-255), index 0 clear"""
    a = np.asarray(rgba)
    on = a[..., 3] > 0
    ind = np.zeros(a.shape[:2], np.uint8)
    pal = [(0, 0, 0, 0)]
    if on.any():
        px = a[on]
        q = Image.fromarray(px.reshape(1, -1, 4), 'RGBA').quantize(n - 1, method=Image.FASTOCTREE)
        qp = q.getpalette('RGBA') if hasattr(q, 'getpalette') else None
        qi = np.asarray(q).reshape(-1)
        cols = np.array(qp, np.int32).reshape(-1, 4)[:n - 1]
        ind[on] = qi + 1
        pal += [tuple(c) for c in cols]
    pal += [(0, 0, 0, 0)] * (n - len(pal))
    return ind, pal


def ps2(c):   # RGBA 0-255 -> the stored bytes (alpha 0-0x80)
    r, g, b, a = (int(v) for v in c)
    return bytes((r, g, b, (a * 128 + 127) // 255))


def make(game_runan):
    import arch, port_german as PG, port_musou_battles as M, make_lang_words as LW, make_options as MO
    V = PG.View(arch.XBOX, game_runan)
    d = V.get(1275, False)
    ps = M.pics(d)
    # labels: picture 4's indices, its palette
    p4, c4 = PG._tim(d, ps[4])
    ind4 = PG._rows(d, p4, 0, p4['h'])
    ink4 = c4[:, 3][ind4] > 40
    clear4 = int(np.bincount(ind4[~ink4]).argmax())
    g4, gap4, space4 = cut(ind4, ink4, P4_SOURCES, LABEL_TOP, LABEL_H)
    tidy(ind4, ink4, clear4, g4)
    H = 2 * HEAD_H + LABEL_H * len(LABELS) + WORD_H * ((len(VALUES) + 1) // 2) + 4
    if H > 1024:
        raise SystemExit(f'the sheet is {H} high')
    sheet = np.zeros((H, SHEET_W), np.uint8)
    pal_ind = np.zeros((H, SHEET_W), np.uint8)   # (which palette a pixel's index is in: for the preview)
    for k, text in enumerate(LABELS):
        img, ink = word(g4, gap4, space4, text, clear4, LABEL_H)
        row = text == SETTINGS_ROW
        if row and img.shape[1] > LABEL_FIT:   # (as CHARACTER RESET is: closer letters, then narrower)
            img, ink = word(g4, max(1, gap4 - 1), max(2, space4 - 2), text, clear4, LABEL_H)
        if row and img.shape[1] > LABEL_FIT:
            pick = np.linspace(0, img.shape[1] - 1, LABEL_FIT).round().astype(int)
            img, ink = img[:, pick], ink[:, pick]
        y = HEAD_H + LABEL_H * k
        sheet[y:y + LABEL_H, :LABEL_W] = place(img, ink, clear4, LABEL_W, LABEL_CENTRE if row else LABEL_W // 2)
        sheet[y:y + LABEL_H, LABEL_W:] = clear4
    pal0 = [bytes(int(v) for v in c) for c in c4]   # (picture 4's palette as stored: PS2 alpha already)
    # value words: the LANGUAGE row's look, in 16 colours
    vy = HEAD_H + LABEL_H * len(LABELS)
    words = Image.new('RGBA', (2 * WORD_W, WORD_H * ((len(VALUES) + 1) // 2)), (0, 0, 0, 0))
    for k, t in enumerate(VALUES):
        words.paste(LW.word(0, t), (WORD_W * (k % 2), WORD_H * (k // 2)))
    wi, wp = quantize(words)
    sheet[vy:vy + wi.shape[0], :] = wi
    pal_ind[vy:vy + wi.shape[0], :] = 1
    pal1 = [ps2(c) for c in wp]
    img, ink = word(g4, gap4, space4, OVER_WORDS, clear4, LABEL_H)
    sheet[vy:vy + LABEL_H, :LABEL_W] = place(img, ink, clear4, LABEL_W, LABEL_W // 2)
    sheet[vy:vy + LABEL_H, LABEL_W:] = clear4
    pal_ind[vy:vy + LABEL_H] = 0
    # the heading: picture 9's letters and pad, in 16 colours
    p9, c9 = PG._tim(d, ps[9])
    ind9 = PG._rows(d, p9, 0, p9['h'])
    ink9 = c9[:, 3][ind9] > 40
    clear9 = int(np.bincount(ind9[~ink9]).argmax())
    hh = HEAD_H - 2
    x0, y0, x1, y1 = PAD
    pad = ind9[y0:y1, x0:x1]
    padink = ink9[y0:y1, x0:x1]
    padrows = np.full((hh, pad.shape[1]), clear9)
    padmask = np.zeros((hh, pad.shape[1]), bool)
    off = (hh - pad.shape[0]) // 2
    padrows[off:off + pad.shape[0]] = pad
    padmask[off:off + pad.shape[0]] = padink
    heads = np.zeros((2 * HEAD_H, SHEET_W, 4), np.uint8)
    widths = []
    for k, text in enumerate(('PC OPTIONS', 'CONTROLS')):
        img, ink = heading(ind9, ink9, c9, clear9, text, hh)
        full = np.concatenate([padrows, np.full((hh, 6), clear9), img], 1)
        fink = np.concatenate([padmask, np.zeros((hh, 6), bool), ink], 1)
        if full.shape[1] > SHEET_W:
            raise SystemExit(f'the heading {text} is {full.shape[1]} wide')
        rgb = c9[full]
        rgb[..., 3] = np.where(fink, np.minimum(rgb[..., 3] * 2, 255), 0)   # (picture 9's alpha is the PS2's 0-0x80)
        heads[k * HEAD_H + 1:k * HEAD_H + 1 + hh, :full.shape[1]] = rgb
        widths.append(full.shape[1])
    hi, hp = quantize(Image.fromarray(heads, 'RGBA'))
    end = H - 4 - HEAD_H
    sheet[:HEAD_H], sheet[end:end + HEAD_H] = hi[:HEAD_H], hi[HEAD_H:]
    pal_ind[:HEAD_H] = pal_ind[end:] = 2
    pal2 = [ps2(c) for c in hp]
    img_b = bytes((int(sheet.flat[i]) & 15) | ((int(sheet.flat[i + 1]) & 15) << 4) for i in range(0, sheet.size, 2))
    clut = b''.join(pal0 + pal1 + pal2)
    tim = MO.header(SHEET_W, H, 4, 48, len(img_b), len(clut)) + img_b + clut
    return tim, sheet, pal_ind, (c4, wp, hp), widths


def main(outdir, preview=None):
    tim, sheet, pal_ind, pals, head_w = make(outdir)
    with open(os.path.join(outdir, 'pc_options.tm2'), 'wb') as f:
        f.write(tim)
    if preview:
        c4, wp, hp = pals
        p0 = np.array(c4, np.int32).copy()
        p0[:, 3] = np.minimum(p0[:, 3] * 2, 255)
        lut = [p0, np.array(wp, np.int32), np.array(hp, np.int32)]
        rgba = np.zeros(sheet.shape + (4,), np.int32)
        for k in range(3):
            m = pal_ind == k
            rgba[m] = lut[k][sheet[m]]
        bg = Image.new('RGBA', (SHEET_W, sheet.shape[0]), (60, 40, 30, 255))
        bg.alpha_composite(Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), 'RGBA'))
        bg.resize((SHEET_W * 2, sheet.shape[0] * 2), Image.NEAREST).save(preview)
    print(f'pc_options.tm2: headings {head_w} wide, {len(LABELS)} labels, {len(VALUES)} words')


if __name__ == '__main__':
    main(*sys.argv[1:3])
