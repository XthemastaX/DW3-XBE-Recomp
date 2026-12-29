r"""Xbox ADPCM (WAVE format 0x69, XACT format 0x56223 at 22050 Hz): IMA ADPCM in 36-byte mono blocks of 65 samples
(int16 first sample, u8 step index, u8 0, then 64 nibbles, low nibble first). Used to make tools/voices/clips:
    AV011_Musou / AV022_Musou: DW4 Empires line 11 of Cao Cao's (bank50) / Zhang Liao's (bank07) voice bank, from
    Downloads\Dynasty\dw4e_voices, scaled by (rms of the mod's clip for their DW4 line 04 / rms of line 04 in DW4E): 0.91 / 0.87."""
import struct, numpy as np
STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
IDX = [-1,-1,-1,-1,2,4,6,8]
def step(pred, idx, n):
    s = STEP[idx]; d = s >> 3
    if n & 4: d += s
    if n & 2: d += s >> 1
    if n & 1: d += s >> 2
    pred = pred - d if n & 8 else pred + d
    pred = max(-32768, min(32767, pred)); idx = max(0, min(88, idx + IDX[n & 7])); return pred, idx
def decode(data):
    out = []
    for o in range(0, len(data) - 35, 36):
        pred, idx = struct.unpack_from('<hB', data, o); blk = [pred]
        for b in data[o + 4:o + 36]:
            for n in (b & 15, b >> 4): pred, idx = step(pred, idx, n); blk.append(pred)
        out.append(blk)
    return out   # 65 values per block: header + 64 nibbles
def encode(x, idx0=0):
    """x: int16 samples. Each 36-byte block holds 65 samples: header = x[65i], nibbles = x[65i+1 .. 65i+64]."""
    x = np.clip(np.round(x), -32768, 32767).astype(int).tolist()
    nb = (len(x) + 64) // 65; x += [0] * (nb * 65 - len(x)); out = bytearray(); idx = idx0
    for i in range(nb):
        pred = x[65 * i]; out += struct.pack('<hBB', pred, idx, 0); nib = []
        for t in x[65 * i + 1:65 * i + 65]:
            best = None
            for n in range(16):
                p, j = step(pred, idx, n)
                if best is None or abs(p - t) < best[0]: best = (abs(p - t), n, p, j)
            _, n, pred, idx = best; nib.append(n)
        out += bytes(nib[k] | nib[k + 1] << 4 for k in range(0, 64, 2))
    return bytes(out)
