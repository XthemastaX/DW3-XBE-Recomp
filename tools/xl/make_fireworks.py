r"""XL's fireworks sprite frames (cuts 9-10 of the -CIRCUIT- celebrations, shots 78 / 86) -> Xbox texture packs (XFTX).

Source: XL OPED.BNS 0x42F4..0x4DFF (notes/xl_celeb_cut9_10.md, "Fireworks system"). One block per type:
  u32 nframes, u32 offs[n] (x16 bytes from the block start); each frame is one PS2 picture:
    +0x00 u16 0, u16 npal, u16 psm (0x14 = PSMT4), u16 0, u16 w, u16 h, u16 w*h/32, u16 4*npal, ... (GS set-up),
    +0x60 GIF tag IMAGE (NLOOP = w*h/32 qwords), +0x70 w*h/2 bytes of 4-bit pixels, linear, low nibble first,
    then npal x {GIF tag (16 bytes), 16 x RGBA (PS2 alpha, 0x80 = 1)}.
  Every frame of a type has the same palettes. Type 2 has 3 palettes: the subtype (type table +0x24) picks one:
  type 2 = palette 0 (blue), 3 = 1 (green), 4 = 2 (red). Types 0 / 1 have alpha 0 in their palettes: XL draws the
  sprites with blend mode 3 (0x247668 sprite +0x9C = 3; 0x63DC70: GS ALPHA = 0x80_00000068 = Cs * 0x80/0x80 + Cd),
  i.e. purely additive, alpha ignored.

Xbox texture pack (what 0xF7AD0 -> texmgr vtbl+0xC 0x1340E0 -> 0x10EF90 registers): an XFTX file
  "XFTX0010", u32 total size, u32 count, u32 entry offset[count] (from the file start), zero to 0x80;
  entry: u16 w, u16 h, u32 D3D format (0x0B = P8 swizzled), u8 0, u8 bpp, u8 levels, u8 npal, u32 pixel offset,
  u32 palette offset[npal] (both from the entry), zero to the pixel offset (0x80-aligned); pixels; palettes
  (256 x BGRA each). Each entry becomes one texture (0x10EDB0: XGSetTextureHeader + one D3DPalette per palette);
  the count word [texmgr+0x10] (= [arg+0x454]) is the index the first entry gets. The texture manager holds at most
  256 textures and 256 packs (init 0x1097DC -> 0x134080 -> 0x10EBA0(.., 0x100, 0x100)).
  Validated: XL pack 0x4215 x 0x43 converts byte for byte to Xbox 0x3BB7 x 0x43 (`validate`).

Frames packing (lossless, half the memory of one P8 texel per PS2 texel): the Xbox has no 4-bit palettised format,
so two frames share one P8 cell: byte = frame A's index | frame B's index << 4, and each tint gets two 256-entry
palettes, "lo" (entry i = colour[i & 15]) and "hi" (entry i = colour[i >> 4]). Palette index = 2 * tint + half.
A texture holding frames [f0, f0 + k) has cells = ceil(k / 2): frame f0 + i is in cell i % cells, half i // cells.
Cells are 128 x 128 (type 6: 128 x 256), row-major in the texture. The frames' edges are black or nearly so.
Palettes are written with alpha 0xFF (draw additively: SRC*1 + DEST, as XL does).

Output: <work folder>\oped_items\fireworks_pack.bin: one XFTX pack per type (order 0, 1, 2, 6, 7, 8, 9), each
padded to 2048 bytes, so each can be loaded / registered on its own; fireworks_pack.json: the layout (per type:
sector offset and count within the file, its textures, every frame's texture / palette / UV rectangle).

    py -3 make_fireworks.py validate      (XL 0x4215 -> Xbox 0x3BB7 byte check)
    py -3 make_fireworks.py build [out.bin] [--png DIR]   (--png: contact sheets decoded back from the written pack)
"""
import os, sys, json, struct, argparse
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch  # noqa: E402

XL_BNS = arch.xl_file('OPED.BNS')
XB_BNS = os.path.join(arch.XBOX, 'media', 'oped.bns')
OUT = os.path.join(arch.WORK, 'oped_items', 'fireworks_pack.bin')

