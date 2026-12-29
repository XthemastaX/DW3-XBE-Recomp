r"""XL's Free Mode difficulty row for the PC port's stage select (src/game/xl_musou.cpp, Dw3XlStageDifficulty*).

XL's stage select (SLUS_206.17 0x1E32B0) shows a side's difficulty while the sides are picked: DIFFICULTY (LINKDAT2
2024 picture 39, 128 x 24 4-bit) and seven flags, lit up to the level (picture 38, 32 x 168 8-bit: the seven lit
flags stacked, yellow to red) or unlit (picture 37, 32 x 24 4-bit). The level is XL's per-slot byte (0x2554C0 + slot,
0-6; 0 lights one flag).

Writes xl\runan\difficulty.tm2: one 384 x 224 8-bit TIM2 (the converter 0xD8B50 takes it as challenge_titles.tm2),
a 32-line row per level 0-6: DIFFICULTY at x 0, the flags at x 127 + 22 * i (as on PS2: 291 wide in all). Palette:
DIFFICULTY's at entries 0-15, the unlit flag's at 16-31, the lit flags' colours from 32 on.
    py -3 make_difficulty.py [out .tm2 [preview .png]]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

W, H, ROW = 384, 224, 32
FLAG_X, FLAG_STEP, TOP = 127, 22, 4
SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order of a 256-entry CLUT


def pictures(d):
    out = []; k = d.find(b'TIM2')
    while k >= 0: out.append(k); k = d.find(b'TIM2', k + 4)
    return out


def pic(d, o):
    """(width, height, indices, palette as 4-byte entries in index order) of the TIM2 picture at o"""
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o + 16)
    base = o + 16 + hdr
    raw = d[base:base + img]
    if it == 4:
        ind = [(raw[i // 2] >> 4) if i & 1 else (raw[i // 2] & 15) for i in range(w * h)]
    else:
        ind = list(raw[:w * h])
    cl = d[base + img:base + img + clut]
    pal = [cl[4 * i:4 * i + 4] for i in range(len(cl) // 4)]
    if len(pal) == 256:
        pal = [pal[SWZ[j]] for j in range(256)]   # stored CSM1: back to index order
    return w, h, ind, pal


def main(out, preview=None, src=None):
    d = (src or arch.xl()).get(2024)   # (src: another XL disc's LINKDAT2, the German pack's)
    P = pictures(d)
    unlit = pic(d, P[37]); lit = pic(d, P[38]); label = pic(d, P[39])
    assert (unlit[0], unlit[1]) == (32, 24) and (lit[0], lit[1]) == (32, 168) and (label[0], label[1]) == (128, 24)
    pal = [b'\0\0\0\0'] * 256
    for i in range(16): pal[i] = label[3][i]
    for i in range(16): pal[16 + i] = unlit[3][i]
    used = sorted(set(lit[2]))
    assert len(used) <= 224, len(used)
    remap = {}
    for k, c in enumerate(used):
        remap[c] = 32 + k
        pal[32 + k] = lit[3][c]
    ind = bytearray(W * H)   # 0: DIFFICULTY's entry 0 (transparent)

    def put(src, first, sx, sy, w, h, dx, dy, mapping=None):
        for y in range(h):
            for x in range(w):
                c = src[2][(sy + y) * src[0] + sx + x]
                e = mapping[c] if mapping else first + c
                if pal[e][3] == 0: continue   # transparent: the flag under it shows
                ind[(dy + y) * W + dx + x] = e

    for lvl in range(7):
        y0 = lvl * ROW + TOP
        put(label, 0, 0, 0, 128, 24, 0, y0)
        for i in range(7):
            if i <= lvl: put(lit, 0, 0, 24 * i, 32, 24, FLAG_X + FLAG_STEP * i, y0, remap)
            else: put(unlit, 16, 0, 0, 32, 24, FLAG_X + FLAG_STEP * i, y0)
    clut = b''.join(pal[SWZ[j]] for j in range(256))   # stored swizzled (CSM1)
    t = open(os.path.join(arch.RUNAN, 'challenge_titles.tm2'), 'rb').read()
    hdr = bytearray(t[16:16 + 48])
    struct.pack_into('<IIIHH', hdr, 0, 48 + len(ind) + len(clut), len(clut), len(ind), 48, 256)
    struct.pack_into('<HH', hdr, 0x14, W, H)
    tex0, = struct.unpack_from('<Q', hdr, 0x18)
    # TBW 6 (384 / 64), TW 9 (512), TH 8 (256)
    tex0 = (tex0 & ~((0x3F << 14) | (0xF << 26) | (0xF << 30))) | (6 << 14) | (9 << 26) | (8 << 30)
    struct.pack_into('<Q', hdr, 0x18, tex0)
    data = t[:16] + bytes(hdr) + bytes(ind) + clut
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    open(out, 'wb').write(data)
    print(out, len(data))
    if preview:
        from PIL import Image
        import tim2
        Image.fromarray(tim2.decode(data)).resize((W * 2, H * 2), Image.NEAREST).save(preview)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(arch.RUNAN, 'difficulty.tm2'),
         sys.argv[2] if len(sys.argv) > 2 else None)
