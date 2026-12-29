r"""Japanese text for XL's content (the Xbox's Options > Settings > Subtitles: Japanese), from the player's Japanese XL
disc (Shin Sangoku Musou 2 Moushouden, SLPM-65170). Optional: without that disc nothing here is made and XL's stages
keep today's text.

The Xbox keeps its text in pairs of archive files, Japanese and English, and picks one by the dword at VA 0x2469D0
(1 = Japanese). The XL port (port_musou_battles.py) took XL's US disc, which has English only: it wrote each XL event
file into both places of a pair ("each XL file twice") and XL's in-battle lines into the English place only, so with
Japanese subtitles XL's stages showed English event text and the base game's Japanese battle lines. The Japanese disc
has XL's Japanese text in the same files, numbered differently (its LINKDAT2 has 2919 files, the US one 3014: the
text blocks differ, notes\xl_japanese_text.md). This tool finds what the XL overlay serves in each Japanese place
(by content, against the US disc's files) and writes the Japanese disc's version there:
  - event scripts (1323 + 8 * map + 0 / 2): the script the overlay serves (XL's US code and voice data) with its text
    section (section 1, the dialogue by index) from the Japanese disc's script of the stage (LINKDAT2 2406 + 2 * map);
  - in-battle dialogue (1323 + 8 * map + 4 / 6): the Japanese disc's file (2407 + 2 * map), its lines put in the
    order of the US file the overlay serves there (XL's US release has two orders, TEXT_SWAPPED in the porter; the
    Japanese disc has one, the US first file's);
  - battle messages (1914 + 2 * map, the pair of 1913 + 2 * map): the Japanese disc's 2716 + ... (Chi Bi's second file
    for sides 2 / 3 too, msg_map8_side2_jp.bin, src/game/xl_chi_bi.cpp);
  - stage introductions (1262, the pair of 1263): XL's paragraphs in Japanese (the Japanese disc's 1985, by the US
    disc's 2033 paragraph the English bank holds), also the paragraphs from 205 on;
  - battle notices (notices_jp.bin, src/game/xl_notices.cpp) and the Novice treasure chest line.
The Xbox's font (media\KANJI.TM2, 1024 x 640, a glyph slot per Shift-JIS code of the sorted table at VA 0x222E60,
2128 codes, searched by 0x7ED50; two 2-bit glyphs a 4-bit pixel, 42 x 24-pixel pairs a row) lacks some of XL's
characters. They get the free slots after the Xbox's last (2128-2183, empty in its picture), drawn from the Japanese
disc's KANJI.TM2 (same layout, 2294 codes): kanji_jp.tm2 is the Xbox's picture with them, kanji_jp.bin the codes
("XLKJ", u32 first slot, u32 n, n x u32 code, sorted); src/game/xl_japanese_text.cpp serves both in XL mode.

Archive data is written as the overlay's own: in place when it fits the file's sectors, else after everything the
overlay has (these files are read through the file table), with the table entries changed:
  text_jp.ovl      archive runs ("XLOV", as linkdataUS.ovl), served over the overlay's with XTREME
  text_jp_xbe.ovl  the file table entries that change ("XLOV" by address, as xbe.ovl)
  text_jp.txt      "key <xbe.ovl size> <linkdataUS.ovl size> <FNV-1a 64 of xbe.ovl>", then the files touched (their Z:
                   cache copies go on a switch); the game uses the text only with the overlay it was made for
    py -3 port_japanese_text.py <Japanese XL disc: image or folder> [stock game folder] [overlay folder]"""
import hashlib, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
import numpy as np
import arch
import discs
import korean as K

