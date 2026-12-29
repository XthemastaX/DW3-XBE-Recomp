r"""The 中文 PS2 language pack: the base game in Traditional Chinese from the player's Taiwanese PS2 release
(【PS2】真三国无双2台配中文语音版, SLPM-65163: text, its Mandarin dub, combat voices, the stage movies' sound), XL's part
later from the Remaster (notes\chinese_tw.md). Picked with the Options' LANGUAGE row (中文 PS2) or F1 > Language >
Japanese slot: it fills the game's Japanese setting (Subtitles: Japanese, Vocals: Japanese) as the Korean pack does
(src/game/lang_korean.cpp, pack 2). Without the pack nothing changes.

    py -3 port_chinese_ps2.py <Taiwanese disc: image or folder> <out pack folder> [stock game folder] [XL overlay folder]
                              [--no-voices] [--no-movies] [--ttf <font file>]
                              [--menus <Japanese Xbox folder> <Japanese XL disc>]
                              [--remaster-audio <the Remaster's Content folder> --vgmstream <vgmstream-cli.exe>]
                              [--re]   (中文 RE: lang\chinese_re, needs --menus and --remaster)
    py -3 port_chinese_ps2.py <Taiwanese disc> - [stock] [overlay] --make-maps <Japanese XL disc>   (development)

The pack is the Korean pack's format (tools\xl\port_korean.py has the file list) in lang\chinese_ps2, plus
font_more.bin (the font's codes past the table's 2128: src/game/xl_japanese_text.cpp XlKanjiServedPack).

The disc is base DW3 only. Its LINKDATA (table SLPM_651.63 0x1F0FC4, 2074 files) has the numbering of the Japanese
base game's (Moushouden's SLPM_650.53 0x1EEA84) and the Korean disc's, so the Korean pack's file pairs
(korean_maps.BASE_FILES: which Xbox Japanese file is which base LINKDATA file) hold for it unchanged. Its text is Big5,
re-encoded by tools\xl\chinese.py; its font (KANJI.TM2, the Xbox's own layout; code table 0x1D1360, 2179 Big5 codes)
gives the glyphs, a TrueType font the few it lacks. Program strings (officer, unit, force names, the notices'
Japanese rows): the Japanese and Taiwanese base executables' string pointers lined up (chinese_maps.STRING_SLOTS,
made once with --make-maps against the Japanese XL disc, numbers only). Voices: the clip table SLPM_651.63 0x1D71B0
(4422 entries {sector, size, 0, 0}): Xbox Japanese clip c = entry c + 1 (lengths correlate 0.93-0.99 at that
shift, but for the Musou-only stages' characters it has no line for: UNSURE_CLIPS); the
narration table 0x1E8740 (205 entries) = the Xbox's 205 base paragraphs. Combat voices: its LINKDATA's sound banks
(HD 1187 / 1190 / 1192-1232, a Mandarin re-record) by the Japanese banks' line order (korean_maps.PV_SLOTS /
GV_SRC). Movies: MOVIE\S*.PSS, the Japanese disc's video with the Mandarin dub, as audio patches for the stock English
movies (base_movie\*.xap)."""
import json, os, struct, sys
from multiprocessing import Pool

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
sys.path.insert(0, os.path.join(HERE, '..', 'voices'))
import numpy as np
import arch
import discs
import chinese as C
import korean as K
import port_korean as PK
from port_japanese_text import View, write_ovl

TW_ELF = 'SLPM_651.63'
TW_BASE_TAB, BASE_FILES = 0x1F0FC4, 2074
TW_VOICE_TAB, TW_VOICE_N, CLIP_SHIFT = 0x1D71B0, 4422, 1   # Xbox clip c = entry c + 1
TW_NARR_TAB, TW_NARR_N = 0x1E8740, 205                     # = the Xbox's base paragraphs
XBOX_CLIPS = 4421
# Xbox clips 2209-2577: the in-battle lines of the Musou-only maps 20-22 (Mountain Bandits, Rogue Fortress, Wu Navy):
# 364 + the s16 table at 0x1F3838 [9 map + side] + record, 41 records (characters) a side; the Taiwanese program has
# the same table (0x1EA660). The Taiwanese disc voices only the characters who play those stages in its Musou Mode
# (8, 8 and 3 records): its dialogue file there (base file 1622 + 2 map, the pieces in the clips' side order) has
# their lines and "Ｄｍｙ" for the rest. Those 57 clips pair at entry c + 1 (lengths 0.97 against the Japanese
# takes); the clips under a Dmy record are no line of the Xbox's (musou_only_voiced). 4 Dec.
UNSURE_CLIPS = (2209, 2578)
MUSOU_ONLY = {20: 2209, 21: 2332, 22: 2455}   # (map: its first clip; side s, record r: + 41 s + r)


