r"""XL's -CIRCUIT- celebration scripts for its seven Xtreme characters (src/game/xl_celebration.cpp), into xl\runan:
  celebrations.bin   'XLCE', u32 version 3, u32 first scene 0x20, u32 scene count 7, then per scene its three
                     variants: the script (0x1C4 bytes, the Xbox's layout: 11 shots, 10 cuts x 10 items, 2 zero
                     words) in the Xbox's numbering, then 11 u32: the XL-only shot each cut plays (0: none; PORTED)
                     then u32 n, n x {u32 XL item, u32 Xbox sector, u32 sectors}: converted XL models (NEEDS)
  oped.ovl           XLOV runs: the PORTED shots' XL OPED.BNS chunks at XL_SECTOR + their XL sector, the converted
                     models from ITEM_SECTOR

The Xbox's ending engine (0xF45A0) caps the scene at 0x20, the opening / staff roll's script, so the seven (scenes
0x20-0x26 by the ending table 0x23AE28) all play that one. XL keeps one script per character: oped.bin, the code
overlay in LINKOVL.BNS (XL disc), table at VA 0x65B490 (scene * 0x54C + (variant - 1) * 0x1C4).
Renumbering, checked against the 32 scenes both games share:
  - items (the cast and objects of each cut; item table XL VA 0x6689B0, Xbox 0x1E3EC0, {sector, sectors} in
    oped.bns): 0-39 the same characters (their skeletons match), XL 40-42 characters the Xbox lacks (dropped from their
    cut; the seven never use them), XL 43+ = Xbox - 2 (the models) up to XL's appended ones; none 183 -> 160.
  - shots (11 keys; see main): renumbered by pairs from the shared scenes; XL's own shots get the closest Xbox shot.
    py -3 make_celebrations.py [out dir]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch  # noqa: E402
LINKOVL = arch.xl_file('LINKOVL.BNS')
OPED = arch.xl_file('OPED.BNS')
XBE = os.path.join(arch.WORK, 'xl', 'default.xbe')

E = 0x1C4
XL_TABLE = 0x65B490
XBOX_TABLE = 0x1D8470          # (scene * 3 + variant - 1) * 0x1C4; the code adds 0x1D82AC + (scene * 3 + variant) * E
FIRST, COUNT = 0x20, 7
XL_NONE, XBOX_NONE = 183, 160
XL_SECTOR = 0x10000   # an XL OPED.BNS chunk at XL sector s is served at Xbox sector XL_SECTOR + s (oped.ovl)

# XL-only shots the port plays itself (src/game/xl_celebration.cpp, notes/xl_celeb_cut*.md): XL shot -> (cut, the
# neutral Xbox key written in its place, XL OPED.BNS chunks (sector, sectors) it loads)
PORTED = {
    18: (3, 18, [(0x153E, 0x53)]),     # Lu Bu / Dong Zhuo v2/v3 (xl_celeb_c3.cpp)
    19: (3, 19, [(0x17EC, 0x34)]),     # Yuan Shao v2/v3
    20: (3, 20, [(0x174A, 0xA2)]),     # Meng Huo v2/v3: four camera parts
    28: (4, 0x11, [(0x14FA, 0x30)]),   # Lu Bu v2/v3
    29: (4, 0x11, [(0x1591, 0x90)]),   # Dong Zhuo v2/v3
    30: (4, 0x11, [(0x1621, 0xF0)]),   # Zhu Rong v2/v3
    31: (4, 0x11, [(0x1868, 0x80)]),   # Zhang Jiao's fire summoning, 16 chunks in XL sectors 0x1868-0x18E7
    38: (5, 38, [(0x152A, 0x14)]),     # Lu Bu / Yuan Shao v3 (xl_celeb_c5.cpp)
    40: (5, 40, [(0x1711, 0x39)]),     # Zhu Rong v2: four camera parts
    54: (7, 0x21, [(0x14C9, 0x31)]),   # Lu Bu: 4 chunks in 0x14C9-0x14F9
    55: (7, 0x21, [(0x1820, 0x48)]),   # Zhang Jiao and his brothers Zhang Liang and Zhang Bao, 4 chunks in 0x1820-0x1867
    68: (8, 0x21, [(0x19DB, 0x3B)]),   # Yuan Shao v3: mahjong (stage type 0x19)
    69: (8, 0x21, [(0x1A16, 0x3C)]),   # Yuan Shao v2: mahjong
    70: (8, 0x21, [(0x1A52, 0x24)]),   # Zhang Jiao v1: his brothers, the fire ring (class A), 4 chunks in 0x1A52-0x1A75
    71: (8, 0x21, [(0x1A76, 0x14)]),   # Zhang Jiao v2: three crystals (class B, pack 0x4E00), 4 chunks in 0x1A76-0x1A89
    72: (8, 0x21, [(0x1A8A, 0x42)]),   # ... six falling rocks with flames, 10 chunks in 0x1A8A-0x1ACB
    78: (9, 78, [(0x18E8, 0x75)]),     # the fireworks finale (every variant 3): 10 chunks in 0x18E8-0x195C
    86: (10, 86, [(0x19B5, 0x26)]),    # ... and its last shot: 3 chunks in 0x19B5-0x19DA
}
# XL models a ported shot needs that the Xbox lacks: converted by models/tmd2_convert.py into ITEM_DIR/xl_<n>.bin,
# served from Xbox sector ITEM_SECTOR on (oped.ovl); a shot whose models are missing stays substituted
NEEDS = {55: [164, 165], 70: [164, 165], 71: [164, 165], 72: [164, 165], 19: [178, 179, 180, 181], 20: [182], 29: [163], 40: [175, 176, 177],
         68: [166, 167, 168, 169], 69: [170, 171, 172, 173, 174]}
ITEM_DIR = os.path.join(arch.WORK, 'oped_items')
ITEM_SECTOR = 0x30000
# Yuan Shao's mahjong stage (type 0x19 = type 0x18 with XL's own model), served at Xbox sector STAGE19_SECTOR
STAGE19 = os.path.join(ITEM_DIR, 'stage19.bin')
STAGE19_SECTOR = 0x34000
# XL's fireworks texture packs (make_fireworks.py), served from FW_SECTOR when shots 78 / 86 are ported
FW_PACK = os.path.join(ITEM_DIR, 'fireworks_pack.bin')
FW_SECTOR = 0x38000
# shot 71's texture pack (XL OPED.BNS 0x4E00 x 0x35: three 128x256 crystals, a 64x64 sparkle; P8, one palette each),
# converted to an XFTX pack with make_fireworks.py's codec, served at Xbox sector C8_PACK_SECTOR (xl_celebration.cpp
# kPack71Sector / kPack71Sectors)
C8_PACK = os.path.join(ITEM_DIR, 'c8_pack71.bin')
C8_PACK_SECTOR = 0x36000
# XL's staff roll (make_xl_credits.py: XL's 14 pages re-cut into the Xbox credits block's 12 x 512x512 + 512x128
# layout, 0x628 sectors), served at Xbox sector CREDITS_SECTOR (xl_celebration.cpp kXlCreditsSector), past the fireworks
CREDITS_SECTOR = 0x3A000


def c8_pack71():
    from make_fireworks import read_sectors, xftx_pack, ps2_pal256_to_bgra
    L = read_sectors(OPED, 0x4E00, 0x35)
    n, = struct.unpack_from('<I', L, 0)
    entries = []
    for o16 in struct.unpack_from('<%dI' % n, L, 4):
        p = o16 * 16
        npal, psm = struct.unpack_from('<HH', L, p + 2); w, h = struct.unpack_from('<HH', L, p + 8)
        assert psm == 0x13, psm
        # the pixels' GIF IMAGE tag sits at +0x60 here (+0x70 in 0x4215)
        tag = 0x60 if struct.unpack_from('<H', L, p + 0x60)[0] == 0x8000 | (w * h // 16) else 0x70
        po = p + tag + 0x10; q = po + w * h
        pals = []
        for k in range(npal):
            assert L[q:q + 2] == b'\x40\x80', L[q:q + 16].hex()
            pals.append(ps2_pal256_to_bgra(L[q + 16:q + 16 + 0x400])); q += 0x410
        entries.append((w, h, L[po:po + w * h], pals))
    data = xftx_pack(entries)
    data += bytes(-len(data) % 2048)
    open(C8_PACK, 'wb').write(data)
    print('wrote', C8_PACK, len(data) // 2048, 'sectors (serve at 0x%X)' % C8_PACK_SECTOR)
    return data


def overlay(name):
    d = open(LINKOVL, 'rb').read()
    p = d.find(b'MWo3')
    while p >= 0:
        va, = struct.unpack_from('<I', d, p + 8)
        if d[p + 0x20:p + 0x40].split(b'\0')[0] == name:
            return d[p:], va
        p = d.find(b'MWo3', p + 1)
    raise SystemExit('no %s in %s' % (name, LINKOVL))


def xbe_reader(path):
    X = open(path, 'rb').read()
    base, = struct.unpack_from('<I', X, 0x104)
    nsec, sh = struct.unpack_from('<II', X, 0x11C)
    secs = [struct.unpack_from('<5I', X, sh - base + 56 * i)[1:] for i in range(nsec)]
    def rd(va, n):
        for v, vs, ra, rs in secs:
            if v <= va < v + rs: return X[ra + va - v:ra + va - v + n]
        raise KeyError(hex(va))
    return rd


def item(v):
    if v == XL_NONE: return XBOX_NONE
    if v < 40: return v
    if v < 43: return None
    if v - 2 >= XBOX_NONE: raise SystemExit('XL item %d has no Xbox counterpart' % v)
    return v - 2


def main(out):
    for sh, items in NEEDS.items():
        missing = [n for n in items if not os.path.exists(os.path.join(ITEM_DIR, 'xl_%d.bin' % n))]
        if missing:
            print('shot %d stays substituted: XL items %s not converted' % (sh, missing))
            PORTED.pop(sh, None)
    ovl, va = overlay(b'oped.bin')
    rd = xbe_reader(XBE)
    xl = lambda k: struct.unpack_from('<113I', ovl, XL_TABLE - va + k * E)
    xb = lambda k: struct.unpack_from('<113I', rd(XBOX_TABLE + k * E, E))
    # check the renumbering on the shared scenes (XL edited a few variant-3 casts: allow those)
    bad = sum(1 for k in range(96) for i in range(11, 111) if item(xl(k)[i]) != xb(k)[i])
    if bad > 12: raise SystemExit('item renumbering disagrees in %d places: wrong overlay?' % bad)
    # shots: key k (0-10) is cut k's shot (camera, motions; the engine's code picks by it), cut k >= 1 shows item
    # group k - 1; XL renumbered them (the shared scenes and the opening, XL scene 0x27 = Xbox 0x20, pair them) and
    # added shots of its own for the seven, which the Xbox has no code for: those take the Xbox shot of the same cut
    # whose cast shape (characters / models by slot) fits the group, the most used first
    pairs = {}
    for a, b in [(k, k) for k in range(96)] + [(0x27 * 3, 0x20 * 3), (0x27 * 3 + 1, 0x20 * 3 + 1)]:
        for i in range(11):
            c = pairs.setdefault(xl(a)[i], {})
            c[xb(b)[i]] = c.get(xb(b)[i], 0) + 1
    shot = {x: max(c, key=c.get) for x, c in pairs.items()}
    def shape(g):
        return tuple('C' if x < 41 or x in (128, 129) else 'M' for x in g if x != XBOX_NONE)
    used = {}   # (cut, Xbox shot) -> {shape: count}
    for k in range(98):
        e = xb(k)
        for c in range(11):
            g = shape(e[11 + 10 * (c - 1):21 + 10 * (c - 1)]) if c else ()
            d = used.setdefault((c, e[c]), {})
            d[g] = d.get(g, 0) + 1
    follows = {}   # (cut, Xbox shot) -> {shot of the cut before: count}
    for k in range(98):
        e = xb(k)
        for c in range(1, 11):
            d = follows.setdefault((c, e[c]), {})
            d[e[c - 1]] = d.get(e[c - 1], 0) + 1
    def substitute(c, x, g, prev):
        if x in shot and (c, shot[x]) in used:
            return shot[x], g
        want = shape(g)
        # a cut's song timing (lip-sync) assumes the shots before it: shots the Xbox plays after the same shot first
        after = [s for (cc, s) in used if cc == c and s != 67 and prev in follows.get((c, s), {})]
        fits = [(sum(d.values()), s) for (cc, s), d in used.items() if cc == c and want in d and s != 67 and
                (s in after or not after)]
        if fits:
            return max(fits)[1], g
        # no shot takes this shape: the most used shot of the cut and its most used shape, filled from the group's
        # characters and models in order (missing ones from that shot's own Xbox cast)
        n, s = max((sum(d.values()), s) for (cc, s), d in used.items() if cc == c and s != 67 and
                   (s in after or not after))
        target = max(used[(c, s)], key=used[(c, s)].get)
        chars = [x for x in g if x != XBOX_NONE and (x < 41 or x in (128, 129))]
        models = [x for x in g if x != XBOX_NONE and not (x < 41 or x in (128, 129))]
        own = next(xb(k)[11 + 10 * (c - 1):21 + 10 * (c - 1)] for k in range(98)
                   if xb(k)[c] == s and shape(xb(k)[11 + 10 * (c - 1):21 + 10 * (c - 1)]) == target)
        own_c = [x for x in own if x != XBOX_NONE and (x < 41 or x in (128, 129))]
        own_m = [x for x in own if x != XBOX_NONE and not (x < 41 or x in (128, 129))]
        out = []
        for t in target:
            src, alt = (chars, own_c) if t == 'C' else (models, own_m)
            out.append(src.pop(0) if src else alt[len(out) % len(alt)])
        print('  cut %d: XL shot %d -> Xbox shot %d, cast %s -> %s' % (c, x, s, list(want), out))
        return s, out + [XBOX_NONE] * (10 - len(out))
    blob = bytearray(b'XLCE' + struct.pack('<III', 3, FIRST, COUNT))
    for s in range(FIRST, FIRST + COUNT):
        for v in range(3):
            e = xl(s * 3 + v)
            groups = []
            for c in range(10):
                g = [item(x) for x in e[11 + 10 * c:21 + 10 * c]]
                g = [x for x in g if x is not None]
                groups.append(g + [XBOX_NONE] * (10 - len(g)))
            keys, own = [], [0] * 11
            for c in range(11):
                if c == 0:
                    keys.append(shot.get(e[0], e[0]))
                    continue
                if e[c] in PORTED and PORTED[e[c]][0] == c:
                    keys.append(PORTED[e[c]][1])
                    own[c] = e[c]
                    print('scene 0x%X variant %d cut %d: XL shot %d, ported' % (s, v + 1, c, e[c]))
                    continue
                k, g = substitute(c, e[c], groups[c - 1], keys[c - 1])
                if e[c] not in shot: print('scene 0x%X variant %d cut %d: XL-only shot %d -> %d' % (s, v + 1, c, e[c], k))
                keys.append(k)
                groups[c - 1] = list(g)
            if any(k not in [kk for (cc, kk) in used] for c, k in enumerate(keys) if not own[c]):
                raise SystemExit('unknown shot in %r' % keys)
            blob += struct.pack('<113I', *keys, *[x for g in groups for x in g], *e[111:])
            blob += struct.pack('<11I', *own)
    runs, table, at = [], [], ITEM_SECTOR
    for n in sorted({n for sh in PORTED for n in NEEDS.get(sh, [])}):
        data = open(os.path.join(ITEM_DIR, 'xl_%d.bin' % n), 'rb').read()
        data += bytes(-len(data) % 2048)
        table.append((n, at, len(data) // 2048))
        runs.append((at * 2048, data))
        at += len(data) // 2048
    if (68 in PORTED or 69 in PORTED) and os.path.exists(STAGE19):
        runs.append((STAGE19_SECTOR * 2048, open(STAGE19, 'rb').read()))
    if (78 in PORTED or 86 in PORTED) and os.path.exists(FW_PACK):
        runs.append((FW_SECTOR * 2048, open(FW_PACK, 'rb').read()))
    if 71 in PORTED:
        runs.append((C8_PACK_SECTOR * 2048, c8_pack71()))
    from make_xl_credits import build as xl_credits
    runs.append((CREDITS_SECTOR * 2048, xl_credits()[0]))
    blob += struct.pack('<I', len(table))
    for t in table: blob += struct.pack('<3I', *t)
    os.makedirs(out, exist_ok=True)
    p = os.path.join(out, 'celebrations.bin')
    open(p, 'wb').write(blob)
    print('wrote', p, len(blob), 'bytes')
    disc = open(OPED, 'rb')
    for sh, (c, key, chunks) in sorted(PORTED.items()):
        for sec, n in chunks:
            disc.seek(sec * 2048)
            runs.append(((XL_SECTOR + sec) * 2048, disc.read(n * 2048)))
    ovl = bytearray(b'XLOV' + struct.pack('<I', len(runs)))
    for at, data in runs: ovl += struct.pack('<QI', at, len(data)) + data
    p = os.path.join(out, 'oped.ovl')
    open(p, 'wb').write(ovl)
    print('wrote', p, len(runs), 'runs', len(ovl), 'bytes')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN)
