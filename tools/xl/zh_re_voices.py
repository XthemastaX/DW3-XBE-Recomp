r"""中文 RE's combat voices: the Remaster's Mandarin banks (the user's export: DW3RE_Voices\All\Chinese\Chinese, one
folder per bank, "NN <line> - take K.wav") with the takes the user picked (zh_re_voice_picks.py) into the slot pack's
voices folder, the files tools\xl\port_korean.py combat writes:
    voices\pv.bns + table.bin ("XLVD": the player voice table's dwords), fv.xwb / fv1.xwb / fv2.xwb (the CPU's 5 lines),
    gv.xwb (12 generic voices x 6), and the fuller CPU set for "All voice lines for CPU officers":
    voices\cpu\fv1.xwb / fv2.xwb (10 per officer) and cpu\gv.xwb (10 per generic voice), as build_cpu_voices.py
    py -3 zh_re_voices.py <DW3RE_Voices\All\Chinese\Chinese> <stock game folder> <pack folder>
The officers' banks by name (AV000 Zhao Yun .. AV038 Xiao Qiao, AV055 Fuxi, AV058 Nuwa), the generic voices the
Remaster's own (AV061-072, the user's choice). The picks were made by ear against the line the port plays in each
slot (with fix_slots' swaps for Zhao Yun, Zhang Fei and Lu Bu), so each slot takes its pick as it is.
Loudness (the user, 4 Dec: as loud as the Taiwanese disc's voices): each line is brought to the loudness (over its
voiced part: level) of the Taiwanese disc's line in the same slot (中文 PS2's built voices, lang\chinese_ps2\voices beside the pack, or the 4th
argument), its peaks held under full scale by a look-ahead limiter (the disc's voices are limited to full scale,
the Remaster's ~6 dB quieter, its True Musou lines ~8); a slot the disc has no line for takes the voice's median;
never turned down; resampled to 22050 Hz mono Xbox ADPCM."""
import os
import re
import struct
import subprocess
import sys
from multiprocessing import Pool

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'voices')]

SLOTS = ['Atk1', 'Atk2', 'Atk3', 'Special', 'Musou', 'TMusou', 'Dmg1', 'Dmg2', 'Dmg3', 'Defeat']
NUM = dict(zip(SLOTS, ['01', '02', '03', '04', '05', '06', '07', '08', '09', '10']))
FALL = {'Special': ['04', '05'], 'Musou': ['05', '11'], 'TMusou': ['06', '05']}
GV_LINES = ['Atk2', 'Atk3', 'Dmg1', 'Dmg2', 'Dmg3', 'Defeat']   # gv.xwb's 6 per voice
AI_SLOTS = (1, 2, 7, 8, 9)                                       # fv*.xwb's 5 per officer
GV = ['AV067', 'AV068', 'AV069', 'AV065', 'AV061', 'AV062', 'AV063', 'AV070', 'AV071', 'AV072', 'AV066', 'AV064']
GV_NAMES = ['Private', 'Major', 'Lady Guard', 'Sergeant', 'Warrior', 'Hero', 'Strategist', 'Nanman Troop',
            'Nanman Elite', 'Nanman Amazoness', 'Nanman Armor Troop', 'Nanman officers']
FMT = 0x56223   # Xbox ADPCM, mono, 22050 Hz


def load(path):
    ff = __import__('imageio_ffmpeg').get_ffmpeg_exe()
    r = subprocess.run([ff, '-v', 'error', '-i', path, '-ac', '1', '-ar', '22050', '-f', 's16le', '-'],
                       capture_output=True, check=True)
    return np.frombuffer(r.stdout, '<i2').astype(np.float64)


def pick_file(files, slot, p):
    """the file of a slot: p a take of its own line, 'NNtK', or None (the default)"""
    if isinstance(p, str):
        n, k = p.split('t')
        want = [f for f in files if f[:2] == n and (f.endswith(' - take %s.wav' % k) or ' - take ' not in f)]
    elif p:
        want = [f for f in files if f[:2] == NUM[slot] and f.endswith(' - take %d.wav' % p)]
    else:
        want = []
        for n in FALL.get(slot, [NUM[slot]]):
            want = [f for f in files if f[:2] == n]
            if want:
                break
    assert want, (slot, p, files[:3])
    return want[0]


CEIL = 30000.0