def musou_only_voiced(img, elf):
    """the Xbox clips in UNSURE_CLIPS the Taiwanese disc has the line of (its record's piece not "Ｄｍｙ")"""
    from port_japanese_text import dialogue_pieces
    B = PK.Bns(img, 'LINKDATA.BNS', PK.ps2_table(elf, TW_BASE_TAB))
    dmy = 'Ｄｍｙ'.encode('cp950')
    out = set()
    for m, first in MUSOU_ONLY.items():
        recs, _ = dialogue_pieces(B.get(1622 + 2 * m))
        for r, (_, _, pieces) in enumerate(recs):
            for side, piece in enumerate(pieces[:3]):
                text = piece[:K.text_run(piece)].rstrip(b'\x00')
                if text and not text.startswith(dmy):
                    out.add(first + 41 * side + r)
    return out


def drop_unvoiced(img, elf, clips):
    """clips without UNSURE_CLIPS' clips the Taiwanese disc has no line for (the game's Japanese plays there)"""
    keep = musou_only_voiced(img, elf)
    out = {c: d for c, d in clips.items() if not (UNSURE_CLIPS[0] <= c < UNSURE_CLIPS[1]) or c in keep}
    print(f'  Musou-only stages: {len(keep)} of the Taiwanese disc lines kept, {len(clips) - len(out)} dropped')
    return out
PACK_FORMAT = 1
MAPS = os.path.join(HERE, 'chinese_maps.py')


def check_tw(path):
    img = discs.Ps2Image(path)
    if not img.has(TW_ELF) or not img.has('LINKDATA.BNS') or not img.has('VOICE.BNS'):
        raise SystemExit(f'{path}: not the Taiwanese PS2 release (no {TW_ELF} / LINKDATA.BNS / VOICE.BNS)')
    return img


def tw_bns(img):
    return PK.Bns(img, 'LINKDATA.BNS', PK.ps2_table(img.read(TW_ELF), TW_BASE_TAB))


def chinese_text(s):
    """a real Chinese string (Big5 that decodes, with some Chinese text: han, bopomofo (the Database's index tabs
    ㄅㄆㄇ...), full-width forms): a pointer to it may be redirected"""
    try:
        t = s.decode('cp950')
    except UnicodeDecodeError:
        return False
    return any(C.chinese_text_char(ch) for ch in t)


