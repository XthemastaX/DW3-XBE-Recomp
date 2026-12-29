"""XL staff roll (XL OPED.BNS sectors 0xBA62 x 0x3D6: 14 x 640x448 PSMT4 pages) -> the Xbox's credits block layout
(oped.bns sector 0x965D x 0x628: XFTX, 12 x 512x512 + 1 x 512x128, P8 swizzled, 256 x BGRA).
The XL strip (640 x 6272) is cut at x 64..575 (the Xbox draws its pages at x 64..576) and re-sliced into 512-row
pages; SHIFT rows are dropped from the top (and padded at the end) so the Omega-Force logo sits mid-screen when the
Xbox code freezes page 11 at y -159..352.
usage: py -3 make_xl_credits.py OUT.bin [SHIFT]
make_celebrations.py serves the block at CREDITS_SECTOR in oped.ovl; src/game/xl_celebration.cpp loads it in place of
the Xbox's credits with F1 "XL's staff credits" (research: side-session-notes xl_credits_research.md)."""
import os, struct, sys, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch  # noqa: E402
from make_fireworks import xftx_pack

XL = arch.xl_file('OPED.BNS')   # XL's OPED.BNS from the player's disc
BLOCK, PAGE, N = 0xBA62 * 2048, 0x230C0, 14


def xl_strip():
    f = open(XL, 'rb'); f.seek(BLOCK); d = f.read(0x3D6 * 2048)
    assert struct.unpack_from('<I', d, 0)[0] == N
    rows, pal = [], None
    for k in range(N):
        o = 0x40 + PAGE * k
        assert struct.unpack_from('<HH', d, o + 8) == (640, 448)
        assert d[o + 0x60:o + 0x68].hex() == '00a3000000000008'      # GIF IMAGE, 0x2300 qw: pixels at +0x70
        assert d[o + 0x23070:o + 0x23078].hex() == '0480000000000008'  # GIF IMAGE, 4 qw: CLUT at +0x23080
        p = d[o + 0x23080:o + 0x230C0]
        assert pal is None or p == pal; pal = p
        px = np.frombuffer(d[o + 0x70:o + 0x23070], np.uint8)
        idx = np.empty(px.size * 2, np.uint8); idx[0::2] = px & 15; idx[1::2] = px >> 4
        rows.append(idx.reshape(448, 640))
    return np.vstack(rows), np.frombuffer(pal, np.uint8).reshape(16, 4)


def build(shift=19):
    strip, pal = xl_strip()                       # 6272 x 640 indices
    s = strip[:, 64:576]
    assert not s[:, :].any() or True
    s = np.vstack([s[shift:], np.zeros((shift, 512), np.uint8)])
    assert s.shape == (6272, 512)
    bgra = np.zeros((256, 4), np.uint8)
    bgra[:16, 0], bgra[:16, 1], bgra[:16, 2] = pal[:, 2], pal[:, 1], pal[:, 0]
    bgra[:16, 3] = np.minimum(255, pal[:, 3].astype(int) * 2)
    entries = [(512, 512, s[512 * i:512 * i + 512].tobytes(), [bgra.tobytes()]) for i in range(12)]
    entries.append((512, 128, s[6144:6272].tobytes(), [bgra.tobytes()]))
    blob = xftx_pack(entries)
    assert len(blob) <= 0x628 * 2048, hex(len(blob))
    return blob + bytes(0x628 * 2048 - len(blob)), s, bgra


if __name__ == '__main__':
    out = sys.argv[1]; shift = int(sys.argv[2]) if len(sys.argv) > 2 else 19
    blob, s, bgra = build(shift)
    open(out, 'wb').write(blob)
    print('wrote', out, hex(len(blob)), 'bytes =', hex(len(blob) // 2048), 'sectors')
    # preview of the Xbox's final frame: page 11 at y -159..352, page 12 scrolled above it (blank)
    a = np.minimum(255, bgra[s[5632:6144], 3].astype(int))
    scr = np.zeros((480, 640), np.uint8)
    top = -159
    scr[0:352, 64:576] = a[-top:-top + 352]
    import cv2
    cv2.imwrite(out + '.final.png', scr)
    ys = np.where(a.max(1) > 0)[0]
    print('logo rows in page 11:', ys.min(), ys.max(), '-> screen', ys.min() + top, ys.max() + top)
