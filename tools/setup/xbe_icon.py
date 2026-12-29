r"""The game's own Xbox save icon (default.xbe's $$XSIMAGE: DW3's Zhao Yun badge) as DW3.ico, the PC port's window and
taskbar icon (app::WindowIcon reads <exe>.ico; the exe itself carries only a plain placeholder). Made from the player's
disc by the setup, so the release ships no game art.

$$XSIMAGE is an XPR0 resource: "XPR0", u32 total size, u32 header size (the pixels start there), then the texture's
header: u32 common, u32 data offset, u32 lock, u32 format (bits 8-15 the D3D format, 0x0C DXT1; bits 20-23 / 24-27
log2 width / height). DXT1 blocks are stored linearly.

    py -3 xbe_icon.py <default.xbe> <out .ico> [--png <preview.png>]"""
import struct
import sys

import numpy as np


def section(x, want):
    base, = struct.unpack_from('<I', x, 0x104)
    n, sv = struct.unpack_from('<II', x, 0x11C)
    for i in range(n):
        fl, va, vs, raw, rs, na = struct.unpack_from('<6I', x, sv - base + i * 56)
        if x[na - base:x.index(b'\0', na - base)] == want:
            return x[raw:raw + rs]
    return None


def dxt1(data, w, h):
    out = np.zeros((h, w, 4), np.uint8)
    o = 0
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            c0, c1, bits = struct.unpack_from('<HHI', data, o); o += 8
            def rgb(c):
                return np.array([(c >> 11 & 31) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31, 255])
            a, b = rgb(c0), rgb(c1)
            if c0 > c1:
                pal = [a, b, (2 * a + b) // 3, (a + 2 * b) // 3]
            else:
                pal = [a, b, (a + b) // 2, np.array([0, 0, 0, 0])]
            for i in range(16):
                out[by + i // 4, bx + i % 4] = pal[(bits >> (2 * i)) & 3]
    return out


def icon_image(xbe_bytes):
    d = section(xbe_bytes, b'$$XSIMAGE')
    if not d or d[:4] != b'XPR0':
        raise ValueError('no $$XSIMAGE save icon in this xbe')
    total, header = struct.unpack_from('<II', d, 4)
    fmt, = struct.unpack_from('<I', d, 12 + 12)
    kind, w, h = fmt >> 8 & 0xFF, 1 << (fmt >> 20 & 15), 1 << (fmt >> 24 & 15)
    if kind != 0x0C:
        raise ValueError(f'save icon format {kind:#x}, not DXT1')
    from PIL import Image
    return Image.fromarray(dxt1(d[header:], w, h), 'RGBA')


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    im = icon_image(open(argv[0], 'rb').read())
    # Windows picks the closest size; the 64x64 badge scaled up smoothly for the large ones
    from PIL import Image, ImageDraw
    big = im.resize((256, 256), Image.LANCZOS)
    # the badge is round; DXT1 has no alpha here, so its corners are the background's green: clipped to the circle
    m = Image.new('L', (1024, 1024), 0)
    ImageDraw.Draw(m).ellipse([20, 20, 1003, 1003], fill=255)
    big.putalpha(m.resize((256, 256), Image.LANCZOS))
    big.save(argv[1], sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    if '--png' in argv:
        big.save(argv[argv.index('--png') + 1])
    print(f'{argv[1]}: the save icon ({im.width}x{im.height})')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
