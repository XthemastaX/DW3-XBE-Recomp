r"""The Korean language pack, from the player's Korean XL disc (Jin Samguk Mussang 2 Maengjangjeon, Korea,
SLPM-67550): the game's Japanese text (Subtitles: Japanese) and Japanese voices (Vocals: Japanese) in Korean, with
F1 > Language > Korean (src/game/lang_korean.cpp). Without the pack nothing changes.

    py -3 port_korean.py <Korean disc: image or folder> <out pack folder> [stock game folder] [XL overlay folder]
                         [--no-voices] [--no-movies]
    py -3 port_korean.py <Korean disc> - [stock] [overlay] --make-maps <Japanese XL disc>   (development: korean_maps.py)

The pack is a folder the game reads beside DW3.exe as lang\korean (the setup writes it there; tools\packs\make_packs.py
zips it as an add-on pack). notes\korean.md has the research. It holds:
  pack.json      the pack's name and format
  font.tm2       the Xbox's KANJI.TM2 layout (1024 x 640, two 2-bit glyphs a pixel, 42 pairs of 24 x 24 a row) with
                 the Korean disc's glyphs (its KANJI.TM2: one 4-bit glyph a cell, the same 42 x 24 grid)
  font.bin       the code table for VA 0x222E60 (2128 u32, sorted, the rest 0xFFFFFFFF): tools\xl\korean.py's codes
  base.ovl       the base game's Japanese text files in Korean ("XLOV" runs over the stock linkdataUS.bns: in place when
                 a file fits its sectors and shares none, else from BASE_APPEND on), re-encoded (korean.py)
  base_tab.bin   "KRTB", u32 n, {u32 file, sector, sectors, size}: the file table entries those need
  strings.bin    "KRST", u32 n, {u32 pointer VA, u32 length, bytes}: the program's Japanese strings (officer, unit
                 and force names, notices) in Korean, by the data pointers that name them
  voice.dat      Korean voice clips (Xbox ADPCM WAV), served at VOICE_BASE inside voice_adpcm.bns
  voice.bin      "KRVO", u32 n, {u32 clip, u32 sector, u32 size}: the Xbox clip numbers they replace; then u32 m,
                 {u32 paragraph (bit 31: XL's, with XTREME), u32 sector, u32 size}: the intro narration
  xl\            XL's text in Korean for the XL overlay it was made for (port_japanese_text.py, profile 'kr')
  base_movie\   <name>.xap: the base game's movies' Korean sound, audio patches for the stock English <name>u.xmv
  movie\        <name>.xap: XL's movies' Korean sound, for the overlay's English <name>U.XMV (tools\xmv\audio_patch.py);
                 opening.xmv: XL's opening with the Korean title logo
Which Xbox file, pointer and clip takes which Korean one was worked out once against the Japanese XL disc
(--make-maps: the Xbox's Japanese files and strings are the Japanese release's) and is kept in korean_maps.py
(numbers only), so a player needs the Korean disc alone. The Korean disc: LINKDAT2 (XL) has the Japanese disc's
numbering (table SLPM_675.50 0x17C5D4); the base game's LINKDATA has its own table (SLPM_675.23 0x1EF5C4, the Japanese
disc's SLPM_650.53 0x1EEA84, 2074 files each). Program strings: the Japanese and Korean base executables' pointer
tables lined up by the gaps between string pointers. Voices: the Xbox's Japanese clips 343-4420 are the Japanese XL
disc's VOICE.BNS clips in five runs (CLIP_RUNS), the Korean disc's clip table (SLPM_675.50 0x158930) is the Japanese
one's three entries later; Xbox clips 0-286 (the scene scripts' lines) are the whole table's entries 1-287. The intro narration is the Korean disc's own narrator
(VOICE.BNS, narration table SLPM_675.50 0x16B220, the Japanese disc's 0x1695C0 entry for entry)."""
import difflib, hashlib, json, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
sys.path.insert(0, os.path.join(HERE, '..', 'voices'))
import procpool   # (before numpy: its memory setting)
import numpy as np
import arch
import discs
import korean as K
from port_japanese_text import View, write_ovl, xbe_sections, font_pixels, put_glyph

VOICE_MB, COMBAT_MB, MOVIE_MB = 80, 150, 400   # what one worker needs (as port_japanese.py; COMBAT: scipy too)

KR_ELF, KR_BASE_ELF, JP_BASE_ELF = 'SLPM_675.50', 'SLPM_675.23', 'SLPM_650.53'
KR_BASE_TAB, JP_BASE_TAB, BASE_FILES = 0x1EF5C4, 0x1EEA84, 2074
KR_VOICE_TAB, JP_VOICE_TAB, VOICE_CLIPS = 0x158930, 0x156D00, 4743
KR_VOICE_SHIFT = 3                            # Korean table entry = Japanese entry + 3
KR_FULL_TAB, FULL_CLIPS, FULL_SHIFT = 0x1573E0, 5087, 341   # the whole Korean clip table (KR_VOICE_TAB = entry 341)
SCENE_CLIPS = 287                             # Xbox clips 0-286: the scene scripts' lines (whole table entry c + 1)
KR_NARR_TAB, JP_NARR_TAB, NARR_N = 0x16B220, 0x1695C0, 356   # intro narration tables (VOICE.BNS), entry for entry
US_NARR_J, US_NARR_N, XBOX_NARR = 0x180120, 354, 205          # US VOICEJ narration (= Xbox paragraph p for p < 205)
CLIP_RUNS = [(343, 2886, -343), (2886, 3110, -96), (3110, 3179, -90), (3179, 3701, -84), (3701, 4421, -78)]
BASE_APPEND = 0x40000000                      # base.ovl's appended files (past any overlay)
XTREME_PARA = 0x80000000                      # voice.bin narration key bit: XL's (XTREME) paragraph
XTREME_CLIP, XBOX_CLIPS = 0x80000000, 4421    # voice.bin clip key bit: a stock clip XL repoints (XTREME only)
VOICE_BASE = 0x40000000                       # voice.dat's place inside voice_adpcm.bns
TAB_VA, NFILES = 0x22F740, 2006
FONT_SLOTS = 2128
PACK_FORMAT = 1
MAPS = os.path.join(HERE, 'korean_maps.py')
LANG = 'Korean'   # (the language the shared builders' messages name: port_chinese_ps2.py sets its own)


