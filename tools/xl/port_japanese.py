r"""Japanese vocals for XL's content (the Xbox's Options > Vocals: Japanese), from the player's XL disc.

The Xbox picks its language with the dword at VA 0x2469CC (1 = Japanese): voice clips from voice_adpcm.bns through the
Japanese clip table (VA 0x1F3C40) instead of voice_us.bns (0x205FF0), stage movies <name>.XMV instead of <name>U.XMV.
The XL port (port_musou_battles.py) took XL's English lines only (VOICEU.BNS), so with Japanese selected XL's stages
read voice_us.bns sectors out of voice_adpcm.bns, and its movies carry English in both names. XL's disc has the
Japanese lines (VOICEJ.BNS, clip table SLUS_206.17 0x16ACB0, narration 0x180130: the same numbering as the English
0x156ED0 / 0x17EB00) and its movies with Japanese audio (MOVIE2\*.PSS).

This finds the XL clip behind each English clip the port serves (the extra clips of voice_extra.bin, the stock clips
whose table entry the XL install changed, the narration of narration_extra.bin), by its encoded bytes, and writes the
same lines from VOICEJ.BNS:
  voice_adpcm.ovl  the Japanese clips, appended past voice_adpcm.bns's end (XLOV, as voice_us.ovl)
  voice_jp.bin     "XLJV", u32 n, {u32 clip, u32 sector, u32 size} * n, u32 m, {u32 paragraph, u32 sector, u32 size} * m
                   (src/game/xl_extend.cpp serves them with Japanese selected)
Movies: each XL movie of the overlay keeps its English as <name>U.XMV (renamed from <name>.XMV when missing) and its
Japanese sound from MOVIE2 becomes <name>.xap, an audio patch for it (tools\xmv\audio_patch.py) the game lays over the
English movie when it opens <name>.XMV with Vocals: Japanese. s00 is XL's M00_00.
    py -3 port_japanese.py [stock game folder] [XL game folder] [overlay folder] [--no-movies]"""
import hashlib, json, os, shutil, struct, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
import procpool   # (before numpy: its memory setting)
import numpy as np
import arch
from make_intro import xbox_adpcm, wav
from pss_audio import adpcm
import pss_audio, xmvlib, pss2xmv

VTAB_U, VTAB_J, NCLIPS = 0x156ED0, 0x16ACB0, 5086   # SLUS_206.17 file offsets: clip tables {sector, size, 0, 0}
NTAB_U, NTAB_J, NNARR = 0x17EB00, 0x180120, 354     # narration tables (Japanese checked against the Xbox's own Japanese narration, sample for sample)
XBOX_VTAB_VA, STOCK_CLIPS, NARR_CLIP0 = 0x205FF0, 4626, 4421
VOICE_MB, MOVIE_MB = 80, 400   # what one worker needs (measured: 44 for the longest clip, 291 for the longest movie)
# Ru Nan's install's voice clips (Xbox slot <- XL clip): make_ru_nan_extras.VOICES, the list its rn_vo.json is made from


def sections(x):
    base, = struct.unpack_from('<I', x, 0x104); n, sv = struct.unpack_from('<II', x, 0x11C)
    return [struct.unpack_from('<IIIII', x, sv - base + i * 56)[1:] for i in range(n)]


def fo(secs, va):
    for v, vs, raw, rs in secs:
        if v <= va < v + rs: return va - v + raw
    raise KeyError(hex(va))


