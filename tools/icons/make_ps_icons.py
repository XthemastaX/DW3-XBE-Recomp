"""PlayStation button icons for the PC port's "Button icons" setting (src/game/button_icons.cpp).

Makes, from the Xbox disc and the PS2 DW3 and XL discs (tools\\xl\\arch.py), PlayStation versions of the three Xbox pictures
that show controller buttons. Each comes out as a whole TIM2 file of the same size and format as the Xbox picture,
named by the hash of the Xbox picture's pixels and palette (FNV-1a 64, the runtime matches pictures by it):
  - linkdataUS 1, the HUD atlas (1024x256 4-bit, 98 palettes of 16): its bottom row holds 13 24-pixel cells from x 376,
    each drawn with its own palette (cell n: palette 36 + n, from frame captures): A, B, Y, X, three d-pad pictures,
    L, R, START (2 cells), BACK (2 cells). The battle HUD and every menu's prompts ("Enter", "Return") use them.
    XL's atlas (LINKDAT2 0) has the same grid with circle, cross, triangle, square, the d-pad, L1, R1, START, L2 and
    R2, but in its own order (the game's meaning: circle where the Xbox has A). The port maps pad buttons by place
    (south = A, east = B, triggers = L/R), so the PlayStation pictures go by the button pressed: A <- cross,
    B <- circle, Y <- triangle, X <- square, L/R (the triggers) <- L2/R2, BACK <- SELECT (none on the PS2 discs: drawn
    here in the START's style and colours). Palettes 36..48 are XL's, moved with their pictures (cross blue, circle
    red, L2/R2 in L1/R1's greys, SELECT in START's colours).
  - linkdataUS 1258 picture 38, the Options orb's controller picture (Xbox Duke) <- PS2 linkdata 1561 picture 19
    (DualShock 2), same size and format.
  - linkdataUS 1275 picture 11, the controller settings' Duke picture (256x256 8-bit, Xbox only) <- the DualShock 2
    from picture 8 of the same bank (the PS2 game's own controller art, left over on the Xbox disc), its red outline
    left out, on a clear background where the Duke was.

    py -3 make_ps_icons.py <out folder> [preview folder]
The game's folder takes the files in icons\\playstation\\ beside the exe."""
import os, struct, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'xl'))
import arch  # noqa: E402

CELL0, CELL_W, ROW0, ROW1 = 376, 24, 232, 256


