r"""Loudness matching for Battle music's imports (import_dw4_music.py, import_ps2_music.py): a track quieter than DW3's
own music is raised to DW3's level, with a limiter so it never clips. Louder tracks stay as they are.
- Loudness: the RMS of a track's 128-sample stretches above -50 dBFS (silence left out), in dBFS. DW3's battle music
  (assets\media\sounds\BG00-BG23.wav, the player's own files) is about -12 dB with peaks at 0; DW4's Xbox music about
  -16 dB, the DW4 prototype's -21 to -9.5 dB.
- The target: TARGET, the median of DW3's battle tracks (all DW3 discs share its music).
- The limiter: a gain per 64-sample block that keeps the block's peak under CEILING, the smallest of it over LOOK + 1 blocks
  either side, then averaged over LOOK blocks either side, so it falls before a peak and eases back after it (about 6 ms either
  side), and is never above what a block needs.
Xbox ADPCM (format 0x69) stereo music: 72-byte blocks, both channels' headers (first sample, step index) then 8 groups of
4 bytes per channel; a block holds 64 samples a channel (the header's, then 63 nibbles; the 64th codes the next block's
first). Blocks decode on their own, so all of a track's blocks decode at once here."""
import math
import os
import struct

import numpy as np

STEPS = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
                  88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
                  658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
                  3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289,
                  16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767], np.int64)
IDX = np.array([-1, -1, -1, -1, 2, 4, 6, 8], np.int64)
TARGET = -12.2           # dBFS: DW3's battle music (the median of the USA XL disc's BG00-BG23: -12.19)
CEILING = 10 ** (-0.3 / 20) * 32767
LOOK = 4
MIN_GAIN = 0.5           # dB: smaller differences are left alone


def wav_data(blob):
    """(fmt, data) of a RIFF WAVE file's bytes"""
    o, fmt = 12, None
    while o + 8 <= len(blob):
        cid, size = blob[o:o + 4], struct.unpack_from('<I', blob, o + 4)[0]
        if cid == b'fmt ':
            fmt = blob[o + 8:o + 8 + size]
        elif cid == b'data':
            return fmt, blob[o + 8:o + 8 + size]
        o += 8 + size + (size & 1)
    raise ValueError('no data chunk')


def decode_stereo(data):
    """Xbox ADPCM stereo music -> (left, right) int16, 64 samples a block"""
    nb = len(data) // 72
    b = np.frombuffer(data[:nb * 72], np.uint8).reshape(nb, 72)
    out = []
    for c in (0, 1):
        pred = b[:, 4 * c].astype(np.int64) | (b[:, 4 * c + 1].astype(np.int64) << 8)
        pred = np.where(pred >= 32768, pred - 65536, pred)
        idx = np.clip(b[:, 4 * c + 2].astype(np.int64), 0, 88)
        cols = np.concatenate([b[:, 8 + 8 * g + 4 * c:12 + 8 * g + 4 * c] for g in range(8)], 1)   # 32 bytes
        nib = np.empty((nb, 64), np.int64)
        nib[:, 0::2], nib[:, 1::2] = cols & 15, cols >> 4
        x = np.empty((nb, 64), np.int64)
        x[:, 0] = pred
        for k in range(63):
            n = nib[:, k]
            s = STEPS[idx]
            d = (s >> 3) + np.where(n & 4, s, 0) + np.where(n & 2, s >> 1, 0) + np.where(n & 1, s >> 2, 0)
            pred = np.clip(np.where(n & 8, pred - d, pred + d), -32768, 32767)
            idx = np.clip(idx + IDX[n & 7], 0, 88)
            x[:, k + 1] = pred
        out.append(x.reshape(-1).astype(np.int16))
    return out[0], out[1]


def loudness(left, right):
    x = np.concatenate([left, right]).astype(np.float64)
    n = len(x) // 128 * 128
    if not n:
        return -99.0
    r = np.sqrt((x[:n].reshape(-1, 128) ** 2).mean(1)) / 32768
    r = r[r > 10 ** (-50 / 20)]
    return 20 * math.log10(math.sqrt((r ** 2).mean())) if len(r) else -99.0


def limit(x):
    """x: float samples (n, 2) -> the limiter's gain per sample (n,)"""
    n = len(x)
    nb = (n + 63) // 64
    peak = np.zeros(nb * 64)
    peak[:n] = np.abs(x).max(1)
    peak = peak.reshape(nb, 64).max(1)
    need = np.minimum(1.0, CEILING / np.maximum(peak, 1e-9))
    w = 2 * LOOK + 1
    pad = np.pad(need, LOOK + 1, constant_values=1.0)
    m = np.lib.stride_tricks.sliding_window_view(pad, w + 2).min(1)        # the smallest within LOOK + 1 blocks
    g = np.convolve(np.pad(m, LOOK, mode='edge'), np.ones(w) / w, 'valid')  # eased: never above a block's need
    at = (np.arange(nb) + 0.5) * 64
    return np.interp(np.arange(n), at, g)


def match(left, right, goal=TARGET):
    """(left, right, gain dB): raised to goal (limited at CEILING) if quieter by MIN_GAIN or more, else as they were"""
    gain = goal - loudness(left, right)
    if gain < MIN_GAIN:
        return left, right, 0.0
    x = np.stack([left, right], 1).astype(np.float64) * 10 ** (gain / 20)
    x *= limit(x)[:, None]
    y = np.clip(np.round(x), -32768, 32767).astype(np.int16)
    return y[:, 0], y[:, 1], gain

