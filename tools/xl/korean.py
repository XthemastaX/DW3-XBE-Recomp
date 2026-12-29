r"""Korean text for the Xbox's text code (the Korean language pack, tools\xl\port_korean.py; XL's part through
port_japanese_text.py's 'kr' profile).

The Korean disc (Jin Samguk Mussang 2 Maengjangjeon, SLPM-67550) writes its text in EUC-KR (KS X 1001: two bytes,
both 0xA1-0xFE) and draws it from a font of 1020 codes (SLPM_675.50 0x1AD1C0, A1A1-C8FB). The Xbox's text code reads
Shift-JIS: a lead byte 0x81-0x9F / 0xE0-0xFC takes the next byte, everything else is one byte, and 0xA1-0xDF would be
half-width katakana. Rather than teach every text routine EUC-KR, the pack re-encodes the Korean text into Shift-JIS
shaped codes the Xbox already reads as double-byte: Korean font code k (its index in the Korean table) becomes
lead 0x88 + k // 186, trail TRAILS[k % 186] (0x40-0xFC without 0x5C '\' and 0x7F), in the table's order, so the
pack's code table (sorted) lists them with their glyphs. ASCII letters and spaces in the Korean text become the
font's full-width forms (the Xbox's Japanese drawer skips single-byte letters), except inside colour codes (ESC 'G' n)
and printf specifiers. Two Shift-JIS codes the program itself makes stay in the table: 0x8140 (the space, 0x7FF38)
and the full-width digits 0x824F-0x8258 (numbers drawn by 0x7F77E)."""
import re
import struct

TRAILS = [t for t in range(0x40, 0x7F) if t != 0x5C] + list(range(0x80, 0xFD))
LEAD0 = 0x88
KR_FONT, KR_FONT_N = 0x1AD1C0, 1020
SPACE, FULL_ASCII = 0xA1A1, 0xA3A1           # EUC-KR ideographic space, full-width '!' (A3A1-A3FE = '!'-'~')
SJIS_SPACE, SJIS_DIGIT0 = 0x8140, 0x824F
SPEC = re.compile(rb'%[-+ #0]*\d*(?:\.\d+)?[hlL]?[diouxXcsfeEgGp%]')
CAMERA_TRACK = struct.pack('<2I', 0x51, 8)   # an event scene camera track's start ('Q' 0 0 0, 8): not text
TOKEN = re.compile(rb'\$[a-z]+')   # the game's $tokens ($player, $ko ...), kept ASCII (as tools\xl\chinese.py's)


