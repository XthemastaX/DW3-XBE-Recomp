r"""The base game's menus in Traditional Chinese for 中文 PS2 (lang\chinese_ps2\xlm: base.ovl + base_tab.bin with the
menu pictures and the text files the Japanese pack takes whole, sprites.bin, boxes.bin, name_us.tm2 and its leader /
small name cells, base_strings.bin / base_texts.bin), read as the Korean menus' folder is (src/game/xl_mode.cpp
LoadKorean, lang_german.cpp ReadPack(4)). Run by tools\xl\port_chinese_ps2.py.

As tools\xl\kr_base.py does for the Korean disc: each picture the Japanese Xbox release changes against the US one is
found, pixel for pixel, among Moushouden's base game pictures (its LINKDATA.BNS), and the Taiwanese disc's LINKDATA
(the same numbering) has that picture translated at the same file and picture index; an Xbox picture of its own is put
together word by word from the two discs' pictures of the same bank (kr_compose). A Japanese picture with no Chinese one
goes back to the US picture. The Korean pack's hand-drawn labels (kr_base.HAND, the Xbox's own words in Hangul) have no
Chinese version yet: those pictures are the US ones.

Text files (7 the character select's descriptions, 8 Musou Mode's stage texts, 9 / 10 the endings, 1278 the
biographies): the Japanese Xbox's file found on Moushouden's disc, the Taiwanese disc's file at its number, re-encoded.
Names (name_us.tm2): each name number's Japanese name put to Chinese by the program's pairing (tools\xl\tw_program.py),
drawn with the pack's glyphs."""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
import arch
import discs
import port_german as PG
import port_japanese_pack as JPK
import port_korean as PK
import kr_base as KB
from port_japanese_text import View, write_ovl

TW_PIC_APPEND = 0x78000000   # (past the pack's base text at 0x40000000 and XL's at 0x50000000)
# the Taiwanese disc's texts are one line each (its drawers wrap): broken here for the Xbox's boxes, in characters a
# line: the biographies 12, as the PS2 page (its 264 pixels at 22: src/game/lang_german.cpp gives 中文 a box one wider,
# so a full line isn't counted as two), the character select's descriptions, Musou Mode's stage texts and the endings
# 20 (the Japanese files' lines)
WRAP = {1278: 12, 7: 20, 8: 20, 9: 20, 10: 20}
ENDING_FILES = (7, 8, 9, 10)   # (their closing marks hang past the 20th cell, as the PS2 ending's: chinese.wrap_big5)
TW_SIDES = {(0, 0): '討伐軍', (1, 0): '魏軍', (2, 0): '蜀軍', (3, 0): '南蠻軍', (4, 0): '孫堅軍', (5, 0): '孫權軍',
            (6, 0): '關羽軍', (7, 0): '袁紹軍', (8, 0): '劉表軍', (9, 0): '盜賊', (10, 0): '海盜',
            (0, 1): '聯合軍', (1, 1): '吳軍', (2, 1): '黃巾軍', (3, 1): '曹操軍', (4, 1): '孫策軍', (5, 1): '劉備軍',
            (6, 1): '董卓軍', (7, 1): '張繡軍', (8, 1): '劉璋軍', (9, 1): '山賊'}


# The Xbox's own words and what the disc's pictures leave (kr_base.HAND's places, the Taiwanese disc's pictures laid
# out as the Korean disc's): drawn with Microsoft JhengHei Bold in the colours the Japanese word had. Not the
# controller ports' titles (the user, 2 Dec: left as they are).
_LEFT_ZH = [((216, 0, 240, 99), '英語'), ((240, 0, 264, 99), '日語'), ((264, 0, 288, 99), '超困難'),
            ((288, 0, 312, 99), '耳機')]
