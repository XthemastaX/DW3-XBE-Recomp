r"""XL's own banks in Traditional Chinese for 中文 PS2: lang\chinese_ps2\xlm\xl (text.ovl, text.txt: XL's overlay files
with Chinese pictures, src/game/xl_mode.cpp serves them while the pack is in the Japanese slot, as the Korean pack's)
and the other sides' stage splashes (xlm\splash_*.bin, src/game/xl_ru_nan.cpp reads them through XlRunanFile).

port_japanese_xl.overlay_runs makes the Japanese / Korean packs' from a disc in the language; there is no Chinese XL
disc, so it runs on ZhArchive: the Japanese XL disc's banks with each picture XL translated put to Chinese:
    1. a picture XL copied from the base game (the same pixels on Moushouden's base disc, LINKDATA): the Taiwanese
       disc's picture at that file and place (191 of them: the battle-end banners, loading titles, stage names, score
       words, the base Challenge courses; all the same size and format);
    2. XL's own, drawn in Chinese over the Japanese (tools\xl\zh_xl_pictures.word): the stage splashes (stage name and
       year; their soft copy blurred from it as the Japanese one is), the battle-end banners' glows (from the
       Taiwanese banner, as XL blurs its own), the loading titles of XL's stages and courses, the Challenge menu's XL
       courses (the Remaster's names and descriptions), the stage select's XL stage names and XL's four scenarios
       (the disc's 軍劇本 with the name drawn);
    3. the pictures tools\xl\zh_xl_pictures.py already drew as files (the same picture in a bank);
    4. any other: the US one (English, never Japanese).
The title is Moushouden's (真・三國無双2 猛将伝: the user, 2 Dec)."""
import hashlib
import os
import struct
import sys

import numpy as np
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
import zh_xl_pictures as Z

# the stage names: the Taiwanese disc's for the base stages (its stage select), the Remaster's for XL's
TW_STAGES = ['黃巾之亂', '虎牢關之戰', '孫堅跨江擊劉表', '宛城之戰', '吳郡攻略戰', '官渡之戰', '關羽千里走單騎', '長坂之戰',
             '赤壁之戰', '成都攻略戰', '潼關之戰', '合肥之戰', '樊城之戰', '定軍山之戰', '夷陵之戰', '南蠻平定戰', '街亭之戰',
             '石亭謀略戰', '合肥新城包圍戰', '五丈原之戰', '聚落拯救戰', '山賊討伐戰', '海盜擊退戰']
XL_STAGES = ['汝南之戰', '貂蟬千里行', '石亭之戰', '擊退吳水軍', '南蠻平定戰']
# 2025's splashes (each entry: picture 0 the stage's, 1 the words soft, 2 the words): the sharp picture's number ->
# (stage, year), as the Japanese pictures read
SPLASHES = {
    2: ('汝南之戰', '中平元年'), 5: ('汝南之戰', '建興十五年'), 8: ('虎牢關之戰', '初平二年'),
    11: ('虎牢關之戰', '初平二年'), 14: ('虎牢關之戰', '建興八年'), 17: ('孫堅跨江擊劉表', '建安五年'),
    20: ('宛城之戰', '建安十年'), 23: ('吳郡攻略戰', '建興九年'), 26: ('官渡之戰', '建安五年'), 29: ('官渡之戰', '建安五年'),
    32: ('貂蟬千里行', '建安二十年'), 35: ('貂蟬千里行', '建安二十年'), 38: ('長坂之戰', '建安十三年'),
    41: ('長坂之戰', '建安十三年'), 44: ('長坂之戰', '建安二年'), 47: ('長坂之戰', '建興四年'), 50: ('赤壁之戰', '建安二十年'),
    53: ('赤壁之戰', '建安二十年'), 56: ('赤壁之戰', '建安七年'), 59: ('赤壁之戰', '建興四年'), 62: ('成都攻略戰', '建興三年'),
    65: ('潼關之戰', '建安十五年'), 68: ('合肥之戰', '建安十年'), 71: ('合肥之戰', '建安十八年'), 74: ('合肥之戰', '建興十二年'),
    77: ('樊城之戰', '建安十五年'), 80: ('定軍山之戰', '建安十五年'), 83: ('夷陵之戰', '建安十七年'),
    86: ('夷陵之戰', '建安十五年'), 89: ('夷陵之戰', '建興八年'), 92: ('南蠻平定戰', '建安二十年'), 95: ('南蠻平定戰', '建興元年'),
    98: ('街亭之戰', '建安二十二年'), 101: ('石亭之戰', '建興九年'), 104: ('合肥新城包圍戰', '建安十六年'),
    107: ('合肥新城包圍戰', '建興十二年'), 110: ('合肥新城包圍戰', '建興十五年'), 113: ('五丈原之戰', '建安十九年'),
    116: ('五丈原之戰', '建安二十四年'), 119: ('聚落拯救戰', '初平二年'), 122: ('山賊討伐戰', '建安七年'),
    125: ('擊退吳水軍', '建興三年'),
}
# 2038's loading titles XL added (25-28 its courses, spaced as the Japanese; 30-34 its stages)
LOADING = {25: '疾　馳', 26: '流　星', 27: '連　擊', 28: '統　一', 30: '汝南之戰', 31: '貂蟬千里行', 32: '石亭之戰',
           33: '擊退吳水軍'}
