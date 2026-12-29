r"""XL's pictures in Traditional Chinese for 中文 PS2 (lang\chinese_ps2\xlm: the files src/game/lang_german.cpp
XlRunanFile serves from the slot pack's menus folder in xl\runan's place). Run by tools\xl\tw_base.py.

There is no Chinese XL disc. The pictures are cut from the Japanese XL disc as the 日本語 pack's are
(port_japanese_xl.pictures: Moushouden's layout, which the game draws with any served pack from 3 up), the Options
bars' base words from the Taiwanese disc's own Options bank (the menus' 1275, as the base pack serves it), and each
Japanese word drawn over in Chinese: Microsoft JhengHei Bold (the face of the pack's other drawn words), at the
Japanese word's place and letter height, its colours taken from the Japanese letters row by row (their gradient) with
their dark edge. Words in the Remaster's zh-Hant wording (its ja-JP -> zh-Hant), or the base pack's where it already
names the thing (重設武將能力, 觀賞影片).

The name editor: Moushouden's kana page with 注音 keys (opt_body.bin's keyboard: tools\xl\zh_names.py), its prompts
in Moushouden's rows. Not here: XL's bank pictures (xl\text.ovl: challenge banners, loading
titles, the course rows, the bodyguard page's grey labels), the force banners."""
import os
import shutil
import struct
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

FONT = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'msjhbd.ttc')
FONT_LIGHT = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'msjh.ttc')


