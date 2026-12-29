r"""The Options' LANGUAGE and VOCALS rows' value words: py -3 make_lang_words.py <xl\runan> [preview.png]

xl\runan\lang_words.tm2: a 256 x 256 32-bit TIM2. Left column (x 0-127), row k (24 pixels) the LANGUAGE row's word of
value k: ENGLISH, FRANÇAIS, DEUTSCH,
日本語, 한국어, 中文 PS2, 中文 RE (the two Chinese packs: the Taiwanese PS2 release's and the Remaster's; each language
in its own name, as the European Xbox's row shows FRANÇAIS and DEUTSCH), drawn in the style of the Options' chosen
value words (the Xbox's Options bank picture 6: a yellow fill, a black outline, 14-pixel capitals). OFF is the
Options' own picture (src/game/xl_options.cpp draws its highlighted OFF, which a language pack translates). The
letters come from the fonts Windows has (Bahnschrift, Yu Gothic, Malgun Gothic, Microsoft JhengHei / YaHei): made by
the setup on the player's machine, no font is shipped.
Right column (x 128-255): the VOCALS row's voice mod words, ENGLISH TYPE B / C, FRANÇAIS TYPE B / C, DEUTSCH TYPE B / C
(src/game/xl_options.cpp kVocalWord); its language values use the left column's words."""
import os, struct, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H, ROW = 128, 256, 24
SHEET_W = 2 * W
WORDS = ['ENGLISH', 'FRAN\u00c7AIS', 'DEUTSCH', '\u65e5\u672c\u8a9e', '\ud55c\uad6d\uc5b4', '\u4e2d\u6587 PS2',
         '\u4e2d\u6587 RE']
TYPE_WORDS = ['ENGLISH TYPE B', 'ENGLISH TYPE C', 'FRANÇAIS TYPE B', 'FRANÇAIS TYPE C', 'DEUTSCH TYPE B',
              'DEUTSCH TYPE C']
FONTS = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts')
LATIN = [('bahnschrift.ttf', 'Bold SemiCondensed'), ('arialnb.ttf', None), ('arialbd.ttf', None)]
_ZH = ['msjhbd.ttc', 'msjh.ttc', 'msyhbd.ttc', 'msyh.ttc', 'simhei.ttf']
CJK = {3: ['YuGothB.ttc', 'msgothic.ttc'], 4: ['malgunbd.ttf', 'malgun.ttf'], 5: _ZH, 6: _ZH}
FILL, OUTLINE = (205, 195, 14), (5, 5, 5)


def font(k, size):
    names = CJK.get(k, [n for n, _ in LATIN])
    for n in names:
        p = os.path.join(FONTS, n)
        if not os.path.isfile(p):
            continue
        f = ImageFont.truetype(p, size)
        var = dict(LATIN).get(n)
        if var:
            try:
                f.set_variation_by_name(var)
            except Exception:
                pass
        return f
    raise SystemExit(f'no font for {WORDS[k]!r} in {FONTS} (looked for {names})')


def word(k, text=None):
    """the word's RGBA band, 128 x 24: centred, capitals 17 high, as the VOCALS row's ENGLISH shows, a 1-pixel black
    outline (text: a Latin word of its own in value k's font, the TYPE B / C ones, shrunk to fit)"""
    text = text or WORDS[k]
    size = 24 if k < 3 else 20
    f = font(k, size)
    band = Image.new('L', (W * 2, ROW * 2), 0)
    d = ImageDraw.Draw(band)
    x0, y0, x1, y1 = d.textbbox((0, 0), text, font=f)
    while x1 - x0 > W - 6 and size > 10:   # (narrower than the band, with room for the outline)
        size -= 1
        f = font(k, size)
        x0, y0, x1, y1 = d.textbbox((0, 0), text, font=f)
    tx, ty = (W - (x1 - x0)) // 2 - x0, (ROW - (y1 - y0)) // 2 - y0
    d.text((tx, ty), text, font=f, fill=255)
    fill = band.crop((0, 0, W, ROW))
    outline = fill.filter(ImageFilter.MaxFilter(3))
    out = Image.new('RGBA', (W, ROW), (0, 0, 0, 0))
    out.paste(Image.new('RGBA', (W, ROW), OUTLINE + (255,)), (0, 0), outline)
    out.paste(Image.new('RGBA', (W, ROW), FILL + (255,)), (0, 0), fill)
    return out


def tim2_32(img):
    """a one-picture 32-bit TIM2 as tools\\xl\\make_options.py writes opt_bars (alpha 0xFF opaque)"""
    px = img.tobytes()
    fh = b'TIM2' + struct.pack('<BBH', 4, 0, 1) + bytes(8)
    ph = bytearray(48)
    struct.pack_into('<IIIHHBBBBHH', ph, 0, 48 + len(px), 0, len(px), 48, 0, 0, 1, 0, 3, img.width, img.height)
    return fh + bytes(ph) + px


def main(outdir, preview=None):
    sheet = Image.new('RGBA', (SHEET_W, H), (0, 0, 0, 0))
    for k in range(len(WORDS)):
        sheet.paste(word(k), (0, ROW * k))
    for k, t in enumerate(TYPE_WORDS):
        sheet.paste(word(0, t), (W, ROW * k))
    with open(os.path.join(outdir, 'lang_words.tm2'), 'wb') as f:
        f.write(tim2_32(sheet))
    if preview:
        bg = Image.new('RGBA', (SHEET_W, H), (60, 40, 30, 255))
        bg.alpha_composite(sheet)
        bg.resize((SHEET_W * 3, H * 3), Image.NEAREST).save(preview)
    print(f'lang_words.tm2: {len(WORDS)} words, {len(TYPE_WORDS)} voice mod words')


if __name__ == '__main__':
    main(*sys.argv[1:3])
