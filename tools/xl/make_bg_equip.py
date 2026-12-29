r"""XL's BG equipment page pictures for the PC port (src/game/xl_bg_page.cpp, the CHANGE EQUIPMENT page).

XL's BG equipment page (SLUS_206.17 0x240C50, draw 0x2422D0) draws the BG weapons from LINKDAT2 2042 (an archive of
16 8-bit TIM2s, 192 x 128: weapon ids 0-14, 15 "?") and the BG items from LINKDAT2 2043 (12 8-bit TIM2s, 160 x 144:
kinds 0-9, 10 "?", 11 an empty dark frame). XL uploads each picture just before its sprite; the Xbox's texture memory
has no room for 28 such pictures at once, so:

- xl\runan\bg_equip.tm2: one 256 x 256 8-bit TIM2 (one shared 256-colour palette) with every picture made small, for
  the grid and the two header pictures: weapons 64 x 42 at ((i % 4) * 64, (i / 4) * 42), items 42 x 38 at
  ((i % 6) * 42, 168 + (i / 6) * 38).
- xl\runan\bg_equip_pics.bin: XL's 28 pictures themselves (weapons 0-15, then items 0-11), each a TIM2 file as XL has
  it, for the detail panel's 1:1 picture (converted one at a time): u32 count, count x (u32 offset, u32 size), files
  16-aligned.
    py -3 make_bg_equip.py [out dir [preview .png]]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch, tim2
import numpy as np
from PIL import Image

W, H = 256, 256
WPIC, IPIC = (64, 42), (42, 38)
SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]   # CSM1 order of a 256-entry CLUT


def entries(d):
    """the TIM2 files of an XL picture archive (u32 count, count u32 sizes in 16-byte units, data 16-aligned)"""
    n, = struct.unpack_from('<I', d, 0)
    sizes = struct.unpack_from('<%dI' % n, d, 4)
    at = (4 + 4 * n + 15) & ~15
    out = []
    for s in sizes:
        out.append(bytes(d[at:at + 16 * s]))
        at += 16 * s
    return out


def main(outdir, preview=None):
    L = arch.xl()
    weapons, items = entries(L.get(2042)), entries(L.get(2043))
    assert len(weapons) == 16 and len(items) == 12, (len(weapons), len(items))
    sheet = Image.new('RGB', (W, H), (0, 0, 0))
    for i, f in enumerate(weapons):
        im = Image.fromarray(tim2.decode(f)[:, :, :3]).resize(WPIC, Image.LANCZOS)
        sheet.paste(im, ((i % 4) * WPIC[0], (i // 4) * WPIC[1]))
    for i, f in enumerate(items):
        im = Image.fromarray(tim2.decode(f)[:, :, :3]).resize(IPIC, Image.LANCZOS)
        sheet.paste(im, ((i % 6) * IPIC[0], 168 + (i // 6) * IPIC[1]))
    q = sheet.quantize(256, method=Image.MEDIANCUT, dither=Image.NONE)
    ind = bytes(q.tobytes())
    pal = q.getpalette()[:768] + [0] * max(0, 768 - len(q.getpalette()))
    entries_rgba = [bytes([pal[3 * i], pal[3 * i + 1], pal[3 * i + 2], 0x80]) for i in range(256)]
    clut = b''.join(entries_rgba[SWZ[j]] for j in range(256))   # stored swizzled (CSM1)
    # the header: challenge_titles' (an 8-bit TIM2 the converter takes) with this size, TW = TH = 8
    t = open(os.path.join(arch.RUNAN, 'challenge_titles.tm2'), 'rb').read()
    hdr = bytearray(t[16:16 + 48])
    struct.pack_into('<IIIHH', hdr, 0, 48 + len(ind) + len(clut), len(clut), len(ind), 48, 256)
    struct.pack_into('<HH', hdr, 0x14, W, H)
    tex0, = struct.unpack_from('<Q', hdr, 0x18)
    tex0 = (tex0 & ~((0x3F << 14) | (0xF << 26) | (0xF << 30))) | (4 << 14) | (8 << 26) | (8 << 30)
    struct.pack_into('<Q', hdr, 0x18, tex0)
    atlas = t[:16] + bytes(hdr) + ind + clut
    os.makedirs(outdir, exist_ok=True)
    open(os.path.join(outdir, 'bg_equip.tm2'), 'wb').write(atlas)
    files = []
    for f in weapons + items:   # XL's headers leave TBW 0: set it from the width, as bg_labels.tm2 has it
        f = bytearray(f)
        w, = struct.unpack_from('<H', f, 16 + 0x14)
        tex0, = struct.unpack_from('<Q', f, 16 + 0x18)
        struct.pack_into('<Q', f, 16 + 0x18, (tex0 & ~(0x3F << 14)) | (((w + 63) // 64) << 14))
        files.append(bytes(f))
    head = 4 + 8 * len(files)
    at = (head + 15) & ~15
    table, body = [], b''
    for f in files:
        table.append((at + len(body), len(f)))
        body += f + b'\0' * (-len(f) & 15)
    blob = struct.pack('<I', len(files)) + b''.join(struct.pack('<II', o, s) for o, s in table)
    blob += b'\0' * (at - len(blob)) + body
    open(os.path.join(outdir, 'bg_equip_pics.bin'), 'wb').write(blob)
    print('bg_equip.tm2', len(atlas), 'bg_equip_pics.bin', len(blob))
    if preview:
        Image.fromarray(tim2.decode(atlas)).resize((W * 2, H * 2), Image.NEAREST).save(preview)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN,
         sys.argv[2] if len(sys.argv) > 2 else None)
