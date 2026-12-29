"""Minimal TIM2 reader: first picture to an RGBA numpy array (4/8-bit CLUT with CSM1 swizzle, 16/24/32-bit)."""
import struct
import numpy as np

def decode(d, pic=0):
    assert d[:4] == b'TIM2'
    n, = struct.unpack_from('<H', d, 6); o = 16
    for _ in range(pic):
        tot, = struct.unpack_from('<I', d, o); o += tot
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o)
    io = o + hdr; co = io + img
    def col(raw, bpp):
        if bpp == 2:
            v = np.frombuffer(raw, '<u2').astype(np.uint32)
            r = (v & 31) << 3; g = ((v >> 5) & 31) << 3; b = ((v >> 10) & 31) << 3; a = np.where(v >> 15, 255, 0)
            return np.stack([r, g, b, a], -1).astype(np.uint8)
        if bpp == 3: a = np.frombuffer(raw, np.uint8).reshape(-1, 3); return np.concatenate([a, np.full((len(a), 1), 255, np.uint8)], 1)
        a = np.frombuffer(raw, np.uint8).reshape(-1, 4).copy(); a[:, 3] = np.minimum(255, a[:, 3].astype(int) * 2); return a
    if it in (1, 2, 3):
        bpp = {1: 2, 2: 3, 3: 4}[it]
        return col(d[io:io + w * h * bpp], bpp).reshape(h, w, 4)
    cbpp = {1: 2, 2: 3, 3: 4}[ct & 0x1f] if (ct & 0x1f) in (1, 2, 3) else 4
    pal = col(d[co:co + ncol * cbpp], cbpp)
    if it == 5 and not (ct & 0x80):  # CSM1 swizzle for 256 colours
        idx = np.arange(len(pal)); blk = idx & ~0x18; s = idx & 0x18
        s = np.where(s == 8, 16, np.where(s == 16, 8, s)); pal = pal[blk | s]
    if it == 4:
        raw = np.frombuffer(d[io:io + w * h // 2], np.uint8)
        ind = np.stack([raw & 15, raw >> 4], -1).reshape(-1)
    else:
        ind = np.frombuffer(d[io:io + w * h], np.uint8)
    return pal[ind].reshape(h, w, 4)
