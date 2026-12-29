r"""Korean copies of the Xbox's own menu pictures (tools\xl\kr_base.py): the pictures the Japanese Xbox release laid
out anew (its Options words and bars, the battle preparation's words, the character select's headers ...), which are on
no PS2 disc whole. Each is cut into its words (the opaque blobs), each word found on Moushouden's disc (the pictures of
the same banks: the Xbox's file + 300 .. 305, and the HUD's 0 .. 10) by its pixels, and the Korean disc's picture at that
file, picture and place gives the Korean word, put in the Xbox picture's place in its own palette. A word found nowhere
(the Xbox's own: VOCALS, SUBTITLES ...) is reported, and HAND words (by the Japanese word's place) are drawn with the
Korean name editor's letters."""
import struct

import numpy as np
from scipy import ndimage, signal

import port_german as PG
import tim2

GAP = 3          # pixels between the letters of one word (blobs this close are one word)
MIN_AREA = 40    # smaller blobs (dots, sparks) are left as they are
MATCH = 0.12     # the mean difference (of 0..1 colour and alpha) under which a place is the word


def decode(t):
    return tim2.decode(t).astype(np.float32) / 255.0


def blobs(a):
    """the words of an RGBA picture: [(y0, x0, y1, x1)] (letters a few pixels apart on a line are one word)"""
    m = a[..., 3] > 0.05
    grown = ndimage.binary_dilation(m, structure=np.ones((3, 2 * GAP + 1), bool))
    lab, n = ndimage.label(grown)
    out = []
    for sl in ndimage.find_objects(lab):
        y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
        if m[y0:y1, x0:x1].sum() >= MIN_AREA:
            out.append((y0, x0, y1, x1))
    return out


def iou(a, b):
    ma, mb = a[..., 3] > 0.3, b[..., 3] > 0.3
    u = (ma | mb).sum()
    return float((ma & mb).sum()) / u if u else 0.0


class Finder:
    def __init__(self, pictures):
        """pictures: [(key, RGBA float)] to look in"""
        self.pics = []
        for key, p in pictures:
            f = np.concatenate([p[..., :3] * p[..., 3:4], p[..., 3:4]], -1)   # (colour by alpha, and alpha)
            self.pics.append((key, f, (f ** 2).sum(-1)))

    def find(self, crop):
        """the best place of crop (RGBA float) in the pictures: (score, key, y, x)"""
        c = np.concatenate([crop[..., :3] * crop[..., 3:4], crop[..., 3:4]], -1)
        h, w = c.shape[:2]
        ones = np.ones((h, w), np.float32)
        cc = (c ** 2).sum()
        best = (9.0, None, 0, 0)
        for key, f, f2 in self.pics:
            H, W = f.shape[:2]
            if H < h or W < w:
                continue
            ssd = signal.fftconvolve(f2, ones[::-1, ::-1], 'valid') + cc
            for ch in range(4):
                ssd -= 2 * signal.fftconvolve(f[..., ch], c[::-1, ::-1, ch], 'valid')
            k = int(np.argmin(ssd))
            y, x = divmod(k, ssd.shape[1])
            score = float(np.abs(f[y:y + h, x:x + w] - c).mean()) * 4
            if score < best[0]:
                best = (score, key, y, x)
        return best


def palette(t):
    """the picture's palette as RGBA float (as tim2.decode reads it) and its index format"""
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
    return it, w, h, hdr, im, ncol


def full_palette(t):
    """every palette entry of a 4- or 8-bit TIM2 as RGBA float (as tim2.decode reads them: PS2 alpha doubled, an
    8-bit palette's CSM1 order undone): a picture of each index, decoded"""
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
    n = 16 if it == 4 else 256
    probe = bytearray(t)
    io = 16 + hdr
    if it == 4:
        idx = np.arange(n, dtype=np.uint8)
        row = (idx[0::2] | (idx[1::2] << 4)).astype(np.uint8).tobytes()
    else:
        row = np.arange(n, dtype=np.uint8).tobytes()
    probe[io:io + len(row)] = row
    struct.pack_into('<HH', probe, 16 + 0x14, n, 1)
    return tim2.decode(bytes(probe)).reshape(-1, 4)[:n].astype(np.float32) / 255.0