# type: (sector, sectors) in XL OPED.BNS (SLUS type table 0x2CEB20 +0x28 / data sizes 0x2CED00)
TYPES = {0: (0x42F4, 246), 1: (0x43EA, 246), 2: (0x44E0, 251), 6: (0x46D1, 486), 7: (0x48B7, 246),
         8: (0x49AD, 492), 9: (0x4B99, 615)}
# type -> (data type, tint) for the types the cuts use; 5 is never used
TYPE_USE = {0: (0, 0), 1: (1, 0), 2: (2, 0), 3: (2, 1), 4: (2, 2), 6: (6, 0), 7: (7, 0), 8: (8, 0), 9: (9, 0)}
MAX_W = MAX_H = 1024
SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order <-> logical (own inverse)


def read_sectors(path, s, n):
    with open(path, 'rb') as f:
        f.seek(s * 2048); return f.read(n * 2048)


# ------------------------------------------------------------------------------------------------ PS2 side
def xl_frames(d):
    """-> list of (w, h, index array h x w (0..15), [16 x RGBA arrays])"""
    n, = struct.unpack_from('<I', d, 0)
    out = []
    for o16 in struct.unpack_from('<%dI' % n, d, 4):
        o = o16 * 16
        npal, psm = struct.unpack_from('<HH', d, o + 2); w, h = struct.unpack_from('<HH', d, o + 8)
        assert psm == 0x14, psm
        assert struct.unpack_from('<H', d, o + 0x60)[0] == 0x8000 | (w * h // 32)
        raw = np.frombuffer(d, np.uint8, w * h // 2, o + 0x70)
        pix = np.empty(w * h, np.uint8); pix[0::2] = raw & 15; pix[1::2] = raw >> 4
        q = o + 0x70 + w * h // 2; pals = []
        for k in range(npal):
            assert d[q:q + 2] == b'\x04\x80', d[q:q + 16].hex()
            pals.append(np.frombuffer(d, np.uint8, 64, q + 16).reshape(16, 4)); q += 0x50
        out.append((w, h, pix.reshape(h, w), pals))
    return out


# ------------------------------------------------------------------------------------------------ Xbox side
_sw = {}


def swizzle_index(w, h):
    """index array: swizzled position -> linear position (Xbox Morton: x bit, y bit, ... from bit 0; the larger
    dimension's extra bits on top), same as make_soldier_tex.morton"""
    if (w, h) not in _sw:
        i = np.arange(w * h, dtype=np.int64); x = np.zeros_like(i); y = np.zeros_like(i)
        bit = xb = yb = 0
        while (1 << xb) < w or (1 << yb) < h:
            if (1 << xb) < w: x |= ((i >> bit) & 1) << xb; xb += 1; bit += 1
            if (1 << yb) < h: y |= ((i >> bit) & 1) << yb; yb += 1; bit += 1
        _sw[(w, h)] = y * w + x
    return _sw[(w, h)]


def xftx_pack(entries):
    """entries: list of (w, h, linear P8 index bytes/array, [palette bytes, 256 x BGRA each]) -> XFTX file"""
    n = len(entries)
    head_len = 0x10 + 4 * n
    assert head_len <= 0x80
    blobs = []
    for w, h, pix, pals in entries:
        pix = np.frombuffer(bytes(pix), np.uint8)
        assert pix.size == w * h
        pix_off = (0x10 + 4 * len(pals) + 0x7F) & ~0x7F
        e = struct.pack('<HHIBBBBI', w, h, 0x0B, 0, 8, 1, len(pals), pix_off)
        e += b''.join(struct.pack('<I', pix_off + w * h + 0x400 * k) for k in range(len(pals)))
        e += bytes(pix_off - len(e))
        e += pix[swizzle_index(w, h)].tobytes() + b''.join(pals)
        e += bytes(-len(e) % 0x80)
        blobs.append(e)
    offs = []; o = 0x80
    for b in blobs: offs.append(o); o += len(b)
    total = o
    head = b'XFTX0010' + struct.pack('<II', total, n) + struct.pack('<%dI' % n, *offs)
    head += bytes(0x80 - len(head))
    out = head + b''.join(blobs)
    assert len(out) == total
    return out


def ps2_pal256_to_bgra(p, alpha='double'):
    """256-entry PS2 palette as stored (CSM1 order, RGBA bytes) -> 1024 bytes BGRA in logical order"""
    a = np.frombuffer(p, np.uint8).reshape(256, 4)[SWZ]
    al = np.minimum(255, a[:, 3].astype(int) * 2) if alpha == 'double' else np.full(256, 255)
    return np.stack([a[:, 2], a[:, 1], a[:, 0], al], 1).astype(np.uint8).tobytes()


def validate():
    """XL pack 0x4215 x 0x43 (PS2: u32 pictures, u32 offs (x16); picture header {0, npal, psm 0x13, 0, w, h, ...},
    GIF IMAGE tag at +0x70, pixels at +0x80, then npal x {GIF tag, 256 x RGBA}) -> must equal Xbox 0x3BB7 x 0x43"""
    L = read_sectors(XL_BNS, 0x4215, 0x43); X = read_sectors(XB_BNS, 0x3BB7, 0x43)
    npic, o16 = struct.unpack_from('<II', L, 0)
    p = o16 * 16
    npal, psm = struct.unpack_from('<HH', L, p + 2); w, h = struct.unpack_from('<HH', L, p + 8)
    assert (npic, psm) == (1, 0x13)
    po = p + 0x80; q = po + w * h
    pals = []
    for k in range(npal):
        assert L[q:q + 2] == b'\x40\x80', L[q:q + 16].hex()
        pals.append(ps2_pal256_to_bgra(L[q + 16:q + 16 + 0x400])); q += 0x410
    # the Xbox's single-entry pack has no padding after the palettes; ours pads entries to 0x80 (a no-op here)
    c = xftx_pack([(w, h, L[po:po + w * h], pals)])
    tot, = struct.unpack_from('<I', X, 8)
    ok = c == X[:tot] and not any(X[tot:])
    print('XL 0x4215 (%dx%d P8, %d palettes) -> XFTX %d bytes; Xbox 0x3BB7 total %d: %s' %
          (w, h, npal, len(c), tot, 'byte-identical' if ok else 'DIFFERENT'))
    return ok


# ------------------------------------------------------------------------------------------------ build
def pal16_lo_hi(p16):
    """16 x RGBA (PS2) -> (lo, hi) 256-entry BGRA palettes (alpha 0xFF)"""
    bgra = np.concatenate([p16[:, [2, 1, 0]], np.full((16, 1), 255, np.uint8)], 1).astype(np.uint8)
    i = np.arange(256)
    return bgra[i & 15].tobytes(), bgra[i >> 4].tobytes()


def texture_size(cw, ch, cells):
    """smallest power-of-two W x H (W, H <= 1024, W >= H preferred) with enough cw x ch cells"""
    best = None
    for W in (128, 256, 512, 1024):
        for H in (128, 256, 512, 1024):
            if W < cw or H < ch or (W // cw) * (H // ch) < cells: continue
            key = (W * H, -W)
            if best is None or key < best[0]: best = (key, W, H)
    return best[1], best[2]


def build_type(t):
    s, n = TYPES[t]
    F = xl_frames(read_sectors(XL_BNS, s, n))
    cw, ch = F[0][0], F[0][1]
    pals16 = F[0][3]
    for w, h, _, pals in F:
        assert (w, h) == (cw, ch) and len(pals) == len(pals16) and all((a == b).all() for a, b in zip(pals, pals16))
    pals = []
    for p in pals16: pals += list(pal16_lo_hi(p))
    max_cells = (MAX_W // cw) * (MAX_H // ch)
    entries, texinfo, frames = [], [], []
    f0 = 0
    while f0 < len(F):
        k = min(len(F) - f0, 2 * max_cells)
        cells = (k + 1) // 2
        W, H = texture_size(cw, ch, cells)
        cols = W // cw
        img = np.zeros((H, W), np.uint8)
        for i in range(k):
            c, half = i % cells, i // cells
            x0, y0 = (c % cols) * cw, (c // cols) * ch
            img[y0:y0 + ch, x0:x0 + cw] |= F[f0 + i][2] << (4 * half)
            frames.append({'frame': f0 + i, 'texture': len(entries), 'half': half,
                           'rect': [x0, y0, cw, ch], 'uv': [x0 / W, y0 / H, (x0 + cw) / W, (y0 + ch) / H]})
        texinfo.append({'index': len(entries), 'w': W, 'h': H, 'frames': [f0, f0 + k], 'cells': cells, 'cols': cols,
                        'bytes': W * H + 0x400 * len(pals)})
        entries.append((W, H, img.tobytes(), pals))
        f0 += k
    return xftx_pack(entries), {'frames': len(F), 'frame_w': cw, 'frame_h': ch, 'tints': len(pals16),
                                'palettes': len(pals), 'textures': texinfo, 'frame_map': frames}


def decode_back(pack, info, t, outdir):
    """contact sheet from the written XFTX (unswizzle, palette lookup) to check the packing"""
    from PIL import Image
    n, = struct.unpack_from('<I', pack, 12)
    texs = []
    for k in range(n):
        eo, = struct.unpack_from('<I', pack, 0x10 + 4 * k)
        w, h, fmt, _, bpp, lv, npal, po = struct.unpack_from('<HHIBBBBI', pack, eo)
        pal_offs = struct.unpack_from('<%dI' % npal, pack, eo + 0x10)
        sw = np.frombuffer(pack, np.uint8, w * h, eo + po)
        lin = np.empty(w * h, np.uint8); lin[swizzle_index(w, h)] = sw
        pals = [np.frombuffer(pack, np.uint8, 1024, eo + o).reshape(256, 4) for o in pal_offs]
        texs.append((w, h, lin.reshape(h, w), pals))
    sel = list(range(0, info['frames'], max(1, info['frames'] // 10)))
    cw, ch = info['frame_w'], info['frame_h']
    rows = []
    for tint in range(info['tints']):
        row = np.zeros((ch, cw * len(sel), 3), np.uint8)
        for j, f in enumerate(sel):
            m = info['frame_map'][f]; w, h, img, pals = texs[m['texture']]
            x0, y0, _, _ = m['rect']
            row[:, j * cw:(j + 1) * cw] = pals[2 * tint + m['half']][img[y0:y0 + ch, x0:x0 + cw]][:, :, [2, 1, 0]]
        rows.append(row)
    Image.fromarray(np.vstack(rows)).save(os.path.join(outdir, 'fireworks_t%d.png' % t))


def build(out, png=None):
    os.makedirs(os.path.dirname(out), exist_ok=True)
    blob = bytearray(); index = {'file': os.path.basename(out), 'sector_size': 2048,
                                 'type_use': {str(k): {'data_type': v[0], 'tint': v[1]} for k, v in TYPE_USE.items()},
                                 'palette_rule': 'palette = 2 * tint + half', 'blend': 'additive: SRC*1 + DEST (XL GS ALPHA 0x68, FIX 0x80)',
                                 'types': {}}
    first = 0
    for t in sorted(TYPES):
        pack, info = build_type(t)
        pack += bytes(-len(pack) % 2048)
        info.update({'sector': len(blob) // 2048, 'sectors': len(pack) // 2048, 'xftx_bytes': struct.unpack_from('<I', pack, 8)[0],
                     'first_texture_if_all_registered_in_order': first})
        first += len(info['textures'])
        index['types'][str(t)] = info
        if png: decode_back(pack, info, t, png)
        blob += pack
        print('type %d: %3d frames %dx%d, %d tint(s), %d texture(s) %s, sector +%d x %d, %.2f MB' % (
            t, info['frames'], info['frame_w'], info['frame_h'], info['tints'], len(info['textures']),
            ' + '.join('%dx%d' % (x['w'], x['h']) for x in info['textures']), info['sector'], info['sectors'],
            sum(x['bytes'] for x in info['textures']) / 2 ** 20))
    open(out, 'wb').write(blob)
    js = os.path.splitext(out)[0] + '.json'
    json.dump(index, open(js, 'w'), indent=1)
    print('%s: %d bytes (%d sectors), %d textures; %s' % (out, len(blob), len(blob) // 2048, first, js))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('cmd', choices=['validate', 'build'])
    ap.add_argument('out', nargs='?', default=OUT); ap.add_argument('--png')
    a = ap.parse_args()
    if a.cmd == 'validate':
        sys.exit(0 if validate() else 1)
    if not validate(): sys.exit('pack writer does not reproduce the Xbox pack')
    build(a.out, a.png)
