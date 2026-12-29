r"""XL's soldier uniforms for the PC port's XL bodyguards (src/game/xl_soldier_tex.cpp, src/game/xl_bg_battle.cpp).

The Xbox's soldier textures (linkdataUS 137-152, XFTX) are exact conversions of the PS2 game's tm3 files (PS2 DW3
linkdata 191-206): the 256 x 256 8-bit pixels Morton-swizzled, each 256-entry palette CSM1-unscrambled, RGBA -> BGRA,
alpha doubled (0x80 = opaque -> 0xFF). XL (LINKDAT2 104-119) keeps those pixels and palettes and appends uniforms (4
palettes each) for its bodyguard colours, except the Lady Guard (model 0x2B): XL 106 is a redone sheet (16.5 % of the
pixels and all palettes differ; the model files are byte-identical, so it fits the Xbox's mesh 288).

Writes xl\runan\soldier_tex.bin: "XLST", count, then per file {linkdataUS file, model, uniforms, size} (u32 each),
then the XFTX files one after another, each padded to 2048 bytes:
  - 139 (0x2B Lady Guard): XL's whole sheet, 16 uniforms (the "XL look", setting xl_bg_lady_xl)
  - 137 / 138 / 140 / 142 (0x29 / 0x2A / 0x2C / 0x32, Male): 18 uniforms; 148 / 149 / 151 (0x34 / 0x35 / 0x37, Nanman
    Male): 10; 150 (0x36, Nanman Female): 18. Their first uniforms are checked byte for byte against the Xbox's file.
Checks first that the converter turns PS2 191-206 into the Xbox's 137-152 byte for byte (header layout included).
    py -3 make_soldier_tex.py [out .bin]"""
import os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order <-> logical (own inverse)
TRXREG = bytes([0x52, 0, 0, 0, 0, 0, 0, 0])

# (model, Xbox linkdataUS texture, PS2 DW3 linkdata tm3, XL LINKDAT2 tm3), model table order of the files
MODELS = [(0x29, 137, 191, 104), (0x2A, 138, 192, 105), (0x2B, 139, 193, 106), (0x2C, 140, 194, 107),
          (0x31, 141, 195, 108), (0x32, 142, 196, 109), (0x33, 143, 197, 110), (0x2D, 144, 198, 111),
          (0x2E, 145, 199, 112), (0x2F, 146, 200, 113), (0x30, 147, 201, 114), (0x34, 148, 202, 115),
          (0x35, 149, 203, 116), (0x36, 150, 204, 117), (0x37, 151, 205, 118), (0x38, 152, 206, 119)]
OUT_FILES = [139, 137, 138, 140, 142, 148, 149, 150, 151]
LADY = 139


def morton(w, h):
    """linear (swizzled) position -> (x, y), Xbox Morton order: x bit, y bit, ... from bit 0"""
    out = []
    for i in range(w * h):
        x = y = 0; bit = xb = yb = 0
        while (1 << xb) < w or (1 << yb) < h:
            if (1 << xb) < w: x |= ((i >> bit) & 1) << xb; xb += 1; bit += 1
            if (1 << yb) < h: y |= ((i >> bit) & 1) << yb; yb += 1; bit += 1
        out.append((x, y))
    return out


ORDER = [y * 256 + x for x, y in morton(256, 256)]


