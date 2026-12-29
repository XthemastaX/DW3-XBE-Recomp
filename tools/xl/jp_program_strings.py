r"""The program's own strings in Japanese for the Japanese pack (tools\xl\port_japanese_pack.py):
    texts:  {US string's address: the Japanese string}    (lang\japanese\texts.bin: drawn and measured in its place,
            src/game/lang_german.cpp's text hooks)
    slots:  {US pointer's address: the Japanese string}   (lang\japanese\strings.bin: the pointer at a copy of it)

The Japanese Xbox program is the US one's build in Japanese: the same code, its data in other places. The pairs come from
the code: each US instruction that names a data address is matched with the Japanese program's same instruction (by the
nearest 16 bytes of code found once in both, then the instruction's shape), which names the Japanese place of the same
thing. A US string named there pairs with the Japanese string; a table of string pointers is paired entry by entry while
both step the same (it stops where another table the code names begins: the tables lie back to back). The officer
records differ in shape (the Japanese one has the name's reading: 0x1C bytes a record, the US 0x18): paired by record.
A few pairs are set by hand where the tables differ (the sound test's list: the Japanese one has no "????")."""
import collections
import re
import struct

DATA_LO, DATA_HI = 0x1D0000, 0x5B0000
US_OFFICERS, OFFICER_US, OFFICER_JP = 0x218500, 0x18, 0x1C   # the officer records: id, name, ... (JP: id, name, reading)
BY_HAND = {   # US text -> the Japanese program's (the sound test's play modes; the Japanese list has no ????)
    b'New': '新獲得', b'Play Consecutively': '全種を順次再生', b'Dynasty - Wei': '三國志・魏伝',
    b'Dynasty - Wu': '三國志・呉伝', b'Dynasty - Shu': '三國志・蜀伝', b'Other Forces': '三國志・外伝',
    b'Random': 'ランダムで再生', b'Play Edit Version': '編集内容で再生',
}
NOT_PAIRED = {b'????'}
# texts the matching misses, by hand: (US string's address: the Japanese one's). The main menu's save info, the time
# left: "Left" (0x967C3) / 残り (0x9722F there; its box 2 kanji wide: the US word drew "L" over "eft", the user 30 Nov)
# The challenges' quit boxes (Exit ENDURANCE Mode. OK? / G3斬合G7を終了します。よろしいですか？) and the Opening's "Play Edit
# Version" (編集内容で再生): the matching left them unpaired (the user 30 Nov)
TEXTS_BY_PLACE = {0x1D5CF8: 0x1D79FC, 0x1D6CB4: 0x1D8AF0, 0x1D6454: 0x1D8254}
# tables the code reads in other ways in the two programs (the help bar: the US one measures and places its line, the
# Japanese one lays it out in a kanji box; the stages' titles, the battle prep's header): (US table, Japanese table),
# paired entry by entry
# (US table, Japanese table, entries (None: to the first that isn't a string in both), copies of the US table the
# port reads instead: tools\xl\items_xbe.py's .xlitem, weapons_xbe.py's .xlweap)
TABLES = [(0x221610, 0x223910, 0x30, ()), (0x2374A8, 0x2397C8, None, ()),
          (0x237ED0, 0x23A590, 25, (0x5B2380,)),     # the items' names
          (0x237F38, 0x23A660, 25, (0x5B2480,)),     # the items' stats and effects
          (0x237FA0, 0x23A6C8, 130, (0x641C00,)),    # the weapons' names
          (0x237568, 0x239C28, 256, ()),             # the officers' and troops' names by name number
          (0x237508, 0x2397C8, 23, ()),              # the stages' short names (Rankings): the Japanese titles
          (0x237E10, 0x23A4D0, 46, ()),              # the officers' titles (Grand General ...)
          (0x2381A8, 0x23AAD8, 22, ())]              # the bodyguards' types, ranks and words (Soldier ... Elite)
