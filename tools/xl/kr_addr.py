r"""Moushouden (the Japanese XL disc, SLPM_651.70 + LINKOVL.BNS) addresses -> the Korean XL disc's (SLPM_675.50 + its
LINKOVL.BNS), for tools\xl\port_japanese_xl.py's Korean run. The Korean program is Moushouden's translated: the same
code, its data at other places. An address is taken across by the code that uses it:
  1. a code reference (lui hi + a lo use of the same register within a few instructions): the instruction run around
     it found once in the Korean code (opcodes compared with their immediates masked), the same pair read there;
  2. else a data pointer to it (a pointer table's slot): the slot taken across, the Korean slot's value read;
  3. else the nearest referenced address below it (a table, a record) within REACH: that one's place + the offset.

Both programs are one address space here: the main ELF's load segments and LINKOVL.BNS from its base."""
import struct

REACH = 0x2000
WIN = 12   # instructions either side of a reference compared


def _mask(w):
    op = w >> 26
    if op in (2, 3):
        return w & 0xFC000000
    if op in (0x0F, 0x09, 0x08, 0x0D, 0x0C, 0x0E, 0x0A, 0x0B, 0x23, 0x2B, 0x21, 0x29, 0x24, 0x20, 0x28, 0x25, 0x31,
              0x39, 0x37, 0x3F, 4, 5, 1, 6, 7, 0x14, 0x15, 0x16, 0x17):
        return w & 0xFFFF0000
    return w


class Space:
    def __init__(self, elf, ovl, ovl_base):
        self.segs = []   # (va, bytes)
        ph, = struct.unpack_from('<I', elf, 0x1C)
        n, = struct.unpack_from('<H', elf, 0x2C)
        for i in range(n):
            t, off, va, pa, fs, ms = struct.unpack_from('<6I', elf, ph + 32 * i)
            if t == 1 and fs:
                self.segs.append((va, elf[off:off + fs]))
        self.segs.append((ovl_base, ovl))
        self.code = []   # (va, words)
        for va, b in self.segs:
            w = struct.unpack_from('<%dI' % (len(b) // 4), b, 0)
            self.code.append((va, w))

    def u32(self, va):
        for v, b in self.segs:
            if v <= va < v + len(b) - 3:
                return struct.unpack_from('<I', b, va - v)[0]
        return None

    def refs(self, target):
        """(segment index, word index of the lui, word index of the lo use) of every hi/lo pair making target"""
        hi = (target + 0x8000) >> 16
        lo = target - (hi << 16)
        out = []
        for si, (va, w) in enumerate(self.code):
            for i, x in enumerate(w):
                if x >> 26 != 0x0F or (x & 0xFFFF) != hi & 0xFFFF:
                    continue
                rt = (x >> 16) & 31
                for j in range(i + 1, min(i + 10, len(w))):
                    y = w[j]
                    if (y >> 21) & 31 == rt and y >> 26 in (0x09, 0x23, 0x2B, 0x21, 0x29, 0x24, 0x20, 0x28, 0x25, 0x31,
                                                              0x39, 0x37, 0x3F) and \
                            ((y & 0xFFFF) ^ 0x8000) - 0x8000 == lo:
                        out.append((si, i, j))
                        break
        return out


class Translator:
    def __init__(self, jp_elf, jp_ovl, jp_base, kr_elf, kr_ovl, kr_base):
        self.J = Space(jp_elf, jp_ovl, jp_base)
        self.K = Space(kr_elf, kr_ovl, kr_base)
        self.kmask = [(va, [_mask(x) for x in w]) for va, w in self.K.code]
        self.cache = {}

    def _twin(self, si, i):
        """the Korean (segment, word index) of Moushouden's word i of segment si, by a unique masked window"""
        va, w = self.J.code[si]
        for win in (WIN, 2 * WIN, 4 * WIN):
            a, b = max(0, i - win), min(len(w), i + win)
            key = [_mask(x) for x in w[a:b]]
            hits = []
            for ki, (kva, km) in enumerate(self.kmask):
                first = key[0]
                k = 0
                n = len(key)
                while True:
                    try:
                        k = km.index(first, k)
                    except ValueError:
                        break
                    if km[k:k + n] == key:
                        hits.append((ki, k + (i - a)))
                        if len(hits) > 1:
                            break
                    k += 1
                if len(hits) > 1:
                    break
            if len(hits) == 1:
                return hits[0]
        return None

    def _via_code(self, x):
        for si, i, j in self.J.refs(x):
            t = self._twin(si, i)
            if not t:
                continue
            ki, k = t
            w = self.K.code[ki][1]
            kj = k + (j - i)
            hi, y = w[k] & 0xFFFF, w[kj]
            if w[k] >> 26 != 0x0F or (y >> 26) != (self.J.code[si][1][j] >> 26):
                continue
            return (hi << 16) + (((y & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
        return None

    def _slots(self, x):
        out = []
        for va, b in self.J.segs:
            k = b.find(struct.pack('<I', x))
            while k >= 0:
                if k % 4 == 0:
                    out.append(va + k)
                k = b.find(struct.pack('<I', x), k + 1)
        return out

    def string(self, x, back=64):
        """a string's place: its own (code or pointer), else the nearest earlier string of its run that has one, and
        as many strings on in the Korean run (the translation keeps the strings' order; zero padding between them)"""
        r = self._direct(x)
        if r is not None:
            return r
        seg = next((v, b) for v, b in self.J.segs if v <= x < v + len(b))
        v, b = seg
        o, k = x - v, 0
        while k < back and o > 0:
            p = o - 1
            while p > 0 and b[p - 1] == 0:   # (the padding before this string)
                p -= 1
            if p <= 0:
                break
            s = b.rfind(b'\0', 0, p) + 1      # the previous string's start
            k += 1
            o = s
            a = self._direct(v + o)
            if a is None:
                continue
            kv, kb = next((kv, kb) for kv, kb in self.K.segs if kv <= a < kv + len(kb))
            q = a - kv
            for _ in range(k):
                q = kb.index(b'\0', q)
                while kb[q] == 0:
                    q += 1
            return kv + q
        return None

    def _direct(self, x):
        if x in self.cache:
            return self.cache[x]
        r = self._via_code(x)
        if r is None:
            for slot in self._slots(x)[:4]:
                ks = self._via_code(slot)
                if ks is None:
                    for d in range(4, 0x400, 4):   # (a slot of a referenced table)
                        if self.J.refs(slot - d):
                            kb = self._via_code(slot - d)
                            if kb is not None:
                                ks = kb + d
                            break
                if ks is not None:
                    r = self.K.u32(ks)
                    if r is not None:
                        break
        self.cache[x] = r
        return r

    def __call__(self, x, depth=0):
        if x in self.cache:
            return self.cache[x]
        r = self._via_code(x)
        if r is None and depth < 2:
            for slot in self._slots(x)[:4]:
                ks = self(slot, depth + 1)
                if ks is not None:
                    r = self.K.u32(ks)
                    if r is not None:
                        break
        if r is None and depth < 1:
            for d in range(4, REACH, 4):
                b = x - d
                if self.J.refs(b):
                    kb = self._via_code(b)
                    if kb is not None:
                        r = kb + d
                        break
        self.cache[x] = r
        return r
