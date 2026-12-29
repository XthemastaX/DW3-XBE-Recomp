"""XL's Double Musou cue lightning for the PC port's Warrior bodyguard (src/game/xl_warrior.cpp).
XL draws it over player 1's musou gauge (XL 0x1CEF5C) from LINKDAT2 2040 (128x128 4-bit; rows 0x60-0x77 are three
96x8 lightning frames, the rest the Bodyguards page's labels) with palette 0x4B of LINKDAT2 0 (the HUD atlas's
palettes: a black -> blue -> pale blue ramp). The Xbox has neither, so this writes a 128x32 4-bit TIM2 of rows
0x60-0x7F (frames at v 0, 8, 16) with that palette, as the game's banks hold pictures (16 byte file header first).
    py -3 make_gauge_lightning.py <out .tm2>"""
import os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

ROW0, ROWS, PALETTE = 0x60, 32, 0x4B


def picture(d):
    """the first TIM2 picture: (header offset, fields, header bytes, image bytes, clut bytes)"""
    k = 16
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, k)
    return k, (tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h), d[k:k + hdr], d[k + hdr:k + hdr + img], \
        d[k + hdr + img:k + hdr + img + clut]


def main(out):
    src = arch.xl().get(2040)
    _, f, hdr, img, _ = picture(src)
    tot, clut, isz, hsz, ncol, fmt, mip, ct, it, w, h = f
    assert (w, h, it, ncol) == (128, 128, 4, 16), f
    atlas = arch.xl().get(0)
    _, fa, _, _, aclut = picture(atlas)
    assert fa[7] == 3 and fa[8] == 4, fa   # RGBA32 palettes, 4-bit
    pal = aclut[PALETTE * 64:PALETTE * 64 + 64]
    assert len(pal) == 64
    rowb = w // 2
    pixels = img[ROW0 * rowb:(ROW0 + ROWS) * rowb]
    hdr = bytearray(hdr)
    struct.pack_into('<IIIHHBBBBHH', hdr, 0, hsz + len(pixels) + 64, 64, len(pixels), hsz, 16, fmt, mip, ct, it, w, ROWS)
    # GsTex0 (header + 0x18): TH (bits 30-33) = log2 height
    tex0, = struct.unpack_from('<Q', hdr, 0x18)
    tex0 = (tex0 & ~(0xF << 30)) | ((ROWS.bit_length() - 1) << 30)
    struct.pack_into('<Q', hdr, 0x18, tex0)
    data = src[:16] + bytes(hdr) + pixels + pal
    open(out, 'wb').write(data)
    print(out, w, ROWS, len(data))


if __name__ == '__main__':
    main(sys.argv[1])