def put(t, region, rgba):
    """t (a TIM2 file, 4- or 8-bit CLUT) with region (y0, x0, y1, x1) drawn as rgba (float), each pixel the palette
    entry nearest it"""
    t = bytearray(t)
    it, w, h, hdr, im, ncol = palette(t)
    assert it in (4, 5)
    io = 16 + hdr
    ref = decode(bytes(t))
    # the palette entries by index: read back from the decoded picture's own indices
    n = 16 if it == 4 else 256
    if it == 4:
        raw = np.frombuffer(bytes(t[io:io + w * h // 2]), np.uint8)
        ind = np.stack([raw & 15, raw >> 4], -1).reshape(h, w).copy()
    else:
        ind = np.frombuffer(bytes(t[io:io + w * h]), np.uint8).reshape(h, w).copy()
    pal = full_palette(bytes(t))[:n]
    seen = np.ones(len(pal), bool)
    # (entries no pixel uses: the decoder's palette for them, by a 1-pixel picture of each)
    y0, x0, y1, x1 = region
    src = rgba.reshape(-1, 4)
    cand = np.nonzero(seen)[0]
    pm = lambda c: np.concatenate([c[..., :3] * c[..., 3:4], c[..., 3:4]], -1)   # (colour by alpha: any clear is clear)
    d = ((pm(src)[:, None, :] - pm(pal)[None, cand, :]) ** 2 * np.array([1, 1, 1, 2], np.float32)).sum(-1)
    ind[y0:y1, x0:x1] = cand[np.argmin(d, 1)].reshape(y1 - y0, x1 - x0)
    if it == 4:
        flat = ind.reshape(-1)
        t[io:io + w * h // 2] = (flat[0::2] | (flat[1::2] << 4)).astype(np.uint8).tobytes()
    else:
        t[io:io + w * h] = ind.astype(np.uint8).tobytes()
    return bytes(t)


def boxes_overlap(a, b):
    """the share of the smaller box two boxes (y0, x0, y1, x1) have in common"""
    h = min(a[2], b[2]) - max(a[0], b[0])
    w = min(a[3], b[3]) - max(a[1], b[1])
    if h <= 0 or w <= 0:
        return 0.0
    small = min((a[2] - a[0]) * (a[3] - a[1]), (b[2] - b[0]) * (b[3] - b[1]))
    return h * w / small


def compose(t, finder, korean, log=None):
    """the Xbox picture t (a TIM2 file) with Moushouden's words in Korean. korean(key) -> the Korean disc's picture
    (RGBA float) for a Moushouden picture key, or None.
    1. The Xbox's pictures are mostly the PS2's with words added or redrawn: the Moushouden picture of its width laid
       out most like it; each of that picture's words whose place the Xbox picture has a word at too (its letters'
       shape alike, or the two boxes mostly the same) takes the Korean disc's picture there (its whole Korean word:
       the Korean disc lays its words in the same places, some wider).
    2. The Xbox's words left: looked for anywhere by their pixels.
    Returns (picture, words, missed boxes)"""
    a = decode(t)
    H, W = a.shape[:2]
    done = np.zeros((H, W), bool)
    found, missed = 0, []
    xb = blobs(a)

    def lay(region, kc):
        nonlocal t
        y0, x0, y1, x1 = region
        t = put(t, region, kc)
        done[y0:y1, x0:x1] = True

    # 1. the same layout
    best = (0.0, None)
    for key, f, _ in finder.pics:
        if f.shape[1] != W:
            continue
        h = min(H, f.shape[0])
        r = iou(a[:h], finder_crop(finder, key, 0, 0, h, W))
        if r > best[0]:
            best = (r, key)
    if best[0] >= 0.3 and korean(best[1]) is not None:
        key = best[1]
        m = finder_crop(finder, key, 0, 0, *finder_shape(finder, key))
        k = korean(key)
        kb = blobs(k)
        for (y0, x0, y1, x1) in blobs(m):
            if y1 > H:
                continue
            r = iou(a[y0:y1, x0:x1], m[y0:y1, x0:x1])
            near = max((boxes_overlap((y0, x0, y1, x1), b) for b in xb), default=0)
            if r < 0.4 and near < 0.7:
                continue
            # (the Korean word there: its boxes that meet this one)
            reg = [y0, x0, y1, x1]
            for b in kb:
                if boxes_overlap((y0, x0, y1, x1), b) > 0.2:
                    reg = [min(reg[0], b[0]), min(reg[1], b[1]), max(reg[2], b[2]), max(reg[3], b[3])]
            # (and the Xbox's word there, whole: a longer Japanese word left specks past the Korean one)
            for b in xb:
                if boxes_overlap((y0, x0, y1, x1), b) > 0.5:
                    reg = [min(reg[0], b[0]), min(reg[1], b[1]), max(reg[2], b[2]), max(reg[3], b[3])]
            reg[2], reg[3] = min(reg[2], H, k.shape[0]), min(reg[3], W, k.shape[1])
            y0, x0, y1, x1 = reg
            found += 1
            lay(reg, k[y0:y1, x0:x1])
            if log:
                log(f'    word ({x0},{y0}) {x1 - x0}x{y1 - y0}: {key} in place, iou {r:.2f}')
        # the Korean disc's own additions: its words where Moushouden's picture and the Xbox's are both empty (the
        # Database's ㅋ ㅌ tabs: Moushouden has ten, the Korean disc fourteen)
        for (y0, x0, y1, x1) in kb:
            y1, x1 = min(y1, H, m.shape[0]), min(x1, W, m.shape[1])
            if y1 <= y0 or x1 <= x0 or done[y0:y1, x0:x1].any():
                continue
            if (m[y0:y1, x0:x1, 3] > 0.05).any() or (a[y0:y1, x0:x1, 3] > 0.05).any():
                continue
            found += 1
            lay((y0, x0, y1, x1), k[y0:y1, x0:x1])
            if log:
                log(f'    word ({x0},{y0}) {x1 - x0}x{y1 - y0}: the Korean disc\'s own')
    # (the Xbox word's specks left beside a replaced one: dots too small to be a word, within 4 pixels of it)
    if done.any():
        cur = decode(t)
        near = ndimage.binary_dilation(done, iterations=4)
        m = (cur[..., 3] > 0.05) & ~done
        lab, _ = ndimage.label(m)
        for i, sl in enumerate(ndimage.find_objects(lab), 1):
            comp = lab[sl] == i
            if comp.sum() < MIN_AREA and near[sl][comp].any():
                y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
                region = cur[y0:y1, x0:x1].copy()
                region[comp] = 0
                t = put(t, (y0, x0, y1, x1), region)
    # 2. the rest, anywhere
    rest = a.copy()
    rest[done] = 0
    for (y0, x0, y1, x1) in blobs(rest):
        if y1 - y0 > 64 or (y1 - y0) * (x1 - x0) > 64 * 320:
            missed.append((y0, x0, y1, x1))   # (a picture, not a word: left as it is)
            continue
        crop = a[y0:y1, x0:x1]
        score, key, y, x = finder.find(crop)
        k = korean(key) if key is not None and score < MATCH else None
        if k is None or k.shape[0] < y + (y1 - y0) or k.shape[1] < x + (x1 - x0):
            missed.append((y0, x0, y1, x1))
            continue
        found += 1
        lay((y0, x0, y1, x1), k[y:y + (y1 - y0), x:x + (x1 - x0)])
        if log:
            log(f'    word ({x0},{y0}) {x1 - x0}x{y1 - y0}: {key} at ({x},{y}), {score:.3f}')
    return t, found, missed


def finder_shape(finder, key):
    for k, f, _ in finder.pics:
        if k == key:
            return f.shape[:2]


def finder_crop(finder, key, y, x, h, w):
    for k, f, _ in finder.pics:
        if k == key:
            p = f[y:y + h, x:x + w]
            a = p[..., 3:4]
            return np.concatenate([np.where(a > 0, p[..., :3] / np.maximum(a, 1e-6), 0), a], -1)
    return None


# ---- the Xbox's own words, by hand (tools\xl\kr_base.py HAND): drawn with the Korean name editor's letters ----
def _lum(c):
    return c[..., 0] * 0.3 + c[..., 1] * 0.59 + c[..., 2] * 0.11


def erase(a, box):
    """the letters in box taken out of a plate (inpainted from the plate round them)"""
    import cv2
    y0, x0, y1, x1 = box
    r = a[y0:y1, x0:x1]
    L = _lum(r)
    med = np.median(L[r[..., 3] > 0.5]) if (r[..., 3] > 0.5).any() else 0.5
    m = (np.abs(L - med) > 0.08) & (r[..., 3] > 0.3)
    m = ndimage.binary_dilation(m, iterations=2)
    rgb = (np.clip(r[..., :3], 0, 1) * 255).astype(np.uint8)
    out = cv2.inpaint(rgb, m.astype(np.uint8), 3, cv2.INPAINT_TELEA).astype(np.float32) / 255
    a[y0:y1, x0:x1, :3] = out


def colours(a, box, dark=False):
    """(fill, outline) of the letters in box: the brightest and darkest (dark: the other way round) opaque colours"""
    y0, x0, y1, x1 = box
    r = a[y0:y1, x0:x1].reshape(-1, 4)
    r = r[r[:, 3] > 0.5]
    if not len(r):
        return np.array([1, 1, 1, 1], np.float32), np.array([0, 0, 0, 1], np.float32)
    o = np.argsort(_lum(r))
    hi, lo = r[o[int(len(o) * 0.97)]], r[o[int(len(o) * 0.03)]]
    return (lo, hi) if dark else (hi, lo)


def ttf_row(s, fallback, font='malgunbd.ttf'):
    """s in Windows' Malgun Gothic Bold, 96 pixels high (0-1, cropped to its ink), scaled down by text(): smoother
    than the name editor's 24-pixel letters enlarged (the Save/Load bar looked uneven, the user 1 Dec); the letters
    given (fallback) without the font"""
    import os
    from PIL import Image, ImageDraw, ImageFont
    path = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', font)
    if not os.path.exists(path):
        return fallback
    f = ImageFont.truetype(path, 96)
    im = Image.new('L', (len(s) * 110 + 40, 140), 0)
    ImageDraw.Draw(im).text((10, 10), s, fill=255, font=f)
    a = np.array(im, np.float32) / 255
    ys, xs = np.nonzero(a > 0.02)
    if not len(ys):
        return fallback
    return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def text(a, box, s, glyph, fill, outline, align='center'):
    """s (Hangul, digits, marks) drawn into a's box: the letters the box's height, narrowed to its width"""
    y0, x0, y1, x1 = box
    H, W = y1 - y0, x1 - x0
    h = max(8, int(H * 0.72))   # (the letters' ink: the font's cropped to it)
    cells = []
    for ch in s:
        if ch == ' ':
            cells.append(np.zeros((24, 10), np.float32))
            continue
        if ord(ch) < 0x80:
            ch = chr(ord(ch) + 0xFEE0)   # (the full-width forms the editor's lists hold)
        g = glyph(ch).astype(np.float32) / 3
        cols = np.nonzero(g.max(0) > 0)[0]
        g = g[:, max(0, cols[0] - 1):cols[-1] + 2] if len(cols) else g[:, :8]
        cells.append(np.pad(g, ((0, 0), (0, 2))))
    row = np.hstack(cells)
    from PIL import Image
    row = ttf_row(s, row)
    w = max(1, int(round(row.shape[1] * h / row.shape[0])))
    w = min(w, W - 2)
    g = np.array(Image.fromarray((row * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32) / 255
    top = y0 + (H - h) // 2
    left = x0 + (W - w) // 2 if align == 'center' else x0 + 1
    ring = ndimage.binary_dilation(g > 0.25, iterations=1) & ~(g > 0.25)
    reg = a[top:top + h, left:left + w]
    for m, c in ((ring.astype(np.float32), outline), (g, fill)):
        al = m[..., None] * c[3]
        reg[..., :3] = reg[..., :3] * (1 - m[..., None]) + c[None, None, :3] * m[..., None]
        reg[..., 3] = np.maximum(reg[..., 3], al[..., 0])


def hand(t, jp, ops, glyph, kr=None):
    """the picture t (its Korean so far) with ops: ('jp', box) the Japanese Xbox picture's pixels back, ('clear', box),
    ('erase', box) the letters out of a plate, ('text', box, s, style box, 'jp' | 'cur', light | dark, align)"""
    a, j = decode(t), decode(jp)
    touched = None
    for op in ops:
        kind, box = op[0], op[1]
        y0, x0, y1, x1 = box
        if kind == 'jp':
            a[y0:y1, x0:x1] = j[y0:y1, x0:x1]
        elif kind == 'clear':
            a[y0:y1, x0:x1] = 0
        elif kind == 'kr':   # ('kr', box, (file, picture)): the Korean disc's picture's pixels there (kr(file, picture))
            a[y0:y1, x0:x1] = kr(*op[2])[y0:y1, x0:x1]
        elif kind == 'clear_blobs':   # ('clear_blobs', box, x): the letters in box that start at x or right of it
            m = a[y0:y1, x0:x1, 3] > 0.05
            lab, _ = ndimage.label(m)
            for i, sl in enumerate(ndimage.find_objects(lab), 1):
                if sl[1].start + x0 >= op[2]:
                    a[y0:y1, x0:x1][lab == i] = 0
        elif kind == 'jp_mask':   # ('jp_mask', box): the Japanese Xbox picture's opaque pixels in box (an icon)
            m = j[y0:y1, x0:x1, 3:4] > 0.05
            a[y0:y1, x0:x1] = np.where(m, j[y0:y1, x0:x1], a[y0:y1, x0:x1])
        elif kind == 'copy':   # ('copy', box, (dy, dx), dim): the box's pixels again at its place + (dy, dx), its
            dy, dx = op[2]     # letters (the bright pixels) darkened by dim (a greyed copy)
            src = a[y0:y1, x0:x1].copy()
            if op[3] < 1:
                bright = _lum(src) > 0.5
                src[bright, :3] *= op[3]
            a[y0 + dy:y1 + dy, x0 + dx:x1 + dx] = src
        elif kind == 'erase':
            erase(a, box)
        elif kind == 'squeeze':   # ('squeeze', (y0, x0, y1, x1), (tx0, tx1)): the box's pixels narrowed into tx0-tx1
            from PIL import Image
            tx0, tx1 = op[2]
            src = np.clip(a[y0:y1, x0:x1] * 255, 0, 255).astype(np.uint8)
            src[..., :3] = (src[..., :3].astype(np.float32) * src[..., 3:4] / 255).astype(np.uint8)   # (by alpha)
            im = np.array(Image.fromarray(src, 'RGBA').resize((tx1 - tx0, y1 - y0), Image.LANCZOS), np.float32) / 255
            al = np.maximum(im[..., 3:4], 1e-6)
            im[..., :3] = np.where(im[..., 3:4] > 0, np.clip(im[..., :3] / al, 0, 1), 0)
            a[y0:y1, x0:x1] = 0
            a[y0:y1, tx0:tx1] = im
        elif kind == 'text':
            s, style, src, tone, align = op[2], op[3], op[4], op[5], op[6]
            fill, outline = colours(j if src == 'jp' else decode(t), style, tone == 'dark')
            text(a, box, s, glyph, fill, outline, align)
        touched = box if touched is None else (min(touched[0], y0), min(touched[1], x0), max(touched[2], y1),
                                               max(touched[3], x1))
    if touched is None:
        return t
    y0, x0, y1, x1 = touched
    return put(t, touched, a[y0:y1, x0:x1])


# ---- atlases of many palettes (the HUD's: a word's colours are its sprite's palette, which the picture doesn't say):
# indices, not colours. The Korean disc's atlases keep Moushouden's indices and palettes where it changed nothing
# (HUD 0: 92% of its pixels, 85 of 96 palettes); its words go across as indices, under the Xbox's own palettes ----
def indices(t):
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
    io = 16 + hdr
    if it == 4:
        r = np.frombuffer(t[io:io + im], np.uint8)
        return np.stack([r & 15, r >> 4], -1).reshape(h, w).copy()
    return np.frombuffer(t[io:io + w * h], np.uint8).reshape(h, w).copy()


def set_indices(t, idx):
    t = bytearray(t)
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
    io = 16 + hdr
    if it == 4:
        f = idx.reshape(-1).astype(np.uint8)
        t[io:io + im] = (f[0::2] | (f[1::2] << 4)).tobytes()
    else:
        t[io:io + w * h] = idx.astype(np.uint8).tobytes()
    return bytes(t)


def many_palettes(t):
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
    return it == 4 and ncol > 16


def compose_indices(t, pairs, log=None):
    """t an atlas of many palettes; pairs [(key, Moushouden indices, Korean indices)] (the same picture on both discs,
    the same size). 1. The pair laid out as t (most indices the same): each place the Korean disc changed (a word)
    where t still has Moushouden's indices, the Korean indices. 2. Else t's words (non-zero blobs) found index for
    index in a pair's Moushouden picture: the Korean indices there. Returns (picture, words, missed boxes)"""
    X = indices(t)
    H, W = X.shape
    found, missed = 0, []
    best = (0.0, None)
    for key, M, K in pairs:
        if M.shape == X.shape:
            r = float((X == M).mean())
            if r > best[0]:
                best = (r, (key, M, K))
    if best[0] >= 0.6:
        key, M, K = best[1]
        diff = ndimage.binary_dilation(K != M, structure=np.ones((3, 2 * GAP + 1), bool))
        lab, _ = ndimage.label(diff)
        for sl in ndimage.find_objects(lab):
            y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
            if float((X[y0:y1, x0:x1] == M[y0:y1, x0:x1]).mean()) >= 0.9:
                X[y0:y1, x0:x1] = K[y0:y1, x0:x1]
                found += 1
            else:
                missed.append((y0, x0, y1, x1))
        if log:
            log(f'    in place: {key}, {best[0]:.2f} the same')
        return set_indices(t, X), found, missed
    m = X != 0
    lab, _ = ndimage.label(ndimage.binary_dilation(m, structure=np.ones((3, 2 * GAP + 1), bool)))
    for sl in ndimage.find_objects(lab):
        y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
        if m[y0:y1, x0:x1].sum() < MIN_AREA:
            continue
        c = X[y0:y1, x0:x1].astype(np.float32)
        h, w = c.shape
        hit = None
        for key, M, K in pairs:
            if M.shape[0] < h or M.shape[1] < w or K.shape != M.shape:
                continue
            f = M.astype(np.float32)
            ssd = (signal.fftconvolve(f * f, np.ones((h, w), np.float32), 'valid') + (c * c).sum()
                   - 2 * signal.fftconvolve(f, c[::-1, ::-1], 'valid'))
            k = int(np.argmin(ssd))
            y, x = divmod(k, ssd.shape[1])
            if (M[y:y + h, x:x + w] == X[y0:y1, x0:x1]).mean() >= 0.97:
                hit = (key, K, y, x)
                break
        if hit is None:
            missed.append((y0, x0, y1, x1))
            continue
        key, K, y, x = hit
        X[y0:y1, x0:x1] = K[y:y + h, x:x + w]
        found += 1
        if log:
            log(f'    word ({x0},{y0}) {w}x{h}: {key} at ({x},{y})')
    return set_indices(t, X), found, missed


def clut(t):
    tot, c, im, hdr = struct.unpack_from('<IIIH', t, 16)
    return t[16 + hdr + im:16 + hdr + im + c]


def set_clut(t, c):
    t = bytearray(t)
    tot, cl, im, hdr = struct.unpack_from('<IIIH', t, 16)
    t[16 + hdr + im:16 + hdr + im + cl] = c
    return bytes(t)


def compose_atlas(t, pairs, log=None):
    """an atlas of many palettes (the HUD's), its Korean words by indices AND palettes. pairs [(key, Moushouden
    picture, Korean picture)] (TIM2 files of the same bank on both discs). The pair whose indices t repeats at the
    same places (t may be a part of it: the Xbox's HUD 2 is Moushouden's file 1 cut short) gives: each place the Korean
    disc changed where t still has Moushouden's indices, the Korean indices; and each of t's palettes that is one of
    Moushouden's the Korean disc changed (for its words: their clear index, their colours), the Korean palette. The
    Xbox's own palettes and places (its buttons) stay. Returns (picture, words, missed boxes)"""
    X = indices(t)
    H, W = X.shape
    best = (0.0, None)
    for key, tm, tk in pairs:
        M = indices(tm)
        h, w = min(H, M.shape[0]), min(W, M.shape[1])
        if h >= H // 2 and w >= W // 2 and indices(tk).shape == M.shape:   # (the two may differ in size: the shared part)
            r = float((X[:h, :w] == M[:h, :w]).mean())
            if r > best[0]:
                best = (r, (key, tm, tk))
    if best[0] < 0.2:   # (each word below is checked on its own: the Xbox's HUD 2 keeps only Moushouden's words' places)
        return t, 0, [(0, 0, H, W)]
    key, tm, tk = best[1]
    M0 = indices(tm)
    h, w = min(H, M0.shape[0]), min(W, M0.shape[1])
    M, K = np.full((H, W), -1, np.int32), np.full((H, W), -1, np.int32)
    M[:h, :w], K[:h, :w] = M0[:h, :w], indices(tk)[:h, :w]
    found, missed = 0, []
    diff = ndimage.binary_dilation(K != M, structure=np.ones((3, 2 * GAP + 1), bool))
    lab, _ = ndimage.label(diff)
    kept = X == M   # (before any word goes across: slanted letters' boxes overlap, and MUSSANG came out half MUSOU)
    for sl in ndimage.find_objects(lab):
        y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
        same = kept[y0:y1, x0:x1]
        if float(same.mean()) >= 0.9:
            # (only where the Xbox kept Moushouden's pixels: an Xbox button beside a word stays whole)
            X[y0:y1, x0:x1] = np.where(same, K[y0:y1, x0:x1], X[y0:y1, x0:x1])
            found += 1
        else:
            missed.append((y0, x0, y1, x1))
    # (rows past the shared part, the Xbox's own: their words found index for index anywhere in the pair's pictures)
    if h < H:
        rest = X[h:]
        m = rest != 0
        lab, _ = ndimage.label(ndimage.binary_dilation(m, structure=np.ones((3, 2 * GAP + 1), bool)))
        for sl in ndimage.find_objects(lab):
            y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
            if m[y0:y1, x0:x1].sum() < MIN_AREA:
                continue
            c = rest[y0:y1, x0:x1].astype(np.float32)
            ch, cw = c.shape
            hit = None
            for key2, tm2, tk2 in pairs:
                Mf, Kf = indices(tm2), indices(tk2)
                if Mf.shape[0] < ch or Mf.shape[1] < cw or Kf.shape != Mf.shape:
                    continue
                f = Mf.astype(np.float32)
                ssd = (signal.fftconvolve(f * f, np.ones((ch, cw), np.float32), 'valid') + (c * c).sum()
                       - 2 * signal.fftconvolve(f, c[::-1, ::-1], 'valid'))
                y, x = divmod(int(np.argmin(ssd)), ssd.shape[1])
                same = Mf[y:y + ch, x:x + cw] == rest[y0:y1, x0:x1]
                if same.mean() >= 0.9:
                    hit = (Kf[y:y + ch, x:x + cw], same)
                    break
            if hit is None:
                missed.append((h + y0, x0, h + y1, x1))
                continue
            kc, same = hit
            rest[y0:y1, x0:x1] = np.where(same, kc, rest[y0:y1, x0:x1])
            found += 1
    cx, cm, ck = bytearray(clut(t)), clut(tm), clut(tk)
    nm = min(len(cm), len(ck)) // 64
    changed = 0
    for q in range(len(cx) // 64):
        px = bytes(cx[64 * q:64 * q + 64])
        ps = ([q] if q < nm else []) + list(range(nm))
        for p in ps:
            if cm[64 * p:64 * p + 64] == px:
                if ck[64 * p:64 * p + 64] != px:
                    cx[64 * q:64 * q + 64] = ck[64 * p:64 * p + 64]
                    changed += 1
                break
    if log:
        log(f'    {key}: {best[0]:.2f} the same, {found} words, {changed} palettes the Korean')
    return set_clut(set_indices(t, X), bytes(cx)), found, missed


def korean_changes(tx, tm, tk, log=None):
    """the Xbox picture tx (the same as Moushouden's tm, pixel for pixel) with only what the Korean disc's tk changed
    (its words: where it looks other than Moushouden's), put in tx's palette: the Korean disc made its pictures' palettes
    anew, and its soft edges (a box's fade) came out as white blocks when its whole picture was taken"""
    if many_palettes(tx):
        return compose_atlas(tx, [('same', tm, tk)], log)[0]
    a, m, k = decode(tx), decode(tm), decode(tk)
    pm = lambda c: np.concatenate([c[..., :3] * c[..., 3:4], c[..., 3:4]], -1)
    diff = np.abs(pm(k) - pm(m)).max(-1) > 0.12
    diff = ndimage.binary_dilation(diff, structure=np.ones((3, 2 * GAP + 1), bool))
    lab, _ = ndimage.label(diff)
    t = tx
    n = 0
    for sl in ndimage.find_objects(lab):
        y0, y1, x0, x1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
        t = put(t, (y0, x0, y1, x1), k[y0:y1, x0:x1])
        n += 1
    return t