# loading titles the disc has: XL's Nanman Campaign (34) is the base stage's, the same name in English (Moushouden
# renamed it 南蛮の戦い): the disc's 南蠻平定戰 (2038 #15)
LOADING_AS = {34: 15}
# the Challenge menu's XL courses (2027 tim2 file 8, 416 x 256, a 64-high row each: the name, Moushouden's English
# label kept, the description): the Remaster's (ETermID 249-256)
COURSES = [('疾馳', '比賽到達目的地的速度'), ('流星', '比賽擊敗敵人的數量'), ('連擊', '比賽連招的華麗程度'),
           ('統一', '比賽疾馳、流星、連擊的綜合得分')]
# the stage select's XL rows (2024 tim2 file 9, 304 x 48 a row) and XL's scenarios (file 11 rows 18-21)
# (row 4, the Nanman Campaign: the disc's own row, its map 15: the same name in English, only Moushouden renamed it;
# the Bandits' and Rogue Fortress', which its stage select hasn't, its results list's: tw_base.results_rows)
XL_ROWS = ['汝南之戰', '貂蟬千里行', '石亭之戰', '擊退吳水軍', ('disc', 15), ('results', 0), ('results', 1)]
XL_SCENARIOS = ['貂蟬', '呂布', '孟獲', '祝融']
# 2036 0-79: each force's victory, then defeat banner (the glow, then the words), in this order
FORCES = ['討伐軍', '聯合軍', '魏軍', '吳軍', '蜀軍', '黃巾黨', '南蠻軍', '曹操軍', '孫堅軍', '孫策軍', '孫權軍', '劉備軍',
          '關羽軍', '董卓軍', '袁紹軍', '張繡軍', '劉表軍', '劉璋軍', '呂布軍', '貂蟬軍']
# 2036's XL course end banners (速駆終了 ...: the glow, then the words), the Remaster's course names
CHALLENGE_ENDS = {173: '疾馳', 175: '流星', 177: '連擊', 179: '統一'}
KEEP_JP = {(2022, 1)}   # (the title: Moushouden's)


def tim2_files(d):
    import port_japanese_xl as PX
    return PX.tim2_files(d)


def rgba(t):
    return Z.Pic(t).rgba()


def put_all(t, a):
    P = Z.Pic(t)
    P.put((0, 0, P.h, P.w), a)
    return bytes(P.t)


def bands(m, gap=1):
    r = np.nonzero(m)[0]
    out = []
    if not len(r):
        return out
    s = p = r[0]
    for v in r[1:]:
        if v > p + gap:
            out.append((int(s), int(p) + 1))
            s = v
        p = v
    out.append((int(s), int(p) + 1))
    return out


