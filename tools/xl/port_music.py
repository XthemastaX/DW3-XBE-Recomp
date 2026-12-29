"""XL's own music tracks, as Xbox music files (Xbox ADPCM stereo, 44.1 kHz, looping where XL does):
  - XL track 23, Theme of Lu Bu -Big Fat Mix-  -> media\\sounds\\bg23.wav: in XL mode it plays where the Xbox plays
    track 23, Theme of Lu Bu -Terrible Mix- (Hu Lao Gate, after the "It's Lu Bu" scene; slot 47), as on XL. The stock
    bg23.wav stays for the base game.
  - XL track 24, OPENING -DW ANCIENT MIX- -> media\\sounds\\bg24.wav, in XL mode over the Xbox's -DW EMERGENCY MIX-.
  - XL track 37, Cham-ba-ra (Dynasty Tactics; XL's special Chi Bi) -> media\\sounds\\bg38.wav, a new track number: the
    Xbox's track 37 is Over the Blue Dragon (Ending 2) and stays. Nothing plays track 38 until the special Chi Bi is
    ported (it needs a 39th entry in the music path table, default.xbe 0x1C48E0 area, or the PC hook).
XL's BGM.BNS (disc root; track table SLUS file 0x181CE0, 38 sector starts): each track a 0x800 byte header, then
PS-ADPCM stereo with the channels alternating every 16 byte frame. The header's words 4 and 5 are the end and the loop
start in frames (28 samples a channel): XL plays to the end and goes back to the loop start (1 for the jingles and the
opening). The Xbox loops the same way: the play function (default.xbe 0x17390) passes a loop block per track (table
0x1D1A08, 72 byte blocks of 64 samples) and the music stream seeks there at the end of the file; its files end at the
loop end (tracks 0's and 36's loop lengths match XL's to the block). So each file here ends at XL's end, starts with up to
63 samples of silence that put XL's loop start on a block, and loops a whole number of blocks (XL's loop length rounded;
the last FADE samples crossfade into what XL plays just before its jump, so the seam is clean). The loop block per file
is printed and goes in src/game/xl_music.cpp kLoops (its hook at 0x173F1 passes it in place of the stock table's).
    py -3 port_music.py <XL game folder>     (writes into <folder>\\media\\sounds; build_overlay.py serves them)
    py -3 port_music.py --music <folder>     (only the music files, e.g. straight into xl\\runan\\music)"""
import os, struct, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
import arch
from make_intro import xbox_adpcm
from pss_audio import adpcm

ISO = 'Dynasty Warriors 3 - Xtreme Legends Complete Edition (USA).iso'
TRACKS = {23: 'bg23.wav', 24: 'bg24.wav', 37: 'bg38.wav'}   # XL track -> Xbox file
# the music player's titles in XL mode (default.xbe, in place, same lengths): XL's names for 23 and 24
TITLES = [(b'  -DW TERRIBLE MIX-', b'   -DW BIG FAT MIX-'), (b' -DW EMERGENCY MIX-', b'   -DW ANCIENT MIX-')]


