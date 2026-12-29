r"""XL's two extra weapon element icons for the PC port's detail panel (src/game/xl_weapon_fx.cpp).

The menu atlas is linkdataUS file 1 (XL: LINKDAT2 0), a 1024 x 256 4-bit TIM2 with one 16-colour CLUT a sprite. The
element icons are 24 x 24 at (992, 24 i) with CLUT 0x37 + i on the Xbox (0x35 + i in XL; the Xbox's CLUT k is XL's
k - 2 here). The Xbox has i = 0-2 (two elements and the slash); XL adds i = 3 (a swirl, XL bit 45) and 4 (a starburst,
XL bit 46 alone) at (992, 72) / (992, 96), CLUTs 56 / 57. On the Xbox that region is empty and CLUTs 58 / 59 are blank
fillers, so the port lays XL's pixels and CLUTs there and the icons are the Xbox's own sprites 0x3A / 0x3B.
Writes <out> (xl\runan\element_icons.bin): "XLEI", then for each of the 2 icons its 24 x 24 pixels (12 bytes a row,
the atlas's nibble order) and its CLUT (64 bytes).
    py -3 make_element_icons.py <out>"""
import os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

X, W, H = 992, 24, 24


def parts(d):
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, 16)
    assert (w, h, it) == (1024, 256, 4), (w, h, it)
    io = 16 + hdr
    return io, io + img, clut // 64


def main(out):
    xl, xb = arch.xl().get(0), arch.xbox().get(1)
    lio, lco, ln = parts(xl)
    bio, bco, bn = parts(xb)
    assert ln == 96 and bn == 98, (ln, bn)
    blob = bytearray(b'XLEI')
    for i in (3, 4):
        y0 = 24 * i
        for y in range(y0, y0 + H):
            o = y * 512 + X // 2
            assert xb[bio + o:bio + o + W // 2] == bytes(W // 2), ('Xbox atlas not empty at', y)
            blob += xl[lio + o:lio + o + W // 2]
        xk, bk = 0x35 + i, 0x37 + i
        assert xb[bco + 64 * bk:bco + 64 * bk + 64] == xb[bco + 64 * 61:bco + 64 * 61 + 64], ('CLUT %d in use' % bk)
        blob += xl[lco + 64 * xk:lco + 64 * xk + 64]
    open(out, 'wb').write(blob)
    print(out, len(blob))


if __name__ == '__main__':
    main(sys.argv[1])