JP_ELF = 'SLPM_651.70'
JP_LINK_TAB = 0x17A9A4          # SLPM_651.70 file offset: LINKDAT2 table {end - start, start, size, 0}
KR_LINK_TAB = 0x17C5D4          # SLPM_675.50 (the Korean disc, profile 'kr'): the same table
KR_APPEND = 0x50000000          # profile 'kr': appended files from here (beside the Japanese text's, never both)
JP_FONT, JP_FONT_N = 0x1AB590, 2294
JP_NOTICES, NOTICES_N = 0x172BD0, 33   # XL's battle notices (the US disc's SLUS 0x288EE0 table, in Japanese)
JP_SCRIPT, JP_DIALOGUE = 2406, 2407    # + 2 * map (the US disc's 2455 + 4 * map: two scripts, two dialogue files)
JP_MESSAGES, US_MESSAGES = 2716, 2811  # one a map (Chi Bi two: maps from 9 on one later), the same on both discs
JP_INTRO, US_INTRO = 1985, 2033        # XL's introduction paragraphs (149)
US_EVENTS = 2455
TAB_VA, NFILES = 0x22F740, 2006        # linkdataUS file table {start sector, sectors, size, 0}
FONT_VA, FONT_N, FONT_ROOM = 0x222E60, 2128, 26 * 42 * 2   # 1024 x 640: 26 rows of 42 glyph pairs
NOTICES_VA, NOTICE_ROWS = 0x265A60, 38                     # the Xbox's English rows, then its Japanese
XL_OF = [*range(28), *range(23, 33)]                       # the Xbox's row -> XL's line (src/game/xl_notices.cpp)
CHIBI_SECOND = 2820                                        # US; Chi Bi sides 2 / 3 (src/game/xl_chi_bi.cpp)


# ------------------------------------------------------------------------------------------------- reading ---

def read_ovl(p):
    out = []
    with open(p, 'rb') as f:
        assert f.read(4) == b'XLOV', p
        n, = struct.unpack('<I', f.read(4))
        for _ in range(n):
            at, ln = struct.unpack('<QI', f.read(12))
            out.append((at, f.read(ln)))
    return out


def write_ovl(p, runs):
    with open(p, 'wb') as f:
        f.write(b'XLOV' + struct.pack('<I', len(runs)))
        for at, d in runs:
            f.write(struct.pack('<QI', at, len(d)) + d)


def fnv64(b):
    h = 0xCBF29CE484222325
    for c in b:
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def xbe_sections(x):
    base, = struct.unpack_from('<I', x, 0x104)
    n, sv = struct.unpack_from('<II', x, 0x11C)
    return [struct.unpack_from('<IIIII', x, sv - base + i * 56)[1:] for i in range(n)]


class View:
    """the XL game as the PC overlay serves it with XTREME: the stock files with xbe.ovl and linkdataUS.ovl laid over"""

    def __init__(self, stock, runan):
        self.x = bytearray(open(os.path.join(stock, 'default.xbe'), 'rb').read())
        self.secs = xbe_sections(self.x)
        self.stock_tab = self.table()
        self.xbe_runs = read_ovl(os.path.join(runan, 'xbe.ovl'))
        for va, d in self.xbe_runs:
            o = self.fo(va)
            self.x[o:o + len(d)] = d
        self.runs = read_ovl(os.path.join(runan, 'linkdataUS.ovl'))
        self.ld = open(os.path.join(stock, 'media', 'linkdataUS.bns'), 'rb')
        self.tab = self.table()

    def fo(self, va):
        for v, vs, raw, rs in self.secs:
            if v <= va < v + rs:
                return va - v + raw
        raise KeyError(hex(va))

    def table(self):
        o = self.fo(TAB_VA)
        return [struct.unpack_from('<3I', self.x, o + 16 * i) for i in range(NFILES)]

    def read(self, pos, n, xl=True):
        self.ld.seek(pos)
        b = bytearray(self.ld.read(n))
        b += bytes(n - len(b))
        if xl:
            for at, d in self.runs:
                lo, hi = max(at, pos), min(at + len(d), pos + n)
                if lo < hi:
                    b[lo - pos:hi - pos] = d[lo - at:hi - at]
        return bytes(b)

    def get(self, i, xl=True):
        s, c, z = (self.tab if xl else self.stock_tab)[i]
        return self.read(s * 2048, z, xl)

    def end(self):
        self.ld.seek(0, 2)
        e = self.ld.tell()
        for at, d in self.runs:
            e = max(e, at + len(d))
        for s, c, z in self.tab:
            e = max(e, (s + c) * 2048)
        return (e + 2047) // 2048 * 2048

    def cstr(self, va):
        o = self.fo(va)
        return bytes(self.x[o:self.x.index(b'\0', o)])


