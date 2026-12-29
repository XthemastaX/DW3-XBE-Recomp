r"""The Settings page's LANGUAGE label: py -3 make_lang_labels.py <xl\runan> [preview.png]

The Options bank (linkdataUS 1275) picture 4 holds the row labels as 192 x 40 boxes in its middle column (x 96, box k
at y 8 + 40k: 1 DIFFICULTY ... 10 VOCALS, 11 SUBTITLES, 12 CHARACTER RESET; sprites 0x20 / 0x21 draw 10 and 11).
The SUBTITLES row is the LANGUAGE row now (src/game/xl_options.cpp), so its label is composed from the picture's own
letters (cut out of the other labels: the same grey spaced capitals), centred in its box:
- English: LANGUAGE, written here to xl\runan\lang_labels.bin ("LBLS", u32 n, n x {u32 picture w, h, box u, v, w, h,
  u32 crc32 of the box's packed 4-bit rows as the stock picture has them, the new rows}): the game lays it over the
  stock picture as the bank is converted (src/game/xl_options.cpp, LangLabels), so the archive stays the Xbox's.
- a PAL pack (tools\xl\port_german.py relabel()): its own LANGUAGE word (SPRACHE / LANGUE, the European label at the
  VOCALS place) moved to box 11, and box 10 (VOCALS) composed: STIMMEN, DOUBLAGE (the French labels have no X for
  VOIX)."""
import os, struct, sys, zlib
import numpy as np

U, V0, W, H, STEP = 96, 8, 192, 40, 40
BAND, LEFT = (6, 25), 34   # a label's text rows in its box; its columns from x U + 34 (the values column ends before)
PIC = 4
# the labels of boxes 1-12, as each language's picture spells them (two-line ones left out: None)
ROWS = {
    'en': ['DIFFICULTY', 'EVENTS', 'DEFAULT', 'SPEAKER', 'BGM VOLUME', 'SE VOLUME', 'SOUND TEST', 'SAVE', 'LOAD',
           'VOCALS', 'SUBTITLES', None],
    'de': ['SCHWIERIGKEIT', 'GESCHEHEN', 'VORGABE', 'BOXEN', 'BGM-LAUTSTÄRKE', 'SE-LAUTSTÄRKE', 'KLANGTEST',
           'SPEICHERN', 'LADEN', 'SPRACHE', 'UNTERTITEL', None],
    'fr': ['DIFFICULTÉ', 'ÉVÉNEMENT', 'DÉFAUT', 'H.P.', 'BGM VOLUME', 'SE VOLUME', 'TEST SON',
           'SAUVER', 'CHARGER', 'LANGUE', 'SOUS-TITRES', None],
}
LANGUAGE_WORD = {'en': 'LANGUAGE'}            # box 11 composed (the packs move their own word there)
VOCALS_WORD = {'de': 'STIMMEN', 'fr': 'DOUBLAGE'}   # box 10 composed in a pack


def box(ind, k):
    return ind[V0 + STEP * k:V0 + STEP * k + H, U:U + W]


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


def ink_height(a):
    rows = np.where(a.any(1))[0]
    return int(rows[-1] - rows[0] + 1) if len(rows) else 0


def glyphs(ind, alpha, lang, height=None):
    """{letter: (40 x w index columns, 40 x w ink mask)}, the letter gap and the space's width, from the labels. Each
    letter from a label cut without splitting touching letters when there is one, and of the label's height closest to
    height (the European labels come in two sizes)"""
    cands, gaps, spaces = {}, [], []
    for k, text in enumerate(ROWS[lang], 1):
        if not text:
            continue
        b, a = box(ind, k), box(alpha, k) > 40
        a[:BAND[0]], a[BAND[1]:], a[:, :LEFT] = False, False, False   # (the label's text only: not the values' tails)
        r = runs(a.any(0))
        letters = [c for c in text if c != ' ']
        # letters that touch (VO in VOLUME, FF in DIFFICULTY): the widest run split at its thinnest column, twice at most
        splits = 0
        for _ in range(2):
            if len(r) >= len(letters):
                break
            splits += 1
            i = max(range(len(r)), key=lambda j: r[j][1] - r[j][0])
            x0, x1 = r[i]
            ink = a[:, x0:x1].sum(0)
            m = x0 + 3 + int(np.argmin(ink[3:-3]))
            r[i:i + 1] = [(x0, m), (m + 1 if ink[m - x0] else m, x1)]
        if len(r) != len(letters):
            continue
        words = text.split(' ')
        hk = ink_height(a)
        n = 0
        for wi, w in enumerate(words):
            for ci, c in enumerate(w):
                x0, x1 = r[n]
                cands.setdefault(c, []).append((splits, abs(hk - height) if height else 0, k,
                                                (b[:, x0:x1].copy(), a[:, x0:x1].copy())))
                if ci:
                    gaps.append(x0 - r[n - 1][1])
                elif wi:
                    spaces.append(x0 - r[n - 1][1])
                n += 1
    found = {c: min(v, key=lambda t: t[:3])[3] for c, v in cands.items()}
    gap = int(np.median(gaps)) if gaps else 2
    space = int(np.median(spaces)) if spaces else 3 * gap
    return found, gap, space