# (US table, entry): the Japanese table's entry where they differ (the help lines: the US one has Select / Enter /
# Return twice, 0x2D and 0x2E; the Japanese one once, its Ranking / Exit line the US one's 0x2F)
TABLE_ENTRY = {(0x221610, 0x2E): 0x2D, (0x221610, 0x2F): 0x2E}
# the sound test's tracks (US, Japanese, 12 a track: its name, its title's two lines): the Japanese program names each
# track in Japanese (優勢, 好敵手 ...) and keeps the English titles; only the names' slots are swapped (the US names'
# strings are other texts' too: "March", "Rival" ...), track by track while the titles agree
MUSIC = (0x23D750, 0x240080, 12)
# the Database's words, slot by slot (only the slots: "0" ... are other texts' too): the forces (Other Wei Wu Shu), the
# digits, the space, "Unknown" (both years unknown) and "?" (one year): the Japanese program's その他勢力 魏 呉 蜀,
# ０ - ９, "　", 生没年不明, "　？　" (its table at 0x21BC24)
DATABASE = (0x219928, 0x21BC24, 17)


class Image:
    def __init__(self, x):
        self.x = x
        base = struct.unpack_from('<I', x, 0x104)[0]
        n, sh = struct.unpack_from('<II', x, 0x11C)
        self.secs = []
        for i in range(n):
            f, va, vs, ra, rs, na = struct.unpack_from('<6I', x, sh - base + 56 * i)
            name = x[na - base:na - base + 12].split(b'\0')[0].decode()
            self.secs.append((name, va, ra, rs))

    def off(self, va):
        for _, v, r, s in self.secs:
            if v <= va < v + s:
                return r + va - v
        return None

    def va(self, o):
        for _, v, r, s in self.secs:
            if r <= o < r + s:
                return v + o - r
        return None

    def sec(self, name):
        return next((v, r, s) for nm, v, r, s in self.secs if nm == name)

    def u32(self, va):
        o = self.off(va)
        return struct.unpack_from('<I', self.x, o)[0] if o is not None else None

    def cstr(self, va):
        o = self.off(va) if va is not None else None
        if o is None:
            return None
        e = self.x.find(b'\0', o)
        return self.x[o:e] if 0 <= e - o <= 2000 else None


def us_string(I, va):
    b = I.cstr(va)
    if not b or I.x[I.off(va) - 1] != 0 or not all(c in (9, 10, 27) or 32 <= c < 127 for c in b):
        return None
    return b


def jp_string(I, va):
    b = I.cstr(va)
    if not b:
        return None
    try:
        t = b.decode('cp932')
    except UnicodeDecodeError:
        return None
    return b if any(ord(ch) > 0x3000 for ch in t) else None


def code_map(U, J):
    """{US data address: the Japanese program's}, from the instructions both programs share"""
    from capstone import Cs, CS_ARCH_X86, CS_MODE_32
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    HEX = re.compile(r'0x[0-9a-f]+')

    def norm(s):
        return HEX.sub(lambda m: 'A' if int(m.group(), 16) >= DATA_LO else m.group(), s)
    uv, ur, un = U.sec('.text')
    jv, jr, jn = J.sec('.text')
    K = 16
    cnt, pos = collections.Counter(), {}
    for o in range(jr, jr + jn - K):
        c = J.x[o:o + K]
        cnt[c] += 1
        pos[c] = o
    votes = collections.defaultdict(collections.Counter)
    delta, o = None, ur
    while o < ur + un:
        c = U.x[o:o + K]
        if cnt.get(c) == 1:
            delta = pos[c] - o
        ins = next(md.disasm(U.x[o:o + 16], o - ur + uv), None)
        if ins is None:
            o += 1
            continue
        nums = [int(x, 16) for x in HEX.findall(ins.op_str)]
        if delta is not None and any(DATA_LO <= n < DATA_HI for n in nums):
            jo, found = o + delta, None
            for dd in [0] + [d for k in range(1, 25) for d in (-k, k)]:
                jj = next(md.disasm(J.x[jo + dd:jo + dd + 16], 0), None)
                if jj and jj.mnemonic == ins.mnemonic and norm(jj.op_str) == norm(ins.op_str):
                    a2 = next(md.disasm(U.x[o + ins.size:o + ins.size + 16], 0), None)
                    b2 = next(md.disasm(J.x[jo + dd + jj.size:jo + dd + jj.size + 16], 0), None)
                    if dd == 0 or (a2 and b2 and a2.mnemonic == b2.mnemonic):
                        found = jj
                        break
            if found is not None:
                jnums = [int(x, 16) for x in HEX.findall(found.op_str)]
                if len(jnums) == len(nums):
                    for a, b in zip(nums, jnums):
                        if DATA_LO <= a < DATA_HI:
                            votes[a][b] += 1
        o += ins.size
    return {a: c.most_common(1)[0][0] for a, c in votes.items()}


