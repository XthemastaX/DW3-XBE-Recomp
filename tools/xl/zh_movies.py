r"""XL's movies with the Remaster's Mandarin for 中文 PS2 (lang\chinese_ps2\movie\<name>.xap: audio patches for the
overlay's English <name>U.XMV, served with the slot pack in the Japanese slot and VOCALS: JAPANESE, as the Korean
pack's: src/game/lang_korean.cpp).

The Remaster's MOVIE sound bank (Content\Sound\Windows\<language>\Stream\MOVIE.ubulk, the KTSR data; its header, the
KTSR asbin, is in DW3CE_RE-Windows.ucas, one per language) holds 133 clips of 8 channels (7.1, 48 kHz, Koei's KA1A,
decoded with vgmstream): three a movie, in movie order: two stems the three languages share (music, effects) and the
voice (nearly all in the centre channel), one per language; a last shared clip. Triples 1-52 are the base game's 18
stage movies, 55-130 XL's 26 voiced movies (M00_00 .. M19_01), each about half a second longer than the Xbox's.

Per XL movie: the stems and the English and Chinese voices folded to stereo at 44.1 kHz. The Remaster re-cut its
movies (a shot a little longer or shorter), so the English mix is laid on the Xbox's English track in stretches of
one lag each (piecewise: three bands' loudness, Viterbi with a cost for a change); the Chinese mix (the same stems,
the Chinese voice) is cut the same way, at the quietest point near each change, at the Xbox mix's loudness;
tools\xmv\audio_patch.make.

    py -3 zh_movies.py <Remaster's Content folder> <vgmstream-cli.exe> <out lang\chinese_ps2> [xl\runan]"""
import os
import struct
import subprocess
import sys
import tempfile
import wave

import numpy as np
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
import arch

# the MOVIE bank's header copies in DW3CE_RE-Windows.ucas (paired with each language's data by their clip offsets)
HEADERS = {'English': 12306936158, 'Chinese': 13789231454, 'Japanese': 14142824806}
HEADER_SIZE = 51536
XL_MOVIES = ['M00_00', 'M00_01', 'M01_00', 'M01_02', 'M05_00', 'M05_01', 'M07_00', 'M07_01', 'M07_02', 'M07_03',
             'M08_00', 'M08_01', 'M08_02', 'M11_00', 'M11_01', 'M11_02', 'M14_00', 'M14_01', 'M14_02', 'M15_00',
             'M15_01', 'M18_00', 'M18_01', 'M18_02', 'M19_00', 'M19_01']
XL_FIRST = 55   # (M00_00's triple: clips 55, 56 the stems, 57 the voice)
# the base game's 18 stage movies (the stock media\movie\<name>u.xmv, English), triples 1-54 in this order (中文 RE)
BASE_MOVIES = ['s00', 's01', 's05', 's07_op1', 's07_op2', 's08_op1', 's08_op2', 's08_op3', 's11_op1', 's11_op2',
               's14_op1', 's14_op2', 's15_op1', 's15_op2', 's18_op1', 's18_op2', 's19_op1', 's19_op2']
BASE_FIRST = 1
SWAPPED = {'s11_op1': 's11_op2', 's11_op2': 's11_op1'}   # (the Remaster's bank has these two the other way round:
# each movie's loudness against every triple, 3 Dec: s11_op1 0.76 at s11_op2's place, 0.45 at its own)


def base_clip(name):
    """a base movie's first clip in the MOVIE bank"""
    return BASE_FIRST + 3 * BASE_MOVIES.index(SWAPPED.get(name, name))
ALIASES = {'S00': 'M00_00'}
# the movies whose voice goes in line by line (a lag falling at a cut replayed the end of a line there; the others,
# heard and fine, stay cut with their stretches, the user 2 Dec)
LINE_BY_LINE = {'M07_02', 'M15_00'}   # (the overlay's s00u.xmv is XL's M00_00)
RATE = 44100