HAND_ZH = {
    # Options words (white; #6 the same, highlighted yellow): VOCALS' and SUBTITLES' values, VERY HARD, HEADPHONES,
    # VOCALS, SUBTITLES, the endings' and movies' viewers, Character Reset
    (1275, 4): KB._rows(_LEFT_ZH, align='left') + KB._rows([
        ((390, 316, 417, 471), '觀賞結局'), ((412, 170, 440, 232), '語音'), ((431, 316, 458, 471), '觀賞影片'),
        ((452, 170, 480, 232), '字幕'), ((492, 134, 519, 284), '重設武將能力')]),
    (1275, 6): KB._rows(_LEFT_ZH, align='left'),
    # Options bars: SAVE/LOAD as the disc's own memory card bar, "(PS2)" taken out and the 8MB card made the Xbox's
    # SAVE/LOAD icon (the user, 2 Dec: this isn't a PS2); its greyed copy from it; the big title likewise; ENDINGS and
    # MOVIES (kr_base.HAND's operations: the same layout)
    (1275, 9): [('erase', (204, 84, 232, 216)), ('jp', (201, 214, 235, 242)),   # (the disc's (PS2) starts further
                ('clear', (66, 286, 98, 314)), ('jp_mask', (64, 284, 100, 321)), ('clear', (60, 430, 102, 512)),   # left)
                ('copy', (199, 60, 237, 272), (210, 0), 0.55)] +
               KB._rows([((408, 322, 442, 505), '觀賞結局'), ((440, 346, 472, 505), '觀賞影片')], align='left'),
    # the stage select's names the base disc hasn't (rows 20-22, in the colours of the row before)
    # (the three rows the disc's stage select hasn't: cleared here, its results list's rows laid in by results_rows)
    (1270, 9): [('clear', (958, 0, 1104, 304))],
}


# The stage select's rows for the Xbox's three stages (聚落拯救戰 山賊討伐戰 海盜擊退戰: Musou Mode's side stages on the
# PS2, so its stage select has no rows for them): the disc's own lettering from its results list (LINKDATA 1570 #5,
# 208 x 32 a stage, rows 20-22), the same letter height as the stage select's: centred in a 304 x 48 row as its rows
# are (their letters at 18-42)
TW_RESULTS = (1570, 5)