# ---- drawn ----------------------------------------------------------------------------------------------------------
def splash(t, stage, year):
    """a splash's words: the stage name in the Japanese name's rows (its reading above it gone), the year at the
    Japanese year's right end"""
    a = rgba(t)
    b = bands(a[..., 3].max(1) > 0.2, 2)
    big = max(b, key=lambda r: r[1] - r[0])
    yb = b[-1]
    reading = [r for r in b if r[1] <= big[0]]
    xs = np.nonzero(a[big[0]:big[1], :, 3].max(0) > 0.2)[0]
    ys = np.nonzero(a[yb[0]:yb[1], :, 3].max(0) > 0.2)[0]
    Z.word(a, (big[0] - 2, 0, big[1] + 2, a.shape[1]), stage, align='left', left_x=int(xs[0]), italic=0.15)
    Z.word(a, (yb[0] - 2, max(0, int(ys[0]) - 40), yb[1] + 2, min(a.shape[1], int(ys[-1]) + 3)), year, align='right',
           italic=0.15)
    for r in reading:
        a[r[0]:r[1]] = 0
    return put_all(t, a)


def ink(a):
    """a picture's letters: its alpha, or on an opaque plate its bright pixels"""
    if (a[..., 3] > 0.5).mean() < 0.6:
        return a[..., 3]
    L = a[..., :3] @ np.array([0.3, 0.59, 0.11], np.float32)
    return a[..., 3] * np.clip((L - 0.35) / 0.3, 0, 1)


def soft_fit(sharp, soft):
    """(sigma, gain, colour, lit): soft as the sharp one's letters blurred, times gain, in one colour: in its alpha,
    or (lit: an opaque glow over black, the battle-end banners') in its brightness"""
    lit = (soft[..., 3] > 0.95).mean() > 0.9
    if lit:
        peak = soft[..., :3].reshape(-1, 3)[np.argmax(soft[..., :3].sum(-1))]
        ta = (soft[..., :3] @ peak) / max(1e-6, float(peak @ peak))
    else:
        ta = soft[..., 3]
    sa = ink(sharp)
    best = None
    for s in np.arange(0.5, 12.01, 0.5):
        g = ndimage.gaussian_filter(sa, s)
        k = float((g * ta).sum() / max(1e-6, (g * g).sum()))
        e = float(((np.clip(g * k, 0, 1) - ta) ** 2).sum())
        if best is None or e < best[0]:
            best = (e, s, k)
    if lit:
        colour = peak
    else:
        w = ta[..., None]
        colour = (soft[..., :3] * w).sum((0, 1)) / max(1e-6, w.sum())
    return best[1], best[2], colour, lit


def soft(t_soft_jp, t_sharp_jp, t_sharp_zh):
    """the soft copy of a Chinese picture, blurred as the Japanese soft one is from its sharp one"""
    s, k, c, lit = soft_fit(rgba(t_sharp_jp), rgba(t_soft_jp))
    z = rgba(t_sharp_zh)
    g = np.clip(ndimage.gaussian_filter(ink(z), s) * k, 0, 1)
    a = np.zeros_like(z)
    if lit:
        a[..., :3] = c * g[..., None]
        a[..., 3] = 1
    else:
        a[..., 3] = g
        a[..., :3] = c
    return put_all(t_soft_jp, a)


def loading(t, s, clean):
    """a loading title: the stage or course in dark letters on the light band, right-aligned as the Japanese, on the
    band as it is without words (clean: the pictures' median; inpainting left the old letters' tops)"""
    a = rgba(t)
    H, W = a.shape[:2]
    m = np.abs(a - clean).sum(-1) > 0.15
    m[:64] = False   # (the band: its top half is the same in every picture)
    ys, xs = np.nonzero(m)
    y0, y1, x1 = int(ys.min()), int(ys.max()) + 1, int(xs.max()) + 1
    big = np.concatenate([clean.copy(), a], 0)   # (the Japanese letters below: their colours)
    Z.word(big, (y0 - 1, 0, y1 + 1, x1), s, plate=True, dark=True, align='right', italic=0.2, edge=0,
           ink=(y0, y1), style=(H + y0 - 1, 0, H + y1 + 1, x1))
    return put_all(t, big[:H])


def banner(t, s):
    """a battle-end banner's words (256 x 64)"""
    a = rgba(t)
    plate = bool((a[[0, -1]][..., 3] > 0.5).mean() > 0.5)
    Z.word(a, (0, 0, a.shape[0], a.shape[1]), s, plate=plate)
    return put_all(t, a)


