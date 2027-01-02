"""The main menu's two-choice bars for Versus Mode with three or four controllers (dw3/src/game/guard_versus.cpp):
TEAM BATTLE / FREE-FOR-ALL and NO TROOPS / WITH TROOPS, drawn here in the look of XL's XTREME / ORIGINAL bar
(make_menu.py): 288x96, 4-bit, two 48-line rows, white letters with a grey edge. Written as a C++ header, each
picture's pixels as runs: a byte is (length - 1) << 4 | colour.
    py -3.14 make_versus_bars.py <out .h> [preview .png]"""
import os, sys
from PIL import Image, ImageChops, ImageDraw, ImageFont

W, H, UP = 288, 96, 8
FONT = os.path.join(os.environ['WINDIR'], 'Fonts', 'arialbi.ttf')
# XL's: clear, the edge's grey ever more solid, then the letters up to white (alpha 0x80 is solid)
PALETTE = [(0, 0)] + [(106, a) for a in (8, 28, 61, 93, 112, 128)] + [(g, 128) for g in (116, 127, 137, 161, 183, 195, 215, 230, 253)]
BARS = (('kTeamsBar', 'TEAM BATTLE', 'FREE-FOR-ALL'), ('kTroopsBar', 'NO TROOPS', 'WITH TROOPS'))
CAP, DOWN, WIDEST, EDGE = 25, 2, 240, 4     # the letters' height, how far below the middle, the longest line, the edge (measured on XL's)

def mask(text, edge):
    f = ImageFont.truetype(FONT, 100 * UP // 4)
    x0, y0, x1, y1 = f.getbbox(text)
    m = Image.new('L', (x1 - x0, y1 - y0)); ImageDraw.Draw(m).text((-x0, -y0), text, font=f, fill=255)
    h = CAP * UP; w = min(round(m.width * h / m.height * 1.08), WIDEST * UP)
    row = Image.new('L', (W * UP, H // 2 * UP)); row.paste(m.resize((w, h), Image.LANCZOS), ((W * UP - w) // 2, (H // 2 * UP - h) // 2 + DOWN * UP))
    if edge:    # grown by a disc
        px = Image.new('L', row.size); r = int(EDGE * UP)
        for dy in range(-r, r + 1, 2):
            s = int((r * r - dy * dy) ** .5)
            for dx in {-s, -s // 2, 0, s // 2, s}:
                px = ImageChops.lighter(px, ImageChops.offset(row, dx, dy))
        row = px
    return row.resize((W, H // 2), Image.BOX)

def picture(rows):
    out = []
    for text in rows:
        for e, f in zip(mask(text, True).get_flattened_data(), mask(text, False).get_flattened_data()):
            if f > 8:
                g = 106 + f * 147 / 255; out.append(min(range(6, 16), key=lambda i: abs(PALETTE[i][0] - g)))
            else:
                out.append(min(range(7), key=lambda i: abs(PALETTE[i][1] - e * 128 / 255)))
    return out

def runs(p):
    b, i = [], 0
    while i < len(p):
        n = 1
        while n < 16 and i + n < len(p) and p[i + n] == p[i]: n += 1
        b.append((n - 1) << 4 | p[i]); i += n
    return b

def main(out, preview=None):
    t = ['// made by tools/xl/make_versus_bars.py: the main menu bars of Versus Mode for three or four, ' + f'{W}x{H}, 4-bit,',
         '// a byte is (length - 1) << 4 | colour', '#pragma once', '#include <cstdint>', '',
         'constexpr uint8_t kVersusBarColours[16][4] = {   // red, green, blue, alpha (0x80 solid)']
    t += ['    ' + ' '.join('{%d, %d, %d, %d},' % (g, g, g, a) for g, a in PALETTE[i:i + 4]) for i in range(0, 16, 4)] + ['};']
    seen = Image.new('RGB', (W * 2, H * 4), (40, 24, 60))
    for k, (name, *rows) in enumerate(BARS):
        p = picture(rows); b = runs(p); t.append(f'constexpr uint8_t {name}[] = {{   // {rows[0]} / {rows[1]}')
        t += ['    ' + ' '.join('%d,' % v for v in b[i:i + 32]) for i in range(0, len(b), 32)] + ['};']
        im = Image.new('RGBA', (W, H)); im.putdata([(PALETTE[v][0],) * 3 + (min(255, PALETTE[v][1] * 2),) for v in p])
        im = im.resize((W * 2, H * 2)); seen.paste(im, (0, k * H * 2), im); print(name, len(b), 'bytes')
    open(out, 'w', newline='\n').write('\n'.join(t) + '\n')
    if preview: seen.save(preview)

main(*sys.argv[1:])
