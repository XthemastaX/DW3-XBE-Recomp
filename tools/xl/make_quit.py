r"""The QUIT GAME orb's pictures for the PC port's main menu (src/game/quit_game.cpp), in the place of XL's ORIGINAL orb
(XL's 7th orb, "LOAD ORIGINAL", which loaded the DW3 disc on the PS2).

The main menu bank is linkdataUS 1258 (40 TIM2s; XL's is LINKDAT2 2022). The orb ring draws, per item n (0/1 Continue,
2 Musou ... 7 Options, 8 QUIT GAME):
- the orb's label: rows of 32 lines in 1258 #27 (160 x 256, rows 0-7); XL's 2022 #8 is 160 x 288, row 8 ORIGINAL;
- the banner's lettering: rows of 112 lines in 1258 #24 (368 x 896); XL's 2022 #5 has LOAD ORIGINAL as its row 7
  (XL keeps one CONTINUE row, the Xbox two);
- the banner's picture: 1258 #31 + n (256 x 320); XL's ORIGINAL is 2022 #20 (two discs).

Writes into <out dir> (default <game folder>\xl\runan):
- quit_labels.tm2: 160 x 288 4-bit, the Xbox's #27 rows and palette, row 8 QUIT GAME made of the Xbox's own label
  letters (Q is OPTIONS' O with a tail); the header is XL's #8 (same size and format). The game loads it in #27's place.
- quit_banners.tm2: 368 x 1008 4-bit, the Xbox's #24 rows and palette, row 8 QUIT GAME in XL's style: XL's banner
  letters (CONTINUE's U I T, CHALLENGE's G, DATA BASE's A E, MUSOU's M, OPTIONS' O with a tail for Q) over the kanji
  of XL's LOAD ORIGINAL banner (its left and right kanji, the middle one, hidden there by the letters, from MUSOU MODE's
  banner), mapped into the Xbox palette. The game loads it in #24's place.
- quit_icon.tm2: XL's 2022 #20 (the discs) as it is, with its own palette. The game converts it past the bank.
    py -3 make_quit.py [out dir [preview .png]]

The base game's set (XL content off, or the Xbox disc alone: no XL art), into <game folder>\data:
- quit_labels.tm2 as above (it needs only the Xbox's art);
- quit_banners_base.tm2: row 8 QUIT GAME in the Xbox's own banner letters (the same serif italic as XL's) over MUSOU
  MODE's left kanji;
- quit_icon_base.tm2: a disc drawn in the style of the Xbox's book and controller pictures.
    py -3 make_quit.py --base <out dir> [preview .png]"""
import os, struct, sys

import numpy as np
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

OUT = arch.RUNAN


def tim2s(d):
    """offsets of the TIM2 files in a bank"""
    out, k = [], -1
    while True:
        k = d.find(b'TIM2', k + 1)
        if k < 0: return out
        out.append(k)


