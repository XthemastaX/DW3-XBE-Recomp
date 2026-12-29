r"""The base game's menu pictures in Korean for 한국어 (lang\korean\xlm\base.ovl + base_tab.bin, served after the Korean
pack's own base text: src/game/xl_mode.cpp LoadKorean; and sprites.bin, the Japanese program's sprite places, as the
Japanese pack's: the same pictures' layout).

The Korean disc has no Xbox release, so its pictures come across from the Japanese one: each picture the Japanese
Xbox release (Shin Sangoku Musou 2) changes against the US Xbox's (the Japanese pack's: tools\xl\port_japanese_pack.py)
is found, pixel for pixel, among Moushouden's base game pictures (its LINKDATA.BNS: the PS2 SSM2 data), and the
Korean disc's LINKDATA (the same numbering) has that picture translated at the same file and picture index. Where a
Korean picture has the same size as the Japanese one it takes its place; a Japanese picture with no Korean one goes
back to the US picture (the Korean pack never shows Japanese words). Measured 30 Nov: 302 Japanese pictures, 266 on
Moushouden's disc, 263 of them Korean.

And the movies' subtitles in Korean (file 94: tools\xl\movie_subs.py) from the Remaster's localization, when given
(its Content\Localization\Game folder, as the player exported it; or DW3_REMASTER_LOC).

    py -3 kr_base.py <Japanese Xbox folder> <Japanese XL disc> <Korean XL disc> [out] [Remaster Localization\Game]"""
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
from port_japanese_text import View, write_ovl

KR_PIC_APPEND = 0x78000000   # (past the Korean pack's 0x40000000 / 0x50000000 and the Japanese pack's 0x70000000)
VERBOSE = False


def _rows(word_boxes, tone='light', align='center', src='jp'):
    """[(box, Korean)] -> ops: each box cleared and its word drawn in the colours the box had"""
    ops = []
    for box, s in word_boxes:
        ops += [('clear', box), ('text', box, s, box, src, tone, align)]
    return ops


def _plate(box, s, style=None, tone='light', src='jp', text_box=None):
    """a word on a plate (a bar): its letters inpainted out, the Korean drawn in their colours (in text_box: the
    other bars' letters' size)"""
    return [('erase', box), ('text', text_box or box, s, style or box, src, tone, 'center')]


# The Xbox's own words (no PS2 disc has them: kr_compose finds no Korean one), by (file, picture): drawn by hand with
# the Korean name editor's letters, in the colours the Japanese word had (the places: the Japanese Xbox pictures)
_LEFT = [((216, 0, 240, 99), '영어'), ((240, 0, 264, 99), '일본어'), ((264, 0, 288, 99), '최상급'),
         ((288, 0, 312, 99), '헤드폰')]