class Codec:
    def __init__(self, kr_codes):
        self.kr = list(kr_codes)
        assert self.kr == sorted(self.kr) and len(self.kr) < 186 * (0x9F - LEAD0 + 1)
        self.index = {c: i for i, c in enumerate(self.kr)}
        self.missing = {}

    def pseudo(self, code):
        k = self.index[code]
        return ((LEAD0 + k // 186) << 8) | TRAILS[k % 186]

    def extend(self, codes):
        """codes the font lacks (the name editor's syllables: tools\\xl\\port_japanese_xl.py kr_name_lists) given codes of
        their own past the font's, in sorted order (the same codes every time, so a saved name reads the same): the
        game gives them glyph slots as they are drawn (src/game/xl_japanese_text.cpp); table() stays the font's"""
        more = sorted(set(codes) - set(self.kr))
        for n, c in enumerate(more):
            self.index.setdefault(c, len(self.kr) + n)
        assert len(self.kr) + len(more) < 186 * (0x9F - LEAD0 + 1)
        return more

    def table(self):
        """the pack's code table: (Shift-JIS shaped code, Korean code whose glyph it shows), sorted"""
        rows = [(SJIS_SPACE, SPACE)] + [(SJIS_DIGIT0 + d, FULL_ASCII + 0x0F + d) for d in range(10)]
        rows += [(self.pseudo(c), c) for c in self.kr]
        return rows

    def _code(self, code, out):
        if code in self.index:
            p = self.pseudo(code)
            out += bytes([p >> 8, p & 0xFF])
            return True
        self.missing[code] = self.missing.get(code, 0) + 1
        return False

    def encode(self, b, half=False):
        """EUC-KR text -> the pack's codes (colour codes, specifiers and control bytes kept). half: spaces stay single
        bytes, half a syllable wide (src/game/lang_german.cpp Dw3KrKanjiSpace: the Musou ending's, as the PS2's)"""
        out, i = bytearray(), 0
        while i < len(b):
            c = b[i]
            if half and c == 0x20:
                out.append(c)
                i += 1
            elif c == 0x1B:
                out += b[i:i + 3]
                i += 3
            elif c == 0x0D:   # a page break and the next page's time: ASCII digits (0x600BD reads 3 with atoi)
                out.append(c)
                i += 1
                while i < len(b) and 0x30 <= b[i] <= 0x39:
                    out.append(b[i])
                    i += 1
            elif c == 0x25 and (m := SPEC.match(b, i)):
                out += m.group()
                i = m.end()
            elif c == 0x24 and (m := TOKEN.match(b, i)):   # ($player ...: widened, the game no longer knows them)
                out += m.group()
                i = m.end()
            elif c >= 0xA1 and i + 1 < len(b) and b[i + 1] >= 0xA1:
                if not self._code((c << 8) | b[i + 1], out):
                    self._code(SPACE, out)
                i += 2
            elif c == 0x20:
                self._code(SPACE, out)
                i += 1
            elif 0x21 <= c <= 0x7E:
                if not self._code(FULL_ASCII + c - 0x21, out):
                    out.append(c)
                i += 1
            else:
                out.append(c)
                i += 1
        return bytes(out)


INTRO_COLS, INTRO_ROWS = 26, 5   # the Korean intro box (src/game/lang_korean.cpp: 19-pixel letters, 26 x 5)


def wrap(b, cols=INTRO_COLS):
    """EUC-KR text broken into lines of at most cols letters at its spaces (every letter takes one cell once
    encoded: Hangul, the full-width forms and the spaces alike); the Korean disc's intros have no breaks (its PS2
    drawer wraps by itself, the Xbox's mid-word)"""
    t = b.decode('euc-kr')
    lines, cur = [], ''
    for word in t.split(' '):
        cand = cur + ' ' + word if cur else word
        if len(cand) <= cols:
            cur = cand
            continue
        if cur:
            lines.append(cur)
        while len(word) > cols:
            lines.append(word[:cols])
            word = word[cols:]
        cur = word
    if cur:
        lines.append(cur)
    return '\n'.join(lines).encode('euc-kr')


ENDING_COLS = 20   # the Musou ending's lines (22 letters 26 apart, src/game/lang_german.cpp Dw3JpTextBox; a $token
# counted as its letters, room for the name the game puts in)


# the Korean disc's particle tokens after a name ($player$ha ...: its program picks 은 or 는 by the name's last syllable).
# The Xbox's ending line maker (0xC0480) knows only its own $tokens and loops forever on any other (0xC08A8 goes back
# without stepping past it): the base game's endings hung with 한국어 (the user 4 Dec). They are written as the
# usual fallback forms instead.
PARTICLES = {b'$ha': '은(는)', b'$ga': '이(가)', b'$wo': '을(를)', b'$to': '과(와)'}


PARTICLE_FORMS = {b'$ha': ('은', '는'), b'$ga': ('이', '가'), b'$wo': ('을', '를'), b'$to': ('과', '와')}


def particle_table(codec):
    """xlm\\particles.bin for the game (src/game/lang_german.cpp Dw3JpEndingNoWrap): with the name put in, each
    fallback (은(는) ...) right after a syllable becomes the form the Korean program picks, by that syllable's final
    consonant. "KRPT", u32 n, n x {u8 length + fallback's codes, u8 + after a final consonant, u8 + after none}, u32 m,
    m x u16 the codes of the font's syllables with a final consonant"""
    out = bytearray(b'KRPT') + struct.pack('<I', len(PARTICLE_FORMS))
    for tok, (con, vow) in PARTICLE_FORMS.items():
        for s in (PARTICLES[tok], con, vow):
            e = codec.encode(s.encode('euc-kr'))
            out += bytes([len(e)]) + e
    finals = []
    for c in codec.kr:
        try:
            u = bytes([c >> 8, c & 0xFF]).decode('euc-kr')
        except UnicodeDecodeError:
            continue
        if '가' <= u <= '힣' and (ord(u) - 0xAC00) % 28:
            finals.append(codec.pseudo(c))
    return bytes(out) + struct.pack('<I', len(finals)) + struct.pack('<%dH' % len(finals), *finals)


def particles(b):
    """the Korean particle tokens in EUC-KR text as their fallback forms"""
    return re.sub(rb'\$(ha|ga|wo|to)(?![a-z])', lambda m: PARTICLES[m.group()].encode('euc-kr'), b)


ENDING_WIDTH, CELL = 520, 26   # the Korean PS2 ending's line: 20 syllables of 26 pixels
CLOSING = {m.encode('euc-kr') for m in '．，。、！？）」』”’'} | {b'.', b',', b'!', b'?', b')'}   # (may hang)
TOKEN_WIDTH = {b'$player': 3, b'$boss': 3, b'$son': 3, b'$king': 3, b'$ko': 4, b'$force': 1}   # (filled in, cells)


def wrap_ending(b):
    """an ending's text (EUC-KR, one line) broken as the Korean PS2 program's ending breaks it (the user's shot 4 Dec,
    하후돈's, measured against the disc's bytes): at any syllable, not at word spaces, a line taking what fits in 520
    pixels; a syllable, a full-width form ('．' '，' too: the disc has no space after them, their glyph's blank right
    is the gap) or a letter 26, a space 13 (Codec.encode half), a space never opening a line, a closing mark hanging
    past the end ("...알렸다．" 533)"""
    t = b
    lines, cur, x, i = [], bytearray(), 0, 0
    while i < len(t):
        c = t[i]
        if c == 0x0A:
            lines.append(bytes(cur)); cur, x = bytearray(), 0; i += 1; continue
        if c == 0x1B:
            cur += t[i:i + 3]; i += 3; continue
        if c == 0x24 and (m := TOKEN.match(t, i)):
            piece, w = m.group(), TOKEN_WIDTH.get(m.group(), 3) * CELL
            if (p := TOKEN.match(t, m.end())) and p.group() in PARTICLES:   # (the name and its particle together)
                piece += t[m.end():p.end()]
                w += len(PARTICLES[p.group()]) * CELL
        elif c >= 0xA1 and i + 1 < len(t):
            piece, w = t[i:i + 2], CELL
        else:
            piece, w = t[i:i + 1], CELL // 2 if c == 0x20 else CELL
        i += len(piece)
        if x and x + w > ENDING_WIDTH and not (piece in CLOSING and x <= ENDING_WIDTH):
            lines.append(bytes(cur)); cur, x = bytearray(), 0
        if piece == b' ' and x == 0:
            continue
        cur += piece
        x += w
    lines.append(bytes(cur))
    return particles(b'\n'.join(lines))


def wrap_lines(b):
    """wrap_ending for each of a text's own lines: the Korean disc's endings have no breaks (its PS2 drawer wraps by
    itself), and with 한국어 the Xbox copies an ending's line as it is (Dw3JpEndingNoWrap), so an unbroken paragraph
    was squeezed into one line, its letters over each other (the user 3 Dec)"""
    return b'\n'.join(wrap_ending(x) for x in b.split(b'\n'))


# ---------------------------------------------------------------------------------- the game's text formats ---

def text_run(b, o=0):
    e = o
    while e < len(b) and b[e] >= 0x0A:
        e += 1
    return e


def strtab(d):
    """u32 count, offsets, NUL-terminated strings: the strings (None: not this format)"""
    if len(d) < 8:
        return None
    n, = struct.unpack_from('<I', d, 0)
    if not 0 < n < 20000 or 4 + 4 * n > len(d):
        return None
    offs = struct.unpack_from('<%dI' % n, d, 4)
    if any(o < 4 + 4 * n or o >= len(d) for o in offs):
        return None
    out = []
    for o in offs:
        e = d.find(b'\0', o)
        if e < 0:
            return None
        out.append(d[o:e])
    return out


def pack_strtab(ss):
    body, offs, at = bytearray(), [], {}
    head = 4 + 4 * len(ss)
    for s in ss:
        if s not in at:
            at[s] = head + len(body)
            body += s + b'\0'
        offs.append(at[s])
    return struct.pack('<I', len(ss)) + struct.pack('<%dI' % len(ss), *offs) + bytes(body)


def entries(d):
    """u32 count, offsets, entries up to the next one (any order of offsets)"""
    n, = struct.unpack_from('<I', d, 0)
    offs = list(struct.unpack_from('<%dI' % n, d, 4))
    ends = sorted(set(offs + [len(d)]))
    nxt = {e: (ends[k + 1] if k + 1 < len(ends) else len(d)) for k, e in enumerate(ends)}
    return [d[o:nxt[o]] if o < len(d) else b'' for o in offs]


def pack_entries(es, align=1):
    head = 4 + 4 * len(es)
    head += -head % align
    offs, body = [], bytearray()
    for e in es:
        offs.append(head + len(body))
        body += e + bytes(-len(e) % align)
    h = struct.pack('<I', len(es)) + struct.pack('<%dI' % len(es), *offs)
    return h + bytes(head - len(h)) + bytes(body)


def kind(d):
    """'script' (6 sections, its section 1 a table of texts), 'dialogue' (records of pieces), 'strings', or None"""
    if len(d) >= 28 and struct.unpack_from('<2I', d, 0) == (6, 28):
        return 'script'
    if len(d) >= 12:
        n, o0 = struct.unpack_from('<2I', d, 0)
        if 0 < n < 200 and o0 == 4 + 4 * n and o0 + 8 <= len(d):
            c, p0 = struct.unpack_from('<2I', d, o0)
            if 0 < c < 16 and p0 == 4 + 4 * c:
                return 'dialogue'
    if strtab(d) is not None:
        return 'strings'
    return None


def encode_entry(codec, e):
    """a text entry (text, then its data): the text re-encoded, the data as it was"""
    k = text_run(e)
    return codec.encode(e[:k]) + e[k:]


def encode_file(codec, d, k=None):
    """a whole text file of one of kind()'s formats, re-encoded"""
    k = k or kind(d)
    if k == 'strings':
        return pack_strtab([codec.encode(s) for s in strtab(d)])
    if k == 'script':
        n, = struct.unpack_from('<I', d, 0)
        offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
        secs = [d[offs[i]:offs[i + 1]] for i in range(n)]
        secs[1] = encode_section(codec, secs[1])
        return pack_entries(secs, 4)
    if k == 'dialogue':
        recs = []
        for r in entries(d):
            pieces = entries(r)
            # (the generic event scenes' file, 1319-1322: its camera tracks are data, not text; their first byte 'Q'
            # made a full-width letter left each track a byte longer, the game's camera read off by one)
            recs.append(pack_entries([p if p[:8] == CAMERA_TRACK else encode_entry(codec, p) for p in pieces]))
        return pack_entries(recs, 4)
    raise ValueError('not a text file')


def encode_section(codec, sec):
    """an event script's text section: its entries (text, then timing data) re-encoded"""
    return pack_entries([encode_entry(codec, e) for e in entries(sec)])