def ps2_table(elf, o):
    T = []
    while True:
        a, b, c, end = struct.unpack_from('<4I', elf, o)
        if c != 0 or (T and end - a != T[-1][0] + T[-1][1]):
            break
        T.append((end - a, a, b))
        o += 16
    return T


class Bns:
    def __init__(self, img, name, T):
        self.f, self.base = img.open_range(name)
        self.T = T

    def get(self, i):
        s, c, z = self.T[i]
        self.f.seek(self.base + s * 2048)
        return self.f.read(z)


class StockView:
    """the stock game, when no XL overlay is there"""
    def __init__(self, stock):
        self.x = bytearray(open(os.path.join(stock, 'default.xbe'), 'rb').read())
        self.secs = xbe_sections(self.x)
        o = next(TAB_VA - v + raw for v, vs, raw, rs in self.secs if v <= TAB_VA < v + rs)
        self.stock_tab = [struct.unpack_from('<3I', self.x, o + 16 * i) for i in range(NFILES)]
        self.tab = self.stock_tab
        self.ld = open(os.path.join(stock, 'media', 'linkdataUS.bns'), 'rb')

    def get(self, i, xl=True):
        s, c, z = self.stock_tab[i]
        self.ld.seek(s * 2048)
        return self.ld.read(z)


def elf_delta(e):
    ph, = struct.unpack_from('<I', e, 0x1C)
    off, va = struct.unpack_from('<II', e, ph + 4)
    return va - off


def cstr(elf, p):
    o = p - elf_delta(elf)
    return elf[o:elf.find(b'\0', o)]


def hangul(d):
    try:
        t = d.decode('euc-kr')
    except UnicodeDecodeError:
        return False
    return any('가' <= ch <= '힣' for ch in t)


def is_text(d, k):
    """a Korean text file of korean.py's formats (its strings decode as EUC-KR, some Hangul)"""
    if k == 'strings':
        ss = K.strtab(d)
        ok = 0
        for s in ss:
            try:
                s.decode('euc-kr')
                ok += 1
            except UnicodeDecodeError:
                pass
        return ok >= 0.9 * len(ss) and any(hangul(s) for s in ss)
    return k in ('script', 'dialogue')


def section(d, i):
    n, = struct.unpack_from('<I', d, 0)
    offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
    return d[offs[i]:offs[i + 1]]


def lines(d):
    return tuple(p[:K.text_run(p)] for r in K.entries(d) for p in K.entries(r))


def shape(d):
    return tuple(len(K.entries(r)) for r in K.entries(d))


# ------------------------------------------------------------------------------------------------------ font ---