def text_ink(alpha, k):
    a = box(alpha, k) > 40
    a[:BAND[0]], a[BAND[1]:], a[:, :LEFT] = False, False, False
    return a


def centre(alpha, k):
    """the column the box's word is centred on (its sprite puts the word there on screen: the boxes are not drawn at
    the same x, SUBTITLES' 20 to the left of VOCALS')"""
    cols = np.where(text_ink(alpha, k).any(0))[0]
    return (int(cols[0]) + int(cols[-1])) // 2 if len(cols) else W // 2


def place(img, ink, clear, at):
    """img's inked pixels in a clear box, centred on column at"""
    out = np.full((H, W), clear)
    x = max(0, min(W - img.shape[1], at - img.shape[1] // 2))
    out[:, x:x + img.shape[1]] = np.where(ink, img, clear)
    return out


def compose(ind, alpha, lang, word, clear, height=None, at=W // 2):
    """the word as a 40 x 192 box of the picture's indices, centred on column at, its letters cut from the labels"""
    g, gap, space = glyphs(ind, alpha, lang, height)
    missing = [c for c in word if c != ' ' and c not in g]
    if missing:
        raise SystemExit(f'{lang}: no {"".join(missing)} in the Options labels for {word}')
    cols, masks = [], []
    for i, c in enumerate(word):
        if c == ' ':
            cols.append(np.full((H, space - gap), clear)), masks.append(np.zeros((H, space - gap), bool))
            continue
        if i and word[i - 1] != ' ':
            cols.append(np.full((H, gap), clear)), masks.append(np.zeros((H, gap), bool))
        cols.append(g[c][0]), masks.append(g[c][1])
    img, ink = np.concatenate(cols, 1), np.concatenate(masks, 1)
    if img.shape[1] > W:
        raise SystemExit(f'{lang}: {word} is {img.shape[1]} wide, the box {W}')
    return place(img, ink, clear, at)


def relabel(ind, alpha, lang):
    """a pack's picture 4 indices: its LANGUAGE word to box 11, box 10 composed (in place)"""
    clear = int(np.bincount(box(ind, 11)[~(box(alpha, 11) > 40)]).argmax())
    a10 = text_ink(alpha, 10)
    c10, c11 = centre(alpha, 10), centre(alpha, 11)
    new10 = compose(ind, alpha, lang, VOCALS_WORD[lang], clear, ink_height(a10), c10)   # (as tall as the word beside it)
    cols = np.where(a10.any(0))[0]
    word = box(ind, 10)[:, cols[0]:cols[-1] + 1]
    new11 = place(word, a10[:, cols[0]:cols[-1] + 1], clear, c11)
    box(ind, 11)[:] = new11
    box(ind, 10)[:] = new10


def packed(rows):
    return bytes((rows[:, 0::2] & 15) | ((rows[:, 1::2] & 15) << 4).astype(np.uint8).reshape(-1)) \
        if False else ((rows[:, 0::2] & 15) | ((rows[:, 1::2] & 15) << 4)).astype(np.uint8).tobytes()


def main(outdir, preview=None):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import arch, port_german as PG, port_musou_battles as M
    V = PG.View(arch.XBOX, os.path.join(outdir))
    d = V.get(1275, False)
    p, c = PG._tim(d, M.pics(d)[PIC])
    ind = PG._rows(d, p, 0, p['h'])
    alpha = c[:, 3][ind]
    clear = int(np.bincount(box(ind, 11)[~(box(alpha, 11) > 40)]).argmax())
    a11 = text_ink(alpha, 11)
    new11 = compose(ind, alpha, 'en', LANGUAGE_WORD['en'], clear, ink_height(a11), centre(alpha, 11))
    old = packed(box(ind, 11))
    entry = struct.pack('<7I', p['w'], p['h'], U, V0 + STEP * 11, W, H, zlib.crc32(old)) + packed(new11)
    with open(os.path.join(outdir, 'lang_labels.bin'), 'wb') as f:
        f.write(b'LBLS' + struct.pack('<I', 1) + entry)
    if preview:
        from PIL import Image
        rgba = c[new11].astype(np.uint8)
        rgba[..., 3] = np.maximum(rgba[..., 3], 1) * 2
        bg = Image.new('RGBA', (W, H), (60, 40, 30, 255))
        bg.alpha_composite(Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), 'RGBA'))
        bg.resize((W * 3, H * 3), Image.NEAREST).save(preview)
    print('lang_labels.bin: LANGUAGE over SUBTITLES')


if __name__ == '__main__':
    main(*sys.argv[1:3])