_PORTS = [((10 + 56 * i, 30, 46 + 56 * i, 216), f'컨트롤러 단자 {i + 1}') for i in range(4)]
# Xbox pictures with no words (the stage select's previews of the three stages the PS2 base game hasn't, the
# controller): kept as they are (a word search found other pictures in them)
KEEP = {(1270, 32), (1270, 33), (1270, 34), (1258, 38), (1275, 11)}
def _index_labels(boxes):
    """atlas words drawn by hand by indices (their sprite's palette unknown here): each box's plate (its commonest
    index) kept, the Korean word in Malgun Gothic Bold over it in the box's letter index (its commonest other), its
    soft edge in the next commonest"""
    def draw(t, glyph):
        import numpy as np

        def glyph_row(word):   # (the Korean disc's own letters: its font, as its screen writes these labels)
            cells = []
            for ch in word:
                if ch == ' ':
                    cells.append(np.zeros((24, 6)))
                    continue
                g = glyph(ch).astype(np.float64) / 3
                cols = np.nonzero(g.max(0) > 0)[0]
                cells.append(np.pad(g[:, cols[0]:cols[-1] + 1], ((0, 0), (0, 1))))
            return np.hstack(cells)
        from PIL import Image
        import kr_compose as KC
        X = KC.indices(t)
        for (y0, x0, y1, x1), word in boxes:
            r = X[y0:y1, x0:x1]
            vals, cnt = np.unique(r, return_counts=True)
            order = vals[np.argsort(-cnt)]
            plate, ink = order[0], order[1]
            edge = order[2] if len(order) > 2 else ink
            row = glyph_row(word)
            H, W = r.shape
            h = min(H - 2, row.shape[0])
            w = min(W - 4, int(round(row.shape[1] * h / row.shape[0])))
            g = np.array(Image.fromarray((row * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)) / 255
            out = np.full_like(r, plate)
            top, left = (H - h) // 2, (W - w) // 2
            sub = out[top:top + h, left:left + w]
            sub[g > 0.25] = edge
            sub[g > 0.6] = ink
            X[y0:y1, x0:x1] = out
        return KC.set_indices(t, X)
    return draw


# the battle preparation's bodyguard labels (the Xbox's own, HUD 2 at u 0xC0, v 0x1B8 + 24 k, 64 x 24, in the picture
# 人数 兵種 方針 タイプ モデル: the Equipment packet's row labels, src/game/xl_equip_bg.cpp places the first three): no disc has them in Korean (the Korean disc writes
# those lines as text: 사람수 2 / 병과 검병 / 방침 철벽, the user 1 Dec), drawn here
HAND_INDEX = {(2, 0): _index_labels([((440 + 24 * k, 192, 464 + 24 * k, 256), w)
                                     for k, w in enumerate(('사람수', '병 과', '방 침', '타 입', '모 델'))])}
HAND = {
    (1277, 2): [('jp', (422, 8, 450, 40)),   # (the Database's note: the Xbox's button icon before it)
                ('kr', (200, 280, 224, 512), (1579, 2))],   # (its NO DATA whole, under ㅍ ㅎ: src/game/jp_names.cpp)
    # Options words (white; #6 the same, highlighted yellow): VOCALS' and SUBTITLES' values, VERY HARD, HEADPHONES,
    # VOCALS, SUBTITLES, the endings' and movies' viewers, Character Reset
    (1275, 4): _rows(_LEFT, align='left') + _rows([
        ((390, 316, 417, 471), '엔딩 감상'), ((412, 170, 440, 232), '음성'), ((431, 316, 458, 471), '동영상 감상'),
        ((452, 170, 480, 232), '자막'), ((492, 134, 519, 284), '장수능력 초기화')]),
    (1275, 6): _rows(_LEFT, align='left'),
    # Options bars: SAVE/LOAD (the Korean disc's memory card bar: the Xbox's back, its letters in Korean), the greyed
    # one, the ENDINGS and MOVIES titles
    # Options bars: SAVE/LOAD as the Korean disc's own memory card bar, "(PS2)" taken out and the 8MB card made the
    # Xbox's SAVE/LOAD icon (the user, 1 Dec); its greyed copy from it; the big title likewise; ENDINGS and MOVIES
    (1275, 9): [('erase', (204, 174, 232, 216)), ('jp', (201, 214, 235, 242)),
                ('clear', (66, 286, 98, 314)), ('jp_mask', (64, 284, 100, 321)), ('clear', (60, 451, 102, 512)),
                ('copy', (199, 60, 237, 272), (210, 0), 0.55)] +
               _rows([((408, 322, 442, 505), '엔딩 감상'), ((440, 346, 472, 505), '동영상 감상')], align='left'),
    (1275, 12): _rows(_PORTS, align='left'),   # the controller port's title
    (1260, 5): _rows(_PORTS, align='left'),
    (1260, 1): _plate((118, 20, 160, 240), '캐릭터 선택', (118, 20, 160, 215)),   # the character select's header (one player)
    # the stage select's names the base disc hasn't (rows 20-22, in the colours of the row before)
    (1270, 9): [('squeeze', (864, 48, 912, 256), (76, 230))] +   # (합비 신성포위전: wider than any other row)
               [('clear', (958, 0, 1104, 304))] + [
        ('text', (962 + 48 * i, 40, 1000 + 48 * i, 264), s, (914, 40, 952, 264), 'cur', 'light', 'center')
        for i, s in enumerate(('촌락 구출전', '산적 토벌전', '해적 격퇴전'))],
}


def _img(t):
    tot, clut, img, hdr = struct.unpack_from('<IIIH', t, 16)
    return hashlib.md5(t[16 + hdr:16 + hdr + img]).hexdigest()


KR_SIDES = {(0, 0): '토벌군', (1, 0): '위군', (2, 0): '촉군', (3, 0): '남만군', (4, 0): '손견군', (5, 0): '손권군',
            (6, 0): '관우군', (7, 0): '원소군', (8, 0): '유표군', (9, 0): '도적', (10, 0): '해적',
            (0, 1): '연합군', (1, 1): '오군', (2, 1): '황건적', (3, 1): '조조군', (4, 1): '손책군', (5, 1): '유비군',
            (6, 1): '동탁군', (7, 1): '장수군', (8, 1): '유장군', (9, 1): '산적'}


def title_strips(bank, kb):
    r"""the menu bank 1258 with its title (the Xbox's 20 strips of 32 x 448, pictures 1-20, 8-bit) cut from the Korean
    disc's base title (LINKDATA 1561 #1, 640 x 448, 8-bit), each strip with its palette, as tools\xl\port_japanese_xl.py
    cuts XL's title"""
    from make_select import parts
    bank = bytearray(bank)
    kd = kb.get(1561)
    ko = PG.tim2_pictures(kd)
    src = parts(kd, ko[1][0])
    if (src['w'], src['h'], src['it']) != (640, 448, 5):
        print("  title: the Korean disc's title not as expected, left as it was")
        return bank
    img = kd[src['io']:src['io'] + 640 * 448]
    palb = kd[src['co']:src['co'] + src['clut']]
    xo = PG.tim2_pictures(bytes(bank))
    for j in range(20):
        p = parts(bytes(bank), xo[1 + j][0])
        if (p['w'], p['h'], p['it']) != (32, 448, 5) or p['clut'] != len(palb):
            print("  title: the Xbox's strips not as expected, left as they were")
            return bank
        bank[p['io']:p['io'] + 32 * 448] = b''.join(img[y * 640 + 32 * j:y * 640 + 32 * j + 32] for y in range(448))
        bank[p['co']:p['co'] + len(palb)] = palb
    print("  title: the Korean disc's 진·삼국무쌍 2 in the 20 strips")
    return bank


def names_picture(jp_iso, kr_iso, out, glyph):
    """the battle's names in Korean (xlm\\name_us.tm2, served for media\\name_us.tm2 with 한국어: src/game/xl_mode.cpp):
    each officer name number's Japanese name (the US program's Shift-JIS table) put to Korean as the program strings
    are (tools\\xl\\kr_program.py), drawn as tools\\xl\\jp_name_pictures.py draws the Japanese pack's, with the Korean
    name editor's letters; Unit Info's side headers likewise"""
    import numpy as np
    import jp_name_pictures as JN
    import kr_program
    K = kr_program.Korean(jp_iso, kr_iso)
    xbe = open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read()
    names, missing = [], []
    for n in range(JN.NAMES_N):
        p = struct.unpack_from('<I', xbe, JN._va(xbe, JN.NAMES_VA + 4 * (n + JN.NAMES_N)))[0]
        q = JN._va(xbe, p) if p else None
        j = xbe[q:xbe.find(b'\0', q)] if q is not None else b''
        k = K(j) if j else None
        if j and k is None:
            missing.append(j.decode('cp932', 'replace'))
        names.append(k.decode('euc-kr') if k else '')

    def letter(ch):
        if ch == ' ' or ch == '　':
            return np.zeros((24, 10), np.float32)
        if ord(ch) < 0x80:
            ch = chr(ord(ch) + 0xFEE0)
        try:
            return glyph(ch).astype(np.float32) * 85
        except KeyError:
            return np.zeros((24, 24), np.float32)
    pic, drawn, _, _, leaders, _, small = JN.build(
        xbe, open(os.path.join(arch.XBOX, 'media', 'KANJI.TM2'), 'rb').read(),
        open(os.path.join(arch.XBOX, 'media', 'name_us.tm2'), 'rb').read(),
        names=names, letter=letter, sides=KR_SIDES, suffix='군단', person='명')
    open(os.path.join(out, 'name_us.tm2'), 'wb').write(pic)
    # the Database's index in 가나다 order (src/game/jp_names.cpp Dw3JpDatabaseSort / Tab, as the Japanese pack's
    # readings): each officer record's (US 0x218504, 0x18 each: its English name first) Korean name, EUC-KR (the
    # syllables' codes run in 가나다 order), by the name number whose English name it is
    us_names = {struct.unpack_from('<I', xbe, JN._va(xbe, JN.NAMES_VA + 4 * n))[0]: n for n in range(JN.NAMES_N)}
    db = bytearray(b'JPDB' + struct.pack('<I', 0xD7))
    for i in range(0xD7):
        p = struct.unpack_from('<I', xbe, JN._va(xbe, 0x218504 + 0x18 * i))[0]
        n = us_names.get(p)
        r = names[n].replace(' ', '').encode('euc-kr', 'replace')[:255] if n is not None and names[n] else b''
        db += bytes([len(r)]) + r
    open(os.path.join(out, 'db_readings.bin'), 'wb').write(bytes(db))
    # (the name plates' leaders with 군단 and Unit Info's 20 x 20 names, as the Japanese pack's: src/game/jp_names.cpp)
    open(os.path.join(out, 'name_leaders.bin'), 'wb').write(leaders)
    open(os.path.join(out, 'name_small.bin'), 'wb').write(small)
    print(f'  names: {drawn} in Korean (name_us.tm2){", not paired: " + str(missing) if missing else ""}')


def main(jp_xbox, jp_iso, kr_iso, out=None, remaster=None):
    out = out or os.path.join(arch._ROOT, 'lang', 'korean', 'xlm')
    os.makedirs(out, exist_ok=True)
    jimg, kimg = discs.check_jp_xl(jp_iso), discs.check_kr_xl(kr_iso)
    jb = PK.Bns(jimg, 'LINKDATA.BNS', PK.ps2_table(jimg.read(PK.JP_BASE_ELF), PK.JP_BASE_TAB))
    kb = PK.Bns(kimg, 'LINKDATA.BNS', PK.ps2_table(kimg.read(PK.KR_BASE_ELF), PK.KR_BASE_TAB))
    where = {}   # Moushouden picture pixels -> (file, picture index)
    for i in range(PK.BASE_FILES):
        try:
            d = jb.get(i)
        except Exception:
            continue
        if d.find(b'TIM2') < 0:
            continue
        for k, (o, n) in enumerate(PG.tim2_pictures(d)):
            where.setdefault(_img(d[o:o + n]), (i, k))
    get = JPK.jp_files(jp_xbox)
    V = View(arch.XBOX, arch.RUNAN)
    import port_japanese_text as PJ
    import port_japanese_xl as PX
    import xl_src
    S = xl_src.KrSrc(PJ.JpDisc(kr_iso, 'kr'), PJ.JpDisc(jp_iso))
    glyph = PX.kr_glyphs(S)
    new, korean, english, japanese, composed = {}, 0, 0, 0, 0
    kcache = {}
    import kr_compose as KC
    dec = {}

    def pics(bns, i, tag):
        if (tag, i) not in dec:
            try:
                d = bns.get(i)
                dec[(tag, i)] = [KC.decode(d[o:o + n]) for o, n in PG.tim2_pictures(d)]
            except Exception:
                dec[(tag, i)] = []
        return dec[(tag, i)]

    def kpic(i, m):
        p = pics(kb, i, 'k')
        return p[m] if m < len(p) else None
    finders = {}

    def finder(f):   # (Moushouden's pictures of the same bank: the Xbox file + 300 .. 305; the HUD's 0 .. 10)
        if f not in finders:
            files = list(range(0, 11)) if f < 10 else list(range(f + 300, f + 306))
            finders[f] = KC.Finder([((i, m), p) for i in files for m, p in enumerate(pics(jb, i, 'j'))
                                    if max(p.shape[:2]) <= 1024])
        return finders[f]

    def log(s):
        print(s)
    apairs = {}

    def atlas_pairs(f):   # (Moushouden's and the Korean disc's HUD pictures, whole TIM2s)
        if f not in apairs:
            out_ = []
            for i in range(0, 11):
                try:
                    dm, dk = jb.get(i), kb.get(i)
                except Exception:
                    continue
                for m, ((om, nm), (ok_, nk)) in enumerate(zip(PG.tim2_pictures(dm), PG.tim2_pictures(dk))):
                    tm, tk = dm[om:om + nm], dk[ok_:ok_ + nk]
                    if tm[16 + 19] == 4 and tk[16 + 19] == 4:
                        out_.append(((i, m), tm, tk))
            apairs[f] = out_
        return apairs[f]
    ipairs = {}

    def index_pairs(f):   # (Moushouden's and the Korean disc's pictures of the same bank, by indices)
        if f not in ipairs:
            files = list(range(0, 11)) if f < 10 else list(range(f + 300, f + 306))
            out_ = []
            for i in files:
                try:
                    dm, dk = jb.get(i), kb.get(i)
                except Exception:
                    continue
                for m, ((om, nm), (ok_, nk)) in enumerate(zip(PG.tim2_pictures(dm), PG.tim2_pictures(dk))):
                    M, K = KC.indices(dm[om:om + nm]), KC.indices(dk[ok_:ok_ + nk])
                    if M.shape == K.shape and max(M.shape) <= 1024:
                        out_.append(((i, m), M, K))
            ipairs[f] = out_
        return ipairs[f]
    for f in JPK.PICTURE_FILES:
        us, jp = V.get(f, False), get(f)
        if us == jp or not PG.tim2_pictures(us):
            continue
        pu, pj = PG.tim2_pictures(us), PG.tim2_pictures(jp)
        kj = bytearray(jp)
        for k, (oj, nj) in enumerate(pj):
            t = jp[oj:oj + nj]
            if k < len(pu) and us[pu[k][0]:pu[k][0] + pu[k][1]] == t:
                continue   # (the same as the US one)
            src = where.get(_img(t))
            if src is not None:
                i, m = src
                if i not in kcache:
                    kd = kb.get(i)
                    kcache[i] = (kd, PG.tim2_pictures(kd))
                kd, kp = kcache[i]
                if m < len(kp) and kp[m][1] == nj and kd[kp[m][0] + 16 + 12:kp[m][0] + 16 + 24] == t[16 + 12:16 + 24]:
                    # (its pixels and palette under the Xbox picture's own header: the PS2's GS registers differ,
                    # and the XL overlay's pictures are paired by header: tools\xl\port_japanese_xl.py picture_pairs)
                    if ('m', i) not in kcache:
                        dm_ = jb.get(i)
                        kcache[('m', i)] = (dm_, PG.tim2_pictures(dm_))
                    dm, mp_ = kcache[('m', i)]
                    om = mp_[m][0]
                    kj[oj:oj + nj] = KC.korean_changes(t, dm[om:om + nj], kd[kp[m][0]:kp[m][0] + nj])
                    korean += 1
                    continue
            if (f, k) in KEEP:   # (no words: the Xbox's own picture)
                japanese += 1
                continue
            if src is None and KC.many_palettes(t):   # (an atlas of many palettes: by indices, kr_compose)
                c, found, missed = KC.compose_atlas(t, atlas_pairs(f), log)
                if (f, k) in HAND_INDEX:
                    c = HAND_INDEX[(f, k)](c, glyph)
                if found:
                    kj[oj:oj + nj] = c
                    composed += 1
                    print(f'  {f} #{k}: {found} words (indices), {len(missed)} not: {missed}')
                    continue
            elif src is None and t[16 + 19] in (4, 5):   # (an Xbox picture of its own: word by word, kr_compose)
                c, found, missed = KC.compose(t, finder(f), lambda key: kpic(*key) if key else None,
                                              log if VERBOSE else None)
                if (f, k) in HAND:
                    c = KC.hand(c, t, HAND[(f, k)], glyph, kpic)
                if found or (f, k) in HAND:
                    kj[oj:oj + nj] = c
                    composed += 1
                    print(f'  {f} #{k}: {found} words found, {len(missed)} not{" (by hand)" if (f, k) in HAND else ""}: '
                          f'{missed}')
                    continue
            if k < len(pu) and pu[k][1] == nj:   # (no Korean one: the US picture, not the Japanese)
                kj[oj:oj + nj] = us[pu[k][0]:pu[k][0] + nj]
                english += 1
            else:
                japanese += 1
        if f == 1258:   # the base game's title: the Korean disc's (its 1561 #1, 진·삼국무쌍 2) cut into the Xbox's strips
            kj = title_strips(kj, kb)
        d, taken, kept = JPK.merged(us, bytes(kj))
        if taken:
            new[f] = d
    # the text files the Japanese pack takes whole (7 the character select's descriptions, 8 Musou Mode's stage texts,
    # 9 / 10 the endings, 1278 the biographies): the Japanese Xbox's file found on Moushouden's disc, the Korean disc's
    # file at its number, re-encoded (the Korean pack's codes)
    import korean as KO
    codec = KO.Codec(struct.unpack_from('<%dI' % KO.KR_FONT_N, kimg.read(PK.KR_ELF), KO.KR_FONT))
    texts = {}
    for i in range(PK.BASE_FILES):
        try:
            texts.setdefault(hashlib.md5(jb.get(i)).hexdigest(), i)
        except Exception:
            pass
    tables = None
    for f in JPK.TEXT_FILES:
        i = texts.get(hashlib.md5(get(f)).hexdigest())
        if i is None and KO.kind(get(f)) == 'strings':
            # (the Xbox changed a few lines: 7 the character select's descriptions ~ Moushouden's 6, 1278 the
            # biographies ~ 1580): the string table with as many strings, at least 60% of them the same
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
        k = kb.get(i)
        if f == 1278:   # (the biographies keep their spaces single bytes: the Korean program's drawer draws them
            # half a syllable wide and breaks the lines by width, src/game/lang_german.cpp Dw3KrKanjiSpace)
            new[f] = KO.pack_strtab([b' '.join(codec.encode(p) for p in t.split(b' ')) for t in KO.strtab(k)])
        elif f in (7, 8, 9, 10):   # the ending's files: broken as the PS2 ending breaks them (the disc's lines are
            # unbroken), spaces, ',' and '.' half a syllable wide (korean.wrap_ending)
            new[f] = KO.pack_strtab([codec.encode(KO.wrap_lines(t), half=True) for t in KO.strtab(k)])
        else:
            new[f] = KO.encode_file(codec, k)
        print(f'  text file {f}: the Korean disc\'s file {i}')
    # the movies' subtitles in Korean (the Remaster's; served as file 94 with 한국어: src/game/xl_ru_nan.cpp)
    remaster = remaster or os.environ.get('DW3_REMASTER_LOC')
    if remaster and os.path.isdir(remaster):
        import movie_subs as MS
        import xl_src
        import port_japanese_text as PJT
        K = xl_src.KrSrc(PJT.JpDisc(kr_iso, 'kr'), PJT.JpDisc(jp_iso))
        d, report, missing = MS.korean(remaster, K.codec, V)
        new[MS.SUBS_JA] = d
        print(f"  movie subtitles: the Remaster's Korean as file {MS.SUBS_JA} ({missing} lines without)")
    runs, rows = PK.place(V, new, KR_PIC_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    open(os.path.join(out, 'particles.bin'), 'wb').write(KO.particle_table(codec))   # (the endings' 은 / 는 ...)
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as fh:
        fh.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    # the Japanese program's sprite places (the pictures are laid out as its)
    words = JPK.sprite_words(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                             open(os.path.join(jp_xbox, 'default.xbe'), 'rb').read())
    with open(os.path.join(out, 'sprites.bin'), 'wb') as fh:
        fh.write(b'SPRT' + struct.pack('<I', len(words)) + b''.join(struct.pack('<3I', *w) for w in words))
    # the Japanese program's text boxes (kanji sizes and lines, lang_german.cpp Dw3JpTextBox), as the Japanese pack's
    import jp_text_boxes as JB
    JB.write(os.path.join(out, 'boxes.bin'), JB.boxes(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                                                      open(os.path.join(jp_xbox, 'default.xbe'), 'rb').read()))
    # the program's own words in Korean (tools\xl\kr_program.py), with the Korean XL menus' codes
    names_picture(jp_iso, kr_iso, out, glyph)
    import kr_program
    kr_program.main(jp_xbox, jp_iso, kr_iso, out, S.enc)
    print(f'Korean base pictures: {korean} Korean, {composed} put together word by word, {english} back to the US ones, {japanese} left as they were; '
          f'{len(new)} files ({len(runs)} runs); {len(words)} sprite words -> {out}')


if __name__ == '__main__':
    main(*sys.argv[1:6])
