"""XL content overlay: the differences an XL stage install makes to the game, for the PC port's XL mode to lay over
the stock files at run time (so the stock stage stays when XL mode is off).
    py -3 build_overlay.py <stock game folder> <XL game folder> <out folder>
The two folders hold default.xbe, media\\linkdataUS.bns, media\\sounds\\voice_us.bns and media\\movie\\s00.xmv (+ s00u).
Writes to <out folder>:
  xbe.ovl        the changed bytes of default.xbe's sections, by virtual address
  linkdataUS.ovl the changed and added bytes of the archive, by file offset (sector runs)
  voice_us.ovl   the same for the voice archive
  files.txt      the linkdataUS file numbers the changes touch (the game's Z: cache copies of them must go)
  movie\\*.xmv   movies that differ, served in place of the stock ones
  music\\bg*.wav music that differs or is new (port_music.py), served in place of media\\sounds\\bgNN.wav
.ovl format: "XLOV", u32 count, then per run u64 offset, u32 length, the bytes."""
import os, shutil, struct, sys
import numpy as np

TAB = 0x2230E0   # linkdataUS file table in default.xbe (file offset): {start sector, sector count, size, 0}
NFILES = 2006

def sections(x):
    base, = struct.unpack_from('<I', x, 0x104); n, sv = struct.unpack_from('<II', x, 0x11C)
    out = []
    for i in range(n):
        o = sv - base + i * 56
        _, va, vsz, raw, rsz = struct.unpack_from('<IIIII', x, o)
        out.append((va, raw, rsz))
    return out

def runs_of(a, b, gap=64):
    """(offset, bytes) runs where b differs from a (b may be longer); nearby runs merged"""
    n = min(len(a), len(b))
    diff = np.flatnonzero(np.frombuffer(a[:n], np.uint8) != np.frombuffer(b[:n], np.uint8))
    runs = []
    if len(diff):
        start = prev = int(diff[0])
        for d in diff[1:]:
            d = int(d)
            if d - prev > gap: runs.append((start, prev + 1)); start = d
            prev = d
        runs.append((start, prev + 1))
    if len(b) > len(a): runs.append((len(a), len(b)))
    return [(s, b[s:e]) for s, e in runs]

def big_runs(pa, pb, chunk=1 << 24):
    """runs_of for big files, a chunk at a time"""
    out = []
    with open(pa, 'rb') as fa, open(pb, 'rb') as fb:
        off = 0
        while True:
            a = fa.read(chunk); b = fb.read(chunk)
            if not b: break
            out += [(off + s, d) for s, d in runs_of(a, b)]
            off += len(b)
    return out

def write_ovl(path, runs):
    with open(path, 'wb') as f:
        f.write(b'XLOV' + struct.pack('<I', len(runs)))
        for off, d in runs: f.write(struct.pack('<QI', off, len(d)) + d)
    return sum(len(d) for _, d in runs)

def main(stock, xl, out):
    os.makedirs(os.path.join(out, 'movie'), exist_ok=True)
    xs = open(os.path.join(stock, 'default.xbe'), 'rb').read(); xx = open(os.path.join(xl, 'default.xbe'), 'rb').read()
    runs = []
    for va, raw, rsz in sections(xx):
        for s, d in runs_of(xs[raw:raw + rsz], xx[raw:raw + rsz], gap=8): runs.append((va + s, d))
    print('xbe.ovl', len(runs), 'runs', write_ovl(os.path.join(out, 'xbe.ovl'), runs), 'bytes')
    ld = big_runs(os.path.join(stock, 'media', 'linkdataUS.bns'), os.path.join(xl, 'media', 'linkdataUS.bns'))
    print('linkdataUS.ovl', len(ld), 'runs', write_ovl(os.path.join(out, 'linkdataUS.ovl'), ld), 'bytes')
    vo = big_runs(os.path.join(stock, 'media', 'sounds', 'voice_us.bns'), os.path.join(xl, 'media', 'sounds', 'voice_us.bns'))
    print('voice_us.ovl', len(vo), 'runs', write_ovl(os.path.join(out, 'voice_us.ovl'), vo), 'bytes')
    # files touched: changed table entries, or a changed byte inside a file's sectors (stock or XL layout)
    touched = set()
    for i in range(NFILES):
        es = struct.unpack_from('<3I', xs, TAB + 16 * i); ex = struct.unpack_from('<3I', xx, TAB + 16 * i)
        if es != ex: touched.add(i)
        for s, c, _ in (es, ex):
            lo, hi = s * 2048, (s + c) * 2048
            if any(off < hi and off + len(d) > lo for off, d in ld): touched.add(i)
    open(os.path.join(out, 'files.txt'), 'w').write('\n'.join(str(i) for i in sorted(touched)) + '\n')
    print('files touched', sorted(touched))
    for nm in os.listdir(os.path.join(xl, 'media', 'movie')):   # movies replaced (S00) or added (M00_01)
        if not nm.lower().endswith('.xmv'): continue
        a = os.path.join(stock, 'media', 'movie', nm); b = os.path.join(xl, 'media', 'movie', nm)
        if os.path.isfile(b) and (not os.path.isfile(a) or open(a, 'rb').read() != open(b, 'rb').read()):
            shutil.copyfile(b, os.path.join(out, 'movie', nm)); print('movie', nm)
    extra = os.path.join(xl, 'voice_extra.bin')   # voice clips past the Xbox's table (src/game/xl_extend.cpp)
    if os.path.isfile(extra): shutil.copyfile(extra, os.path.join(out, 'voice_extra.bin')); print('voice_extra.bin')
    for nm in ('variants.bin', 'narration_extra.bin', 'challenges.bin'):   # sides past the Xbox's slots, XL's challenges (src/game/xl_variant.cpp)
        if os.path.isfile(os.path.join(xl, nm)): shutil.copyfile(os.path.join(xl, nm), os.path.join(out, nm)); print(nm)
    os.makedirs(os.path.join(out, 'music'), exist_ok=True)
    for nm in os.listdir(os.path.join(xl, 'media', 'sounds')):   # music replaced (bg23) or added (bg38): port_music.py
        if not (nm.lower().startswith('bg') and nm.lower().endswith('.wav')): continue
        a = os.path.join(stock, 'media', 'sounds', nm); b = os.path.join(xl, 'media', 'sounds', nm)
        if not os.path.isfile(a) or open(a, 'rb').read() != open(b, 'rb').read():
            shutil.copyfile(b, os.path.join(out, 'music', nm.lower())); print('music', nm)

if __name__ == '__main__':
    main(*sys.argv[1:4])