class JpDisc:
    """the Japanese XL disc, read in place: SLPM_651.70, LINKDAT2.BNS by file number, KANJI.TM2; or with profile 'kr'
    the Korean one (SLPM_675.50, its LINKDAT2 table at 0x17C5D4: the Japanese disc's numbering, the files translated)"""

    def __init__(self, path, profile='jp'):
        self.img = discs.check_kr_xl(path) if profile == 'kr' else discs.check_jp_xl(path)
        self.elf = self.img.read('SLPM_675.50' if profile == 'kr' else JP_ELF)
        ph, = struct.unpack_from('<I', self.elf, 0x1C)
        off, va = struct.unpack_from('<II', self.elf, ph + 4)
        self.delta = va - off
        T, o = [], KR_LINK_TAB if profile == 'kr' else JP_LINK_TAB
        while True:
            a, b, c, end = struct.unpack_from('<4I', self.elf, o)
            if c != 0 or (T and end - a != T[-1][0] + T[-1][1]):
                break
            T.append((end - a, a, b))
            o += 16
        assert len(T) == 2919, len(T)
        self.T = T
        self.f, self.base = self.img.open_range('LINKDAT2.BNS')

    def get(self, i):
        s, c, z = self.T[i]
        self.f.seek(self.base + s * 2048)
        return self.f.read(z)

    def cstr(self, va):
        o = va - self.delta
        return self.elf[o:self.elf.index(b'\0', o)]


# --------------------------------------------------------------------------------------------- text formats ---

def sjis_codes(b):
    """the double-byte codes of a Shift-JIS text (as the Xbox's text code reads it: lead 0x81-0x9F, 0xE0-0xFC)"""
    out, i = [], 0
    while i < len(b):
        c = b[i]
        if (0x81 <= c <= 0x9F or 0xE0 <= c <= 0xFC) and i + 1 < len(b):
            out.append((c << 8) | b[i + 1])
            i += 2
        else:
            i += 1
    return out


def text_run(b, o=0):
    """a text inside a record: bytes from o up to the first byte below 0x0A (its NUL, or the data after it)"""
    e = o
    while e < len(b) and b[e] >= 0x0A:
        e += 1
    return b[o:e]


def table(d):
    """u32 count, count offsets, the entries: the entries' bytes (each up to the next one)"""
    n, = struct.unpack_from('<I', d, 0)
    offs = list(struct.unpack_from('<%dI' % n, d, 4))
    ends = sorted(set(offs + [len(d)]))
    return [d[o:ends[ends.index(o) + 1]] for o in offs], offs


def strings(d):
    n, = struct.unpack_from('<I', d, 0)
    return [d[o:d.index(b'\0', o)] for o in struct.unpack_from('<%dI' % n, d, 4)]


def pack_strings(ss):
    """a string table, entries with the same text sharing one copy (as the porter packs the intro banks)"""
    body, offs, at = bytearray(), [], {}
    head = 4 + 4 * len(ss)
    for s in ss:
        if s not in at:
            at[s] = head + len(body)
            body += s + b'\0'
        offs.append(at[s])
    return struct.pack('<I', len(ss)) + struct.pack('<%dI' % len(ss), *offs) + bytes(body)


def script_sections(d):
    n, = struct.unpack_from('<I', d, 0)
    offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
    return [d[offs[i]:offs[i + 1]] for i in range(n)]


def pack_sections(ss):
    head = 4 + 4 * len(ss)
    offs, body = [], bytearray()
    for s in ss:
        offs.append(head + len(body))
        body += s + bytes(-len(s) % 4)
    return struct.pack('<I', len(ss)) + struct.pack('<%dI' % len(ss), *offs) + bytes(body)


def script_texts(sec):
    entries, _ = table(sec)
    return [text_run(e) for e in entries]


def dialogue_pieces(d):
    """in-battle dialogue: records (one a character), each u32 count, count offsets, the pieces (text, then data)"""
    recs, offs = table(d)
    out = []
    for r in recs:
        c, = struct.unpack_from('<I', r, 0)
        po = list(struct.unpack_from('<%dI' % c, r, 4))
        assert po == sorted(po) and po[0] == 4 + 4 * c and len(set(po)) == c, po
        ends = sorted(set(po + [len(r)]))
        out.append((r, po, [r[o:ends[ends.index(o) + 1]] for o in po]))
    return out, offs


