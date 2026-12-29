"""Xbox XMV (version 2): WMV2 video + IMA ADPCM (format 0x69, 36 byte blocks per channel) audio tracks, in packets."""
import struct
import numpy as np

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
         118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
         1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
         6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
         32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]

def parse(d):
    nxt, this, mx = struct.unpack_from('<3I', d, 0)
    ver, w, h, dur = struct.unpack_from('<4I', d, 16)
    na, = struct.unpack_from('<H', d, 32)
    tracks = [struct.unpack_from('<HHIHH', d, 36 + 12 * i) for i in range(na)]
    pos = 36 + 12 * na; size = this - pos; pkts = []
    while True:
        nextsize, vh, vh2 = struct.unpack_from('<3I', d, pos)
        ah = [struct.unpack_from('<I', d, pos + 12 + 4 * i)[0] for i in range(na)]
        vsize = (vh & 0x7FFFFF) - 4 * na
        p = pos + 12 + 4 * na
        vdata = d[p:p + vsize]; p += vsize
        adata = []
        for a in ah:
            n = a & 0x7FFFFF; adata.append(d[p:p + n]); p += n
        pkts.append(dict(pos=pos, size=size, vh=vh, vh2=vh2, ah=ah, frames=(vh >> 23) & 0xFF, ext=bool(vh >> 31),
                         vdata=vdata, adata=adata))
        if nextsize == 0: break
        pos += size; size = nextsize
    return dict(header=(nxt, this, mx), ver=ver, w=w, h=h, dur=dur, tracks=tracks, packets=pkts)

def video_frames(pkt):
    """(timestamp field, frame bytes un-swapped) for each frame of a packet; extradata first if any"""
    v = pkt['vdata']; o = 0; ext = None; out = []
    if pkt['ext']: ext = v[:4]; o = 4
    for _ in range(pkt['frames']):
        fh, = struct.unpack_from('<I', v, o); n = (fh & 0x1FFFF) * 4 + 4; ts = fh >> 17
        raw = v[o + 4:o + 4 + n]
        out.append((ts, b''.join(raw[k:k + 4][::-1] for k in range(0, len(raw), 4))))
        o += 4 + n
    return ext, out, o

def ima_decode(blocks, ch):
    out = [[] for _ in range(ch)]
    for b in range(0, len(blocks) - 36 * ch + 1, 36 * ch):
        blk = blocks[b:b + 36 * ch]; st = []
        for c in range(ch):
            s, i = struct.unpack_from('<hB', blk, 4 * c); st.append([s, i]); out[c].append(s)
        for k in range(8):
            for c in range(ch):
                word = blk[4 * ch + (k * ch + c) * 4: 4 * ch + (k * ch + c) * 4 + 4]
                for byte in word:
                    for n in (byte & 15, byte >> 4):
                        s, i = st[c]; step = STEPS[i]
                        diff = step >> 3
                        if n & 4: diff += step
                        if n & 2: diff += step >> 1
                        if n & 1: diff += step >> 2
                        s = s - diff if n & 8 else s + diff
                        s = max(-32768, min(32767, s)); i = max(0, min(88, i + IDX[n & 7]))
                        st[c] = [s, i]; out[c].append(s)
    return np.array(out, np.int16).T

def ima_encode(pcm):
    """pcm: (n, ch) int16 -> IMA ADPCM blocks (65 samples per block per channel)"""
    n, ch = pcm.shape; nb = (n + 64) // 65
    pad = np.zeros((nb * 65, ch), np.int16); pad[:n] = pcm
    out = bytearray(); idx = [0] * ch
    for b in range(nb):
        seg = pad[b * 65:(b + 1) * 65]
        head = bytearray(); data = [bytearray() for _ in range(ch)]
        for c in range(ch):
            s = int(seg[0, c]); i = idx[c]; head += struct.pack('<hBB', s, i, 0)
            nib = []
            for x in seg[1:, c]:
                step = STEPS[i]; d = int(x) - s; code = 0
                if d < 0: code = 8; d = -d
                diff = step >> 3
                if d >= step: code |= 4; d -= step; diff += step
                if d >= step >> 1: code |= 2; d -= step >> 1; diff += step >> 1
                if d >= step >> 2: code |= 1; diff += step >> 2
                s = s - diff if code & 8 else s + diff
                s = max(-32768, min(32767, s)); i = max(0, min(88, i + IDX[code & 7])); nib.append(code)
            idx[c] = i
            data[c] = bytes(nib[k] | (nib[k + 1] << 4) for k in range(0, 64, 2))
        out += head
        for k in range(8):
            for c in range(ch): out += data[c][k * 4:k * 4 + 4]
    return bytes(out)
