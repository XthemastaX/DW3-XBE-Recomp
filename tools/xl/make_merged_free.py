r"""The base game's stage select pictures XL's overlay replaces, for the merged Free Mode stage select
(src/game/xl_merged_free.cpp): it opens with XL's pictures (XTREME: XL's force names), and shows the base game's name
and card for a stage listed with its base sides (the user, 11-09: the Yellow Turban Rebellion card and name kept).
The screen has no texture room past its own pictures, so these go into its file before the game converts it:
- merged_stock_name_rows.bin: the stock name rows (picture 9, 304 x 1104 4-bit, a 48-line row per map) of the maps
  XL renames (0, 6, 15, 22), in XL's picture's palette: per map a byte, then 48 * 152 bytes as the picture stores them;
- merged_stock_card0.tm2: the stock picture 12, map 0's card (256 x 128), as it is (the same size as XL's).
    py -3 make_merged_free.py [out folder]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

PICS = {12: ('merged_stock_card0.tm2', 256, 128)}
RENAMED = (0, 6, 15, 22)


def main(out):
    d = arch.xbox().get(1270)
    ks = []; k = d.find(b'TIM2')
    while k >= 0: ks.append(k); k = d.find(b'TIM2', k + 4)
    os.makedirs(out, exist_ok=True)
    for j, (name, w, h) in PICS.items():
        tot, = struct.unpack_from('<I', d, ks[j] + 16)
        assert struct.unpack_from('<HH', d, ks[j] + 16 + 0x14) == (w, h), (j, name)
        data = d[ks[j]:ks[j] + 16 + tot]
        open(os.path.join(out, name), 'wb').write(data)
        print(os.path.join(out, name), len(data))
    # the name rows, stock indices taken to XL's palette (16 colours, nearest)
    x = open(os.path.join(arch.WORK, 'xl', 'default.xbe'), 'rb').read()
    T = [struct.unpack_from('<3I', x, 0x2230E0 + 16 * i) for i in range(2006)]
    xl = arch.Archive(os.path.join(arch.WORK, 'xl', 'media', 'linkdataUS.bns'), T).get(1270)
    kx = []; k = xl.find(b'TIM2')
    while k >= 0: kx.append(k); k = xl.find(b'TIM2', k + 4)

    def part(b, o):
        tot, clut, img, hdr = struct.unpack_from('<IIIH', b, o + 16)
        w, h = struct.unpack_from('<HH', b, o + 16 + 0x14)
        assert b[o + 16 + 0x13] == 4 and (w, h) == (304, 1104)
        io = o + 16 + hdr
        pal = [b[io + img + 4 * i:io + img + 4 * i + 4] for i in range(16)]
        return io, pal
    so, sp = part(d, ks[9]); xo, xp = part(xl, kx[9])
    remap = [min(range(16), key=lambda j: sum((a - b) ** 2 for a, b in zip(sp[i], xp[j]))) for i in range(16)]
    row = 48 * 152
    data = bytearray()
    for m in RENAMED:
        src = d[so + m * row:so + (m + 1) * row]
        data.append(m)
        data += bytes(remap[c & 15] | (remap[c >> 4] << 4) for c in src)
    open(os.path.join(out, 'merged_stock_name_rows.bin'), 'wb').write(data)
    print(os.path.join(out, 'merged_stock_name_rows.bin'), len(data), 'remap', remap)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN)
