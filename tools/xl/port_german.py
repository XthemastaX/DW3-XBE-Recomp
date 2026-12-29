r"""The German language pack (lang\german beside the exe), from the player's own German PAL disc ("Dynasty Warriors 3 -
Xtreme Legends Complete Edition", German: SLES_506.41 base game + SLES_514.43 XL). German takes the game's English
slot (Options > Settings > Subtitles: English), as the Korean pack takes the Japanese one (port_korean.py); the game's
code reads it as English, no routine changed: the PAL text uses the Latin font's own accent codes (0xA3 a-umlaut,
0xA4 o-umlaut, 0xA5 u-umlaut ...), the cells the Xbox's font has (notes\pal_languages.md).

What it makes (step 1, the base game's text):
  base.ovl / base_tab.bin  the Xbox's English text files in German, as the Korean pack's (archive runs over the stock
                           archive: in place when a file fits its sectors and shares none, else from BASE_APPEND on;
                           "KRTB" table rows), served by src/game/xl_mode.cpp with German active
  pack.json

The German disc's LINKDATA keeps each base text file three times in a row: English (n), French (n + 1), German
(n + 2). Each Xbox English text file is matched to the disc's English copy (the same bytes, else the same lines), and
gets the German one: whole, or for the event scripts the Xbox changed, its own code with the German text section;
the dialogue files whose lines the Xbox ordered differently get the German lines in the Xbox's order.
Not in the PAL release: the subtitles of the scene scripts' cutscenes (file 95, the US disc's 2121; the PAL release
dubbed them) stay English.

    py -3 port_german.py <German PAL disc image> [out folder] [stock game folder] [overlay folder]
                         [--xbox-pal <the European Xbox release's folder>] [--no-voices] [--no-movies]"""
import collections, hashlib, json, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
import procpool   # (before numpy: its memory setting)
import arch
import discs
import korean as K
import port_korean as P
from port_japanese_text import View, write_ovl, xbe_sections

DE_BASE_ELF, DE_BASE_TAB = 'SLES_506.41', 0x1F9414   # LINKDATA.BNS's table (2401 files)
DE_XL_ELF, DE_XL_TAB = 'SLES_514.43', 0x196894       # LINKDAT2.BNS's (3014, the US disc's numbering)
BASE_APPEND = 0x60000000                             # base.ovl's appended files (past the Korean pack's 0x40000000 / 0x50000000)
GERMAN = 2                                           # the German copy: the English one + 2
DE_WORDS = [b' und ', b' der ', b' die ', b' nicht ', b' ist ', b' wir ', b'\xa5', b'\xa3', b'\xa4']
EN_WORDS = [b' the ', b' and ', b' you ', b' is ', b' of ', b' we ']
LANG, LANG_NAME = 'de', 'German'
VOICE_BANK, PAL_VOICE_FILE, MOVIE_SUFFIX = 'VOICE_G.BNS', 'voice_g.bns', 'G.xmv'
COND_ANCHOR = b'oder alle \x1bG3Bauern'
MOVIE_ANCHOR = b'\0Xtreme Legends\0\0Die Revolution'   # (XL's movie titles in LINKOVL.BNS)
TREASURE_ANCHOR = b'\x1bG2Schatzkiste\x1bG7'   # (Novice's treasure chest line in the XL program)


def set_lang(code):
    """the pack's language ('de' German, 'fr' French): the module's language constants set for it. The names stay the
    German ones (DE_*, GERMAN ...): German was built first; with 'fr' they hold the French disc's / copy's values.
    French (notes\\french_pack.md): the French XL Complete Edition PS2 disc (the same base program, SLES_506.41, its
    own XL one), the European Xbox release's French copies (English + 1, the program rows' second pointer). Its
    accented letters stay PAL bytes (src/game/lang_german.cpp's letter hooks draw 0xA0-0xBF from the font's own
    cells): no LETTERS remap; the lines written here for German have no French yet (English stays there)."""
    global LANG, DE_XL_ELF, DE_XL_TAB, GERMAN, DE_WORDS, LETTERS, DE_VOICE_TAB, VOICE_BANK, PAL_VOICE_TAB, \
        PAL_VOICE_FILE, DE_XL_CLIPS, DE_XL_NARR, PAL_MENU_DE, MOVIE_SUFFIX, HUD_STRINGS, MUSIC_SHORT, SHORTER, \
        CODE_EXTRA, PORT_HELP, NAME_FULL, SIDE_DE, SUBTITLE_TRIMS, XL_NOTICES, DE_XL_LIST_SHIFT, COND_ANCHOR, \
        XL_COND_DE, LANG_NAME, TREASURE_ANCHOR, MOVIE_ANCHOR
    LANG = code
    if code == 'de':
        return
    assert code == 'fr', code
    LANG_NAME = 'French'
    DE_XL_ELF, DE_XL_TAB = 'SLES_514.42', 0x196AA4
    GERMAN = 1
    DE_WORDS = [b' le ', b' la ', b' les ', b' de ', b' et ', b' vous ', b'\xad', b'\xaa', b'\xac']
    LETTERS = {}
    DE_VOICE_TAB, VOICE_BANK = 0x1DFDE8, 'VOICE_F.BNS'
    PAL_VOICE_TAB, PAL_VOICE_FILE = 0x225AB0, 'voice_f.bns'
    DE_XL_CLIPS, DE_XL_NARR = 0x15BA40, 0x16F880
    PAL_MENU_DE = 1288
    MOVIE_SUFFIX = 'F.xmv'
    XL_NOTICES += 0x200
    DE_XL_LIST_SHIFT += 0x200
    COND_ANCHOR = b'ou tous les \x1bG3paysans'
    TREASURE_ANCHOR = b'\x1bG2coffre au tr\xadsor\x1bG7'
    XL_COND_DE = b'\x1bG1%s\x1bG7 a perdu\n\0'
    MOVIE_ANCHOR = b'\0Xtreme Legends\0\0La r\xadvolution'
    MUSIC_SHORT, NAME_FULL, SUBTITLE_TRIMS = {}, {}, []
    # (the Variation box: "Jouer Version Editée" took two lines)
    SHORTER = {b'Jouer Version Edit\xade': b'Version \xaddit\xade'}
    CODE_EXTRA, PORT_HELP = CODE_EXTRA_FR, PORT_HELP_FR
    # (the HUD's: the European French ones, its HUD font's "_" an E acute; "2J APPUYER" / "SUR START" are two
    # strings there, one here, by its data pointer)
    HUD_STRINGS = [
        (b'     FREE MODE', b'    MODE LIBRE'), (b'    MUSOU MODE', b'    MODE MUSOU'),
        (b'   VERSUS MODE', b'   MODE VERSUS'), (b'CHALLENGE MODE', b'     MODE D_FI', True),
        (b'TIME UP', b'FIN DU TEMPS'), (b'FREE MODE', b'MODE LIBRE'), (b'MUSOU MODE', b'MODE MUSOU'),
        (b' 2P WAITING...', b' 2J LOADING...', True), (b'2P Press Start', b' 2J APP. START', True),
    ]
    # (Unit Info's side names: the European French force names' short forms)
    SIDE_DE = {(0, 0): 'Impériaux', (0, 1): 'Alliés', (9, 1): 'Voleurs'}


def open_disc(path):
    img = discs.Ps2Image(path)
    for f in (DE_BASE_ELF, DE_XL_ELF, 'LINKDATA.BNS', VOICE_BANK):
        if f not in img.files:
            raise SystemExit(f'{path}: not the {LANG_NAME} PAL Complete Edition (no {f})')
    return img


def count(b, ws):
    return sum(b.count(w) for w in ws)


def alike(a, b):
    """two lists of lines, the same length, at least 60% the same at the same place"""
    return len(a) == len(b) and a and sum(p == q for p, q in zip(a, b)) >= 0.6 * len(a)


def texts(sec):
    return [e[:K.text_run(e)] for e in K.entries(sec)]


def base_files(V, G):
    """[Xbox file, the disc's English copy, 'whole' | 'script' | 'perm' (+ its piece order per record)] for the Xbox's
    English text files; G the German disc's LINKDATA files"""
    H = lambda d: hashlib.md5(d).hexdigest()
    pairs = {}   # the disc's English copies with a German one: index -> kind
    for i in range(len(G) - GERMAN):
        a, b = G[i], G[i + GERMAN]
        if a != b and K.kind(a) and K.kind(a) == K.kind(b) and count(a, EN_WORDS) and count(b, DE_WORDS):
            pairs[i] = K.kind(a)
    by_hash = {H(G[i]): i for i in pairs}
    out = []
    for x in range(P.NFILES):
        d = V.get(x, False)
        k = K.kind(d)
        if not k or not count(d, EN_WORDS):
            continue
        if H(d) in by_hash:
            out.append([x, by_hash[H(d)], 'strings' if k == 'strings' else 'whole'])
            continue
        hit = None
        for i, kk in pairs.items():
            if kk != k:
                continue
            g = G[i + GERMAN]
            if k == 'script':
                if alike(texts(P.section(d, 1)), texts(P.section(G[i], 1))) and \
                        len(K.entries(P.section(g, 1))) == len(K.entries(P.section(d, 1))):
                    hit = [x, i, 'script']
            elif k == 'dialogue':
                if alike(list(P.lines(d)), list(P.lines(G[i]))) and P.shape(g) == P.shape(d):
                    hit = [x, i, 'whole']
                else:
                    perm = order(d, G[i])
                    if perm and P.shape(g) == P.shape(d):
                        hit = [x, i, 'perm', perm]
            else:
                a, b = K.strtab(d), K.strtab(G[i])
                if a and b and alike(a, b) and len(K.strtab(g) or []) <= len(a):
                    hit = [x, i, 'strings']
            if hit:
                break
        if hit:
            out.append(hit)
        else:
            print(f'  Xbox file {x} ({k}): no German copy, stays English')
    return out


def order(d, j):
    """the Xbox dialogue file d's lines as an order of the disc's file j's, record by record (the same lines in
    another order: the second order of some maps); None if they don't match"""
    xr = [[p[:K.text_run(p)] for p in K.entries(r)] for r in K.entries(d)]
    jr = [[p[:K.text_run(p)] for p in K.entries(r)] for r in K.entries(j)]
    if len(jr) != len(xr):
        return None
    perm, hits, total = [], 0, 0
    for a, b in zip(xr, jr):
        if len(a) != len(b):
            return None
        used, o = set(), []
        for t in a:
            q = next((q for q in range(len(b)) if q not in used and b[q] == t), None)
            hits += q is not None
            o.append(q)
            if q is not None:
                used.add(q)
        rest = [q for q in range(len(b)) if q not in used]
        perm.append([q if q is not None else rest.pop(0) for q in o])
        total += len(a)
    return perm if total and hits >= 0.6 * total else None


def build_base(V, G, files):
    new = {}
    for x, i, mode, *perm in files:
        g = G[i + GERMAN]
        if mode == 'whole':
            new[x] = g
        elif mode == 'strings':   # entry by entry: the German text, the Xbox's own where German has none (its "0"s)
            xs, gs = K.strtab(V.get(x, False)), K.strtab(g)
            new[x] = K.pack_strtab([gs[n] if n < len(gs) and gs[n] and xs[n] != b'0' else xs[n]
                                    for n in range(len(xs))])
        elif mode == 'perm':
            recs = []
            for r, o in zip(K.entries(g), perm[0]):
                ps = K.entries(r)
                recs.append(K.pack_entries([ps[q] for q in o]))
            new[x] = K.pack_entries(recs, 4)
        else:   # the Xbox's script with the German text section
            d = V.get(x, False)
            n, = struct.unpack_from('<I', d, 0)
            offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
            secs = [d[offs[a]:offs[a + 1]] for a in range(n)]
            secs[1] = P.section(g, 1)
            new[x] = K.pack_entries(secs, 4)
    if SUBTITLES in new:
        new[SUBTITLES] = fit_subtitles(new[SUBTITLES])
    return {x: remap_text(d) for x, d in new.items()}


# ------------------------------------------------------------------------------------------- the letters ---
# The Xbox's Latin text routines (0x7EB61 / 0x7EC4C / 0x7ED02 measuring, 0x7F553 drawing) take bytes 0x20-0x7F only
# (cell = byte - 0x20, width = the dword table at VA 0x222C60 by byte), so the PAL accent codes 0xA0 and up are
# skipped, though the font (linkdataUS file 0, 16 cells of 16 x 24 pixels a row, 4-bit) has the letters in cells 96 on
# (cell = PAL byte - 0x40). src/game/lang_german.cpp's letter hooks draw them from those cells (letters.bin their
# widths), so the text keeps its PAL bytes and the font stays the Xbox's: no pack replaces it, and a pack can be
# switched while the game runs (the Options' LANGUAGE row). LETTERS (byte -> spare ASCII code, the font's cells and
# widths copied there) was German's first way; empty now, the code kept for a pack that has no letter hooks.
LETTERS = {}
WIDTH_VA = 0x222C60
FONT_FILE, FONT_PIX = 0, 0x40


def text_spans(d):
    """(start, end) of each text run of a text file of korean.kind's formats"""
    k = K.kind(d)
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    spans = []
    if k == 'strings':
        n = u(0)
        for a in range(n):
            o = u(4 + 4 * a)
            spans.append((o, d.find(b'\0', o)))
    elif k == 'dialogue':
        for a in range(u(0)):
            r = u(4 + 4 * a)
            if r + 4 > len(d):
                continue
            for b in range(u(r)):
                p = r + u(r + 4 + 4 * b)
                spans.append((p, K.text_run(d, p)))
    elif k == 'script':
        s = u(4 + 4)   # section 1
        for a in range(u(s)):
            p = s + u(s + 4 + 4 * a)
            spans.append((p, K.text_run(d, p)))
    return spans


def remap_text(d):
    b = bytearray(d)
    for lo, hi in text_spans(d):
        for o in range(lo, hi):
            if b[o] in LETTERS:
                b[o] = LETTERS[b[o]]
    return bytes(b)


def accent_widths(de_elf, x):
    """the PAL letters' widths (bytes 0xA0-0xB7: the font's cells 96 on), for src/game/lang_german.cpp's letter hooks
    (the US width table stops at 0x7F: a Shift-JIS table follows it)"""
    secs = xbe_sections(x)
    o = next(WIDTH_VA - v + raw for v, vs, raw, rs in secs if v <= WIDTH_VA < v + rs)
    at = de_elf.find(x[o + 4 * 0x20:o + 4 * 0x80])
    assert at > 0, 'the PAL width table not found'
    return [struct.unpack_from('<I', de_elf, at - 4 * 0x20 + 4 * (b - 0x20))[0] for b in range(0xA0, 0xB8)]