def make_font(stock_tm2, kr_tm2, codec):
    """the Xbox's KANJI.TM2 layout with the Korean glyphs in the pack table's order, and the code table"""
    xp, xo, xn, w, h = font_pixels(stock_tm2)
    assert (w, h) == (1024, 640)
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, kw, kh = struct.unpack_from('<IIIHHBBBBHH', kr_tm2, 16)
    assert (it, ncol, kw) == (4, 16, 1024), 'not the Korean KANJI.TM2'
    raw = np.frombuffer(kr_tm2[16 + hdr:16 + hdr + im], np.uint8).reshape(kh, kw // 2)
    kp = np.empty((kh, kw), np.uint8)
    kp[:, 0::2] = raw & 15
    kp[:, 1::2] = raw >> 4
    co = 16 + hdr + im
    grey = np.array([kr_tm2[co + 4 * i] for i in range(16)], np.float64)   # its palette: a grey ramp
    level = np.clip(np.rint(grey / grey.max() * 3), 0, 3).astype(np.uint8)
    xp[:] = 0
    rows = codec.table()
    assert len(rows) <= FONT_SLOTS
    for slot, (_, kr) in enumerate(rows):
        k = codec.index[kr]
        x, y = (k % 42) * 24, (k // 42) * 24
        put_glyph(xp, slot, level[kp[y:y + 24, x:x + 24]])
    out = (xp[:, 0::2] | (xp[:, 1::2] << 4)).astype(np.uint8).tobytes()
    codes = [c for c, _ in rows] + [0xFFFFFFFF] * (FONT_SLOTS - len(rows))
    return stock_tm2[:xo] + out + stock_tm2[xo + xn:], struct.pack('<%dI' % FONT_SLOTS, *codes)


# --------------------------------------------------------------------------------------------------- the maps ---

def base_files(V, jb, kb):
    """[Xbox file, Korean base file, "whole" | "script" | "perm" (+ its piece order per record)]: the Xbox's Japanese
    text files and their Korean ones"""
    H = lambda d: hashlib.md5(d).hexdigest()
    xfiles = {}
    for x in range(NFILES):
        xfiles.setdefault(H(V.get(x, False)), []).append(x)
    out, done, scripts, dialogues = [], set(), [], []
    for i in range(BASE_FILES):
        j, k = jb.get(i), kb.get(i)
        if j == k:
            continue
        kk = K.kind(k)
        if not kk or not is_text(k, kk) or K.kind(j) != kk:
            continue
        for x in xfiles.get(H(j), []):
            out.append([x, i, 'whole'])
            done.add(x)
        if kk == 'script':
            scripts.append((i, j, k))
        elif kk == 'dialogue':
            dialogues.append((i, j, k))

    def alike(a, b):
        """two lists of lines, the same length, at least 60% the same at the same place"""
        return len(a) == len(b) and a and sum(p == q for p, q in zip(a, b)) >= 0.6 * len(a)
    texts = lambda sec: [e[:K.text_run(e)] for e in K.entries(sec)]
    # the Xbox's Japanese event files (1323 + 8 m + 0 / 2 / 4 / 6) that changed from the release's: scripts get their
    # own code with the Korean text section, by their Japanese text section; dialogue the Korean file, by its lines
    for x in range(1323, 1507, 2):
        if x in done:
            continue
        d = V.get(x, False)
        if K.kind(d) == 'script':
            xs = texts(section(d, 1))
            for i, j, k in scripts:
                if alike(xs, texts(section(j, 1))) and len(K.entries(section(k, 1))) == len(xs):
                    out.append([x, i, 'script'])
                    done.add(x)
                    break
        elif K.kind(d) == 'dialogue':
            xl_ = list(lines(d))
            for i, j, k in dialogues:
                if alike(xl_, list(lines(j))) and shape(k) == shape(d):
                    out.append([x, i, 'whole'])
                    done.add(x)
                    break
            else:   # the same lines in another order per record (the side-1 files of maps 17, 20-22): the order
                xr = [[p[:K.text_run(p)] for p in K.entries(r)] for r in K.entries(d)]
                for i, j, k in dialogues:
                    jr = [[p[:K.text_run(p)] for p in K.entries(r)] for r in K.entries(j)]
                    if shape(k) != shape(d) or len(jr) != len(xr):
                        continue
                    perm, hits, total = [], 0, 0
                    for a, b in zip(xr, jr):
                        used, order = set(), []
                        for t in a:   # the same line where there is one, else the next unused
                            q = next((q for q in range(len(b)) if q not in used and b[q] == t), None)
                            hits += q is not None
                            order.append(q)
                            if q is not None:
                                used.add(q)
                        rest = [q for q in range(len(b)) if q not in used]
                        perm.append([q if q is not None else rest.pop(0) for q in order])
                        total += len(a)
                    if total and hits >= 0.6 * total:
                        out.append([x, i, 'perm', perm])
                        done.add(x)
                        break
    return sorted(out)


def string_pointers(jb_elf, kb_elf):
    """{Japanese string: the Korean executable's file offset of the pointer naming its Korean one}: the two base
    executables' string pointers lined up by the gaps between them; per string the pairing most pointers agree on"""
    dj, dk = elf_delta(jb_elf), elf_delta(kb_elf)

    def slots(e, d):
        n = len(e) // 4
        w = struct.unpack_from('<%dI' % n, e)
        out = []
        for i, v in enumerate(w):
            o = v - d
            if 0x100 < o < len(e) and e[o - 1] == 0:
                s = e[o:e.find(b'\0', o)]
                if 1 <= len(s) < 200 and all(c >= 0x20 or c in (0x0A, 0x1B) for c in s):
                    out.append(i)
        return out, w
    sj, wj = slots(jb_elf, dj)
    sk, wk = slots(kb_elf, dk)
    gaps = lambda s: [s[i] - s[i - 1] if i else 0 for i in range(len(s))]
    sm = difflib.SequenceMatcher(None, gaps(sj), gaps(sk), autojunk=False)
    votes = {}
    for a, b, n in sm.get_matching_blocks():
        for t in range(n):
            js, ks = cstr(jb_elf, wj[sj[a + t]]), cstr(kb_elf, wk[sk[b + t]])
            v = votes.setdefault(js, {})
            v.setdefault(ks, [0, sk[b + t] * 4])[0] += 1
    return {j: max(v.values())[1] for j, v in votes.items()}


def xbe_jp_pointers(x, secs):
    """(pointer VA, Japanese string) for the xbe's data pointers to Japanese strings"""
    def fo(va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw
        return None
    out = []
    for v, vs, raw, rs in secs:
        if not 0x1D0000 <= v < 0x5A0000:
            continue
        for k in range(0, rs - 3, 4):
            p, = struct.unpack_from('<I', x, raw + k)
            if not 0x1D0000 <= p < 0x270000:
                continue
            o = fo(p)
            if o is None or x[o - 1] != 0:
                continue
            s = x[o:x.find(b'\0', o)]
            if any(0x81 <= c <= 0x9F or 0xE0 <= c <= 0xEF for c in s) and is_jp_text(s):
                out.append((v + k, s))
    return out


def is_jp_text(s):
    """a real Japanese string (not data that decodes as Shift-JIS by chance: a pointer to it must not be redirected):
    kana, kanji, full-width forms and Japanese punctuation, ASCII and colour codes only, some kana or kanji"""
    try:
        t = re.sub('\x1b..', '', s.decode('cp932'))
    except UnicodeDecodeError:
        return False
    jp = re.compile('[぀-ヿ一-鿿々「」]')
    ok = re.compile('[　-〿぀-ヿ一-鿿々！-～‐-‧①-⓿■-◿'
                    ' -~\n]')
    return bool(jp.search(t)) and all(ok.match(ch) for ch in t)


def make_maps(jp_path, kimg, V, stock):
    jp_img = discs.check_jp_xl(jp_path)
    jb = Bns(jp_img, 'LINKDATA.BNS', ps2_table(jp_img.read(JP_BASE_ELF), JP_BASE_TAB))
    kb = Bns(kimg, 'LINKDATA.BNS', ps2_table(kimg.read(KR_BASE_ELF), KR_BASE_TAB))
    files = base_files(V, jb, kb)
    j2k = string_pointers(jp_img.read(JP_BASE_ELF), kimg.read(KR_BASE_ELF))
    xbe = open(os.path.join(stock, 'default.xbe'), 'rb').read()
    kb_elf = kimg.read(KR_BASE_ELF)

    def korean(ko):
        try:
            cstr(kb_elf, struct.unpack_from('<I', kb_elf, ko)[0]).decode('euc-kr')
            return True
        except UnicodeDecodeError:
            return False
    ptrs = [[va, j2k[s]] for va, s in xbe_jp_pointers(xbe, xbe_sections(xbe)) if s in j2k and korean(j2k[s])]
    # the US disc's Japanese clips (VOICEJ.BNS: port_japanese.py's numbering) on the Japanese disc (the same bytes)
    us = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    UJ = [struct.unpack_from('<2I', us, 0x16ACB0 + 16 * i) for i in range(5086)]
    jelf = jp_img.read('SLPM_651.70')
    J = [struct.unpack_from('<2I', jelf, JP_VOICE_TAB + 16 * i) for i in range(VOICE_CLIPS)]
    fj, bj = jp_img.open_range('VOICE.BNS')
    hj = {}
    for i, (s, z) in enumerate(J):
        fj.seek(bj + s * 2048)
        hj.setdefault(hashlib.md5(fj.read(z)).hexdigest(), i)
    fu = open(os.path.join(arch.XD, 'VOICEJ.BNS'), 'rb')
    us2jp = {}
    for i, (s, z) in enumerate(UJ):
        if z:
            fu.seek(s * 2048)
            h = hashlib.md5(fu.read(z)).hexdigest()
            if h in hj:
                us2jp[i] = hj[h]
    # the narration (SLUS 0x180120, VOICEJ) on the Japanese disc (its own table, the same bytes)
    JN = [struct.unpack_from('<2I', jelf, JP_NARR_TAB + 16 * i) for i in range(NARR_N)]
    hn = {}
    for i, (s, z) in enumerate(JN):
        if z:
            fj.seek(bj + s * 2048)
            hn.setdefault(hashlib.md5(fj.read(z)).hexdigest(), i)
    us2jp_n = {}
    for i in range(US_NARR_N):
        s, z = struct.unpack_from('<2I', us, US_NARR_J + 16 * i)
        if z:
            fu.seek(s * 2048)
            h = hashlib.md5(fu.read(z)).hexdigest()
            if h in hn:
                us2jp_n[i] = hn[h]
    pv_slots, gv_src = combat_maps(jb, stock)
    with open(MAPS, 'w', encoding='utf-8', newline='\n') as f:
        f.write('"""Made by port_korean.py --make-maps (numbers only: which Xbox file, pointer and clip takes which Korean '
                'one;\nno game data). A .py so the release ships it with the tools."""\n')
        f.write('BASE_FILES = ' + json.dumps(files) + '\n')
        f.write('STRING_SLOTS = ' + json.dumps(ptrs) + '\n')
        f.write('US_TO_JP_CLIPS = ' + json.dumps(us2jp) + '\n')
        f.write('US_TO_JP_NARRATION = ' + json.dumps(us2jp_n) + '\n')
        f.write('PV_SLOTS = ' + repr(pv_slots) + '\n')
        f.write('GV_SRC = ' + repr(gv_src) + '\n')
    print(f'maps: {len(files)} base files, {len(ptrs)} string pointers, {len(us2jp)} clips, combat voices '
          f'({sum(1 for g in gv_src if g)} of {len(gv_src)} generic lines found) -> {MAPS}')


# ------------------------------------------------------------------------------------------------- the pack ---

def build_base(V, kb, maps, codec):
    new = {}
    for x, i, mode, *perm in maps['base_files']:
        k = kb.get(i)
        if x == 1262:   # the intro bank: lines broken for the Korean intro box
            new[x] = K.pack_strtab([codec.encode(K.wrap(t)) for t in K.strtab(k)])
        elif mode == 'whole':
            new[x] = K.encode_file(codec, k)
        elif mode == 'perm':   # the Korean lines in the Xbox file's order per record
            recs = []
            for r, order in zip(K.entries(k), perm[0]):
                ps = K.entries(r)
                recs.append(K.pack_entries([K.encode_entry(codec, ps[q]) for q in order]))
            new[x] = K.pack_entries(recs, 4)
        else:
            d = V.get(x, False)
            n, = struct.unpack_from('<I', d, 0)
            offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
            secs = [d[offs[a]:offs[a + 1]] for a in range(n)]
            secs[1] = K.encode_section(codec, section(k, 1))
            new[x] = K.pack_entries(secs, 4)
    return new


def place(V, new, base_at):
    """runs over the stock archive (in place when a file fits and shares no sector, else appended) and table rows"""
    stock = V.stock_tab
    runs, rows, at = [], [], base_at

    def shared(i):
        s, c, _ = stock[i]
        return any(k != i and stock[k][1] and stock[k][0] < s + c and s < stock[k][0] + stock[k][1]
                   for k in range(NFILES))
    for i in sorted(new):
        d = new[i]
        s, c, z = stock[i]
        n = (len(d) + 2047) // 2048
        if n <= c and not shared(i):
            runs.append((s * 2048, d + bytes(c * 2048 - len(d))))
            rows.append((i, s, c, len(d)))
        else:
            runs.append((at, d + bytes(n * 2048 - len(d))))
            rows.append((i, at // 2048, n, len(d)))
            at += n * 2048
    return runs, rows


def enc_job(args):
    from make_intro import xbox_adpcm, wav
    from pss_audio import adpcm
    path, pos, z = args
    with open(path, 'rb') as f:
        f.seek(pos)
        return wav(xbox_adpcm(adpcm(f.read(z))))


def narration(kimg, kelf, paras):
    """{key: Korean narration (Xbox ADPCM WAV)} for paras {key: Japanese disc narration index} (the Korean table is
    the Japanese one entry for entry: length correlation 0.80, 0.30 at the next shifts)"""
    T = [struct.unpack_from('<2I', kelf, KR_NARR_TAB + 16 * i) for i in range(NARR_N)]
    want = {k: j for k, j in paras.items() if 0 <= j < NARR_N and T[j][1] > 2048}
    f, base = kimg.open_range('VOICE.BNS')
    srcs = sorted(set(want.values()))
    enc = dict(zip(srcs, procpool.run(enc_job, [(f.name, base + T[j][0] * 2048, T[j][1]) for j in srcs], VOICE_MB)))
    return {k: enc[j] for k, j in want.items()}


def voices(kimg, kelf, extra):
    """{Xbox clip: Korean clip (Xbox ADPCM WAV)}: the scene scripts' clips (0-286), the base clips by CLIP_RUNS, XL's
    extra ones by extra (Xbox clip -> Japanese disc clip). Indices below are in the whole Korean table (KR_FULL_TAB,
    FULL_CLIPS entries); KR_VOICE_TAB is that table FULL_SHIFT entries in."""
    T = [struct.unpack_from('<2I', kelf, KR_FULL_TAB + 16 * i) for i in range(FULL_CLIPS)]
    want = {}
    # the scene scripts' lines (the cutscenes before a battle): Xbox / US clip c = the whole table's entry c + 1 on
    # both the Japanese disc (all 287 byte-equal to the US disc's VOICEJ) and the Korean one (lengths: 0.87 there,
    # under 0.4 at other shifts)
    for c in range(SCENE_CLIPS):
        want[c] = c + 1
    for a, b, d in CLIP_RUNS:
        for c in range(a, b):
            want[c] = c + d + KR_VOICE_SHIFT + FULL_SHIFT
    for c, j in extra.items():   # (a stock clip number XL repoints: with the XTREME bit, so the base game keeps its
        # line: src/game/lang_korean.cpp KoreanClip)
        want[c if c >= XBOX_CLIPS else c | XTREME_CLIP] = j + KR_VOICE_SHIFT + FULL_SHIFT
    want = {c: k for c, k in want.items() if 0 <= k < FULL_CLIPS and T[k][1]}
    f, base = kimg.open_range('VOICE.BNS')
    path = f.name
    srcs = sorted(set(want.values()))
    enc = dict(zip(srcs, procpool.run(enc_job, [(path, base + T[k][0] * 2048, T[k][1]) for k in srcs], VOICE_MB)))
    return {c: enc[k] for c, k in want.items()}


# --------------------------------------------------------------------------------------------- combat voices ---
# The PS2 keeps the battle voices as Sony sound banks in LINKDATA (an "IECSsreV" header file HD, its sample body BD
# = HD + 129): the 41 player characters' banks are HD 1192-1232 (10 lines each: attacks, Special, Musou, True Musou,
# damage, defeat; 18000 or 22050 Hz), the generic officers' and troops' HD 1187 / 1190 (11025 Hz). The Korean disc
# has them re-recorded (its HD / BD differ). The Xbox has them as XACT wave banks: pv.bns (a WBND bank per character,
# its sector and size in default.xbe's table VA 0x205D60), fv.xwb / fv1.xwb / fv2.xwb (5 of each character's lines,
# byte for byte pv's slots 1, 2, 7, 8, 9: CPU officers) and gv.xwb (12 generic voices x 6). PV_SLOTS / GV_SRC in
# korean_maps.py: which PS2 line each Xbox entry is (by length, and for gv by the sound itself).
PV_HD, GEN_HD, BD_SHIFT = 1192, (1185, 1186, 1187, 1190), 129
PV_TABLE, AI_SLOTS = 0x205D60, (1, 2, 7, 8, 9)
SOUND_FILES = ['pv.bns', 'fv.xwb', 'fv1.xwb', 'fv2.xwb', 'gv.xwb']


def vag_bank(bns, h):
    """[(rate, PS-ADPCM bytes)] of the sound bank with header file h"""
    d, bd = bns.get(h), bns.get(h + BD_SHIFT)
    assert d[:8] == b'IECSsreV', h
    v = d.find(b'IECSigaV')
    n, = struct.unpack_from('<I', d, v + 12)
    ents = [struct.unpack_from('<IH', d, v + o) for o in struct.unpack_from('<%dI' % (n + 1), d, v + 16)]
    starts = sorted(set(o for o, r in ents)) + [len(bd)]
    return [(r, bd[o:starts[starts.index(o) + 1]]) for o, r in ents]


def vag_seconds(r, d):
    a = np.frombuffer(d[:len(d) // 16 * 16], np.uint8).reshape(-1, 16)
    e = np.nonzero(a[:, 1] & 1)[0]
    return (int(e[0]) + 1 if len(e) else len(a)) * 28 / r


def wbnd_entries(b, o=0):
    n, = struct.unpack_from('<I', b, o + 12)
    E = [struct.unpack_from('<5I', b, o + 0x50 + 20 * i) for i in range(n)]
    base = o + 0x50 + 20 * n
    return [(fm, b[base + off:base + off + ln]) for fm, off, ln, ls, ll in E]


def wbnd(clips, name):
    """an XACT v1 wave bank: clips (format, data), equal data stored once"""
    head = bytearray(0x50)
    struct.pack_into('<4I', head, 0, 0x444E4257, 1, 0, len(clips))
    head[16:16 + len(name)] = name
    tab, data, at = bytearray(), bytearray(), {}
    for fm, d in clips:
        if d not in at:
            at[d] = len(data)
            data += d
        tab += struct.pack('<5I', fm, at[d], len(d), 0, 0)
    return bytes(head + tab + data)


def pcm_of(r, d):
    from fractions import Fraction
    from scipy.signal import resample_poly
    from pss_audio import adpcm
    pcm = adpcm(d).astype(np.float64)
    f = Fraction(22050, r).limit_denominator(200)
    if f != 1:
        pcm = resample_poly(pcm, f.numerator, f.denominator)
    return np.clip(np.rint(pcm), -32768, 32767).astype(np.int16)


def xbox_job(args):
    from make_intro import xbox_adpcm
    return xbox_adpcm(pcm_of(*args))


def combat_maps(jb, stock):
    """PV_SLOTS (per character, the PS2 line of each Xbox slot) and GV_SRC (per gv entry, (bank, line) or None)"""
    import xbox_adpcm as XA
    x = open(os.path.join(stock, 'default.xbe'), 'rb').read()
    pv = open(os.path.join(stock, 'media', 'sounds', 'pv.bns'), 'rb').read()
    rows = [struct.unpack_from('<2I', x, PV_TABLE - 0xC660 + 16 * c) for c in range(41)]
    slots = []
    for c in range(41):
        xs = [len(d) / 36 * 64 / 22050 for fm, d in wbnd_entries(pv, rows[c][0] * 2048)]
        ps = [vag_seconds(r, d) for r, d in vag_bank(jb, PV_HD + c)]
        used, order = set(), []
        for t in xs:
            q = min((q for q in range(len(ps)) if q not in used), key=lambda q: abs(ps[q] - t))
            used.add(q)
            order.append(q)
        slots.append(order)
    # gv: the generic lines by their sound (an envelope correlation against the PS2 generic banks' lines)
    def env(p):
        p = np.abs(p.astype(np.float64))
        n = len(p) // 256
        e = p[:n * 256].reshape(n, 256).mean(1)
        return e / (np.linalg.norm(e) + 1e-9)
    pool = []
    for h in GEN_HD:
        for i, (r, d) in enumerate(vag_bank(jb, h)):
            pool.append((h, i, env(pcm_of(r, d))))
    g = open(os.path.join(stock, 'media', 'sounds', 'gv.xwb'), 'rb').read()
    gv = []
    for fm, d in wbnd_entries(g):
        xs = np.array([v for blk in XA.decode(d) for v in blk], np.int16)
        e = env(xs)
        best, score = None, 0
        for h, i, pe in pool:
            if abs(len(pe) - len(e)) > max(3, len(e) // 20):
                continue
            n = min(len(pe), len(e))
            s = float(np.dot(pe[:n], e[:n]))
            if s > score:
                best, score = [h, i], s
        gv.append(best if score > 0.9 else None)
    return slots, gv


def combat(kimg, stock, out, maps, kb=None):
    """the Korean combat voices: voices\\pv.bns + table.bin ("XLVD": the pv table's dwords), fv*.xwb, gv.xwb and
    voices\\cpu\\fv1.xwb / fv2.xwb (all ten lines for CPU officers, as tools\\voices\\build_cpu_voices.py makes them);
    kb: another disc's base LINKDATA with the same banks (tools\\xl\\port_chinese_ps2.py: the Taiwanese one)"""
    import fix_slots
    if kb is None:
        kb = Bns(kimg, 'LINKDATA.BNS', ps2_table(kimg.read(KR_BASE_ELF), KR_BASE_TAB))
    x = open(os.path.join(stock, 'default.xbe'), 'rb').read()
    S = os.path.join(stock, 'media', 'sounds')
    pv_stock = open(os.path.join(S, 'pv.bns'), 'rb').read()
    rows = [struct.unpack_from('<2I', x, PV_TABLE - 0xC660 + 16 * c) for c in range(41)]
    jobs, keys = [], []
    for c in range(41):
        bank = vag_bank(kb, PV_HD + c)
        for q in maps['pv_slots'][c]:
            keys.append(('pv', c, q))
            jobs.append(bank[q])
    gen = {h: vag_bank(kb, h) for h in GEN_HD}
    for src in maps['gv_src']:
        if src:
            keys.append(('gv', src[0], src[1]))
            jobs.append(gen[src[0]][src[1]])
    enc = dict(zip(keys, procpool.run(xbox_job, jobs, COMBAT_MB)))
    banks, names = [], []
    for c in range(41):
        E = wbnd_entries(pv_stock, rows[c][0] * 2048)
        banks.append([(E[i][0], enc[('pv', c, q)]) for i, q in enumerate(maps['pv_slots'][c])])
        names.append(pv_stock[rows[c][0] * 2048 + 16:rows[c][0] * 2048 + 20])
    # the slot fixes (a slot gets another slot's clip), on the Korean lines as on the Japanese ones
    for c, fixes in fix_slots.FIXES['O'].items():
        orig = list(banks[c])
        for slot, other in fixes.items():
            banks[c][fix_slots.SLOTS.index(slot)] = (orig[fix_slots.SLOTS.index(slot)][0], orig[fix_slots.SLOTS.index(other)][1])
    d = os.path.join(out, 'voices')
    os.makedirs(os.path.join(d, 'cpu'), exist_ok=True)
    pv, table = bytearray(), []
    for c in range(41):
        b = wbnd(banks[c], names[c])
        table += [(PV_TABLE + 16 * c, len(pv) // 2048), (PV_TABLE + 16 * c + 4, len(b))]
        pv += b + bytes(-len(b) % 2048)
    open(os.path.join(d, 'pv.bns'), 'wb').write(pv)
    open(os.path.join(d, 'table.bin'), 'wb').write(b'XLVD' + struct.pack('<I', len(table)) +
                                                   b''.join(struct.pack('<2I', *r) for r in table))
    for f, chars, name in (('fv.xwb', range(41), b'fv'), ('fv1.xwb', range(20), b'fv1'), ('fv2.xwb', range(20, 41), b'fv2')):
        stock_e = wbnd_entries(open(os.path.join(S, f), 'rb').read())
        clips = [(stock_e[0][0], banks[c][s][1]) for c in chars for s in AI_SLOTS]
        open(os.path.join(d, f), 'wb').write(wbnd(clips, name))
    for f, chars, name in (('fv1.xwb', range(20), b'fv1'), ('fv2.xwb', range(20, 41), b'fv2')):
        open(os.path.join(d, 'cpu', f), 'wb').write(wbnd([cl for c in chars for cl in banks[c]], name))
    g = wbnd_entries(open(os.path.join(S, 'gv.xwb'), 'rb').read())
    gclips = [(fm, enc[('gv', *src)] if src else dd) for (fm, dd), src in zip(g, maps['gv_src'])]
    open(os.path.join(d, 'gv.xwb'), 'wb').write(wbnd(gclips, b'gv'))
    print(f'combat voices: 41 characters x 10 lines (pv.bns {len(pv) / 2 ** 20:.1f} MB), fv / fv1 / fv2, gv '
          f'({sum(1 for s in maps["gv_src"] if s)} of {len(g)} generic lines {LANG})')


def movie_job(args):
    """one movie's Korean audio patch (tools\\xmv\\audio_patch.py) for the English XMV en: the Korean disc's sound (its PSS
    video is the Japanese disc's byte for byte; only the sound differs: the Korean dub) in en's audio slots"""
    kr_path, src, en, dst = args   # src: the disc's PSS path, dst: the .xap
    import tempfile
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import audio_patch
    kimg = discs.Ps2Image(kr_path)
    fd, tmp = tempfile.mkstemp(suffix='.pss')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(kimg.read(src))
        audio_patch.from_pss(en, tmp, dst)
    finally:
        os.remove(tmp)
    return os.path.basename(dst)


def drop_full_movies(d):
    """an older pack's whole movie copies (before the audio patches)"""
    if os.path.isdir(d):
        for f in os.listdir(d):
            if f.lower().endswith('.xmv') and f.lower() != 'opening.xmv':
                os.remove(os.path.join(d, f))


def movies(kr_path, kimg, runan, out):
    """XL's movies (the overlay's movie folder) in Korean: movie\\<name>.xap, the Korean sound for the overlay's English
    <name>U.XMV (s00u.xmv: s00 is XL's M00_00), played in place of the overlay's <name>.XMV (Japanese audio) with
    Korean active and Vocals: Japanese (src/game/movie_audio.cpp)"""
    mv, dst = os.path.join(runan, 'movie'), os.path.join(out, 'movie')
    drop_full_movies(dst)
    if not os.path.isdir(mv):
        print('no XL movies: Korean movies not made')
        return
    os.makedirs(dst, exist_ok=True)
    todo = []
    for f in sorted(os.listdir(mv)):   # the English movies, <name>U.XMV (the Japanese ones may be audio patches)
        if not f.upper().endswith('U.XMV'):
            continue
        name = f[:-5]
        src = 'M00_00' if name.lower() == 's00' else name.upper()
        en = os.path.join(mv, f)
        if not kimg.has('MOVIE2\\' + src + '.PSS'):
            continue
        todo.append((kr_path, 'MOVIE2\\' + src + '.PSS', en, os.path.join(dst, name + '.xap')))
    for _, n in procpool.each(movie_job, todo, MOVIE_MB, 4):
        print('movie', n, LANG, 'audio', flush=True)
    print(f'movies: {len(todo)} with the {LANG} audio')
    opening(kr_path, kimg, mv, dst)


def opening(kr_path, kimg, mv, dst):
    """XL's opening movie (the overlay's opening.xmv, tools\\xl\\port_musou_battles.py: the US disc's MOVIE2\\OPENING.PSS):
    the Korean disc's ends on the Korean title logo (its last 3.5 s; the rest the same picture), so the whole movie
    is encoded from it (tools\\xmv\\pss2xmv.py, as the overlay's) into movie\\opening.xmv, played with Korean active"""
    if not os.path.isfile(os.path.join(mv, 'opening.xmv')) or not kimg.has('MOVIE2\\OPENING.PSS'):
        return
    import subprocess, tempfile
    fd, tmp = tempfile.mkstemp(suffix='.pss')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(kimg.read('MOVIE2\\OPENING.PSS'))
        out = os.path.join(dst, 'opening.xmv')
        subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'), tmp, out + '.tmp.xmv'])
        os.replace(out + '.tmp.xmv', out)
    finally:
        os.remove(tmp)
    print('opening: the Korean title logo (movie\\opening.xmv)')


def base_movies(kr_path, kimg, stock, out):
    """the base game's movies in Korean (the Korean disc's MOVIE\\S*.PSS: the Japanese disc's video, a Korean dub of the
    same length): base_movie\\<name>.xap, the Korean sound for the stock English media\\movie\\<name>u.xmv, played in
    place of the stock <name>.xmv (Japanese audio) with Korean active and Vocals: Japanese"""
    mv, dst = os.path.join(stock, 'media', 'movie'), os.path.join(out, 'base_movie')
    drop_full_movies(dst)
    os.makedirs(dst, exist_ok=True)
    todo = []
    for n in sorted(kimg.files):
        d, f = n.rsplit('\\', 1) if '\\' in n else ('', n)
        if d != 'MOVIE' or not f.startswith('S') or not f.endswith('.PSS'):
            continue
        name = f[:-4].lower()
        en = os.path.join(mv, name + 'u.xmv')
        if os.path.isfile(en) and os.path.isfile(os.path.join(mv, name + '.xmv')):
            todo.append((kr_path, n, en, os.path.join(dst, name + '.xap')))
    for _, n in procpool.each(movie_job, todo, MOVIE_MB, 4):
        print('base movie', n, LANG, 'audio', flush=True)
    print(f'base movies: {len(todo)} with the {LANG} audio')


def main(kr_path, out, stock=arch.XBOX, runan=arch.RUNAN, with_voices=True, jp_path=None, with_movies=True):
    kimg = discs.check_kr_xl(kr_path)
    kelf = kimg.read(KR_ELF)
    codec = K.Codec(struct.unpack_from('<%dI' % K.KR_FONT_N, kelf, K.KR_FONT))
    has_xl = os.path.isfile(os.path.join(runan, 'xbe.ovl'))
    V = View(stock, runan) if has_xl else StockView(stock)
    if jp_path:
        return make_maps(jp_path, kimg, V, stock)
    import korean_maps
    maps = {'base_files': korean_maps.BASE_FILES, 'string_slots': korean_maps.STRING_SLOTS,
            'us_to_jp_clips': korean_maps.US_TO_JP_CLIPS,
            'us_to_jp_narration': getattr(korean_maps, 'US_TO_JP_NARRATION', {}), 'pv_slots': korean_maps.PV_SLOTS,
            'gv_src': korean_maps.GV_SRC}
    # the hand labels (korean_labels.py: Korean banks not in the Japanese order) over the made maps
    import korean_labels
    maps['pv_slots'] = [korean_labels.PV_SLOTS.get(c, s) for c, s in enumerate(maps['pv_slots'])]
    maps['gv_src'] = [korean_labels.GV_SRC.get(i, s) for i, s in enumerate(maps['gv_src'])]
    have = {va for va, _ in maps['string_slots']}
    maps['string_slots'] = maps['string_slots'] + [r for r in korean_labels.STRING_SLOTS if r[0] not in have]
    os.makedirs(out, exist_ok=True)

    font, codes = make_font(open(os.path.join(stock, 'media', 'KANJI.TM2'), 'rb').read(), kimg.read('KANJI.TM2'),
                            codec)
    open(os.path.join(out, 'font.tm2'), 'wb').write(font)
    open(os.path.join(out, 'font.bin'), 'wb').write(codes)
    print(f'font: {len(codec.table())} codes')

    kb = Bns(kimg, 'LINKDATA.BNS', ps2_table(kimg.read(KR_BASE_ELF), KR_BASE_TAB))
    new = build_base(V, kb, maps, codec)
    runs, rows = place(V, new, BASE_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as f:
        f.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    print(f'base text: {len(new)} files ({sum(1 for r in rows if r[1] * 2048 >= BASE_APPEND)} appended)')

    kb_elf = kimg.read(KR_BASE_ELF)
    with open(os.path.join(out, 'strings.bin'), 'wb') as f:
        f.write(b'KRST' + struct.pack('<I', len(maps['string_slots'])))
        for va, ko in maps['string_slots']:
            s = codec.encode(cstr(kb_elf, struct.unpack_from('<I', kb_elf, ko)[0]))
            f.write(struct.pack('<II', va, len(s)) + s)
    print(f'program strings: {len(maps["string_slots"])} pointers')

    if with_voices:
        us2jp = {int(a): b for a, b in maps['us_to_jp_clips'].items()}
        src = os.path.join(runan, 'voice_jp_src.json')
        n2jp = {int(a): b for a, b in maps['us_to_jp_narration'].items()}
        extra = {}
        # narration: the base paragraphs in every mode (Xbox paragraph p = US narration p), XL's with XTREME
        paras = {p: n2jp[p] for p in range(XBOX_NARR) if p in n2jp}
        if has_xl and os.path.isfile(src):
            jsrc = json.load(open(src))
            for c, (kind, i) in jsrc['clips'].items():
                if kind == 'v' and i in us2jp:
                    extra[int(c)] = us2jp[i]
            for p, (kind, i) in jsrc.get('paras', {}).items():
                if kind == 'n' and i in n2jp:
                    paras[int(p) | XTREME_PARA] = n2jp[i]
            # the port's own paragraphs 205-212 (port_musou_battles.EXTRA: XL paragraph x is narration 205 + x; Hu Lao
            # Gate's coalition side's last page is 209), which voice_jp_src.json leaves out
            import port_musou_battles as M
            for k, (xp, _) in enumerate(M.EXTRA):
                if 205 + xp in n2jp:
                    paras.setdefault((M.EXTRA0 + k) | XTREME_PARA, n2jp[205 + xp])
        elif has_xl:
            print('voice_jp_src.json missing (tools\\xl\\port_japanese.py writes it): XL\'s extra lines stay Japanese')
        clips = voices(kimg, kelf, extra)
        # XL's clips that are narration (the port's paragraphs 205-212 played as clips 324-331: voice_jp_src.json kind
        # 'n'): the Korean narration (stock clip numbers with the XTREME bit)
        if has_xl and os.path.isfile(src):
            nc = {(int(c) if int(c) >= XBOX_CLIPS else int(c) | XTREME_CLIP): n2jp[i]
                  for c, (kind, i) in jsrc['clips'].items() if kind == 'n' and i in n2jp}
            clips.update(narration(kimg, kelf, nc))
        blob, rows = bytearray(), []
        for c in sorted(clips):
            d = clips[c]
            rows.append((c, (VOICE_BASE + len(blob)) // 2048, len(d)))
            blob += d + bytes(-len(d) % 2048)
        nar, prow, at = narration(kimg, kelf, paras), [], {}
        for k in sorted(nar):
            d = nar[k]
            if d not in at:
                at[d] = ((VOICE_BASE + len(blob)) // 2048, len(d))
                blob += d + bytes(-len(d) % 2048)
            prow.append((k, *at[d]))
        open(os.path.join(out, 'voice.dat'), 'wb').write(blob)
        with open(os.path.join(out, 'voice.bin'), 'wb') as f:
            f.write(b'KRVO' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<3I', *r) for r in rows))
            f.write(struct.pack('<I', len(prow)) + b''.join(struct.pack('<3I', *r) for r in prow))
        print(f'voices: {len(rows)} clips ({len(extra)} of XL\'s), {len(prow)} narration paragraphs '
              f'({sum(1 for k in nar if k & XTREME_PARA)} XTREME), {len(blob) / 2 ** 20:.0f} MB')

    if with_voices:
        combat(kimg, stock, out, maps)

    if with_voices and with_movies:
        base_movies(kr_path, kimg, stock, out)
    if with_voices and with_movies and has_xl:
        movies(kr_path, kimg, runan, out)

    if has_xl:   # XL's text, for this overlay
        import port_japanese_text
        port_japanese_text.main(kr_path, stock, runan, profile='kr', out=os.path.join(out, 'xl'), codec=codec,
                                base_kr=new)
    else:
        print('no XL overlay: XL\'s text not made (the base game\'s Korean works without it)')

    if codec.missing:
        print('codes missing from the Korean font (shown as spaces):', {hex(c): n for c, n in codec.missing.items()})
    json.dump({'name': 'Korean', 'format': PACK_FORMAT, 'source': 'Jin Samguk Mussang 2 Maengjangjeon (Korea), '
               'SLPM-67550', 'voices': bool(with_voices)}, open(os.path.join(out, 'pack.json'), 'w'), indent=1)
    print('pack written to', out)


if __name__ == '__main__':
    argv = sys.argv[1:]
    jp = None
    if '--make-maps' in argv:
        k = argv.index('--make-maps')
        jp = argv[k + 1]
        del argv[k:k + 2]
    flags = [v for v in argv if v.startswith('--')]
    a = [v for v in argv if not v.startswith('--')]
    if len(a) < 2:
        print(__doc__)
        sys.exit(2)
    main(a[0], a[1], a[2] if len(a) > 2 else arch.XBOX, a[3] if len(a) > 3 else arch.RUNAN,
         '--no-voices' not in flags, jp, '--no-movies' not in flags)