def pairs(us_xbe, jp_xbe):
    """(texts, slots, officers paired)"""
    U, J = Image(us_xbe), Image(jp_xbe)
    m = code_map(U, J)
    mj = set(m.values())
    tc, sc = {}, {}

    def put(d, k, pri, v):
        if k not in d or pri < d[k][0]:
            d[k] = (pri, v)

    def stride(I, a, isstr):
        for k in range(1, 17):
            v = I.u32(a + 4 * k)
            if v is not None and isstr(I, v):
                return 4 * k
        return None
    for ua, ja, n, copies in TABLES:
        for i in range(n or 256):
            p, q = U.u32(ua + 4 * i), J.u32(ja + 4 * TABLE_ENTRY.get((ua, i), i))
            b, jb = (us_string(U, p) if p else None), (jp_string(J, q) if q else None)
            if n and not b and p:   # (a table's entry may follow other data: "Elite" after float constants)
                c = U.cstr(p)
                b = c if c and all(ch in (9, 10, 27) or 32 <= ch < 127 for ch in c) else None
            if not b or not jb:
                if n:
                    continue
                break
            for a in (ua, *copies):
                if U.u32(a + 4 * i) == p:   # (a copy the port has: only where it holds the same string)
                    put(sc, a + 4 * i, -1, jb)
            put(tc, p, -1, jb)
    mu, mjp, step = MUSIC
    for i in range(64):
        tu, tj = U.u32(mu + step * i + 4), J.u32(mjp + step * i + 4)
        if not tu or not tj:
            break
        if U.cstr(tu) != J.cstr(tj) and i != 27:   # (27, the ending: its Japanese title 生路, the US one -CIRCUIT-)
            continue
        q = J.u32(mjp + step * i)
        jb = jp_string(J, q) if q else None
        if jb:
            put(sc, mu + step * i, -2, jb.rstrip(b'\t '))
    for ua, ja in sorted(m.items()):
        b, jb = us_string(U, ua), jp_string(J, ja)
        if b and jb:
            put(tc, ua, 0, jb)
            continue
        p, q = U.u32(ua), J.u32(ja)
        if p is None or q is None or not us_string(U, p) or not jp_string(J, q):
            continue
        su, sj = stride(U, ua, us_string), stride(J, ja, jp_string)
        same = su is not None and su == sj
        for i in range(600):
            a, c = ua + (su or 0) * i, ja + (sj or 0) * i
            if i and (a in m or c in mj):
                break
            p, q = U.u32(a), J.u32(c)
            if p is None or q is None:
                break
            b, jb = us_string(U, p), jp_string(J, q)
            if not b or not jb:
                break
            put(sc, a, 1 + i, jb)
            put(tc, p, 1 + i, jb)
            if not same:
                break
    # the officer records, by record (their names: the Database, the select screens, the battle's)
    n_off = 0
    at = J.x.find(b'\0' + '趙雲'.encode('cp932') + b'\0')
    jname = J.va(at + 1) if at >= 0 else None
    ref = J.x.find(struct.pack('<I', jname)) if jname else -1
    jrec = J.va(ref) - 4 if ref >= 0 and J.va(ref) else None
    if jrec is not None:
        for i in range(400):
            ua, ja = US_OFFICERS + OFFICER_US * i, jrec + OFFICER_JP * i
            if U.u32(ua) != J.u32(ja):
                break
            p, q = U.u32(ua + 4), J.u32(ja + 4)
            b, jb = (us_string(U, p) if p else None), (jp_string(J, q) if q else None)
            if b and jb:
                put(tc, p, 0, jb)
                n_off += 1
    # the US program's own two-language tables (English and Japanese pointers by turns: the force names ...): exact
    for _, v, r, s in U.secs:
        if not (DATA_LO <= v < DATA_HI):
            continue
        for start in (v, v + 4):   # (pairs at 8-byte steps from either dword: runs of 3 or more)
            run = []
            for a in range(start, v + s - 8, 8):
                p, q = U.u32(a), U.u32(a + 4)
                if p and q and us_string(U, p) and jp_string(U, q):
                    run.append((p, q))
                    continue
                if len(run) >= 3:
                    for p, q in run:
                        put(tc, p, -1, U.cstr(q))
                run = []
    # the officers' names stay English in their records and tables (the Database's index sorts by their first
    # letters: Japanese there left it empty, the user 17 Nov): drawn and filled in in Japanese (texts) only
    names = set()
    for i in range(400):
        p = U.u32(US_OFFICERS + OFFICER_US * i + 4)
        if not p or not us_string(U, p):
            break
        names.add(p)
    for k in list(sc):
        if U.u32(k) in names:
            del sc[k]
    du, dj, dn = DATABASE   # (after the names: "Wei", "3", "9" are officer records' strings too)
    for i in range(dn):
        q = J.u32(dj + 4 * i)
        jb = J.cstr(q) if q else None
        if jb and U.u32(du + 4 * i):
            put(sc, du + 4 * i, -2, jb)
    texts = {k: v for k, (p, v) in tc.items()}
    for us, jp in TEXTS_BY_PLACE.items():
        texts.setdefault(us, J.cstr(jp))
    slots = {k: v for k, (p, v) in sc.items()}
    for d, text_of in ((texts, U.cstr), (slots, lambda k: U.cstr(U.u32(k)))):
        for k in list(d):
            b = text_of(k)
            if b in NOT_PAIRED:
                del d[k]
            elif b in BY_HAND:
                d[k] = BY_HAND[b].encode('cp932')
    return texts, slots, n_off