def fnv64(b):
    h = 0xCBF29CE484222325
    for x in b:
        h = ((h ^ x) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def fnv64_np(b):
    # same as fnv64, faster for big pictures (numpy in chunks is not possible for FNV, so plain Python on bytes)
    h = 0xCBF29CE484222325
    m = 0xFFFFFFFFFFFFFFFF
    p = 0x100000001B3
    for x in memoryview(b):
        h = ((h ^ x) * p) & m
    return h


class Pic:
    """one TIM2 file (16 byte file header, one picture) as bytes, with views of its pixels and palette"""

    def __init__(self, data):
        self.d = bytearray(data)
        assert self.d[:4] == b'TIM2'
        tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', self.d, 16)
        assert len(self.d) == 16 + tot, (len(self.d), tot)
        self.w, self.h, self.it, self.ncol, self.ct = w, h, it, ncol, ct
        self.io = 16 + hdr
        self.co = self.io + img
        self.img, self.clut = img, clut

    @staticmethod
    def find(bank, n):
        k = -1
        for _ in range(n + 1):
            k = bank.find(b'TIM2', k + 1)
        tot, = struct.unpack_from('<I', bank, k + 16)
        return Pic(bank[k:k + 16 + tot])

    def data(self):  # what the runtime hashes and replaces: pixels and palette
        return bytes(self.d[self.io:16 + struct.unpack_from('<I', self.d, 16)[0]])

    def key(self):
        return fnv64_np(self.data())

    # 4-bit pixels as one index per pixel
    def idx4(self):
        raw = np.frombuffer(bytes(self.d[self.io:self.io + self.w * self.h // 2]), np.uint8)
        return np.stack([raw & 15, raw >> 4], -1).reshape(self.h, self.w).copy()

    def set_idx4(self, ind):
        packed = (ind[:, 0::2] & 15) | ((ind[:, 1::2] & 15) << 4)
        self.d[self.io:self.io + self.w * self.h // 2] = packed.astype(np.uint8).tobytes()

    def idx8(self):
        return np.frombuffer(bytes(self.d[self.io:self.io + self.w * self.h]), np.uint8).reshape(self.h, self.w).copy()

    def set_idx8(self, ind):
        self.d[self.io:self.io + self.w * self.h] = ind.astype(np.uint8).tobytes()

    def pal(self):  # raw 32-bit entries (alpha 0..128), file order
        return np.frombuffer(bytes(self.d[self.co:self.co + self.ncol * 4]), np.uint8).reshape(-1, 4).copy()

    def set_pal(self, p):
        self.d[self.co:self.co + self.ncol * 4] = p.astype(np.uint8).tobytes()

    def rgba(self, palette=0):
        p = self.pal().astype(int)
        p[:, 3] = np.minimum(255, p[:, 3] * 2)
        if self.it == 4:
            return p[palette * 16:(palette + 1) * 16][self.idx4()].astype(np.uint8)
        q = p[palette * 256:(palette + 1) * 256]
        i = np.arange(256)
        s = i & 0x18
        q = q[(i & ~0x18) | np.where(s == 8, 16, np.where(s == 16, 8, s))]  # CSM1
        return q[self.idx8()].astype(np.uint8)


def select_cells():
    """48x24 indices for the SELECT picture in the PS2 START's palette (0 clear, 1-4 shadow, 5 black, 6-13 greys up,
    14-15 white): a small flat button above the word, as on the pad"""
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    out = np.zeros((24, 48), np.uint8)
    # the button: a 20x7 pill, outline 8, fill 11, top lit 13
    S = 4
    im = Image.new('L', (48 * S, 24 * S), 0)
    ImageDraw.Draw(im).rounded_rectangle([14 * S, 4 * S, 34 * S - 1, 11 * S - 1], radius=3 * S, fill=255)
    pill = np.asarray(im.resize((48, 24), Image.LANCZOS)) > 110
    edge = pill & ~np.asarray(Image.fromarray(pill.astype(np.uint8) * 255).filter(ImageFilter.MinFilter(3))).astype(bool)
    out[pill] = 11
    out[edge] = 8
    top = np.zeros_like(pill)
    for x in range(48):
        ys = np.nonzero(pill[:, x] & ~edge[:, x])[0]
        if len(ys): top[ys[0], x] = True
    out[top] = 13
    shadow = np.roll(pill, 1, 0) & ~pill
    out[shadow & (out == 0)] = 3
    # the word, rows 13..23
    font = None
    for f in ('arialbd.ttf', 'C:\\Windows\\Fonts\\arialbd.ttf'):
        try:
            font = ImageFont.truetype(f, 10 * S)
            break
        except OSError:
            pass
    txt = Image.new('L', (48 * S, 24 * S), 0)
    d = ImageDraw.Draw(txt)
    bb = d.textbbox((0, 0), 'SELECT', font=font)
    w = bb[2] - bb[0]
    h = bb[3] - bb[1]
    scale_x = min(1.0, (44 * S) / w)
    tmp = Image.new('L', (w + 2, h + 2), 0)
    ImageDraw.Draw(tmp).text((-bb[0], -bb[1]), 'SELECT', font=font, fill=255)
    tmp = tmp.resize((int(w * scale_x), int(8 * S)), Image.LANCZOS)  # cap height 8 pixels
    txt.paste(tmp, ((48 * S - tmp.width) // 2, 14 * S))
    cov = np.asarray(txt.resize((48, 24), Image.LANCZOS)).astype(int)
    body = cov > 96
    ring = np.asarray(Image.fromarray(body.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3))).astype(bool) & ~body
    out[ring] = 5
    out[body] = np.where(cov[body] > 200, 13, 12)
    shade = np.roll(ring | body, 1, 0) & ~(ring | body)
    out[shade & (out == 0)] = 3
    return out


def atlas(base=None):
    """base: a language pack's copy of the atlas (its own words, the same grid), else the Xbox disc's"""
    x = Pic(bytes(base.d)) if base else Pic(arch.xbox().get(1))
    p = Pic(arch.xl().get(0))  # XL's atlas: DW3 PS2's glyph row plus L2 / R2 in cells 11 and 12
    assert (x.w, x.h, x.it, x.ncol) == (1024, 256, 4, 1568), (x.w, x.h, x.it, x.ncol)
    assert (p.w, p.h, p.it, p.ncol) == (1024, 256, 4, 1536)
    xi, pi = x.idx4(), p.idx4()
    out = xi.copy()

    def cell(a, n):
        return a[ROW0:ROW1, CELL0 + n * CELL_W:CELL0 + (n + 1) * CELL_W].copy()

    def put(n, c):
        out[ROW0:ROW1, CELL0 + n * CELL_W:CELL0 + (n + 1) * CELL_W] = c

    # by place: A <- cross (PS2 cell 1), B <- circle (cell 0), the rest as PS2 has them
    order = [1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10]
    for n, src in enumerate(order):
        put(n, cell(pi, src))
    put(7, cell(pi, 11))  # the triggers: XL's own L2 and R2
    put(8, cell(pi, 12))
    sel = select_cells()
    put(11, sel[:, :24])
    put(12, sel[:, 24:])
    x.set_idx4(out)

    xp, pp = x.pal().reshape(-1, 16, 4), p.pal().reshape(-1, 16, 4)
    newp = xp.copy()
    # only the 13 button cells' palettes (36..48): from 49 on XL's palettes sit two places off the Xbox's, and the
    # Xbox's 49..57 colour the weapon marks (+UNIQUE, the element marks), so they stay as they are
    newp[36:49] = pp[36:49]
    newp[36], newp[37] = pp[37], pp[36]  # the colours go with the pictures: cross blue, circle red
    newp[47], newp[48] = pp[45], pp[46]  # SELECT in START's colours
    x.set_pal(newp.reshape(-1, 4))
    return (base or Pic(arch.xbox().get(1))), x


def orb_controller():
    xb = arch.xbox().get(1258)
    x = Pic.find(xb, 38)
    # the DualShock 2: XL's main menu bank (LINKDAT2 2022 picture 19) has PS2 DW3's (linkdata 1561 picture 19) exactly
    p = Pic.find(arch.xl().get(2022), 19)
    assert (x.w, x.h, x.it, x.ncol, x.img, x.clut) == (p.w, p.h, p.it, p.ncol, p.img, p.clut)
    stock = Pic(bytes(x.d))
    x.d[x.io:] = p.d[p.io:]
    return stock, x


def options_controller():
    bank = arch.xbox().get(1275)
    x = Pic.find(bank, 11)
    src = Pic.find(bank, 8)
    assert (x.w, x.h, x.it, x.ncol, src.it, src.ncol) == (256, 256, 5, 256, 5, 256)
    stock = Pic(bytes(x.d))
    rgba = src.rgba()
    si = src.idx8()
    # the DualShock with the red outline: picture 8 x 0..184, y 140..262 (by eye; the green one starts at x 185); outline = reddish pixels
    x0, y0, x1, y1 = 0, 140, 184, 262
    crop = si[y0:y1, x0:x1]
    c = rgba[y0:y1, x0:x1].astype(int)
    red = (c[..., 0] > c[..., 1] + 25) & (c[..., 0] > c[..., 2] + 25) & (c[..., 3] > 0)
    clear = int(np.nonzero(src.pal()[:, 3] == 0)[0][0])  # a clear entry (raw index; CSM1 keeps 0 and its kind)
    # raw palette index of a clear colour, in the picture's own (swizzled) numbering
    rawpal = src.pal()
    i = np.arange(256)
    s = i & 0x18
    sw = (i & ~0x18) | np.where(s == 8, 16, np.where(s == 16, 8, s))
    clear_idx = int(np.nonzero(rawpal[sw][:, 3] == 0)[0][0])
    crop = np.where(red | (c[..., 3] == 0), clear_idx, crop)
    # trim to what is left
    keep = crop != clear_idx
    ys, xs = np.nonzero(keep)
    crop = crop[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    # placed where the Duke was: its middle (from the picture: x 40..230, y 55..200)
    xr = Pic(bytes(x.d))
    duke = xr.rgba()[..., 3] > 0
    dy, dx = np.nonzero(duke)
    cx, cy = (dx.min() + dx.max()) // 2, (dy.min() + dy.max()) // 2
    out = np.full((256, 256), clear_idx, np.uint8)
    h, w = crop.shape
    oy, ox = cy - h // 2, cx - w // 2
    out[oy:oy + h, ox:ox + w] = crop
    x.set_idx8(out)
    x.set_pal(src.pal())
    return stock, x


def csm1(i):
    """CSM1 palette order <-> logical (its own inverse: bits 3 and 4 swap)"""
    s = i & 0x18
    return (i & ~0x18) | np.where(s == 8, 16, np.where(s == 16, 8, s))


def has_ps2():
    """PS2 DW3's own files beside XL's (a merged Complete Edition image has them; a plain XL disc doesn't)"""
    return all(os.path.exists(os.path.join(arch.XD, f)) for f in ('SLUS_202.77', 'linkdata.bns'))


def dualshock_mask(w, h):
    """a DualShock 2's silhouette as the PS2 Options list draws it: the outline of the PS2 game's own controller art left
    on the Xbox disc (1275 picture 8, the red-edged one at x 0-184, y 140-262), without its cable, shrunk to w x h.
    Returns coverage 0-1."""
    from PIL import Image
    from scipy import ndimage
    src = Pic.find(arch.xbox().get(1275), 8)
    c = src.rgba()[140:262, 0:184].astype(int)
    solid = c[..., 3] > 40
    solid = ndimage.binary_fill_holes(solid)
    solid = ndimage.binary_opening(solid, iterations=4)          # the cable and the thin aerial-like bits go
    lab, n = ndimage.label(solid)
    if n > 1:
        solid = lab == (np.bincount(lab.ravel())[1:].argmax() + 1)
    ys, xs = np.nonzero(solid)
    solid = solid[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    im = Image.fromarray((solid * 255).astype(np.uint8))
    return np.array(im.resize((w, h), Image.BOX), float) / 255.0


def drawn_labels(x):
    """the labels picture's colours with a DualShock silhouette in the two boxes: the Xbox box's icon colour inside, its
    background outside, its outline colour in a ring one pixel wide"""
    from scipy import ndimage
    src = x.rgba().astype(int)
    for x0, y0, x1, y1 in ((27, 44, 65, 72), (282, 96, 323, 132)):
        box = src[y0:y1, x0:x1]
        lum = box[..., :3].sum(-1)
        icon = (box[..., 0] > 120) & (box[..., 3] > 0)          # the Controller S: orange
        col = np.median(box[icon], 0) if icon.any() else np.array([200, 110, 10, 255])
        back = np.median(box[~icon & (lum < 120)], 0) if (~icon & (lum < 120)).any() else box[0, 0]
        ring_px = ~icon & ndimage.binary_dilation(icon) & (lum < 60)
        line = np.median(box[ring_px], 0) if ring_px.any() else back
        # the silhouette in the Xbox icon's own bounds
        ys, xs = np.nonzero(icon)
        bx0, bx1, by0, by1 = (xs.min(), xs.max() + 1, ys.min(), ys.max() + 1) if icon.any() else (0, x1 - x0, 0, y1 - y0)
        # the silhouette in the Xbox icon's own bounds (the user's pick, 14 Nov)
        cov = np.zeros(icon.shape)
        cov[by0:by1, bx0:bx1] = dualshock_mask(bx1 - bx0, by1 - by0)
        inside = cov >= 0.5
        ring = ndimage.binary_dilation(inside) & ~inside
        out = np.where(inside[..., None], col, np.where(ring[..., None], line, back))
        src[y0:y1, x0:x1] = out.astype(int)
    return src


def options_labels(base=None):
    """the Options list's labels (1275 picture 9, 512x472 8-bit): the CONTROLLER entry's icon, small on the list bar
    and large by the heading, is a Controller S on the Xbox; PS2's labels (1577 picture 9, another layout) have a
    DualShock in the same two places. Those two boxes come from PS2's, in the Xbox picture's colours."""
    x = Pic(bytes(base.d)) if base else Pic.find(arch.xbox().get(1275), 9)
    stock = Pic(bytes(x.d))
    raw = x.pal()
    logical = raw[csm1(np.arange(256))].astype(int)  # logical index -> colour, as rgba() reads it
    logical[:, 3] = np.minimum(255, logical[:, 3] * 2)
    ind = x.idx8()
    if has_ps2():
        p = Pic.find(arch.ps2().get(1577), 9)
        assert (x.w, x.h, x.it, p.w, p.it) == (512, 472, 5, 512, 5)
        src = p.rgba().astype(int)
    else:   # an XL disc without PS2 DW3's files: the DualShock silhouette drawn here
        assert (x.w, x.h, x.it) == (512, 472, 5)
        src = drawn_labels(x)
    for x0, y0, x1, y1 in ((27, 44, 65, 72), (282, 96, 323, 132)):  # the icons, clear of the word and the bar below
        # only the colours the Xbox box itself uses (its icon, outline and background), each PS2 pixel to the nearest
        used = np.unique(csm1(ind[y0:y1, x0:x1].astype(int)))  # raw -> logical
        c = src[y0:y1, x0:x1].reshape(-1, 1, 4)
        d = ((c - logical[used][None]) ** 2 * np.array([1, 1, 1, 2])).sum(-1)
        near = used[d.argmin(1)]
        clear = used[logical[used][:, 3] == 0]
        if len(clear):  # clear stays clear
            near = np.where(c[:, 0, 3] == 0, clear[0], near)
        ind[y0:y1, x0:x1] = csm1(near).reshape(y1 - y0, x1 - x0)  # logical -> raw index
    x.set_idx8(ind)
    return stock, x


DB_PS2_BOX = (424, 86, 448, 114)   # (y0, x0, y1, x1) the cross on XL's PS2 Database picture (LINKDAT2 2035 #2)


def database(base=None):
    """the Database's picture (1277 picture 2, 512x512 8-bit): its note "Hold down (A) button to remove text" has the
    Xbox's A; XL's PS2 picture (LINKDAT2 2035 picture 2, the same layout) has the cross there. A language's copy has
    its own words, its A where its line puts it and at its own size (found by its green): the A out, the cross in at
    its place and size. Its 256 colours are all in use, so the cross takes the slots only the A used, its colours
    reduced to that many"""
    from PIL import Image
    from scipy import ndimage
    x = Pic(bytes(base.d)) if base else Pic.find(arch.xbox().get(1277), 2)
    stock = Pic(bytes(x.d))
    assert (x.w, x.h, x.it, x.ncol) == (512, 512, 5, 256)
    p = Pic.find(arch.xl().get(2035), 2)
    assert (p.w, p.h, p.it) == (512, 512, 5)
    a, src = x.rgba().astype(int), p.rgba()
    green = (a[..., 1] > a[..., 0] + 40) & (a[..., 1] > a[..., 2] + 20) & (a[..., 3] > 40)
    green[:380] = False   # (the note's line only)
    if not green.any():
        return stock, None
    lab, _ = ndimage.label(green)
    sizes = ndimage.sum(green, lab, range(1, lab.max() + 1))
    gy, gx = np.nonzero(lab == 1 + int(np.argmax(sizes)))
    # the A: the opaque pixels joined to its green (its ring and shadow), and the edge around them
    olab, _ = ndimage.label(a[..., 3] > 0)
    body = olab == olab[gy[0], gx[0]]
    by, bx = np.nonzero(body)
    ty0, ty1, tx0, tx1 = by.min(), by.max() + 1, bx.min(), bx.max() + 1
    icon = ndimage.binary_dilation(body, iterations=1)
    # the cross: the PS2 picture's icon (its opaque pixels in the box), sized to the A's
    y0, x0, y1, x1 = DB_PS2_BOX
    cut = src[y0:y1, x0:x1]
    cy, cx = np.nonzero(cut[..., 3] > 0)
    cut = cut[cy.min():cy.max() + 1, cx.min():cx.max() + 1].astype(np.float32)
    pm = cut.copy()
    pm[..., :3] *= pm[..., 3:4] / 255
    pm = np.asarray(Image.fromarray(pm.astype(np.uint8), 'RGBA').resize((tx1 - tx0, ty1 - ty0), Image.LANCZOS),
                    np.float32)
    al = pm[..., 3:4]
    pm[..., :3] = np.where(al > 0, np.clip(pm[..., :3] * 255 / np.maximum(al, 1), 0, 255), 0)
    ind = x.idx8()
    raw = x.pal()
    logical = raw[csm1(np.arange(256))].astype(int)   # pixel value v -> its colour (as rgba() reads it)
    logical[:, 3] = np.minimum(255, logical[:, 3] * 2)
    clear = np.nonzero(logical[:, 3] == 0)[0]
    assert len(clear), 'no clear colour'
    ind[icon] = clear[0]
    free = [v for v in range(256) if v not in set(np.unique(ind).tolist())]
    put = pm[..., 3] > 8
    px = pm[put].astype(np.uint8)
    reg = ind[ty0:ty1, tx0:tx1]
    if len(free) >= 2:
        # the cross's colours reduced to the free slots (alpha kept), each pixel to its nearest
        q = Image.fromarray(px[None], 'RGBA').quantize(colors=min(len(free), 256), method=Image.FASTOCTREE)
        qp = np.array(q.getpalette()[:3 * len(free)], int).reshape(-1, 3)
        qi = np.asarray(q)[0]
        n = int(qi.max()) + 1
        cols = np.zeros((n, 4), int)
        for k in range(n):
            sel = qi == k
            if sel.any():
                cols[k] = px[sel].astype(int).mean(0).round()
        newraw = raw.copy()
        for k in range(n):
            v = free[k]
            newraw[csm1(v)] = [cols[k, 0], cols[k, 1], cols[k, 2], min(128, (cols[k, 3] + 1) // 2)]
        x.set_pal(newraw)
        reg[put] = np.array(free[:n])[qi]
    else:   # (no slot free: the nearest of the picture's own)
        d = ((px[:, None].astype(int) - logical[None]) ** 2 * np.array([1, 1, 1, 2])).sum(-1)
        reg[put] = d.argmin(1)
    x.set_idx8(ind)
    return stock, x


# which screen draws each picture: the runtime converts a menu picture again only in a frame that drew its screen
SCREEN = {'hud atlas': '', 'orb controller': '_menu', 'options controller': '_options', 'options labels': '_options',
          'database': '_database'}


def lang_pictures(game):
    """[(kind, picture, pack)]: a language pack's own copies of the atlas, the Options labels and the Database's picture
    (lang\\<pack>\\base.ovl, its words in the pack's language, so another hash): the PlayStation set needs its own
    version of each. Run after the language packs are made."""
    out, seen = [], set()
    root = os.path.join(game, 'lang')
    # (lang\<pack>\xlm\base.ovl too: the Korean menus' base pictures, tools\xl\kr_base.py)
    files = [(pack, os.path.join(root, pack, sub, 'base.ovl'))
             for pack in (sorted(os.listdir(root)) if os.path.isdir(root) else []) for sub in ('', 'xlm')]
    for pack, f in files:
        if not os.path.isfile(f):
            continue
        d = open(f, 'rb').read()
        k = d.find(b'TIM2')
        while k >= 0:
            if k + 40 <= len(d):
                tot, = struct.unpack_from('<I', d, k + 16)
                ncol, = struct.unpack_from('<H', d, k + 16 + 14)
                it, w, h = d[k + 16 + 19], *struct.unpack_from('<HH', d, k + 16 + 20)
                kind = {(1024, 256, 4, 1568): 'hud atlas', (512, 472, 5, 256): 'options labels'}.get((w, h, it, ncol))
                if kind and k + 16 + tot <= len(d):
                    p = Pic(d[k:k + 16 + tot])
                    if p.key() not in seen:
                        seen.add(p.key())
                        out.append((kind, p, pack))
            k = d.find(b'TIM2', k + 4)
    # the Database's picture: file 1277 as the pack serves it (its rows), picture 2
    stock_db = Pic.find(arch.xbox().get(1277), 2).key()
    for pack, f in files:
        b = pack_file(os.path.dirname(f), 1277)
        if b is None:
            continue
        p = Pic.find(b, 2)
        if (p.w, p.h, p.it, p.ncol) == (512, 512, 5, 256) and p.key() not in seen and p.key() != stock_db:
            seen.add(p.key())
            out.append(('database', p, pack))
    return out


def pack_file(folder, f):
    """file f as a language pack serves it (folder\\base_tab.bin's KRTB rows: file, sector, sectors, size; its bytes
    base.ovl's runs from sector x 2048: src/game/xl_mode.cpp LoadPackBase), or None"""
    tab, ovl = os.path.join(folder, 'base_tab.bin'), os.path.join(folder, 'base.ovl')
    if not (os.path.isfile(tab) and os.path.isfile(ovl)):
        return None
    t = open(tab, 'rb').read()
    if t[:4] != b'KRTB':
        return None
    for k in range(struct.unpack_from('<I', t, 4)[0]):
        g, sec, cnt, size = struct.unpack_from('<4I', t, 8 + 16 * k)
        if g != f:
            continue
        lo, b = sec * 2048, bytearray(size)
        with open(ovl, 'rb') as fh:
            assert fh.read(4) == b'XLOV'
            n, = struct.unpack('<I', fh.read(4))
            for _ in range(n):
                at, ln = struct.unpack('<QI', fh.read(12))
                if at + ln <= lo or at >= lo + size:
                    fh.seek(ln, 1)
                    continue
                d = fh.read(ln)
                l, h = max(at, lo), min(at + ln, lo + size)
                b[l - lo:h - lo] = d[l - at:h - at]
        return bytes(b)
    return None


def lang_icons(game, out, packs=None):
    """the PlayStation versions of the language packs' own pictures (game\\lang\\<pack>, lang_pictures), for the packs
    named (all with None), written into out: [file names]. A language pack carries its own
    (tools\\packs\\make_packs.py)"""
    makers = {'hud atlas': atlas, 'options labels': options_labels, 'database': database}
    stock_keys = {Pic(arch.xbox().get(1)).key(), Pic.find(arch.xbox().get(1275), 9).key(),
                  Pic.find(arch.xbox().get(1277), 2).key()}
    os.makedirs(out, exist_ok=True)
    names = []
    for kind, p, pack in lang_pictures(game):
        if (packs is not None and pack not in packs) or p.key() in stock_keys:
            continue
        stock, ps = makers[kind](p)
        if ps is None:
            continue
        assert len(stock.d) == len(ps.d)
        name = '%016x%s.tm2' % (stock.key(), SCREEN[kind])
        open(os.path.join(out, name), 'wb').write(bytes(ps.d))
        names.append(name)
        print('%-19s from lang\\%s: %s' % (kind, pack, name))
    return names


def main(out, preview=None):
    os.makedirs(out, exist_ok=True)
    jobs = [('hud atlas', atlas()), ('orb controller', orb_controller()),
            ('options controller', options_controller()), ('options labels', options_labels()),
            ('database', database())]
    stock_keys = {stock.key() for _, (stock, _) in jobs}
    game = os.path.dirname(os.path.dirname(os.path.abspath(out)))   # out is <game>\icons\playstation
    for kind, p, pack in lang_pictures(game):
        if p.key() not in stock_keys:
            jobs.append((kind, {'hud atlas': atlas, 'options labels': options_labels, 'database': database}[kind](p)))
            print('%-19s from lang\\%s' % (kind, pack))
    for name, (stock, ps) in jobs:
        if ps is None:
            print('%-19s %016x: no Xbox button on it, left' % (name, stock.key()))
            continue
        assert len(stock.d) == len(ps.d)
        path = os.path.join(out, '%016x%s.tm2' % (stock.key(), SCREEN[name]))
        open(path, 'wb').write(bytes(ps.d))
        print('%-19s %s (%dx%d)' % (name, path, ps.w, ps.h))
        if preview:
            from PIL import Image
            os.makedirs(preview, exist_ok=True)
            pals = range(ps.ncol // 16) if ps.it == 4 and ps.ncol > 16 else [0]
            if ps.it == 4 and ps.ncol > 16:
                rows = []
                for st in (stock, ps):
                    for k in range(36, 58):
                        rows.append(st.rgba(k)[ROW0:ROW1, CELL0:CELL0 + 13 * CELL_W])
                im = np.concatenate(rows, 0)
            else:
                im = np.concatenate([stock.rgba(), ps.rgba()], 1)
            bg = np.full(im.shape[:2] + (3,), 60, np.uint8)
            a = im[..., 3:4] / 255.0
            Image.fromarray((im[..., :3] * a + bg * (1 - a)).astype(np.uint8)).save(
                os.path.join(preview, name.replace(' ', '_') + '.png'))
            del pals


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
