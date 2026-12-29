r"""XL's voiced lines and narration in the Remaster's Mandarin for 中文 PS2: the clips tools\xl\zh_voice_map.py names
(each XL line's Japanese take found in the Remaster's Japanese stream banks; the Chinese bank's clip of that number),
decoded with vgmstream (Koei's KA1A), folded to mono, 22050 Hz, Xbox ADPCM: {Xbox clip: WAV} and {paragraph | XTREME
bit: WAV} for port_chinese_ps2.write_voices (voice.dat / voice.bin, the Korean pack's format).

The Remaster's stream banks: Content\Sound\Windows\Chinese\Stream\<bank>.ubulk (the KTSR data) and its header (the
KTSR asbin) in Content\Paks\DW3CE_RE-Windows.ucas, one per language at the offsets below (the Chinese ones: a header
decodes only with its own language's data)."""
import os
import struct
import subprocess
import sys
import tempfile
import wave
from multiprocessing import Pool

import numpy as np
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# the Chinese banks' headers in DW3CE_RE-Windows.ucas: (offset, size)
ZH_HEADERS = {'EP': (12259144022, 644848), 'EC': (14101936470, 121360), 'ET': (14247997782, 175008),
              'SM': (14780459350, 378736), 'ST': (12044200278, 263264), 'SP': (13491282262, 84736),
              'NA': (14127341910, 119008), 'BodyguardSMES': (14227779958, 3424)}
XTREME_PARA = 0x80000000
XTREME_CLIP, XBOX_CLIPS = 0x80000000, 4421   # (voice.bin: a stock clip XL repoints, with XTREME)


def _job(args):
    vgm, asbin, clip, tmp = args
    from make_intro import xbox_adpcm, wav
    t = os.path.join(tmp, f'{os.path.basename(os.path.dirname(asbin))}_{clip}.wav')
    r = subprocess.run([vgm, '-s', str(clip), '-o', t, asbin], capture_output=True)
    if r.returncode or not os.path.exists(t):
        return None
    w = wave.open(t)
    a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, w.getnchannels()).astype(np.float64)
    rate = w.getframerate()
    w.close()
    os.remove(t)
    m = a.mean(1)
    g = np.gcd(rate, 22050)
    m = signal.resample_poly(m, 22050 // g, rate // g)
    return wav(xbox_adpcm(np.clip(np.rint(m), -32768, 32767).astype(np.int16)))


def voices(content, vgm, base=False):
    r"""({Xbox clip: WAV}, {paragraph | XTREME_PARA: WAV}) from the Remaster's Chinese banks; base (中文 RE): the base
    game's clips and paragraphs instead ({Xbox clip: WAV}, {paragraph: WAV}: tools\xl\zh_re_voice_map.py)"""
    if base:
        import zh_re_voice_map as Mp
    else:
        import zh_voice_map as Mp
    tmp = tempfile.mkdtemp(prefix='zh_voices_')
    ucas = os.path.join(content, 'Paks', 'DW3CE_RE-Windows.ucas')
    want = {('c', int(c)): tuple(v) for c, v in Mp.CLIPS.items()}
    want.update({('p', int(p)): tuple(v) for p, v in Mp.PARAS.items()})
    banks = sorted({b for b, _ in want.values()})
    asb = {}
    with open(ucas, 'rb') as f:
        for b in banks:
            d = os.path.join(tmp, b)
            os.makedirs(d, exist_ok=True)
            o, n = ZH_HEADERS[b]
            f.seek(o)
            h = f.read(n)
            assert h[:4] == b'KTSR', b
            asb[b] = os.path.join(d, b + '.ktsl2asbin')
            open(asb[b], 'wb').write(h)
            # (vgmstream reads the data beside the header by name: a hard link when the drive allows, else a copy)
            src = os.path.join(content, 'Sound', 'Windows', 'Chinese', 'Stream', b + '.ubulk')
            dst = os.path.join(d, b + '.ktsl2stbin')
            try:
                os.link(src, dst)
            except OSError:
                import shutil
                shutil.copy(src, dst)
    jobs = sorted(set(want.values()))
    with Pool(4) as p:
        got = dict(zip(jobs, p.map(_job, [(vgm, asb[b], i, os.path.join(tmp, b)) for b, i in jobs], chunksize=8)))
    # (a clip number of the base game's that XL's overlay repoints to its own line: with the XTREME bit, so the base
    # game keeps its line: src/game/lang_korean.cpp KoreanClip)
    if base:
        clips = {k[1]: got[v] for k, v in want.items() if k[0] == 'c' and got[v]}
        paras = {k[1]: got[v] for k, v in want.items() if k[0] == 'p' and got[v]}
    else:
        clips = {(k[1] | XTREME_CLIP if k[1] < XBOX_CLIPS else k[1]): got[v] for k, v in want.items()
                 if k[0] == 'c' and got[v]}
        paras = {k[1] | XTREME_PARA: got[v] for k, v in want.items() if k[0] == 'p' and got[v]}
    import shutil
    shutil.rmtree(tmp, ignore_errors=True)
    print(f"{'The base game' if base else 'XL'}'s voices: {len(clips)} lines and {len(paras)} narration paragraphs in "
          f"the Remaster's Mandarin "
          f"({len(Mp.DOUBT)} to check by ear: {Mp.__name__}.DOUBT)")
    return clips, paras
