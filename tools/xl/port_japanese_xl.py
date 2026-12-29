r"""XL's own menus, names and pictures in Japanese for the LANGUAGE row's 日本語, from the Japanese XL disc (Shin Sangoku
Musou 2 Moushouden, SLPM_651.70 + LINKDAT2.BNS, read in place). Run by tools\xl\port_japanese_text.py (the setup's
"Japanese XL" step) after XL's Japanese text; writes xl\runan\jp\ (src/game/lang_german.cpp reads it beside
lang\japanese while 日本語 is served; src/game/lang_german.cpp XlRunanFile serves its pictures in xl\runan's place).

    py -3 port_japanese_xl.py <Japanese XL disc image or folder> [xl\runan]

What the Japanese program has, and where:
- Its one string table (SLPM_651.70 file 0x151D70, VA 0x251570) is the US one's (SLUS_206.17 VA 0x252EE0) with each
  name list followed by its readings (kana) and the lists laid out again around that: BLOCKS pairs them. The port
  names XL's lists by their US addresses (src/game/xl_bg_page.cpp etc.: dw3::GermanList), so lists.txt keys the
  Japanese names by the same addresses.
- XL's items 25-39 are the Xbox's 27-41 (tools\xl\items_xbe.py: .xlitem's names + 0x380, texts + 0x480) and XL's 5th
  weapons 130-170 the Xbox's same ids (tools\xl\weapons_xbe.py: .xlweap's names): strings.bin points those slots at
  the Japanese names and texts (the base pack does items 0-24 and weapons 0-129). readings.bin: their readings.
- The pictures: the Japanese LINKDAT2 has XL's banks with the same pictures at the same sizes, Japanese where the US
  ones are English (US 2022-2043 = Japanese 1974-1995; 0-1478 the same numbers). The port's own picture files are cut
  from the US banks by tools\xl\make_*.py; they are cut again here from the Japanese banks (each tool reading an
  archive that answers the US numbers with the Japanese files).

Out (xl\runan\jp): strings.bin, lists.txt, readings.bin (lang_german.cpp's formats), the picture files, and codes.bin
(the Shift-JIS codes all of it uses, for the merged font: port_japanese_text.py)."""
import difflib, os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch
import jp_program_strings as JS

JP_TABLE = 0x151D70        # SLPM_651.70 file offset of the string table (VA 0x251570)
JP_TABLE_VA = 0x251570
US_TABLE = 0x252EE0        # SLUS_206.17 VA of the US one (file 0x1536E0)
# (US entry, Japanese entry, count, Japanese readings' entry or None)
BLOCKS = [
    (0, 0, 40, 40),        # items' names
    (40, 80, 40, None),    # items' stats / effects
    (80, 120, 10, 132),    # bodyguard items
    (92, 144, 10, None),   # bodyguard items' effects
    (104, 156, 171, 328),  # weapons
    (276, 500, 15, 516),   # bodyguard weapons
    (292, 532, 5, None),   # bodyguard types (Attack ... : the soldiers' arms 剣兵 槍兵 ...)
    (300, 540, 4, None),   # orders
    (304, 544, 8, None),   # ranks and classes
    (312, 552, 9, None),   # colours
    (324, 564, 4, None),   # bodies
    (328, 568, 5, None),   # growth types
]
XLITEM_NAMES, XLITEM_TEXTS = 0x5B2380, 0x5B2480   # .xlitem's tables (tools\xl\items_xbe.py), item k at + 4 k
XLWEAP_NAMES = 0x641C00                           # .xlweap's (tools\xl\weapons_xbe.py)
XL_ITEMS = range(25, 40)                          # XL's items: the Xbox's + 2
XL_WEAPONS = range(130, 171)
# the Japanese XL disc's banner rows (2022 #5: 再開, 無双, フリー, VS, チャレンジ, 事典, オプション, オリジナルシナリオ)
# in the Xbox's order (1258 #24: CONTINUE twice, MUSOU ... OPTIONS; no ORIGINAL row: the user 30 Nov, each banner
# one mode off)
QUIT_ROWS = [0, 0, 1, 2, 3, 4, 5, 6]


class JpArchive:
    """the Japanese LINKDAT2 answering the US numbers (files that line up by size, in order; others the US file)"""

    def __init__(self, D, U):
        self.D, self.U = D, U
        us = [U.T[i][2] for i in range(len(U))]
        jp = [D.T[i][2] for i in range(len(D.T))]
        self.map = {}
        last = (0, 0)
        for a, b, n in difflib.SequenceMatcher(None, us, jp, autojunk=False).get_matching_blocks():
            # (a gap of as many files on both sides: the same files, another size (2027, 2030-2033: the Options'
            # and the intro's banks))
            if a - last[0] == b - last[1]:
                for k in range(a - last[0]):
                    self.map[last[0] + k] = last[1] + k
            for k in range(n):
                self.map[a + k] = b + k
            last = (a + n, b + n)
        self.T = U.T

    def __len__(self): return len(self.U)
    def entry(self, i): return self.U.entry(i)
    def get(self, i): return self.D.get(self.map[i]) if i in self.map else self.U.get(i)
    def head(self, i, n=64): return self.get(i)[:n]


def entry(D, i):
    return D.ptr_str(JP_TABLE_VA, i)


def us_entry(U_elf, i):
    p, = struct.unpack_from('<I', U_elf, US_TABLE - 0xFF800 + 4 * i)
    o = p - 0xFF800
    return U_elf[o:U_elf.index(b'\0', o)]


def jp_of(i):
    """the Japanese entry for US entry i (and its reading's, or None)"""
    for u, j, n, r in BLOCKS:
        if u <= i < u + n:
            return j + i - u, (r + i - u if r is not None else None)
    return None, None


def lists(D):
    """{US entry address: Japanese name} for every list entry BLOCKS pairs, and TABLES'"""
    out = {}
    for us, jp, n in TABLES:
        for k in range(n):
            out[us + 4 * k] = D.ptr_str(jp, k)
    for u, j, n, r in BLOCKS:
        for k in range(n):
            s = entry(D, j + k)
            if s:
                out[US_TABLE + 4 * (u + k)] = s
    return out


def strings_and_readings(D):
    slots, reads = {}, {}
    for i in XL_ITEMS:
        name, text = entry(D, i), entry(D, 80 + i)
        slots[XLITEM_NAMES + 4 * (i + 2)] = name
        slots[XLITEM_TEXTS + 4 * (i + 2)] = text
        reads[name] = entry(D, 40 + i)
    for i in XL_WEAPONS:
        name = entry(D, 156 + i)
        slots[XLWEAP_NAMES + 4 * i] = name
        reads[name] = entry(D, 328 + i)
    for k in range(15):   # (the bodyguards' weapons and items: drawn by the port, src/game/xl_bg_page.cpp)
        reads[entry(D, 500 + k)] = entry(D, 516 + k)
    for k in range(10):
        reads[entry(D, 120 + k)] = entry(D, 132 + k)
    return slots, {a: b for a, b in reads.items() if a and b}


def kr_quit_labels(stock, runan, out):
    r"""the main menu's orb labels with 한국어 (src/game/quit_game.cpp loads quit_labels.tm2 in 1258 #27's place): the
    Korean disc's labels (its 1258 #27 as the Korean menus serve it: CONTINUE, MUSSANG ...) and the port's QUIT GAME
    row (xl\runan\quit_labels.tm2's row 8), in the Korean picture's palette"""
    import make_quit as MQ
    import numpy as np
    kb = kr_xbox_file(stock, runan, out, 1258)
    k = MQ.Pic4(kb, MQ.tim2s(kb)[27])
    q_ = open(os.path.join(runan, 'quit_labels.tm2'), 'rb').read()
    q = MQ.Pic4(q_, 0)
    assert (k.w, k.h, q.h) == (160, 256, 288), (k.w, k.h, q.h)
    row = MQ.nearest(q.pal, k.pal)[q.ind[256:288]]
    open(os.path.join(out, 'quit_labels.tm2'), 'wb').write(MQ.write4(q.hdr, np.concatenate([k.ind, row], 0), k.pal))