def bgm_lba():
    # the disc's files (the setup's XL folder): BGM.BNS itself; else the development machine's image
    p = os.path.join(arch.XD, 'BGM.BNS')
    if os.path.exists(p):
        return open(p, 'rb'), 0, os.path.getsize(p)
    f = open(os.path.join(arch.XD, ISO), 'rb')
    f.seek(16 * 2048); pvd = f.read(2048)
    rl, = struct.unpack_from('<I', pvd, 158); rs, = struct.unpack_from('<I', pvd, 166)
    f.seek(rl * 2048); d = f.read(rs); i = 0
    while i < len(d):
        l = d[i]
        if l == 0: i = (i // 2048 + 1) * 2048; continue
        if d[i + 33:i + 33 + d[i + 32]].startswith(b'BGM.BNS'):
            return f, struct.unpack_from('<I', d, i + 2)[0], struct.unpack_from('<I', d, i + 10)[0]
        i += l
    raise SystemExit('BGM.BNS not found')


def stereo_wav(left, right):
    """two int16 channels -> the Xbox's music file: Xbox ADPCM blocks of 72 bytes (both headers, then 8 groups of
    4 bytes per channel)"""
    a, b = xbox_adpcm(left), xbox_adpcm(right)
    out = bytearray()
    for k in range(0, len(a), 36):
        x, y = a[k:k + 36], b[k:k + 36]
        out += x[:4] + y[:4]
        for g in range(8): out += x[4 + 4 * g:8 + 4 * g] + y[4 + 4 * g:8 + 4 * g]
    fmt = struct.pack('<HHIIHHHH', 0x69, 2, 44100, 44100 * 72 // 64, 72, 4, 2, 64)
    return b'RIFF' + struct.pack('<I', 4 + 8 + len(fmt) + 8 + len(out)) + b'WAVE' + b'fmt ' + \
        struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(out)) + bytes(out)


FADE = 4096   # samples crossfaded at a loop's end


def track(f, lba, starts, t):
    """XL track t -> (left, right) int16 laid out for the Xbox, its loop block"""
    f.seek((lba + starts[t]) * 2048); h = f.read(0x800)
    body = f.read((starts[t + 1] - starts[t]) * 2048 - 0x800)
    end, loop = struct.unpack_from('<2I', h, 16)
    fr = np.frombuffer(body[:len(body) // 32 * 32], np.uint8).reshape(-1, 2, 16)
    l, r = adpcm(fr[:, 0].tobytes()), adpcm(fr[:, 1].tobytes())
    e, s = end * 28, loop * 28
    x = np.stack([l[:e], r[:e]], 1).astype(np.float64)
    assert len(x) == e, (t, len(x), e)
    p = e - s; q = max(1, round(p / 64)) * 64; d = q - p   # XL's loop length, the Xbox's (whole blocks)
    j = np.arange(q)
    at = lambda k: x[s + k % p]   # the sound XL plays at loop position k (past the end: around the loop again)
    body = at(j)
    n = min(FADE, q)   # the last n: from XL's sound at that place to what XL plays just before it jumps
    w = ((np.arange(n) + 1) / n)[:, None]
    body[q - n:] = (1 - w) * at(j[q - n:]) + w * at(j[q - n:] - d)
    pad = -s % 64
    y = np.concatenate([np.zeros((pad, 2)), x[:s], body])
    y = np.clip(np.round(y), -32768, 32767).astype(np.int16)
    assert len(y) % 64 == 0 and (pad + s) % 64 == 0
    return y[:, 0], y[:, 1], (pad + s) // 64, len(y)


def music(out):
    """XL's tracks into folder out (bgNN.wav), returns {file: loop block}"""
    e = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    f, lba, size = bgm_lba()
    starts = list(struct.unpack_from('<38I', e, 0x181CE0)) + [size // 2048]
    loops = {}
    for t, name in TRACKS.items():
        l, r, block, n = track(f, lba, starts, t)
        open(os.path.join(out, name), 'wb').write(stereo_wav(l, r))
        loops[name] = block
        print('XL track', t, '->', name, '%.1f s, loops at block %d (%.3f s)' % (n / 44100, block, block * 64 / 44100))
    return loops


def main(game):
    music(os.path.join(game, 'media', 'sounds'))
    # the music player's titles (the XL overlay carries the xbe's changed bytes)
    xp = os.path.join(game, 'default.xbe'); x = bytearray(open(xp, 'rb').read())
    for old, new in TITLES:
        assert len(old) == len(new)
        k = x.find(old + bytes(1))
        if k >= 0: x[k:k + len(new)] = new
        assert x.find(new + bytes(1)) >= 0, new
    base, = struct.unpack_from('<I', x, 0x104); n, sh = struct.unpack_from('<II', x, 0x11C)
    import hashlib
    for k in range(n):   # section digests, as port_musou_battles.py
        o = sh - base + k * 0x38; ra, rs = struct.unpack_from('<II', x, o + 12)
        x[o + 0x24:o + 0x38] = hashlib.sha1(struct.pack('<I', rs) + bytes(x[ra:ra + rs])).digest()
    open(xp, 'wb').write(x)
    print('music player titles: -DW BIG FAT MIX-, -DW ANCIENT MIX-')


if __name__ == '__main__':
    if sys.argv[1] == '--music': music(sys.argv[2])
    else: main(sys.argv[1])