# ---- pictures as RGBA float, and back -------------------------------------------------------------------------------
class Pic:
    """a TIM2 file's first picture: 32-bit (raw alpha 0-255), or 4 / 8-bit with one palette, or 4-bit with several
    16-colour palettes (pal: which one a region uses)"""

    def __init__(self, t):
        self.t = bytearray(t)
        (self.tot, self.clut, self.img, self.hdr, self.ncol, _, _, self.ct, self.it, self.w,
         self.h) = struct.unpack_from('<IIIHHBBBBHH', t, 16)
        self.io = 16 + self.hdr
        self.co = self.io + self.img

    def pal(self, p=0):
        n = 16 if self.it == 4 else 256
        raw = np.frombuffer(bytes(self.t[self.co + 64 * p if self.it == 4 else self.co:][:4 * n]), np.uint8)
        c = raw.reshape(-1, 4).astype(np.float32)
        c[:, 3] = np.minimum(255, c[:, 3] * 2)
        if self.it == 5 and not (self.ct & 0x80):
            idx = np.arange(256)
            s = idx & 0x18
            c = c[(idx & ~0x18) | np.where(s == 8, 16, np.where(s == 16, 8, s))]
        return c / 255

    def ind(self):
        if self.it == 4:
            raw = np.frombuffer(bytes(self.t[self.io:self.io + self.w * self.h // 2]), np.uint8)
            return np.stack([raw & 15, raw >> 4], -1).reshape(self.h, self.w)
        return np.frombuffer(bytes(self.t[self.io:self.io + self.w * self.h]), np.uint8).reshape(self.h, self.w)

    def rgba(self, p=0):
        if self.it == 3:
            return np.frombuffer(bytes(self.t[self.io:self.io + self.w * self.h * 4]), np.uint8).reshape(
                self.h, self.w, 4).astype(np.float32) / 255
        return self.pal(p)[self.ind()]

    def put(self, box, rgba, p=0):
        """box (y0, x0, y1, x1) drawn as rgba: 32-bit as it is, else each pixel the nearest of palette p"""
        y0, x0, y1, x1 = box
        if self.it == 3:
            a = self.rgba()
            a[y0:y1, x0:x1] = rgba
            self.t[self.io:self.io + self.w * self.h * 4] = (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8).tobytes()
            return
        pal = self.pal(p)
        pm = lambda c: np.concatenate([c[..., :3] * c[..., 3:4], c[..., 3:4]], -1)
        src = rgba.reshape(-1, 4)
        d = ((pm(src)[:, None, :] - pm(pal)[None, :, :]) ** 2 * np.array([1, 1, 1, 2], np.float32)).sum(-1)
        ind = self.ind().copy()
        ind[y0:y1, x0:x1] = np.argmin(d, 1).reshape(y1 - y0, x1 - x0)
        if self.it == 4:
            f = ind.reshape(-1).astype(np.uint8)
            self.t[self.io:self.io + self.w * self.h // 2] = (f[0::2] | (f[1::2] << 4)).tobytes()
        else:
            self.t[self.io:self.io + self.w * self.h] = ind.astype(np.uint8).tobytes()


# ---- a word ---------------------------------------------------------------------------------------------------------
def _lum(c):
    return c[..., 0] * 0.3 + c[..., 1] * 0.59 + c[..., 2] * 0.11


def glyphs(s, italic=0.0, font=FONT):
    """s's ink, 0-1 (96-pixel letters), cropped across to its ink and down to a full character's (國's: a thin one,
    一, keeps its place in the height), sheared right by italic (x per y)"""
    f = ImageFont.truetype(font, 96)

    def ink(t):
        im = Image.new('L', (len(t) * 110 + 80, 150), 0)
        ImageDraw.Draw(im).text((20, 10), t, fill=255, font=f)
        if italic:
            im = im.transform(im.size, Image.AFFINE, (1, italic, -italic * 150, 0, 1, 0), Image.BICUBIC)
        return np.array(im, np.float32) / 255
    a, ref = ink(s), ink('國')
    ys = np.nonzero((a > 0.02).any(1) | (ref[:, :a.shape[1]] > 0.02).any(1))[0] if ref.shape[1] >= a.shape[1] else         np.nonzero((a > 0.02).any(1))[0]
    ry = np.nonzero((ref > 0.02).any(1))[0]
    y0, y1 = min(ys.min(), ry.min()), max(ys.max(), ry.max()) + 1
    xs = np.nonzero((a > 0.02).any(0))[0]
    return a[y0:y1, xs.min():xs.max() + 1]


def erase(a, box, dark=False):
    """the letters in box taken out of a plate (inpainted from the plate round them); dark: dark letters"""
    import cv2
    y0, x0, y1, x1 = box
    r = a[y0:y1, x0:x1]
    L = _lum(r)
    med = np.median(L[r[..., 3] > 0.5]) if (r[..., 3] > 0.5).any() else 0.5
    m = ((med - L) > 0.08 if dark else (L - med) > 0.2) & (r[..., 3] > 0.3)   # (the letters: a plate's darker rims
    # stay; dark letters on a light band: their soft edges too)
    m = ndimage.binary_dilation(m, iterations=2)
    rgb = (np.clip(r[..., :3], 0, 1) * 255).astype(np.uint8)
    a[y0:y1, x0:x1, :3] = cv2.inpaint(rgb, m.astype(np.uint8), 4, cv2.INPAINT_TELEA).astype(np.float32) / 255


def word(a, box, s, plate=False, italic=0.0, align='center', edge=None, ink=None, squeeze=1.0, keep_ink_box=False,
         bright=None, shadow=None, left_x=None, style=None, dark=False, font=FONT):
    """s drawn over the Japanese word in a's box (y0, x0, y1, x1; a: RGBA float, changed in place): the Japanese
    letters' ink rows and span (ink: (y0, y1) to set them), their fill colour row by row and their edge's colour; plate:
    the word sits on a bar (its letters inpainted out of it), else the box is cleared. edge: the edge's width (None:
    1 where the Japanese letters have one). Returns the box drawn in."""
    y0, x0, y1, x1 = box
    r = a[y0:y1, x0:x1].copy() if style is None else a[style[0]:style[2], style[1]:style[3]].copy()
    L = _lum(r)
    if plate:
        med = np.median(L[r[..., 3] > 0.5]) if (r[..., 3] > 0.5).any() else 0.5
        op = ((med - L if dark else L - med) > 0.2) & (r[..., 3] > 0.3)
    else:
        op = r[..., 3] > 0.3
    if not op.any():
        raise ValueError(f'no letters in {box}')
    v = L[op]
    thr = bright if bright is not None else (np.percentile(v, 15) + np.percentile(v, 92)) / 2
    fill = op & ((L < thr) if dark else (L > thr))
    if not fill.any():
        fill = op
    outl = op & ~fill
    ys, xs = np.nonzero(op)
    ty0, ty1 = (ys.min(), ys.max() + 1) if ink is None else (ink[0] - y0, ink[1] - y0)
    tx0, tx1 = (xs.min(), xs.max() + 1) if style is None else (0, x1 - x0)
    # the fill's colour by the row of the letters (rows without fill: the nearest that has), mapped onto the new ink
    fy = np.nonzero(fill.any(1))[0]
    sy0, sy1 = (ys.min(), ys.max() + 1)
    rows = np.zeros((y1 - y0, 4), np.float32)
    for y in range(y1 - y0):
        t = (y - ty0) / max(1, ty1 - ty0 - 1)
        want = sy0 + min(1, max(0, t)) * (sy1 - 1 - sy0)
        k = fy[np.argmin(np.abs(fy - want))]
        rows[y] = np.median(r[k][fill[k]], 0)
    rows[:, 3] = 1
    oc = np.median(r[outl], 0) if outl.sum() > 0.15 * fill.sum() else None
    if oc is not None:
        oc[3] = 1
    if edge is None:
        edge = 1 if oc is not None else 0
    # out with the Japanese
    if plate:
        erase(a, box, dark)
    else:
        a[y0:y1, x0:x1] = 0
    # the Chinese at the Japanese ink's height, no wider than the box (keep_ink_box: than the Japanese ink)
    g = glyphs(s, italic, font)
    H = ty1 - ty0
    W = int(round(g.shape[1] * H / g.shape[0] * squeeze))
    room = (tx1 - tx0) if keep_ink_box else (x1 - x0 - 2 * edge - 1)
    W = max(1, min(W, room))
    if align == 'center':
        left = (tx0 + tx1) // 2 - W // 2
        left = max(edge, min(left, x1 - x0 - W - edge))
    elif align == 'left':
        left = max(edge, tx0 if left_x is None else left_x - x0)
        W = min(W, x1 - x0 - edge - left)
    else:
        left = min(tx1, x1 - x0 - edge) - W
    g = np.array(Image.fromarray((g * 255).astype(np.uint8)).resize((W, H), Image.LANCZOS), np.float32) / 255
    canvas = np.zeros((y1 - y0, x1 - x0), np.float32)
    canvas[ty0:ty0 + H, left:left + W] = g
    reg = a[y0:y1, x0:x1]
    if shadow:   # ((dy, dx), strength): a dark shadow under the letters (the plates' words have one)
        (dy, dx), k = shadow
        sh = np.zeros_like(canvas)
        sh[dy:, dx:] = ndimage.grey_dilation(canvas, size=(3, 3))[:canvas.shape[0] - dy, :canvas.shape[1] - dx]
        m = (sh * k)[..., None]
        reg[..., :3] = reg[..., :3] * (1 - m)
        reg[..., 3] = np.maximum(reg[..., 3], sh * k)
    if edge and oc is not None:
        ring = ndimage.grey_dilation(canvas, size=(2 * edge + 1, 2 * edge + 1))
        m = ring[..., None]
        reg[..., :3] = reg[..., :3] * (1 - m) + oc[None, None, :3] * m
        reg[..., 3] = np.maximum(reg[..., 3], ring)
    m = canvas[..., None]
    reg[..., :3] = reg[..., :3] * (1 - m) + rows[:, None, :3] * m
    reg[..., 3] = np.maximum(reg[..., 3], canvas)
    return box


def redraw(t, items, p=0):
    """a TIM2 file with items [(box, Chinese, options)] drawn (palette p's region)"""
    P = Pic(t)
    a = P.rgba(p)
    lo = None
    for box, s, opt in items:
        if s is None:   # (a box cleared)
            a[box[0]:box[2], box[1]:box[3]] = 0
        else:
            word(a, box, s, **opt)
        lo = box if lo is None else (min(lo[0], box[0]), min(lo[1], box[1]), max(lo[2], box[2]), max(lo[3], box[3]))
    y0, x0, y1, x1 = lo
    P.put(lo, a[y0:y1, x0:x1], p)
    return bytes(P.t)


# ---- the words, by file -------------------------------------------------------------------------------------------
def _rows(y0, pitch, words, x0, x1, **opt):
    return [((y0 + pitch * k, x0, y0 + pitch * (k + 1), x1), w, dict(opt)) for k, w in enumerate(words) if w]


SERIF = dict(edge=1)
PLATE = dict(italic=0.2, align='left', shadow=((2, 2), 0.7))   # (the Database's plates: clear inside, a red rim)
WORDS = {
    # the bodyguard page's labels (護衛部隊 ... 成長ポイント; 性別 small, メンバー on its plate)
    'bg_labels.tm2': [((0, 0, 24, 128), '護衛部隊', dict(align='left', left_x=1)),
                      ((24, 0, 48, 128), '成長類型', dict(align='left', left_x=1)),
                      ((48, 0, 72, 128), '變更服裝', dict(align='left', left_x=1)),
                      ((72, 0, 96, 128), '變更裝備', dict(align='left', left_x=1)),
                      ((96, 0, 112, 60), '性別', dict(align='left')),
                      ((112, 0, 128, 92), '成員', dict(plate=True)),
                      ((128, 0, 152, 128), '成長點數', dict(align='left', left_x=1))],
    'difficulty.tm2': [((32 * k, 0, 32 * k + 32, 126), '關卡難度', dict(align='left', keep_ink_box=True))
                       for k in range(7)],
    'db_labels.tm2': [((14, 40, 54, 300), '武將事典', PLATE), ((80, 40, 122, 300), '持有武器一覽', PLATE),
                      ((148, 40, 190, 300), '持有道具一覽', PLATE), ((216, 40, 258, 302), '護衛兵裝備一覽', PLATE)],
    'getitem_bg_title.tm2': [((4, 0, 60, 320), '獲得護衛兵武器', dict(italic=0.2, align='left')),
                             ((66, 0, 124, 320), '獲得護衛兵道具', dict(italic=0.2, align='left'))],
    'menu_bodyguard.tm2': [((0, 40, 48, 248), '普通護衛兵', dict(edge=2)), ((50, 40, 96, 248), '無雙護衛兵', dict(edge=2))],
    'menu_xtreme.tm2': [((0, 40, 48, 248), '猛將傳', dict(edge=2)), ((50, 40, 96, 248), '原版', dict(edge=2))],
    'save_list_modes.tm2': _rows(0, 24, ('原版', '猛將傳'), 0, 96),
    'save_list_names.tm2': _rows(0, 24, ('汝南之戰', '貂蟬千里行', '石亭之戰', '擊退吳水軍', '南蠻平定戰'), 0, 152,
                                 align='left', keep_ink_box=False),
    'select_label.tm2': [((12, 20, 47, 232), '選擇1P角色', dict(plate=True, italic=0.15)),
                         ((68, 20, 103, 232), '選擇2P角色', dict(plate=True, italic=0.15)),
                         ((124, 20, 159, 232), '選擇無雙護衛兵', dict(plate=True, italic=0.15))],
    # the challenges' titles, a character a cell (速駆 流星 連撃 統一: the Remaster's 疾馳 流星 連擊 統一)
    'challenge_titles.tm2': [((48 * r, 72 * c, 48 * r + 48, 72 * c + 72), ch, dict(ink=(48 * r + 3, 48 * r + 45)))
                             for r, w in enumerate(('疾馳', '流星', '連擊', '統一')) for c, ch in enumerate(w)],
    # the score pages' labels (獲得武勲ランキング ... コンボ; 人 kept)
    'score_labels.tm2': [((0, 0, 24, 256), '獲得功勛排行榜', {}), ((24, 0, 48, 256), '擊破數排行榜', {}),
                         ((48, 0, 72, 256), '通關時間排行榜', {}),
                         ((72, 0, 96, 120), '擊破數', dict(align='left')), ((96, 0, 120, 150), '擊敗武將', dict(align='left')),
                         ((120, 0, 144, 150), '通關時間', dict(align='left')), ((144, 0, 168, 150), '獎勵', dict(align='left')),
                         ((168, 0, 192, 150), '獲得功勛', dict(align='left')), ((168, 170, 192, 256), '連擊', {})],
}
# opt_bits.tm2 (make_options' pieces, each in its own palette): (palette, items)
BITS = [
    (1, [((110, 0, 158, 256), '請選擇要重設能力的武將。', dict(align='left', ink=(116, 132)))]),
    (5, [((158, 168, 174, 208), '性別', dict(align='left'))]),
    (6, [((174, 168, 190, 256), '成員', dict(plate=True))]),
    # the bodyguard editor's prompts in Moushouden's rows (the 注音 name editor is its kana page: src/game/
    # xl_options.cpp KanaMode; 2032 #3 rows v, two a prompt: 0 + 24 / 48 a new unit's gender / name, 72 + 96 the
    # first (the leader), 120 (its number drawn first, x 0-24) + 96 a member, 144 + 192 / 168 editing; 216 the digits)
    (9, [((374 + v, 0, 398 + v, 256), s, dict(align='left', left_x=26 if v == 120 else 8))
         for v, s in ((0, '新建護衛部隊：'), (24, '請決定性別。'), (48, '請輸入部隊名稱。'), (72, '第１位護衛兵為隊長，'),
                      (96, '請輸入護衛兵名稱。'), (120, '號護衛兵：'), (144, '要修改的護衛兵名稱，'),
                      (168, '請從一覽中選擇。'), (192, '請重新輸入。'))]),
]


# opt_bars.tm2 (32-bit): XL's two new bars and headings, NOVICE / VERY HARD (XL) (make_options.bars' places)
BARS_TOP = [((4, 76, 36, 236), '重設武將能力', dict(plate=True, align='left', left_x=82)),
            ((44, 46, 76, 190), '創建護衛部隊', dict(plate=True, align='left', left_x=54)),
            ((0, 318, 32, 500), '重設武將能力', dict(italic=0.2, align='left', edge=1)),
            ((40, 318, 72, 500), '創建護衛部隊', dict(italic=0.2, align='left', edge=1)),
            ((80, 96, 104, 192), '入門', dict(align='left')), ((104, 96, 128, 192), '入門', dict(align='left')),
            ((80, 192, 104, 327), '最強(猛將傳)', dict(align='left')),
            ((104, 192, 128, 327), '最強(猛將傳)', dict(align='left'))]


def list_bars(P, base9, stock9):
    """opt_bars' list (make_options.BAR_Y, BAR_V: XL's 11 bars): XL's own bars (their length and slant: the base
    game's differ, the user 2 Dec) with the Taiwanese disc's letters moved onto them (its Options bank 1275 #9, as the
    menus serve it, words every one of XL's, in the Xbox's rows); CONTROLLER with the Xbox's Controller S
    (make_options.xbox_icon), the DualShock one (bar 10) XL's; SAVE/LOAD and its greyed copy as make_options made
    them (the base pack's bar)"""
    import make_options as MOP
    a = P.rgba()

    def rows(xb, v):
        return [[tuple(int(c) for c in xb[v + y][x]) for x in range(272)] for y in range(40)]

    for k, v in enumerate(MOP.BAR_V):
        if k in (5, 9):
            continue
        y = MOP.BAR_Y + 40 * k
        # XL's own bar (its length and slant), the disc's letters moved onto it
        b = letters_onto(a[y:y + 40, 0:272].copy(), np.array(rows(base9, v), np.float32) / 255)
        if k == 1:   # (the Xbox's Controller S for the DualShock)
            q = [[tuple(int(c) for c in (np.clip(px, 0, 1) * 255 + 0.5)) for px in row] for row in b]
            b = np.array(MOP.xbox_icon(q, rows(stock9, v), (20, 0, 72, 40)), np.float32) / 255
        a[y:y + 40, 0:272] = b
    P.put((0, 0, P.h, P.w), a)




def _letter_mask(b):
    """a bar's letters: bright and unsaturated against the bar (the icons are orange), with their dark edge"""
    rgb, al = b[..., :3], b[..., 3]
    L = _lum(b)
    sat = rgb.max(-1) - rgb.min(-1)
    med = np.median(L[al > 0.5])
    core = (L > med + 0.15) & (sat < 0.25) & (al > 0.5)
    icon = ndimage.binary_dilation((sat > 0.3) & (L > 0.25) & (al > 0.5), iterations=2)   # (the orange icons and
    core &= ~icon                                                                          # their white edges)
    lab, n = ndimage.label(ndimage.binary_dilation(core, iterations=2))
    keep = np.zeros_like(core)
    for i, sl in enumerate(ndimage.find_objects(lab), 1):   # (specks of the bar's texture out)
        if core[sl][lab[sl] == i].sum() >= 6:
            keep |= lab == i
    return core & keep


def letters_onto(xl, base):
    """xl (an XL bar, RGBA float) with its letters inpainted out and base's letters (with their edge) laid in, centred
    where xl's were"""
    import cv2
    mx, mb = _letter_mask(xl), _letter_mask(base)
    ys, xs = np.nonzero(mx)
    cx = (xs.min() + xs.max()) // 2 if len(xs) else xl.shape[1] // 2
    m = ndimage.binary_dilation(mx, iterations=2).astype(np.uint8)
    rgb = (np.clip(xl[..., :3], 0, 1) * 255).astype(np.uint8)
    xl[..., :3] = cv2.inpaint(rgb, m, 3, cv2.INPAINT_TELEA).astype(np.float32) / 255
    ys, xs = np.nonzero(mb)
    if not len(xs):
        return xl
    dx = cx - (xs.min() + xs.max()) // 2
    edge = ndimage.binary_dilation(mb, iterations=1)
    for y, x in zip(*np.nonzero(edge)):
        tx = x + dx
        if 0 <= tx < xl.shape[1] and xl[y, tx, 3] > 0.5:
            xl[y, tx, :3] = base[y, x, :3]
    return xl


# the Database menu's plates: the Taiwanese disc's own (its LINKDATA 1579 picture 3: 武將列傳, 持有武器一覽,
# 持有寶物一覽, 68 apart as XL's), XL's fourth (護衛兵裝備一覽) on a copy of its third plate in its letters' colours
TW_DB_LABELS = (1579, 3)


def db_labels(t_jp, t_tw):
    a, tw = Pic(t_jp).rgba(), Pic(t_tw).rgba()
    assert a.shape[:2] == (268, 320) and tw.shape[:2] == (200, 320), (a.shape, tw.shape)
    a[:] = 0
    a[:200] = tw
    plate = tw[136:200].copy()
    # the third plate's letters out (not its red rim, and only left of the rim's curve): the plate's inside there
    rgb, al = plate[..., :3], plate[..., 3]
    red = (rgb[..., 0] > rgb[..., 1] + 0.25) & (rgb[..., 0] > rgb[..., 2] + 0.25)
    inside = plate[(al < 0.3) & (al > 0.1)]
    tint = np.median(inside, 0) if len(inside) else np.array([0, 0, 0, 0.22], np.float32)
    letters = (al >= 0.3) & ~ndimage.binary_dilation(red, iterations=2)
    letters[:, 290:] = False
    letters[:8] = letters[-8:] = False
    plate[letters] = tint
    a[204:268] = plate
    # the words drawn on their own (the size of the third plate's letters, 68 lower: rows 155-185, from x 51;
    # Microsoft JhengHei's lighter weight, nearer the disc's strokes, in its letters' colours) and laid over the plate
    tmp = a.copy()
    tmp[136:200] = tw[136:200]
    box = (204 + 10, 30, 204 + 56, 290)
    word(tmp, box, '護衛兵裝備一覽', italic=0.2, align='left', left_x=51, ink=(155 + 68, 185 + 68), font=FONT_LIGHT,
         style=(136 + 10, 30, 136 + 56, 290))
    r, w = a[box[0]:box[2], box[1]:box[3]], tmp[box[0]:box[2], box[1]:box[3]]
    m = w[..., 3:4]
    out_a = m + r[..., 3:4] * (1 - m)
    r[..., :3] = np.where(out_a > 0, (w[..., :3] * m + r[..., :3] * r[..., 3:4] * (1 - m)) / np.maximum(out_a, 1e-6), 0)
    r[..., 3:4] = out_a
    P = Pic(t_jp)
    P.put((0, 0, P.h, P.w), a)
    return bytes(P.t)


def main(jp_iso, out, tw_iso=None):
    r"""XL's pictures into out (lang\chinese_ps2\xlm, its base.ovl / base_tab.bin already made): [file]"""
    import arch
    import port_japanese_text as PJ
    import port_japanese_xl as PX
    import xl_src
    sys.path.insert(0, os.path.join(HERE, '..', 'icons'))
    import make_ps_icons
    tmp = tempfile.mkdtemp(prefix='zh_xl_pictures_')
    try:
        for f in ('base.ovl', 'base_tab.bin'):
            shutil.copy(os.path.join(out, f), tmp)
        D = xl_src.JpSrc(PJ.JpDisc(jp_iso))
        D.lang = 'zh'   # (port_japanese_xl.pictures: the Options bank as the slot pack's menus serve it)
        PX.pictures(D, tmp)
        made = []
        for name, items in WORDS.items():
            t = open(os.path.join(tmp, name), 'rb').read()
            try:
                t = redraw(t, items)
            except Exception as e:
                raise RuntimeError(f'{name}: {e}') from e
            open(os.path.join(out, name), 'wb').write(t)
            made.append(name)
        if tw_iso:
            import port_chinese_ps2 as T
            import port_german as PG
            d = T.tw_bns(T.check_tw(tw_iso)).get(TW_DB_LABELS[0])
            o, n = PG.tim2_pictures(d)[TW_DB_LABELS[1]]
            jp = open(os.path.join(tmp, 'db_labels.tm2'), 'rb').read()
            open(os.path.join(out, 'db_labels.tm2'), 'wb').write(db_labels(jp, d[o:o + n]))
        t = open(os.path.join(tmp, 'opt_bits.tm2'), 'rb').read()
        for p, items in BITS:
            t = redraw(t, items, p)
        open(os.path.join(out, 'opt_bits.tm2'), 'wb').write(t)
        import zh_names   # (Moushouden's 8-bit editor pictures, its keyboard with the 注音 keys)
        body = open(os.path.join(tmp, 'opt_body.bin'), 'rb').read()
        open(os.path.join(out, 'opt_body.bin'), 'wb').write(zh_names.keyboard_body(body))
        made.append('opt_body.bin')
        P = Pic(open(os.path.join(tmp, 'opt_bars.tm2'), 'rb').read())
        base9 = make_ps_icons.Pic.find(PX.kr_xbox_file(arch.XBOX, arch.RUNAN, out, 1275), 9).rgba()
        stock9 = make_ps_icons.Pic.find(arch.xbox().get(1275), 9).rgba()
        list_bars(P, base9, stock9)
        open(os.path.join(out, 'opt_bars.tm2'), 'wb').write(redraw(bytes(P.t), BARS_TOP))
        made += ['opt_bits.tm2', 'opt_bars.tm2']
        print(f"  XL's pictures: {len(made)} files in Chinese ({', '.join(made)})")
        return made
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None)