def limit(x, ceil=CEIL, w=110):
    """x with its peaks held under ceil: a gain that reaches each peak's need w samples (5 ms) before and after it
    (30 ms tried 16 Dec: single lines up to 5 dB quieter, so the user went back to 5 ms, 19 Dec)"""
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    need = np.minimum(1.0, ceil / np.maximum(np.abs(x), 1e-9))
    g = uniform_filter1d(minimum_filter1d(need, 2 * w + 1), w)
    return np.clip(x * g, -32000, 32000)


def level(a, fr=1102):
    """a line's loudness over its voiced part: the rms of its 50 ms frames within 20 dB of its loudest (the Taiwanese
    disc's True Musou lines are a third as long as the Remaster's: whole-file rms would count the pauses)"""
    n = len(a) // fr
    if n < 1:
        return float(np.sqrt(np.mean(np.asarray(a, np.float64) ** 2)) + 1e-9) if len(a) else 0.0
    e = np.sqrt(np.mean(np.asarray(a[:n * fr], np.float64).reshape(n, fr) ** 2, 1)) + 1e-9
    return float(np.sqrt(np.mean(e[e > e.max() * 0.1] ** 2)))


def loud(pcm, target, top=16.0):
    """pcm brought to the voiced loudness target (after the limiter), never turned down, at most top times"""
    rms = level
    g = max(1.0, min(top, target / rms(pcm)))
    for _ in range(8):
        y = limit(pcm * g)
        r = rms(y)
        if r >= target * 0.97 or g >= top:
            break
        g = min(top, g * target / r)
    return y


def encode(job):
    import xbox_adpcm
    pcm, target = job
    return xbox_adpcm.encode(loud(pcm, target) if target else limit(pcm))


def wbnd(clips, name):
    from port_korean import wbnd as W
    return W(clips, name)