def reorder_dialogue(jp, us_ref, us_place):
    """the Japanese file in us_place's line order: its pieces line up with us_ref's (the US first file), us_place has
    them in another order per record; a piece goes where us_place has the same English text"""
    J, joffs = dialogue_pieces(jp)
    R, _ = dialogue_pieces(us_ref)
    P, _ = dialogue_pieces(us_place)
    assert len(J) == len(R) == len(P), (len(J), len(R), len(P))
    out = bytearray(jp[:4 + 4 * len(J)])
    moved = 0
    for (jr, jpo, jps), (_, _, rps), (_, _, pps) in zip(J, R, P):
        assert len(jps) == len(rps) == len(pps)
        rt = [text_run(p) for p in rps]
        order, used = [], set()
        for p in pps:
            q = next(q for q in range(len(rt)) if q not in used and rt[q] == text_run(p))
            used.add(q)
            order.append(q)
        moved += sum(q != k for k, q in enumerate(order))
        c = len(jps)
        head = 4 + 4 * c
        rec = bytearray(struct.pack('<I', c))
        body = bytearray()
        offs = []
        for q in order:
            offs.append(head + len(body))
            body += jps[q]
        rec += struct.pack('<%dI' % c, *offs) + body
        rec += bytes(len(jr) - len(rec))   # the record keeps its size (its tail padding)
        assert len(rec) == len(jr)
        out += rec
    assert len(out) == len(jp)
    return bytes(out), moved


def specs(s):
    """the format specifiers and colour codes of a line, in order"""
    out, i = [], 0
    while i < len(s):
        if s[i] == 0x25 and i + 1 < len(s):
            out.append(s[i:i + 2])
            i += 2
        elif s[i] == 0x1B and i + 2 < len(s):
            i += 3
        else:
            i += 1
    return out


# ------------------------------------------------------------------------------------------------------ font ---