def results_rows(tb):
    """[RGBA 48 x 304] the three stages' rows, in the results list's colours"""
    import numpy as np
    import zh_xl_pictures as Z
    d = tb.get(TW_RESULTS[0])
    o, n = PG.tim2_pictures(d)[TW_RESULTS[1]]
    a = Z.Pic(d[o:o + n]).rgba()
    out = []
    for r in (20, 21, 22):
        src = a[32 * r:32 * r + 32]
        m = src[..., 3] > 0.05
        ys, xs = np.nonzero(m.any(1))[0], np.nonzero(m.any(0))[0]
        cut = src[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
        row = np.zeros((48, 304, 4), np.float32)
        top = 18 - (4 - ys.min()) if ys.min() < 4 else 18 + (ys.min() - 4)
        left = 152 - cut.shape[1] // 2
        row[top:top + cut.shape[0], left:left + cut.shape[1]] = cut
        out.append(row)
    return out


def stage_rows_in(new, tb):
    """the base stage select's rows 20-22 (the menus' 1270 #9) from results_rows"""
    import zh_xl_pictures as Z
    d = bytearray(new[1270])
    o, n = PG.tim2_pictures(bytes(d))[9]
    P = Z.Pic(bytes(d[o:o + n]))
    a = P.rgba()
    for i, row in enumerate(results_rows(tb)):
        a[48 * (20 + i):48 * (21 + i)] = row
    P.put((960, 0, 1104, 304), a[960:1104])
    d[o:o + n] = P.t
    new[1270] = bytes(d)
    print('  stage select: 聚落拯救戰 山賊討伐戰 海盜擊退戰 in the disc\'s results list\'s letters')
# words of the disc's own lettering drawn larger (its letters, enlarged: the disc's 記憶卡 is smaller than the other
# bars' words and at the left; theirs are 17 high, centred about x 140), (src box, scale, (y, x) centre, dim); the
# greyed copy below it (kr_base's 'copy', made after the erase) gets the same word dimmed as that copy dims
ENLARGE_ZH = {(1275, 9): [((204, 84, 232, 150), 1.25, (219, 140), 1.0), ((204, 84, 232, 150), 1.25, (429, 140), 0.55)]}


def enlarge_word(before, after, src, scale, centre, dim=1.0):
    """after (a TIM2) with the bright letters of before's src box drawn scale times larger, centred at centre, their
    colour times dim"""
    import numpy as np
    from PIL import Image
    import kr_compose as KC
    a0, a = KC.decode(before), KC.decode(after)
    y0, x0, y1, x1 = src
    reg = a0[y0:y1, x0:x1].copy()
    m = reg[..., :3].mean(-1) * reg[..., 3] > 0.3
    if not m.any():
        return after
    ys, xs = np.nonzero(m)
    reg = reg[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    reg[..., 3] *= (reg[..., :3].mean(-1) > 0.3)
    reg[..., :3] *= dim
    h, w = reg.shape[:2]
    H, W = int(round(h * scale)), int(round(w * scale))
    big = np.array(Image.fromarray((reg * 255).astype(np.uint8), 'RGBA').resize((W, H), Image.LANCZOS),
                   np.float32) / 255
    cy, cx = centre
    ty, tx = cy - H // 2, cx - W // 2
    box = (ty, tx, ty + H, tx + W)
    dst = a[ty:ty + H, tx:tx + W].copy()
    al = big[..., 3:4]
    dst[..., :3] = dst[..., :3] * (1 - al) + big[..., :3] * al
    dst[..., 3:4] = np.maximum(dst[..., 3:4], al)
    return KC.put(after, box, dst)


# the battle preparation's bodyguard labels (HUD 2, kr_base.HAND_INDEX's places): the disc's own 人數 兵種 方針 are
# at the Xbox's cells (its HUD file 1, rows 440 / 464 / 488: the indices pairing brings them across, the user 2 Dec);
# drawn only the Xbox's two more, 類型 模型
HAND_INDEX_ZH = {(2, 0): KB._index_labels([((440 + 24 * k, 192, 464 + 24 * k, 256), w)
                                           for k, w in enumerate(('人數', '兵種', '方針', '類型', '模型')) if k >= 3])}


def pictures(jp_xbox, jb, tb, V, glyph=None):
    """{Xbox file: its bank with the Chinese pictures} (kr_base.main's picture pass, the Taiwanese disc for the
    Korean one; HAND_ZH's words drawn with glyph's letters and Microsoft JhengHei Bold)"""
    import functools
    import kr_compose as KC
    if not getattr(KC.ttf_row, 'zh', False):   # (kr_compose draws hand words in Malgun Gothic: Traditional Chinese here)
        KC.ttf_row = functools.partial(KC.ttf_row, font='msjhbd.ttc')
        KC.ttf_row.zh = True
    where = {}
    for i in range(PK.BASE_FILES):
        try:
            d = jb.get(i)
        except Exception:
            continue
        if d.find(b'TIM2') < 0:
            continue
        for k, (o, n) in enumerate(PG.tim2_pictures(d)):
            where.setdefault(KB._img(d[o:o + n]), (i, k))
    get = JPK.jp_files(jp_xbox)
    dec, kcache, finders, apairs = {}, {}, {}, {}

    def pics(bns, i, tag):
        if (tag, i) not in dec:
            try:
                d = bns.get(i)
                dec[(tag, i)] = [KC.decode(d[o:o + n]) for o, n in PG.tim2_pictures(d)]
            except Exception:
                dec[(tag, i)] = []
        return dec[(tag, i)]

    def tpic(i, m):
        p = pics(tb, i, 't')
        return p[m] if m < len(p) else None

    def finder(f):
        if f not in finders:
            files = list(range(0, 11)) if f < 10 else list(range(f + 300, f + 306))
            finders[f] = KC.Finder([((i, m), p) for i in files for m, p in enumerate(pics(jb, i, 'j'))
                                    if max(p.shape[:2]) <= 1024])
        return finders[f]

    def atlas_pairs(f):
        if f not in apairs:
            out_ = []
            for i in range(0, 11):
                try:
                    dm, dt = jb.get(i), tb.get(i)
                except Exception:
                    continue
                for m, ((om, nm), (ot, nt)) in enumerate(zip(PG.tim2_pictures(dm), PG.tim2_pictures(dt))):
                    tm, tt = dm[om:om + nm], dt[ot:ot + nt]
                    if tm[16 + 19] == 4 and tt[16 + 19] == 4:
                        out_.append(((i, m), tm, tt))
            apairs[f] = out_
        return apairs[f]
    new, chinese, composed, english, japanese = {}, 0, 0, 0, 0
    for f in JPK.PICTURE_FILES:
        us, jp = V.get(f, False), get(f)
        if us == jp or not PG.tim2_pictures(us):
            continue
        pu, pj = PG.tim2_pictures(us), PG.tim2_pictures(jp)
        cj = bytearray(jp)
        for k, (oj, nj) in enumerate(pj):
            t = jp[oj:oj + nj]
            if k < len(pu) and us[pu[k][0]:pu[k][0] + pu[k][1]] == t:
                continue
            src = where.get(KB._img(t))
            if src is not None:
                i, m = src
                if i not in kcache:
                    td = tb.get(i)
                    kcache[i] = (td, PG.tim2_pictures(td))
                td, tp = kcache[i]
                if m < len(tp) and tp[m][1] == nj and td[tp[m][0] + 16 + 12:tp[m][0] + 16 + 24] == t[16 + 12:16 + 24]:
                    if ('m', i) not in kcache:
                        dm_ = jb.get(i)
                        kcache[('m', i)] = (dm_, PG.tim2_pictures(dm_))
                    dm, mp_ = kcache[('m', i)]
                    cj[oj:oj + nj] = KC.korean_changes(t, dm[mp_[m][0]:mp_[m][0] + nj], td[tp[m][0]:tp[m][0] + nj])
                    chinese += 1
                    continue
            if (f, k) in KB.KEEP:
                japanese += 1
                continue
            if src is None and KC.many_palettes(t):
                c, found, missed = KC.compose_atlas(t, atlas_pairs(f), lambda s: None)
                if (f, k) in HAND_INDEX_ZH and glyph:
                    c = HAND_INDEX_ZH[(f, k)](c, glyph)
                if found:
                    cj[oj:oj + nj] = c
                    composed += 1
                    print(f'  {f} #{k}: {found} words (indices), {len(missed)} not')
                    continue
            elif src is None and t[16 + 19] in (4, 5):
                c, found, missed = KC.compose(t, finder(f), lambda key: tpic(*key) if key else None, None)
                hand = (f, k) in HAND_ZH and glyph
                if hand:
                    before = c
                    c = KC.hand(c, t, HAND_ZH[(f, k)], glyph, tpic)
                    for src, scale, centre, dim in ENLARGE_ZH.get((f, k), ()):
                        c = enlarge_word(before, c, src, scale, centre, dim)
                if found or hand:
                    cj[oj:oj + nj] = c
                    composed += 1
                    print(f'  {f} #{k}: {found} words found, {len(missed)} not{" (by hand)" if hand else ""}')
                    continue
            if k < len(pu) and pu[k][1] == nj:   # (no Chinese one: the US picture, not the Japanese)
                cj[oj:oj + nj] = us[pu[k][0]:pu[k][0] + nj]
                english += 1
            else:
                japanese += 1
        if f == 1258:   # the base game's title: the Taiwanese disc's (its 1561 #1), as kr_base cuts the Korean one
            cj = KB.title_strips(cj, tb)
        d, taken, kept = JPK.merged(us, bytes(cj))
        if taken:
            new[f] = d
    print(f'  pictures: {chinese} Chinese, {composed} put together word by word, {english} back to the US ones, '
          f'{japanese} left as they were')
    return new


# the Database page's atlas (the box, the tabs ㄅ .. ㄩ, the force tabs, NO DATA): the Taiwanese disc's picture whole
# (its LINKDATA 1579 #2, the Xbox's 1277 #2; put together word by word it lost seven tabs' letters). Its cells are not
# the Xbox's: src/game/jp_names.cpp cuts them as the disc lays them out (the box 256 wide, the tabs 64 x 40 in rows of
# four from (256, 40), the force tabs from (256, 0))
DB_ATLAS = ((1277, 2), (1579, 2))


def db_atlas(new, V, tb, jp_get=None):
    (xf, xk), (tf, tk) = DB_ATLAS
    d = bytearray(new.get(xf) or V.get(xf))
    o, n = PG.tim2_pictures(bytes(d))[xk]
    t = tb.get(tf)
    to, tn = PG.tim2_pictures(t)[tk]
    if tn != n or t[to + 16:to + 48] != d[o + 16:o + 48]:
        print(f'  Database atlas: the disc\'s picture not the Xbox\'s size, left as put together')
        return
    pic = bytes(t[to:to + tn])
    if jp_get is not None:
        try:
            pic = a_button(pic, jp_get(1277))
        except (AssertionError, IndexError, ValueError) as e:
            print(f'  Database atlas: the note\'s button left the disc\'s ({e})')
    d[o:o + n] = pic
    new[xf] = bytes(d)
    print('  Database atlas: the Taiwanese disc\'s (its 37 bopomofo tabs; the note\'s button the Xbox\'s A)')


# the note under the biography (輸入◯時,武將解說將不顯示): the disc's PS2 ◯ (x 73-96, y 454-476) made the Japanese
# Xbox's A (its 1277 #2, x 15-38, y 425-448: the Xbox's button for it), its colours put in palette entries the picture
# doesn't use
NOTE_CIRCLE, NOTE_A = (454, 73, 476, 96), (425, 15, 447, 38)


def a_button(t, jp_bank):
    import numpy as np
    import zh_xl_pictures as Z
    jo, jn = PG.tim2_pictures(jp_bank)[DB_ATLAS[0][1]]
    src = Z.Pic(jp_bank[jo:jo + jn]).rgba()
    y0, x0, y1, x1 = NOTE_A
    btn = src[y0:y1, x0:x1]
    P = Z.Pic(t)
    assert P.it == 5 and P.ncol == 256
    used = set(np.unique(P.ind()).tolist())
    free = [i for i in range(256) if i not in used]
    # (its colours brought down to the free entries: a few rounds of k-means over its pixels)
    px = btn[btn[..., 3] > 0.05].astype(np.float64)
    assert len(free) >= 4 and len(px), (len(free), len(px))
    k = min(len(free), len(np.unique(px, axis=0)))
    cent = px[np.linspace(0, len(px) - 1, k).astype(int)]
    for _ in range(12):
        lab = ((px[:, None, :] - cent[None]) ** 2).sum(-1).argmin(1)
        cent = np.array([px[lab == j].mean(0) if (lab == j).any() else cent[j] for j in range(k)])
    cols = (np.clip(cent, 0, 1) * 255 + 0.5).astype(np.uint8)
    raw = bytearray(P.t[P.co:P.co + 1024])
    for i, c in zip(free, cols):
        k = (i & ~0x18) | ((i & 8) << 1) | ((i & 16) >> 1)   # (CSM1 order)
        raw[4 * k:4 * k + 4] = bytes([c[0], c[1], c[2], (int(c[3]) + 1) // 2])
    P.t[P.co:P.co + 1024] = raw
    a = P.rgba()
    cy0, cx0, cy1, cx1 = NOTE_CIRCLE
    a[cy0:cy1, cx0:cx1] = 0
    m = btn[..., 3:4]
    h, w = btn.shape[:2]
    a[cy0:cy0 + h, cx0:cx0 + w] = btn * (m > 0.05) + a[cy0:cy0 + h, cx0:cx0 + w] * (m <= 0.05)
    P.put((cy0, cx0, cy1, cx1), a[cy0:cy1, cx0:cx1])
    return bytes(P.t)


# The Database's officers by their bopomofo readings (db_readings.bin, src/game/jp_names.cpp DbReadings: sorted by
# them, tabbed by their first symbol): the Taiwanese program's officer records (SLPM_651.63 file 0x217B30, 0x1C each,
# the Xbox's order: id, name, reading, ...), the readings Big5 bopomofo without tones (趙雲 ㄓㄠㄩㄣ). "JPDB", u32
# officers, each: u8 length, the Big5 bytes
TW_DB_RECORDS, TW_DB_STRIDE, TW_DB_OFFICERS, TW_ELF_VA = 0x217B30, 0x1C, 0xD7, 0x100000 - 0x80


def db_readings(tw_elf):
    out = bytearray(b'JPDB' + struct.pack('<I', TW_DB_OFFICERS))
    for i in range(TW_DB_OFFICERS):
        rid, name, reading = struct.unpack_from('<3I', tw_elf, TW_DB_RECORDS + TW_DB_STRIDE * i)
        assert rid == i, (i, rid)
        o = reading - TW_ELF_VA
        r = tw_elf[o:tw_elf.index(b'\0', o)][:255]
        out += bytes([len(r)]) + r
    return bytes(out)


def text_files(jp_xbox, jb, tb, codec, zb=None):
    r"""{Xbox file: Chinese bytes} for the text files the Japanese pack takes whole; zb (中文 RE: tools\xl\zh_re.ZhBase):
    Moushouden's file put to the Remaster's Chinese instead of the Taiwanese disc's"""
    import korean as KO
    get = JPK.jp_files(jp_xbox)
    texts, tables, new = {}, None, {}
    for i in range(PK.BASE_FILES):
        try:
            texts.setdefault(hashlib.md5(jb.get(i)).hexdigest(), i)
        except Exception:
            pass
    for f in JPK.TEXT_FILES:
        i = texts.get(hashlib.md5(get(f)).hexdigest())
        if i is None and KO.kind(get(f)) == 'strings':
            if tables is None:
                tables = {}
                for n in set(texts.values()):
                    try:
                        d = jb.get(n)
                        if KO.kind(d) == 'strings':
                            tables[n] = KO.strtab(d)
                    except Exception:
                        pass
            xs = KO.strtab(get(f))
            fits = [(sum(a == b for a, b in zip(xs, js)), n) for n, js in tables.items() if len(js) == len(xs)]
            same, n = max(fits, default=(0, None))
            if n is not None and same >= 0.6 * len(xs):
                i = n
        if i is None:
            print(f'  text file {f}: not on Moushouden\'s disc, English kept')
            continue
        cols = WRAP.get(f)
        import chinese as C
        if zb is not None:   # (the Remaster's lines are one line each too)
            import zh_xl
            d = zb.get(i)
            if cols and KO.kind(d) == 'strings':
                d = KO.pack_strtab([C.wrap_str(s.decode('utf-8'), cols, f in ENDING_FILES).encode('utf-8') for s in KO.strtab(d)])
            new[f] = KO.encode_file(zh_xl.Utf8Codec(codec), d)
            print(f'  text file {f}: Moushouden\'s file {i} in the Remaster\'s Chinese{f", lines of {cols}" if cols else ""}')
            continue
        d = tb.get(i)
        if cols and KO.kind(d) == 'strings':   # (one line each on the disc: broken for the Xbox's boxes)
            d = KO.pack_strtab([C.wrap_big5(s, cols, f in ENDING_FILES) for s in KO.strtab(d)])
        new[f] = KO.encode_file(codec, d)
        print(f'  text file {f}: the Taiwanese disc\'s file {i}{f", lines of {cols}" if cols else ""}')
    return new


def names_picture(out, C, glyph):
    """the battle's names in Chinese (xlm\\name_us.tm2 and its leader / small cells), as kr_base.names_picture draws
    the Korean ones: each name number's Japanese name (the US program's Shift-JIS table) put to Chinese"""
    import numpy as np
    import jp_name_pictures as JN
    xbe = open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read()
    names, missing = [], []
    for n in range(JN.NAMES_N):
        p = struct.unpack_from('<I', xbe, JN._va(xbe, JN.NAMES_VA + 4 * (n + JN.NAMES_N)))[0]
        q = JN._va(xbe, p) if p else None
        j = xbe[q:xbe.find(b'\0', q)] if q is not None else b''
        t = C(j) if j else None
        if j and t is None:
            missing.append(j.decode('cp932', 'replace'))
        names.append(t or '')

    def letter(ch):
        if ch == ' ' or ch == '　':
            return np.zeros((24, 10), np.float32)
        if ord(ch) < 0x80:
            ch = chr(ord(ch) + 0xFEE0)
        g = glyph(ch)
        return np.zeros((24, 24), np.float32) if g is None else g.astype(np.float32) * 85
    pic, drawn, _, _, leaders, _, small = JN.build(
        xbe, open(os.path.join(arch.XBOX, 'media', 'KANJI.TM2'), 'rb').read(),
        open(os.path.join(arch.XBOX, 'media', 'name_us.tm2'), 'rb').read(),
        names=names, letter=letter, sides=TW_SIDES, suffix='軍團', person='人')
    open(os.path.join(out, 'name_us.tm2'), 'wb').write(pic)
    open(os.path.join(out, 'name_leaders.bin'), 'wb').write(leaders)
    open(os.path.join(out, 'name_small.bin'), 'wb').write(small)
    print(f'  names: {drawn} in Chinese (name_us.tm2){", not paired: " + str(missing) if missing else ""}')


def main(jp_xbox, jp_iso, tw_iso, out, codec, glyph, remaster=None, zb=None):
    r"""lang\chinese_ps2\xlm (out); codec: tools\xl\chinese.py's; glyph: a character -> its 24 x 24 glyph (0-3)"""
    import port_chinese_ps2 as T
    import tw_program
    os.makedirs(out, exist_ok=True)
    jimg = discs.check_jp_xl(jp_iso)
    jb = PK.Bns(jimg, 'LINKDATA.BNS', PK.ps2_table(jimg.read(PK.JP_BASE_ELF), PK.JP_BASE_TAB))
    tb = T.tw_bns(T.check_tw(tw_iso))
    V = View(arch.XBOX, arch.RUNAN)
    new = pictures(jp_xbox, jb, tb, V, glyph)
    db_atlas(new, V, tb, JPK.jp_files(jp_xbox))
    stage_rows_in(new, tb)
    with open(os.path.join(out, 'db_readings.bin'), 'wb') as fh:
        fh.write(db_readings(T.check_tw(tw_iso).read(T.TW_ELF)))
    new.update(text_files(jp_xbox, jb, tb, codec, zb))
    if remaster and os.path.isdir(remaster):   # the movies' subtitles: the Remaster's Chinese for every movie (file 94)
        import movie_subs as MS
        d, report, missing = MS.chinese(remaster, codec, V)
        new[MS.SUBS_JA] = d
        print(f"  movie subtitles: the Remaster's Chinese as file {MS.SUBS_JA} ({missing} lines without)")
    runs, rows = PK.place(V, new, TW_PIC_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as fh:
        fh.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    jx = open(os.path.join(jp_xbox, 'default.xbe'), 'rb').read()
    words = JPK.sprite_words(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(), jx)
    with open(os.path.join(out, 'sprites.bin'), 'wb') as fh:
        fh.write(b'SPRT' + struct.pack('<I', len(words)) + b''.join(struct.pack('<3I', *w) for w in words))
    import jp_text_boxes as JB
    JB.write(os.path.join(out, 'boxes.bin'), JB.boxes(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(), jx))
    C = tw_program.Chinese(jp_iso, tw_iso, jx)
    names_picture(out, C, glyph)
    # the main menu's ring (src/game/quit_game.cpp serves these with the menus): the banners, XL on and off alike, the
    # disc's rows (its 1258 #24, already in the Xbox's order: 繼續 x 2, 故事模式, 自由模式, 對戰模式, 挑戰模式, 人物誌,
    # 選擇) with a ninth, QUIT GAME over 結束遊戲 in their style (spaced as theirs); the orb labels, the
    # disc's (its 1258 #27: CONTINUE, STORY ...) with QUIT GAME's row (port_japanese_xl.kr_quit_labels: the served
    # bank's picture, generic)
    import port_japanese_xl as PX
    served = PX.kr_xbox_file(arch.XBOX, arch.RUNAN, out, 1258)
    if served:
        # (the disc's rows: a heavy brush-like face no Windows font has; Microsoft JhengHei Bold, a stroke heavier, the
        # nearest in weight and shape; their captions a bold italic sans: Arial Bold Italic, the user 2 Dec)
        word = ('結 束 遊 戲', 'msjhbd.ttc', 50, 1, 38, 50)   # (as large as theirs: smaller read thin in the game)
        caption = ('QUIT GAME', 'arialbi.ttf', 16, 0, 22, 13)
        for name in ('quit_banners.tm2', 'quit_banners_base.tm2'):
            open(os.path.join(out, name), 'wb').write(
                JPK.quit_banners_base(served, arch.xbox().get(1258), 24, None, word, caption))
        PX.kr_quit_labels(arch.XBOX, arch.RUNAN, out)
        print('  main menu: banners (結束遊戲 added) and orb labels')
    tw_program.main(jp_xbox, jp_iso, tw_iso, out, codec, C)
    xl_lines = []
    if remaster and os.path.isdir(remaster):   # XL's screens (lists, items, weapons, the port's lines) from the Remaster
        import zh_xl_menus
        xl_lines = zh_xl_menus.main(jp_iso, remaster, out, codec, C)
        with open(os.path.join(out, 'notices_jp.bin'), 'wb') as fh:   # (XL's battle notices: src/game/xl_notices.cpp)
            fh.write(zh_xl_menus.notices(jp_iso, remaster, codec))
    tw_program.write_formats(out, codec, xl_lines)
    import zh_xl_pictures   # XL's pictures (Options, bodyguard pages, Database, challenges ...) drawn in Chinese
    zh_xl_pictures.main(jp_iso, out, tw_iso)
    import zh_xl_overlay   # XL's banks (splashes, loading titles, stage select, courses, banners; Moushouden's title)
    zh_xl_overlay.main(jp_iso, tw_iso, out)
    open(os.path.join(out, 'menus.txt'), 'w').write('base\n')   # (the folder's marker: src/game/lang_german.cpp)
    print(f'  menus: {len(new)} files ({len(runs)} runs); {len(words)} sprite words -> {out}')
