"""PS2 PSS audio (private stream 1, "SShd"/"SSbd", PS-ADPCM) to 16-bit PCM: py -3 pss_audio.py in.pss out.wav"""
import struct, sys, wave
import numpy as np

COEF = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

def pss_audio_bytes(d):
    i, out = 0, bytearray()
    while i < len(d) - 4:
        if d[i:i + 3] != b'\x00\x00\x01': i += 1; continue
        sid = d[i + 3]
        if sid == 0xBA: i += 14 + (d[i + 13] & 7); continue
        if sid == 0xB9: break
        ln, = struct.unpack_from('>H', d, i + 4)
        if sid == 0xBD:
            hl = d[i + 8]; p = d[i + 9 + hl:i + 6 + ln]
            out += p[4:]          # sub stream id and 3 more bytes
        i += 6 + ln
    return bytes(out)

def adpcm(frames):
    """decode PS-ADPCM 16 byte frames of one channel"""
    s1 = s2 = 0; out = []
    for k in range(0, len(frames) - 15, 16):
        f = frames[k:k + 16]
        if f[1] == 7: break   # the end marker: its nibbles (0x77...) are not sound (decoded, a loud crackle)
        sh = f[0] & 15; pr = min(f[0] >> 4, 4); c1, c2 = COEF[pr]
        for b in f[2:]:
            for n in (b & 15, b >> 4):
                v = (n - 16 if n >= 8 else n) << 12
                v = (v >> sh) + ((s1 * c1 + s2 * c2 + 32) >> 6)
                v = max(-32768, min(32767, v)); out.append(v); s2, s1 = s1, v
    return np.array(out, np.int16)

def decode(path):
    a = pss_audio_bytes(open(path, 'rb').read())
    h = a.find(b'SShd'); size, codec, rate, ch, il = struct.unpack_from('<5I', a, h + 4)
    b = a.find(b'SSbd'); n, = struct.unpack_from('<I', a, b + 4); body = a[b + 8:b + 8 + n]
    chans = [bytearray() for _ in range(ch)]
    for k in range(0, len(body), il * ch):
        for c in range(ch): chans[c] += body[k + c * il:k + (c + 1) * il]
    pcm = [adpcm(bytes(c)) for c in chans]
    m = min(len(p) for p in pcm)
    return rate, np.stack([p[:m] for p in pcm], 1), (codec, il)

if __name__ == '__main__':
    rate, pcm, info = decode(sys.argv[1])
    print('rate', rate, 'samples', len(pcm), 'seconds', len(pcm) / rate, 'codec/interleave', info,
          'roughness', float(np.mean(np.abs(np.diff(pcm.astype(np.int32), axis=0)))))
    w = wave.open(sys.argv[2], 'wb'); w.setnchannels(pcm.shape[1]); w.setsampwidth(2); w.setframerate(rate)
    w.writeframes(pcm.tobytes()); w.close()