# The Japanese program's readings (furigana): the officers' and troops' names' readings follow the names in its name
# table (number + 256), the items' and the weapons' are tables of their own right after theirs
READINGS = [(0x239C28, 0x239C28 + 4 * 256, 256), (0x23A590, 0x23A5F8, 25), (0x23A6C8, 0x23A8D0, 130)]


def readings(jp_xbe):
    """{a name in Shift-JIS: its reading in Shift-JIS} from the Japanese program's tables"""
    J = Image(jp_xbe)
    out = {}
    for names, reads, n in READINGS:
        for i in range(n):
            a, b = J.cstr(J.u32(names + 4 * i)), J.cstr(J.u32(reads + 4 * i))
            if a and b and jp_string(J, J.u32(names + 4 * i)) and a not in out:
                out[a] = b
    return out


def write_readings(path, d):
    """"JPRD", u32 n, n x {u8 name length, name, u8 reading length, reading} (src/game/lang_german.cpp Readings)"""
    with open(path, 'wb') as f:
        f.write(b'JPRD' + struct.pack('<I', len(d)))
        for k in sorted(d):
            f.write(bytes([len(k)]) + k + bytes([len(d[k])]) + d[k])


def write(path, d):
    """"KRST", u32 n, n x {u32 va, u32 length, bytes} (src/game/lang_german.cpp ReadStrings)"""
    with open(path, 'wb') as f:
        f.write(b'KRST' + struct.pack('<I', len(d)))
        for va in sorted(d):
            f.write(struct.pack('<II', va, len(d[va])) + d[va])