def font_and_widths(V, de_elf, x):
    """the Latin font with the letters' pictures in their new cells, and the width table's new entries [(va, width)]"""
    import numpy as np
    f = bytearray(V.get(FONT_FILE, False))
    raw = np.frombuffer(bytes(f[FONT_PIX:FONT_PIX + 0x8000]), np.uint8).reshape(256, 128)
    px = np.empty((256, 256), np.uint8)
    px[:, 0::2], px[:, 1::2] = raw & 15, raw >> 4
    for src, dst in LETTERS.items():
        s, d = src - 0x40, dst - 0x20
        px[d // 16 * 24:d // 16 * 24 + 24, d % 16 * 16:d % 16 * 16 + 16] = \
            px[s // 16 * 24:s // 16 * 24 + 24, s % 16 * 16:s % 16 * 16 + 16]
    f[FONT_PIX:FONT_PIX + 0x8000] = (px[:, 0::2] | (px[:, 1::2] << 4)).astype(np.uint8).tobytes()
    # the letters' widths: the PAL program's table (the Xbox's, entries 0x20-0x7F, found in it) by PAL byte
    secs = xbe_sections(x)
    o = next(WIDTH_VA - v + raw for v, vs, raw, rs in secs if v <= WIDTH_VA < v + rs)
    xbox = x[o + 4 * 0x20:o + 4 * 0x80]
    at = de_elf.find(xbox)
    assert at > 0, 'the PAL width table not found'
    pal = at - 4 * 0x20
    # (its entries 0x80 on are the font's cells 96 on: PAL byte - 0x20)
    widths = [(WIDTH_VA + 4 * dst, struct.unpack_from('<I', de_elf, pal + 4 * (src - 0x20))[0])
              for src, dst in LETTERS.items()]
    return bytes(f), widths


# ----------------------------------------------------------------------------------- the program's strings ---
# The PAL program keeps its string lists as three pointer tables in a row, English, French, German, of one length m
# (the stage names: 24 each). A run of slots naming the Xbox's English strings is (most of) an English table; its m
# is the one where the table m slots on reads French and 2m on German. Tables of 5 or more, the run 3/4 of m or more.
GW = [b' der ', b' die ', b' und ', b'Schlacht', b'sch', b'\xa5', b'\xa3', b'\xa4', b'\xa6', b' von ', b' ist ',
      b'Armee', b' den ', b'ung']
FW = [b' de ', b' la ', b' le ', b' et ', b'\xad', b'\xab', b'\xaa', b' du ', b'Bataille', b'tion', b' les ',
      b'arm\xad']


def xbe_english(x):
    """{English string: [pointer VAs]}: the xbe's data pointers to English strings"""
    secs = xbe_sections(x)

    def fo(va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw
    out = {}
    for v, vs, raw, rs in secs:
        if v < 0x1D0000:
            continue
        for k in range(0, rs - 3, 4):
            p, = struct.unpack_from('<I', x, raw + k)
            if not 0x1D0000 <= p < 0x270000:
                continue
            o = fo(p)
            if o is None or x[o - 1] != 0:
                continue
            s = x[o:x.find(b'\0', o)]
            if len(s) >= 2 and re.search(rb'[A-Za-z]{2}', s) and not any(c >= 0x80 for c in s):
                out.setdefault(s, []).append(v + k)
    return out


def readable(s):
    """text, not data read as a string: letters, printable bytes, the accent codes and colour / button codes only"""
    t = re.sub(rb'..', b'', s)
    return len(re.findall(rb'[A-Za-z]', t)) >= 2 and all(0x20 <= c < 0x7F or 0xA0 <= c <= 0xB7 or c == 0x0A for c in t)


UNPAIRED = {b'Play data found.'}   # the European save messages' list is ordered otherwise there: paired with "Saving."


def codes(s):
    """a line's button / colour codes and printf specifiers, in order"""
    return re.findall(rb'\x1b[MG].|%[-+ #0]*\d*[sdcxXu]', s) if s else []


def program_strings(de, x):
    """[(xbe pointer VA, German string)]; de the German program: the PS2 disc's (an ELF) or the European Xbox
    release's default.xbe"""
    if de[:4] == b'XBEH':
        secs = xbe_sections(de)

        def off(va):
            for v, vs, raw, rs in secs:
                if v <= va < v + rs:
                    return va - v + raw
            return -1
    else:
        d = P.elf_delta(de)
        off = lambda va: va - d

    def at(i):
        if i < 0 or i + 4 > len(de):
            return None
        p = off(struct.unpack_from('<I', de, i)[0])
        if not 0x100 < p < len(de):
            return None
        s = de[p:de.find(b'\0', p)]   # (a string may be the tail of another: the compiler shares them)
        return s if s and len(s) < 400 and all(c >= 0x20 or c in (0x0A, 0x1B) for c in s) else None
    sc = lambda ss, W: sum(sum(s.count(w) for w in W) for s in ss if s)
    xen = xbe_english(x)
    slots = [at(i) for i in range(0, len(de) - 3, 4)]
    isen = [s is not None and s in xen for s in slots]
    de_of, k = {}, 0
    while k < len(slots):
        if not isen[k]:
            k += 1
            continue
        j = k
        while j < len(slots) and isen[j]:
            j += 1
        n, best = j - k, None
        for m in range(n, n + 64):
            f = [slots[k + m + q] if k + m + q < len(slots) else None for q in range(n)]
            g = [slots[k + 2 * m + q] if k + 2 * m + q < len(slots) else None for q in range(n)]
            if None in f or None in g:
                continue
            e = slots[k:k + n]
            # the lines' button / colour codes and format specifiers must match (the help bars have few words)
            same = sum(1 for a, b in zip(e, g) if codes(a) and codes(a) == codes(b))
            diff = sum(1 for a, b in zip(e, g) if codes(a) != codes(b))
            s = sc(g, GW) * 2 + sc(f, FW) - sc(g, FW) - sc(f, GW) + 3 * same - 3 * diff
            # (French more French than German and German more German: the officer names are the same in every
            # language, so a run of them inside the French table reads as English, its stride then off)
            if sc(g, GW) > 0 and sc(g, GW) > sc(g, FW) and sc(f, FW) >= sc(f, GW) and diff == 0 and \
                    (best is None or s > best[0]):
                best = (s, m)
        if best and n >= 5 and n >= 0.75 * best[1]:
            m = best[1]
            for q in range(m):   # the whole table, the run's gaps too
                e, g = slots[k + q], slots[k + GERMAN * m + q]   # (the target language's table)
                # (a "German" line that is one of the Xbox's English ones: a table read out of step)
                if e and g and e != g and readable(g) and g not in xen and codes(e) == codes(g):
                    de_of.setdefault(e, set()).add(g)
        k = j
    out = []
    for e, vas in xen.items():
        if len(de_of.get(e, ())) == 1 and e not in UNPAIRED:   # (a line paired with two German ones: none)
            g = bytes(LETTERS.get(c, c) for c in next(iter(de_of[e])))
            out += [(va, g) for va in vas]
    return sorted(out)


# ------------------------------------------------------------------------------ the European Xbox release ---
# Optional (--xbox-pal <folder>: the European Xbox disc's files, "Dynasty Warriors 3 (Europe) (En,Ja,Fr,De)"): its
# linkdataPAL.bns (file table at default.xbe file offset 0x258CC0, 2261 files) keeps each text file of the US Xbox's
# linkdataUS.bns as English (n, byte for byte the US file), French (n + 1), German (n + 2), in the Xbox's own formats
# and the same accent codes as the PS2 disc. Where it has the German file it is taken whole; it also has what the PS2
# release lacks (the scene cutscenes' subtitles, file 95). The PS2 disc fills the rest (XL's text is PS2 only).
PAL_TAB, PAL_FILES = 0x258CC0, 2261


TABLE_HITS = []   # (English, German) the language-table pass found (code_strings), for a look


def code_strings(pe, x):
    """[(US string VA, German string)] for the US program's English strings its code uses directly (push / mov of the
    string's address: no data pointer for strings.bin to repoint): the European program's rows of four pointers
    (English, French, German, Japanese) give the German. src/game/lang_german.cpp swaps such a string for its German
    copy where the text routines draw or measure it."""
    psecs, xsecs = xbe_sections(pe), xbe_sections(x)

    def fo(secs, va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw

    def at(i):
        o = fo(psecs, struct.unpack_from('<I', pe, i)[0])
        if o is None or not 0x100 < o < len(pe):
            return None
        s = pe[o:pe.find(b'\0', o)]
        return s if s and len(s) < 400 else None
    # the US program's strings (each that starts after a NUL), VA by text
    us = {}
    for v, vs, raw, rs in xsecs:
        if v < 0x1D0000:
            continue
        for m in re.finditer(rb'(?:^|(?<=\0))[^\0]+', x[raw:raw + rs]):   # (bounded to the section)
            s = m.group()
            if len(s) >= 2 and re.search(rb'[A-Za-z]{2}', s) and not any(c >= 0x80 for c in s):
                us.setdefault(s, v + m.start())
        # (a help line right after other data, no NUL before it: the results map's "\x1bM3Ranking \x1bM0Exit")
        sec = x[raw:raw + rs]
        for m in re.finditer(rb'\x1bM[\x1b\x20-\x7e]+(?=\0)', sec):
            p = m.start()
            if p and (chr(sec[p - 1]).isalnum() or sec[p - 1] in b' \x1b'):
                continue
            us.setdefault(m.group(), v + p)
    import functools
    at = functools.lru_cache(maxsize=None)(at)
    sc = lambda t, W: sum(t.count(w) for w in W)

    def german(e, f, g, j):
        if not (f and g and j) or g == e or not readable(g) or codes(e) != codes(g) or codes(e) != codes(f):
            return False
        if not any(c >= 0x81 for c in j) or any(c >= 0x80 for c in e):   # the fourth: Japanese
            return False
        # in step: its French French, its German no other US string and no French letters
        french = sc(f, FW) > 0 or any(0xA7 <= c <= 0xAF for c in f) or b'votre' in f or b'Vous' in f
        return not (f in us or g in us or f == g or any(0xA7 <= c <= 0xAF for c in g) or sc(g, FW) or
                    b"d'" in g or not (french or sc(g, GW)))
    de_of = {}
    for v, vs, raw, rs in psecs:
        if v < 0x1D0000:
            continue
        for k in range(0, rs - 15, 4):
            e = at(raw + k)
            if e is None or e not in us:
                continue
            if german(e, at(raw + k + 4), at(raw + k + 8), at(raw + k + 12)):   # a row of four
                de_of.setdefault(e, set()).add(at(raw + k + 4 * GERMAN))
                continue
            # a table a language: English, French, German, Japanese, each n pointers on (the help lines'
            # "\x1bM4Select \x1bM0Enter \x1bM1Return" ...): the first stride with the four in step
            for s in range(8, 0x800, 4) if b'\x1bM' in e else ():   # (button codes: plain names match by chance)
                if k + 3 * s + 8 > rs:
                    break
                f, g, j = at(raw + k + s), at(raw + k + 2 * s), at(raw + k + 3 * s)
                if not german(e, f, g, j) or not (sc(g, GW) or any(0xA0 <= c <= 0xA6 for c in g) or codes(e)):
                    continue
                # (the table's next or previous entry in step at the same stride: not a chance match)
                if any(at(raw + k + d) and at(raw + k + d) in us and
                       german(at(raw + k + d), at(raw + k + d + s), at(raw + k + d + 2 * s), at(raw + k + d + 3 * s))
                       for d in (4, -4) if 0 <= k + d):
                    t = g if GERMAN == 2 else f
                    de_of.setdefault(e, set()).add(t)
                    TABLE_HITS.append((e, t))
                    break
    for e, g in CODE_EXTRA.items():   # (the US program's own lines, in the European release's German words)
        if e not in us:   # (one right after other data, no NUL before it: "Exit ENDURANCE Mode. OK?")
            o = x.find(e + b'\0')
            va = next((v + o - raw for v, vs, raw, rs in xsecs if raw <= o < raw + rs), None) if o > 0 else None
            if va is None:
                continue
            us[e] = va
        if e not in de_of:
            de_of[e] = {g}
    for va, g in cond_formats(pe, x, xsecs):   # (the Conditions page's lines: the game's sprintf formats, hooked)
        e = b'@cond%X' % va
        us[e], de_of[e] = va, {g}
    out = [(us[e], bytes(LETTERS.get(c, c) for c in SHORTER.get(next(iter(gs)), next(iter(gs)))))
           for e, gs in de_of.items()
           if len(gs) == 1 and e not in UNPAIRED]
    return sorted(out)


# European German lines too long for the US screen's box, shortened (Opening Edit's VARIATION box holds two lines:
# "Editierte Version spielen" lost its third, "spielen")
SHORTER = {b'Editierte Version spielen': b'Editierte Version',
           b'An das letzte Spiel anschlie\xa6en': b'Nacheinander spielen',   # (Play Consecutive)
           b'An das letzte Spiel anschlie~en': b'Nacheinander spielen',   # (strings.bin's, its letters already remapped)
           # (Seven Star Orb: three lines in the Equipment page's item column, over the next item)
           b'Kugel der Sieben Sterne': b'Siebensternkugel'}


def cond_formats(pe, x, xsecs):
    """[(US format VA, German)] for the Conditions page's stock lines ("<name> is defeated" ...: the code pushes the
    format straight to sprintf 0x14F517, which src/game/lang_german.cpp hooks). The European program has them as one
    list a language, nine lines in step, with the colour left open (\\x1bG%%d, filled by a second sprintf); the US ones
    fix it (\\x1bG1 / \\x1bG3), so a US line is matched with its colours opened, and its German gets them back in order"""
    def nine(start):
        o = pe.find(start)
        if o < 0:
            return []
        out = []
        while len(out) < 9:
            e = pe.index(b'\0', o)
            if e > o:
                out.append(pe[o:e])
            o = e + 1
        return out
    en, de = nine(b'or all \x1bG3peasants'), nine(COND_ANCHOR)
    if len(en) != 9 or len(de) != 9:
        print('Conditions formats: the European lists not found, left English')
        return []
    res = []
    for m in re.finditer(rb'(?<=\0)[^\0]*(?:\x1bG[0-9]%s|peasants)[^\0]*\n(?=\0)', x):
        s = m.group()
        colours = re.findall(rb'\x1bG([0-9])%s', s)
        k = re.sub(rb'\x1bG[0-9]%s', b'\x1bG%%d%s', s)
        k = k.replace(b'all Lt. Commanders', b'all \x1bG1Lt. Commanders\x1bG7')   # (the US line has it uncoloured)
        if k not in en:
            continue
        g = de[en.index(k)]
        it = iter(colours)
        g = re.sub(rb'\x1bG%%d%s', lambda _: b'\x1bG' + next(it) + b'%s', g)
        va = next((v + m.start() - raw for v, vs, raw, rs in xsecs if raw <= m.start() < raw + rs), None)
        if va is not None:
            res.append((va, g))
    print(f'Conditions formats: {len(res)} stock lines German')
    return res


# The US program's lines the European one lacks or has apart from any table: its Database sorts have a Change Index the
# European one doesn't (its German "Alphabetisch ordnen" / "Nach Truppen ordnen"; "Index wechseln" written here),
# "Unknown" (the European "Unbekannt"), the continue panel's time "Left" (the European German "Links", as it is)
CODE_EXTRA = {
    b'\x1bM2Sort Alphabetically \x1bM5Change Index \x1bM4Select \x1bM1Return':
        b'\x1bM2Alphabetisch \x1bM5Index \x1bM4Ausw\xa3hlen \x1bM1Beenden',   # (short: one line, as the English)
    b'\x1bM2Sort by Force \x1bM5Change Index \x1bM4Select \x1bM1Return':
        b'\x1bM2Nach Truppen \x1bM5Index \x1bM4Ausw\xa3hlen \x1bM1Beenden',
    b'\x1bM3Ranking \x1bM0Exit': b'\x1bM3Ranglistenplatz \x1bM0Beenden',   # (the results map's: the European words)
    # (the Ranking page's kinds: the European German table, in the same order as its English)
    b'TIME ATTACK': b'Angriffszeit', b'ENDURANCE': b'Kondition', b'CLEAR TIME': b'Spielzeit', b"K.O.'S": b'KOs',
    b'POINTS': b'PUNKTE',
    b'Unknown': b'Unbekannt',
    b'Left': b'Links',
    # (the main menu's and the Dual Mode pause's: the European program's German, worded otherwise in its English)
    b'Two controllers must be connected to play Versus Mode.':
        b'Um den \x1bG3Dual Modus\x1bG7 zu spielen, m\xa5ssen zwei Controller angeschlossen sein.',
    b'Please Press \x1bM9\x1bM: on the \x1bG2Player 2\x1bG7 Controller to continue.':
        b'Zum Fortsetzen bitte \x1bM9\x1bM: auf Controller von \x1bG2Spieler 2\x1bG7 dr\xa5cken.',
    b'Exit ENDURANCE Mode. OK?': b'\x1bG3AUSDAUER Modus\x1bG7 verlassen. Ok?',
    b'Exit TIME ATTACK Mode. OK?': b'\x1bG3ANGRIFFSZEIT Modus\x1bG7 verlassen. Ok?',
    b'Exit VS Mode. OK?': b'\x1bG3DUAL Modus\x1bG7 verlassen. Ok?',
    b'\x1bM9\x1bM:Resume': b'\x1bM9\x1bM:Weiter Spielen',
    b'\x1bM[\x1bM]Exit': b'\x1bM[\x1bM]Beenden',
    b'Now Loading': b'Laden...',
    b'YOUR SCORE': b'PUNKTZAHL', b'BEST SCORE': b'TOPRESULTAT',
}
# French: the European program's French copies of the same lines (its blocks keep them JP, DE, FR, EN); the US-only
# Database sorts short as the German ("Classer par nom" / "Classer par arm\xade" the European's)
CODE_EXTRA_FR = {
    b'\x1bM2Sort Alphabetically \x1bM5Change Index \x1bM4Select \x1bM1Return':
        b'\x1bM2Par nom \x1bM5Index \x1bM4S\xadlectionner \x1bM1Quitter',
    b'\x1bM2Sort by Force \x1bM5Change Index \x1bM4Select \x1bM1Return':
        b'\x1bM2Par arm\xade \x1bM5Index \x1bM4S\xadlectionner \x1bM1Quitter',
    b'\x1bM3Ranking \x1bM0Exit': b'\x1bM3Classement \x1bM0Quitter',
    b'TIME ATTACK': b'CHRONO', b'ENDURANCE': b'ENDURANCE', b'CLEAR TIME': b'TEMPS DE JEU',
    b"K.O.'S": b'Les K.-O.', b'POINTS': b'POINTS',
    b'Unknown': b'Inconnu',
    b'Left': b'Gauche',
    b'Two controllers must be connected to play Versus Mode.':
        b'Deux manettes Xbox doivent \xaetre branch\xades pour jouer en \x1bG3mode Versus\x1bG7.',
    b'Please Press \x1bM9\x1bM: on the \x1bG2Player 2\x1bG7 Controller to continue.':
        b'Veuillez appuyer sur la touche \x1bM9\x1bM: de la deuxi\xacme manette Xbox pour continuer.',
    b'Exit ENDURANCE Mode. OK?': b'Sortir du \x1bG3mode ENDURANCE\x1bG7. OK ?',
    b'Exit TIME ATTACK Mode. OK?': b'Sortir du \x1bG3mode CHALLENGE TEMPS\x1bG7. OK ?',
    b'Exit VS Mode. OK?': b'Sortir du \x1bG3mode VERSUS\x1bG7. OK ?',
    b'\x1bM9\x1bM:Resume': b'\x1bM9\x1bM:Reprendre',
    b'\x1bM[\x1bM]Exit': b'\x1bM[\x1bM]Quitter',
    # (the loading screen draws it from the US word's left edge: CHARGEMENT EN COURS ran past the 4:3 frame)
    b'Now Loading': b'Chargement...',
    b'YOUR SCORE': b'SCORE ACTUEL', b'BEST SCORE': b'MEILLEUR SCORE',
}


def program_tables(pe, x):
    """{US pointer VA: German string} by whole tables: each run of the US program's data pointers to strings is found
    in the European program's English table (most of its strings at the same places), the table's language stride from
    where its Japanese copy lies (3 strides on); each US pointer whose string is the European English one at its place
    takes the German one 2 strides on. (A table's names spelled otherwise in the US program don't break it.)"""
    psecs, xsecs = xbe_sections(pe), xbe_sections(x)

    def fo(secs, va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw

    memo = {}

    def string(d, secs, i):   # (remembered: the table search reads the same slots many times)
        key = (d is pe, i)
        if key not in memo:
            memo[key] = string1(d, secs, i)
        return memo[key]

    def string1(d, secs, i):
        if i < 0 or i + 4 > len(d):
            return None
        o = fo(secs, struct.unpack_from('<I', d, i)[0])
        if o is None or not 0x100 < o < len(d) or d[o - 1] != 0:
            return None
        s = d[o:d.find(b'\0', o)]
        return s if s and len(s) < 400 and all(c >= 0x20 or c in (0x0A, 0x1B) for c in s) else None
    where = {}   # European English string -> its pointer slots (file offsets)
    pslots = []
    for v, vs, raw, rs in psecs:
        if v >= 0x1D0000:
            pslots += range(raw, raw + rs - 3, 4)
    for i in pslots:
        s = string(pe, psecs, i)
        if s and not any(c >= 0x80 for c in s):
            where.setdefault(s, []).append(i)
    us_all = set()   # the US program's strings (pointed to)
    for v, vs, raw, rs in xsecs:
        if v >= 0x1D0000:
            for i in range(raw, raw + rs - 3, 4):
                s = string(x, xsecs, i)
                if s:
                    us_all.add(s)
    out = {}
    for v, vs, raw, rs in xsecs:
        if v < 0x1D0000:
            continue
        k = 0
        while k < rs - 3:
            run = []
            while k < rs - 3:
                s = string(x, xsecs, raw + k)
                if s is None or any(c >= 0x80 for c in s) or not re.search(rb'[A-Za-z]{2}', s):
                    break
                run.append((v + k, s))
                k += 4
            k += 4
            if len(run) < 3:
                continue
            votes = {}
            for n, (_, s) in enumerate(run):
                for q in where.get(s, ())[:40]:
                    votes[q - 4 * n] = votes.get(q - 4 * n, 0) + 1
            if not votes:
                continue
            start, hits = max(votes.items(), key=lambda t: t[1])
            if hits < max(3, len(run) // 2):
                continue
            same = [n for n, (_, s) in enumerate(run) if string(pe, psecs, start + 4 * n) == s]
            # the stride: the Japanese copy 3 strides on (Shift-JIS), the German 2 on not the English
            best = None
            if not same:
                continue
            isjp = lambda t: t is not None and any(c >= 0x81 for c in t)
            probe = same[:3]   # (strides worth counting: Japanese at the first few matched places)
            for m in range(1, 1100):
                if not all(isjp(string(pe, psecs, start + 4 * n + 12 * m)) for n in probe):
                    continue
                jp = sum(1 for n in same if isjp(string(pe, psecs, start + 4 * n + 12 * m)))
                if jp >= 0.8 * len(same) and (best is None or jp > best[1]):
                    best = (m, jp)
                    if jp == len(same):
                        break
            if best is None:
                continue
            m = best[0]
            # the table in step: its German side less French than its French side (else not taken)
            frenchness = lambda off: sum(sum(t.count(w) for w in FW) + sum(1 for c in t if 0xA7 <= c <= 0xAF)
                                         for t in (string(pe, psecs, start + 4 * n + off) or b'' for n in same))
            if frenchness(8 * m) >= max(1, frenchness(4 * m)):
                continue
            # (nor one whose "German" side holds the US program's own strings: out of step)
            # (a German name the same as its English one doesn't count)
            gs = [(run[n][1], string(pe, psecs, start + 4 * n + 8 * m)) for n in same]
            if sum(1 for e, t in gs if t != e and t in us_all) > 0.1 * len(same):
                continue
            for n in same:
                e = run[n][1]
                g = string(pe, psecs, start + 4 * n + 8 * m)
                f = string(pe, psecs, start + 4 * n + 4 * m)
                if g and f and g != e and readable(g) and codes(e) == codes(g) and \
                        not any(0xA7 <= c <= 0xAF for c in g):
                    t = g if GERMAN == 2 else f
                    if t != e and readable(t) and codes(e) == codes(t):
                        out[run[n][0]] = bytes(LETTERS.get(c, c) for c in t)
    return out


def xbox_pal_files(pal):
    x = open(os.path.join(pal, 'default.xbe'), 'rb').read()
    T = [struct.unpack_from('<3I', x, PAL_TAB + 16 * i) for i in range(PAL_FILES)]
    with open(os.path.join(pal, 'media', 'linkdataPAL.bns'), 'rb') as f:
        out = []
        for s, c, z in T:
            f.seek(s * 2048)
            out.append(f.read(z))
    return out


# The scene cutscenes' subtitles (file 95: "start \t end \t x \t y \t text" a line): the US program draws a line with
# room for 128 letters (0x98F5A: 0x7F3F0 with 0x80, five records of 0x80 draw packets for the shadow and the text), and
# colours every letter of it (0x98FA0), so a longer line runs into the next record (its first letters flicker black)
# and stops at 128. The European program had room for its German; one German line (131 letters) is made to fit by
# dropping a word that doesn't change its sense.
SUBTITLES, SUBTITLE_ROOM = 95, 128
SUBTITLE_TRIMS = [(b' endg\xa5ltig zu ', b' zu ')]   # "... den Verr\xa3ter Dong Zhuo (endg\xa5ltig) zu vernichten!"


def fit_subtitles(d):
    ss = K.strtab(d)
    out = []
    for s in ss:
        head, _, text = s.rpartition(b'\t')
        for a, b in SUBTITLE_TRIMS:
            if len(text) > SUBTITLE_ROOM:
                text = text.replace(a, b)
        if len(text) > SUBTITLE_ROOM:
            print(f'  subtitle over {SUBTITLE_ROOM} letters (it will flicker): {text[:60]!r}')
        out.append(head + b'\t' + text if head else text)
    return K.pack_strtab(out)


def base_from_xbox_pal(V, PF):
    """{Xbox file: its German file from the European Xbox release}"""
    H = lambda d: hashlib.md5(d).hexdigest()
    at = {}
    for i, b in enumerate(PF):
        at.setdefault(H(b), []).append(i)
    new = {}
    for x in range(P.NFILES):
        d = V.get(x, False)
        k = K.kind(d)
        if not k or not count(d, EN_WORDS):
            continue
        for h in at.get(H(d), []):
            if h + GERMAN < len(PF) and K.kind(PF[h + GERMAN]) == k and PF[h + GERMAN] != d:
                new[x] = PF[h + GERMAN]
                break
    return new


# Menu pictures: the European archive keeps a language picture (a TIM2, or a bank of pictures whose entry 0, both in
# 1271, is the language's) four times in a row, English, French, German, Japanese, where the US archive has one (its
# English redrawn a little: the same sizes and formats). Found by lining the two archives up (difflib on the files'
# hashes): a US file the European one replaces by four of its size. The German copy's differing parts go in (whole for a
# lone TIM2, else the bank entries where English and German differ); with XTREME, the XL overlay's copy of the file
# gets the same where XL left that entry as the base game has it.
def picture_sets(V, PF):
    """{US file: its German copy} for the language pictures"""
    import difflib
    H = lambda d: hashlib.md5(d).hexdigest()
    US = [V.get(x, False) for x in range(P.NFILES)]
    sm = difflib.SequenceMatcher(None, [H(d) for d in US], [H(d) for d in PF], autojunk=False)
    out = {}
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag != 'replace':
            continue
        for x in range(i1, i2):
            run = [j for j in range(j1, j2) if len(PF[j]) == len(US[x])]
            run = [j for k, j in enumerate(run) if k == 0 or j == run[k - 1] + 1][:4]
            if len(run) == 4 and len(set(run)) == 4 and run[3] - run[0] == 3 and PF[run[0]] != PF[run[2]]:
                out[x] = (PF[run[0]], PF[run[GERMAN]])
    # a bank whose English copy is the US file byte for byte (GET ITEM's, 1267: European 1307 English, 1308 French,
    # 1309 German, 1310 Japanese): the three after it the same size, each its own
    ops = sm.get_opcodes()
    for (tag, i1, i2, j1, j2), nxt in zip(ops, ops[1:]):
        if tag != 'equal' or nxt[0] == 'equal' or nxt[4] - nxt[3] < 3:   # (the European archive's three more)
            continue
        for x, j in ((i2 - 1, j2 - 1),):
            if x in out or j + 3 >= len(PF) or not tim2_pictures(US[x]):
                continue
            four = PF[j:j + 4]
            if all(len(d) == len(US[x]) for d in four) and len({H(d) for d in four}) == 4 and \
                    [n for _, n in tim2_pictures(four[2])] == [n for _, n in tim2_pictures(US[x])]:
                out[x] = (four[0], four[GERMAN])
    return out


def tim2_pictures(d):
    """[(offset, length)] of the whole TIM2 files a bank holds (16-byte file header, then each picture's total size)"""
    out, k = [], d.find(b'TIM2')
    while k >= 0:
        if k + 16 <= len(d) and d[k + 4] == 4:
            n, = struct.unpack_from('<H', d, k + 6)
            at = k + 16
            for _ in range(n):
                if at + 4 > len(d):
                    break
                tot, = struct.unpack_from('<I', d, at)
                at += tot
            if 0 < n < 64 and at <= len(d):
                out.append((k, at - k))
                k = d.find(b'TIM2', at)
                continue
        k = d.find(b'TIM2', k + 4)
    return out


def german_pictures_by_picture(d, stock, de):
    """d (XL's copy of a bank) with the German pictures where XL kept the base game's picture: matched by content"""
    en, g = de
    at = {}
    for o, n in tim2_pictures(stock):
        if en[o:o + n] != g[o:o + n] and g[o:o + 4] == b'TIM2':
            at.setdefault(stock[o:o + n], g[o:o + n])
    b = bytearray(d)
    hit = 0
    for o, n in tim2_pictures(d):
        r = at.get(d[o:o + n])
        if r is not None and len(r) == n:
            b[o:o + n] = r
            hit += 1
    return bytes(b), hit


def german_pictures(d, stock, de):
    """d (the US file, or XL's copy of it) with the German pictures: where the English and German copies differ, and d
    keeps the US file's own entry"""
    en, g = de
    if d[:4] == b'TIM2':
        return g if d == stock else d
    a, s, e, gg = K.entries(d), K.entries(stock), K.entries(en), K.entries(g)
    if not (len(a) == len(s) == len(e) == len(gg)):
        return d
    rep = [gg[k] if e[k] != gg[k] and a[k] == s[k] and len(gg[k]) == len(a[k]) else a[k] for k in range(len(a))]
    if rep == a:
        return d
    # in place: the file's own offsets, each entry as long as before
    b = bytearray(d)
    n, = struct.unpack_from('<I', d, 0)
    offs = struct.unpack_from('<%dI' % n, d, 4)
    for k, o in enumerate(offs):
        b[o:o + len(rep[k])] = rep[k]
    return bytes(b)


# The options labels (1275 #4, 512 x 528 4-bit): the US picture's right column is laid out otherwise than the European
# one (VIBRATION, BOW CONTROL, SETUP as there, the help text in 4 lines from y 122 and the seven rows OPENING EDIT ..
# ENDINGS 64 higher, at y 196 + 40n), and the US game cuts its rows there: the German picture as the European release
# has it showed the Gallery's rows (REPLAY, BACK, MOVIES, ENDINGS) half cut. The German picture's right column is laid
# out again as the US one: the help text's 5 lines packed into the US help's place, each row at its US row's centre.
# (The left column is laid out alike: the US VOCALS row takes the German SPRACHE.)
OPT_BANK, OPT_PIC, OPT_COL = 1275, 4, 292
OPT_LEFT_SCAN, OPT_LEFT = 92, 132   # (the left column: OPTIONEN starts at x 95)
OPT_LIT = 6   # the left column's values lit (yellow, 128 x 312): the same words, narrowed alike


def line_runs(on):
    """[(y0, y1)] the runs of rows with ink; a short run (5 rows or fewer) with the next run within 3 rows below is
    an accent (French É È ...) and joins that line"""
    runs, y, n = [], 0, len(on)
    while y < n:
        if on[y]:
            y0 = y
            while y < n and on[y]:
                y += 1
            runs.append([y0, y])
        y += 1
    out = []
    for i, (a, b) in enumerate(runs):
        if b - a <= 5 and i + 1 < len(runs) and runs[i + 1][0] - b <= 3:
            runs[i + 1][0] = a
        else:
            out.append((a, b))
    return out


# where a value word may end: the US word's end (German: its words were made to fit those), French: anywhere its
# 96-wide sprite holds (x 92), so ACTIVÉE / DÉSACTIVÉE keep their own width (the user, 17 Nov: squeezed into ON / OFF's)
VALUE_ROOM = 92


def value_room(us_end):
    return max(us_end, VALUE_ROOM) if LANG == 'fr' else us_end


def lit_values(new, V):
    """picture OPT_LIT's words as wide as the US ones (the screen draws each over its white copy, picture OPT_PIC)"""
    import numpy as np
    import port_musou_battles as M
    us, d = V.get(OPT_BANK, False), new.get(OPT_BANK)
    if not d or d == us:
        return
    d = bytearray(d)
    p, c = _tim(bytes(d), M.pics(bytes(d))[OPT_LIT])
    u, cu = _tim(us, M.pics(us)[OPT_LIT])
    g, e = _rows(bytes(d), p, 0, p['h']), _rows(us, u, 0, u['h'])

    def words(ix, cl):
        a = cl[:, 3][ix] > 40
        out_w = []
        for y, y1 in line_runs(a.any(1)):
            cols = np.where(a[y:y1].any(0))[0]
            out_w.append((y, y1, cols[0], cols[-1]))
        return out_w
    wu, wd = words(e, cu), words(g, c)
    if len(wu) != len(wd):
        print(f'options lit values: US {len(wu)} / German {len(wd)} words, left as they are')
        return
    clear = int(np.argmin(c[:, 3]))
    out, n = g.copy(), 0
    for (_, _, _, ur), (y0, y1, gl, gr) in zip(wu, wd):
        ur = value_room(ur)
        if gr > ur:
            word = g[y0:y1, gl:gr + 1]
            w = ur - gl + 1
            out[max(0, y0 - 3):y1 + 3, ur + 1:gr + 5] = clear
            out[y0:y1, gl:gr + 1] = clear
            out[y0:y1, gl:gl + w] = word[:, np.arange(w) * word.shape[1] // w]
            n += 1
    _put(d, p, 0, out)
    new[OPT_BANK] = bytes(d)
    print(f'options lit values: {n} narrowed to the US words\' width')


def options_labels(new, V):
    import numpy as np
    us, d = V.get(OPT_BANK, False), new.get(OPT_BANK)
    if not d or d == us:
        return
    pu, pd = tim2_pictures(us), tim2_pictures(d)
    if len(pu) <= OPT_PIC or pu[OPT_PIC] != pd[OPT_PIC]:
        return
    o, n = pd[OPT_PIC]

    def layout(t):
        tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', t, 16)
        return 16 + hdr, img, 16 + hdr + img, ncol, it, w, h

    tu, td = us[o:o + n], bytearray(d[o:o + n])
    io, isz, co, ncol, it, w, h = layout(td)
    if it != 4 or layout(tu)[4:] != (4, w, h):
        return

    def indices(t):
        raw = np.frombuffer(bytes(t[io:io + isz]), np.uint8)
        return np.stack([raw & 15, raw >> 4], -1).reshape(h, w)

    def alpha(t, ix):
        cl = t[co:co + 4 * ncol]
        return np.array([cl[4 * i + 3] for i in range(ncol)])[ix]

    iu, idd = indices(tu), indices(td)

    def rows(ix, t):
        return line_runs((alpha(t, ix) > 40)[:, OPT_COL:].any(1))

    ru, rd = rows(iu, tu), rows(idd, td)
    # US: 3 labels, 4 help lines, 7 rows; German: 3 labels, 5 help lines, 7 rows
    if len(ru) != 14 or len(rd) != 15:
        print(f'options labels: US {len(ru)} / German {len(rd)} rows, left as they are')
        return
    clear = int(np.argmin(alpha(td, np.arange(ncol))))
    # the European picture's first row reads ANFANG EDIITIEREN (its 8th and 9th letters runs both an I, 3 wide): the
    # second I and the gap before it cut out, the word kept on its centre
    g0, g1 = rd[8]
    on = (alpha(td, idd) > 40)[g0:g1, OPT_COL:].any(0)
    runs, x = [], 0
    while x < len(on):
        if on[x]:
            x1 = x
            while x1 < len(on) and on[x1]:
                x1 += 1
            runs.append((x + OPT_COL, x1 + OPT_COL))
            x = x1
        x += 1
    if len(runs) == 15 and all(b - a <= 4 for a, b in runs[7:9]):
        a, b = runs[7][1] + 1, runs[8][1]   # (from the first I's gap's second column through the second I)
        k, lo, hi = b - a, runs[0][0], runs[-1][1]
        band = idd[g0 - 1:g1 + 1].copy()
        word = np.concatenate([band[:, lo:a], band[:, b:hi]], 1)
        idd[g0 - 1:g1 + 1, lo:hi] = clear
        idd[g0 - 1:g1 + 1, lo + k // 2:lo + k // 2 + word.shape[1]] = word
        print('options labels: ANFANG EDIITIEREN put right (one I out)')
    out = idd.copy()
    out[ru[3][0] - 2:, OPT_COL:] = clear
    # (the French help starts a few columns left of OPT_COL; nothing of the left column is beside it)
    hc = OPT_COL - 10 if LANG == 'fr' else OPT_COL
    for y0, y1 in rd[3:8]:
        out[y0:y1, hc:] = clear
    out[ru[3][0] - 2:rd[8][0] - 1, hc:] = clear
    y = ru[3][0] - 2   # the help: the German lines packed from the US help's top
    help_end = ru[6][1] + 1
    if y + sum(y1 - y0 + 1 for y0, y1 in rd[3:8]) - 1 <= help_end:
        for y0, y1 in rd[3:8]:
            out[y:y + (y1 - y0), hc:] = idd[y0:y1, hc:]
            y += y1 - y0 + 1
    else:
        # (the French lines are taller (accents, descenders): past the US help's last line they showed in the first
        # row's rectangle ("on." over OUVERTURE ÉDITÉE): each line goes up as far as its ink keeps a row clear of the
        # line above's ink, drawn over the clear pixels only)
        ink = alpha(td, idd) > 40
        top, placed = y, np.zeros(ink.shape, bool)
        for y0, y1 in rd[3:8]:
            n_ = y1 - y0
            li = ink[y0:y1, hc:]
            grown = li.copy()
            grown[1:] |= li[:-1]
            grown[:-1] |= li[1:]
            yy = max(top, y - n_)
            while yy < y and (grown & placed[yy:yy + n_, hc:]).any():
                yy += 1
            sl = out[yy:yy + n_, hc:]
            sl[li] = idd[y0:y1, hc:][li]
            placed[yy:yy + n_, hc:] |= li
            y = yy + n_ + 1
        print(f'options labels: help lines packed by their ink, end at {y - 1} (US {help_end})')
    for (u0, u1), (g0, g1) in zip(ru[7:], rd[8:]):
        t0 = (u0 + u1) // 2 - (g1 - g0 + 2) // 2
        out[t0:t0 + g1 - g0 + 2, OPT_COL:] = idd[g0 - 1:g1 + 1, OPT_COL:]
    # the left column's values (EINFACH .. KOPFHÖRER, x under OPT_LEFT): one that runs further right than its US word
    # and past OPT_LEFT_FIT reaches into the rectangle of the row beside it (SEHR SCHWIERIG's tail showed at the left of
    # SE-LAUTSTÄRKE): narrowed to end where the US word does (at least OPT_LEFT_FIT)
    def words(ix, t):
        a = alpha(t, ix) > 40
        out_w = []
        for y, y1 in line_runs(a[:, :OPT_LEFT_SCAN].any(1)):
            cols = np.where(a[y:y1, :OPT_LEFT].any(0))[0]
            # (the word: its columns up to a gap of 8 or more: OPTIONEN's beside EINFACH not counted)
            gaps = np.where(np.diff(cols) >= 8)[0]
            end = cols[gaps[0]] if len(gaps) else cols[-1]
            out_w.append((y, y1, cols[0], end))
        return out_w
    wu, wd = words(iu, tu), words(idd, td)
    if len(wu) == len(wd):
        for (_, _, _, ur), (y0, y1, gl, gr) in zip(wu, wd):
            right = value_room(ur)
            if gr > right:
                word = idd[y0:y1, gl:gr + 1]
                w = right - gl + 1
                out[y0:y1, gl:gr + 1] = clear
                out[max(0, y0 - 3):y1 + 3, right + 1:min(gr + 5, OPT_LEFT)] = clear   # (its faint frame too)
                out[y0:y1, gl:gl + w] = word[:, np.arange(w) * word.shape[1] // w]
                print(f'options labels: a left value at y {y0} narrowed to end at x {right}')
    flat = out.reshape(-1, 2)
    td[io:io + isz] = (flat[:, 0] | (flat[:, 1] << 4)).astype(np.uint8).tobytes()
    b = bytearray(d)
    b[o:o + n] = td
    new[OPT_BANK] = bytes(b)
    print('options labels: the German rows at the US places')


# The PC port's QUIT GAME orb (src/game/quit_game.cpp, tools\xl\make_quit.py) loads its own copies of the menu bank's
# orb labels (1258 #27, 160 x 256 + a row) and banners (#24, 368 x 896 + a row) in their place: with German active the
# pack's, the European bank's German pictures (its German 1258) with a BEENDEN row made of their own letters (B and N
# from DATENBANK, E from WEITER, D from DATEN), the banner over MUSOU's left kanji as the port's base one.
PAL_MENU_DE = 1289   # the European archive's German menu bank (its English is 1287)


def quit_pictures(PF, out):
    import numpy as np
    from scipy import ndimage
    import make_quit as Q
    def labels_de(B):
        xb=Q.Pic4(B, Q.tim2s(B)[27])
        rows=[xb.ind[32*r:32*r+32] for r in range(8)]
        L={r: Q.letters(rows[r], np.isin(rows[r],(13,14,15)), rows[r]>=4, 4) for r in (0,6)}
        assert len(L[0])==6 and len(L[6])==9, (len(L[0]),len(L[6]))
        B_,E,N,D=(rows[6],L[6][5]),(rows[0],L[0][1]),(rows[6],L[6][4]),(rows[6],L[6][0])
        pieces=[B_,E,E,N,D,E,N]
        gap=int(round(np.median([L[6][i+1][0]-L[6][i][1] for i in range(8)])))
        row,_=Q.compose(32,160,pieces,gap,7,L[6][0][2],lambda s:s)
        ind=np.concatenate(rows+[row],0)
        return Q.write4(xb.hdr,ind,xb.pal), ind, xb.pal
    def banners_de(B):
        xb=Q.Pic4(B, Q.tim2s(B)[24])
        R=lambda r: xb.ind[112*r:112*r+112]
        glow=np.array([4,6,8,9,10,11,12,13,14])
        layer=lambda s: Q.letters(s, s==15, np.isin(s,glow), 5)
        T=int(np.argmin(xb.pal[:,3]))
        def kanji(s):
            k=s.copy(); k[ndimage.distance_transform_edt(s!=15)<=6]=T; return k
        L={r: layer(R(r)) for r in (0,2,6)}
        top=lambda r:[l for l in L[r] if l[2]<40]; bot=lambda r:[l for l in L[r] if l[2]>=40]
        assert len(L[0])==6 and len(top(6))==5 and len(bot(6))>=4, (len(L[0]),len(top(6)),len(bot(6)))
        E=(R(0),L[0][1]); D=(R(6),top(6)[0]); N=(R(6),top(6)[4]); Bb=(R(6),bot(6)[0])
        pieces=[Bb,E,E,N,D,E,N]
        gap=int(round(np.median([L[0][i+1][0]-L[0][i][1] for i in range(5)])))
        centre=(L[0][0][0]+L[0][-1][1])//2
        row,mask=Q.compose(112,368,pieces,gap,10,L[0][0][2],lambda s:s,centre)
        k2=kanji(R(2)); cols=np.nonzero((k2[:,60:160]!=T).any(0))[0]+60; mid=k2[:,cols.min():cols.max()+1]
        back=np.full((112,368),T,np.uint8); at=centre-mid.shape[1]//2; put=mid!=T
        back[:,at:at+mid.shape[1]][put]=mid[put]
        alpha=xb.pal[:,3].astype(int)
        new=np.where(mask&(alpha[row]>=alpha[back]),row,back).astype(np.uint8)
        ind=np.concatenate([xb.ind,new],0)
        return Q.write4(xb.hdr,ind,xb.pal), ind, xb.pal
    # French: SORTIR (the French menu bank has no Q for QUITTER): S from VERSUS, O from OPTIONS, R T I from CONTINUER
    def labels_fr(B):
        xb = Q.Pic4(B, Q.tim2s(B)[27])
        rows = [xb.ind[32 * r:32 * r + 32] for r in range(8)]
        L = {r: Q.letters(rows[r], np.isin(rows[r], (13, 14, 15)), rows[r] >= 4, 4) for r in (0, 4, 7)}
        assert len(L[0]) == 9 and len(L[4]) == 6 and len(L[7]) == 7, (len(L[0]), len(L[4]), len(L[7]))
        S, O, R_, T, I = (rows[4], L[4][3]), (rows[7], L[7][0]), (rows[0], L[0][8]), (rows[0], L[0][3]), \
            (rows[0], L[0][4])
        gap = int(round(np.median([L[0][i + 1][0] - L[0][i][1] for i in range(8)])))
        row, _ = Q.compose(32, 160, [S, O, R_, T, I, R_], gap, 6, L[0][0][2], lambda s: s)
        return Q.write4(xb.hdr, np.concatenate(rows + [row], 0), xb.pal), None, xb.pal

    def banners_fr(B):
        xb = Q.Pic4(B, Q.tim2s(B)[24])
        R = lambda r: xb.ind[112 * r:112 * r + 112]
        glow = np.array([4, 6, 8, 9, 10, 11, 12, 13, 14])
        layer = lambda s: Q.letters(s, s == 15, np.isin(s, glow), 5)
        T_ = int(np.argmin(xb.pal[:, 3]))

        def kanji(s):
            k = s.copy(); k[ndimage.distance_transform_edt(s != 15) <= 6] = T_; return k
        L = {r: layer(R(r)) for r in (0, 4, 7)}
        bot = lambda r: [l for l in L[r] if l[2] >= 40]
        assert len(L[0]) == 9 and len(L[7]) == 7 and len(bot(4)) == 6, (len(L[0]), len(L[7]), len(bot(4)))
        S, O, R_ = (R(4), bot(4)[3]), (R(7), L[7][0]), (R(0), L[0][8])
        T, I = (R(0), L[0][3]), (R(0), L[0][4])
        gap = int(round(np.median([L[0][i + 1][0] - L[0][i][1] for i in range(8)])))
        centre = (L[0][0][0] + L[0][-1][1]) // 2
        row, mask = Q.compose(112, 368, [S, O, R_, T, I, R_], gap, 10, L[0][0][2], lambda s: s, centre)
        k2 = kanji(R(2)); cols = np.nonzero((k2[:, 60:160] != T_).any(0))[0] + 60; mid = k2[:, cols.min():cols.max() + 1]
        back = np.full((112, 368), T_, np.uint8); at = centre - mid.shape[1] // 2; put = mid != T_
        back[:, at:at + mid.shape[1]][put] = mid[put]
        alpha = xb.pal[:, 3].astype(int)
        new = np.where(mask & (alpha[row] >= alpha[back]), row, back).astype(np.uint8)
        return Q.write4(xb.hdr, np.concatenate([xb.ind, new], 0), xb.pal), None, xb.pal
    B = PF[PAL_MENU_DE]
    lab = (labels_fr if LANG == 'fr' else labels_de)(B)[0]
    ban = (banners_fr if LANG == 'fr' else banners_de)(B)[0]
    for name, d in (('quit_labels.tm2', lab), ('quit_banners.tm2', ban), ('quit_banners_base.tm2', ban)):
        open(os.path.join(out, name), 'wb').write(d)
    print(f'QUIT GAME orb: {"SORTIR" if LANG == "fr" else "BEENDEN"} label and banner')


def xbox_pal_movies(pal, stock, out):
    """base_movie\\<name>.xap: the European Xbox release's German movies (media\\movie\\<name>G.xmv, the same picture
    and audio layout as the English <name>U.xmv, which is the US one byte for byte) as audio patches for the English
    movie (tools\\xmv\\audio_patch.from_xmv, every track: the 5.1 too); src/game/lang_german.cpp lays them over
    <name>u.xmv with German active and Vocals: English"""
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import audio_patch
    src = os.path.join(pal, 'media', 'movie')
    d = os.path.join(out, 'base_movie')
    os.makedirs(d, exist_ok=True)
    made, total = [], 0
    for f in sorted(os.listdir(src)):
        if not f.endswith(MOVIE_SUFFIX):
            continue
        name = f[:-5]
        en_path = os.path.join(stock, 'media', 'movie', name.lower() + 'u.xmv')
        if not os.path.isfile(en_path):
            continue
        patch = audio_patch.from_xmv(open(en_path, 'rb').read(), open(os.path.join(src, f), 'rb').read())
        if patch is None:
            print(f'  movie {name}: the German one is laid out differently, not made')
            continue
        open(os.path.join(d, name.lower() + '.xap'), 'wb').write(patch)
        made.append(name.lower())
        total += len(patch)
    print(f'movies: {len(made)} German audio patches ({total / 2 ** 20:.0f} MB) from the European Xbox release')


def xl_movies(de_path, img, runan, out):
    """movie\\<name>.xap: XL's movies in German. The German disc's MOVIE4 (the US disc's English folder) holds them dubbed,
    as long as the English ones (MOVIE2 keeps the Japanese): its sound laid over the overlay's English <name>U.XMV
    (port_korean.movie_job, tools\\xmv\\audio_patch.from_pss), played in its place with German active and Vocals:
    English (src/game/lang_german.cpp GermanMovie). s00u.xmv is XL's M00_00."""
    mv, dst = os.path.join(runan, 'movie'), os.path.join(out, 'movie')
    if not os.path.isdir(mv):
        return
    os.makedirs(dst, exist_ok=True)
    todo = []
    for f in sorted(os.listdir(mv)):
        if not f.upper().endswith('U.XMV'):
            continue
        name = f[:-5]
        src = 'MOVIE4\\' + ('M00_00' if name.lower() == 's00' else name.upper()) + '.PSS'
        if src in img.files:
            todo.append((de_path, src, os.path.join(mv, f), os.path.join(dst, name.lower() + '.xap')))
    for _, n in procpool.each(P.movie_job, todo, P.MOVIE_MB, 4):
        print('XL movie', n, 'German audio', flush=True)
    print(f'XL movies: {len(todo)} with the German audio')


# The battle HUD's item pick-up words (LIFE ARROW ATTACK / DEFENSE MUSOU ALL / WEAPON ITEM Recov. / Get Up x2 + FULL /
# the numbers): the HUD atlas (linkdataUS 1) cuts them by a table of 28 {s16 x, y, width} (16 high) at VA 0x2229D0. The
# German atlas has its words elsewhere (LEBEN PFEIL ANGRIFF ...): the European program keeps the German table right after
# its English copy of the US one; xbe.bin writes it over the US table.
PICKUP_WORDS_VA, PICKUP_WORDS = 0x2229D0, 28


def pickup_words(pal, x):
    """[(va, dword)] for xbe.bin: the European program's German pick-up word table over the US one"""
    pe = open(os.path.join(pal, 'default.xbe'), 'rb').read()
    n = 6 * PICKUP_WORDS
    o = next((raw + PICKUP_WORDS_VA - v for v, vs, raw, rs in xbe_sections(x) if v <= PICKUP_WORDS_VA < v + rs), -1)
    en = x[o:o + n]
    i = pe.find(en)
    if o < 0 or i < 0:
        print('pick-up words: the European table not found, left English')
        return []
    de = pe[i + n:i + 2 * n]
    if de == en or struct.unpack_from('<3h', de, 0)[:2] != (800, 64):
        print('pick-up words: no German table after the English one, left English')
        return []
    print('pick-up words: the German atlas places')
    return [(PICKUP_WORDS_VA + k, struct.unpack_from('<I', de, k)[0]) for k in range(0, n, 4)]


# The music player (Options' sound test, src/game/xl_music.cpp): the US program's 38 entries of three pointers at
# MUSIC_US (where it plays, title, second title line) and its "Playing" at MUSIC_PLAYING. The European program keeps a
# table per language behind MUSIC_PAL_LANGS (EN, FR, DE, JP; 38 entries of four pointers: where, three title lines)
# and its "Playing" row of four at MUSIC_PAL_PLAYING. The titles are in the title font as the European game has them
# (its own letters for the umlauts); the places get the menu font's LETTERS. Tracks 23 and 24 keep their second line
# (XL's mixes are text edits of it in the overlay) and their title padded as the US one is.
MUSIC_US, MUSIC_N, MUSIC_PLAYING = 0x23D750, 38, 0x23D9B0
MUSIC_PAL_LANGS, MUSIC_PAL_PLAYING = 0x29FE00, 0x29FE10
# (places too long for the player's line, which wraps them over the title: shorter, by entry)
MUSIC_SHORT = {12: b'He Fei-Schloss - Wei', 13: b'He Fei-Schloss - Wu', 26: b'Ende der Aufzeichnung',
               34: b'Tod des Kommandanten'}


def music_names(pe, x):
    psecs, xsecs = xbe_sections(pe), xbe_sections(x)

    def fo(secs, va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw

    def cs(b, secs, va):
        o = fo(secs, va) if va else None
        return b[o:b.index(b'\0', o)] if o is not None else None
    p32 = lambda b, secs, va: struct.unpack_from('<I', b, fo(secs, va))[0]
    en_t, de_t = p32(pe, psecs, MUSIC_PAL_LANGS), p32(pe, psecs, MUSIC_PAL_LANGS + 4 * GERMAN)
    first = cs(pe, psecs, p32(pe, psecs, en_t))
    if first != cs(x, xsecs, p32(x, xsecs, MUSIC_US)) or cs(pe, psecs, p32(pe, psecs, MUSIC_PAL_PLAYING)) != b'Playing':
        print('music names: the European tables not as expected, left English')
        return {}
    out = {}
    for i in range(MUSIC_N):
        g = [cs(pe, psecs, p32(pe, psecs, de_t + 16 * i + 4 * k)) for k in range(4)]
        u = [cs(x, xsecs, p32(x, xsecs, MUSIC_US + 12 * i + 4 * k)) for k in range(3)]
        g[0] = MUSIC_SHORT.get(i, g[0])
        if g[0]:
            out[MUSIC_US + 12 * i] = bytes(LETTERS.get(c, c) for c in g[0])
        if g[1]:
            t = g[1]
            if u[2] and not g[2] or i in (23, 24):
                t = t.ljust(len(u[1] or b''))
            out[MUSIC_US + 12 * i + 4] = t
        if i not in (23, 24) and (g[2] or u[2]):
            out[MUSIC_US + 12 * i + 8] = g[2] or b''
    out[MUSIC_PLAYING] = bytes(LETTERS.get(c, c) for c in cs(pe, psecs, p32(pe, psecs, MUSIC_PAL_PLAYING + 4 * GERMAN)))
    print(f'music names: {MUSIC_N} entries and "Playing" from the European German table')
    return out


def main(de_path, out, stock=arch.XBOX, runan=arch.RUNAN, with_voices=True, pal=None, with_movies=True):
    img = open_disc(de_path)
    gb = P.Bns(img, 'LINKDATA.BNS', P.ps2_table(img.read(DE_BASE_ELF), DE_BASE_TAB))
    G = [gb.get(i) for i in range(len(gb.T))]
    has_xl = os.path.isfile(os.path.join(runan, 'xbe.ovl'))
    V = View(stock, runan) if has_xl else P.StockView(stock)
    os.makedirs(out, exist_ok=True)
    # the base game's text: the European Xbox release's files when it's there (its archive keeps English and German
    # two files apart, as the PS2 disc does: the same matching), else the PS2 disc's
    PF = xbox_pal_files(pal) if pal else None
    files = base_files(V, PF or G)
    new = build_base(V, PF or G, files)
    print(f'base text from the {"European Xbox release" if pal else "German PS2 disc"}')
    pics = {}
    if pal:
        if with_movies:
            xbox_pal_movies(pal, stock, out)
        pics = picture_sets(V, PF)
        for x, de in pics.items():
            new[x] = german_pictures(V.get(x, False), V.get(x, False), de)
        print(f'menu pictures: {len(pics)} files with German pictures ({sorted(pics)})')
        options_labels(new, V)
        lit_values(new, V)
        lang_labels(new)
        if OPT_BANK in pics:   # (XL's copies take the pictures as laid out again)
            pics[OPT_BANK] = (pics[OPT_BANK][0], new[OPT_BANK])
        quit_pictures(PF, out)   # (the QUIT GAME orb from the language's menu bank: BEENDEN / SORTIR)
    database_pictures(img, V, new, out)
    getitem_pictures(img, new, out)
    db_prompt(new)
    getitem_words(new, pics)
    xbe =open(os.path.join(stock, 'default.xbe'), 'rb').read()
    widths = []
    if LETTERS:   # (the font only with letters moved to spare cells)
        new[FONT_FILE], widths = font_and_widths(V, img.read(DE_BASE_ELF), xbe)
    words = (pickup_words(pal, xbe) if pal else []) + hud_words(xbe)
    with open(os.path.join(out, 'xbe.bin'), 'wb') as f:   # "DEXB", u32 n, n x {u32 va, u32 value}
        f.write(b'DEXB' + struct.pack('<I', len(widths) + len(words)) +
                b''.join(struct.pack('<2I', *w) for w in widths + words))
    with open(os.path.join(out, 'letters.bin'), 'wb') as f:   # "DELW", 24 x u32: PAL bytes 0xA0-0xB7's widths
        f.write(b'DELW' + struct.pack('<24I', *accent_widths(img.read(DE_BASE_ELF), xbe)))
    print(f'letters: {len(LETTERS)} in cells {", ".join(chr(c) for c in LETTERS.values())}, widths {[w for _, w in widths]}')
    strs = dict(program_strings(img.read(DE_BASE_ELF), xbe))
    if pal:   # the European Xbox program's first (its menus' help lines, save messages ...), the PS2 one's for the rest
        strs.update(program_strings(open(os.path.join(pal, 'default.xbe'), 'rb').read(), xbe))
        for va, g in program_tables(open(os.path.join(pal, 'default.xbe'), 'rb').read(), xbe).items():
            strs.setdefault(va, g)   # (whole tables: the pointers the string pairing left)
        strs.update(music_names(open(os.path.join(pal, 'default.xbe'), 'rb').read(), xbe))
    for va, g in HUD_POINTERS:   # (HUD lines longer than their place)
        strs[va] = g
    strs.update(same_strings(xbe, strs))
    names, _ = xl_program_names(xbe, open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read(), img.read(DE_XL_ELF),
                                shift=DE_XL_LIST_SHIFT)
    for va, (en, g) in names.items():   # (XL's items and 5th weapons)
        strs.setdefault(va, bytes(LETTERS.get(c, c) for c in g))
    print(f'program strings: {len(names)} XL names German (items, effects, 5th weapons)')
    german_names(xbe, strs, stock, out)
    for va, g in strs.items():   # (the European program's German "Piraten" runs on into the French "Pirates": no NUL)
        if g == b'PiratenPirates':
            strs[va] = b'Piraten'
        strs[va] = SHORTER.get(strs[va], strs[va])
    strs = sorted(strs.items())
    with open(os.path.join(out, 'strings.bin'), 'wb') as f:   # as the Korean pack's: "KRST", n, {va, length, bytes}
        f.write(b'KRST' + struct.pack('<I', len(strs)) + b''.join(struct.pack('<II', va, len(s)) + s for va, s in strs))
    print(f'program strings: {len(strs)} pointers ({len(set(s for _, s in strs))} strings)')
    if pal:   # the strings the code uses directly: texts.bin, as strings.bin ({US string va, length, bytes})
        cs = code_strings(open(os.path.join(pal, 'default.xbe'), 'rb').read(), xbe)
        with open(os.path.join(out, 'texts.bin'), 'wb') as f:
            f.write(b'KRST' + struct.pack('<I', len(cs)) +
                    b''.join(struct.pack('<II', va, len(s)) + s for va, s in cs))
        print(f'program texts: {len(cs)} strings the code draws directly')
    runs, rows = P.place(V, new, BASE_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as f:
        f.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    modes = {m: sum(1 for f in files if f[2] == m) for m in ('whole', 'strings', 'script', 'perm')}
    print(f'base text: {len(new)} files in German ({modes}; '
          f'{sum(1 for r in rows if r[1] * 2048 >= BASE_APPEND)} appended)')
    notices(img.read(DE_XL_ELF), out)
    xl_lists(img.read(DE_XL_ELF), out)
    movie_titles(img)
    xl_formats(img.read(DE_XL_ELF), out)
    if with_voices:
        if pal:
            xbox_pal_voices(pal, out)
        else:
            voices(img, de_path, out)
        if has_xl:
            xl_voices(img, out, runan)
    if with_movies and has_xl:
        xl_movies(de_path, img, runan, out)
    if has_xl:
        g2 = P.Bns(img, 'LINKDAT2.BNS', P.ps2_table(img.read(DE_XL_ELF), DE_XL_TAB))
        G2 = [g2.get(i) for i in range(len(g2.T))]
        xl_text(V, arch.xl(), G2, PF or G, files, os.path.join(out, 'xl'), runan, pics, new)
        xl_endings(G2, out)
    json.dump({'language': LANG_NAME, 'slot': 'English', 'disc': 'SLES-50641 / ' + DE_XL_ELF.replace('_', '-').replace('.', ''),
               'text': True},
              open(os.path.join(out, 'pack.json'), 'w'), indent=1)
    print(f'pack written to {out}')


# ------------------------------------------------------------------------------------------------- voices ---
# The base game's event / dialogue clips: the Xbox's English clip table (VA 0x205FF0, 4626 clips, voice_us.bns) is the
# US disc's English one (SLUS_202.77 0x1D39C0, VOICE.BNS) one entry on: Xbox clip c = US entry c + 1 (lengths 0.998).
# The German program keeps English, French and German tables of 4422 {u32 sector, u32 size} in a row; the German one
# (SLES_506.41 0x1E8818, VOICE_G.BNS) is the US English one entry for entry (lengths 0.83 at the same entry, 0.5 one
# off). PS-ADPCM, 22050 Hz as the Xbox's: re-encoded to the Xbox's ADPCM WAVs (port_korean.enc_job).
#   voice.dat  the clips, served at VOICE_BASE inside voice_us.bns (src/game/lang_german.cpp)
#   voice.bin  "KRVO", u32 n, {u32 clip, u32 sector, u32 size}, u32 0 (no narration yet)
DE_VOICE_TAB, DE_VOICE_N = 0x1E8818, 4422
XBOX_CLIPS = 4626
VOICE_BASE = 0x40000000


# With the European Xbox release: its program keeps four clip tables of 4626 {u32 sector, u32 size, 0, 0} in a row,
# Japanese, English (the US one byte for byte), French, German (default.xbe file offset 0x237BD0, sounds\voice_g.bns),
# entry for entry the Xbox's clips (lengths 0.96 at the same entry; 99.7% within 2% of the PS2 disc's German), already
# the Xbox's ADPCM WAVs: copied as they are.
PAL_VOICE_TAB = 0x237BD0


# XL's voices: the overlay's clips come from the US XL disc (VOICEU.BNS: clip table SLUS_206.17 0x156ED0, narration
# 0x17EB00); tools\xl\port_japanese.py names each one's source in the overlay's voice_jp_src.json (clips: Xbox clip ->
# ['v', XL clip] or ['n', XL narration]; paras: paragraph -> ['n', i]). The German XL disc's tables have the US
# numbering: clips SLES_514.43 0x15B840 (8-byte {sector, size}; lengths 0.84 at the same entry), narration 0x16F680 (its
# first 205 the European release's German narration to 0.05 s), both in its VOICEU.BNS. Clips 4626 on (XL's own) are
# keyed by their number; stock clips the XL install repointed and XL's narration only apply with XTREME: keyed with
# XTREME_CLIP / XTREME_PARA (src/game/lang_german.cpp).
DE_XL_CLIPS, DE_XL_NARR = 0x15B840, 0x16F680
DE_XL_NARR_GAP = 205   # from here the German narration is one entry on (lengths 0.80 at +1, under 0.13 elsewhere)
XTREME_CLIP, XTREME_PARA = 0x80000000, 0xC0000000


# The Database's pictures: the European Xbox release left them English; the German XL disc's Database bank (LINKDAT2
# 2035, XL's, the Xbox's 1277 with XL's fourth category) has them German. The Xbox bank's #0 (the DATENBANK heading,
# the same size and header) takes the German one; db_labels.tm2 (src/game/xl_database.cpp loads the pack's with
# German active) is the German #3 (OFFIZIERE / WAFFEN / GEGENSTAENDE / AUSRUESTUNG LEIBWACHE). #2 (its index letters,
# KEINE DATEN and a PS2 button) stays the Xbox's.
DB_BANK, DE_DB_BANK = 1277, 2035


# The HUD's own strings (its letter fonts, files 1 / 2 the European ones: Oe Ae ss Ue in place of signs, "^" Ue), which
# the code draws by address: the European German written over the US string in place where it fits the US string's
# room (its NULs after), as dwords in xbe.bin
HUD_STRINGS = [
    (b'     FREE MODE', b'    FREI MODUS'), (b'    MUSOU MODE', b'   MUSOU MODUS'),
    (b'   VERSUS MODE', b'    DUAL MODUS'), (b'CHALLENGE MODE', b'     PRO MODUS', True), (b'TIME UP', b'ZEIT UM'),
    (b'FREE MODE', b'FREI MODUS'), (b'MUSOU MODE', b'MUSOU MODUS'),
    # (right after float data, True: no NUL before them; a German line longer than the US room goes by its data
    # pointer in strings.bin: "2.S START DR^CKEN", pointer 0x222C88)
    (b' 2P WAITING...', b' 2.S WARTEN...', True), (b'2P Press Start', b'2.S START DR^CKEN', True),
]


# The battle's name pictures: the US program draws every name on the name plates, the labels over the units and the
# target panel from media\name_us.tm2 (one 1024 x 640 4-bit TIM2, 128 x 24 cells, 8 a row; two names a cell, each
# in 2 bits: CLUT 0 shows bits 0-1, CLUT 1 bits 2-3; name n in cell n / 2, its low bits when n is even), by the
# officer name number of the table at 0x237568. The European release draws its names as text and has no such
# picture, so the German one is drawn here: the names whose German differs (the troops: Fussoldat, Leibwaechter,
# Vizekommandant ...), in Arial at the size that matches the US pictures' letters, squeezed to the cell when wider.
# Served for d:\media\name_us.tm2 with German active (src/game/xl_mode.cpp).
NAMES_VA, NAME_CELL = 0x237568, (128, 24)
PAL_LETTERS = dict(zip(range(0xA0, 0xB8), 'ÄÖÜäöüßÇÉçàâèéêëîïôûùœ°®'))   # (the PAL bytes the font's cells 96 on hold)
# (the European strings cut at 18 letters by their field; a picture has the room for the whole name, squeezed)
NAME_FULL = {'Anführer des Überf': 'Anführer des Überfalls', 'Anführer der Torwa': 'Anführer der Torwache'}


# Unit Info's side headers (the US program's pictures of short side names, name_us.tm2 from line 384: cells 94.25 wide,
# 10 a row, CLUT 0 / 1 as the names; capture 2026-11-16 225532): the European release prints its full force names
# there, so the German short ones are drawn in the US pictures' spaced letters. Han after the European "Kaiserliche
# Truppen"; Wei, Wu, Shu, Nanman and the lords' names as they are
SIDE_Y, SIDE_STEP, SIDE_H = 384, 94.25, 24
SIDE_DE = {(0, 0): 'Kaiserliche', (0, 1): 'Alliierte', (2, 1): 'Turbane', (9, 0): 'Banditen', (9, 1): 'Abtrünnige',
           (10, 0): 'Piraten'}
SIDE_REF = (2, 1, 'Turbans')   # the US picture the letters' size and spacing are matched to


def side_names(ind, draw, ink, size):
    import numpy as np
    from PIL import Image

    def cell(i):
        x0 = int(round((i % 10) * SIDE_STEP))
        return x0, SIDE_Y + (i // 10) * SIDE_H

    def bits(i, l):
        x0, y0 = cell(i)
        a = ind[y0:y0 + SIDE_H, x0:x0 + 94]
        return (a >> 2) & 3 if l else a & 3

    def spaced(text, sz, track):   # the letters one by one, `track` apart
        parts = [draw(c, sz) for c in text]
        out, x = np.zeros((SIDE_H * 2, 600), np.float32), 0
        for c, a in zip(text, parts):
            b = ink(a)
            if c == ' ' or b is None:
                x += sz // 3
                continue
            g = a[:, b[0]:b[1]][:SIDE_H * 2]
            out[:g.shape[0], x:x + g.shape[1]] = np.maximum(out[:g.shape[0], x:x + g.shape[1]], g)
            x += g.shape[1] + track
        return out
    ri, rl, rt = SIDE_REF
    us = ink(bits(ri, rl) * 85)
    best = None   # the size and spacing whose "Turbans" matches the US picture's ink
    for sz in range(8, 18):
        for tr in range(0, 6):
            b = ink(spaced(rt, sz, tr))
            err = abs((b[1] - b[0]) - (us[1] - us[0])) * 1 + abs((b[3] - b[2]) - (us[3] - us[2])) * 4
            if best is None or err < best[0]:
                best = (err, sz, tr)
    _, sz, tr = best
    cap = ink(spaced('T', sz, tr))[2]
    done = []
    for (i, l), text in SIDE_DE.items():
        room = 94 - 2 * us[0] if us[0] < 20 else 92
        for t in range(tr, -1, -1):   # a long one closer spaced first, then squeezed
            a = spaced(text, sz, t)
            b = ink(a)
            if b[1] - b[0] <= room:
                break
        a = a[:, b[0]:b[1]]
        tw = b[1] - b[0]
        if tw > room:   # wider than the cell: squeezed
            a = np.array(Image.fromarray(a.astype(np.uint8)).resize((room, a.shape[0]), Image.LANCZOS)).astype(
                np.float32)
            tw = room
        c = np.zeros((SIDE_H, 94), np.float32)
        dy = us[2] - cap
        ys, yd = (0, dy) if dy >= 0 else (-dy, 0)
        hh = min(SIDE_H - yd, a.shape[0] - ys)
        x0 = us[0] if us[0] + tw <= 94 else 0
        c[yd:yd + hh, x0:x0 + tw] = a[ys:ys + hh, :tw]
        lv = np.clip(np.rint(c / 255 * 3), 0, 3).astype(np.uint8)
        cx, cy = cell(i)
        if cx:   # (the US letters can start a column before the rounded cell: "Rogues" left a line)
            edge = ind[cy:cy + SIDE_H, cx - 1:cx]
            edge[:] = edge & 0x3 if l else edge & 0xC
        blk = ind[cy:cy + SIDE_H, cx:cx + 94]
        blk[:] = (blk & 0x3) | (lv << 2) if l else (blk & 0xC) | lv
        done.append(text)
    return done


def german_names(x, strs, stock, out):
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
    src = os.path.join(stock, 'media', 'name_us.tm2')
    if not os.path.isfile(src):
        print('name pictures: no media\\name_us.tm2, left English')
        return
    d = bytearray(open(src, 'rb').read())
    o = 0x10
    tot, clut, img, hdr, ncol, fmt, nmip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o)
    if (w, h, it) != (1024, 640, 4):
        print('name pictures: not as expected, left English')
        return
    p0 = o + hdr
    pix = np.frombuffer(bytes(d[p0:p0 + img]), np.uint8)
    ind = np.stack([pix & 15, pix >> 4], 1).reshape(h, w).copy()
    secs = xbe_sections(x)

    def fo(va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw
    inv = {c: k for k, c in LETTERS.items()}
    cw, ch = NAME_CELL
    cells = (w // cw) * (h // ch) * 2

    def english(n):
        p, = struct.unpack_from('<I', x, fo(NAMES_VA + 4 * n))
        q = fo(p)
        return x[q:x.find(b'\0', q)].decode('latin-1') if q else ''

    def layer(n):   # the cell's 2-bit picture of name n
        cx, cy = (n // 2) % (w // cw) * cw, (n // 2) // (w // cw) * ch
        a = ind[cy:cy + ch, cx:cx + cw]
        return (a >> 2) & 3 if n & 1 else a & 3
    font_path = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'arial.ttf')

    def draw(text, size):
        f = ImageFont.truetype(font_path, size)
        im = Image.new('L', (cw * 3, ch), 0)
        ImageDraw.Draw(im).text((0, 0), text, fill=255, font=f)
        return np.array(im)

    def ink(a):
        cols = np.where(a.max(0) > 0)[0]
        rows = np.where(a.max(1) > 0)[0]
        return (cols[0], cols[-1] + 1, rows[0], rows[-1] + 1) if len(cols) else None
    # the size (and placement) that matches: the US pictures of a few names against Arial
    best = None
    for size in range(12, 22):
        err = 0
        for n in (0xE0, 0xE6, 0xDA, 0xF2):   # Peasant, Corporal, Gate Captain, Trooper
            us, de = ink(layer(n)), ink(draw(english(n), size))
            err += abs((us[1] - us[0]) - (de[1] - de[0])) + abs((us[3] - us[2]) - (de[3] - de[2]))
        if best is None or err < best[0]:
            best = (err, size)
    size = best[1]
    ref = ink(layer(0xE0))   # where the US letters sit in their cell (left edge, top of the capitals)
    names = []
    for n in range(min(cells, 0x200)):
        q = fo(NAMES_VA + 4 * n)
        if q is None:
            break
        g = strs.get(NAMES_VA + 4 * n)
        if not g:
            continue
        de = ''.join(PAL_LETTERS.get(inv.get(c, c), chr(inv.get(c, c))) for c in g)
        de = NAME_FULL.get(de, de)
        if de == english(n):
            continue
        a = draw(de, size).astype(np.float32)
        b = ink(a)
        if b is None:
            continue
        a = a[:, b[0]:b[1]]
        tw = b[1] - b[0]
        if ref[0] + tw > cw - 1:   # wider than the cell: squeezed
            nw = cw - 1 - ref[0]
            a = np.array(Image.fromarray(a.astype(np.uint8)).resize((nw, ch), Image.LANCZOS)).astype(np.float32)
            tw = nw
        dy = ref[2] - ink(draw('P', size))[2]   # (the capitals' top where the US one has it)
        cell = np.zeros((ch, cw), np.float32)
        ys, yd = (0, dy) if dy >= 0 else (-dy, 0)
        hh = ch - max(ys, yd)
        cell[yd:yd + hh, ref[0]:ref[0] + tw] = a[ys:ys + hh, :tw]
        lv = np.clip(np.rint(cell / 255 * 3), 0, 3).astype(np.uint8)   # 4 levels (alpha 0, 40, 80, 128)
        cx, cy = (n // 2) % (w // cw) * cw, (n // 2) // (w // cw) * ch
        blk = ind[cy:cy + ch, cx:cx + cw]
        blk[:] = (blk & 0x3) | (lv << 2) if n & 1 else (blk & 0xC) | lv
        names.append(de)
    sides = side_names(ind, draw, ink, size)
    packed = (ind[:, 0::2] | (ind[:, 1::2] << 4)).astype(np.uint8).tobytes()
    d[p0:p0 + img] = packed
    open(os.path.join(out, 'name_us.tm2'), 'wb').write(bytes(d))
    print(f'name pictures: side names {", ".join(sides)}')
    prev = np.zeros((h * 2, w), np.uint8)
    prev[:h] = (ind & 3) * 85
    prev[h:] = (ind >> 2) * 85
    Image.fromarray(prev).save(os.path.join(out, '..', 'name_de_preview.png'))
    print(f'name pictures: {len(names)} German at Arial {size}: {", ".join(names)}')


def same_strings(x, strs):
    """{pointer va: German} for the US program's other data pointers at a string strs already has German for (a
    second table of the same names: the troops' ranks at 0x2381E0, Private ... for the name plate, beside 0x2378DC's)"""
    secs = xbe_sections(x)

    def fo(va):
        for v, vs, raw, rs in secs:
            if v <= va < v + rs:
                return va - v + raw
    target = {}   # string va -> German
    for va, g in strs.items():
        o = fo(va)
        if o is not None:
            t, = struct.unpack_from('<I', x, o)
            if fo(t) is not None:
                target.setdefault(t, set()).add(g)
    target = {t: next(iter(gs)) for t, gs in target.items() if len(gs) == 1}
    out = {}
    for v, vs, raw, rs in secs:
        if v < 0x1D0000:
            continue
        for k in range(0, rs - 3, 4):
            t, = struct.unpack_from('<I', x, raw + k)
            if t in target and v + k not in strs:
                out[v + k] = target[t]
    print(f'program strings: {len(out)} more pointers at strings with German (second tables)')
    return out


# XL's names setup copies into the program with XL's tables (items and their effects, the 5th weapons ...):
# each such pointer's partner in the German XL program (SLES_514.43), DE_XL_LIST_SHIFT on
def xl_program_names(x, u, e, shift=0x4980, low=0x5A0000):   # (shift: DE_XL_LIST_SHIFT)
    """{xbe pointer va: German} for the pointers setup copied with XL's tables into the program (sections from low on):
    each points at an XL string; the same pointer in the US XL program (SLUS_206.17) has its partner in the German XL
    program shift bytes on, at the German string"""
    du, de = P.elf_delta(u), P.elf_delta(e)
    secs = xbe_sections(x)
    fo = lambda va: next((va - v + raw for v, vs, raw, rs in secs if v <= va < v + rs), None)
    # the US XL program's pointers, by the VA they hold
    ptrs = collections.defaultdict(list)
    for k in range(0, len(u) - 3, 4):
        t, = struct.unpack_from('<I', u, k)
        if du <= t < du + len(u):
            ptrs[t].append(k)
    out, bad = {}, 0
    for v, vs, raw, rs in secs:
        if v < low:
            continue
        for k in range(0, rs - 3, 4):
            t, = struct.unpack_from('<I', x, raw + k)
            o = fo(t)
            if o is None:
                continue
            s = x[o:x.find(b'\0', o)]
            if not (2 <= len(s) < 200) or not re.search(rb'[A-Za-z]{2}', s) or any(c >= 0x80 for c in s):
                continue
            gs = set()
            for m in re.finditer(b'\0' + re.escape(s) + b'\0', u):
                for pk in ptrs.get(m.start() + 1 + du, ()):
                    go = pk + du + shift - de   # the German program's pointer, as a file offset
                    if not 0 <= go < len(e) - 4:
                        continue
                    gp, = struct.unpack_from('<I', e, go)
                    if not de <= gp < de + len(e):
                        continue
                    g = e[gp - de:e.find(b'\0', gp - de)]
                    if g and all(0x20 <= c < 0x80 or 0xA0 <= c <= 0xB7 or c in (0x1B, 0x0A) for c in g):
                        gs.add(g)
            if len(gs) == 1:
                g = next(iter(gs))
                if g != s:
                    out[v + k] = (s, g)
            elif len(gs) > 1:
                bad += 1
    return out, bad


HUD_POINTERS = []   # (pointer va, German) for strings.bin: hud_words' lines with no room in place


def hud_words(x):
    """DEXB dword writes: HUD_STRINGS over the US program's strings"""
    secs = xbe_sections(x)
    new, dwords, done = bytearray(x), {}, []   # (one changed copy: strings that share a dword keep each other)
    for e, g, *force in HUD_STRINGS:
        for m in re.finditer(re.escape(e) + b'\0', x):
            o = m.start()
            if not force and o and x[o - 1] != 0 and (chr(x[o - 1]).isalnum() or x[o - 1] == 0x20):
                continue
            room = len(e)
            while o + room < len(x) and x[o + room] == 0:
                room += 1
            va = next((v + o - raw for v, vs, raw, rs in secs if raw <= o < raw + rs), None)
            if va is None:
                continue
            if len(g) + 1 > room:   # (no room: its data pointers at a German copy, strings.bin)
                ptrs = [va_ for va_ in (next((v + p.start() - raw for v, vs, raw, rs in secs
                                              if raw <= p.start() < raw + rs), None)
                                        for p in re.finditer(re.escape(struct.pack('<I', va)), x)) if va_]
                HUD_POINTERS.extend((p, g) for p in ptrs)
                if ptrs:
                    done.append(g.strip())
                else:
                    print('  HUD string with no room and no pointer:', e)
                continue
            new[o:o + room] = g + bytes(room - len(g))
            for a in range(va & ~3, (va + room + 3) & ~3, 4):
                dwords[a] = o + (a - va)
            done.append(g.strip())
    print(f'HUD strings: {len(done)} German ({", ".join(s.decode() for s in done)})')
    return [(a, struct.unpack_from('<I', new, fo_)[0]) for a, fo_ in sorted(dwords.items())]


GETITEM_BANK, GETITEM_TITLE, DE_RESULTS_BANK = 1267, 2, 1478


def getitem_pictures(img, new, out):
    """GET ITEM's: the German bank (European 1309, picture_sets) has its title picture #2 the other way up, OBJEKT
    NEHMEN over WAFFE NEHMEN (the US code draws GET WEAPON from v 0, GET ITEM from v 64): its halves swapped. XL's
    BODYGUARD WEAPON / ITEM title (src/game/xl_bg_drops.cpp) the German XL disc's (LINKDAT2 1478 #6, WAFFE LEIBWACHE /
    GEGENSTAND LEIBWACHE): getitem_bg_title.tm2"""
    import make_getitem_bg as MG
    if GETITEM_BANK in new and LANG == 'de':
        d = bytearray(new[GETITEM_BANK])
        k, _ = tim2_pictures(bytes(d))[GETITEM_TITLE]
        total, clut, size, hdr = struct.unpack_from('<IIIH', d, k + 16)
        w, h = struct.unpack_from('<HH', d, k + 16 + 0x14)
        p, row = k + 16 + hdr, size // h
        top, bottom = bytes(d[p:p + row * h // 2]), bytes(d[p + row * h // 2:p + row * h])
        d[p:p + row * h] = bottom + top
        new[GETITEM_BANK] = bytes(d)
        print('GET ITEM: the German pictures, WAFFE NEHMEN over OBJEKT NEHMEN')
    g2 = P.Bns(img, 'LINKDAT2.BNS', P.ps2_table(img.read(DE_XL_ELF), DE_XL_TAB))
    t = MG.entries(g2.get(DE_RESULTS_BANK))[6]
    tot, = struct.unpack_from('<I', t, 16)
    if t[:4] == b'TIM2' and struct.unpack_from('<HH', t, 16 + 0x14) == (320, 128):
        open(os.path.join(out, 'getitem_bg_title.tm2'), 'wb').write(t[:16 + tot])
        print('GET ITEM: the German XL disc\'s WAFFE / GEGENSTAND LEIBWACHE title')
    # the bodyguard page's and results' labels (UNIT, GROWTH TYPE, GROWTH POINTS ...: tools\xl\make_bodyguards.py)
    import make_bodyguards as MB
    try:
        p = os.path.join(out, 'bg_labels.tm2')
        MB.main(p, None, g2)
        # (the German 2040 has WECHSLE AUSRUESTUNG at row 0x30 and UNIFORM at 0x48, the US one the other way: the US
        # places, UNIFORM 96 wide at 0x30, CHANGE EQUIPMENT 128 wide at 0x48)
        d = bytearray(open(p, 'rb').read())
        at, w = 16 + 48, MB.W
        a, b = d[at + 0x30 * w:at + 0x48 * w], d[at + 0x48 * w:at + 0x60 * w]
        d[at + 0x30 * w:at + 0x60 * w] = b + a
        open(p, 'wb').write(bytes(d))
        print('bodyguard labels: EINHEIT, WACHSTUMSTYP, UNIFORM, WECHSLE AUSRUESTUNG, MITGLIEDER, WACHSTUMSPUNKTE')
    except AssertionError as e:
        print('bodyguard labels: the German XL disc\'s not as expected, left English', e)
    # XL's Options pictures (tools\xl\make_options.py: the list's bars, Character Reset, Create Bodyguard Unit, the
    # name editor, the Movie Gallery's previews) from the German XL disc
    import make_options as MOP
    try:
        MOP.main(out, None, g2)
        print('XL Options: the German XL disc\'s pictures')
    except AssertionError as e:
        print('XL Options: the German XL disc\'s not as expected, left English', e)
    # the stage select's difficulty row (tools\xl\make_difficulty.py: DIFFICULTY and the flags)
    import make_difficulty as MD
    try:
        MD.main(os.path.join(out, 'difficulty.tm2'), None, g2)
        print('stage select: the German XL disc\'s difficulty label')
    except AssertionError as e:
        print('difficulty label: the German XL disc\'s not as expected, left English', e)


def database_pictures(img, V, new, out):
    import make_database as M
    g2 = P.Bns(img, 'LINKDAT2.BNS', P.ps2_table(img.read(DE_XL_ELF), DE_XL_TAB))
    de = M.tim2s(g2.get(DE_DB_BANK))
    d = bytearray(new.get(DB_BANK, V.get(DB_BANK, False)))
    xb = M.tim2s(bytes(d))
    o, pic = xb[0]
    if len(pic) == len(de[0][1]) and pic[16:64] == de[0][1][16:64]:
        d[o:o + len(pic)] = de[0][1]
        new[DB_BANK] = bytes(d)
    open(os.path.join(out, 'db_labels.tm2'), 'wb').write(de[3][1])
    print('Database: the DATENBANK heading and the German category labels')


def xl_voices(img, out, runan):
    src_p = os.path.join(runan, 'voice_jp_src.json')
    if not os.path.isfile(src_p):
        print('XL voices: no voice_jp_src.json in the overlay (tools\\xl\\port_japanese.py makes it): not made')
        return
    src = json.load(open(src_p))
    e = img.read(DE_XL_ELF)
    def ent(kind, i):
        if kind == 'n' and i >= DE_XL_NARR_GAP:   # (the German table has an empty entry at 205: XL's paragraphs one on)
            i += 1
        return struct.unpack_from('<2I', e, (DE_XL_CLIPS if kind == 'v' else DE_XL_NARR) + 8 * i)
    want = {}
    for c, (kind, i) in src['clips'].items():
        c = int(c)
        want[c if c >= XBOX_CLIPS else c | XTREME_CLIP] = ent(kind, i)
    for p, (kind, i) in src['paras'].items():
        want[int(p) | XTREME_PARA] = ent(kind, i)
    # the port's own paragraphs 205-212 (tools\xl\port_musou_battles.py EXTRA: XL paragraph x is XL narration 205 + x;
    # Hu Lao Gate's coalition side's last page is 209), which voice_jp_src.json leaves out
    import port_musou_battles as M
    for k, (xp, _) in enumerate(M.EXTRA):
        want.setdefault((M.EXTRA0 + k) | XTREME_PARA, ent('n', 205 + xp))
    want = {k: v for k, v in want.items() if v[1]}
    f, base = img.open_range('VOICEU.BNS')
    srcs = sorted(set(want.values()))
    enc = dict(zip(srcs, procpool.run(P.enc_job, [(f.name, base + s * 2048, z) for s, z in srcs], P.VOICE_MB)))
    # appended to the pack's voice.dat / voice.bin (a rebuild drops XL's earlier ones)
    vb = open(os.path.join(out, 'voice.bin'), 'rb').read()
    n, = struct.unpack_from('<I', vb, 4)
    rows = {r[0]: r for r in (struct.unpack_from('<3I', vb, 8 + 12 * k) for k in range(n))
            if r[0] < XBOX_CLIPS}
    dat = os.path.join(out, 'voice.dat')
    size = os.path.getsize(dat)
    blob, at = bytearray(), {}
    for k in sorted(want):
        d = enc[want[k]]
        if len(d) <= 48:
            continue
        if d not in at:
            at[d] = ((VOICE_BASE + size + len(blob)) // 2048, len(d))
            blob += d + bytes(-len(d) % 2048)
        rows[k] = (k, *at[d])
    with open(dat, 'ab') as fo:
        fo.write(blob)
    rows = [rows[k] for k in sorted(rows)]
    with open(os.path.join(out, 'voice.bin'), 'wb') as fo:
        fo.write(b'KRVO' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<3I', *r) for r in rows) +
                 struct.pack('<I', 0))
    kinds = lambda lo, hi: sum(1 for k in want if lo <= k < hi)
    print(f'XL voices: {kinds(XBOX_CLIPS, XTREME_CLIP)} XL clips, {kinds(XTREME_CLIP, XTREME_PARA)} repointed, '
          f'{kinds(XTREME_PARA, 1 << 32)} narration paragraphs in German ({len(blob) / 2 ** 20:.0f} MB)')


def xbox_pal_voices(pal, out):
    x = open(os.path.join(pal, 'default.xbe'), 'rb').read()
    T = [struct.unpack_from('<2I', x, PAL_VOICE_TAB + 16 * i) for i in range(XBOX_CLIPS)]
    blob, rows, at = bytearray(), [], {}
    with open(os.path.join(pal, 'media', 'sounds', PAL_VOICE_FILE), 'rb') as f:
        for c, (s, z) in enumerate(T):
            if not z:
                continue
            if (s, z) not in at:
                f.seek(s * 2048)
                d = f.read(z)
                assert d[:4] == b'RIFF', (c, s, z)
                at[(s, z)] = ((VOICE_BASE + len(blob)) // 2048, z)
                blob += d + bytes(-len(d) % 2048)
            rows.append((c, *at[(s, z)]))
    open(os.path.join(out, 'voice.dat'), 'wb').write(blob)
    with open(os.path.join(out, 'voice.bin'), 'wb') as fo:
        fo.write(b'KRVO' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<3I', *r) for r in rows) +
                 struct.pack('<I', 0))
    print(f'voices: {len(rows)} clips in German from the European Xbox release ({len(blob) / 2 ** 20:.0f} MB)')


def voices(img, path, out):
    e = img.read(DE_BASE_ELF)
    T = [struct.unpack_from('<II', e, DE_VOICE_TAB + 8 * i) for i in range(DE_VOICE_N)]
    f, base = img.open_range(VOICE_BANK)
    want = {c: T[c + 1] for c in range(min(XBOX_CLIPS, DE_VOICE_N - 1)) if T[c + 1][1]}
    srcs = sorted(set(want.values()))
    enc = dict(zip(srcs, procpool.run(P.enc_job, [(f.name, base + s * 2048, z) for s, z in srcs], P.VOICE_MB)))
    blob, rows, at = bytearray(), [], {}
    for c in sorted(want):
        d = enc[want[c]]
        if d not in at:
            at[d] = ((VOICE_BASE + len(blob)) // 2048, len(d))
            blob += d + bytes(-len(d) % 2048)
        rows.append((c, *at[d]))
    open(os.path.join(out, 'voice.dat'), 'wb').write(blob)
    with open(os.path.join(out, 'voice.bin'), 'wb') as fo:
        fo.write(b'KRVO' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<3I', *r) for r in rows) +
                 struct.pack('<I', 0))
    print(f'voices: {len(rows)} clips in German ({len(blob) / 2 ** 20:.0f} MB)')


XL_NOTICES, XL_NOTICES_N = 0x178C60, 33   # SLES_514.43 file offset: XL's battle notices (SLUS 0x288EE0's, German)


# XL's names the port draws itself (src/game/xl_bg_page.cpp, xl_bg_drops.cpp, xl_equip_bg.cpp, xl_options.cpp: the
# bodyguard pages' bodies, ranks, classes, types, orders, colours, growths, weapons, items and effects): XL's tables
# (SLUS_206.17 VAs, the files' keys) are 0x4980 later in the German XL program. lists.txt: a line an entry, its US
# entry VA in hex, a space, the German name (with the pack's letters)
XL_LISTS = [(0x2533F0, 4), (0x2533A0, 4), (0x2533B0, 4), (0x253370, 5), (0x253390, 4), (0x253400, 5), (0x2533C0, 9),
            (0x253330, 15), (0x253020, 10), (0x253050, 10),
            (0x2528D0, 23)]   # (XL's short stage names: the Ranking and save lists, src/game/xl_musou.cpp)
DE_XL_LIST_SHIFT = 0x4980


def xl_lists(de, out):
    d = P.elf_delta(de)
    lines = []
    for va, n in XL_LISTS:
        for q in range(n):
            p = struct.unpack_from('<I', de, va + DE_XL_LIST_SHIFT - d + 4 * q)[0] - d
            g = bytes(LETTERS.get(c, c) for c in de[p:de.find(b'\0', p)])
            assert g and all(0x20 <= c < 0x80 or 0xA0 <= c <= 0xB7 for c in g), (hex(va), q, g)
            lines.append(b'%X ' % (va + 4 * q) + g)
    open(os.path.join(out, 'lists.txt'), 'wb').write(b'\n'.join(lines) + b'\n')
    print(f'XL names: {len(lines)} bodyguard names and labels')


# The XL Conditions page the port writes itself (src/game/xl_conditions.cpp) in XL's words: XL's victory / defeat lines
# (US SLUS_206.17 from "<name> is defeated", German SLES_514.43 from "<name> ist geschlagen", the same list with two
# more German lines), paired by their shape (an "or" line or not, the colour codes); formats.bin. The fixed "or <Dong
# Zhuo> escapes" lines too.
XL_COND_EN, XL_COND_DE = b'\x1bG1%s\x1bG7 is defeated\n\0', b'\x1bG1%s\x1bG7 ist geschlagen\n\0'
XL_COND_NAMES = [b'Dong Zhuo', b'Liu Bei']


# The help lines the port writes itself (src/game/xl_options.cpp, xl_bg_page.cpp; dw3::GermanFormat by the English
# line): those the European release has are found by code_strings (TABLE_HITS); these four it has not, written in its
# words (Ausw`hlen, Eingabe, Beenden, Spielen, ^ndern; L{schen / Ende for the name editor's Delete / End)
PORT_HELP = {
    b'\x1bM6Select \x1bM0Enter \x1bM1Delete \x1bM9\x1bM:End': b'\x1bM6Ausw\xa3hlen \x1bM0Eingabe \x1bM1L\xa4schen \x1bM9\x1bM:Ende',
    b'\x1bM4Select \x1bM0Enter \x1bM9\x1bM:End': b'\x1bM4Ausw\xa3hlen \x1bM0Eingabe \x1bM9\x1bM:Ende',
    b'\x1bM5Change \x1bM1Return': b'\x1bM5\xa0ndern \x1bM1Beenden',
    b'\x1bM5Select \x1bM7\x1bM8Xtreme/Original \x1bM0Play \x1bM1Return':
        b'\x1bM5Ausw\xa3hlen \x1bM7\x1bM8Xtreme/Original \x1bM0Spielen \x1bM1Beenden',
    # XL's forces 21-24 (src/game/xl_forces.cpp): the German XL disc's names, with the base table's apostrophes
    b"Diao Chan's Forces": b"Diao Chan's Truppen",
    b"Lu Bu's Forces": b"Lu Bu's Truppen",
    b'Nanman Forces': b'Nanman-Truppen',
    b'Empty': b'Leer',   # (Create Bodyguard Unit: no item)
    b'Special Stage': b'Spezialstufe',   # (the music player's XL track, src/game/xl_music.cpp)
    # the notice when XTREME is picked with none of XL's seven unlocked (src/game/xl_mode.cpp kSevenNotice), worded as
    # the German XL disc words its "Original Scenarios" one
    b'In order to play the Xtreme Scenarios, one of the Other characters must be unlocked. Please select ORIGINAL '
    b'from the Main Menu.':
        b'Um die Xtreme-Szenen zu spielen, muss einer der anderen Charaktere freigeschaltet sein. '
        b'Bitte w\xa3hle ORIGINAL im Hauptmen\xa5.',
    # the Options' messages (src/game/xl_options.cpp Message): the German XL disc's (LINKOVL.BNS 0x2AE30 ..)
    b"Reset this officer's abilities back to their default settings?": b'Neue F\xa3higkeiten Befehlshaber?',
    b'Officer Data has been changed. Do you wish to save?': b'Daten Befehlshaber ge\xa3ndert. Speichern?',
    b'Without saving, this Officer Data will not be updated the next time you play.':
        b'Ohne Speichern wird dieser Befehlshaber im n\xa3chsten Spiel nicht aktualisiert.',
    b'Is this Bodyguard Unit name OK?': b'Name der Leibwacheneinheit OK?',
    b'Are these names OK?': b'Namen OK?',
    b'Continue and save the current Bodyguard Data?': b'Speichert aktuelle Leibwachen-Daten. Weiter?',
    b'Without saving, you will be unable\nto use this Bodyguard Data the next time you play.':
        b'Ohne Speichern ist es unm\xa4glich, diese Leibwachedaten im n\xa3chsten Spiel zu benutzen.',
    b'This Bodyguard Data is currently in use and cannot be changed.':
        b'Diese Leibwache-Daten sind in Gebrauch und k\xa4nnen nicht ge\xa3ndert werden.',
    b'Clears the current Bodyguard Data and makes a new file. Do you wish to continue?':
        b'L\xa4scht aktuelle Leibwache-Daten und erstellt neue Datei. Weiter?',
    # the Challenge pause / end screen's rows (src/game/xl_challenge.cpp, the number font: the European game's HUD
    # letters, > for the A umlaut): the German XL disc's (LINKOVL.BNS 0x53110 ..)
    b'CONTINUE': b'WEITER', b'RETRY': b'ERNEUT VERSUCHEN', b'CHANGE PLAYER': b'FIGUR >NDERN',
    b'END CHALLENGE': b'HERAUSFORDERUNG BEENDEN', b'NEXT CHALLENGE': b'N>CHSTE HERAUSFORDERUNG', b'RANK': b'PLATZ',
    # the Options' Ranking pages for XL's challenges (src/game/xl_rank_pages.cpp): the German XL disc's titles and value
    # labels (LINKDAT2 2037 pictures 9 and 5)
    b'SPEED DEMON': b'ZEITTEUFEL', b'BALANCING ACT': b'GESCHICKLICHKEITSAKT', b'COMBO MANIA': b'ANGRIFFSKOMBINATION',
    b'IRONMAN': b'EISERNER MANN', b'BEST TIME': b'BESTZEIT', b"K.O.'S": b"KO's", b'COMBO PTS.': b'ANGRIFF PKTE.',
    b'SCORE': b'PUNKTE',
}
# French: the French XL disc's (LINKOVL.BNS the same places; the XL program's "Les Forces de ..."; 2037 pictures 9 / 5)
# and the European French help words (S\xadlectionner, Entrer, Effacer, Terminer, Changer, Quitter, Jouer)
PORT_HELP_FR = {
    b'\x1bM6Select \x1bM0Enter \x1bM1Delete \x1bM9\x1bM:End':
        b'\x1bM6S\xadlectionner \x1bM0Entrer \x1bM1Effacer \x1bM9\x1bM:Terminer',
    b'\x1bM4Select \x1bM0Enter \x1bM9\x1bM:End': b'\x1bM4S\xadlectionner \x1bM0Entrer \x1bM9\x1bM:Terminer',
    b'\x1bM5Change \x1bM1Return': b'\x1bM5Changer \x1bM1Quitter',
    b'\x1bM5Select \x1bM7\x1bM8Xtreme/Original \x1bM0Play \x1bM1Return':
        b'\x1bM5S\xadlectionner \x1bM7\x1bM8Xtreme/Original \x1bM0Jouer \x1bM1Quitter',
    b"Diao Chan's Forces": b'Les Forces de Diao Chan', b"Lu Bu's Forces": b'Les Forces de Lu Bu',
    b'Nanman Forces': b'Les Forces du Nanman',
    b'Empty': b'Vide',
    b'Special Stage': b'Phase sp\xadciale',
    b'In order to play the Xtreme Scenarios, one of the Other characters must be unlocked. Please select ORIGINAL '
    b'from the Main Menu.':
        b'Pour jouer un sc\xadnario Xtreme, il faut d\xadbloquer un des autres personnages. '
        b'S\xadlectionnez ORIGINAL \xaa partir du menu principal.',
    b"Reset this officer's abilities back to their default settings?":
        b'Ramener les capacit\xads de cet officier \xaa leurs valeurs par d\xadfaut?',
    b'Officer Data has been changed. Do you wish to save?': b'Les donn\xades officier ont \xadt\xad modifi\xades. Sauvegarder?',
    b'Without saving, this Officer Data will not be updated the next time you play.':
        b'Si vous ne sauvegardez pas, les donn\xades de cet officier ne seront pas modifi\xades.',
    b'Is this Bodyguard Unit name OK?': b'Le nom de cette unit\xad de gardes du corps est-il correct?',
    b'Are these names OK?': b'Ce nom est-il correct?',
    b'Continue and save the current Bodyguard Data?': b'Sauvegarde les donn\xades de garde du corps actuelles.\nContinuer?',
    b'Without saving, you will be unable\nto use this Bodyguard Data the next time you play.':
        b'Si vous ne sauvegardez pas, vous ne pourrez pas\nutiliser ces donn\xades de garde du corps lors de vos '
        b'prochaines parties.',
    b'This Bodyguard Data is currently in use and cannot be changed.':
        b"Ces donn\xades de garde du corps sont en cours d'utilisation. Il est impossible de les changer.",
    b'Clears the current Bodyguard Data and makes a new file. Do you wish to continue?':
        b'Efface les donn\xades de garde du corps actuelles et cr\xade un nouveau fichier. Continuer?',
    b'CONTINUE': b'CONTINUER', b'RETRY': b'REESSAYER', b'CHANGE PLAYER': b'CHANGER DE PERSONNAGE',
    b'END CHALLENGE': b'FIN DU DEFI', b'NEXT CHALLENGE': b'DEFI SUIVANT', b'RANK': b'RANG',
    b'SPEED DEMON': b'A TOUTE VITESSE', b'BALANCING ACT': b"UNE QUESTION D'\xa8QUILIBRE",
    b'COMBO MANIA': b'COMBINAISONS, COMBINAISONS', b'IRONMAN': b"L'HOMME DE FER", b'BEST TIME': b'BEST TIME',
    b"K.O.'S": b"K.-O.'S", b'COMBO PTS.': b'PTS DE COMBINAISON', b'SCORE': b'SCORE',
}


# XL's Movie Gallery titles (src/game/xl_options.cpp kXtreme: XL opt 0x5CF8F0's, "NN  title"): the German XL disc keeps
# its 28 in LINKOVL.BNS (its options module) without the numbers, from "Xtreme Legends"; formats.bin lines with them
MOVIE_TITLES_EN = [b'Xtreme Legends', b'The Revolution Begins', b'End of the Journey', b'Lu Bu Heads to Battle',
                   b'Uninvited Guests', b'Cao Cao Must Die', b'Old Friends', b'War and Humanity', b'The Great Clash',
                   b'Desperate Retreat', b'Battle of Justice', b'The Final Battle', b'Moonlit Retreat', b'A New Enemy',
                   b'Enter Sun Ce', b'A Battle Among Men', b'The Way Home', b'Intent & Ambition',
                   b'Escape to Freedom', b'A Hunch', b'The Final Trial', b'A Cure for Boredom',
                   b'Lu Bu Bids Farewell', b'The Happy Couple', b'A Challenge', b'Impatience', b'Call to Arms',
                   b'Legends of Heroes']
MOVIE_TITLES = []


def movie_titles(img):
    b = img.read('LINKOVL.BNS')
    o = b.find(MOVIE_ANCHOR)
    if o < 0:
        print('XL movie titles: not found on the German XL disc, left English')
        return
    de, o = [], o + 1
    while len(de) < len(MOVIE_TITLES_EN):
        e = b.index(b'\0', o)
        if e > o:
            de.append(b[o:e])
        o = e + 1
    for n, (en, g) in enumerate(zip(MOVIE_TITLES_EN, de), 1):
        MOVIE_TITLES.append((b'%2d  %s' % (n, en), b'%2d  %s' % (n, g)))
    print(f'XL movie titles: {len(de)} from the German XL disc ({de[1].decode("latin-1")} ...)')


def xl_formats(de, out):
    import difflib
    us = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    a, b = us.find(XL_COND_EN), de.find(XL_COND_DE)
    if a < 0 or b < 0:
        print('XL conditions: the lists not found, left English')
        return

    def block(d, o):
        out = []
        for m in re.finditer(rb'[^\0]+', d[o:o + 0x500]):
            if not m.group().endswith(b'\n') and b'%s' not in m.group():
                break
            out.append(m.group())
        return out
    E, G = block(us, a), block(de, b)
    shape = lambda s: (s.startswith((b'or ', b'oder ', b'ou ')), tuple(codes(s)), s.count(b'\n'))
    pairs = {}
    sm = difflib.SequenceMatcher(None, [shape(s) for s in E], [shape(s) for s in G], autojunk=False)
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == 'equal':
            for e, g in zip(E[i1:i2], G[j1:j2]):
                pairs.setdefault(e, g)
    for e, g in list(pairs.items()):
        if e.startswith(b'or ') and e.endswith(b' escapes\n') and e.count(b'%s') == 1:
            for n in XL_COND_NAMES:
                pairs.setdefault(e.replace(b'%s', n), g.replace(b'%s', n))
    import vocals_help   # (the LANGUAGE and VOCALS rows' lines)
    for e, g in list(TABLE_HITS) + list(PORT_HELP.items()) + MOVIE_TITLES + vocals_help.rows(LANG):   # (the port's own lines by them)
        pairs.setdefault(e, g)
    rows = [(e, bytes(LETTERS.get(c, c) for c in g)) for e, g in pairs.items()]
    with open(os.path.join(out, 'formats.bin'), 'wb') as f:
        f.write(b'KRFM' + struct.pack('<I', len(rows)) +
                b''.join(struct.pack('<I', len(e)) + e + struct.pack('<I', len(g)) + g for e, g in rows))
    print(f'XL conditions: {len(rows)} lines German')


def notices(e, out):
    """notices.bin (tools\\xl\\make_notices.py's layout, src/game/xl_notices.cpp reads the pack's with German active):
    XL's 33 battle notices and Novice's treasure chest line, German"""
    lines = [P.cstr(e, struct.unpack_from('<I', e, XL_NOTICES + 4 * k)[0]) for k in range(XL_NOTICES_N)]
    assert b'%s' in lines[0] and b'Xiahou Yuan' in lines[32], lines[0]
    i = e.find(TREASURE_ANCHOR)
    assert i > 0
    lines.append(e[e.rfind(b'\0', 0, i) + 1:e.index(b'\0', i)])
    lines = [bytes(LETTERS.get(c, c) for c in t) for t in lines]
    head = b'XLNT' + struct.pack('<I', len(lines))
    at = len(head) + 4 * len(lines)
    offs, body = [], b''
    for t in lines:
        offs.append(at + len(body))
        body += t + b'\0'
    open(os.path.join(out, 'notices.bin'), 'wb').write(head + struct.pack('<%dI' % len(lines), *offs) + body)
    print(f'XL battle notices: {len(lines)} lines')


# ------------------------------------------------------------------------------------------------ XL's text ---
# The XL overlay serves XL's files from the US XL disc (LINKDAT2) in the English places (and XL's event files in the
# Japanese places too: those stay). The German disc's LINKDAT2 has the US one's numbering, German in place of English:
# a file the overlay serves as the US disc's file u gets the German disc's u. String files the port edited (the
# intro bank with XL's paragraphs, the officers' lines XL changed) go line by line, by the lines both discs pair
# (the US / German XL files of one number, the German disc's base English / German copies); lines with no German
# stay English. Written as the Korean pack's XL text (port_japanese_text.write_kr): xl\text.ovl, text_xbe.ovl, and
# text.txt keyed to the overlay it was made for.
XL_APPEND = 0x70000000


XL_SUBS = 2021   # XL's movie subtitles (LINKDAT2)


def entry_split(e):
    """a section-1 entry's (text, data): the text (its lines, each to a newline; a NUL after it), padded to an even
    length, then data"""
    t = re.match(rb'[\n\x1b\x20-\xff]*', e).group()
    n = len(t)
    if n < len(e) and e[n] == 0:
        n += 1
    return t, e[n + n % 2:]


def entry_join(t, tail):
    b = t if t.endswith(b'\n') else t + b'\0'
    return b + bytes(len(b) % 2) + tail


def quote_key(t):
    return re.sub(rb'\.+', b'.', t).strip()


def script_quotes(d, quotes):
    """an event script with its section 1 (the officers' quotes) German where quotes has the line: (script, count)"""
    n, = struct.unpack_from('<I', d, 0)
    offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
    secs = [d[offs[a]:offs[a + 1]] for a in range(n)]
    es = K.entries(secs[1])
    align = next((a for a in (4, 2, 1) if K.pack_entries(es, a) == secs[1]), None)
    if align is None:
        return d, 0
    out, hit = [], 0
    for e in es:
        g = quotes.get(e.rstrip(b'\0'))
        if g is not None:
            out.append(g + b'\0')
        else:   # the same text with XL's own data after it (XL's US text writes "I.I." for the base game's "I...I...")
            t, tail = entry_split(e)
            g = quotes.get(('text', quote_key(t)))
            if g is not None and entry_join(t, tail) == e:
                out.append(entry_join(g, tail))
            else:
                out.append(e)
                g = None
        hit += g is not None
    if not hit:
        return d, 0
    secs[1] = K.pack_entries(out, align)
    r = K.pack_entries(secs, 4)
    return (r, hit) if K.pack_entries([d[offs[a]:offs[a + 1]] for a in range(n)], 4) == d else (d, 0)


def xl_pictures(V, U, G2, new, out, runan):
    """XL's pictures German wherever the port took one whole from the US XL disc: each TIM2 in XL's overlay files and
    in xl\\runan's .tm2 files that is a US XL disc picture byte for byte takes the German XL disc's picture at the same
    place (the same size: FREE MODE, NORMAL / WARRIOR BODYGUARD ...). The runan ones go to the pack under their names
    (src/game/lang_german.cpp XlRunanFile)."""
    import port_musou_battles as M

    def whole(d, o):
        t, = struct.unpack_from('<I', d, o + 16)
        return d[o:o + 16 + t]
    H = lambda b: hashlib.md5(b).digest()
    idx = {}
    for u in range(len(U)):
        d = U.get(u)
        if not d or len(d) > 16 << 20 or b'TIM2' not in d:
            continue
        for k, o in enumerate(M.pics(d)):
            if o + 32 <= len(d):
                idx.setdefault(H(whole(d, o)[16:]), (u, k))
    cache = {}

    def german(body):
        hit = idx.get(H(body))
        if not hit:
            return None
        u, k = hit
        if u not in cache:
            g = G2[u] if u < len(G2) else None
            cache[u] = (g, M.pics(g) if g else [])
        g, go = cache[u]
        if k >= len(go):
            return None
        gb = whole(g, go[k])[16:]
        # (the same size and picture header: width, height, formats)
        return gb if len(gb) == len(body) and gb[:0x28] == body[:0x28] and gb != body else None

    def swap(d):
        d, hits = bytearray(d), 0
        for o in M.pics(bytes(d)):
            if o + 32 > len(d):
                continue
            body = whole(bytes(d), o)[16:]
            gb = german(body)
            if gb:
                d[o + 16:o + 16 + len(gb)] = gb
                hits += 1
        return bytes(d), hits
    files = 0
    for x in range(P.NFILES):
        F = V.get(x)
        if F == V.get(x, False) or b'TIM2' not in F:
            continue
        d, hits = swap(new.get(x, F))
        if hits:
            new[x] = d
            files += 1
    names = []
    for n in sorted(os.listdir(runan)):
        if not n.endswith('.tm2') or n in ('getitem_bg_title.tm2', 'bg_labels.tm2', 'db_labels.tm2', 'difficulty.tm2', 'opt_bars.tm2',
                                                                   'opt_bits.tm2') or \
                n.startswith('quit_'):   # (made German on their own)
            continue
        d, hits = swap(open(os.path.join(runan, n), 'rb').read())
        if hits:
            open(os.path.join(out, '..', n), 'wb').write(d)
            names.append(n)
    # the combo pictures (src/game/xl_combo.cpp): five copies of one picture in five palettes of XL's HUD picture; only
    # the first's palette is the German disc's own, so the others take its German picture with their palettes
    if 'combo_116.tm2' in names:
        de = open(os.path.join(out, '..', 'combo_116.tm2'), 'rb').read()
        clut = 16 + 48 + 256 * 128 // 2
        for cid in range(0x117, 0x11B):
            n = 'combo_%x.tm2' % cid
            us = open(os.path.join(runan, n), 'rb').read()
            if len(us) == len(de):
                open(os.path.join(out, '..', n), 'wb').write(de[:clut] + us[clut:clut + 64] + de[clut + 64:])
                names.append(n)
    print(f'  XL pictures from the German XL disc: {files} overlay files, runan {names}')


# XL's name pictures the port writes row by row from XL's own (tools\xl\port_musou_battles.py, make_select.py): the
# stage select's stage names (1270 picture 9, 48-line rows, from XL LINKDAT2 2024 picture 9) and the results' stage
# names (1268 picture 5, 32-line rows, from 2037 picture 7; 1272 picture 1, 40-line rows, from 2029 picture 2). In XL's
# copy of the file a row is either the US one (the base game's stage) or one of XL's rows put into the US palette.
# German: a US row takes the European German row; an XL row is matched to the US XL disc's rows (put into the same
# palette) and takes the German XL disc's row at that place. (bank, picture, row height, XL file, XL picture)
XL_ROW_PICTURES = [(1270, 9, 48, 2024, 9), (1268, 5, 32, 2037, 7), (1272, 1, 40, 2029, 2)]
# the stage select's force names: 1270 picture 11, XL's whole picture (2024 picture 11, 184 x 704, 22 rows of 32) laid
# out as rows 0-17, three empty rows, XL's 18-21 (port_musou_battles.force_names): the German XL disc's the same way
FORCE_BANK, FORCE_PIC, FORCE_XL, FORCE_ROW = 1270, 11, 2024, 32


# The Database's "hold A to remove the text" prompt (1277 picture 2): the US one is one line (rows 425-446, x 5-275,
# the screen draws that much); the European German two ("Taste gedr|ckt lassen / um Text zu entfernen", rows 426-459),
# its second line cut off. The German lines side by side on the US line's rows, narrowed to the US width
DB_PROMPT = (1277, 2, 425, 447, 5, 276)


def db_prompt(new):
    import numpy as np
    import port_musou_battles as M
    x, k, y0, y1, x0, x1 = DB_PROMPT
    if x not in new:
        return
    d = bytearray(new[x])
    p, c = _tim(bytes(d), M.pics(bytes(d))[k])
    ind = _rows(bytes(d), p, 0, p['h'])
    ink = c[:, 3][ind] > 0
    rows = [y for y in range(y0 - 8, min(p['h'], y1 + 24)) if ink[y].any()]
    if not rows or rows[-1] < y1:   # (one line already: nothing to do)
        return
    top, bottom = rows[0], rows[-1] + 1
    # (the two lines touch: each letter shape, a connected piece of ink, goes with the line its middle is in)
    import scipy.ndimage as ndi
    blk, blk_ink = ind[top:bottom], ink[top:bottom]
    lab, n = ndi.label(blk_ink, structure=np.ones((3, 3)))
    mid = (bottom - top) / 2
    centres = ndi.center_of_mass(blk_ink, lab, range(1, n + 1))
    second = np.zeros(n + 1, bool)
    for i, (cy, cx) in enumerate(centres, 1):
        second[i] = cy >= mid
    m2 = second[lab] & blk_ink
    m1 = blk_ink & ~m2
    # (line 1 starts with the A button's picture, taller than the letters: its first run of columns; the lines' tops
    # are the letters')
    cols1 = m1.any(0)
    i0 = int(np.argmax(cols1))
    icon_end = i0 + int(np.argmax(~cols1[i0:]))
    r1, r2 = np.where(m1[:, icon_end:].any(1))[0], np.where(m2.any(1))[0]
    shift = r2[0] - r1[0]   # (line 2 up by the lines' pitch: its tops level with line 1's)
    r1 = np.where(m1.any(1))[0]
    h = max(r1[-1] + 1, r2[-1] + 1 - shift)   # (each line whole, descenders included)
    pad = np.zeros((h + shift, blk.shape[1]), blk.dtype)
    pad[:blk.shape[0]] = blk[:h + shift]
    pm1, pm2 = np.zeros(pad.shape, bool), np.zeros(pad.shape, bool)
    pm1[:m1.shape[0]], pm2[:m2.shape[0]] = m1[:h + shift], m2[:h + shift]
    line1 = np.where(pm1, pad, 0)[:h]
    line2 = np.where(pm2, pad, 0)[shift:shift + h]
    c1, c2 = np.where(m1.any(0))[0], np.where(m2.any(0))[0]
    t1 = icon_end + int(np.argmax(cols1[icon_end:]))   # (line 1's first letter)
    icon = line1[:, c1[0]:t1]
    a, b = line1[:, t1:c1[-1] + 1], line2[:, c2[0]:c2[-1] + 1]
    gap = np.zeros((h, 9), ind.dtype)   # (a space's width)
    text = np.hstack([a, gap, b])
    w = x1 - x0 - icon.shape[1]
    if text.shape[1] > w:   # the letters narrowed, the button kept: nearest columns (palette indices)
        text = text[:, (np.arange(w) * text.shape[1] // w)]
    both = np.hstack([icon, text])
    band = np.zeros((p['h'], p['w']), ind.dtype)[top - 2:bottom + 2]   # (the old two lines cleared)
    _put(d, p, top - 2, band)
    out = np.zeros((y1 - y0, p['w']), ind.dtype)
    hh = min(h, y1 - y0)
    out[:hh, x0:x0 + both.shape[1]] = both[:hh]
    _put(d, p, y0, out)
    new[x] = bytes(d)
    print('Database: the German "hold A" prompt on one line')


# The merged Free Mode stage select (src/game/xl_merged_free.cpp) shows a base stage's own name row from
# xl\runan\merged_stock_name_rows.bin (tools\xl\make_merged_free.py: per map a byte, then 48 x 152 bytes of 1270
# picture 9 in XL's palette): the European German rows instead, in the same palette
MERGED_ROWS = 'merged_stock_name_rows.bin'
SELECT_BANK, SELECT_NAMES, SELECT_ROW = 1270, 9, 48


def merged_names(V, pics, out, runan):
    import numpy as np
    import port_musou_battles as M
    src = os.path.join(runan, MERGED_ROWS)
    if SELECT_BANK not in (pics or {}) or not os.path.isfile(src):
        return
    b = open(src, 'rb').read()
    X, de = V.get(SELECT_BANK), pics[SELECT_BANK][1]
    a, ca = _tim(X, M.pics(X)[SELECT_NAMES])
    g, cg = _tim(de, M.pics(de)[SELECT_NAMES])
    row = SELECT_ROW * a['w'] // 2
    if (a['w'], a['it']) != (g['w'], g['it']) or len(b) % (1 + row):
        print('  merged Free Mode names: not as expected, left English')
        return
    to = np.array([int(np.argmin(((ca - c) ** 2).sum(1))) for c in cg])
    out_b, maps = bytearray(), []
    for k in range(0, len(b), 1 + row):
        m = b[k]
        out_b.append(m)
        out_b += M.pack(to[_rows(de, g, m * SELECT_ROW, SELECT_ROW)])
        maps.append(m)
    open(os.path.join(out, '..', MERGED_ROWS), 'wb').write(bytes(out_b))
    print(f'  merged Free Mode names: maps {maps} European German')


SPLASH_FILE, SPLASH_XL, SPLASH = 6, 2025, 503808


def xl_splashes(V, U, G2, new, out, runan):
    """the stage splashes (stage name, season and year over the stage's picture): XL's copy of file 6 is XL's 2025
    entries (3 pictures, SPLASH bytes each) put whole over the Xbox's, and its other sides' splashes are 2025 entries as
    xl\\runan\\splash_*.bin (src/game/xl_ru_nan.cpp ReadOverlay). Each one that is a US XL disc entry byte for byte
    takes the German XL disc's entry at the same place"""
    us, de = U.get(SPLASH_XL), G2[SPLASH_XL] if SPLASH_XL < len(G2) else None
    if not us or not de or len(us) != len(de):
        print('  XL splashes: the German XL disc\'s not as expected, left English')
        return
    H = lambda b: hashlib.md5(b).digest()
    entry = {H(us[j * SPLASH:(j + 1) * SPLASH]): j for j in range(len(us) // SPLASH)}
    F = V.get(SPLASH_FILE)
    hits = 0
    if F != V.get(SPLASH_FILE, False):
        d = bytearray(new.get(SPLASH_FILE, F))
        for m in range(len(d) // SPLASH):
            j = entry.get(H(bytes(d[m * SPLASH:(m + 1) * SPLASH])))
            if j is not None:
                d[m * SPLASH:(m + 1) * SPLASH] = de[j * SPLASH:(j + 1) * SPLASH]
                hits += 1
        new[SPLASH_FILE] = bytes(d)
    names = []
    for n in sorted(os.listdir(runan)):
        if n.startswith('splash') and n.endswith('.bin'):
            b = open(os.path.join(runan, n), 'rb').read()
            j = entry.get(H(b)) if len(b) == SPLASH else None
            if j is not None:
                open(os.path.join(out, '..', n), 'wb').write(de[j * SPLASH:(j + 1) * SPLASH])
                names.append(n)
    print(f'  XL splashes: {hits} stages and {len(names)} other sides the German XL disc\'s')


def _tim(d, o):
    """(parts, palette as RGBA rows in index order) of the TIM2 at o: 4-bit or 8-bit (CSM1 swizzled)"""
    import numpy as np
    import port_musou_battles as M
    p = M.parts(d, o)
    n = 16 if p['it'] == 4 else 256
    c = np.frombuffer(d[p['co']:p['co'] + 4 * n], np.uint8).reshape(-1, 4).astype(int)
    return p, (c[M.SWZ] if n == 256 else c)


def _rows(d, p, row0, h):
    import numpy as np
    import port_musou_battles as M
    if p['it'] == 4:
        return M.nibbles(d, p, row0, h)
    return np.frombuffer(d[p['io'] + row0 * p['w']:p['io'] + (row0 + h) * p['w']], np.uint8).astype(int).reshape(h, -1)


def lang_labels(new):
    """Settings' SUBTITLES row is the LANGUAGE row (src/game/xl_options.cpp): the pack's own LANGUAGE label (the
    European picture's SPRACHE / LANGUE, at the VOCALS place) moved to its box, VOCALS' box composed from the
    picture's letters (STIMMEN / DOUBLAGE: tools/xl/make_lang_labels.py)"""
    import port_musou_battles as M, make_lang_labels as LL
    if OPT_BANK not in new:
        return
    d = bytearray(new[OPT_BANK])
    p, c = _tim(d, M.pics(d)[LL.PIC])
    ind = _rows(d, p, 0, p['h'])
    LL.relabel(ind, c[:, 3][ind], LANG)
    _put(d, p, 0, ind)
    new[OPT_BANK] = bytes(d)
    print(f'options labels: {LL.VOCALS_WORD[LANG]} for the VOCALS row, the language word moved to the LANGUAGE row')


def _put(d, p, row0, ind):
    import numpy as np
    import port_musou_battles as M
    if p['it'] == 4:
        data, at = M.pack(ind), p['io'] + row0 * p['w'] // 2
    else:
        data, at = bytes(ind.astype(np.uint8).reshape(-1)), p['io'] + row0 * p['w']
    d[at:at + len(data)] = data


# GET ITEM's TOTAL and DISCARD (1267 picture 3, rows of 32 lines: 0 TOTAL, 1 DISCARD): the screen draws each as wide
# as the English word, so the German INSGESAMT / ABLEGEN are narrowed to that width
GETITEM_WORDS = (1267, 3, 32, (0, 1))


def getitem_words(new, pics):
    import numpy as np
    import port_musou_battles as M
    x, k, h, rows = GETITEM_WORDS
    if x not in new or x not in (pics or {}):
        print('GET ITEM words: no German picture, left as is')
        return
    d = bytearray(new[x])
    en = pics[x][0]
    p, c = _tim(bytes(d), M.pics(bytes(d))[k])
    u, cu = _tim(en, M.pics(en)[k])
    done = 0
    for r in rows:
        g = _rows(bytes(d), p, r * h, h)
        e = _rows(en, u, r * h, h)
        gc = np.where((c[:, 3][g] > 0).any(0))[0]
        ec = np.where((cu[:, 3][e] > 0).any(0))[0]
        if not len(gc) or not len(ec) or gc[-1] - gc[0] <= ec[-1] - ec[0]:
            continue
        word = g[:, gc[0]:gc[-1] + 1]
        w = ec[-1] - ec[0] + 1
        word = word[:, np.arange(w) * word.shape[1] // w]
        o = np.full_like(g, g[0, 0])
        o[:, ec[0]:ec[0] + w] = word
        _put(d, p, r * h, o)
        done += 1
    new[x] = bytes(d)
    print(f'GET ITEM words: {done} narrowed to the English width')


def xl_stage_names(V, U, G2, pics, new):
    import numpy as np
    import port_musou_battles as M
    to = lambda dst, src: np.array([int(np.argmin(((dst - c) ** 2).sum(1))) for c in src])
    for x, k, h, lx, lk in XL_ROW_PICTURES:
        F, S = V.get(x), V.get(x, False)
        us, de = U.get(lx), G2[lx] if lx < len(G2) else None
        if F == S or not us or not de:
            continue
        d = bytearray(new.get(x, F))
        a, ca = _tim(bytes(d), M.pics(bytes(d))[k])
        s, _ = _tim(S, M.pics(S)[k])
        b, cb = _tim(us, M.pics(us)[lk])
        g, cg = _tim(de, M.pics(de)[lk])
        if (a['w'], a['it']) != (b['w'], b['it']) or (b['w'], b['h'], b['it']) != (g['w'], g['h'], g['it']):
            print(f'  XL names {x} #{k}: the pictures differ, left English')
            continue
        us_rows = [to(ca, cb)[_rows(us, b, r * h, h)] for r in range(b['h'] // h)]
        de_map = to(ca, cg)
        pal_de = pics.get(x, (None, None))[1] if pics else None
        e = ec = None
        if pal_de:
            e, ec = _tim(pal_de, M.pics(pal_de)[k])
            if (e['w'], e['h'], e['it']) != (a['w'], a['h'], a['it']):
                e = None
        n_us = n_xl = 0
        for m in range(a['h'] // h):
            row = _rows(bytes(d), a, m * h, h)
            if np.array_equal(row, _rows(S, s, m * h, h)):
                if e is not None:
                    _put(d, a, m * h, to(ca, ec)[_rows(pal_de, e, m * h, h)])
                    n_us += 1
                continue
            r = next((r for r, u in enumerate(us_rows) if np.array_equal(u, row)), None)
            if r is not None:
                _put(d, a, m * h, de_map[_rows(de, g, r * h, h)])
                n_xl += 1
        new[x] = bytes(d)
        print(f'  XL names {x} #{k}: {n_us} base rows European German, {n_xl} XL rows the German XL disc\'s')
    # the force names
    F = V.get(FORCE_BANK)
    de = G2[FORCE_XL] if FORCE_XL < len(G2) else None
    if F == V.get(FORCE_BANK, False) or not de:
        return
    d = bytearray(new.get(FORCE_BANK, F))
    a, _ = _tim(bytes(d), M.pics(bytes(d))[FORCE_PIC])
    g, _ = _tim(de, M.pics(de)[FORCE_PIC])
    bpr = a['w'] // 2
    if (a['w'], a['h'], a['it']) != (184, 25 * FORCE_ROW, 4) or (g['w'], g['h'], g['it']) != (184, 22 * FORCE_ROW, 4):
        print('  XL force names: the pictures differ, left English')
        return
    img = de[g['io']:g['io'] + g['h'] * bpr]
    rows = img[:18 * FORCE_ROW * bpr] + bytes(3 * FORCE_ROW * bpr) + img[18 * FORCE_ROW * bpr:22 * FORCE_ROW * bpr]
    d[a['io']:a['io'] + len(rows)] = rows
    d[a['co']:a['co'] + a['clut']] = de[g['co']:g['co'] + g['clut']]
    new[FORCE_BANK] = bytes(d)
    print('  XL force names: the German XL disc\'s (Alliierte Truppen ...)')


XL_TITLE_BANK, DE_XL_TITLE = 1258, 2022


def xl_title(V, G2, new):
    """XL's title screen German: the German XL disc's title picture (LINKDAT2 2022 #1, "Alle Rechte vorbehalten") cut
    into XL's 1258 strips #1-20 and its START DRUECKEN (#2-3) for #21-22, as tools\\xl\\port_musou_battles.py's
    title_and_opening makes them from the US XL disc"""
    import numpy as np
    import port_musou_battles as M
    d = bytearray(new.get(XL_TITLE_BANK, V.get(XL_TITLE_BANK)))
    g = G2[DE_XL_TITLE]
    xo, lo = M.pics(bytes(d)), M.pics(g)
    src = M.parts(g, lo[1])
    if (src['w'], src['h'], src['it']) != (640, 448, 5):
        print('  XL title: the German picture not as expected, left English')
        return
    img = np.frombuffer(g[src['io']:src['io'] + 640 * 448], np.uint8).reshape(448, 640)
    pal = g[src['co']:src['co'] + 1024]
    for j in range(20):
        p = M.parts(bytes(d), xo[1 + j])
        if (p['w'], p['h'], p['it']) != (32, 448, 5):
            print('  XL title: XL\'s strips not as expected, left English')
            return
        d[p['io']:p['io'] + 32 * 448] = img[:, 32 * j:32 * j + 32].tobytes()
        d[p['co']:p['co'] + 1024] = pal
    for a, b in ((21, 2), (22, 3)):
        ta, = struct.unpack_from('<I', d, xo[a] + 16)
        tb, = struct.unpack_from('<I', g, lo[b] + 16)
        if ta == tb:
            d[xo[a]:xo[a] + 16 + tb] = g[lo[b]:lo[b] + 16 + tb]
    new[XL_TITLE_BANK] = bytes(d)
    print('  XL title: the German XL disc\'s title and START DRUECKEN')


def xl_endings(G2, out):
    r"""XL's Musou endings for its seven Xtreme characters in the pack's language (ending_text7.bin .. 10, beside
    pack.json: src/game/xl_musou.cpp swaps the Xbox's files 7-10 for them, src/game/lang_german.cpp XlRunanFile serves
    the pack's copy): the disc's LINKDAT2 2858-2861 (the US disc's numbering, the same lines in the same order), as
    tools\xl\make_endings.py makes the English ones (XL breaks its lines by hand, the Xbox wraps them itself, so breaks
    become spaces); the PAL letters stay PAL bytes (the letter hooks draw them). Without them the endings were English
    (the user 4 Dec)."""
    import make_endings as M
    for xbox, xl in ((7, 2858), (8, 2859), (9, 2860), (10, 2861)):
        lines = [l.replace(b'\r', b'').replace(b'\n', b' ').replace(b'  ', b' ') for l in M.strings(G2[xl])]
        assert len(lines) == len(M.strings(arch.xl().get(xl))), xl
        lines = [bytes(LETTERS.get(c, c) for c in l) for l in lines]
        open(os.path.join(out, f'ending_text{xbox}.bin'), 'wb').write(M.pack(lines))
    print(f"XL's endings: LINKDAT2 2858-2861 in {LANG_NAME}")


def xl_text(V, U, G2, G, files, out, runan, pics=None, base_new=None):
    import port_japanese_text as J
    H = lambda d: hashlib.md5(d).hexdigest()
    by_hash = {}
    for u in range(len(U)):
        by_hash.setdefault(H(U.get(u)), u)
    lines = {}   # English line -> German line
    for u in range(len(U)):
        a, b = K.strtab(U.get(u)), K.strtab(G2[u]) if u < len(G2) else None
        if a and b and len(a) == len(b):
            for e, g in zip(a, b):
                if e and g and e != b'0':
                    lines.setdefault(e, g)
    for x, i, mode, *_ in files:
        a, b = K.strtab(G[i]), K.strtab(G[i + GERMAN])
        if a and b:
            for e, g in zip(a, b):
                if e and g and e != b'0':
                    lines.setdefault(e, g)
    # XL's movie subtitles (XL 2021's lines, which tools\\xl\\port_musou_battles.py appends to file 95 as
    # "start, end, 0, 0, text" on one line): the German disc's 2021, line for line with the same timings
    sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
    import subtitles

    def as95(l):
        st, en, text = l.split(b'\t', 2)
        return b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')])
    xs, gs = subtitles.lines_of(U.get(XL_SUBS)), subtitles.lines_of(G2[XL_SUBS])
    if len(xs) == len(gs):
        for e, g in zip(xs, gs):
            if e.count(b'\t') >= 2 and g.count(b'\t') >= 2:
                lines.setdefault(as95(e), as95(g))
    # the officers' battle quotes (an event script's section 1): the German XL disc's scripts keep them English (their
    # dialogue, section 2, is German); the base game's German scripts have the same quotes German, entry by entry
    quotes, texts = {}, {}
    # (first the German XL disc's own scripts where it has their quotes German: XL's lines the base game lacks, Dong
    # Zhuo's "You are a fool to try and stop me!" ...; some of its copies of a script keep them English)
    for u in range(min(len(U), len(G2))):
        if K.kind(U.get(u)) != 'script' or K.kind(G2[u]) != 'script':
            continue
        try:
            a, b = K.entries(P.section(U.get(u), 1)), K.entries(P.section(G2[u], 1))
        except Exception:
            continue
        if len(a) == len(b):
            for e, g in zip(a, b):
                e, g = e.rstrip(b'\0'), g.rstrip(b'\0')
                if e and g and e != g:
                    quotes.setdefault(e, g)
                    te, tg = entry_split(e)[0], entry_split(g)[0]
                    if te != tg and count(te, EN_WORDS):
                        texts.setdefault(quote_key(te), set()).add(tg)
    xl_keys = set(texts)   # (a text the XL disc has German keeps the XL disc's words)
    for x, i, mode, *_ in files:
        if mode == 'script' or (K.kind(G[i]) == 'script' and K.kind(G[i + GERMAN]) == 'script'):
            a, b = K.entries(P.section(G[i], 1)), K.entries(P.section(G[i + GERMAN], 1))
            if len(a) == len(b):
                for e, g in zip(a, b):
                    e, g = e.rstrip(b'\0'), g.rstrip(b'\0')
                    if e and g and e != g:
                        quotes.setdefault(e, g)
                        te, tg = entry_split(e)[0], entry_split(g)[0]
                        if te != tg and count(te, EN_WORDS) and quote_key(te) not in xl_keys:
                            texts.setdefault(quote_key(te), set()).add(tg)
    for k, gs in texts.items():   # (the text alone: one German text for it)
        if len(gs) == 1:
            quotes[('text', k)] = next(iter(gs))
    new, line_files, kept, quoted = {}, 0, [], 0
    for x in range(P.NFILES):
        F = V.get(x)
        if F == V.get(x, False):
            continue
        k = K.kind(F)
        # (not text, or not English; XL's copies in the stock's Japanese places are English too: each map's first
        # event script, 1323, 1325 ..., is XL's English one)
        if not k or not count(F, EN_WORDS):
            continue
        u = by_hash.get(H(F))
        if u is not None and K.kind(G2[u]) == k:
            g = G2[u]
            if k == 'strings':
                xs, gs = K.strtab(F), K.strtab(g)
                if len(gs) > len(xs):
                    kept.append(x)
                    continue
                new[x] = K.pack_strtab([gs[n] if n < len(gs) and gs[n] and xs[n] != b'0' else xs[n]
                                        for n in range(len(xs))])
            elif k == 'script':
                new[x], hit = script_quotes(g, quotes)
                quoted += hit
            else:
                new[x] = g
        elif k == 'strings':
            xs = K.strtab(F)
            ts = [lines.get(s, s) for s in xs]
            if ts != xs:
                new[x] = K.pack_strtab(ts)
                line_files += 1
                left = sum(1 for s, t in zip(xs, ts) if s == t and s and s != b'0')
                if left:
                    print(f'  XL file {x}: {left} of {len(xs)} lines with no German, kept English')
        else:
            kept.append(x)
    if kept:
        print(f'  XL files with no German: {kept}')
    print(f'  XL event scripts: {quoted} officer quotes German from the base game\'s scripts')
    if SUBTITLES in new:   # XL's cutscene subtitles (the base game's with XL's lines): the room a line has
        new[SUBTITLES] = fit_subtitles(new[SUBTITLES])
    new = {x: remap_text(d) for x, d in new.items()}
    # the menu pictures in XL's copies of their files (pictures, not text: after the letters' remap)
    xl_pics = 0
    for x, de in (pics or {}).items():
        F = V.get(x)
        if F == V.get(x, False) and x in (base_new or {}):   # (XL's overlay writes its English copy over the base
            new[x] = base_new[x]                              # layer's sectors: GET ITEM's 1267 ...)
            xl_pics += 1
        elif F != V.get(x, False):
            g = german_pictures(F, V.get(x, False), de)
            if g == F:   # XL redrew the language picture: its other pictures, one by one
                g, hit = german_pictures_by_picture(F, V.get(x, False), de)
                if hit:
                    print(f'  XL file {x}: {hit} pictures German')
            if g != F:
                new[x] = g
                xl_pics += 1
    if pics:
        print(f'  XL menu pictures: {xl_pics} of the overlay files with German pictures')
    xl_title(V, G2, new)
    xl_stage_names(V, U, G2, pics, new)
    xl_splashes(V, U, G2, new, out, runan)
    merged_names(V, pics, out, runan)
    xl_pictures(V, U, G2, new, out, runan)
    # as write_kr: in place where a file fits its sectors and shares none, else appended from XL_APPEND
    runs, entries, free = [], [], XL_APPEND
    for i in sorted(new):
        d = new[i]
        s, c, z = V.tab[i]
        n = (len(d) + 2047) // 2048
        if n <= c and not any(k != i and V.tab[k][1] and V.tab[k][0] < s + c and s < V.tab[k][0] + V.tab[k][1]
                              for k in range(P.NFILES)):
            runs.append((s * 2048, d + bytes(c * 2048 - len(d))))
            e = (s, c, len(d))
        else:
            runs.append((free, d + bytes(n * 2048 - len(d))))
            e = (free // 2048, n, len(d))
            free += n * 2048
        entries.append((P.TAB_VA + 16 * i, struct.pack('<3I', *e)))
    # the Xtreme challenges' own copies of XL's loading titles (2038: ZEITTEUFEL ...) and end banners (2036), appended
    # to the overlay and swapped into 1259 / 1271 while a challenge runs (xl\runan\challenges.bin,
    # src/game/xl_variant.cpp): the German XL disc's files over them in place (the same sizes)
    # Every file of a challenge the German XL disc has otherwise (the titles, the banners, Balancing Act's messages
    # 2830) goes German the same way; one that outgrows its sectors is appended, and the pack's own challenges.bin
    # (served by XlRunanFile) points its row there
    try:
        import port_musou_battles as M
        cb = bytearray(open(os.path.join(runan, 'challenges.bin'), 'rb').read())
        o, laid = 0, []
        for ch in M.CHALLENGES:
            pairs = [(1905 + 4 * (ch['slot'] - 54) + k, ch['xl'] + k) for k in range(4)] + list(ch['files'].items())
            n, = struct.unpack_from('<I', cb, o)
            o += 4
            assert n == len(pairs), (ch['name'], n, len(pairs))
            for xb, xl in pairs:
                f, s, c, z = struct.unpack_from('<4I', cb, o)
                assert f == xb, (ch['name'], f, xb)
                g = G2[xl] if xl < len(G2) else None
                if g and g != U.get(xl):
                    if xb not in (1259, 1271):   # (pictures as they are; text with the letters' cells)
                        g = remap_text(g)
                    if len(g) <= c * 2048:
                        runs.append((s * 2048, g + bytes(c * 2048 - len(g))))
                    else:
                        k = (len(g) + 2047) // 2048
                        runs.append((free, g + bytes(k * 2048 - len(g))))
                        s, c, free = free // 2048, k, free + k * 2048
                    struct.pack_into('<4I', cb, o, f, s, c, len(g))
                    laid.append(xl)
                o += 16
        open(os.path.join(out, '..', 'challenges.bin'), 'wb').write(bytes(cb))
        print(f'  XL challenges: German files {sorted(set(laid))} ({len(laid)} copies)')
    except (OSError, struct.error, AssertionError) as e:
        print('  XL challenges: challenges.bin not made German, left English', e)
    os.makedirs(out, exist_ok=True)
    write_ovl(os.path.join(out, 'text.ovl'), runs)
    write_ovl(os.path.join(out, 'text_xbe.ovl'), entries)
    xo = open(os.path.join(runan, 'xbe.ovl'), 'rb').read()
    key = f'key {len(xo)} {os.path.getsize(os.path.join(runan, "linkdataUS.ovl"))} {J.fnv64(xo):016x}'
    with open(os.path.join(out, 'text.txt'), 'w') as f:
        f.write(key + '\n' + '\n'.join(str(i) for i in sorted(new)) + '\n')
    print(f'XL in German: {len(new)} files ({line_files} line by line), '
          f'{sum(1 for _, e in entries if struct.unpack_from("<I", e)[0] * 2048 >= XL_APPEND)} appended -> {out}')


if __name__ == '__main__':
    skip = {sys.argv.index(o) + 1 for o in ('--xbox-pal', '--lang') if o in sys.argv}
    a = [v for k, v in enumerate(sys.argv) if k and k not in skip and not v.startswith('--')]
    if not a:
        raise SystemExit(__doc__)
    set_lang(sys.argv[sys.argv.index('--lang') + 1] if '--lang' in sys.argv else 'de')   # (--lang fr: French)
    main(a[0], a[1] if len(a) > 1 else os.path.join(arch._ROOT, 'lang', LANG_NAME.lower()),
         *(a[2:4]), with_voices='--no-voices' not in sys.argv, with_movies='--no-movies' not in sys.argv,
         pal=sys.argv[sys.argv.index('--xbox-pal') + 1] if '--xbox-pal' in sys.argv else None)