def courses(t):
    """the Challenge menu's XL course rows (416 x 256): each name and description the Remaster's"""
    a = rgba(t)
    for r, (name, desc) in enumerate(COURSES):
        y = 64 * r
        Z.word(a, (y + 18, 0, y + 64, 146), name)
        Z.word(a, (y + 2, 146, y + 40, a.shape[1]), desc, align='left', keep_ink_box=False)
    return put_all(t, a)


def stage_rows(t, tw9, results):
    """2024 file 9 (the stage select's names, 48 a row, a reading over each): XL's rows in Chinese (tw9: the
    Taiwanese stage select's names, the menus' 1270 file 9, RGBA)"""
    a = rgba(t)
    for r, s in enumerate(XL_ROWS):
        y = 48 * r
        if y + 48 > a.shape[0]:
            break
        if isinstance(s, tuple):
            a[y:y + 48] = tw9[48 * s[1]:48 * s[1] + 48, :a.shape[1]] if s[0] == 'disc' else results[s[1]][:, :a.shape[1]]
            continue
        a[y:y + 15] = 0   # (the reading)
        Z.word(a, (y + 15, 0, y + 48, a.shape[1]), s, ink=(y + 16, y + 46))
    return put_all(t, a)


def scenarios(t_jp, tw1270):
    """2024 file 11 (184 x 704, 22 rows of 32: the scenarios, ...軍シナリオ): the Taiwanese disc's 18 (...軍劇本, its
    1270 file 11) and XL's four as its 曹操軍劇本 row with the name drawn in, in the Japanese picture's palette"""
    import port_japanese_xl as PX
    o, n = PX.tim2_files(tw1270)[11]
    tw = rgba(tw1270[o:o + n])
    a = rgba(t_jp)
    assert tw.shape[:2] == (576, 184) and a.shape[:2] == (704, 184), (tw.shape, a.shape)
    a[:] = 0
    a[:576] = tw
    row = tw[7 * 32:8 * 32]   # (曹操軍劇本)
    for k, name in enumerate(XL_SCENARIOS):
        y = 576 + 32 * k
        a[y:y + 32] = row
        Z.word(a, (y, 4, y + 32, 72), name, align='left')   # (軍's letters from x 75, its glow a little before)
    return put_all(t_jp, a)


# ---- the archive -----------------------------------------------------------------------------------------------------
class ZhArchive:
    """the Japanese XL disc's archive (port_japanese_xl.JpArchive) with XL's translated pictures put to Chinese"""

    def __init__(self, J, U, pictures, report):
        self.J, self.U, self.map, self.T = J, U, J.map, getattr(J, 'T', None)
        self.pictures = pictures   # (bank, tim2 file) -> the Chinese file
        self.report = report
        self.cache = {}

    def __len__(self):
        return len(self.U)

    def entry(self, i):
        return self.J.entry(i)

    def head(self, i, n=64):
        return self.get(i)[:n]

    def get(self, i):
        if i in self.cache:
            return self.cache[i]
        b = self.J.get(i)
        if i in self.map and b.find(b'TIM2') >= 0:
            a = self.U.get(i)
            b = bytearray(b)
            pa, pb = tim2_files(a), tim2_files(bytes(b))
            for n, (ob, nb) in enumerate(pb):
                z = self.pictures.get((i, n))
                if z is not None and len(z) == nb:
                    b[ob:ob + nb] = z
                elif (i, n) in KEEP_JP:
                    pass
                elif len(pa) == len(pb) and pa[n][1] == nb and a[pa[n][0]:pa[n][0] + nb] != bytes(b[ob:ob + nb]):
                    b[ob:ob + nb] = a[pa[n][0]:pa[n][0] + nb]   # (untranslated: the US picture, not Japanese)
                    self.report.append((i, n))
            b = bytes(b)
        self.cache[i] = b
        return b


