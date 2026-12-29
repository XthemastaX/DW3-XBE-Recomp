r"""XL's Dynasty Tactics costumes for the PC port (Lu Bu, Sun Shang Xiang): their textures in the Xbox's XFTX format.

The Xbox's character textures (linkdataUS 96-136, XFTX) are exact conversions of the PS2 game's tm3 files (PS2 DW3
linkdata 150-190): the 8-bit pixels padded with blank rows to a power-of-two height (256 x 384 -> 256 x 512) and
Morton-swizzled, each 256-entry palette CSM1-unscrambled, RGBA -> BGRA, alpha doubled (make_soldier_tex.py, which
does the 256 x 256 soldier sheets). XL's costume textures (LINKDAT2 2127 Lu Bu, 2128 Sun Shang Xiang; their low-detail
2172 / 2173) are the same tm3 format.

Writes xl\runan\costume_tex.bin: "XLCT", count, then per texture {XL file, size} (u32 each), padded to 2048, then the
XFTX files one after another, each padded to 2048 bytes.
Checks first that the converter turns PS2 150-190 into the Xbox's 96-136 byte for byte (two Xbox sheets have a few
pixels retouched: their headers and palettes must still match).
    py -3 make_costume_tex.py [out .bin]"""
import os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch
from make_soldier_tex import morton, SWZ, TRXREG

RETOUCHED = {104, 115}   # Xbox sheets with a few pixels retouched (Taishi Ci, Ma Chao)
COSTUMES = [2127, 2128, 2172, 2173]   # Lu Bu, Sun Shang Xiang (XL model rows 0x39 / 0x3A), then their low-detail ones
_orders = {}


def order(w, h):
    if (w, h) not in _orders:
        _orders[(w, h)] = [y * w + x for x, y in morton(w, h)]
    return _orders[(w, h)]


def pow2(n):
    p = 1
    while p < n: p *= 2
    return p


def tm3(d):
    """(width, height, linear pixels, [palettes of 256 RGBA entries as stored (CSM1 order)]) of a tm3 file"""
    assert d[:4] == b'tm3 ', d[:16]
    w, h = struct.unpack_from('<II', d, 4)
    uni, = struct.unpack_from('<I', d, 0x10)
    pix = d[0xA0:0xA0 + w * h]
    blocks = [m.start() + 0x28 for m in re.finditer(re.escape(TRXREG), d) if d[m.start() - 8] == 32 and d[m.start() - 4] == 32]
    assert len(blocks) == uni, (uni, len(blocks))
    pals = []
    for b in blocks:   # a 32 x 32 CLUT upload: 4 palettes as its 16 x 16 quarters
        for k in range(4):
            x0, y0 = (k % 2) * 16, (k // 2) * 16
            pals.append(b''.join(d[b + ((y0 + r) * 32 + x0) * 4:b + ((y0 + r) * 32 + x0 + 16) * 4] for r in range(16)))
    return w, h, pix, pals


def xftx(w, h, pix, pals):
    """the Xbox's XFTX file of one P8 texture (height padded to a power of two) with these palettes"""
    H = pow2(h)
    pix = bytes(pix) + bytes(w * (H - h))
    n = len(pals)
    pix_off = (0x10 + 4 * n + 0x7F) & ~0x7F
    total = 0x80 + pix_off + w * H + 0x400 * n
    head = b'XFTX0010' + struct.pack('<III', total, 1, 0x80)
    head += bytes(0x80 - len(head))
    lw, lh = (w.bit_length() - 1), (H.bit_length() - 1)
    entry = struct.pack('<HHB3xBBBBI', w, H, 0x0B, 0, 8, 1, n, pix_off)
    entry += b''.join(struct.pack('<I', pix_off + w * H + 0x400 * i) for i in range(n))
    entry += bytes(pix_off - len(entry))
    sw = bytes(pix[i] for i in order(w, H))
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
    bad = []
    for k in range(41 if P else 0):
        stock, conv = X.get(96 + k), xftx(*tm3(P.get(150 + k)))
        if conv == stock: continue
        # the Xbox retouched a few pixels of two sheets (Taishi Ci 48, Ma Chao 155); header and palettes still exact
        pix_end = 0x100 + 256 * 512
        if 96 + k in RETOUCHED and len(conv) == len(stock) and conv[:0x100] == stock[:0x100] and \
                conv[pix_end:] == stock[pix_end:]:
            continue
        bad.append(96 + k)
    if bad:
        a, b = X.get(bad[0]), xftx(*tm3(P.get(150 + bad[0] - 96)))
        diff = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), None)
        sys.exit(f'converter differs from the Xbox for {len(bad)} files, first {bad[0]}: sizes {len(a)} / {len(b)}, '
                 f'first difference at {diff}')
    print('converter: PS2 150-190 -> linkdataUS 96-136 byte for byte' if P else
          'converter check skipped (no PS2 DW3 files)')
    files = []
    for f in COSTUMES:
        w, h, pix, pals = tm3(L.get(f))
        data = xftx(w, h, pix, pals)
        files.append((f, data))
        print(f'XL {f}: {w} x {h}, {len(pals)} palettes -> {len(data)} bytes')
    blob = b'XLCT' + struct.pack('<I', len(files))
    blob += b''.join(struct.pack('<2I', f, len(d)) for f, d in files)
    blob += bytes(-len(blob) % 2048)
    for f, d in files: blob += d + bytes(-len(d) % 2048)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    open(out_path, 'wb').write(blob)
    print(out_path, len(blob), 'bytes')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(arch.RUNAN, 'costume_tex.bin'))