class Pic4:
    """a 4-bit TIM2 picture: indices (h, w), palette (16, 4) as stored (PS2 alpha), the file's bytes"""
    def __init__(self, d, at):
        tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, at + 16)
        assert it == 4 and ncol == 16 and clut == 64, (it, ncol, clut)
        self.w, self.h, self.hdr = w, h, bytes(d[at + 16:at + 16 + hdr])
        io = at + 16 + hdr
        raw = np.frombuffer(d[io:io + w * h // 2], np.uint8)
        self.ind = np.stack([raw & 15, raw >> 4], -1).reshape(h, w).copy()
        self.pal = np.frombuffer(d[io + img:io + img + 64], np.uint8).reshape(16, 4).copy()
        self.file = bytes(d[at:at + 16 + tot])


def write4(hdr, ind, pal):
    """a one-picture 4-bit TIM2 file with the given 48-byte picture header (sizes and height set from ind)"""
    h, w = ind.shape
    img = (ind[:, 0::2] | (ind[:, 1::2] << 4)).astype(np.uint8).tobytes()
    ph = bytearray(hdr)
    struct.pack_into('<III', ph, 0, len(ph) + len(img) + 64, 64, len(img))
    struct.pack_into('<HH', ph, 0x14, w, h)
    # GsTex0's TH (bits 30-33 of the qword at +0x18): the height's power of two, as the game's own headers have it
    tex0 = struct.unpack_from('<Q', ph, 0x18)[0]
    th = max(0, (h - 1).bit_length())
    struct.pack_into('<Q', ph, 0x18, (tex0 & ~(0xF << 30)) | (th << 30))
    fh = b'TIM2' + struct.pack('<BBH', 4, 0, 1) + bytes(8)
    return fh + bytes(ph) + img + pal.astype(np.uint8).tobytes()


def letters(ind, core, keep, reach):
    """the letters of a picture row: each core component (left to right) with the pixels nearest it within reach that
    keep allows; returns [(x0, x1, y0, y1, mask, dist)] in row coordinates"""
    lab, n = ndimage.label(core)
    dist, (iy, ix) = ndimage.distance_transform_edt(lab == 0, return_indices=True)
    owner = lab[iy, ix]
    out = []
    for i, sl in enumerate(ndimage.find_objects(lab)):
        if (lab[sl] == i + 1).sum() < 12: continue
        m = (owner == i + 1) & (dist <= reach) & (keep | core)
        out.append((sl[1].start, sl[1].stop, sl[0].start, sl[0].stop, m, dist))
    return sorted(out, key=lambda t: t[0])


def compose(row_h, width, pieces, gap, space, glyph_y0, pal_of, centre=None):
    """lays out letters (each (source ind row, letter) or None for a space) centred on centre (width / 2), the core tops at
    glyph_y0; overlapping pixels go to the letter whose core is nearer. Returns (ind, set mask)"""
    widths = [space if p is None else p[1][1] - p[1][0] for p in pieces]
    total = sum(widths) + gap * (len(pieces) - 1)
    x = (width if centre is None else 2 * centre) // 2 - total // 2
    ind = np.zeros((row_h, width), np.uint8)
    best = np.full((row_h, width), 1e9)
    for p, wd in zip(pieces, widths):
        if p is not None:
            src, (x0, x1, y0, y1, m, dist) = p
            ys, xs = np.nonzero(m)
            ty, tx = ys - y0 + glyph_y0, xs - x0 + x
            ok = (ty >= 0) & (ty < row_h) & (tx >= 0) & (tx < width)
            ys, xs, ty, tx = ys[ok], xs[ok], ty[ok], tx[ok]
            d = dist[ys, xs]
            win = d < best[ty, tx]
            ind[ty[win], tx[win]] = pal_of(src[ys[win], xs[win]])
            best[ty[win], tx[win]] = d[win]
        x += wd + gap
    return ind, best < 1e9


def first_run(row):
    """the length of the first run of set pixels in a row"""
    on = np.nonzero(row)[0]
    if not len(on): return 0
    off = np.nonzero(~row[on[0]:])[0]
    return int(off[0]) if len(off) else len(row) - on[0]


def font_tail(font, ow, oh, hull=False, size=400):
    """Q's tail from a system font of the same kind (Q minus O, rendered at size), mapped onto an O of ow x oh core
    pixels: the font's O box onto ours (the fonts were picked for an O of our weight: stem / width 0.21 for Arial Bold
    Italic and the labels' O, 0.21 for Constantia Bold Italic and the banners'). Returns the coverage (0-1) of the
    tail in our pixels from our O's top left corner, and the font's O stem in our pixels"""
    from PIL import Image, ImageDraw, ImageFont
    F = ImageFont.truetype(os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', font), size)
    def mask(ch):
        im = Image.new('L', (size * 2, size * 2), 0)
        ImageDraw.Draw(im).text((size // 2, size // 4), ch, font=F, fill=255)
        return np.array(im) > 127
    O, Q = mask('O'), mask('Q')
    ys, xs = np.nonzero(O)
    bx0, bx1, by0, by1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    sx, sy = ow / (bx1 - bx0), oh / (by1 - by0)
    ref = first_run(O[(by0 + by1) // 2])         # the O's left stroke, across its middle (font pixels)
    tail = Q & ~O
    lab, n = ndimage.label(tail)
    if n > 1:   # the tail (inside and outside the bowl), not the slivers where the two bowls differ
        sizes = ndimage.sum(tail, lab, range(1, n + 1))
        tail = np.isin(lab, [i + 1 for i, z in enumerate(sizes) if z >= 0.1 * sizes.max()])
    if hull:   # a straight tail crossing the bowl: its pieces inside and outside joined through the stroke
        from scipy.spatial import ConvexHull
        pts = np.argwhere(tail)[:, ::-1]
        h = ConvexHull(pts)
        im = Image.new('L', (Q.shape[1], Q.shape[0]), 0)
        ImageDraw.Draw(im).polygon([tuple(map(float, pts[v])) for v in h.vertices], fill=255)
        tail = np.array(im) > 127
        # into the counter half a stem deep (at the labels' 16 lines the whole bar would fill it)
        counter = ndimage.binary_fill_holes(O) & ~O
        tail &= ~ndimage.binary_erosion(counter, iterations=max(1, int(ref * 0.5)))
    ty, tx = np.nonzero(tail)
    wt = int(np.ceil((tx.max() + 1 - bx0) * sx)) + 1
    ht = int(np.ceil((ty.max() + 1 - by0) * sy)) + 1
    crop = Image.fromarray((tail[by0:by0 + int(round(ht / sy)), bx0:bx0 + int(round(wt / sx))] * 255).astype(np.uint8))
    cov = np.array(crop.resize((wt, ht), Image.BOX)) / 255.0
    return cov, ref * sx


def q_glyph(src, letter, core_idx, font, reach, hull=False):
    """Q made from the row's own O (letter, its core indices core_idx from dim to bright) and the tail of a system
    font of the same kind (font_tail), the tail's edge and outline / glow taken from the O's own by distance. The
    letter keeps the O's core box, so it is spaced as the O (the tail may run under the next letter, as a real Q's
    does). Returns a new source row and the letter."""
    x0, x1, y0, y1, m, dist = letter
    src = src.copy()
    h, w = src.shape
    core = m & np.isin(src, core_idx)
    oc = core[y0:y1, x0:x1]
    stem = first_run(oc[(y1 - y0) // 2])         # our O's left stroke across its middle
    cov, ref = font_tail(font, x1 - x0, y1 - y0, hull)
    full = np.zeros((h, w))
    ch, cw = min(cov.shape[0], h - y0), min(cov.shape[1], w - x0)
    full[y0:y0 + ch, x0:x0 + cw] = cov[:ch, :cw]
    steps = np.linspace(0.35, 0.8, len(core_idx))   # coverage to core index: the brighter, the fuller
    tail = (full >= steps[0]) & ~core
    for t, i in zip(steps, core_idx):
        src[tail & (full >= t)] = i
    core2 = core | tail
    d2 = ndimage.distance_transform_edt(~core2)
    # the O's outline / glow: its index at each distance from its core
    ring = []
    for r in range(1, reach + 1):
        band = m & ~core & (dist > r - 1) & (dist <= r)
        ring.append(int(np.bincount(src[band]).argmax()) if band.any() else int(src[0, 0]))
    new = ~core2 & (d2 <= reach) & ~(m & (dist <= d2))
    for r in range(1, reach + 1):
        src[new & (d2 > r - 1) & (d2 <= r)] = ring[r - 1]
    m2 = m | core2 | (d2 <= reach)
    return src, (x0, x1, y0, y1, m2, np.minimum(dist, d2)), stem, ref


def nearest(pal_from, pal_to):
    """maps each colour of pal_from to the nearest of pal_to (RGB by alpha, alpha)"""
    a = pal_from.astype(float); b = pal_to.astype(float)
    def key(p): return np.concatenate([p[:, :3] * p[:, 3:4] / 128.0, p[:, 3:4] * 2], 1)
    ka, kb = key(a), key(b)
    out = np.array([int(np.argmin(((kb - k) ** 2).sum(1))) for k in ka], np.uint8)
    return out


def labels(X, B):
    """the orb labels, from the Xbox's own (X unused: the header is the Xbox's #27 grown to 288 lines, as XL's #8 is)"""
    xb = Pic4(B, tim2s(B)[27])
    assert (xb.w, xb.h) == (160, 256)
    rows = [xb.ind[32 * r:32 * r + 32] for r in range(8)]
    keep = lambda s: (s != 0) & (s != 15)
    L = {r: letters(rows[r], np.isin(rows[r], (12, 13, 14)), keep(rows[r]), 4) for r in (0, 2, 5, 6, 7)}
    # CONTINUE (0), MUSOU (2), CHALLENGE (5), DATA BASE (6), OPTIONS (7)
    for r in L: assert len(L[r]) == {0: 8, 2: 5, 5: 9, 6: 8, 7: 7}[r], (r, [l[:4] for l in L[r]])
    # Q: OPTIONS' O and Arial Bold Italic's tail (the labels' heavy sans italic has no Q in the game's art)
    qsrc, q, stem, ref = q_glyph(rows[7], L[7][0], np.array([12, 13, 14]), 'arialbi.ttf', 3, hull=True)
    pieces = [(qsrc, q), (rows[0], L[0][6]), (rows[0], L[0][4]), (rows[0], L[0][3]), None,
              (rows[5], L[5][7]), (rows[6], L[6][1]), (rows[2], L[2][0]), (rows[6], L[6][7])]
    gap = int(round(np.median([L[0][i + 1][0] - L[0][i][1] for i in range(7)])))
    row, _ = compose(32, 160, pieces, gap, 7, L[0][0][2], lambda s: s)
    row[row == 0] = 15   # the Xbox's transparent (white, alpha 0) around the letters
    ind = np.concatenate(rows + [row], 0)
    return write4(xb.hdr, ind, xb.pal), ind, xb.pal


def banners(X, B):
    xl = Pic4(X, tim2s(X)[5])
    xb = Pic4(B, tim2s(B)[24])
    assert (xl.w, xl.h, xb.w, xb.h) == (368, 896, 368, 896)
    R = lambda r: xl.ind[112 * r:112 * r + 112]
    glow = np.array([1, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15])
    def layer(s):   # XL's letters: the white core (15) and the glow around it, within 5 pixels
        return letters(s, s == 15, np.isin(s, glow), 5)
    def kanji(s):   # the kanji behind: everything farther than 6 pixels from the letters' white
        k = s.copy()
        k[ndimage.distance_transform_edt(s != 15) <= 6] = 7
        return k
    L = {r: layer(R(r)) for r in (0, 1, 4, 5, 6)}
    # CONTINUE (0), MUSOU / MODE (1), CHALLENGE / MODE (4), DATA BASE (5), OPTIONS (6)
    top = lambda r: [l for l in L[r] if l[2] < 60]
    assert [len(L[0]), len(top(1)), len(top(4)), len(L[5]), len(L[6])] == [8, 5, 8, 8, 7], \
        [len(L[0]), len(top(1)), len(top(4)), len(L[5]), len(L[6])]
    # the backdrop: LOAD ORIGINAL's kanji (left and right, whole there) and MUSOU's left kanji in the middle
    k7, k1 = kanji(R(7)), kanji(R(1))
    back = np.full((112, 368), 7, np.uint8)
    back[:, :160] = k7[:, :160]
    back[:, 255:] = k7[:, 255:]
    cols = np.nonzero((k1[:, 80:160] != 7).any(0))[0] + 80
    mid = k1[:, cols.min():cols.max() + 1]
    at = (160 + 255) // 2 - mid.shape[1] // 2 + 1
    put = mid != 7
    back[:, at:at + mid.shape[1]][put] = mid[put]
    # Q: OPTIONS' O and Constantia Bold Italic's tail (the banners' serif italic has no Q in the game's art)
    qsrc, q, stem, ref = q_glyph(R(6), L[6][0], np.array([15]), 'constanz.ttf', 5)
    pieces = [(qsrc, q), (R(0), L[0][6]), (R(0), L[0][4]), (R(0), L[0][3]), None,
              (R(4), top(4)[6]), (R(5), L[5][1]), (R(1), top(1)[0]), (R(5), L[5][7])]
    gap = int(round(np.median([L[0][i + 1][0] - L[0][i][1] for i in range(7)])))
    space = L[5][4][0] - L[5][3][1] - gap   # DATA BASE's
    # centred where the Xbox's rows are (DATA BASE's middle: the box's slanted left end takes some width)
    centre = (L[5][0][0] + L[5][-1][1]) // 2
    row, mask = compose(112, 368, pieces, gap, space, L[0][0][2], lambda s: s, centre)
    # a letter's pixel where it is the more opaque one (its faint outer glow leaves the kanji)
    alpha = xl.pal[:, 3].astype(int)
    lett = mask & (alpha[row] >= alpha[back])
    # the letters to the nearest Xbox colours; the kanji to the Xbox kanji's darker browns (by XL's alpha steps)
    kan = np.array([1, 3, 3, 5, 5, 5, 6, 7, 5, 5, 5, 5, 5, 5, 5, 5], np.uint8)
    new = np.where(lett, nearest(xl.pal, xb.pal)[row], kan[back]).astype(np.uint8)
    trans = int(np.argmin(xb.pal[:, 3]))
    new[np.where(lett, row, back) == 7] = trans
    ind = np.concatenate([xb.ind, new], 0)
    return write4(xb.hdr, ind, xb.pal), ind, xb.pal


def banners_base(B):
    """the base game's QUIT GAME banner (no XL disc): the Xbox's own banner letters (the same serif italic as XL's) over
    MUSOU MODE's left kanji (the middle one of the XL version's backdrop), centred as the Xbox's rows are"""
    xb = Pic4(B, tim2s(B)[24])
    R = lambda r: xb.ind[112 * r:112 * r + 112]
    glow = np.array([4, 6, 8, 9, 10, 11, 12, 13, 14])   # the letters' orange glow (the kanji's browns are 0-3, 5, 6)
    def layer(s):
        return letters(s, s == 15, np.isin(s, glow), 5)
    def kanji(s):
        k = s.copy()
        k[ndimage.distance_transform_edt(s != 15) <= 6] = 7
        return k
    L = {r: layer(R(r)) for r in (0, 2, 5, 6, 7)}
    # CONTINUE (0), MUSOU / MODE (2), CHALLENGE / MODE (5), DATA BASE (6), OPTIONS (7)
    top = lambda r: [l for l in L[r] if l[2] < 60]
    assert [len(L[0]), len(top(2)), len(top(5)), len(L[6]), len(L[7])] == [8, 5, 9, 8, 7], \
        [len(L[0]), len(top(2)), len(top(5)), len(L[6]), len(L[7])]
    k2 = kanji(R(2))
    cols = np.nonzero((k2[:, 60:160] != 7).any(0))[0] + 60
    mid = k2[:, cols.min():cols.max() + 1]
    qsrc, q, stem, ref = q_glyph(R(7), L[7][0], np.array([15]), 'constanz.ttf', 5)
    pieces = [(qsrc, q), (R(0), L[0][6]), (R(0), L[0][4]), (R(0), L[0][3]), None,
              (R(5), top(5)[7]), (R(6), L[6][1]), (R(2), top(2)[0]), (R(6), L[6][7])]
    gap = int(round(np.median([L[0][i + 1][0] - L[0][i][1] for i in range(7)])))
    space = L[6][4][0] - L[6][3][1] - gap
    centre = (L[6][0][0] + L[6][-1][1]) // 2
    row, mask = compose(112, 368, pieces, gap, space, L[0][0][2], lambda s: s, centre)
    back = np.full((112, 368), 7, np.uint8)
    at = centre - mid.shape[1] // 2
    put = mid != 7
    back[:, at:at + mid.shape[1]][put] = mid[put]
    alpha = xb.pal[:, 3].astype(int)
    new = np.where(mask & (alpha[row] >= alpha[back]), row, back).astype(np.uint8)
    ind = np.concatenate([xb.ind, new], 0)
    return write4(xb.hdr, ind, xb.pal), ind, xb.pal


def icon_base(B):
    """the base game's QUIT GAME picture: a disc, white with soft grey shading, seen at an angle as the Xbox's book (DATA
    BASE's picture) is, in the Xbox's picture format (256 x 320 4-bit, OPTIONS' controller's header and palette)"""
    from PIL import Image, ImageDraw
    ref = Pic4(B, tim2s(B)[38])
    assert (ref.w, ref.h) == (256, 320)
    S = 4
    W, H = 256 * S, 320 * S
    cx, cy, rx, ry = 128 * S, 168 * S, 104 * S, 60 * S          # the disc seen at an angle: an ellipse
    lum = Image.new('L', (W, H), 0); a = Image.new('L', (W, H), 0)
    dl, da = ImageDraw.Draw(lum), ImageDraw.Draw(a)
    for t in range(6 * S, 0, -1):   # the disc's edge, its thickness below the face
        dl.ellipse([cx - rx, cy - ry + t, cx + rx, cy + ry + t], fill=150)
        da.ellipse([cx - rx, cy - ry + t, cx + rx, cy + ry + t], fill=255)
    da.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
    yy, xx = np.mgrid[0:H, 0:W]
    u, v = (xx - cx) / rx, (yy - cy) / ry
    r = np.sqrt(u * u + v * v)
    face = r <= 1
    shade = 235 - 30 * (u + v) / 2                                        # lit from the top left
    shade = shade + 18 * np.cos(np.arctan2(v, u) * 2 + 0.6) * (r > 0.34)   # the sheen across the data side
    Lf = np.array(lum, float)
    Lf[face] = np.clip(shade[face], 170, 255)
    Lf[face & (r <= 0.34)] = 200                                           # the label area's edge
    hub = face & (r <= 0.30)
    Lf[hub] = np.clip(shade[hub] + 10, 0, 255)
    Lf[face & (r <= 0.16)] = 185                                           # the hub ring
    A = np.array(a, float)
    A[r <= 0.09] = 0                                                       # the hole
    Lr = np.array(Image.fromarray(Lf.astype(np.uint8)).resize((256, 320), Image.LANCZOS), float)
    Ar = np.array(Image.fromarray(A.astype(np.uint8)).resize((256, 320), Image.BOX), float) / 255.0
    pal = ref.pal.astype(float)
    key = lambda p: np.concatenate([p[..., :3] * p[..., 3:4] / 128.0, p[..., 3:4] * 2], -1)
    kw, kp = key(np.stack([Lr, Lr, Lr, Ar * 128], -1)), key(pal)
    ind = np.argmin(((kw[..., None, :] - kp[None, None]) ** 2).sum(-1), -1).astype(np.uint8)
    return write4(ref.hdr, ind, ref.pal), ind, ref.pal


def main_base(outdir, prev=None):
    """the Xbox disc alone: the labels and the base game's banner and picture (tools/setup: <game folder>\\data)"""
    B = arch.xbox().get(1258)
    lab, lind, lpal = labels(None, B)
    ban, bind, bpal = banners_base(B)
    ico, iind, ipal = icon_base(B)
    os.makedirs(outdir, exist_ok=True)
    for name, d in (('quit_labels.tm2', lab), ('quit_banners_base.tm2', ban), ('quit_icon_base.tm2', ico)):
        open(os.path.join(outdir, name), 'wb').write(d)
        print(os.path.join(outdir, name), len(d))
    if prev:
        preview(prev, [(lind[192:], lpal), (bind[784:], bpal), (iind, ipal)])


def preview(path, parts):
    from PIL import Image
    ims = []
    for ind, pal in parts:
        c = pal[ind].astype(float)
        a = np.minimum(255, c[..., 3] * 2)[..., None] / 255.0
        bg = np.array([40, 20, 40], float)
        ims.append(Image.fromarray((c[..., :3] * a + bg * (1 - a)).astype(np.uint8)))
    w = sum(i.width for i in ims) + 8 * len(ims); h = max(i.height for i in ims)
    out = Image.new('RGB', (w, h), (0, 0, 0)); x = 0
    for i in ims: out.paste(i, (x, 0)); x += i.width + 8
    out.save(path)


def main(outdir=OUT, prev=None):
    X = arch.xl().get(2022)
    B = arch.xbox().get(1258)
    lab, lind, lpal = labels(X, B)
    ban, bind, bpal = banners(X, B)
    icon = Pic4(X, tim2s(X)[20])
    assert (icon.w, icon.h) == (256, 320)
    for name, d in (('quit_labels.tm2', lab), ('quit_banners.tm2', ban), ('quit_icon.tm2', icon.file)):
        open(os.path.join(outdir, name), 'wb').write(d)
        print(os.path.join(outdir, name), len(d))
    if prev:
        preview(prev, [(lind[192:], lpal), (bind[784:], bpal), (icon.ind, icon.pal)])


if __name__ == '__main__':
    if sys.argv[1:2] == ['--base']:
        main_base(*sys.argv[2:])
    else:
        main(*sys.argv[1:])
