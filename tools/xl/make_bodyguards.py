r"""XL's Bodyguards page labels for the PC port's XL Bodyguards page (src/game/xl_bg_page.cpp).

XL's page (SLUS_206.17 0x207970) draws its row labels from LINKDAT2 2040 (a 128 x 128 4-bit picture the preparation
screen loads: UNIT (0, 0, 96 x 24), GROWTH TYPE (0, 0x18, 96 x 24), UNIFORM (0, 0x30, 96 x 24), CHANGE EQUIPMENT
(0, 0x48, 128 x 24); rows 0x60 on are unused brush strokes) and two labels from its HUD atlas LINKDAT2 0 that the
Xbox's atlas (linkdataUS 1) lacks at the same place: SEX (palette 0x3A, (0x2F8, 0xE0), 40 x 16) and MEMBERS (palette
0x3B, (0x2C8, 0xF0), 88 x 16). The other labels (NUMBER, TYPE, ORDERS, BODYGUARDS, WEAPON, ITEM, CLASS, TITLE,
POINTS, LIFE..DEFENSE) are the Xbox's own pictures at XL's places. For the results' growth page (DrawResults in the
same file; XL's results overlay dbase 0x5B7B78 draws picture 11 of LINKDAT2 2037, a 128 x 24 4-bit TIM2, as (0, 0,
96 x 24)): GROWTH POINTS.

Writes xl\runan\bg_labels.tm2: one 128 x 160 8-bit TIM2 (the converter 0xD8B50 takes it as challenge_titles.tm2):
2040's rows 0-0x5F with its palette at entries 0-15, SEX at (0, 0x60) with palette 0x3A at entries 16-31, MEMBERS at
(0, 0x70) with palette 0x3B at entries 32-47, GROWTH POINTS at (0, 0x80) (96 x 24) with its palette at entries 48-63.
    py -3 make_bodyguards.py [out .tm2 [preview .png]]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

W, H = 128, 160   # TH 8 (as challenge_titles.tm2: 144 x 192 under TW = TH = 8)
# (name, file, palette, (u, v, w, h) in the source, (x, y) in the output, first palette entry)
SEX = (0x3A, (0x2F8, 0xE0, 40, 16), (0, 0x60), 16)
MEMBERS = (0x3B, (0x2C8, 0xF0, 88, 16), (0, 0x70), 32)
SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order of a 256-entry CLUT


def pic(d):
    """(width, height, 4-bit pixel bytes, CLUT bytes) of a 4-bit TIM2's first picture"""
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, 16)
    base = 16 + hdr
    if it == 5 and ct == 3:   # (an 8-bit one using at most 16 colours, the Korean disc's: made 4-bit)
        px8 = d[base:base + img]
        cl = d[base + img:base + img + clut]
        sw = lambda j: (j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1)   # (the CLUT's CSM1 order)
        used = sorted(set(px8))
        if len(used) > 16:   # (antialiased: its colours brought down to 16, alpha kept)
            from PIL import Image
            rgba = Image.frombytes('RGBA', (w, h), b''.join(cl[4 * sw(c):4 * sw(c) + 4] for c in px8[:w * h]))
            q = rgba.quantize(16, method=Image.Quantize.FASTOCTREE)
            qp = q.getpalette('RGBA')[:64]
            nibs = q.tobytes()
            nib = bytes(nibs[i] | (nibs[i + 1] << 4) for i in range(0, w * h, 2))
            return w, h, nib, bytes(qp) + bytes(64 - len(qp))
        new = {c: i for i, c in enumerate(used)}
        nib = bytes(new[px8[i]] | (new[px8[i + 1]] << 4) for i in range(0, w * h, 2))
        pal = b''.join(cl[4 * sw(c):4 * sw(c) + 4] for c in used) + bytes(4 * (16 - len(used)))
        return w, h, nib, pal
    assert it == 4 and ct == 3, (it, ct)
    return w, h, d[base:base + img], d[base + img:base + img + clut]


def px(img, w, x, y):
    b = img[(y * w + x) // 2]
    return (b >> 4) if x & 1 else (b & 15)


def main(out, preview=None, src=None):
    L = src or arch.xl()   # (src: another XL disc's LINKDAT2, the German pack's)
    lw, lh, limg, lclut = pic(L.get(2040))
    assert (lw, lh) == (128, 128) and len(lclut) == 64
    aw, ah, aimg, aclut = pic(L.get(0))
    assert (aw, ah) == (1024, 256)
    ind = bytearray(W * H)
    for y in range(0x60):
        for x in range(W):
            ind[y * W + x] = px(limg, lw, x, y)
    pal = [b'\0\0\0\0'] * 256
    for i in range(16): pal[i] = lclut[4 * i:4 * i + 4]
    for p, (u, v, w, h), (ox, oy), first in (SEX, MEMBERS):
        for y in range(h):
            for x in range(w):
                ind[(oy + y) * W + ox + x] = first + px(aimg, aw, u + x, v + y)
        src = aclut[64 * p:64 * p + 64]
        for i in range(16): pal[first + i] = src[4 * i:4 * i + 4]
    # GROWTH POINTS: LINKDAT2 2037's picture 11 (an archive of TIM2s: count, sizes in 16-byte units, data 16-aligned)
    d = L.get(2037)
    n, = struct.unpack_from('<I', d, 0)
    sizes = struct.unpack_from('<%dI' % n, d, 4)
    at = (4 + 4 * n + 15) & ~15
    starts = []
    for i in range(n):
        starts.append(at)
        at += 16 * sizes[i]
    # (picture 11, 128 x 24; the Korean disc's bank has no picture 10, so it is found by its size)
    g = next(i for i in range(n) if struct.unpack_from('<HH', d, starts[i] + 16 + 0x14) == (128, 24))
    gw, gh, gimg, gclut = pic(d[starts[g]:starts[g] + 16 * sizes[g]])
    assert (gw, gh) == (128, 24) and len(gclut) == 64
    # (another disc's word may be longer than XL's 96: 성장포인트; its whole 128, src/game/xl_bg_page.cpp draws it
    # narrowed with 한국어)
    for y in range(24):
        for x in range(128 if src else 96):
            ind[(0x80 + y) * W + x] = 48 + px(gimg, gw, x, y)
    for i in range(16): pal[48 + i] = gclut[4 * i:4 * i + 4]
    clut = b''.join(pal[SWZ[j]] for j in range(256))   # stored swizzled (CSM1)
    # the header: challenge_titles' (an 8-bit TIM2 the converter takes) with this size
    t = open(os.path.join(arch.RUNAN, 'challenge_titles.tm2'), 'rb').read()
    hdr = bytearray(t[16:16 + 48])
    struct.pack_into('<IIIHH', hdr, 0, 48 + len(ind) + len(clut), len(clut), len(ind), 48, 256)
    struct.pack_into('<HH', hdr, 0x14, W, H)
    tex0, = struct.unpack_from('<Q', hdr, 0x18)
    tex0 = (tex0 & ~((0x3F << 14) | (0xF << 26) | (0xF << 30))) | (2 << 14) | (7 << 26) | (8 << 30)
    struct.pack_into('<Q', hdr, 0x18, tex0)
    data = t[:16] + bytes(hdr) + bytes(ind) + clut
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    open(out, 'wb').write(data)
    print(out, len(data))
    if preview:
        from PIL import Image
        import tim2
        Image.fromarray(tim2.decode(data)).resize((W * 4, H * 4), Image.NEAREST).save(preview)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(arch.RUNAN, 'bg_labels.tm2'),
         sys.argv[2] if len(sys.argv) > 2 else None)
