r"""Where tools\xl\port_japanese_xl.py reads its disc: Moushouden (the Japanese XL disc) as it is, or the Korean XL disc
(Jin Samguk Mussang 2 Maengjangjeon: Moushouden translated) through tools\xl\kr_addr.py's address translation and
tools\xl\korean.py's codec (EUC-KR into the Korean pack's Shift-JIS shaped codes, the codes its font table lists).

Every address the tool names is Moushouden's (SLPM_651.70 VAs; LINKOVL.BNS offsets); a source answers with its own
disc's bytes. LINKDAT2 has the same numbering on both discs."""
import struct

JP_OVL_BASE, KR_OVL_BASE = 0x562800, 0x57A000


class JpSrc:
    lang = 'jp'

    def __init__(self, D):
        self.D = D
        self.ovl = D.img.read('LINKOVL.BNS')

    def get(self, i): return self.D.get(i)

    def __getattr__(self, name):   # (the disc's own: its file table T, img, elf ... for the tools that read it)
        if name == 'D':
            raise AttributeError(name)
        return getattr(self.D, name)

    def enc(self, b): return b

    def text(self, s): return s.encode('cp932')

    def u32(self, va): return struct.unpack_from('<I', self.D.elf, va - self.D.delta)[0]

    def str_at(self, va): return self.D.cstr(va)

    def ptr_str(self, table_va, k):
        """the string table_va's k-th pointer points at ('' for none)"""
        p = self.u32(table_va + 4 * k)
        return self.D.cstr(p) if p else b''

    def ovl_str(self, off): return self.ovl[off:self.ovl.index(b'\0', off)]

    def strs(self, va, n):
        """n strings in a row from va (zero padding between them)"""
        b, at, out = self.D.elf, va - self.D.delta, []
        while len(out) < n:
            while not b[at]:
                at += 1
            e = b.index(b'\0', at)
            out.append(b[at:e])
            at = e
        return out

    def ovl_strs(self, off, n):
        b, at, out = self.ovl, off, []
        while len(out) < n:
            while not b[at]:
                at += 1
            e = b.index(b'\0', at)
            out.append(b[at:e])
            at = e
        return out

    def raw(self, va, n): return self.D.elf[va - self.D.delta:va - self.D.delta + n]


class KrSrc(JpSrc):
    lang = 'kr'

    def __init__(self, K, J):
        """K: the Korean disc (port_japanese_text.JpDisc profile 'kr'); J: Moushouden's (for the addresses)"""
        import kr_addr
        import korean as KO
        self.D = K
        self.ovl = K.img.read('LINKOVL.BNS')
        self.tr = kr_addr.Translator(J.elf, J.img.read('LINKOVL.BNS'), JP_OVL_BASE, K.elf, self.ovl, KR_OVL_BASE)
        self.codec = KO.Codec(struct.unpack_from('<%dI' % KO.KR_FONT_N, K.elf, KO.KR_FONT))
        self.missing = []
        # the name editor's syllables the font lacks: codes of their own (korean.Codec.extend), before any text is
        # encoded, so every string with them (random names ...) keeps them
        self.more = self.codec.extend(c for lst in self.name_lists() for c in lst if c and c != KO.SPACE)

    KR_NAME_PTRS, KR_NAME_SIZES, KR_NAME_LISTS = 0x58CB30, 0x58CC10, 16   # (Moushouden's places; the Korean editor has 16)

    def name_lists(self):
        """the Korean editor's 16 lists (가 나 ... 하, 영수문자, 기호): each its EUC-KR codes, 16 a row (0 none)"""
        kp, ks = self.tr(self.KR_NAME_PTRS), self.tr(self.KR_NAME_SIZES)
        out = []
        for i in range(self.KR_NAME_LISTS):
            p, sz = self.tr.K.u32(kp + 4 * i), self.tr.K.u32(ks + 4 * i)
            out.append([self.tr.K.u32(p + 4 * k) for k in range(sz // 24 * 16)])
        return out

    def enc(self, b): return self.codec.encode(b) if b else b

    def text(self, s): return self.codec.encode(s.encode('euc-kr'))

    def _cstr(self, va):
        for v, b in self.tr.K.segs:
            if v <= va < v + len(b):
                o = va - v
                return b[o:b.index(b'\0', o)]
        return b''

    def jp_str(self, jp_va):
        """Moushouden's own string at jp_va"""
        return self._cstr_in(self.tr.J, jp_va)

    def _cstr_in(self, space, va):
        for v, b in space.segs:
            if v <= va < v + len(b):
                o = va - v
                return b[o:b.index(b'\0', o)]
        return b''

    def help_line(self, jp_va):
        """a help line (button codes ESC M n): the Korean line nearest jp_va's translated place with Moushouden's
        line's button codes in the same order (the Korean help list is laid out otherwise)"""
        import re
        want = re.findall(rb'\x1bM.', self.jp_str(jp_va))
        win, at = self.raw_window(jp_va, 0x3000, 0x3000)
        best = None
        for i, s in enumerate(win):
            if re.findall(rb'\x1bM.', s) == want and (best is None or abs(i - at) < abs(best - at)):
                best = i
        return self.enc(win[best]) if best is not None else b''

    def _where(self, jp_va, what):
        r = self.tr.string(jp_va)
        if r is None:
            self.missing.append((what, hex(jp_va)))
        return r

    def u32(self, jp_va):
        k = self.tr(jp_va)
        return self.tr.K.u32(k) if k is not None else None

    def str_at(self, jp_va):
        r = self._where(jp_va, 'string')
        return self.enc(self._cstr(r)) if r is not None else b''

    def ptr_str(self, table_va, k):
        t = self.tr(table_va)
        if t is None:
            self.missing.append(('table', hex(table_va)))
            return b''
        p = self.tr.K.u32(t + 4 * k)
        return self.enc(self._cstr(p)) if p else b''

    def ovl_str(self, off): return self.str_at(JP_OVL_BASE + off)

    def _strs_from(self, r, n):
        v, b = next((v, b) for v, b in self.tr.K.segs if v <= r < v + len(b))
        at, out = r - v, []
        while len(out) < n:
            while not b[at]:
                at += 1
            e = b.index(b'\0', at)
            out.append(self.enc(b[at:e]))
            at = e
        return out

    def raw_window(self, jp_va, before, after):
        """the Korean disc's strings around jp_va's place (EUC-KR, not encoded): (list, the index of jp_va's)"""
        r = self._where(jp_va, 'strings')
        if r is None:
            return [], 0
        v, b = next((v, b) for v, b in self.tr.K.segs if v <= r < v + len(b))
        lo, hi = max(0, r - v - before), min(len(b), r - v + after)
        out, at, mine = [], lo, 0
        while at < hi:
            while at < hi and not b[at]:
                at += 1
            if at >= hi:
                break
            e = b.index(b'\0', at)
            if at == r - v:
                mine = len(out)
            out.append(b[at:e])
            at = e
        return out, mine

    def strs(self, jp_va, n):
        r = self._where(jp_va, 'strings')
        return self._strs_from(r, n) if r is not None else []

    def ovl_strs(self, off, n): return self.strs(JP_OVL_BASE + off, n)

    def raw(self, jp_va, n):
        k = self.tr(jp_va)
        if k is None:
            self.missing.append(('raw', hex(jp_va)))
            return bytes(n)
        v, b = next((v, b) for v, b in self.tr.K.segs if v <= k < v + len(b))
        return b[k - v:k - v + n]