def tm3(d):
    """(linear 256 x 256 pixels, [palettes of 256 RGBA entries as stored (CSM1 order)]) of a soldier tm3 file"""
    assert d[:4] == b'tm3 ' and struct.unpack_from('<II', d, 4) == (256, 256), d[:16]
    uni, = struct.unpack_from('<I', d, 0x10)
    pix = d[0xA0:0xA0 + 0x10000]
    blocks = [m.start() + 0x28 for m in re.finditer(re.escape(TRXREG), d) if d[m.start() - 8] == 32 and d[m.start() - 4] == 32]
    assert len(blocks) == uni, (uni, len(blocks))
    pals = []
    for b in blocks:   # a 32 x 32 CLUT upload: 4 palettes as its 16 x 16 quarters (0 top-left, 1 top-right, 2, 3)
        for k in range(4):
            x0, y0 = (k % 2) * 16, (k // 2) * 16
            pals.append(b''.join(d[b + ((y0 + r) * 32 + x0) * 4:b + ((y0 + r) * 32 + x0 + 16) * 4] for r in range(16)))
    return pix, pals


def xftx(pix, pals):
    """the Xbox's XFTX file of one 256 x 256 P8 texture with these palettes"""
    n = len(pals)
    pix_off = (0x10 + 4 * n + 0x7F) & ~0x7F               # relative to the entry (0x80 for 8 palettes, 0x100 for 40)
    total = 0x80 + pix_off + 0x10000 + 0x400 * n
    head = b'XFTX0010' + struct.pack('<III', total, 1, 0x80)
    head += bytes(0x80 - len(head))
    entry = struct.pack('<HHB3xBBBBI', 256, 256, 0x0B, 0, 8, 1, n, pix_off)
    entry += b''.join(struct.pack('<I', pix_off + 0x10000 + 0x400 * i) for i in range(n))
    entry += bytes(pix_off - len(entry))
    sw = bytes(pix[i] for i in ORDER)
    out = bytearray()
    for p in pals:
        for j in range(256):
            r, g, b, a = p[4 * SWZ[j]:4 * SWZ[j] + 4]
            out += bytes((b, g, r, min(255, a * 2)))
    data = head + entry + sw + bytes(out)
    assert len(data) == total
    return data


def main(out_path):
    # PS2 DW3's files (merged images only) check the converter against the Xbox's own conversions; optional
    X, P, L = arch.xbox(), arch.ps2() if arch.has_ps2() else None, arch.xl()
    model_of = {xb: m for m, xb, ps, xl in MODELS}
    xl_of = {xb: xl for m, xb, ps, xl in MODELS}
    # the converter reproduces the Xbox's own files from the PS2 ones
    for m, xb, ps, xl in (MODELS if P else []):
        stock = X.get(xb)
        conv = xftx(*tm3(P.get(ps)))
        assert conv == stock, f'PS2 {ps} -> {xb}: differs from the Xbox file'
    print('converter: PS2 191-206 -> linkdataUS 137-152 byte for byte' if P else
          'converter check skipped (no PS2 DW3 files)')
    files = []
    for xb in OUT_FILES:
        pix, pals = tm3(L.get(xl_of[xb]))
        data = xftx(pix, pals)
        stock = X.get(xb)
        npal = stock[0x8B]
        if xb != LADY:   # same pixels, the Xbox's palettes first
            sp = struct.unpack_from('<I', stock, 0x8C)[0] + 0x80
            dp = struct.unpack_from('<I', data, 0x8C)[0] + 0x80
            assert data[dp:dp + 0x10000] == stock[sp:sp + 0x10000], xb
            assert data[dp + 0x10000:dp + 0x10000 + 0x400 * npal] == stock[sp + 0x10000:sp + 0x10000 + 0x400 * npal], xb
        files.append((xb, model_of[xb], len(pals) // 4, data))
        print(f'linkdataUS {xb} (model {model_of[xb]:02X}): XL {xl_of[xb]}, {npal // 4} -> {len(pals) // 4} uniforms, '
              f'{len(stock)} -> {len(data)} bytes' + (' (XL sheet)' if xb == LADY else ''))
    blob = b'XLST' + struct.pack('<I', len(files))
    blob += b''.join(struct.pack('<4I', f, m, u, len(d)) for f, m, u, d in files)
    blob += bytes(-len(blob) % 2048)
    for f, m, u, d in files: blob += d + bytes(-len(d) % 2048)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    open(out_path, 'wb').write(blob)
    print(out_path, len(blob), 'bytes')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(arch.RUNAN, 'soldier_tex.bin'))