def jp_pointer_at(jelf, xbe_run, k):
    """the Japanese executable's file offset of the pointer that is entry k of xbe_run (the Xbox table's strings in
    order): the place whose neighbours name the same strings (a short string such as a notice is in several tables)"""
    dj = PK.elf_delta(jelf)
    n = len(jelf) // 4
    words = struct.unpack_from('<%dI' % n, jelf)
    s = xbe_run[k]
    o = jelf.find(b'\0' + s + b'\0')
    best, score = None, 0
    while o >= 0:
        want = o + 1 + dj
        for p in (i * 4 for i, w in enumerate(words) if w == want):
            hits = 0
            for d in range(-k, len(xbe_run) - k):
                q = p + 4 * d
                if 0 <= q < len(jelf) - 4 and xbe_run[k + d] is not None:
                    v = words[q // 4] - dj
                    if 0 < v < len(jelf) and jelf[v - 1] == 0 and PK.cstr(jelf, words[q // 4]) == xbe_run[k + d]:
                        hits += 1
            if hits > score:
                best, score = p, hits
        o = jelf.find(b'\0' + s + b'\0', o + 1)
    return best if score >= min(3, len([x for x in xbe_run if x is not None])) else None


def _han(t):
    return {ch for ch in t if '㐀' <= ch <= '鿿'}


def pointer_shift_pairs(jelf, telf, j2t, wanted, xp):
    """{Japanese string: Taiwanese pointer offset} for wanted strings string_pointers left unpaired (a table both
    executables have that the gap matcher misses, such as the battle notices', 0x1EE90C / 0x1F0E4C): per run of the
    Xbox's neighbouring pointers (xp: its (pointer VA, Japanese string)), the Japanese table's place (the neighbours
    naming the same strings), then the Taiwanese table's: the shift, in whole entries around the nearest paired
    pointer's and the data's most common one, whose strings share the most han with the Japanese ones (Japanese kanji
    and the Taiwanese characters are mostly the same: 奇襲部隊出現)"""
    import bisect, collections
    dj, dt = PK.elf_delta(jelf), PK.elf_delta(telf)
    by_va = dict(xp)
    pos = []   # (Japanese pointer offset, its shift) for the paired strings
    for s, to in j2t.items():
        o = jelf.find(b'\0' + s + b'\0')
        if o < 0:
            continue
        p = jelf.find(struct.pack('<I', o + 1 + dj))
        if p >= 0 and p % 4 == 0:
            pos.append((p, to - p))
    pos.sort()
    keys = [p for p, _ in pos]
    common = collections.Counter(d for _, d in pos).most_common(1)[0][0] if pos else 0

    def tw_at(to):
        if not 0 <= to <= len(telf) - 4:
            return None
        v, = struct.unpack_from('<I', telf, to)
        o2 = v - dt
        if not (0 < o2 < len(telf) and telf[o2 - 1] == 0):
            return None
        s = PK.cstr(telf, v)
        return s if chinese_text(s) else None
    out = {}
    for va, s in xp:
        if s not in wanted or s in out:   # (each unpaired entry pins its run in turn: one may not pin, another may)
            continue
        lo = va
        while lo - 4 in by_va:
            lo -= 4
        hi = va
        while hi + 4 in by_va:
            hi += 4
        run = [by_va.get(v) for v in range(lo, hi + 4, 4)]
        k0 = (va - lo) // 4
        p = jp_pointer_at(jelf, run, k0)
        if p is None:
            continue
        p0 = p - 4 * k0   # (the Japanese table's entry 0; entry k at p0 + 4 k where it names the same string)
        jp = [p0 + 4 * k if 0 <= p0 + 4 * k < len(jelf) - 4 and run[k] is not None and
              PK.cstr(jelf, struct.unpack_from('<I', jelf, p0 + 4 * k)[0]) == run[k] else None for k in range(len(run))]
        j = bisect.bisect_left(keys, p)   # (the pinned pointer's neighbours: p0 is only arithmetic)
        bases = {common} | {pos[q][1] for q in (j - 1, j) if 0 <= q < len(keys) and abs(keys[q] - p) <= 0x1000}
        best, score = None, 0.0
        for b in bases:
            for m in range(-16, 17):
                d, sc = b + 4 * m, 0.0
                for k, pj in enumerate(jp):
                    if pj is None:
                        continue
                    t = tw_at(pj + d)
                    if t is None:
                        continue
                    a, c = _han(run[k].decode('cp932', 'replace')), _han(t.decode('cp950', 'replace'))
                    if a:
                        sc += len(a & c) / len(a)
                if sc > score:
                    best, score = d, sc
        if best is None or score < 1.5:
            continue
        for k, pj in enumerate(jp):
            if pj is not None and run[k] in wanted and tw_at(pj + best) is not None:
                out.setdefault(run[k], pj + best)
    return out


# --------------------------------------------------------------------------------------------------- the maps ---

def make_maps(jp_path, img, stock):
    """chinese_maps.py: the program string pointers (Xbox pointer VA -> the Taiwanese executable's file offset of the
    pointer naming its string), and a check of the combat banks' line order against the Japanese disc's"""
    jp_img = discs.check_jp_xl(jp_path)
    jelf, telf = jp_img.read(PK.JP_BASE_ELF), img.read(TW_ELF)
    j2t = PK.string_pointers(jelf, telf)
    xbe = open(os.path.join(stock, 'default.xbe'), 'rb').read()

    def ok(to):
        return chinese_text(PK.cstr(telf, struct.unpack_from('<I', telf, to)[0]))
    xp = PK.xbe_jp_pointers(xbe, PK.xbe_sections(xbe))
    j2t = {s: to for s, to in j2t.items() if ok(to)}
    for _ in range(2):   # (the second pass anchored on the first's: a table's later run, such as the death lines)
        j2t.update(pointer_shift_pairs(jelf, telf, j2t, {s for _, s in xp if s not in j2t}, xp))
    ptrs = [[va, j2t[s]] for va, s in xp if s in j2t]
    # the combat banks: the Taiwanese lines' lengths against the Japanese ones' in the same order (a bank recorded in
    # another order shows as a low correlation)
    jb = PK.Bns(jp_img, 'LINKDATA.BNS', PK.ps2_table(jelf, PK.JP_BASE_TAB))
    tb = tw_bns(img)
    odd = []
    for c in range(41):
        a = [PK.vag_seconds(r, d) for r, d in PK.vag_bank(jb, PK.PV_HD + c)]
        b = [PK.vag_seconds(r, d) for r, d in PK.vag_bank(tb, PK.PV_HD + c)]
        if len(a) != len(b) or np.corrcoef(a, b)[0, 1] < 0.5:
            odd.append(c)
    with open(MAPS, 'w', encoding='utf-8', newline='\n') as f:
        f.write('"""Made by port_chinese_ps2.py --make-maps (numbers only: which Xbox pointer takes which Taiwanese '
                'string;\nno game data). A .py so the release ships it with the tools."""\n')
        f.write('STRING_SLOTS = ' + json.dumps(ptrs) + '\n')
        f.write('ODD_COMBAT_BANKS = ' + json.dumps(odd) + '   # characters whose banks may not be in the Japanese order\n')
    print(f'maps: {len(ptrs)} string pointers; combat banks out of the Japanese order: {odd or "none"} -> {MAPS}')


# --------------------------------------------------------------------------------------------------- the text ---

def build_base(V, tb, codec):
    """{Xbox file: its Chinese bytes}: the Korean pack's pairs (korean_maps.BASE_FILES) with the Taiwanese files"""
    import korean_maps
    new = {}
    for x, i, mode, *perm in korean_maps.BASE_FILES:
        t = tb.get(i)
        if mode == 'whole':   # (1262, the intro bank, too: its paragraphs fit the Xbox's 21 x 4 box as they are)
            new[x] = K.encode_file(codec, t)
        elif mode == 'perm':   # the lines in the Xbox file's order per record
            recs = []
            for r, order in zip(K.entries(t), perm[0]):
                ps = K.entries(r)
                recs.append(K.pack_entries([K.encode_entry(codec, ps[q]) for q in order]))
            new[x] = K.pack_entries(recs, 4)
        else:   # 'script': the Xbox's script with the Taiwanese text section
            d = V.get(x, False)
            n, = struct.unpack_from('<I', d, 0)
            offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
            secs = [d[offs[a]:offs[a + 1]] for a in range(n)]
            secs[1] = K.encode_section(codec, PK.section(t, 1))
            new[x] = K.pack_entries(secs, 4)
    return new


def program_strings(img, codec, slots):
    telf = img.read(TW_ELF)
    out = []
    for va, to in slots:
        s = PK.cstr(telf, struct.unpack_from('<I', telf, to)[0])
        out.append((va, codec.encode(s)))
    return out


# ------------------------------------------------------------------------------------------------- the voices ---

def voices(img, elf):
    """{Xbox clip: Mandarin clip (Xbox ADPCM WAV)} and {paragraph: narration}"""
    T = [struct.unpack_from('<2I', elf, TW_VOICE_TAB + 16 * i) for i in range(TW_VOICE_N)]
    N = [struct.unpack_from('<2I', elf, TW_NARR_TAB + 16 * i) for i in range(TW_NARR_N)]
    f, base = img.open_range('VOICE.BNS')
    path = f.name
    want = {c: c + CLIP_SHIFT for c in range(XBOX_CLIPS) if c + CLIP_SHIFT < TW_VOICE_N and T[c + CLIP_SHIFT][1]}
    paras = {p: p for p in range(TW_NARR_N) if N[p][1] > 2048}
    jobs = sorted(set(want.values()))
    with Pool() as p:
        enc = dict(zip(jobs, p.map(PK.enc_job, [(path, base + T[k][0] * 2048, T[k][1]) for k in jobs], chunksize=16)))
        nar = dict(zip(sorted(paras), p.map(PK.enc_job, [(path, base + N[q][0] * 2048, N[q][1]) for q in sorted(paras)],
                                             chunksize=8)))
    return {c: enc[k] for c, k in want.items()}, nar


def write_voices(out, clips, nar):
    blob, rows = bytearray(), []
    for c in sorted(clips):
        d = clips[c]
        rows.append((c, (PK.VOICE_BASE + len(blob)) // 2048, len(d)))
        blob += d + bytes(-len(d) % 2048)
    prow = []
    for k in sorted(nar):
        d = nar[k]
        prow.append((k, (PK.VOICE_BASE + len(blob)) // 2048, len(d)))
        blob += d + bytes(-len(d) % 2048)
    open(os.path.join(out, 'voice.dat'), 'wb').write(blob)
    with open(os.path.join(out, 'voice.bin'), 'wb') as f:
        f.write(b'KRVO' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<3I', *r) for r in rows))
        f.write(struct.pack('<I', len(prow)) + b''.join(struct.pack('<3I', *r) for r in prow))
    print(f'voices: {len(rows)} clips, {len(prow)} narration paragraphs, {len(blob) / 2 ** 20:.0f} MB '
          )


def combat(img, stock, out):
    """the Mandarin combat voices: the Korean pack's builder (port_korean.combat) with the Taiwanese banks, by the
    Japanese banks' line order (korean_maps) and the user's by-ear labels over it (chinese_labels.py: the 中文 PS2
    Combat Voice Check picker, as korean_labels.py for the Korean disc)"""
    import korean_maps
    maps = {'pv_slots': korean_maps.PV_SLOTS, 'gv_src': korean_maps.GV_SRC}
    try:
        import chinese_labels as L
    except ImportError:
        L = None
    if L:
        maps['pv_slots'] = [L.PV_SLOTS.get(c, s) for c, s in enumerate(maps['pv_slots'])]
        maps['gv_src'] = [L.GV_SRC.get(i, s) for i, s in enumerate(maps['gv_src'])]
        print(f'combat voices: by-ear labels for {len(L.PV_SLOTS)} characters, {len(L.GV_SRC)} generic lines')
    PK.combat(img, stock, out, maps, kb=tw_bns(img))


# -------------------------------------------------------------------------------------------------- the pack ---

def main(tw_path, out, stock=arch.XBOX, runan=arch.RUNAN, with_voices=True, jp_path=None, with_movies=True, ttf=None,
         menus=None, remaster=None, audio=None, re_mode=False):
    r"""menus: (the Japanese Xbox folder, the Japanese XL disc): the base game's menus too (tools\xl\tw_base.py, xlm);
    remaster: the Remaster's Localization\Game folder (the player's export): with menus' Japanese XL disc and an XL
    overlay, XL's text in Chinese (tools\xl\zh_xl.py, xl\). re_mode (--re): 中文 RE (lang\chinese_re), the base
    game's text, program strings, Database, dialogue and movies' sound from the Remaster too (tools\xl\zh_re.py; the
    Taiwanese disc gives the font, the menu pictures and the lines the Remaster has no key for); its combat voices are
    tools\xl\zh_re_voices.py's (voices\, left as they are)"""
    if re_mode and not (menus and remaster):
        raise SystemExit('--re needs --menus and --remaster')
    img = check_tw(tw_path)
    elf = img.read(TW_ELF)
    if jp_path:
        return make_maps(jp_path, img, stock)
    import chinese_maps
    PK.LANG = 'Mandarin'
    codec = C.Codec()
    has_xl = os.path.isfile(os.path.join(runan, 'xbe.ovl'))
    V = View(stock, runan) if has_xl else PK.StockView(stock)
    os.makedirs(out, exist_ok=True)

    tb = tw_bns(img)
    zb = None
    if re_mode:   # (Moushouden's base files put to the Remaster's Chinese: UTF-8, the Taiwanese lines where it has none)
        import zh_re
        import zh_xl
        zb = zh_re.ZhBase(menus[1], remaster, tb)
        new = build_base(V, zb, zh_xl.Utf8Codec(codec))
        f = zb.R.found
        print(f"base text from the Remaster: {f['exact']} exact, {f['close']} close, {f['none']} without "
              f"({zb.from_tw} of them the Taiwanese disc's)")
    else:
        new = build_base(V, tb, codec)
    runs, rows = PK.place(V, new, PK.BASE_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as f:
        f.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    print(f'base text: {len(new)} files ({sum(1 for r in rows if r[1] * 2048 >= PK.BASE_APPEND)} appended)')

    if re_mode:
        strings, n = zh_re.program_strings(zb.R, open(os.path.join(stock, 'default.xbe'), 'rb').read(), elf,
                                           chinese_maps.STRING_SLOTS, codec)
        print(f"program strings: {n['remaster']} from the Remaster, {n['taiwanese']} the Taiwanese disc's")
    else:
        strings = program_strings(img, codec, chinese_maps.STRING_SLOTS)
    names = set()
    for _, s in strings:
        names |= set(codec.decode(s))
    with open(os.path.join(out, 'strings.bin'), 'wb') as f:
        f.write(b'KRST' + struct.pack('<I', len(strings)))
        for va, s in strings:
            f.write(struct.pack('<II', va, len(s)) + s)
    print(f'program strings: {len(strings)} pointers')

    # the name editor's □ ランダム names (Moushouden's, in the Remaster's Chinese): in the font's table, as names are
    rnames = None
    if menus and remaster:
        import zh_names
        rnames = zh_names.random_names(remaster, os.path.join(runan, 'jp', 'random_names.bin'))
        for s in rnames[0]:
            names |= set(codec.decode(codec.encode(s)))

    # glyphs: the disc's font, a TrueType font for the characters it lacks
    tw = C.tw_glyphs(elf, img.read('KANJI.TM2'))
    drawer, drawn, blank = None, [], []

    def glyph_of(ch):
        nonlocal drawer
        if ch in tw:
            return tw[ch]
        if drawer is None:
            drawer = C.GlyphDrawer(ttf)
        g = drawer(ch)
        if g is None:   # (no font has it: left blank)
            blank.append(ch)
            return np.zeros((24, 24), np.uint8)
        drawn.append(ch)
        return g

    # the base game's menus (xlm: pictures, the text files the Japanese pack takes whole, names, the program's words)
    if menus:
        import tw_base
        tw_base.main(menus[0], menus[1], tw_path, os.path.join(out, 'xlm'), codec, glyph_of, remaster, zb)

    # XL's text from the Remaster (xl\: the XL overlay's text files in Chinese, keyed to the overlay as the Korean
    # pack's XL text; tools\xl\zh_xl.py puts the Japanese XL disc's lines to the Remaster's Chinese)
    if has_xl and remaster and menus:
        import port_japanese_text
        import zh_xl
        disc = zh_xl.ZhDisc(menus[1], remaster)
        port_japanese_text.main(menus[1], stock, runan, profile='zh', out=os.path.join(out, 'xl'),
                                codec=zh_xl.Utf8Codec(codec), base_kr=new, disc=disc)
        f = disc.R.found
        print(f"XL's lines from the Remaster: {f['exact']} exact, {f['close']} close, {f['hand']} by hand, {f['none']} kept "
              f"Japanese (the disc's 誤 placeholders)")
    elif has_xl:
        print("XL's text: not made (needs --remaster and --menus): XL's stages show English")
    if has_xl and remaster and menus:   # XL's Musou endings for the seven (xlm\ending_text7-10.bin)
        import zh_re
        found, kept = zh_re.endings(menus[1], zh_re.Remaster(remaster), codec, os.path.join(out, 'xlm'))
        print(f"XL's endings: {found} lines from the Remaster, {kept} kept Japanese")

    # the font: every character the text, strings and menus use (the strings' in the table: the name cache's own
    # search sees only its 2128)
    used = set(codec.used) | {ch for ch in names if C.chinese_text_char(ch)}
    tm2, font_bin, font_more, rep = C.font_tables(open(os.path.join(stock, 'media', 'KANJI.TM2'), 'rb').read(), used,
                                                   names, codec, glyph_of, codec.used)
    open(os.path.join(out, 'font.tm2'), 'wb').write(tm2)
    open(os.path.join(out, 'font.bin'), 'wb').write(font_bin)
    open(os.path.join(out, 'font_more.bin'), 'wb').write(font_more)
    print(f'font: {rep["table"]} codes in the table, {rep["more"]} past it, {"768" if rep["tall"] else "640"} rows; '
          f'{len(drawn)} drawn from a TrueType font{": " + "".join(drawn) if drawn else ""}'
          f'{"; no font has " + "".join(blank) if blank else ""}')
    if rnames:   # the name editor's lists (the table's characters by their 注音) and random names
        zh_names.main(os.path.join(out, 'xlm'), codec, *rnames, remaster)

    if with_voices and re_mode:   # the base game's lines and narration: the Remaster's Mandarin (zh_re_voice_map)
        import zh_voices
        clips, nar = voices(img, elf)   # (the Taiwanese disc's Mandarin where the Remaster's take isn't found)
        clips = drop_unvoiced(img, elf, clips)
        n_tw = len(clips)
        rc, rp = zh_voices.voices(*audio, base=True)
        clips.update(rc)
        nar.update(rp)
        print(f"  base lines: {len(rc)} the Remaster's, {len(set(clips) - set(rc))} of the Taiwanese disc's {n_tw} kept")
        if has_xl:
            xc, xp = zh_voices.voices(*audio)
            clips.update(xc)
            nar.update(xp)
        write_voices(out, clips, nar)
    elif with_voices:
        clips, nar = voices(img, elf)   # (all of the disc's entries, its English placeholders under "Ｄｍｙ" too:
        # 中文 PS2 stays as the disc has it, the user, 4 Dec)
        if has_xl and audio:   # XL's lines and narration: the Remaster's Mandarin (tools\xl\zh_voices.py)
            import zh_voices
            xc, xp = zh_voices.voices(*audio)
            clips.update(xc)
            nar.update(xp)
        write_voices(out, clips, nar)
        combat(img, stock, out)
    if with_voices and with_movies and re_mode:
        import zh_movies
        zh_movies.base(audio[0], audio[1], out, stock)
        if has_xl:
            zh_movies.main(audio[0], audio[1], out, runan)
    elif with_voices and with_movies:
        PK.base_movies(tw_path, img, stock, out)
        if has_xl and audio:   # XL's movies: the Remaster's Mandarin (tools\xl\zh_movies.py)
            import zh_movies
            zh_movies.main(audio[0], audio[1], out, runan)

    if codec.missing:
        print('characters not in the list (shown as spaces):', dict(codec.missing.most_common(30)))
    json.dump({'name': 'Chinese (RE)' if re_mode else 'Chinese (PS2)', 'format': PACK_FORMAT,
               'source': ('Dynasty Warriors 3 Complete Edition Remastered (zh-Hant), the font from SLPM-65163'
                          if re_mode else '真三國無雙2 (Taiwan, PS2), SLPM-65163'),
               # (voices: made now, or an earlier run's still there: --no-voices leaves them)
               'voices': bool(with_voices) or os.path.exists(os.path.join(out, 'voice.dat'))},
              open(os.path.join(out, 'pack.json'), 'w', encoding='utf-8'),
              indent=1, ensure_ascii=False)
    print('pack written to', out)


if __name__ == '__main__':
    argv = sys.argv[1:]
    jp = ttf = None
    if '--make-maps' in argv:
        k = argv.index('--make-maps')
        jp = argv[k + 1]
        del argv[k:k + 2]
    menus = None
    if '--menus' in argv:
        k = argv.index('--menus')
        menus = (argv[k + 1], argv[k + 2])
        del argv[k:k + 3]
    remaster = None
    if '--remaster' in argv:
        k = argv.index('--remaster')
        remaster = argv[k + 1]
        del argv[k:k + 2]
    audio = None   # (the Remaster's Content folder, vgmstream-cli.exe): XL's voices and movies in its Mandarin
    if '--remaster-audio' in argv and '--vgmstream' in argv:
        k = argv.index('--remaster-audio')
        content = argv[k + 1]
        del argv[k:k + 2]
        k = argv.index('--vgmstream')
        audio = (content, argv[k + 1])
        del argv[k:k + 2]
    if '--ttf' in argv:
        k = argv.index('--ttf')
        ttf = argv[k + 1]
        del argv[k:k + 2]
    flags = [v for v in argv if v.startswith('--')]
    a = [v for v in argv if not v.startswith('--')]
    if len(a) < 2:
        print(__doc__)
        sys.exit(2)
    main(a[0], a[1], a[2] if len(a) > 2 else arch.XBOX, a[3] if len(a) > 3 else arch.RUNAN,
         '--no-voices' not in flags, jp, '--no-movies' not in flags, ttf, menus, remaster, audio, '--re' in flags)