def kr_xbox_file(stock, runan, out, f):
    """file f of the Xbox archive as the Korean menus serve it (lang/korean/xlm/base.ovl and base_tab.bin:
    tools/xl/kr_base.py, each file whole at its row), or None"""
    import port_japanese_text as PJ
    tab = os.path.join(out or '', 'base_tab.bin')
    if not out or not os.path.exists(tab):
        return None
    t = open(tab, 'rb').read()
    for k in range(struct.unpack_from('<I', t, 4)[0]):
        g, sec, cnt, size = struct.unpack_from('<4I', t, 8 + 16 * k)
        if g != f:
            continue
        lo = sec * 2048
        b = bytearray(size)
        for at, d in PJ.read_ovl(os.path.join(out, 'base.ovl')):
            l, h = max(at, lo), min(at + len(d), lo + size)
            if l < h:
                b[l - lo:h - lo] = d[l - at:h - at]
        return bytes(b)
    return None


def jp_xbox_file(stock, runan, f):
    """file f of the Xbox archive as the Japanese pack serves it (lang/japanese/base.ovl over the stock file), or
    None without the pack"""
    import port_japanese_text as PJ
    p = os.path.normpath(os.path.join(runan, '..', '..', 'lang', 'japanese', 'base.ovl'))
    if not os.path.exists(p):
        return None
    V = PJ.View(stock, runan)
    s, c, z = V.stock_tab[f]
    lo, hi = s * 2048, s * 2048 + z
    b = bytearray(V.get(f, False))
    for at, d in PJ.read_ovl(p):
        l, h = max(at, lo), min(at + len(d), hi)
        if l < h:
            b[l - lo:h - lo] = d[l - at:h - at]
    return bytes(b)


def pictures(D, out, stock=arch.XBOX, runan=arch.RUNAN):
    """XL's picture files the port cuts from the US banks, cut from the Japanese ones (each tool as it is, reading
    an archive that answers with the Japanese files): [(file, what)]"""
    U = arch.xl()
    J = JpArchive(D, U)
    made = []
    keep = arch.xl
    arch.xl = lambda: J
    try:
        def run(name, what, f):
            try:
                f()
                made.append((name, what))
            except (AssertionError, KeyError, ValueError, struct.error) as e:
                print(f'  {name}: the Japanese disc\'s pictures not as expected, left English ({e})')
        import make_getitem_bg as MG, make_bodyguards as MB, make_options as MOP, make_difficulty as MD
        import make_database as MDB, make_save_list as MS, make_select_label as MSL, make_menu as MM
        run('getitem_bg_title.tm2', 'BODYGUARD WEAPON / ITEM title', lambda: MG.main(out))
        run('bg_labels.tm2', 'bodyguard page labels', lambda: MB.main(os.path.join(out, 'bg_labels.tm2'), None, J))
        MOP.XBOX_OPTIONS = jp_xbox_file(stock, runan, 1275) if D.lang == 'jp' else kr_xbox_file(stock, runan, out, 1275)   # (the Japanese Xbox's セーブ/ロード bar)
        MOP.KANA_KEYBOARD = True   # (the editor's keyboard the disc's own, kana or Hangul: the name lists below)
        if D.lang == 'kr':   # (the Korean disc's 초보자 and 최강(맹장전): its Options bank is laid out as Moushouden's)
            MOP.MOUSHOUDEN, MOP.VH_NAME, MOP.VH_GLYPH = True, '맹장전', kr_glyphs(D)
            MOP.XBOX_WHOLE_BAR, MOP.BAR_ERASE = False, (173, 4, 214, 36)   # (XL's own bar, its "(PS2)" out)
        run('opt_*', 'XL Options pictures', lambda: MOP.main(out, None, J))
        MOP.XBOX_OPTIONS = None
        MOP.KANA_KEYBOARD = False
        MOP.MOUSHOUDEN, MOP.VH_NAME, MOP.VH_GLYPH = False, '猛将伝', None
        MOP.XBOX_WHOLE_BAR, MOP.BAR_ERASE = True, None
        run('difficulty.tm2', 'stage select difficulty', lambda: MD.main(os.path.join(out, 'difficulty.tm2'), None, J))
        run('db_labels.tm2', 'Database labels', lambda: MDB.main(out))
        run('save_list_*.tm2', 'save list', lambda: MS.main(out))
        run('select_label.tm2', 'select label', lambda: MSL.main(os.path.join(out, 'select_label.tm2')))
        run('menu_xtreme.tm2', 'XTREME / ORIGINAL bar', lambda: MM.main(os.path.join(out, 'menu_xtreme.tm2'), 22))
        # the main menu's banners with QUIT GAME (src/game/quit_game.cpp; with XL it loads quit_banners.tm2): the
        # Japanese XL disc's rows (2022 #5, 再開 ... オプション) and the base pack's ゲーム終了 row
        # (tools\xl\port_japanese_pack.py quit_banners_base)
        import port_japanese_pack as JPK
        # (한국어: 게임 종료 under QUIT GAME in the disc's rows' style: a heavy Myeongjo leaning as their lettering
        # (Nanum Myeongjo ExtraBold, SIL OFL: tools\xl\fonts; Malgun Gothic Bold without it), no wider than their
        # widest words; the caption in a serif bold italic as theirs; and the orb labels, the Korean disc's
        # (CONTINUE, MUSSANG ...) with QUIT GAME's row)
        caption = JPK.QUIT_CAPTION
        if D.lang == 'jp':
            word = JPK.QUIT_WORD
        else:
            myeongjo = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fonts', 'NanumMyeongjo-ExtraBold.ttf')
            word = (('게임 종료', myeongjo, 48, 1, 41, 47, 250, 0.12) if os.path.exists(myeongjo) else
                    ('게임 종료', 'malgunbd.ttf', 44, 0, 43, 40))
            caption = ('QUIT GAME', 'timesbi.ttf', 16, 0, 22, 15)
        run('quit_banners.tm2', 'main menu banners', lambda: open(os.path.join(out, 'quit_banners.tm2'), 'wb').write(
            JPK.quit_banners_base(J.get(2022), arch.xbox().get(1258), 5, QUIT_ROWS, word, caption)))
        if D.lang == 'kr':
            run('quit_labels.tm2', 'main menu orb labels', lambda: kr_quit_labels(stock, runan, out))
            # (the base game's main menu, XL off: the Korean disc's base banners, 재개 ... 옵션, and 게임 종료)
            run('quit_banners_base.tm2', 'base main menu banners', lambda: open(
                os.path.join(out, 'quit_banners_base.tm2'), 'wb').write(JPK.quit_banners_base(
                    kr_xbox_file(stock, runan, out, 1258), arch.xbox().get(1258), 24, None, word, caption)))
        # XL's 2037 pictures 3 (score labels: K.O.'S ... POINTS, COMBO) and 9 (the challenges' titles), as
        # tools\xl\port_musou_battles.py cuts them; XL's force banners (2036 blocks 0x13 / 0x12 / 0x27 / 0x26)
        def bank37():
            d = J.get(2037)
            n, = struct.unpack_from('<I', d, 0)
            sizes = struct.unpack_from('<%dI' % n, d, 4)
            at = [(4 + 4 * n + 15) & ~15]
            for s_ in sizes:
                at.append(at[-1] + 16 * s_)
            for k, name in ((3, 'score_labels.tm2'), (9, 'challenge_titles.tm2')):
                open(os.path.join(out, name), 'wb').write(d[at[k]:at[k] + 16 * sizes[k]])
        run('challenge_titles.tm2', 'challenge titles and score labels', bank37)
        def force_banners():
            b = J.get(2036)
            blk = lambda i: b[i * 18432:(i + 1) * 18432]
            open(os.path.join(out, 'force_banners.bin'), 'wb').write(blk(0x13) + blk(0x12) + blk(0x27) + blk(0x26))
        run('force_banners.bin', 'XL forces\' banners', force_banners)
        run('menu_bodyguard.tm2', 'NORMAL / WARRIOR BODYGUARD bar',
            lambda: MM.main(os.path.join(out, 'menu_bodyguard.tm2'), 23))
    finally:
        arch.xl = keep
    return made


