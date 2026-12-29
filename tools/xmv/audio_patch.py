"""Movie audio patches: another language's sound for an Xbox XMV, without a second copy of the movie.

A patch holds the new audio of one XMV (the English one, <name>U.XMV): the other language's sound encoded at the same
rate and channel count, packet by packet, so it fits that movie's audio slots exactly and only those bytes change.
The game opens the English movie and lays the patch over it as it reads (src/game/movie_audio.cpp). Works for any
language whose disc has the same picture with a different dub.

The patch fits any encode of the English movie whose audio is laid out the same way (the same number of packets and
the same audio bytes in each): the audio a packet carries follows from the frame count alone (tools\\xmv\\pss2xmv.py),
so a player's own conversion of the movie fits even when its video bytes differ.

    .xap v2  "XAPT", u32 version 2, u32 audio tracks in the movie, u32 packets, u32 n (tracks patched), then per
             patched track: u32 track, u32 length in each packet * packets, its audio bytes (the packets' in order)
    .xap v1  (older) "XAPT", u32 1, u64 source size, u32 source CRC-32, u32 0, u32 tracks, u32 n, {u64 offset, u32
             length} * n, the runs' bytes: only for the one file it was made from

    py -3 audio_patch.py <English .xmv> <PS2 .pss with the other sound> <out .xap> [--all-tracks]
    py -3 audio_patch.py --apply <English .xmv> <.xap> <out .xmv>        (to check a patch, and for the real Xbox)

Track 0 is the stereo track the game plays; the six mono tracks (5.1) are patched only with all_tracks (left and
right in 1 and 2, the others silent, as tools\\xmv\\pss2xmv.py builds them)."""
import os, struct, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import xmvlib, pss_audio
from pss2xmv import resample


def layout(d):
    """(audio tracks, [per packet: [(file offset, length) per track]]) of an XMV, from its packet headers"""
    na, = struct.unpack_from('<H', d, 32)
    this, = struct.unpack_from('<I', d, 4)
    pos = 36 + 12 * na
    size = this - pos
    out = []
    while True:
        nextsize, vh = struct.unpack_from('<II', d, pos)
        ah = struct.unpack_from('<%dI' % na, d, pos + 12)
        o = pos + 12 + 4 * na + (vh & 0x7FFFFF) - 4 * na
        row = []
        for a in ah:
            n = a & 0x7FFFFF
            row.append((o, n))
            o += n
        out.append(row)
        if nextsize == 0:
            break
        pos += size
        size = nextsize
    return na, out


def fit(pcm, n):
    """pcm cut or padded with silence to n samples"""
    if len(pcm) >= n:
        return pcm[:n]
    return np.vstack([pcm, np.zeros((n - len(pcm), pcm.shape[1]), pcm.dtype)])


def make(en, rate, pcm, all_tracks=False):
    """the patch (v2) for English XMV bytes en and the other sound (rate, (n, ch) int16)"""
    x = xmvlib.parse(en)
    tracks = x['tracks']
    na, rows = layout(en)
    if pcm.shape[1] == 1:
        pcm = np.hstack([pcm, pcm])
    body = b''
    n = 0
    for t in range(len(tracks) if all_tracks else 1):
        fmt, ch, r, bits, _ = tracks[t]
        assert fmt == 0x69 and bits == 4, tracks[t]
        lens = [row[t][1] for row in rows]
        total = sum(lens)
        nblk = total // (36 * ch)
        if t == 0:
            src = np.stack([resample(pcm[:, c].astype(float), rate, r) for c in range(2)], 1)[:, :ch]
        else:
            c = t - 1
            mono = resample(pcm[:, c].astype(float), rate, r) if c < 2 else np.zeros(1, np.int16)
            src = mono[:, None]
        blob = xmvlib.ima_encode(fit(src, nblk * 65))
        assert len(blob) == total, (len(blob), total)
        body += struct.pack('<I', t) + struct.pack('<%dI' % len(lens), *lens) + blob
        n += 1
    return b'XAPT' + struct.pack('<IIII', 2, na, len(rows), n) + body


def from_xmv(en, other):
    """the patch (v2, every track) for English XMV bytes en from another XMV of the same movie with the same audio
    layout (the European Xbox release's dubbed S..G.xmv / S..F.xmv: the same packets, only the sound differs): its
    audio bytes as they are; None if the layouts differ"""
    na, rows = layout(en)
    nb, rows_b = layout(other)
    if na != nb or [[l for _, l in r] for r in rows] != [[l for _, l in r] for r in rows_b]:
        return None
    body = b''
    for t in range(na):
        lens = [r[t][1] for r in rows_b]
        body += struct.pack('<I', t) + struct.pack('<%dI' % len(lens), *lens) + \
            b''.join(other[r[t][0]:r[t][0] + r[t][1]] for r in rows_b)
    return b'XAPT' + struct.pack('<IIII', 2, na, len(rows), na) + body


def runs(en, patch):
    """[(file offset, bytes)] the patch writes over the English XMV bytes en; ValueError if it doesn't fit"""
    if patch[:4] != b'XAPT':
        raise ValueError('not a movie audio patch')
    ver, = struct.unpack_from('<I', patch, 4)
    out = []
    if ver == 1:
        _, size, _, _, _, n = struct.unpack_from('<IQIIII', patch, 4)
        if size != len(en):
            raise ValueError('patch made for another file')
        at = 32 + 12 * n
        for k in range(n):
            o, ln = struct.unpack_from('<QI', patch, 32 + 12 * k)
            out.append((o, patch[at:at + ln]))
            at += ln
        return out
    _, na, npk, n = struct.unpack_from('<IIII', patch, 4)
    na_en, rows = layout(en)
    if na != na_en or npk != len(rows):
        raise ValueError(f'the movie has {na_en} tracks / {len(rows)} packets, the patch {na} / {npk}')
    at = 20
    for _ in range(n):
        t, = struct.unpack_from('<I', patch, at)
        lens = struct.unpack_from('<%dI' % npk, patch, at + 4)
        at += 4 + 4 * npk
        for row, ln in zip(rows, lens):
            o, have = row[t]
            if have != ln:
                raise ValueError(f'track {t}: a packet carries {have} audio bytes, the patch {ln}')
            if ln:
                out.append((o, patch[at:at + ln]))
            at += ln
    return out


def apply(en, patch):
    out = bytearray(en)
    for o, b in runs(en, patch):
        out[o:o + len(b)] = b
    return bytes(out)


def from_pss(en_path, pss_path, out_path, all_tracks=False):
    en = open(en_path, 'rb').read()
    rate, pcm, _ = pss_audio.decode(pss_path)
    data = make(en, rate, pcm, all_tracks)
    with open(out_path + '.tmp', 'wb') as f:
        f.write(data)
    os.replace(out_path + '.tmp', out_path)
    return len(data)


if __name__ == '__main__':
    a = [v for v in sys.argv[1:] if not v.startswith('--')]
    if '--apply' in sys.argv:
        open(a[2], 'wb').write(apply(open(a[0], 'rb').read(), open(a[1], 'rb').read()))
    else:
        print(from_pss(a[0], a[1], a[2], '--all-tracks' in sys.argv), 'bytes')