def chinese_pictures(J, U, jb, tb, files_jp, files_zh):
    """(bank, tim2 file) -> the Chinese file, for every XL picture the Japanese disc translated"""
    import port_german as PG
    import tim2
    key = lambda t: hashlib.md5(tim2.decode(t).tobytes()).hexdigest()
    base = {}
    for i in range(2074):
        try:
            d = jb.get(i)
        except Exception:
            continue
        if d.find(b'TIM2') < 0:
            continue
        for k, (o, n) in enumerate(PG.tim2_pictures(d)):
            try:
                base.setdefault(key(d[o:o + n]), (i, k))
            except Exception:
                pass
    drawn = {}   # (the files zh_xl_pictures drew: the same picture in a bank)
    for name in files_zh:
        jp, zh = files_jp.get(name), files_zh[name]
        if jp and len(jp) == len(zh):
            drawn[jp[16:]] = zh
    out, count = {}, {'taiwanese': 0, 'drawn': 0, 'files': 0}
    jp_pics = {}
    for i in range(len(U)):
        if i not in J.map or U.T[i][2] <= 64:
            continue
        a = U.get(i)
        if a.find(b'TIM2') < 0:
            continue
        b = J.get(i)
        if a == b:
            continue
        pa, pb = tim2_files(a), tim2_files(b)
        for n, (ob, nb) in enumerate(pb):
            y = b[ob:ob + nb]
            jp_pics[(i, n)] = y
            if len(pa) != len(pb) or pa[n][1] != nb or a[pa[n][0]:pa[n][0] + nb] == y:
                continue
            try:
                hit = base.get(key(y))
            except Exception:
                hit = None
            if hit:
                d = tb.get(hit[0])
                o, m = PG.tim2_pictures(d)[hit[1]]
                if m == nb and d[o + 16:o + 48] == y[16:48]:
                    out[(i, n)] = d[o:o + m]
                    count['taiwanese'] += 1
                    continue
            if y[16:] in drawn:
                out[(i, n)] = y[:16] + drawn[y[16:]][16:]
                count['files'] += 1
    # drawn: splashes, loading titles, glows, the stage select's, the courses
    for n, (stage, year) in SPLASHES.items():
        z = splash(jp_pics[(2025, n)], stage, year)
        out[(2025, n)] = z
        out[(2025, n - 1)] = soft(jp_pics[(2025, n - 1)], jp_pics[(2025, n)], z)
        count['drawn'] += 2
    clean = np.median(np.stack([rgba(jp_pics[(2038, n)]) for n in range(35) if (2038, n) in jp_pics]), 0)
    for n, s in LOADING.items():
        out[(2038, n)] = loading(jp_pics[(2038, n)], s, clean)
        count['drawn'] += 1
    for n, k in LOADING_AS.items():
        if (2038, k) in out and len(out[(2038, k)]) == len(jp_pics[(2038, n)]):
            out[(2038, n)] = out[(2038, k)]
    for n in range(0, 80, 2):   # the forces' victory / defeat banners
        words = FORCES[(n // 2) % 20] + ('勝利' if n < 40 else '敗北')
        out[(2036, n + 1)] = banner(jp_pics[(2036, n + 1)], words)
        out.pop((2036, n), None)
        count['drawn'] += 1
    for n, name in CHALLENGE_ENDS.items():   # XL's courses' end banners, as the disc's 斬　結束 / 速　結束
        out[(2036, n)] = banner(jp_pics[(2036, n)], name + '　結束')
        out.pop((2036, n - 1), None)
        count['drawn'] += 1
    for (i, n), y in sorted(jp_pics.items()):   # the battle-end banners' glows: from the Taiwanese banner beside
        if i == 2036 and (i, n) not in out and (i, n + 1) in out and len(jp_pics.get((i, n + 1), b'')) == len(y):
            out[(i, n)] = soft(y, jp_pics[(i, n + 1)], out[(i, n + 1)])
            count['drawn'] += 1
    b27 = J.get(2027)
    o, n = tim2_files(b27)[8]
    out[(2027, 8)] = courses(b27[o:o + n])
    count['drawn'] += 1
    print(f"  XL's banks: {count['taiwanese']} pictures the Taiwanese disc's, {count['drawn']} drawn, "
          f"{count['files']} as the drawn files")
    return out


def main(jp_iso, tw_iso, out):
    r"""lang\chinese_ps2\xlm\xl and xlm\splash_*.bin (out: xlm, its base.ovl / base_tab.bin and zh_xl_pictures'
    files made)"""
    import tempfile
    import shutil
    import arch
    import discs
    import port_korean as PK
    import port_japanese_text as PJ
    import port_japanese_xl as PX
    import port_chinese_ps2 as T
    import xl_src
    jimg = discs.check_jp_xl(jp_iso)
    jb = PK.Bns(jimg, 'LINKDATA.BNS', PK.ps2_table(jimg.read(PK.JP_BASE_ELF), PK.JP_BASE_TAB))
    tb = T.tw_bns(T.check_tw(tw_iso))
    D = xl_src.JpSrc(PJ.JpDisc(jp_iso))
    U = arch.xl()
    J = PX.JpArchive(D, U)
    # the Japanese copies of the files zh_xl_pictures drew (port_japanese_xl.pictures' cut), to know them in banks
    tmp = tempfile.mkdtemp(prefix='zh_xl_overlay_')
    try:
        for f in ('base.ovl', 'base_tab.bin'):
            shutil.copy(os.path.join(out, f), tmp)
        D.lang = 'zh'
        PX.pictures(D, tmp)
        files_jp = {f: open(os.path.join(tmp, f), 'rb').read() for f in Z.WORDS}
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    files_zh = {f: open(os.path.join(out, f), 'rb').read() for f in Z.WORDS if os.path.exists(os.path.join(out, f))}
    pics = chinese_pictures(J, U, jb, tb, files_jp, files_zh)
    english = []
    if os.environ.get('ZH_XL_DUMP'):   # (a look at them: each picture as a .png there)
        import tim2
        from PIL import Image
        for (i, n), t in pics.items():
            Image.fromarray(tim2.decode(t)).save(os.path.join(os.environ['ZH_XL_DUMP'], f'{i}_{n}.png'))
    ZA = ZhArchive(J, U, pics, english)
    # XL's scenarios (2024 file 11): the Taiwanese disc's ...軍劇本 rows
    tw1270 = PX.kr_xbox_file(arch.XBOX, arch.RUNAN, out, 1270)
    b24 = J.get(2024)
    o, n = tim2_files(b24)[11]
    pics[(2024, 11)] = scenarios(b24[o:o + n], tw1270)
    o, n = tim2_files(b24)[9]
    t9o, t9n = tim2_files(tw1270)[9]
    import tw_base
    pics[(2024, 9)] = stage_rows(b24[o:o + n], rgba(tw1270[t9o:t9o + t9n]), tw_base.results_rows(tb))
    ZA.cache.pop(2024, None)
    # port_japanese_xl's overlay, on the Chinese archive ('kr': the base pictures from this pack's menus, xlm)
    keep = PX.JpArchive
    PX.JpArchive = lambda D_, U_: ZA
    D.lang = 'kr'
    D.title_words = False   # (the title ring's words: the Taiwanese disc's, from the menus' 1258)
    try:
        PX.overlay_runs(D, arch.RUNAN, arch.XBOX, out)
    finally:
        PX.JpArchive = keep
    # the other sides' splashes (2025 entries, xl\runan\splash_*.bin): each picture its Chinese one
    us = U.get(2025)
    swap = {}
    pa, pz = tim2_files(us), tim2_files(ZA.get(2025))
    zb = ZA.get(2025)
    if len(pa) == len(pz):
        for (oa, na), (oz, nz) in zip(pa, pz):
            if na == nz:
                swap[us[oa:oa + na]] = zb[oz:oz + nz]
    made = 0
    for name in sorted(os.listdir(arch.RUNAN)):
        if name.startswith('splash') and name.endswith('.bin'):
            d = bytearray(open(os.path.join(arch.RUNAN, name), 'rb').read())
            hit = 0
            for o, n in tim2_files(bytes(d)):
                z = swap.get(bytes(d[o:o + n]))
                if z is not None:
                    d[o:o + n] = z
                    hit += 1
            if hit:
                open(os.path.join(out, name), 'wb').write(bytes(d))
                made += 1
    # XL's forces' end banners (src/game/xl_forces.cpp, force_banners.bin: 2036 blocks 0x13 / 0x12 Diao Chan's and Lu
    # Bu's victory, 0x27 / 0x26 their defeat; port_japanese_xl.pictures' cut), from the Chinese bank
    b = ZA.get(2036)
    blk = lambda i: b[i * 18432:(i + 1) * 18432]
    open(os.path.join(out, 'force_banners.bin'), 'wb').write(blk(0x13) + blk(0x12) + blk(0x27) + blk(0x26))
    left = sorted(set(english))
    print(f"  XL's other sides' splashes: {made} files; left English: {len(left)} pictures {left[:30]}")