def font_pixels(d):
    tot, clut, im, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, 16)
    assert it == 4 and ncol == 32, 'not the 4-bit, 32-colour KANJI.TM2'
    raw = np.frombuffer(d[16 + hdr:16 + hdr + im], np.uint8).reshape(h, w // 2)
    px = np.empty((h, w), np.uint8)
    px[:, 0::2] = raw & 15
    px[:, 1::2] = raw >> 4
    return px, 16 + hdr, im, w, h


def glyph(px, i):
    p = i >> 1
    x, y = (p % 42) * 24, (p // 42) * 24
    return (px[y:y + 24, x:x + 24] >> ((i & 1) * 2)) & 3


def put_glyph(px, i, g):
    p = i >> 1
    x, y = (p % 42) * 24, (p // 42) * 24
    sh = (i & 1) * 2
    blk = px[y:y + 24, x:x + 24]
    blk &= np.uint8(15 & ~(3 << sh))
    blk |= (g.astype(np.uint8) << sh)


def make_font(stock_tm2, jp_tm2, xbox_codes, jp_codes, need):
    """the Xbox's KANJI.TM2 with the glyphs of need (codes it lacks) in its free slots from FONT_N on"""
    xp, xo, xn, w, h = font_pixels(stock_tm2)
    jp, _, _, _, _ = font_pixels(jp_tm2)
    assert (w, h) == (1024, 640), (w, h)
    # past 640 rows' room (XL's menus in Japanese need more: tools/xl/port_japanese_xl.py) the picture grows to 768
    # rows, the Japanese XL disc's own font's height: 32 rows of 42 glyph pairs (a slot's place is the same arithmetic,
    # 0x7ED90; the game takes the size from the picture's header)
    tall = FONT_N + len(need) > FONT_ROOM
    if tall:
        xp = np.concatenate([xp, np.zeros((128, w), np.uint8)], 0)
    room = (32 if tall else 26) * 42 * 2
    assert FONT_N + len(need) <= room, f'{len(need)} new characters, room for {room - FONT_N}'
    for i in range(FONT_N, FONT_N + len(need)):
        assert not glyph(xp, i).any(), f'slot {i} of the Xbox font is not empty'
    ji = {c: i for i, c in enumerate(jp_codes)}
    for k, c in enumerate(need):
        put_glyph(xp, FONT_N + k, glyph(jp, ji[c]))
    raw = (xp[:, 0::2] | (xp[:, 1::2] << 4)).astype(np.uint8).tobytes()
    if not tall:
        assert len(raw) == xn
        return stock_tm2[:xo] + raw + stock_tm2[xo + xn:]
    # (the header: the picture's total size, its image size and its height grow by 128 rows' bytes)
    head = bytearray(stock_tm2[:xo])
    grow = len(raw) - xn
    struct.pack_into('<I', head, 16, struct.unpack_from('<I', head, 16)[0] + grow)
    struct.pack_into('<I', head, 24, struct.unpack_from('<I', head, 24)[0] + grow)
    struct.pack_into('<H', head, 16 + 0x16, 768)
    return bytes(head) + raw + stock_tm2[xo + xn:]


# ------------------------------------------------------------------------------------------------------ main ---

def main(jp_path, stock=arch.XBOX, runan=arch.RUNAN, profile='jp', out=None, codec=None, base_kr=None, disc=None):
    """profile 'kr' (tools\\xl\\port_korean.py): the Korean disc's files, re-encoded by codec (tools\\xl\\korean.py),
    into out (the pack's xl folder) as text.ovl / text_xbe.ovl / text.txt; base_kr: the pack's base game files (the
    Korean intro bank's base paragraphs). Profile 'zh' (tools\\xl\\port_chinese_ps2.py) as 'kr', its files from disc
    (tools\\xl\\zh_xl.ZhDisc: the Japanese XL disc's put to the Remaster's Chinese, codec zh_xl.Utf8Codec): the intro
    paragraphs as they are (the Chinese fits the box: at most 82 cells of its 84), the officers' files left to the
    base pack (the Taiwanese disc's lines; XL's few bodyguard lines in them stay as they are)"""
    zh = profile == 'zh'
    kr = profile in ('kr', 'zh')
    D = disc or JpDisc(jp_path, profile)
    U = arch.xl()
    V = View(stock, runan)
    used = set()          # Shift-JIS codes of the Japanese text written
    new = {}              # file -> data for its Japanese place
    report = []

    # events: scripts (k 0, 1) and in-battle dialogue (k 2, 3), Japanese place 1323 + 8 m + 2 k, English + 1
    for m in range(23):
        us = [U.get(US_EVENTS + 4 * m + k) for k in range(4)]
        jscript, jdlg = D.get(JP_SCRIPT + 2 * m), D.get(JP_DIALOGUE + 2 * m)
        for k in range(4):
            jpl, enl = 1323 + 8 * m + 2 * k, 1324 + 8 * m + 2 * k
            F = V.get(enl)
            if F == V.get(enl, False):
                continue   # the base game's file stays (XL kept it): its Japanese stays too
            if V.get(jpl) != F:
                report.append(f'file {jpl}: the overlay\'s Japanese place is not its English copy, left as is')
                continue
            if k < 2:
                assert F in us[:2], (m, k)
                fs, js = script_sections(F), script_sections(jscript)
                assert len(fs) == len(js) == 6, (m, k)
                ft, jt_ = script_texts(fs[1]), script_texts(js[1])
                assert len(ft) == len(jt_), (m, k, len(ft), len(jt_))
                for t in jt_:
                    used |= set(sjis_codes(t))
                new[jpl] = pack_sections(fs[:1] + [K.encode_section(codec, js[1]) if kr else js[1]] + fs[2:])
            else:
                assert F in us[2:], (m, k)
                d, moved = reorder_dialogue(jdlg, us[2], F)
                for r, po, ps in dialogue_pieces(d)[0]:
                    for p in ps:
                        used |= set(sjis_codes(text_run(p)))
                new[jpl] = K.encode_file(codec, d, 'dialogue') if kr else d
                if moved:
                    report.append(f'map {m}: dialogue {jpl} in the second order ({moved} lines moved)')
    nev = len(new)

    # battle messages: Japanese 1914 + 2 m (the English 1913 + 2 m holds XL's)
    chibi2 = None
    for m in range(23):
        F = V.get(1913 + 2 * m)
        if F == V.get(1913 + 2 * m, False):
            continue
        u = US_MESSAGES + m + (1 if m >= 9 else 0)
        ud = U.get(u)
        assert F == ud or (F[:len(ud)] == ud and not F[len(ud):].strip(b'\0')), m
        jd = D.get(JP_MESSAGES + u - US_MESSAGES)
        us_s, jp_s = strings(ud), strings(jd)
        assert len(us_s) == len(jp_s), (m, len(us_s), len(jp_s))
        bad = [i for i, (a, b) in enumerate(zip(us_s, jp_s)) if [x for x in specs(a) if x != b'%%'] !=
               [x for x in specs(b) if x != b'%%']]
        if bad:
            report.append(f'map {m}: messages {bad} have other format codes in Japanese')
        for s in jp_s:
            used |= set(sjis_codes(s))
        if kr:
            jd = K.encode_file(codec, jd, 'strings')
        if m == 8:   # Chi Bi: the map's file has room for the second (sides 2 / 3), swapped in at load
            chibi2 = D.get(JP_MESSAGES + CHIBI_SECOND - US_MESSAGES)
            for s in strings(chibi2):
                used |= set(sjis_codes(s))
            if kr:
                chibi2 = K.encode_file(codec, chibi2, 'strings')
            jd += bytes(max(0, len(chibi2) - len(jd)))
        new[1914 + 2 * m] = jd
    nmsg = len(new) - nev

    # officers' own lines (a file per officer class, Japanese then English, the Xbox's table VA 0x265B90; XL's US one
    # SLUS VA 0x289010, the Japanese disc's file = the US one's - 47): the porter filled the English "Dummy!!!" lines
    # with XL's (Warrior bodyguard lines 19-24 for some officers); their Japanese "ダミー" get XL's Japanese
    us_elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    xt = struct.unpack_from('<45I', V.x, V.fo(0x265B90))
    xl_files = struct.unpack_from('<45I', us_elf, 0x289010 - 0xFF800)
    dummy = 'ダミー'.encode('cp932')
    nofficer = 0
    for c in range(0 if zh else 45):
        jp_now, en_now, en_stock = strings(V.get(xt[c])), strings(V.get(xt[c] + 1)), strings(V.get(xt[c] + 1, False))
        xj = strings(D.get(xl_files[c] - 47))
        assert len(xj) == len(jp_now) and (kr or sum(a == b for a, b in zip(xj, jp_now)) >= len(jp_now) - 6), c
        lines = [xj[k] if t == dummy and xj[k] != dummy and k < len(en_now) and k < len(en_stock) and
                 en_now[k] != en_stock[k] else t
                 for k, t in enumerate(jp_now)]
        if kr and lines != jp_now:   # Korean: the whole file (its other lines come from the same disc)
            lines = [codec.encode(t) for t in xj]
        if lines != jp_now:
            nofficer += sum(a != b for a, b in zip(lines, jp_now))
            for t in lines:
                used |= set(sjis_codes(t))
            new[xt[c]] = pack_strings(lines)
    report.append(f'officer lines: {nofficer} Japanese "Dummy" lines filled with XL\'s')

    # stage introductions: the Japanese bank 1262 (English 1263), XL's paragraphs by the US paragraph they hold
    us_p, jp_p = strings(U.get(US_INTRO)), strings(D.get(JP_INTRO))
    assert len(us_p) == len(jp_p) == 149
    en, en0 = strings(V.get(1263)), strings(V.get(1263, False))
    jb = strings(V.get(1262))
    assert len(en) == len(jb), (len(en), len(jb))
    if kr and base_kr and 1262 in base_kr:   # the base game's paragraphs in Korean too (the file is the overlay's)
        kb = strings(base_kr[1262])
        jb = kb + jb[len(kb):]
    nintro = 0
    for p in range(len(en)):
        if p < len(en0) and en[p] == en0[p]:
            continue
        if en[p] not in us_p:
            report.append(f'intro paragraph {p}: not one of XL\'s, left as is')
            continue
        jb[p] = (codec.encode(jp_p[us_p.index(en[p])]) if zh else
                 codec.encode(K.wrap(jp_p[us_p.index(en[p])])) if kr else jp_p[us_p.index(en[p])])
        used |= set(sjis_codes(jb[p]))
        nintro += 1
    new[1262] = pack_strings(jb)

    if kr:
        return write_kr(V, new, out, runan, chibi2, report, nev, nmsg, nintro)

    # battle notices: XL's Japanese lines (the same order as its English, make_notices.py), where their format codes
    # are the Xbox's Japanese rows' (XL's bodyguard line 16 names the bodyguard, the Xbox's row passes no name)
    xl_jp = [D.cstr(struct.unpack_from('<I', D.elf, JP_NOTICES + 4 * k)[0]) for k in range(NOTICES_N)]
    assert b'%s' in xl_jp[0] and len(xl_jp[32]) > 4
    xbox_jp = [V.cstr(struct.unpack_from('<I', V.x, V.fo(NOTICES_VA + 4 * (NOTICE_ROWS + r)))[0])
               for r in range(NOTICE_ROWS)]
    keep = sorted({XL_OF[r] for r in range(NOTICE_ROWS) if specs(xbox_jp[r]) != specs(xl_jp[XL_OF[r]])})
    lines = [b'' if k in keep else t for k, t in enumerate(xl_jp)]
    i = D.elf.find('\x1bG2宝箱\x1bG7出現'.encode('cp932'))   # Novice's treasure chest line
    assert i > 0
    lines.append(D.elf[D.elf.rfind(b'\0', 0, i) + 1:D.elf.index(b'\0', i)])
    for t in lines:
        used |= set(sjis_codes(t))
    head = b'XLNT' + struct.pack('<I', len(lines))
    at, offs, body = len(head) + 4 * len(lines), [], b''
    for t in lines:
        offs.append(at + len(body))
        body += t + b'\0'
    notices = head + struct.pack('<%dI' % len(lines), *offs) + body
    report.append(f'notices: XL\'s Japanese wording, lines {keep} kept as the Xbox\'s (other format codes)')

    # XL's own menus, names and pictures for the LANGUAGE row's 日本語 (xl\runan\jp: tools\xl\port_japanese_xl.py),
    # their characters in the font too
    if not kr:
        import port_japanese_xl
        used |= port_japanese_xl.main(D, runan)

    # font: the characters the Xbox's table lacks
    xbox_codes = struct.unpack_from('<%dI' % FONT_N, V.x, V.fo(FONT_VA))
    jp_codes = struct.unpack_from('<%dI' % JP_FONT_N, D.elf, JP_FONT)
    assert list(xbox_codes) == sorted(xbox_codes) and list(jp_codes) == sorted(jp_codes)
    need = sorted(used - set(xbox_codes))
    missing = [c for c in need if c not in set(jp_codes)]
    assert not missing, ['%04X' % c for c in missing]
    font = make_font(open(os.path.join(stock, 'media', 'KANJI.TM2'), 'rb').read(), D.img.read('KANJI.TM2'),
                     xbox_codes, jp_codes, need)

    # archive data: in place where it fits, else after everything the overlay has; the table entries that change
    runs, entries, appended = [], [], []
    free = V.end()

    def shared(i):
        """another file's sectors overlap file i's (the Ru Nan install points both places of a pair at one copy)"""
        s, c, _ = V.tab[i]
        return any(k != i and V.tab[k][1] and V.tab[k][0] < s + c and s < V.tab[k][0] + V.tab[k][1]
                   for k in range(NFILES))
    for i in sorted(new):
        d = new[i]
        s, c, z = V.tab[i]
        n = (len(d) + 2047) // 2048
        if n <= c and not shared(i):
            runs.append((s * 2048, d + bytes(c * 2048 - len(d))))
            e = (s, c, len(d))
        else:
            runs.append((free, d + bytes(n * 2048 - len(d))))
            e = (free // 2048, n, len(d))
            free += n * 2048
            appended.append(i)
        if e != (s, c, z):
            entries.append((TAB_VA + 16 * i, struct.pack('<3I', *e)))
    os.makedirs(runan, exist_ok=True)
    write_ovl(os.path.join(runan, 'text_jp.ovl'), runs)
    write_ovl(os.path.join(runan, 'text_jp_xbe.ovl'), entries)
    xo = open(os.path.join(runan, 'xbe.ovl'), 'rb').read()
    key = f'key {len(xo)} {os.path.getsize(os.path.join(runan, "linkdataUS.ovl"))} {fnv64(xo):016x}'
    with open(os.path.join(runan, 'text_jp.txt'), 'w') as f:
        f.write(key + '\n' + '\n'.join(str(i) for i in sorted(new)) + '\n')
    with open(os.path.join(runan, 'kanji_jp.tm2'), 'wb') as f:
        f.write(font)
    with open(os.path.join(runan, 'kanji_jp.bin'), 'wb') as f:
        f.write(b'XLKJ' + struct.pack('<II', FONT_N, len(need)) + struct.pack('<%dI' % len(need), *need))
    with open(os.path.join(runan, 'notices_jp.bin'), 'wb') as f:
        f.write(notices)
    if chibi2 is not None:
        with open(os.path.join(runan, 'msg_map8_side2_jp.bin'), 'wb') as f:
            f.write(chibi2)
    for line in report:
        print(line)
    print(f'event files {nev}, message files {nmsg}, intro paragraphs {nintro}; {len(new)} files, '
          f'{len(appended)} appended {appended}, {len(entries)} table entries changed')
    print(f'font: {len(need)} characters added (slots {FONT_N}-{FONT_N + len(need) - 1} of {FONT_ROOM}): '
          + bytes(b for c in need for b in (c >> 8, c & 255)).decode('cp932'))
    print('wrote text_jp.ovl, text_jp_xbe.ovl, text_jp.txt, kanji_jp.tm2, kanji_jp.bin, notices_jp.bin'
          + (', msg_map8_side2_jp.bin' if chibi2 is not None else '') + ' to ' + runan)
    opening_jp(jp_path, runan)


def opening_jp(jp_path, runan):
    """XL's opening with the Japanese title logo ("猛将伝"; the overlay's opening.xmv is the US disc's): the Japanese
    disc's MOVIE2\\OPENING.PSS encoded whole (tools\\xmv\\pss2xmv.py, as the overlay's) into movie\\opening_jp.xmv, played with
    Subtitles: Japanese (src/game/xl_mode.cpp). Made once (the disc is checked by its MD5)."""
    mv = os.path.join(runan, 'movie')
    out = os.path.join(mv, 'opening_jp.xmv')
    if not os.path.isfile(os.path.join(mv, 'opening.xmv')) or os.path.isfile(out):
        return
    import subprocess, tempfile
    img = discs.Ps2Image(jp_path)
    if not img.has('MOVIE2\\OPENING.PSS'):
        return
    fd, tmp = tempfile.mkstemp(suffix='.pss')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(img.read('MOVIE2\\OPENING.PSS'))
        subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'), tmp, out + '.tmp.xmv'])
        os.replace(out + '.tmp.xmv', out)
    finally:
        os.remove(tmp)
    print('opening: the Japanese title logo (movie\\opening_jp.xmv)')


def write_kr(V, new, out, runan, chibi2, report, nev, nmsg, nintro):
    """profile 'kr': the pack's xl folder (the files in place where they fit and share no sector, else from KR_APPEND)"""
    runs, entries, free, appended = [], [], KR_APPEND, []
    for i in sorted(new):
        d = new[i]
        s, c, z = V.tab[i]
        n = (len(d) + 2047) // 2048
        if n <= c and not any(k != i and V.tab[k][1] and V.tab[k][0] < s + c and s < V.tab[k][0] + V.tab[k][1]
                              for k in range(NFILES)):
            runs.append((s * 2048, d + bytes(c * 2048 - len(d))))
            e = (s, c, len(d))
        else:
            runs.append((free, d + bytes(n * 2048 - len(d))))
            e = (free // 2048, n, len(d))
            free += n * 2048
            appended.append(i)
        entries.append((TAB_VA + 16 * i, struct.pack('<3I', *e)))   # every file's (the pack sets them whole)
    os.makedirs(out, exist_ok=True)
    write_ovl(os.path.join(out, 'text.ovl'), runs)
    write_ovl(os.path.join(out, 'text_xbe.ovl'), entries)
    xo = open(os.path.join(runan, 'xbe.ovl'), 'rb').read()
    key = f'key {len(xo)} {os.path.getsize(os.path.join(runan, "linkdataUS.ovl"))} {fnv64(xo):016x}'
    with open(os.path.join(out, 'text.txt'), 'w') as f:
        f.write(key + '\n' + '\n'.join(str(i) for i in sorted(new)) + '\n')
    if chibi2 is not None:
        open(os.path.join(out, 'msg_map8_side2.bin'), 'wb').write(chibi2)
    for line in report:
        print(line)
    print(f'XL text: event files {nev}, message files {nmsg}, intro paragraphs {nintro}; {len(new)} files, '
          f'{len(appended)} appended -> {out}')
    return new


if __name__ == '__main__':
    a = [v for v in sys.argv[1:] if not v.startswith('--')]
    if not a:
        print(__doc__)
        sys.exit(2)
    main(a[0], a[1] if len(a) > 1 else arch.XBOX, a[2] if len(a) > 2 else arch.RUNAN)