class Bank:
    def __init__(self, content, vgm, work):
        self.vgm, self.work = vgm, work
        ucas = os.path.join(content, 'Paks', 'DW3CE_RE-Windows.ucas')
        with open(ucas, 'rb') as f:
            for lang, off in HEADERS.items():
                d = os.path.join(work, lang)
                os.makedirs(d, exist_ok=True)
                f.seek(off)
                h = f.read(HEADER_SIZE)
                assert h[:8] == b'KTSR\x77\x7b\x48\x1a', (lang, h[:8])
                open(os.path.join(d, 'MOVIE.ktsl2asbin'), 'wb').write(h)
                src = os.path.join(content, 'Sound', 'Windows', lang, 'Stream', 'MOVIE.ubulk')
                dst = os.path.join(d, 'MOVIE.ktsl2stbin')
                if not os.path.exists(dst) or os.path.getsize(dst) != os.path.getsize(src):
                    with open(src, 'rb') as a, open(dst, 'wb') as b:
                        while True:
                            buf = a.read(1 << 24)
                            if not buf:
                                break
                            b.write(buf)

    def stereo(self, lang, clip):
        """clip of the language's bank, folded to stereo at 44.1 kHz, float"""
        t = os.path.join(self.work, f'clip_{lang}_{clip}.wav')
        r = subprocess.run([self.vgm, '-s', str(clip), '-o', t, os.path.join(self.work, lang, 'MOVIE.ktsl2asbin')],
                           capture_output=True)
        if r.returncode or not os.path.exists(t):
            raise RuntimeError(f'vgmstream: {lang} clip {clip}: {r.stderr[-300:]}')
        w = wave.open(t)
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, w.getnchannels()).astype(np.float32)
        rate = w.getframerate()
        w.close()
        os.remove(t)
        # 7.1 (FL FR FC LFE BL BR SL SR) to stereo: the centre and the surrounds at -3 dB, the LFE left out
        k = 0.7071
        L = a[:, 0] + k * a[:, 2] + k * a[:, 4] + k * a[:, 6]
        R = a[:, 1] + k * a[:, 2] + k * a[:, 5] + k * a[:, 7]
        st = np.stack([L, R], 1)
        g = np.gcd(rate, RATE)
        return signal.resample_poly(st, RATE // g, rate // g, axis=0).astype(np.float32)


BANDS = [(150, 600), (600, 2000), (2000, 6000)]
HOP = 441   # (100 frames a second)


def feats(x, rate=RATE):
    """three bands' log loudness, 100 a second, each normalised"""
    m = x.mean(1)
    out = []
    for lo, hi in BANDS:
        y = signal.sosfilt(signal.butter(4, [lo, hi], 'bandpass', fs=rate, output='sos'), m)
        n = len(y) // HOP * HOP
        e = np.log(1e-3 + np.sqrt((y[:n].reshape(-1, HOP) ** 2).mean(1)))
        out.append((e - e.mean()) / (e.std() + 1e-6))
    return np.stack(out, 1)


def piecewise(a, b, max_lag=300, win=150, penalty=300.0, anchors=()):
    """per frame of a, its lag into b (b[i + lag] ~ a[i]), constant in stretches (the Remaster re-cut the movies: a
    shot longer or shorter): Viterbi over the lags, a frame's score the features' agreement around it (a 1.5 s box),
    a change of lag costing penalty"""
    from scipy.ndimage import uniform_filter1d
    n = len(a)
    lags = np.arange(-max_lag, max_lag + 1)
    S = np.full((len(lags), n), -4.0)
    for k, L in enumerate(lags):
        lo, hi = max(0, -L), min(n, len(b) - L)
        if hi > lo:
            S[k, lo:hi] = -((a[lo:hi] - b[lo + L:hi + L]) ** 2).sum(1)
    S = uniform_filter1d(S, win, axis=1)
    for f0, f1, L in anchors:   # (frames of b whose lag is known: there only that lag, give or take 30 ms)
        o0, o1 = max(0, f0 - L), min(n, f1 - L)
        if o1 > o0:
            S[:, o0:o1] = np.where(np.abs(lags - L)[:, None] <= 3, S[:, o0:o1], -50.0)
    V = S[:, 0].copy()
    back = np.zeros((len(lags), n), np.int32)
    keep = np.arange(len(lags))
    for i in range(1, n):
        best = int(np.argmax(V))
        take = V[best] - penalty > V
        back[:, i] = np.where(take, best, keep)
        V = np.where(take, V[best] - penalty, V) + S[:, i]
    k = int(np.argmax(V))
    out = np.empty(n, np.int32)
    for i in range(n - 1, -1, -1):
        out[i] = lags[k]
        k = back[k, i]
    return out


def segments(lag, short=200):
    """[(first frame, end frame, lag)] with stretches under short frames (2 s: a fade, the Remaster's longer tail)
    taken into their neighbour"""
    seg = []
    for i, L in enumerate(lag):
        if seg and seg[-1][2] == L:
            seg[-1][1] = i + 1
        else:
            seg.append([i, i + 1, int(L)])
    changed = True
    while changed and len(seg) > 1:
        changed = False
        for k, (a, b, L) in enumerate(seg):
            if b - a < short:
                nb = k - 1 if k > 0 else k + 1
                seg[nb][0], seg[nb][1] = min(seg[nb][0], a), max(seg[nb][1], b)
                del seg[k]
                changed = True
                break
    return [tuple(x) for x in seg]


def xbox_track(path):
    import xmvlib
    x = xmvlib.parse(open(path, 'rb').read())
    fmt, ch, rate, bits, _ = x['tracks'][0]
    pcm = xmvlib.ima_decode(b''.join(p['adata'][0] for p in x['packets']), ch).astype(np.float32)
    return rate, pcm


def lines(v, gap=0.45, pad=0.08):
    """[(first, end sample)] the spoken lines of a voice stem: its loudness over -45 dB of its peak, gaps under
    gap s joined, pad s either side"""
    e = np.abs(v).mean(1)
    n = len(e) // HOP * HOP
    f = e[:n].reshape(-1, HOP).max(1)
    on = f > f.max() * 10 ** (-45 / 20)
    out = []
    i = 0
    while i < len(on):
        if on[i]:
            j = i
            while j < len(on) and on[j]:
                j += 1
            if out and i - out[-1][1] < gap * 100:
                out[-1][1] = j
            else:
                out.append([i, j])
            i = j
        else:
            i += 1
    p = int(pad * 100)
    return [(max(0, a - p) * HOP, min(len(v), (b + p) * HOP)) for a, b in out]


def speech(x, lo=300, hi=3400):
    """the speech band's log loudness, 100 a second"""
    y = signal.sosfilt(signal.butter(4, [lo, hi], 'bandpass', fs=RATE, output='sos'), x.mean(1))
    n = len(y) // HOP * HOP
    return np.log(1e-2 + np.sqrt((y[:n].reshape(-1, HOP) ** 2).mean(1)))


def english_lags(ven, xb, search=200, good=0.75):
    """[(first, end frame of the Remaster's English voice, lag frames)]: each English phrase found in the Xbox's
    English track by its speech-band loudness (the same recordings; correlation >= good only)"""
    ev, ex = speech(ven), speech(xb)
    out = []
    for u0, u1 in lines(ven, gap=0.2, pad=0.05):
        a, b = u0 // HOP, min(len(ev), u1 // HOP, u0 // HOP + 250)   # (a long phrase by its first 2.5 s)
        if b - a < 20:
            continue
        v = ev[a:b] - ev[a:b].mean()
        best = (-1.0, 0)
        for L in range(-search, search + 1):
            x0, x1 = a - L, b - L
            if x0 < 0 or x1 > len(ex):
                continue
            w = ex[x0:x1] - ex[x0:x1].mean()
            c = float(np.dot(v, w) / (np.linalg.norm(v) * np.linalg.norm(w) + 1e-9))
            if c > best[0]:
                best = (c, L)
        if best[0] >= good:
            out.append((a, u1 // HOP, best[1]))
    return out


def lay_cut(x, seg, out_len, replay=True, reach=44100):
    """x laid on the Xbox's timeline in seg's stretches, each change of lag at x's quietest point within reach
    samples of it, a 20 ms crossfade. replay False (the effects): a lag falling never plays x's sound again (the
    Xbox's shot is the longer: silence for the difference), a lag rising skips x where it is quietest"""
    loud = np.abs(x).mean(1)
    csum = np.concatenate([[0.0], np.cumsum(loud, dtype=np.float64)])
    at = lambda i: loud[min(len(loud) - 1, max(0, i))]
    span = lambda i, j: csum[min(len(loud), max(0, j))] - csum[min(len(loud), max(0, i))]
    out = np.zeros((out_len, 2), np.float32)
    cuts = [0]
    for (a, b, L), (a2, b2, L2) in zip(seg, seg[1:]):
        c = b * HOP
        lo, hi = max(cuts[-1] + HOP, c - reach), min(out_len - HOP, c + reach)
        if hi > lo:
            idx = np.arange(lo, hi, HOP)
            if replay:
                q = [at(i + L * HOP) + at(i + L2 * HOP) for i in idx]
            elif L2 < L:   # (x pauses there)
                q = [at(i + L * HOP) for i in idx]
            else:   # (the sound skipped: x from i + L to i + L2)
                q = [span(i + L * HOP, i + L2 * HOP) / max(1, (L2 - L) * HOP) + at(i + L * HOP) for i in idx]
            c = int(idx[int(np.argmin(q))])
        cuts.append(c)
    cuts.append(out_len)
    fade = 882
    for k_, (a, b, L) in enumerate(seg):
        s0, s1 = cuts[k_], cuts[k_ + 1]
        if not replay and k_ and L < seg[k_ - 1][2]:
            s0 = min(s1, s0 + (seg[k_ - 1][2] - L) * HOP)   # (the silence: x resumes where it stopped)
        lo = max(0, s0 - (fade if k_ else 0))
        piece = np.zeros((s1 - lo, 2), np.float32)
        src0 = lo + L * HOP
        a_ = max(0, src0)
        m = min(len(x), src0 + (s1 - lo)) - a_
        if m > 0:
            piece[a_ - src0:a_ - src0 + m] = x[a_:a_ + m]
        if k_ and len(piece) >= fade:
            w = np.linspace(0, 1, fade, dtype=np.float32)[:, None]
            out[lo:lo + fade] = out[lo:lo + fade] * (1 - w) + piece[:fade] * w
            out[lo + fade:s1] = piece[fade:]
        else:
            out[lo:s1] = piece
    return out, cuts


def base_movie(bank, en_xmv, out_xap, k):
    r"""a base stage movie's Mandarin patch, each stem laid on its own: the Remaster plays these a little faster than
    the Xbox (its lag drifts by up to a second a minute) and re-cut some shots, so a mix cut in stretches replayed a
    bit of sound at nearly every change (the user, 4 Dec: lines stuttering, effects twice). The music in stretches as
    XL's; the effects in stretches that never replay; the Chinese voice line by line, never cut, each line at the lag
    of the English phrase it starts on (found in the Xbox's English track), else its stretch's"""
    import audio_patch
    bgm, se = bank.stereo('English', k), bank.stereo('English', k + 1)
    ven, vzh = bank.stereo('English', k + 2), bank.stereo('Chinese', k + 2)
    n = max(len(bgm), len(se), len(ven), len(vzh))
    pad = lambda a: np.vstack([a, np.zeros((n - len(a), 2), np.float32)])
    bgm, se, ven, vzh = pad(bgm), pad(se), pad(ven), pad(vzh)
    en = bgm + se + ven
    rate, xb = xbox_track(en_xmv)
    assert rate == RATE, rate
    eng = english_lags(ven, xb)
    seg = segments(piecewise(feats(xb), feats(en), max_lag=200, anchors=eng))
    out, cuts = lay_cut(bgm, seg, len(xb))
    out += lay_cut(se, seg, len(xb), replay=False)[0]
    seg_src = [(cuts[i] + L * HOP, cuts[i + 1] + L * HOP, L) for i, (a, b, L) in enumerate(seg)]
    placed_end, placed = 0, []
    for u0, u1 in lines(vzh, gap=0.12):
        f0 = u0 // HOP
        # the English phrase under the line's start (or the nearest within 1.5 s)
        near = [(0 if a <= f0 < b else min(abs(f0 - a), abs(f0 - b)), L) for a, b, L in eng]
        near = [x for x in near if x[0] <= 150]
        if near:
            L = min(near)[1]
        else:
            L = next((L for c0, c1, L in seg_src if c0 <= u0 < c1), seg[-1][2])
        at = max(u0 - L * HOP, placed_end)
        m = min(u1 - u0, len(out) - at)
        if m > 0:
            out[at:at + m] += vzh[u0:u0 + m]
            placed_end = at + m
            placed.append((round(at / RATE, 2), round(L / 100, 2)))
    ref = lay_cut(en, seg, len(xb))[0]
    g = np.sqrt((xb ** 2).mean() / max(1e-9, (ref ** 2).mean()))
    out *= g
    peak = np.abs(out).max()
    if peak > 32000:
        out *= 32000 / peak
    open(out_xap, 'wb').write(audio_patch.make(open(en_xmv, 'rb').read(), RATE, out.astype(np.int16)))
    return [(round(c / RATE, 2), round(L / 100, 2)) for c, (a, b, L) in zip(cuts, seg)], placed


def movie(bank, name, en_xmv, out_xap, k=None):
    """one movie's Mandarin patch (XL's by name, or the triple from clip k); returns its segments [(start s, lag s)]"""
    import audio_patch
    if k is None:
        k = XL_FIRST + 3 * XL_MOVIES.index(name)
    bgm, se = bank.stereo('English', k), bank.stereo('English', k + 1)
    ven, vzh = bank.stereo('English', k + 2), bank.stereo('Chinese', k + 2)
    n = max(len(bgm), len(se), len(ven), len(vzh))
    pad = lambda a: np.vstack([a, np.zeros((n - len(a), 2), np.float32)])
    bgm, se, ven, vzh = pad(bgm), pad(se), pad(ven), pad(vzh)
    by_line = name in LINE_BY_LINE
    en, me = bgm + se + ven, (bgm + se if by_line else bgm + se + vzh)
    rate, xb = xbox_track(en_xmv)
    assert rate == RATE, rate
    seg = segments(piecewise(feats(xb), feats(en)))
    # each stretch of the Xbox's movie from the Chinese mix at its lag; a change of lag at the quietest point within
    # 0.3 s of it (the voices' loudness, both stretches'), a 20 ms crossfade
    loud = np.abs(vzh).mean(1) + np.abs(ven).mean(1)
    out = np.zeros((len(xb), 2), np.float32)
    cuts = [0]
    for (a, b, L), (a2, b2, L2) in zip(seg, seg[1:]):
        c = b * HOP
        lo, hi = max(cuts[-1] + HOP, c - 13230), min(len(xb) - HOP, c + 13230)
        if hi > lo:
            idx = np.arange(lo, hi, 441)
            q = [loud[min(len(loud) - 1, max(0, i + L * HOP))] + loud[min(len(loud) - 1, max(0, i + L2 * HOP))] for i in idx]
            c = int(idx[int(np.argmin(q))])
        cuts.append(c)
    cuts.append(len(xb))
    fade = 882
    for k_, (a, b, L) in enumerate(seg):
        s0, s1 = cuts[k_], cuts[k_ + 1]
        lo = max(0, s0 - (fade if k_ else 0))
        piece = np.zeros((s1 - lo, 2), np.float32)
        src0 = lo + L * HOP
        a_ = max(0, src0)
        m = min(len(me), src0 + (s1 - lo)) - a_
        if m > 0:
            piece[a_ - src0:a_ - src0 + m] = me[a_:a_ + m]
        if k_:
            w = np.linspace(0, 1, fade, dtype=np.float32)[:, None]
            out[lo:lo + fade] = out[lo:lo + fade] * (1 - w) + piece[:fade] * w
            out[lo + fade:s1] = piece[fade:]
        else:
            out[lo:s1] = piece
    # the Chinese voice line by line, never cut: each line where its stretch's lag puts its start (a lag falling at a
    # cut replayed a line's end: M07_02 at 10.4 s, M15_00 at 25.35 s, the user 2 Dec); a line that would run into the
    # one before it after it
    cut_src = [(cuts[k_] + L * HOP, cuts[k_ + 1] + L * HOP, L) for k_, (a, b, L) in enumerate(seg)]
    placed_end = 0
    for u0, u1 in (lines(vzh) if by_line else []):
        L = next((L for c0, c1, L in cut_src if c0 <= u0 < c1), None)
        if L is None:
            L = min(cut_src, key=lambda c: min(abs(u0 - c[0]), abs(u0 - c[1])))[2]
        at = max(u0 - L * HOP, placed_end)
        m = min(u1 - u0, len(out) - at)
        if m > 0:
            out[at:at + m] += vzh[u0:u0 + m]
            placed_end = at + m
    # the Xbox mix's loudness (the English mix laid the same way, against it)
    ref = np.zeros_like(out)
    for k_, (a, b, L) in enumerate(seg):
        s0, s1 = cuts[k_], cuts[k_ + 1]
        src0 = s0 + L * HOP
        a_ = max(0, src0)
        m = min(len(en), src0 + (s1 - s0)) - a_
        if m > 0:
            ref[s0 + a_ - src0:s0 + a_ - src0 + m] = en[a_:a_ + m]
    g = np.sqrt((xb ** 2).mean() / max(1e-9, (ref ** 2).mean()))
    out *= g
    peak = np.abs(out).max()
    if peak > 32000:
        out *= 32000 / peak
    open(out_xap, 'wb').write(audio_patch.make(open(en_xmv, 'rb').read(), RATE, out.astype(np.int16)))
    return [(round(c / RATE, 2), round(L / 100, 2)) for c, (a, b, L) in zip(cuts, seg)]


def main(content, vgm, out, runan=arch.RUNAN):
    mv = os.path.join(runan, 'movie')
    dst = os.path.join(out, 'movie')
    os.makedirs(dst, exist_ok=True)
    work = tempfile.mkdtemp(prefix='zh_movies_')
    bank = Bank(content, vgm, work)
    made = 0
    for f in sorted(os.listdir(mv)):
        if not f.upper().endswith('U.XMV'):
            continue
        name = f[:-5].upper()
        src = ALIASES.get(name, name)
        if src not in XL_MOVIES:
            continue
        seg = movie(bank, src, os.path.join(mv, f), os.path.join(dst, f[:-5] + '.xap'))
        print(f'  movie {f[:-5]}: Mandarin, stretches (from s, lag s) {seg}', flush=True)
        made += 1
    print(f"XL's movies: {made} with the Remaster's Mandarin")
    import shutil
    shutil.rmtree(work, ignore_errors=True)


def base(content, vgm, out, stock=arch.XBOX, only=None):
    r"""中文 RE: the base game's stage movies with the Remaster's Mandarin (base_movie\<name>.xap, for the stock
    English <name>u.xmv, as the 中文 PS2 pack's Taiwanese ones)"""
    mv = os.path.join(stock, 'media', 'movie')
    dst = os.path.join(out, 'base_movie')
    os.makedirs(dst, exist_ok=True)
    work = tempfile.mkdtemp(prefix='zh_movies_')
    bank = Bank(content, vgm, work)
    for name in BASE_MOVIES:
        if only and name not in only:
            continue
        seg, placed = base_movie(bank, os.path.join(mv, name + 'u.xmv'), os.path.join(dst, name + '.xap'),
                                 base_clip(name))
        print(f'  base movie {name}: Mandarin, stretches (from s, lag s) {seg}; lines (at s, lag s) {placed}',
              flush=True)
    print(f"base movies: {len([n for n in BASE_MOVIES if not only or n in only])} with the Remaster's Mandarin")
    import shutil
    shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == '--base':
        base(a[1], a[2], a[3], a[4] if len(a) > 4 else arch.XBOX, a[5:] or None)
    else:
        main(a[0], a[1], a[2], a[3] if len(a) > 3 else arch.RUNAN)