def tim2_files(d):
    """[(offset, length)] of the whole TIM2 files in a bank (16-byte file header, then its pictures)"""
    out, k = [], d.find(b'TIM2')
    while k >= 0:
        if k + 16 <= len(d) and d[k + 4] == 4:
            n, = struct.unpack_from('<H', d, k + 6)
            at = k + 16
            for _ in range(n):
                if at + 4 > len(d):
                    break
                at += struct.unpack_from('<I', d, at)[0]
            if 0 < n < 64 and at <= len(d):
                out.append((k, at - k))
                k = d.find(b'TIM2', at)
                continue
        k = d.find(b'TIM2', k + 4)
    return out


def picture_pairs(a, b, out):
    """the pictures of two copies of a bank (same count), paired in order where the same length and different"""
    pa, pb = tim2_files(a), tim2_files(b)
    if len(pa) != len(pb):
        return
    for (oa, na), (ob, nb) in zip(pa, pb):
        x, y = a[oa:oa + na], b[ob:ob + nb]
        if na == nb and x != y and x[16:48] == y[16:48]:   # (the same picture header: size, format)
            out.setdefault(x, y)


def stage_select(D, V, J, U, stock, runan, runs, files, out):
    """the stage select's pictures XL's overlay rebuilds (tools\\xl\\port_musou_battles.py), rebuilt from the Japanese
    ones: the stage names (1270 #9, a 48-line row per map: the Xbox's, with XL's rows from its 2024 #9 for the maps it
    renames) from the Japanese Xbox's picture with the Japanese XL disc's rows at the same maps; the force names
    (1270 #11: XL's 2024 #11 rows 0-17, three empty, its 18-21 as 21-24) from the Japanese XL disc's"""
    import numpy as np
    from make_select import parts, pal, nibbles, pack
    jbase = jp_xbox_file(stock, runan, 1270) if D.lang == 'jp' else kr_xbox_file(stock, runan, out, 1270)
    xd, st = V.get(1270), V.get(1270, False)
    us24, jp24 = U.get(2024), J.get(2024)
    off = lambda d: [o for o, _ in tim2_files(d)]
    xo, so, uo, jo = off(xd), off(st), off(us24), off(jp24)
    at = V.tab[1270][0] * 2048
    # stage names
    px, ps, pu, pj = parts(xd, xo[9]), parts(st, so[9]), parts(us24, uo[9]), parts(jp24, jo[9])
    if jbase is not None and (px['w'], px['h']) == (ps['w'], ps['h']) == (304, 1104):
        bo = off(jbase)[9]
        pb = parts(jbase, bo)
        if (pb['w'], pb['h'], pb['tot']) == (px['w'], px['h'], px['tot']):
            to_x = np.array([int(np.argmin(((pal(xd, px) - c) ** 2).sum(1))) for c in pal(us24, pu)])
            # (by colour, alpha weighed most; a clear entry the base's clear one: by colour alone it took a half-clear
            # grey, a band behind the row)
            bp = pal(jbase, pb)
            def near(c):
                if c[3] == 0:
                    return int(np.argmin(bp[:, 3]))
                return int(np.argmin(((bp[:, :3] - c[:3]) ** 2).sum(1) + 16 * (bp[:, 3] - c[3]) ** 2))
            to_b = np.array([near(c) for c in pal(jp24, pj)])
            ind = nibbles(jbase, pb, 0, 1104).copy()
            moved = []
            for m in range(23):
                a, s_ = nibbles(xd, px, m * 48, 48), nibbles(st, ps, m * 48, 48)
                if (a == s_).all():
                    continue
                for r in range(pu['h'] // 48):
                    if (to_x[nibbles(us24, pu, r * 48, 48)] == a).all():
                        ind[m * 48:m * 48 + 48] = to_b[nibbles(jp24, pj, r * 48, 48)]
                        moved.append((m, r))
                        break
            # the merged Free Mode's base names for those maps (src/game/xl_merged_free.cpp, merged_stock_name_rows.bin:
            # per map its number, then its 48 rows as the picture stores them, in this picture's palette): the
            # Japanese Xbox's own rows (黄巾の乱 ... ; the English ones showed with 日本語, the user 30 Nov)
            rows = bytearray()
            for m, _ in moved:
                rows.append(m)
                rows += pack(nibbles(jbase, pb, m * 48, 48))
            open(os.path.join(out, 'merged_stock_name_rows.bin'), 'wb').write(bytes(rows))
            pic = bytearray(jbase[bo:bo + 16 + pb['tot']])
            pic[pb['io'] - bo:pb['io'] - bo + pb['img']] = pack(ind)
            runs.append((at + xo[9], bytes(pic)))
            print(f'  stage select names: the Japanese Xbox\'s, with the Japanese XL disc\'s rows (map, row) {moved}')
    # force names
    px, pj = parts(xd, xo[11]), parts(jp24, jo[11])
    if (px['w'], px['h'], pj['w'], pj['h']) == (184, 800, 184, 704):
        bpr = 92
        img = jp24[pj['io']:pj['io'] + 704 * bpr]
        new = img[:18 * 32 * bpr] + bytes(3 * 32 * bpr) + img[18 * 32 * bpr:22 * 32 * bpr]
        clut = jp24[pj['co']:pj['co'] + pj['clut']]
        if len(new) == px['img'] and len(clut) == px['clut']:
            runs.append((at + px['io'], new))
            runs.append((at + px['co'], clut))
            print('  stage select forces: the Japanese XL disc\'s names (黄巾軍 ... 貂蝉軍)')
    if 1270 not in files:
        files.append(1270)


def overlay_runs(D, runan, stock, out):
    """XL's overlay serves its own copies of the menu banks (the title ring 1258, Options, stage select, banners ...),
    which win over the Japanese pack's pictures: each English picture in them (XL's, matched with the US XL disc's,
    or the Xbox's, matched with the Japanese pack's) its Japanese one, as runs over the overlay's files
    (xl\\runan\\jp\\xl\\text.ovl, src/game/xl_mode.cpp's Japanese XL runs, served as the German pack's XL text)"""
    import port_japanese_text as PJ
    U = arch.xl()
    J = JpArchive(D, U)
    swap = {}
    for i in range(len(U)):
        if i in J.map and U.T[i][2] > 64:
            a = U.get(i)
            if a.find(b'TIM2') >= 0:
                b = J.get(i)
                if a != b:
                    picture_pairs(a, b, swap)
    n_xl = len(swap)
    V = PJ.View(stock, runan)
    pack = os.path.normpath(os.path.join(runan, '..', '..', 'lang', 'japanese'))
    if D.lang == 'jp' and os.path.exists(os.path.join(pack, 'base.ovl')):
        base = PJ.read_ovl(os.path.join(pack, 'base.ovl'))
        for f in range(PJ.NFILES):
            s, c, z = V.stock_tab[f]
            lo, hi = s * 2048, s * 2048 + z
            if not any(at < hi and at + len(d) > lo for at, d in base):
                continue
            a = V.get(f, False)
            b = bytearray(a)
            for at, d in base:
                l, h = max(at, lo), min(at + len(d), hi)
                if l < h:
                    b[l - lo:h - lo] = d[l - at:h - at]
            picture_pairs(a, bytes(b), swap)
    # the Korean menus: the base game's Korean pictures (lang\korean\xlm\base.ovl + base_tab.bin: tools\xl\kr_base.py),
    # each file read whole from its row (a file that grew lies past the archive)
    tab = os.path.join(out or '', 'base_tab.bin')
    if D.lang == 'kr' and out and os.path.exists(tab):
        base = PJ.read_ovl(os.path.join(out, 'base.ovl'))
        t = open(tab, 'rb').read()
        for k in range(struct.unpack_from('<I', t, 4)[0]):
            f, sec, cnt, size = struct.unpack_from('<4I', t, 8 + 16 * k)
            lo = sec * 2048
            b = bytearray(size)
            for at, d in base:
                l, h = max(at, lo), min(at + len(d), lo + size)
                if l < h:
                    b[l - lo:h - lo] = d[l - at:h - at]
            a = V.get(f, False)
            if len(a) == size:
                picture_pairs(a, bytes(b), swap)
    n_base = len(swap) - n_xl
    # the Challenge menu's course rows (2027 #8, src/game/xl_challenge.cpp draws each 384 x 64 row whole): the Japanese
    # disc's are 416 wide (速駆 目的地到達の速さを競うコース ...): in its place with the Japanese palette
    ua, ja_ = U.get(2027), J.get(2027)
    (uo, un), (jo, jn) = tim2_files(ua)[8], tim2_files(ja_)[8]
    uh = struct.unpack_from('<IIIHHBBBBHH', ua, uo + 16)
    jh = struct.unpack_from('<IIIHHBBBBHH', ja_, jo + 16)
    if uh[8:] == (4, 384, 256) and jh[8:] == (4, 416, 256):
        src = ja_[jo + 16 + jh[3]:jo + 16 + jh[3] + jh[2]]
        # Moushouden's own row (its name at the left, the description on the top line; src/game/xl_challenge.cpp
        # draws the record on the bottom line with 日本語), narrowed 416 -> 384 into the US picture's cell: the menu
        # draws it 416 x 64 again
        px = lambda y, x: (src[(y * 416 + x) // 2] >> (4 * (x & 1))) & 15
        cols = [x * 416 // 384 for x in range(384)]
        img = bytes(px(y, cols[2 * i]) | (px(y, cols[2 * i + 1]) << 4) for y in range(256) for i in range(192))
        pic = ua[uo:uo + 16 + uh[3]] + img + ja_[jo + 16 + jh[3] + jh[2]:jo + 16 + jh[3] + jh[2] + jh[1]]
        assert len(pic) == un
        swap[ua[uo:uo + un]] = pic
        print("  Challenge menu: the Japanese course rows (Moushouden's layout)")
    runs, files = [], []
    for f in range(PJ.NFILES):
        if V.tab[f] == V.stock_tab[f] and V.get(f) == V.get(f, False):
            continue   # (a file the overlay doesn't change: the Japanese pack's base pictures serve it)
        d = V.get(f)
        s, c, z = V.tab[f]
        hit = 0
        for o, n in tim2_files(d):
            r = swap.get(d[o:o + n])
            if r is not None:
                runs.append((s * 2048 + o, r))
                hit += 1
        if hit:
            files.append(f)
    # the title bank (1258): XL's title is 2022 #1 cut into the Xbox's 20 strips of 32 x 448 (tools\xl\
    # port_musou_battles.py title_and_opening), the Japanese one (真・三國無双2 猛将伝) cut the same; a picture XL kept
    # the Xbox's of (the ring's big MODE words, 368 x 896) the Japanese XL disc's 2022 picture of the same header
    import port_musou_battles as M
    xd, jd = V.get(1258), J.get(2022)
    xo, lo = M.pics(xd), M.pics(jd)
    s = V.tab[1258][0] * 2048
    src = M.parts(jd, lo[1])
    if (src['w'], src['h'], src['it']) == (640, 448, 5):
        img = jd[src['io']:src['io'] + 640 * 448]
        palb = jd[src['co']:src['co'] + 1024]
        for j in range(20):
            p = M.parts(xd, xo[1 + j])
            if (p['w'], p['h'], p['it']) != (32, 448, 5):
                break
            runs.append((s + p['io'], b''.join(img[y * 640 + 32 * j:y * 640 + 32 * j + 32] for y in range(448))))
            runs.append((s + p['co'], palb))
        else:
            print('  title: the Japanese XL disc\'s 真・三國無双2 猛将伝 in the 20 strips')
    stage_select(D, V, J, U, stock, runan, runs, files, out)
    # the Challenge's banks (tools\xl\port_musou_battles.py challenges: XL's 2036 end banners and 2038 loading titles
    # appended whole, challenges.bin pointing 1271 / 1259 at them while a challenge runs): the Japanese XL disc's, the
    # same sizes, over each copy (BALANCING ACT COMPLETED ...)
    cb = open(os.path.join(runan, 'challenges.bin'), 'rb').read()
    o, n_ch = 0, 0
    while o + 4 <= len(cb) and cb[o:o + 4] != b'DLGV':
        n, = struct.unpack_from('<I', cb, o)
        for k in range(n):
            xb, sec, cnt, size = struct.unpack_from('<4I', cb, o + 4 + 16 * k)
            src = {1271: 2036, 1259: 2038}.get(xb)
            if src is not None:
                d = J.get(src)
                if len(d) == size and d != U.get(src):
                    runs.append((sec * 2048, d))
                    n_ch += 1
        o += 4 + 16 * n
    print(f'  Challenge banners and titles: {n_ch} copies the Japanese XL disc\'s')
    # (after the Japanese Xbox's copy, if any: that one keeps the English words beside the kanji; the run laid last wins)
    jp_by_head = {}
    for o, n in tim2_files(jd):
        jp_by_head.setdefault(jd[o + 16:o + 48], []).append(jd[o:o + n])
    for o, n in tim2_files(xd) if getattr(D, 'title_words', True) else ():   # (中文: the base pack's ring words)
        c = jp_by_head.get(xd[o + 16:o + 48], [])
        if len(c) == 1 and len(c[0]) == n and c[0] != xd[o:o + n] and xd[o:o + n] == V.get(1258, False)[o:o + n]:
            runs.append((s + o, c[0]))
            print(f'  title bank: the Xbox\'s picture at {o:#x} ({n} bytes) the Japanese XL disc\'s')
    if 1258 not in files:
        files.append(1258)
    xd = os.path.join(out, 'xl')
    os.makedirs(xd, exist_ok=True)
    PJ.write_ovl(os.path.join(xd, 'text.ovl'), runs)
    PJ.write_ovl(os.path.join(xd, 'text_xbe.ovl'), [])
    xo = open(os.path.join(runan, 'xbe.ovl'), 'rb').read()
    key = f'key {len(xo)} {os.path.getsize(os.path.join(runan, "linkdataUS.ovl"))} {PJ.fnv64(xo):016x}'
    with open(os.path.join(xd, 'text.txt'), 'w') as f:
        f.write(key + '\n' + '\n'.join(str(i) for i in files) + '\n')
    print(f'  XL\'s banks: {n_xl} XL pictures and {n_base} of the Xbox\'s with Japanese copies; {len(files)} of the '
          f'overlay\'s files get them ({len(runs)} runs, {sum(len(d) for _, d in runs)} bytes): {files}')
    return files


# The lines the port writes itself (dw3::GermanFormat: the English line -> the pack's), here the Japanese XL disc's
# (its help lines, SLPM_651.70 VA; the same button codes as the Xbox's Japanese ones: M0 決定, M1 戻る) or, where it
# has none for that screen, its words put together (str)
# the words FORMATS puts together, in the Korean disc's own words (its pictures and help lines)
KR_WORDS = {
    # the Korean 2037 pictures 9 (질주 유성 연격 통일) and 5 (베스트타임 최고 격파수 포인트 획득 포인트)
    b'SPEED DEMON': '질주', b'BALANCING ACT': '유성', b'COMBO MANIA': '연격', b'IRONMAN': '통일',
    b'BEST TIME': '베스트타임', b"K.O.'S": '최고 격파수', b'COMBO PTS.': '포인트', b'SCORE': '획득 포인트',
    # help lines put together from the Korean help lines' words (선택, 결정, 되돌아가기)
    b'\x1bM6Select \x1bM7\x1bM8Page \x1bM0Enter \x1bM1Return': '\x1bM6선택　\x1bM7\x1bM8페이지 전환　\x1bM0결정　\x1bM1되돌아가기',
    b'\x1bM5Select \x1bM0Enter \x1bM1Return': '\x1bM5선택　\x1bM0결정　\x1bM1되돌아가기',
    b'Empty': '없음',
}
FORMATS = [
    # Options > Ranking's XL pages (src/game/xl_rank_pages.cpp): Moushouden's 2037 pictures 9 (速駆 流星 連撃 統一) and 5
    # (ベストタイム 最高撃破数 Point 獲得ポイント: its rows for BEST TIME, KO's, COMBO PTS., SCORE), as text
    (b'SPEED DEMON', '速駆'), (b'BALANCING ACT', '流星'), (b'COMBO MANIA', '連撃'), (b'IRONMAN', '統一'),
    (b'BEST TIME', 'ベストタイム'), (b"K.O.'S", '最高撃破数'), (b'COMBO PTS.', 'Point'), (b'SCORE', '獲得ポイント'),
    (b'\x1bM5Change \x1bM1Return', 0x2C82D0),                                        # the bodyguard page's edit
    (b'\x1bM5Select \x1bM7\x1bM8Xtreme/Original \x1bM0Play \x1bM1Return', 0x2C85F0),   # the Movie Gallery
    (b'\x1bM4Select \x1bM0Enter \x1bM1Return', 0x2C8230),                            # XL Options' slot list
    (b'\x1bM6Select \x1bM7\x1bM8Page \x1bM0Enter \x1bM1Return',
     '\x1bM6選択　\x1bM7\x1bM8ページ切り替え　\x1bM0決定　\x1bM1戻る'),                    # Character Reset
    (b'\x1bM5Select \x1bM0Enter \x1bM1Return', '\x1bM5選択　\x1bM0決定　\x1bM1戻る'),    # the body
    (b'\x1bM6Select \x1bM0Enter \x1bM1Delete \x1bM9\x1bM:End',
     0x2C8710),                                                                       # the keyboard, its □ ランダム too
    (b'\x1bM4Select \x1bM0Enter \x1bM9\x1bM:End', 0x2C8790),                         # the member list
    (b'\x1bM5Select \x1bM0Equip \x1bM1Return', 0x2C8820),     # the BG equipment page (XL help 0x37 / 0x38)
    (b'\x1bM6Select \x1bM0Equip \x1bM1Return', 0x2C82A0),
    (b'\x1bM4Select \x1bM5Exp Points', 0x2C8400),               # the Custom growth (XL help 0x1D / 0x1E)
    (b'\x1bM4Select \x1bM5Exp Points \x1bM0Next', 0x2C8420),
    # XL's forces 21-24 (src/game/xl_forces.cpp), the music player's XL track, Create Bodyguard Unit's empty slot
    (b"Diao Chan's Forces", 0x2C2430), (b"Lu Bu's Forces", 0x2C2438), (b'Nanman Forces', 0x2C23D0),
    (b'Special Stage', ('ovl', 0x2FA10)),
    (b'Empty', 'なし'),
    # the Options' messages (src/game/xl_options.cpp Message): the Japanese XL disc's LINKOVL.BNS (its options module)
    (b"Reset this officer's abilities back to their default settings?", ('ovl', 0x31E90)),
    (b'Officer Data has been changed. Do you wish to save?', ('ovl', 0x31EC0)),
    (b'Without saving, this Officer Data will not be updated the next time you play.', ('ovl', 0x31EF0)),
    (b'Is this Bodyguard Unit name OK?', ('ovl', 0x31D20)),
    (b'Are these names OK?', ('ovl', 0x31D50)),
    (b'Continue and save the current Bodyguard Data?', ('ovl', 0x31DA0)),
    (b'Without saving, you will be unable\nto use this Bodyguard Data the next time you play.', ('ovl', 0x31DE0)),
    (b'This Bodyguard Data is currently in use and cannot be changed.', ('ovl', 0x31C80)),
    (b'Clears the current Bodyguard Data and makes a new file. Do you wish to continue?', ('ovl', 0x31CD0)),
]
# the Movie Gallery's Xtreme set (src/game/xl_options.cpp kXtreme, " 1  Xtreme Legends" ...): the Japanese XL disc's
# 28 in LINKOVL.BNS from 0x2FE98 (１　猛将乱舞 ...), paired in order as the German disc's are
MOVIE_TITLES_AT = 0x2FE98
COND_US, COND_JP = 0x2CD180, 0x2C8E40   # the Conditions page's lines (SLUS / SLPM VAs)
STAGE_TITLES = 0x2374A8   # the Xbox's stage title table (23 maps' names, then from entry 24 their short names)
# other name tables the port names by their US addresses: (US table, Japanese table VA, entries): XL's stages' names
# and short names (the stage select's and the Rankings' lists: src/game/xl_musou.cpp kShortText ...)
TABLES = [(0x252870, 0x250A80, 23), (0x2528D0, 0x250AE0, 23)]


def formats(D):
    out = []
    for en, jp in FORMATS:
        if isinstance(jp, str):   # (words put together: the Korean disc's own in KR_WORDS, else left English)
            if D.lang == 'kr':
                if en in KR_WORDS:
                    out.append((en, D.text(KR_WORDS[en])))
                continue
            out.append((en, jp.encode('cp932')))
            continue
        t = D.ovl_str(jp[1]) if isinstance(jp, tuple) else \
            D.help_line(jp) if D.lang == 'kr' and b'\x1bM' in en else D.str_at(jp)
        if t and D.lang == 'kr' and b'\x1bM' in en:
            # (the Korean name keyboard's line pads with full-width spaces, "<M6>　선택　　<M0>　결정 ...": on the Xbox's
            # help bar it ran onto a second line; spaced as the disc's other help lines, one after each word)
            sp = D.text('　')
            import re as re_
            t = re_.sub(re_.escape(b'\x1bM') + b'(.)' + re_.escape(sp), b'\x1bM\\1', t, flags=re_.S)
            while sp + sp in t:
                t = t.replace(sp + sp, sp)
        if t:
            out.append((en, t))
    import vocals_help   # (the LANGUAGE and VOCALS rows' lines, in the disc's language)
    out += vocals_help.rows(D.lang, D.text)
    import port_german as PG
    for n, (en, t) in enumerate(zip(PG.MOVIE_TITLES_EN, D.ovl_strs(MOVIE_TITLES_AT, len(PG.MOVIE_TITLES_EN))), 1):
        out.append((b'%2d  %s' % (n, en), t))
    # the Conditions page's lines (src/game/xl_conditions.cpp, XL's own: SLUS 0x2CD180 ..): the Japanese XL disc's
    # list (SLPM 0x2C8E40 ..) is in the same order to its 19th; its 20th, 22nd are lines the US one hasn't
    # (または…の退却成功, 民の激減); the US 20th / 21st are its 21st / 5th
    def strs(buf, at, n):
        r = []
        while len(r) < n:
            while not buf[at]:
                at += 1
            e = buf.index(b'\0', at)
            r.append(buf[at:e])
            at = e
        return r
    us_elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    us = strs(us_elf, COND_US - 0xFF800, 21)
    jp = D.strs(COND_JP, 22) if D.lang == 'jp' else []
    pairs = []
    if D.lang == 'kr':
        # the Korean list keeps Moushouden's order with a line doubled and its last five elsewhere near: each US line
        # paired with a Korean one of the same shape (colour codes, %s, "or" / 또는 first), in order, then anywhere
        import re
        win, at = D.raw_window(COND_JP, 0x8000, 0x8000)
        def shape(s, kr):
            first = s.startswith('또는'.encode('euc-kr')) if kr else s.startswith(b'or ')
            return (tuple(re.findall(rb'\x1bG\d', s)), s.count(b'%s'), first)
        used = set()
        k = at
        for e in us:
            want = shape(e, False)
            hit = next((i for i in range(k, len(win)) if i not in used and shape(win[i], True) == want), None)
            if hit is None:
                hit = next((i for i in range(len(win)) if i not in used and shape(win[i], True) == want), None)
            if hit is not None:
                used.add(hit)
                k = hit + 1 if hit >= k else k
                pairs.append((e, D.enc(win[hit])))
        out += pairs
    if len(jp) == 22:
        pairs = [(us[k], jp[k]) for k in range(19)] + [(us[19], jp[20]), (us[20], jp[4])]
        assert all(e.count(b'%s') == j.count(b'%s') for e, j in pairs), pairs
        out += pairs
    # XL's default bodyguard units' names (SLUS 0x2B1528: 4 units of 0xB0, the name in 16 bytes, 8 members of 0x11 from
    # 0x11) shown as the Japanese XL disc's (SLPM 0x29A3D8: units 0x68 apart, the name and 8 members in 9 bytes each):
    # 蜀護衛隊 徐庶 ... 近衛隊 馬雲緑 ... (src/game/xl_bg_page.cpp etc. show a saved name that is still the default so)
    for u in range(4):
        ub = us_elf[0x2B1528 - 0xFF800 + 0xB0 * u:][:0xB0]
        jb = D.raw(0x29A3D8 + 0x68 * u, 0x68)
        names = [(ub[:16], jb[:9])] + [(ub[0x11 + 0x11 * i:0x22 + 0x11 * i], jb[9 + 9 * i:18 + 9 * i]) for i in range(8)]
        for e, j in names:
            e, j = e.split(b'\0')[0], D.enc(j.split(b'\0')[0])
            if e and j:
                out.append((e, j))
    # the port's lines with a name in them (kDongZhuoEscapes, kLiuBeiEscapes): 董卓, 劉備
    for en, ja, ko in ((b'Dong Zhuo', '董卓', '동탁'), (b'Liu Bei', '劉備', '유비')):
        for c in (b'1', b'3'):
            e = b'or \x1bG' + c + b'%s\x1bG7 escapes\n'
            j = dict(pairs).get(e)
            if j:
                out.append((e.replace(b'%s', en), j.replace(b'%s', D.text(ko) if D.lang == 'kr' else ja.encode('cp932'))))
    # 한국어: the port's notice for XTREME with none of XL's seven (src/game/xl_mode.cpp kSevenNotice; 日本語 has its
    # own there), worded as the Korean disc's "Original Scenarios" one (Moushouden's 0x2CA220)
    if D.lang == 'kr':
        out.append((b'In order to play the Xtreme Scenarios, one of the Other characters must be unlocked. Please '
                    b'select ORIGINAL from the Main Menu.',
                    D.text('맹장전 시나리오를 플레이하기 위해서는\n다른 캐릭터를 １명 이상\n사용 가능하게 할 필요가 있습니다．\n'
                           '모드선택의“오리지널”을\n선택하여 주십시오．')))
        # the bodyguards' count on the Equipment page (src/game/xl_equip_bg.cpp): the font's full-width digits, as the
        # Korean disc writes it (２, not the Latin 2: the user 1 Dec)
        for n in range(0, 21):
            out.append((b'%d' % n, D.text(''.join(chr(0xFF10 + int(c)) for c in str(n)))))
        # the Database's years' "～" (src/game/jp_names.cpp Dw3JpDatabaseYears: "birth～death", as the Korean disc)
        out.append((b'~', D.text('～')))
        # the QUIT GAME orb's question (src/game/quit_game.cpp kQuestion)
        out.append((b'Dynasty Warriors 3 will be closed. OK?', D.text('게임을 종료합니다．괜찮습니까?')))
    return out


def codes(ss):
    """the Shift-JIS codes in byte strings"""
    out = set()
    for s in ss:
        i = 0
        while i < len(s):
            c = s[i]
            if 0x81 <= c <= 0x9F or 0xE0 <= c <= 0xFC:
                out.add(c << 8 | s[i + 1]); i += 2
            else:
                i += 1
    return out


# The name editor's kana page (src/game/xl_options.cpp with 日本語): Moushouden's (LINKOVL.BNS, its options module, data
# at VA = file + 0x562800): a cell's choices (16 a row) from the pointer table at 0x58CB30 (53: あ .. の 0-24, は .. ん
# 25-49 row by row, 特殊漢字 英数文字 記号 50-52), their sizes (24 a row) at 0x58CC10. Moushouden draws them with the
# PS2's own kanji font; here only those the game's font has (the user 30 Nov): each list's first row (the kana: あぁアァ)
# as it is, the rest packed. name_lists.bin: "XLNL", u32 53, each: u16 rows, u16 0, rows x 16 u16 codes (0x8140 empty).
NAME_PTRS, NAME_SIZES, NAME_BASE = 0x58CB30, 0x58CC10, 0x562800


RANDOM_NAMES, RANDOM_STARTS, RANDOM_COUNTS = 0x58C320, 0x594450, 0x594460   # (LINKOVL, base NAME_BASE)
NAME_PICTURES = 2026   # (US numbering: the Japanese disc's LINKDAT2 1978) Moushouden's 53 lists drawn, 4-bit 384 wide


def name_lists(D, stock, out):
    """the kana name editor's lists (src/game/xl_options.cpp), all as Moushouden has them:
    - name_lists.bin: "XLNL", u32 53, per list u16 rows, u16 0, rows x 16 u16 Shift-JIS codes (0x8140 blank)
    - name_pics.bin: the lists drawn (LINKDAT2 1978's 53 TIM2s, 384 x 24 rows, 4-bit), packed as opt_body.bin
    - name_glyphs.bin: "XLNG", u32 count, the codes the Xbox font lacks (sorted, u32), then each one's 24 x 24 2-bit
      glyph (144 bytes, 4 pixels a byte, the first in the low bits) cut from those pictures: the same glyphs as the
      font's (checked: 阿 is pixel for pixel the Xbox's), given font slots as names use them
      (src/game/xl_japanese_text.cpp)"""
    ovl = D.img.read('LINKOVL.BNS')
    x = open(os.path.join(stock, 'default.xbe'), 'rb').read()
    import port_japanese_text as PJ, make_options as MOP
    secs = PJ.xbe_sections(x)
    def fo(va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw
    have = set(struct.unpack_from('<2128I', x, fo(0x222E60)))
    pics = MOP.entries(JpArchive(D, arch.xl()).get(NAME_PICTURES))
    assert len(pics) == 53, len(pics)
    blob = b'XLNL' + struct.pack('<I', 53)
    glyphs = {}
    for i in range(53):
        p, = struct.unpack_from('<I', ovl, NAME_PTRS - NAME_BASE + 4 * i)
        size, = struct.unpack_from('<I', ovl, NAME_SIZES - NAME_BASE + 4 * i)
        rows = size // 24
        codes = list(struct.unpack_from('<%dI' % (rows * 16), ovl, p - NAME_BASE))
        e = pics[i]
        w, h = struct.unpack_from('<HH', e, 0x24)
        assert (w, h) == (384, size), (i, w, h, size)
        px = np.frombuffer(e[64:64 + 192 * h], np.uint8)
        a = np.zeros((h, 384), np.uint8)
        a[:, 0::2] = (px & 15).reshape(h, 192)
        a[:, 1::2] = (px >> 4).reshape(h, 192)
        assert a.max() <= 3
        for k, c in enumerate(codes):
            if c != 0x8140 and c not in have and c not in glyphs:
                g = a[24 * (k // 16):24 * (k // 16) + 24, 24 * (k % 16):24 * (k % 16) + 24].reshape(-1, 4)
                glyphs[c] = (g[:, 0] | g[:, 1] << 2 | g[:, 2] << 4 | g[:, 3] << 6).astype(np.uint8).tobytes()
        blob += struct.pack('<HH', rows, 0) + struct.pack('<%dH' % len(codes), *codes)
    open(os.path.join(out, 'name_lists.bin'), 'wb').write(blob)
    open(os.path.join(out, 'name_pics.bin'), 'wb').write(MOP.pack(pics))
    # □ ランダム's names (0x57D410): 513 at 0x58C320; a unit's from the first 145, a member's from its body's range
    # (starts 0x594450, counts 0x594460: men, women, the big men, the Nanman women): "XLRN", u32 count, 4 starts,
    # 4 counts, count u32 offsets, the Shift-JIS names
    starts = struct.unpack_from('<4I', ovl, RANDOM_STARTS - NAME_BASE)
    counts = struct.unpack_from('<4I', ovl, RANDOM_COUNTS - NAME_BASE)
    n = max(a_ + c_ for a_, c_ in zip(starts, counts))
    names = []
    for i in range(n):
        q, = struct.unpack_from('<I', ovl, RANDOM_NAMES - NAME_BASE + 4 * i)
        names.append(ovl[q - NAME_BASE:ovl.index(bytes(1), q - NAME_BASE)] + bytes(1))
    at = 8 + 32 + 4 * n
    offs = []
    for nm in names:
        offs.append(at)
        at += len(nm)
    open(os.path.join(out, 'random_names.bin'), 'wb').write(
        b'XLRN' + struct.pack('<I', n) + struct.pack('<4I', *starts) + struct.pack('<4I', *counts)
        + struct.pack('<%dI' % n, *offs) + b''.join(names))
    for nm in names:
        for k_ in range(0, len(nm) - 1, 2):
            c = nm[k_] << 8 | nm[k_ + 1]
            assert c in have or c in glyphs, hex(c)
    keys = sorted(glyphs)
    open(os.path.join(out, 'name_glyphs.bin'), 'wb').write(
        b'XLNG' + struct.pack('<I', len(keys)) + struct.pack('<%dI' % len(keys), *keys) + b''.join(glyphs[c] for c in keys))
    print(f"  name editor: Moushouden's 53 lists, {len(keys)} characters the font lacks given as glyphs")


def kr_glyphs(D):
    """ch -> its 24 x 24 glyph (levels 0-3), cut from the Korean name editor's list pictures (every Hangul syllable,
    in the font's grey levels, as kr_name_lists cuts them)"""
    import make_options as MOP
    lists = D.name_lists()
    pics = MOP.entries(D.get(NAME_PICTURES - 48))

    cache = {}

    def glyph(ch):
        if ch not in cache:
            cache[ch] = cut(ch)
        return cache[ch]

    def cut(ch):
        c = int.from_bytes(ch.encode('euc-kr'), 'big')
        for i, codes in enumerate(lists):
            if c not in codes:
                continue
            k = codes.index(c)
            e = pics[i]
            w, h = struct.unpack_from('<HH', e, 0x24)
            px = np.frombuffer(e[64:64 + 192 * h], np.uint8)
            a = np.zeros((h, 384), np.uint8)
            a[:, 0::2] = (px & 15).reshape(h, 192)
            a[:, 1::2] = (px >> 4).reshape(h, 192)
            tot, clut, im, hdr = struct.unpack_from('<IIIH', e, 16)
            grey = np.array([e[16 + hdr + im + 4 * j] for j in range(16)], np.float64)
            a = np.clip(np.rint(grey / grey.max() * 3), 0, 3).astype(np.uint8)[a]
            return a[24 * (k // 16):24 * (k // 16) + 24, 24 * (k % 16):24 * (k % 16) + 24]
        raise KeyError(ch)
    return glyph


def kr_name_lists(D, out):
    """the Korean name editor (src/game/xl_options.cpp with 한국어): its 16 lists (ㄱ ... ㅎ's syllables, 영수문자,
    기호) as name_lists.bin, its list pictures (LINKDAT2 1978: 16) as name_pics.bin, the glyphs of the syllables the
    Korean font lacks (cut from those pictures; their codes korean.Codec.extend's) as name_glyphs.bin, and its random
    names (the Korean disc's table at Moushouden's places) as random_names.bin: the Japanese editor's formats"""
    import make_options as MOP
    import korean as KO
    lists = D.name_lists()
    pics = MOP.entries(D.get(NAME_PICTURES - 48))   # (the Japanese / Korean disc's numbering: 1978)
    assert len(pics) == len(lists) == 16, (len(pics), len(lists))
    blob = b'XLNL' + struct.pack('<I', 16)
    glyphs = {}
    more = set(D.more)
    for i, codes in enumerate(lists):
        e = pics[i]
        w, h = struct.unpack_from('<HH', e, 0x24)
        assert w == 384 and h == len(codes) // 16 * 24, (i, w, h, len(codes))
        px = np.frombuffer(e[64:64 + 192 * h], np.uint8)
        a = np.zeros((h, 384), np.uint8)
        a[:, 0::2] = (px & 15).reshape(h, 192)
        a[:, 1::2] = (px >> 4).reshape(h, 192)
        # (16 greys -> the font's 4 levels by the picture's grey ramp, as tools\xl\port_korean.py's font: then the
        # glyphs the font has match its own, at the same place)
        tot, clut, im, hdr = struct.unpack_from('<IIIH', e, 16)
        grey = np.array([e[16 + hdr + im + 4 * j] for j in range(16)], np.float64)
        a = np.clip(np.rint(grey / grey.max() * 3), 0, 3).astype(np.uint8)[a]
        row = []
        for k, c in enumerate(codes):
            if not c or c == KO.SPACE or c not in D.codec.index:
                row.append(0x8140)
                continue
            p = D.codec.pseudo(c)
            row.append(p)
            if c in more and p not in glyphs:
                g = a[24 * (k // 16):24 * (k // 16) + 24, 24 * (k % 16):24 * (k % 16) + 24].reshape(-1, 4)
                glyphs[p] = (g[:, 0] | g[:, 1] << 2 | g[:, 2] << 4 | g[:, 3] << 6).astype(np.uint8).tobytes()
        blob += struct.pack('<HH', len(row) // 16, 0) + struct.pack('<%dH' % len(row), *row)
    open(os.path.join(out, 'name_lists.bin'), 'wb').write(blob)
    open(os.path.join(out, 'name_pics.bin'), 'wb').write(MOP.pack(pics))
    keys = sorted(glyphs)
    open(os.path.join(out, 'name_glyphs.bin'), 'wb').write(
        b'XLNG' + struct.pack('<I', len(keys)) + struct.pack('<%dI' % len(keys), *keys) + b''.join(glyphs[c] for c in keys))
    # random names: the table, starts and counts at Moushouden's places
    tr = D.tr
    names_at, starts_at, counts_at = tr(RANDOM_NAMES), tr(RANDOM_STARTS), tr(RANDOM_COUNTS)
    # (the table's code reference came across 0x10000 off, its lo half's carry: 0x5B3C80 for the Korean 0x5A3C80,
    # empty names; the place whose first entry is a name is taken)
    def is_name(at):
        p = tr.K.u32(at)
        s = D._cstr(p) if p else b''
        return 2 <= len(s) <= 16 and all(c >= 0xA1 for c in s)
    names_at = next((c for c in (names_at, names_at - 0x10000, names_at + 0x10000) if is_name(c)), names_at)
    starts = [tr.K.u32(starts_at + 4 * i) for i in range(4)]
    counts = [tr.K.u32(counts_at + 4 * i) for i in range(4)]
    n = max(a_ + c_ for a_, c_ in zip(starts, counts))
    names = [D.enc(D._cstr(tr.K.u32(names_at + 4 * i))) + bytes(1) for i in range(n)]
    at, offs = 8 + 32 + 4 * n, []
    for nm in names:
        offs.append(at)
        at += len(nm)
    open(os.path.join(out, 'random_names.bin'), 'wb').write(
        b'XLRN' + struct.pack('<I', n) + struct.pack('<4I', *starts) + struct.pack('<4I', *counts)
        + struct.pack('<%dI' % n, *offs) + b''.join(names))
    print(f'  name editor: the Korean disc\'s 16 lists, {len(keys)} syllables the font lacks given as glyphs, {n} '
          f'random names')


ENDINGS_JP = 2763   # the Japanese disc's LINKDAT2 2763-2766: XL's 2858-2861 (tools/xl/make_endings.py) in Japanese


def endings(D, out):
    """XL's Musou endings in Japanese for the seven (src/game/xl_musou.cpp swaps them in; XlRunanFile serves the
    jp folder with 日本語): the files as they are, entry for entry XL's, with their own line breaks, as the Japanese Xbox's files
    7-10 have theirs (the pictures are the same on both discs). Returns the codes they use"""
    codes = set()
    for k in range(4):
        d = D.get(ENDINGS_JP + k)
        n, = struct.unpack_from('<I', d, 0)
        assert n == (41, 161, 19, 54)[k], (k, n)
        if D.lang == 'kr':   # (the ending's tokens, $player $force $ko ..., kept ASCII: the codec widens letters)
            import korean as KO, re
            tok = re.compile(rb'(\$[A-Za-z]+)')
            d = KO.pack_strtab([b''.join(p if tok.fullmatch(p) else D.codec.encode(p, half=True) if p else p
                                         for p in tok.split(KO.wrap_lines(t)))
                                for t in KO.strtab(d)])   # (broken as the PS2 ending: korean.wrap_ending)
        open(os.path.join(out, f'ending_text{7 + k}.bin'), 'wb').write(d)
        for i in range(n):
            o, = struct.unpack_from('<I', d, 4 + 4 * i)
            t = d[o:d.index(bytes(1), o)]
            j = 0
            while j < len(t):
                c = t[j]
                if (0x81 <= c <= 0x9F or 0xE0 <= c <= 0xFC) and j + 1 < len(t):
                    codes.add(c << 8 | t[j + 1])
                    j += 2
                else:
                    j += 1
    print("  endings: the seven's Musou endings in Japanese (LINKDAT2 2763-2766)")
    return codes


def main(D, runan, stock=arch.XBOX, out=None):
    """writes xl\\runan\\jp (or out: the Korean pack's lang\\korean\\xlm, D a tools\\xl\\xl_src.KrSrc); returns the
    Shift-JIS codes it uses"""
    import xl_src
    if not hasattr(D, 'ptr_str'):
        D = xl_src.JpSrc(D)
    out = out or os.path.join(runan, 'jp')
    os.makedirs(out, exist_ok=True)
    L = lists(D)
    with open(os.path.join(out, 'lists.txt'), 'wb') as f:
        f.write(b''.join(b'%X ' % va + s + b'\n' for va, s in sorted(L.items())))
    slots, reads = strings_and_readings(D)
    JS.write(os.path.join(out, 'strings.bin'), slots)
    # XL's stages' titles for XTREME (src/game/lang_german.cpp: applied with XTREME only): the Xbox's title table
    # (0x2374A8: 23 maps' names, then at 24 their short names; XL changes some in place: Diao Chan's Escape ...) at the
    # Japanese XL disc's (0x250A80 names, 0x250AE0 short names: 貂蝉千里行 ...)
    xtreme = {}
    for k in range(23):
        for us, jp in ((STAGE_TITLES, 0x250A80), (STAGE_TITLES + 4 * 24, 0x250AE0)):
            xtreme[us + 4 * k] = D.ptr_str(jp, k)
    JS.write(os.path.join(out, 'xtreme.bin'), xtreme)
    JS.write_readings(os.path.join(out, 'readings.bin'), reads)
    F = formats(D)
    with open(os.path.join(out, 'formats.bin'), 'wb') as f:   # (lang_german.cpp's format: KRFM, n, {len, en, len, jp})
        f.write(b'KRFM' + struct.pack('<I', len(F)) +
                b''.join(struct.pack('<I', len(e)) + e + struct.pack('<I', len(j)) + j for e, j in F))
    if D.lang == 'jp':   # (Moushouden's kana editor; the Korean disc's Hangul one: kr_name_lists)
        name_lists(D, stock, out)
    else:
        kr_name_lists(D, out)
    ending_codes = endings(D, out)
    made = pictures(D, out, stock, runan)
    overlay_runs(D, runan, stock, out)
    used = codes(list(L.values()) + list(slots.values()) + list(reads.values()) + [j for _, j in F]) | ending_codes
    print(f'XL menus in Japanese: {len(L)} list names, {len(slots)} item / weapon strings, {len(reads)} readings, '
          f'{len(made)} picture sets ({", ".join(w for _, w in made)}) -> {out}')
    return used


def main_kr(kr_path, jp_path, runan=arch.RUNAN, out=None, stock=arch.XBOX):
    r"""the Korean pack's XL menus (lang\korean\xlm beside xl\runan's game folder): the Korean XL disc read at
    Moushouden's addresses (tools\xl\xl_src.py KrSrc: Moushouden's disc for the places, the Korean one for the
    words and pictures); the Korean pack's voices and text are not touched"""
    import port_japanese_text as PJ, xl_src
    out = out or os.path.normpath(os.path.join(runan, '..', '..', 'lang', 'korean', 'xlm'))
    os.makedirs(out, exist_ok=True)
    S = xl_src.KrSrc(PJ.JpDisc(kr_path, 'kr'), PJ.JpDisc(jp_path))
    main(S, runan, stock, out)
    if S.missing:
        print('  Moushouden places with no Korean one:', S.missing)
    if S.codec.missing:
        print('  codes the Korean font lacks:', {hex(c): n for c, n in S.codec.missing.items()})


if __name__ == '__main__':
    import port_japanese_text as PJ
    if sys.argv[1:2] == ['--kr']:   # --kr <Korean XL disc> <Japanese XL disc> [xl\runan] [out]
        main_kr(sys.argv[2], sys.argv[3], *sys.argv[4:6])
    else:
        main(PJ.JpDisc(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else arch.RUNAN)