def ps_frames(data):
    """PS-ADPCM frames before the end marker (as pss_audio.adpcm decodes)"""
    f = np.frombuffer(data[:len(data) // 16 * 16], np.uint8).reshape(-1, 16)
    end = np.nonzero(f[:, 1] == 7)[0]
    return int(end[0]) if len(end) else len(f)


KEEP = os.path.join(arch.WORK, 'jp_clips')   # finished clips, until the step is done (main)


def encode(data, want=None):
    """one clip as the Xbox's; each finished one is kept, so that a run after one that failed goes on from there.
    want: the clip it may be; the result is kept only if it is that one"""
    p = os.path.join(KEEP, hashlib.sha1(data).hexdigest())
    try:
        with open(p, 'rb') as f:
            crc, = struct.unpack('<I', f.read(4)); d = f.read()
        if zlib.crc32(d) == crc: return d
    except (OSError, struct.error):
        pass
    # made twice: a PC that gives errors at random can give a wrong clip without one, too
    d = wav(xbox_adpcm(adpcm(data)))
    if d == want: again = d
    else: again = wav(xbox_adpcm(adpcm(data)))
    while d != again: d, again = again, wav(xbox_adpcm(adpcm(data)))
    if want is not None and d != want: return d
    tmp = f'{p}.{os.getpid()}'
    try:
        with open(tmp, 'wb') as f: f.write(struct.pack('<I', zlib.crc32(d)) + d)
        os.replace(tmp, p)
    except OSError:   # (only not kept)
        pass
    return d


def enc_job(args):
    path, s, z = args
    with open(path, 'rb') as f:
        f.seek(s * 2048); return encode(f.read(z))


def main(stock, xlgame, ovl, movies=True):
    os.makedirs(KEEP, exist_ok=True)
    elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    vu_path, vj_path = os.path.join(arch.XD, 'VOICEU.BNS'), os.path.join(arch.XD, 'VOICEJ.BNS')
    vu = open(vu_path, 'rb').read()
    ent = lambda tab, i: struct.unpack_from('<2I', elf, tab + 16 * i)

    # every XL English clip, by its encoded size: (kind, index) 'v' clip table, 'n' narration table
    by_size = {}
    for kind, tab, n in (('v', VTAB_U, NCLIPS), ('n', NTAB_U, NNARR)):
        for i in range(n):
            s, z = ent(tab, i)
            if not z: continue
            nb = (ps_frames(vu[s * 2048:s * 2048 + z]) * 28 + 63) // 64
            by_size.setdefault(48 + 36 * nb, []).append((kind, i))

    xv = open(os.path.join(xlgame, 'media', 'sounds', 'voice_us.bns'), 'rb')
    def ours(sec, size):
        xv.seek(sec * 2048); return xv.read(size)

    def xl_data(kind, i):
        s, z = ent(VTAB_U if kind == 'v' else NTAB_U, i); return vu[s * 2048:s * 2048 + z]

    full = {}
    def full_enc(c, d):
        if c not in full: full[c] = encode(xl_data(*c), d)
        return full[c]

    prev = [None]
    def find(sec, size):
        d = ours(sec, size)
        cands = by_size.get(size, [])
        fp = [c for c in cands if wav(xbox_adpcm(adpcm(xl_data(*c)[:80])))[48:84] == d[48:84]]
        if prev[0] and (prev[0][0], prev[0][1] + 1) in fp and full_enc((prev[0][0], prev[0][1] + 1), d) == d:
            hit = (prev[0][0], prev[0][1] + 1)
        else:
            hit = next((c for c in fp if full_enc(c, d) == d), None)
        prev[0] = hit
        return hit

    # 1. extra clips (4626 on)
    vx = open(os.path.join(ovl, 'voice_extra.bin'), 'rb').read()
    first, n = struct.unpack_from('<II', vx)
    clips = {}   # Xbox clip -> XL source
    paras = {}   # paragraph -> XL source
    miss = 0
    for k in range(n):
        sec, size = struct.unpack_from('<II', vx, 8 + 8 * k)
        hit = find(sec, size)
        if hit: clips[first + k] = hit
        else: miss += 1
    print(f'extra clips: {len(clips)} of {n} found ({miss} not)', flush=True)

    # 2. stock clips the XL install repointed (Ru Nan's events and dialogue, narration of paragraphs 205-212)
    xs = open(os.path.join(stock, 'default.xbe'), 'rb').read(); xx = open(os.path.join(xlgame, 'default.xbe'), 'rb').read()
    ts, tx = fo(sections(xs), XBOX_VTAB_VA), fo(sections(xx), XBOX_VTAB_VA)
    re_n = 0; unmatched = []
    for c in range(STOCK_CLIPS):
        a = struct.unpack_from('<2I', xs, ts + 16 * c); b = struct.unpack_from('<2I', xx, tx + 16 * c)
        if a == b or not b[1]: continue
        prev[0] = None
        hit = find(*b)
        if not hit: unmatched.append((c, b[1])); continue
        re_n += 1
        if c >= NARR_CLIP0: paras[c - NARR_CLIP0] = hit
        else: clips[c] = hit
    # Ru Nan's clips (the first install, imports\runnan_test6, another encoder: not byte-equal): its manifest
    # rn_vo.json names each one's XL clip (287-306 = XL 4686-4705, 2578-2582 = XL 2886-2890)
    import make_ru_nan_extras
    rn = {xb: xl for xb, xl, _ in make_ru_nan_extras.VOICES}
    for c, _ in unmatched:
        if c in rn: clips[c] = ('v', rn[c]); re_n += 1
        else: print('  repointed clip', c, 'not found')
    print(f'repointed stock clips: {re_n} found', flush=True)

    # 3. narration past the table (narration_extra.bin)
    nx = open(os.path.join(ovl, 'narration_extra.bin'), 'rb').read()
    first, n = struct.unpack_from('<II', nx); found = 0
    for k in range(n):
        sec, size = struct.unpack_from('<II', nx, 8 + 8 * k)
        prev[0] = None
        hit = find(sec, size)
        if hit: paras[first + k] = hit; found += 1
    print(f'extra narration: {found} of {n} found', flush=True)

    # Japanese lines, encoded in parallel
    srcs = sorted(set(clips.values()) | set(paras.values()))
    jobs = []
    for kind, i in srcs:
        s, z = ent(VTAB_J if kind == 'v' else NTAB_J, i)
        jobs.append((vj_path, s, z))
    enc = dict(zip(srcs, procpool.run(enc_job, jobs, VOICE_MB)))
    base = os.path.getsize(os.path.join(stock, 'media', 'sounds', 'voice_adpcm.bns'))
    base = -(-base // 2048) * 2048
    blob = bytearray(); at = {}
    for c in srcs:
        d = enc[c]
        if len(d) <= 48: continue   # no Japanese line
        at[c] = ((base + len(blob)) // 2048, len(d)); blob += d + bytes(-len(d) % 2048)
    with open(os.path.join(ovl, 'voice_adpcm.ovl'), 'wb') as f:
        f.write(b'XLOV' + struct.pack('<I', 1) + struct.pack('<QI', base, len(blob)) + blob)
    cl = [(c, *at[s]) for c, s in sorted(clips.items()) if s in at]
    pa = [(p, *at[s]) for p, s in sorted(paras.items()) if s in at]
    with open(os.path.join(ovl, 'voice_jp.bin'), 'wb') as f:
        f.write(b'XLJV' + struct.pack('<I', len(cl)) + b''.join(struct.pack('<3I', *e) for e in cl))
        f.write(struct.pack('<I', len(pa)) + b''.join(struct.pack('<3I', *e) for e in pa))
    print(f'voice_jp.bin: {len(cl)} clips, {len(pa)} narration paragraphs; voice_adpcm.ovl {len(blob)} bytes', flush=True)
    # each clip's XL source (kind 'v' clip table / 'n' narration, US disc index), for the Korean pack's voices
    # (tools\xl\port_korean.py: the same lines on the Korean disc)
    json.dump({'clips': {str(c): list(s) for c, s in sorted(clips.items())},
               'paras': {str(p): list(s) for p, s in sorted(paras.items())}},
              open(os.path.join(ovl, 'voice_jp_src.json'), 'w'))

    if movies: port_movies(os.path.join(ovl, 'movie'))
    shutil.rmtree(KEEP, ignore_errors=True)


def swap_audio(eng_xmv, pss, out):
    x = xmvlib.parse(open(eng_xmv, 'rb').read())
    ext = None; frames = []
    for p in x['packets']:
        e, fr, _ = xmvlib.video_frames(p)
        if e is not None and ext is None: ext = e
        frames += [f for _, f in fr]
    rate, pcm, _ = pss_audio.decode(pss)
    need = -(-len(frames) * rate // pss2xmv.FPS)
    if len(pcm) < need: pcm = np.vstack([pcm, np.zeros((need - len(pcm), pcm.shape[1]), np.int16)])
    open(out, 'wb').write(pss2xmv.build(ext, frames, rate, pcm))


def movie_job(args):
    """one XL movie's Japanese sound as an audio patch (tools\\xmv\\audio_patch.py) for its English <name>U.XMV:
    <name>.xap; the whole Japanese copy (<name>.XMV) of an earlier setup goes"""
    mv, name, src = args
    import audio_patch
    jp, en = os.path.join(mv, name + '.XMV'), os.path.join(mv, name + 'U.XMV')
    if name == 's00': jp, en = os.path.join(mv, 's00.xmv'), os.path.join(mv, 's00u.xmv')
    pss = os.path.join(arch.XD, 'MOVIE2', src + '.PSS')
    have = en if os.path.isfile(en) else jp   # (the overlay's English, not renamed yet)
    # nothing changes name before the patch is whole: a run that stops here leaves movies the game can play
    tmp = os.path.join(mv, name + '.xap.tmp')
    audio_patch.from_pss(have, pss, tmp)
    os.replace(tmp, os.path.join(mv, name + '.xap'))
    if have == jp: os.replace(jp, en)   # the English is the U name
    elif os.path.isfile(jp): os.remove(jp)
    return name


def port_movies(mv):
    """XL's movies in Japanese: for each movie of the overlay with a Japanese MOVIE2 sound on the US disc, the English
    movie as <name>U.XMV and the Japanese sound as <name>.xap, laid over it by the game when it opens <name>.XMV
    (Vocals: Japanese; src/game/xl_mode.cpp, movie_audio.cpp). 2-3 MB a movie instead of a second copy."""
    todo = []
    names = {f[:-4] for f in os.listdir(mv) if f.upper().endswith('.XMV')}
    # patches of an earlier format (v1: only for the one file they were made from) are made again
    for f in os.listdir(mv):
        if f.lower().endswith('.xap'):
            with open(os.path.join(mv, f), 'rb') as h:
                if h.read(8)[4:8] != b'\x02\0\0\0': names.add(f[:-4])
    # an English movie renamed by a run that stopped before its patch was made
    have = {f[:-4].lower() for f in os.listdir(mv) if f.lower().endswith('.xap')}
    names |= {f[:-5] for f in os.listdir(mv) if f.upper().endswith('U.XMV') and f[:-5].lower() not in have}
    for name in sorted(names):
        if name.upper().endswith('U') or name.lower() == 'opening' or name.lower().endswith('_jp'): continue
        src = 'M00_00' if name.lower() == 's00' else name
        if not os.path.isfile(os.path.join(arch.XD, 'MOVIE2', src + '.PSS')): continue
        todo.append((mv, name, src))
    for _, name in procpool.each(movie_job, todo, MOVIE_MB): print('movie', name, 'Japanese audio patch', flush=True)
    print(f'movies: {len(todo)} given Japanese audio (patches)')


if __name__ == '__main__':
    a = [v for v in sys.argv[1:] if not v.startswith('--')]
    main(a[0] if len(a) > 0 else arch.XBOX, a[1] if len(a) > 1 else os.path.join(arch.WORK, 'xl'),
         a[2] if len(a) > 2 else arch.RUNAN, '--no-movies' not in sys.argv)
