"""PS2 PSS movie -> Xbox XMV (version 2, as Dynasty Warriors 3 Xbox uses):
    py -3 pss2xmv.py in.pss out.xmv [quality 1-100, default 95]
Video: the PSS frames (640x448) stretched to 640x480 like the Xbox movies, encoded WMV2 by OpenCV's FFmpeg.
Audio: the PSS's PS-ADPCM stereo, as IMA ADPCM (format 0x69) in 7 tracks like the game's movies: track 0 stereo
44.1 kHz, tracks 1-6 mono 48 kHz (front left, front right, then silent centre, LFE and surrounds).
Packets of about 3 frames, each starting on a 4 KB boundary; each frame word swapped as the Xbox player reads it.
XMV keeps the WMV2 settings in its own little endian word (FFmpeg xmv.c): bit 0 mspel, 1 loop filter, 2 abt,
3 j_type, 4 top left mv, 5 per mb rl, bits 6-8 the slice count. The game's movies have 0x75 (1 slice). FFmpeg's
encoder output is used as is, its settings carried over (1 slice)."""
import os, struct, sys, tempfile
import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pss_audio, xmvlib

def xmv_ext(ext):
    """FFmpeg's WMV2 extradata (big endian bit fields) as XMV's settings word"""
    v, = struct.unpack('>I', ext[:4])
    bit = lambda n: (v >> n) & 1
    x = bit(15) | bit(14) << 1 | bit(13) << 2 | bit(12) << 3 | bit(11) << 4 | bit(10) << 5 | ((v >> 7) & 7) << 6
    return struct.pack('<I', x)

FPS = 30
W, H = 640, 480
ALIGN = 0x1000

def encode_video(pss, quality):
    tmp = os.path.join(tempfile.gettempdir(), 'pss2xmv_video.avi')
    cap = cv2.VideoCapture(pss)
    out = cv2.VideoWriter(tmp, cv2.VideoWriter_fourcc(*'WMV2'), FPS, (W, H))
    try: out.set(cv2.VIDEOWRITER_PROP_QUALITY, quality)
    except Exception: pass
    n = 0
    while True:
        ok, f = cap.read()
        if not ok: break
        out.write(cv2.resize(f, (W, H), interpolation=cv2.INTER_CUBIC)); n += 1
    cap.release(); out.release()
    data = open(tmp, 'rb').read(); os.remove(tmp)
    return parse_avi(data)

def parse_avi(d):
    """WMV2 extradata and frames from an AVI"""
    ext = None; frames = []
    def walk(o, end):
        nonlocal ext
        while o + 8 <= end:
            cid = d[o:o + 4]; n, = struct.unpack_from('<I', d, o + 4)
            if cid in (b'RIFF', b'LIST'): walk(o + 12, o + 8 + n)
            elif cid == b'strf' and ext is None:
                ext = d[o + 8 + 40:o + 8 + n]   # after the 40 byte BITMAPINFOHEADER (its size counts the extradata)
            elif cid[2:] in (b'dc', b'db'): frames.append(d[o + 8:o + 8 + n])
            o += 8 + n + (n & 1)
    walk(0, len(d))
    return ext, frames

def swap_words(b):
    b = b + bytes(-len(b) % 4)
    return b''.join(b[k:k + 4][::-1] for k in range(0, len(b), 4))

def resample(x, src, dst):
    t = np.arange(int(len(x) * dst / src)) * (src / dst)
    return np.interp(t, np.arange(len(x)), x).astype(np.int16)

def build(ext, frames, rate, pcm):
    tracks = [(0x69, 2, rate, 4, 0)] + [(0x69, 1, 48000, 4, 0)] * 6
    na = len(tracks)
    l48 = resample(pcm[:, 0].astype(float), rate, 48000); r48 = resample(pcm[:, 1].astype(float), rate, 48000)
    mono = [l48, r48] + [np.zeros_like(l48)] * 4
    streams = [(xmvlib.ima_encode(pcm), 72, rate)] + [(xmvlib.ima_encode(m[:, None]), 36, 48000) for m in mono]
    dur_ms = int(round(len(frames) * 1000 / FPS))
    # frame groups of 3 (100 ms)
    groups = [list(range(i, min(i + 3, len(frames)))) for i in range(0, len(frames), 3)]
    sent = [0] * na; t_prev = 0; packets = []
    for gi, g in enumerate(groups):
        v = bytearray()
        if gi == 0: v += ext[:4]   # XMV's own settings word, little endian
        for k in g:
            fr = frames[k] + bytes(-len(frames[k]) % 4)
            if len(fr) < 4: fr = bytes(4)
            ts = 0 if k == 0 else (round(k * 1000 / FPS) - round((k - 1) * 1000 / FPS))
            v += struct.pack('<I', (ts << 17) | (len(fr) // 4 - 1)) + swap_words(fr)
        t_end = round((g[-1] + 1) * 1000 / FPS)
        last = gi == len(groups) - 1
        audio = []
        for i, (blob, blk, r) in enumerate(streams):
            nblk = len(blob) // blk
            want = nblk if last else min(nblk, -(-int(t_end * r / 1000) // 65))
            audio.append(blob[sent[i] * blk:want * blk]); sent[i] = want
        packets.append(dict(v=v, a=audio, frames=len(g), dur=t_end - t_prev, ext=gi == 0)); t_prev = t_end
    # layout: header, then packets each padded (in the video data) to a 4 KB boundary
    head_len = 36 + 12 * na
    sizes = []
    for i, p in enumerate(packets):
        base = 4 + 8 + 4 * na + len(p['v']) + sum(len(a) for a in p['a'])
        start = head_len if i == 0 else 0
        pad = -(start + base) % ALIGN
        p['pad'] = pad; sizes.append(base + pad + start)
    out = bytearray()
    out += struct.pack('<3I', sizes[1] if len(sizes) > 1 else 0, sizes[0], max(sizes))
    out += b'xobX' + struct.pack('<4I', 2, W, H, dur_ms) + struct.pack('<HH', na, 0)
    for t in tracks: out += struct.pack('<HHIHH', *t)
    for i, p in enumerate(packets):
        nxt = sizes[i + 1] if i + 1 < len(packets) else 0
        vbytes = len(p['v']) + p['pad']
        vh = ((vbytes + 4 * na) & 0x7FFFFF) | (p['frames'] << 23) | (0x80000000 if p['ext'] else 0)
        out += struct.pack('<3I', nxt, vh, p['dur'])
        for a in p['a']: out += struct.pack('<I', len(a))
        out += p['v'] + bytes(p['pad'])
        for a in p['a']: out += a
    return bytes(out)

if __name__ == '__main__':
    src, dst = sys.argv[1], sys.argv[2]
    q = int(sys.argv[3]) if len(sys.argv) > 3 else 95
    ext, frames = encode_video(src, q)
    ext = xmv_ext(ext)
    rate, pcm, _ = pss_audio.decode(src)
    need = -(-len(frames) * rate // FPS)          # audio at least as long as the video (silence after)
    if len(pcm) < need: pcm = np.vstack([pcm, np.zeros((need - len(pcm), pcm.shape[1]), np.int16)])
    data = build(ext, frames, rate, pcm)
    open(dst, 'wb').write(data)
    print(f'{len(frames)} frames, extradata {ext.hex()}, audio {len(pcm) / rate:.2f} s, {len(data)} bytes')