def main(src, stock, pack, tw_voices=None):
    import ast
    import fix_slots
    import xbox_adpcm
    from port_korean import wbnd_entries, PV_TABLE
    import zh_re_voice_picks as P
    s = open(os.path.join(HERE, 'make_5th_unlocks.py'), encoding='utf-8').read()
    i = s.index('CHAR = [')
    names = ast.literal_eval(s[i + 7:s.index(']', i) + 1])
    norm = lambda t: re.sub(r'[^a-z]', '', t.lower())
    dirs = {norm(d[6:]): d for d in os.listdir(src) if d.startswith('AV') and int(d[2:5]) < 61}
    gdirs = {d[:5]: d for d in os.listdir(src) if d.startswith('AV')}
    S = os.path.join(stock, 'media', 'sounds')
    x = open(os.path.join(stock, 'default.xbe'), 'rb').read()
    rows = [struct.unpack_from('<2I', x, PV_TABLE - 0xC660 + 16 * c) for c in range(41)]
    pv_stock = open(os.path.join(S, 'pv.bns'), 'rb').read()
    gv_stock = wbnd_entries(open(os.path.join(S, 'gv.xwb'), 'rb').read())
    clips_gv = os.path.join(HERE, '..', 'voices', 'clips', 'gv')
    rms = lambda a: float(np.sqrt(np.mean(a ** 2)) + 1e-9)
    xdec = lambda d: np.asarray(xbox_adpcm.decode(d), np.float64).ravel()

    voices = []   # (kind, index, [10 pcm], [10 Japanese pcm or None])
    for c, name in enumerate(names):
        d = os.path.join(src, dirs[norm(name)])
        files = sorted(f for f in os.listdir(d) if f.endswith('.wav'))
        picks = P.OFFICERS.get(c, {})
        E = wbnd_entries(pv_stock, rows[c][0] * 2048)
        fixes = fix_slots.FIXES['O'].get(c, {})
        jp = [xdec(E[SLOTS.index(fixes.get(sl, sl))][1]) for sl in SLOTS]
        voices.append(('o', c, [load(os.path.join(d, pick_file(files, sl, picks.get(sl)))) for sl in SLOTS], jp))
    for v, av in enumerate(GV):
        d = os.path.join(src, gdirs[av])
        files = sorted(f for f in os.listdir(d) if f.endswith('.wav'))
        picks = P.GENERIC.get(v, {})
        jp = []
        for sl in SLOTS:
            clip = os.path.join(clips_gv, 'g%02d_%s.xadpcm' % (v, sl))
            jp.append(xdec(gv_stock[v * 6 + GV_LINES.index(sl)][1]) if sl in GV_LINES else
                      xdec(open(clip, 'rb').read()) if os.path.exists(clip) else None)
        voices.append(('g', v, [load(os.path.join(d, pick_file(files, sl, picks.get(sl)))) for sl in SLOTS], jp))

    # the Taiwanese disc's lines, slot for slot (中文 PS2's built voices: the same slots, chinese_labels applied)
    tw_voices = tw_voices or os.path.join(os.path.dirname(os.path.abspath(pack)), 'chinese_ps2', 'voices')
    tt = open(os.path.join(tw_voices, 'table.bin'), 'rb').read()
    tr = [struct.unpack_from('<2I', tt, 8 + 8 * k) for k in range(struct.unpack_from('<I', tt, 4)[0])]
    tpv = open(os.path.join(tw_voices, 'pv.bns'), 'rb').read()
    tgv = wbnd_entries(open(os.path.join(tw_voices, 'gv.xwb'), 'rb').read())
    tw = {('o', c): [xdec(e[1]) for e in wbnd_entries(tpv, tr[2 * c][1] * 2048)] for c in range(41)}
    for v in range(12):
        tw['g', v] = [xdec(tgv[v * 6 + GV_LINES.index(sl)][1]) if sl in GV_LINES else None for sl in SLOTS]

    jobs = []
    for kind, i, pcm, jp in voices:
        t = [level(x) if x is not None and len(x) > 100 else None for x in tw[kind, i]]
        mid = float(np.median([a / level(p) for a, p in zip(t, pcm) if a]))
        targets = [a if a else level(p) * mid for a, p in zip(t, pcm)]
        print(f'  {"officer" if kind == "o" else "generic"} {i:2d} {names[i] if kind == "o" else GV_NAMES[i]:18s}'
              f' +{20 * np.log10(max(1.0, mid)):.1f} dB (median)')
        jobs += [(p, a) for p, a in zip(pcm, targets)]
    with Pool() as p:
        enc = p.map(encode, jobs, chunksize=8)
    banks = [enc[10 * k:10 * k + 10] for k in range(41)]
    gens = [enc[10 * (41 + v):10 * (41 + v) + 10] for v in range(12)]

    d = os.path.join(pack, 'voices')
    os.makedirs(os.path.join(d, 'cpu'), exist_ok=True)
    pv, table = bytearray(), []
    for c in range(41):
        E = wbnd_entries(pv_stock, rows[c][0] * 2048)
        name = pv_stock[rows[c][0] * 2048 + 16:rows[c][0] * 2048 + 20]
        b = wbnd([(E[q][0], banks[c][q]) for q in range(10)], name)
        table += [(PV_TABLE + 16 * c, len(pv) // 2048), (PV_TABLE + 16 * c + 4, len(b))]
        pv += b + bytes(-len(b) % 2048)
    open(os.path.join(d, 'pv.bns'), 'wb').write(pv)
    open(os.path.join(d, 'table.bin'), 'wb').write(b'XLVD' + struct.pack('<I', len(table)) +
                                                   b''.join(struct.pack('<2I', *r) for r in table))
    for f, chars, name in (('fv.xwb', range(41), b'fv'), ('fv1.xwb', range(20), b'fv1'), ('fv2.xwb', range(20, 41), b'fv2')):
        fm = wbnd_entries(open(os.path.join(S, f), 'rb').read())[0][0]
        open(os.path.join(d, f), 'wb').write(wbnd([(fm, banks[c][q]) for c in chars for q in AI_SLOTS], name))
    for f, chars, name in (('fv1.xwb', range(20), b'fv1'), ('fv2.xwb', range(20, 41), b'fv2')):
        open(os.path.join(d, 'cpu', f), 'wb').write(wbnd([(FMT, banks[c][q]) for c in chars for q in range(10)], name))
    open(os.path.join(d, 'gv.xwb'), 'wb').write(
        wbnd([(gv_stock[v * 6][0], gens[v][SLOTS.index(sl)]) for v in range(12) for sl in GV_LINES], b'gv'))
    open(os.path.join(d, 'cpu', 'gv.xwb'), 'wb').write(
        wbnd([(gv_stock[v * 6][0], gens[v][q]) for v in range(12) for q in range(10)], b'gv'))
    print(f'中文 RE combat voices: 41 officers x 10 (pv.bns {len(pv) / 2 ** 20:.1f} MB), fv / fv1 / fv2, gv (12 x 6), '
          f'cpu\\fv1 / fv2 / gv (10 a voice) -> {d}')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main(*sys.argv[1:5])
