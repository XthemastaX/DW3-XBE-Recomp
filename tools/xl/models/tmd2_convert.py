r"""XL (PS2) OPED.BNS model item (texture block + "TMD2" model) -> Xbox oped.bns item (header + "XFTX" + "XKMD0020").

For the ending celebrations: lets the PC port load XL-only props / extras (XL items 163-182, e.g. 164 / 165,
Zhang Jiao's brothers Zhang Liang and Zhang Bao in his ending) in place of an Xbox item.

    py -3 tmd2_convert.py validate [XL item ...]      convert XL items that have an Xbox twin and diff them (default:
                                                     a spread of 43..162); renders PNGs to the scratchpad
    py -3 tmd2_convert.py convert XL_ITEM OUT.bin [--png OUT.png]
    py -3 tmd2_convert.py build                       XL 164, 165 -> <work folder>\oped_items\xl_164.bin / xl_165.bin

Item containers (both 2 KB-sector aligned in their .BNS, table {sector, sectors} per item):
  XL:   u32 1, u32 model offset / 16, 8 bytes 0; texture block: u32 1 (pictures), u32 1 (palettes), at 0x20 a picture
        header {u16 0, u16 1, u16 psm (0x13 = PSMT8), u16 0, u16 w, u16 h, u16 w*h/16, u16 0x40, u32 ?, u32 pixel offset
        (0x90), ...}, GS upload packet, w*h index bytes at 0x90, a 16-byte GIF tag, 256 x RGBA palette (CSM1 order)
        ending exactly at the model; then "TMD20061" / "TMD20060".  Other layouts (several pictures / palettes, seen
        in XL 41, 67, 134, 140, 147, ...) are refused.
  Xbox: u32 1, u32 XKMD offset / 0x80, 0 to 0x80; XFTX (make_costume_tex.xftx: exact for the 160 twins checked);
        XKMD right after; zero padding to 2048.

TMD2 (offsets in 16-byte units; all values already in the Xbox frame: no F conjugation needed):
  +0x08 size/16, +0x0C ? (0x6400, copied nowhere), +0x10 {nodes, at}, {0, at}, {0, at}, {inverse binds, at},
  {palettes, at}, {packets, at}, {opaque packets, first}, {alpha packets, first}, +0x50 bbox min xyz1, max xyz1.
  node (0x30): scale3, i16 parent, i16 blend partner (-1 none), rot3 (S Rx Ry Rz, as XKMD bones), pad, trans3, 1.0.
     The node values are the Xbox XKMD bone records' values (same euler / translation), parent = XKMD parent.
  inverse bind: 4x4 float = inv(world(bone)) of the bone a palette names.
  palette (16 bytes): u16 inverse-bind index[4], u16 bone[4] (unused entries 0 / 0).
  packet entry: u32 qword offset, u16 qwords, u16 palette, u16 kind, u16 bone, u32 0.  VIF: UNPACK V4-32 GIF tag
     (NLOOP, PRIM 3 list / 4 strip, +0x40 ABE in alpha packets), V2-32 ST, V4-8 RGBA (0x80 = 1.0), then
     kind 0: V3-32 n positions, n normals, in bone space (rigid);
     kind 2: V4-32 (position in bone space, w = weight of that bone; 1 - w goes to its blend partner), V3-32 normals (bone space);
     kind 4: V3-32 n model-space positions, n normals, V4-32 weights for the palette's 4 bones (sum 1).
Xbox XKMD made from it, mirroring the Xbox OPED twins: bones = nodes; slots 0..n-1 = (b, -1) local matrices, then
  (b, b) / (b, partner) pairs of the kind-2 batches (W_b inv(W_partner)), then (0, x) pairs of the kind-4 batches
  (the TMD2 inverse bind of x, else inv(W_x)); groups FVF 0x152 rigid / 0x156 one weight / 0x15A three weights;
  every batch one indexed strip (prim 6, the Xbox OPED models only use strips; packet strips are joined with
  degenerate triangles, lists become 3-index strips); vertex colour BGRA = PS2 RGB as is, alpha doubled (0x80 -> 0xFF;
  checked: Xbox 157 keeps XL 160's 0xAA grey); batches: kind 0 -> g0 base bone; kind 2 -> g1 base bone, slots (b,b),(b,partner), weight w;
  kind 4 -> g2 base 0, one batch per triangle bone set (palette order, up to 4 bones; fewer padded with (0,0)),
  3 weights stored, the 4th slot gets 1 - their sum (as the Xbox twins' 4-bone batches show).
"""
import os, sys, struct, argparse
import numpy as np
from collections import OrderedDict, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.dirname(HERE))
from vif import walk
import skel_convert as sc
import arch  # noqa: E402

SCRATCH = arch.WORK   # validate's PNGs
XL_BNS = arch.xl_file('OPED.BNS')
XB_BNS = os.path.join(arch.XBOX, 'media', 'oped.bns')
XL_OVL = os.path.join(arch.WORK, 'xl_oped_ovl.bin')     # LINKOVL oped.bin overlay, VA 0x5D3800 at file 0
OUT_DIR = os.path.join(arch.WORK, 'oped_items')
PER_TRIANGLE = True   # kind-4 batches per triangle bone set (matches every TMD20061 twin exactly); False: per packet.
                      # Neither reproduces the Xbox grouping of the TMD20060 skinned twins (XL 84-121), which put a
                      # 4-bone palette's triangles in one 4-bone batch: same triangles and weights, other batching.
FVF = {0: (0x152, 36), 1: (0x156, 40), 2: (0x15A, 48)}


# ------------------------------------------------------------------------------------------------ item tables
def xl_table():
    if not os.path.exists(XL_OVL):   # LINKOVL.BNS's oped.bin overlay (make_celebrations.overlay)
        import make_celebrations
        os.makedirs(os.path.dirname(XL_OVL), exist_ok=True)
        ovl = make_celebrations.overlay(b'oped.bin')[0]
        open(XL_OVL, 'wb').write(ovl)
    ov = open(XL_OVL, 'rb').read()
    return [struct.unpack_from('<II', ov, 0x6689B0 - 0x5D3800 + 8 * i) for i in range(183)]


def xbox_table():
    """item table at Xbox VA 0x1E3EC0 (160 x {sector, sectors}), read from default.xbe's section headers"""
    x = open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read()
    base, = struct.unpack_from('<I', x, 0x104); n, sv = struct.unpack_from('<II', x, 0x11C)
    for i in range(n):
        fl, va, vsz, raw, rsz = struct.unpack_from('<IIIII', x, sv - base + i * 56)
        if va <= 0x1E3EC0 < va + rsz:
            o = raw + 0x1E3EC0 - va
            return [struct.unpack_from('<II', x, o + 8 * k) for k in range(160)]
    raise RuntimeError('table not found')


def read_item(path, table, n):
    s, c = table[n]
    with open(path, 'rb') as f:
        f.seek(s * 2048); return f.read(c * 2048)


def xbox_twin(n):
    """Xbox item with the same model as XL item n, or None (notes/xl_celebrations.md)"""
    if 43 <= n <= 156: return n - 2
    if 158 <= n <= 162: return n - 3
    return None


# ------------------------------------------------------------------------------------------------ XL item parts
def parse_xl_item(d):
    """-> (textures [(psm, w, h, pixel bytes, palette bytes or None)], parts [bytes]).
    Header: u32 (1, or 2 with a second model), u32 part offsets / 16 (model first, then e.g. a 2nd TMD2, TOD2, NUNO),
    0 ended, padded to 16.  Texture block right after it: u32 n, u32 entry offsets / 16 (from the block), each entry
    {u16 0, u16 1, u16 psm, u16 0, u16 w, u16 h, ...} with its pixels at +0x70 and (PSMT8) a 16-byte GIF tag and a
    256-colour CLUT (CSM1 order) after them; PSMCT24 (XL 130) has 3-byte RGB pixels and no CLUT."""
    offs = []; o = 4
    while True:
        v = struct.unpack_from('<I', d, o)[0]; o += 4
        if not v: break
        offs.append(v * 16)
    tb = (o + 15) & ~15
    n = struct.unpack_from('<I', d, tb)[0]
    eoffs = struct.unpack_from('<%dI' % n, d, tb + 4)
    texs = []
    for eo in eoffs:
        e = tb + 16 * eo
        _, _, psm, _, w, h = struct.unpack_from('<6H', d, e)
        po = e + 0x70
        if psm == 0x13:
            texs.append((psm, w, h, d[po:po + w * h], d[po + w * h + 0x10:po + w * h + 0x410]))
        elif psm == 0x01:
            texs.append((psm, w, h, d[po:po + 3 * w * h], None))
        else:
            raise NotImplementedError('psm %#x' % psm)
    parts = []
    for i, po in enumerate(offs):
        if i + 1 < len(offs): q = offs[i + 1]
        elif d[po:po + 4] in (b'TMD2', b'TOD2'): q = po + struct.unpack_from('<I', d, po + 8)[0] * 16
        else:
            q = len(d)
            while q > po and not any(d[q - 16:q]): q -= 16
        parts.append(d[po:q])
    assert parts[0][:7] == b'TMD2006', parts[0][:8]
    return texs, parts


def split_xl_item(d):
    """single-texture item -> (w, h, linear index bytes, palette bytes (CSM1 order, RGBA), TMD2 bytes)"""
    texs, parts = parse_xl_item(d)
    psm, w, h, pix, pal = texs[0]
    return w, h, pix, pal, parts[0]


def xftx_from(w, h, pix, pal):
    from make_costume_tex import xftx
    return xftx(w, h, pix, [pal])


def xftx_multi(texs):
    """XFTX with one entry per XL texture (PSMT8 -> fmt 0x0B P8 + its palette, as make_costume_tex.xftx; PSMCT24 ->
    fmt 7 32-bit Morton-swizzled BGRA, alpha 0xFF, rows flipped). Header: magic, total, count, entry offsets; each entry's own
    offsets are relative to the entry."""
    if len(texs) == 1 and texs[0][0] == 0x13:
        return xftx_from(*texs[0][1:])            # the single-texture path, byte for byte as before
    from make_costume_tex import xftx, order
    ents = []
    for psm, w, h, pix, pal in texs:
        if psm == 0x13:
            if w & (w - 1) or h & (h - 1):
                # Non-power-of-two picture (XL 145/146: 169 x 169, UVs 0..1 over it): nearest-resampled to the next
                # powers of two. (The Xbox twins 143/144 instead read it with a 172-byte row stride into the top-left of
                # 256 x 256, which shears the image: not copied.)
                W2, H2 = 1 << (w - 1).bit_length(), 1 << (h - 1).bit_length()
                a = np.frombuffer(pix, np.uint8).reshape(h, w)
                pix = a[(np.arange(H2) * h) // H2][:, (np.arange(W2) * w) // W2].tobytes(); w, h = W2, H2
            ents.append(xftx(w, h, pix, [pal])[0x80:])
        else:
            a = np.frombuffer(pix, np.uint8).reshape(h, w, 3)[::-1].reshape(-1, 3)   # stored bottom-up (Xbox 128 = XL 130 flipped)
            bgra = np.c_[a[:, 2], a[:, 1], a[:, 0], np.full(len(a), 255, np.uint8)]
            sw = bgra[np.array(order(w, h))].tobytes()
            hd = struct.pack('<HHB3xBBBBI', w, h, 7, 0, 0x20, 1, 0, 0x80)
            ents.append(hd + bytes(0x80 - len(hd)) + sw)
    assert 0x10 + 4 * len(ents) <= 0x80
    offs = []; o = 0x80
    for e in ents: offs.append(o); o += len(e)
    head = b'XFTX0010' + struct.pack('<II', o, len(ents)) + struct.pack('<%dI' % len(offs), *offs)
    return head + bytes(0x80 - len(head)) + b''.join(ents)


# ------------------------------------------------------------------------------------------------ TMD2
def tmd2_parse(t):
    u = lambda o: struct.unpack_from('<I', t, o)[0]
    H = [u(o) for o in range(8, 0x50, 4)]
    nn, onode = H[2], H[3]
    nodes = []
    for i in range(nn):
        o = onode * 16 + 0x30 * i
        s = struct.unpack_from('<3f', t, o); par, partner = struct.unpack_from('<hh', t, o + 12)
        r = struct.unpack_from('<3f', t, o + 16); tr = struct.unpack_from('<3f', t, o + 32)
        nodes.append(dict(scale=s, par=par, partner=partner, rot=r, trans=tr))
    nib, oib = H[8], H[9]
    IB = np.frombuffer(t[oib * 16:oib * 16 + 64 * nib], np.float32).reshape(nib, 4, 4).astype(float)
    npal, opal = H[10], H[11]
    pals = [struct.unpack_from('<8H', t, opal * 16 + 16 * i) for i in range(npal)]
    npk, opk = H[12], H[13]
    nop, op0, nal, al0 = H[14:18]
    pk = []
    for i in range(npk):
        o, c, x, k, b, z = struct.unpack_from('<IHHHHI', t, opk * 16 + 16 * i)
        assert k in (0, 2, 4), k
        pk.append(dict(off=o, nq=c, pal=x, kind=k, bone=b, alpha=al0 <= i < al0 + nal, tex=z >> 16))   # +0xE: texture
    bbox = struct.unpack_from('<3f', t, 0x50) + struct.unpack_from('<3f', t, 0x60)
    return dict(H=H, nodes=nodes, IB=IB, pals=pals, packets=pk, bbox=bbox)


def packet_decode(t, p):
    U = [(int(op[1], 16), op[2], op[4]) for op in walk(t, p['off'] * 16, (p['off'] + p['nq']) * 16) if op[0] == 'UNPACK']
    gif = struct.unpack_from('<Q', t, U[0][2])[0]
    n = gif & 0x7FFF; prim = (gif >> 47) & 0x7FF
    f = lambda k, c: np.frombuffer(t[U[k][2]:U[k][2] + 4 * U[k][1] * c], np.float32).reshape(U[k][1], c).astype(float)
    st = f(1, 2); col = np.frombuffer(t[U[2][2]:U[2][2] + 4 * n], np.uint8).reshape(n, 4)
    assert U[1][1] == n and U[2][1] == n
    if p['kind'] == 0:
        a = f(3, 3); pos, nrm, w = a[:n], a[n:], None
    elif p['kind'] == 2:
        a = f(3, 4); pos, w = a[:, :3], a[:, 3]; nrm = f(4, 3)
    else:
        a = f(3, 3); pos, nrm = a[:n], a[n:]; w = f(4, 4)
    assert len(pos) == n and len(nrm) == n
    return dict(n=n, prim=prim, st=st, col=col, pos=pos, nrm=nrm, w=w)


def node_worlds(nodes):
    loc = [sc.compose(n['rot'], n['scale'], n['trans']) for n in nodes]
    W = {}
    for i, n in enumerate(nodes):
        W[i] = loc[i] if n['par'] < 0 else loc[i] @ W[n['par']]
    return loc, W


def strips_of(prim, n):
    """index sequences (strips) for one packet: GS strip -> one strip, GS list -> one 3-index strip per triangle"""
    if prim & 7 == 4: return [list(range(n))]
    assert prim & 7 == 3, prim
    return [[i, i + 1, i + 2] for i in range(0, n - 2, 3)]


def join_strips(seqs):
    """one D3D strip for several strips: degenerate joins, padded so each part starts on an even triangle (keeps
    every triangle's winding as in the source)"""
    out = []
    for s in seqs:
        if out:
            out += [out[-1], s[0]]
            if len(out) % 2: out.append(s[0])
        out += s
    return out


# ------------------------------------------------------------------------------------------------ conversion
def tmd2_to_xkmd(t, verbose=False):
    T = tmd2_parse(t); nodes = T['nodes']; nb = len(nodes)
    loc, W = node_worlds(nodes)
    ibone = {}
    for p in T['pals']:
        for j in range(4):
            if p[j] or p[4 + j]: ibone.setdefault(p[4 + j], p[j])
    # ---- per packet: batch key and vertices
    batches = OrderedDict()   # key -> list of (strip index lists, vertex records)
    nb4 = 0
    for p in T['packets']:
        D = packet_decode(t, p)
        alpha = bool(p['alpha']); flat = not D['prim'] & 0x10   # GS PRIM TME clear: untextured
        tx = p['tex']                                            # texture entry (Xbox batch +6)
        col = [bytes((int(c[2]), int(c[1]), int(c[0]), min(255, 2 * int(c[3])))) for c in D["col"]]   # RGB as is, alpha 0x80 -> 0xFF
        if p['kind'] == 0:
            key = (alpha, 0, p['bone'], (p['bone'],), flat, tx)
            vs = [(D['pos'][i], D['nrm'][i], (), col[i], D['st'][i]) for i in range(D['n'])]
            batches.setdefault(key, []).append((strips_of(D['prim'], D['n']), vs))
        elif p['kind'] == 2:
            b = p['bone']; q = nodes[b]['partner']
            assert q >= 0, ('kind-2 packet on a node without blend partner', b)
            key = (alpha, 1, b, (b, q), flat, tx)
            vs = [(D["pos"][i], D["nrm"][i], (D["w"][i],), col[i], D["st"][i]) for i in range(D["n"])]
            batches.setdefault(key, []).append((strips_of(D['prim'], D['n']), vs))
        else:
            # As the Xbox twins: one batch per triangle bone set (the palette bones with weight in any of its 3
            # vertices, palette order, up to 4); runs of strip triangles with the same set stay one strip.
            pb = T['pals'][p['pal']][4:]
            Wv = D['w']
            def tri_key(i0):
                used = []
                for j in range(4):
                    if (Wv[i0:i0 + 3, j] > 1e-6).any() and pb[j] not in used: used.append(pb[j])
                return tuple(used)
            tri_key_packet = tuple(pb[j] for j in range(4) if (Wv[:, j] > 1e-6).any())
            for s in strips_of(D['prim'], D['n']):
                runs = []
                for k in range(len(s) - 2):
                    key_ = tri_key(s[k]) if PER_TRIANGLE else tri_key_packet
                    if runs and runs[-1][0] == key_: runs[-1][2] = k
                    else: runs.append([key_, k, k])
                for used, k0, k1 in runs:
                    if len(used) == 4:
                        nb4 += 1
                    seq = list(s[k0:k1 + 3]); seq = [seq[0]] + seq if k0 % 2 else seq   # keep source winding
                    key = (alpha, 2, 0, used, flat, tx)
                    vs = []
                    for i in range(D['n']):
                        ws = [0.0] * 4
                        for j in range(4):
                            if pb[j] in used: ws[used.index(pb[j])] += Wv[i][j]
                        sm = sum(ws) or 1.0
                        vs.append((D['pos'][i], D['nrm'][i], tuple(w_ / sm for w_ in ws[:3]), col[i], D['st'][i]))
                    batches.setdefault(key, []).append(([seq], vs))
    # ---- slots
    table = [(b, -1) for b in range(nb)]; mats = list(loc)
    slot = {}
    def add_slot(a, b):
        if (a, b) not in slot:
            slot[(a, b)] = len(table); table.append((a, b))
            if a == 0 and b in ibone and ibone[b] < len(T['IB']): m = T['IB'][ibone[b]]
            else: m = W[a] @ np.linalg.inv(W[b])
            mats.append(m)
        return slot[(a, b)]
    keys = sorted(batches, key=lambda k: (k[0], k[1]))          # opaque first, by group, packet order kept
    for k in keys:
        if k[1] == 1: add_slot(k[2], k[3][0]); add_slot(k[2], k[3][1])
    for k in keys:
        if k[1] == 2:
            for b in k[3]: add_slot(0, b)
    if any(k[1] == 2 for k in keys): add_slot(0, 0)
    # ---- vertex / index buffers
    vb = {0: bytearray(), 1: bytearray(), 2: bytearray()}; nv = {0: 0, 1: 0, 2: 0}; ibs = {0: [], 1: [], 2: []}
    brecs = []; allpos = []
    for k in keys:
        alpha, g, base, bones, flat, tx = k
        uniq = OrderedDict(); seqs = []
        for strips, vs in batches[k]:
            ids = {}
            for s in strips:
                for i in s:
                    if i in ids: continue
                    pos, nrm, ws, c, st = v = vs[i]
                    vk = (tuple(np.round(pos, 5)), tuple(np.round(nrm, 5)), tuple(np.round(ws, 6)), c, tuple(np.round(st, 6)))
                    if vk not in uniq: uniq[vk] = (len(uniq), v)
                    ids[i] = uniq[vk][0]
            seqs += [[ids[i] for i in s] for s in strips]
        first = nv[g]
        for _, (i, (pos, nrm, ws, c, st)) in uniq.items():
            nn_ = np.asarray(nrm, float); nn_ = nn_ / max(np.linalg.norm(nn_), 1e-12)
            vb[g] += struct.pack('<3f', *pos) + struct.pack('<%df' % len(ws), *ws) + struct.pack('<3f', *nn_) + c + \
                struct.pack('<2f', *st)
            Wb = W[base] if g != 2 else np.eye(4)
            allpos.append((np.r_[pos, 1] @ Wb)[:3])
        nv[g] += len(uniq)
        strip = [first + i for i in join_strips(seqs)]
        start = len(ibs[g]); ibs[g] += strip
        brecs.append((k, (6, min(strip), len(strip), start, len(strip) - 2)))
    for g in (0, 1, 2): assert nv[g] < 65536
    # ---- layout (as xkmd_convert / the Xbox OPED twins)
    ng = max(k[1] for k in keys) + 1        # the Xbox twins stop at the last used group (rigid props: 1 group)
    n_op = sum(1 for k, _ in brecs if not k[0]); n_al = len(brecs) - n_op
    offs_at = 0x5C + ng * 0x34; offs_end = offs_at + 4 * len(brecs)
    omat = (offs_end + 15) & ~15
    oslot = omat + 64 * len(mats); obone = oslot + 4 * len(table); obatch = obone + 40 * nb
    bbytes = []; o = obatch; boffs = []
    for k, rec in brecs:
        alpha, g, base, bones, flat, tx = k
        flags = (0 if flat else 0x4000) | (g << 1) | (0x8000 if alpha else 0)   # 0x4000: textured (from the 2 Xbox batches without it)
        if g == 0: sl = [0, 0, 0, 0]; cnt = 0
        elif g == 1: sl = [slot[(base, bones[0])], slot[(base, bones[1])], 0, 0]; cnt = 1
        else: sl = [slot[(0, b)] for b in bones] + [slot[(0, 0)]] * (4 - len(bones)); cnt = 2
        hdr = struct.pack('<4H', base, flags, 0xFFFF, tx) + struct.pack('<4H', *sl) + struct.pack('<II', g, 1)   # +0x10: group
        boffs.append(o); bbytes.append(hdr + struct.pack('<5I', *rec)); o += len(hdr) + 20
    oib = o; ib_off = {}; ibdata = bytearray()
    for g in (0, 1, 2):
        ib_off[g] = oib + len(ibdata); ibdata += struct.pack('<%dH' % len(ibs[g]), *ibs[g])
    ovb = (oib + len(ibdata) + 3) & ~3
    vb_off = {}; vbdata = bytearray()
    for g in (0, 1, 2):
        vb_off[g] = ovb + len(vbdata); vbdata += vb[g]
    total = ovb + len(vbdata)
    out = bytearray(b'XKMD0020') + struct.pack('<II', total, offs_end) + bytes(8) + struct.pack('<6f', *T['bbox'])
    out += struct.pack('<4I', len(mats), omat, nb, obone) + struct.pack('<4I', 0, obatch, 0, obatch)
    out += struct.pack('<3I', ng, n_op, n_al)
    for g in range(ng):
        fvf, stride = FVF[g]
        out += struct.pack('<13I', fvf, stride, nv[g], vb_off[g], 1, 0, 0, 101, len(ibs[g]), ib_off[g], 1, 0, 0)
    out += struct.pack('<%dI' % len(boffs), *boffs)
    out += bytes(omat - len(out))
    for m in mats: out += np.asarray(m, np.float32).tobytes()
    for a, b in table: out += struct.pack('<hh', a, b)
    for b, n in enumerate(nodes):
        out += struct.pack('<2H9f', b, n['par'] & 0xFFFF, *n['scale'], *n['rot'], *n['trans'])
    for bb in bbytes: out += bb
    out += ibdata; out += bytes(ovb - len(out)); out += vbdata
    assert len(out) == total
    if verbose:
        print('  XKMD: bones %d, slots %d, verts %s, indices %s, batches %d + %d alpha (%d four-bone), %d bytes'
              % (nb, len(mats), nv, {g: len(ibs[g]) for g in ibs}, n_op, n_al, nb4, total))
    return bytes(out)


def convert(xl_item_bytes, verbose=False):
    """XL OPED.BNS item bytes -> Xbox oped.bns item bytes: u32 1, part offsets / 0x80 (0 ended) to 0x80, XFTX, then
    the parts each 0x80 aligned (TMD2 -> XKMD; TOD2 / NUNO / others copied: TOD2 and NUNO are the Xbox's format,
    checked on XL 67 / Xbox 65), zero padded to 2048."""
    texs, parts = parse_xl_item(xl_item_bytes)
    tex = xftx_multi(texs)
    assert len(tex) % 0x80 == 0
    body = [tmd2_to_xkmd(pt, verbose) if pt[:4] == b'TMD2' else pt for pt in parts]
    offs = []; o = 0x80 + len(tex); data = bytearray()
    for b_ in body:
        pad = -len(b_) % 0x80 if len(body) > 1 else 0
        offs.append(o // 0x80); data += b_ + bytes(pad); o += len(b_) + pad
    head = struct.pack('<%dI' % (1 + len(offs)), 1, *offs); head += bytes(0x80 - len(head))
    out = head + tex + bytes(data)
    return out + bytes(-len(out) % 2048)


def xbox_parts(e):
    """Xbox item -> (XFTX bytes, [part bytes]) (XKMD / TOD2 cut to their size fields)"""
    offs = []; o = 4
    while o < 0x80:
        v = struct.unpack_from('<I', e, o)[0]; o += 4
        if not v: break
        offs.append(v * 0x80)
    parts = []
    for i, po in enumerate(offs):
        q = offs[i + 1] if i + 1 < len(offs) else len(e)
        if e[po:po + 4] == b'XKMD': q = po + struct.unpack_from('<I', e, po + 8)[0]
        elif e[po:po + 4] == b'TOD2': q = po + struct.unpack_from('<I', e, po + 8)[0] * 16
        else:
            while q > po and not any(e[q - 16:q]): q -= 16
        parts.append(e[po:q])
    return e[0x80:offs[0]], parts


def convert_parts(c):
    return xbox_parts(c)[1]


def split_xbox_item(e):
    t, parts = xbox_parts(e)
    return t, parts[0]


# ------------------------------------------------------------------------------------------------ checks
def xkmd_batches(x):
    """[(header u16 x4, slots u16 x4, flags blend bits, group index, (prim, minIndex, nIndices, start, nPrims) list)].
    Batch +2 flags: 0x8000 alpha pass, 0x4000 textured (GS TME), bits 1-2 blend type (0 rigid, 1 one weight, 2 three weights);
    batch +0x10 = vertex group index (Xbox 64 lists its groups as 0x156, 0x152, 0x15A: there the two differ)."""
    from xkmd import parse
    R = parse(x, False); out = []
    for bo, h, ext, recs in R['batches']:
        out.append((h, struct.unpack_from('<4H', x, bo + 8), (h[1] >> 1) & 3, struct.unpack_from('<I', x, bo + 16)[0], recs))
    return R, out


def xkmd_tris2(x):
    """model-space triangles (P 3x3, UV 3x2, palette) of an XKMD, strips or lists, group from the batch flags"""
    from xkv import verts
    from render import xkmd_worlds
    R, B = xkmd_batches(x); V = verts(x, R); W = xkmd_worlds(x); out = []
    for h, sl, cnt, g, recs in B:
        G = V[g]; Wb = W[h[0]]
        for prim, mn, nv, start, pc in recs:
            ib = G['ib']
            tri = [ib[start + i:start + i + 3] for i in range(pc)] if prim == 6 else [ib[start + 3 * i:start + 3 * i + 3] for i in range(pc)]
            for t_ in tri:
                if len(set(t_.tolist())) < 3: continue
                P = np.c_[G['pos'][t_], np.ones(3)] @ Wb
                out.append((P[:, :3], G['uv'][t_], h[3]))   # OPED: batch +6 = XFTX entry
    return out


def xkmd_vertex_infl(x):
    """per drawn vertex: (model pos, uv, {bone: weight}, batch alpha) using the slot table (pairs -> their 2nd bone)"""
    from xkv import verts
    from render import xkmd_worlds
    R, B = xkmd_batches(x); V = verts(x, R); W = xkmd_worlds(x)
    st, M = sc.xk_slots(x)
    out = []
    for h, sl, cnt, g, recs in B:
        G = V[g]; nw = G['w'].shape[1]
        for prim, mn, n_, start, pc in recs:
            idx = sorted(set(G['ib'][start:start + pc + 2].tolist()))
            for i in idx:
                pm = (np.r_[G['pos'][i], 1] @ W[h[0]])[:3]
                if nw == 0: inf = {h[0]: 1.0}
                else:      # stored weights, the next slot gets 1 - their sum (g2: 3 stored, 4 slots)
                    ws = list(G['w'][i][:nw]); ws.append(1 - sum(ws)); inf = defaultdict(float)
                    for s, w_ in zip(sl[:nw + 1], ws):
                        if abs(w_) > 1e-6: inf[st[s][1] if st[s][1] >= 0 else st[s][0]] += w_
                    inf = dict(inf)
                out.append((pm, G['uv'][i], inf, bool(h[1] & 0x8000)))
    return out


def compare(xl_n, xb_n, d, e, png=None):
    """print a report of converted XL item d vs Xbox item e; returns dict of pass/fail flags"""
    from xkmd import parse
    from scipy.spatial import cKDTree
    c = convert(d); res = {}
    ct, ck = split_xbox_item(c); xt, xk = split_xbox_item(e)
    print('XL %d -> Xbox %d' % (xl_n, xb_n))
    print('  item: size %d (Xbox %d), header %s (Xbox %s)' % (len(c), len(e), struct.unpack_from('<II', c), struct.unpack_from('<II', e)))
    hp = lambda x: [v for v in struct.unpack_from('<32I', x, 0)]
    res['header'] = c[:8] == e[:8] and sum(map(bool, hp(c))) == sum(map(bool, hp(e)))   # later part offsets shift with XKMD size
    # texture
    res['texture'] = ct == xt
    if ct == xt: print('  XFTX: byte-identical (%d bytes)' % len(ct))
    else:
        a, b = np.frombuffer(ct, np.uint8), np.frombuffer(xt, np.uint8); m = min(len(a), len(b))
        ra, rb = xftx_rgb(ct), xftx_rgb(xt)
        same = len(ra) == len(rb) and all(p.shape == q.shape for p, q in zip(ra, rb))
        print('  XFTX: DIFFERENT: entries %d/%d, sizes %d/%d, bytes equal %.4f, decoded RGB max diff %s'
              % (len(ra), len(rb), len(ct), len(xt), (a[:m] == b[:m]).mean(),
                 max(int(np.abs(p.astype(int) - q.astype(int)).max()) for p, q in zip(ra, rb)) if same else 'shape differs'))
    n_ent = struct.unpack_from('<I', ct, 0xC)[0]
    if n_ent > 1 or ct[0x84] != 0x0B:
        print('  XFTX entries: %s' % [struct.unpack_from('<HHB', ct, o) for o in struct.unpack_from('<%dI' % n_ent, ct, 0x10)])
    # parts after the model
    pc, px = convert_parts(c), xbox_parts(e)[1]
    res['parts'] = len(pc) == len(px) and all(a_[:4] == b_[:4] for a_, b_ in zip(pc, px))
    for i, (a_, b_) in enumerate(zip(pc[1:], px[1:]), 1):
        if a_[:4] == b'XKMD':
            ta_, tb_ = xkmd_tris2(a_), xkmd_tris2(b_)
            ok = len(ta_) == len(tb_) and sc.xk_bones(a_) and len(sc.xk_bones(a_)) == len(sc.xk_bones(b_))
            print('  part %d XKMD: %d / %d bytes, bones %d / %d, triangles %d / %d, bbox ours %s Xbox %s' % (
                i, len(a_), len(b_), len(sc.xk_bones(a_)), len(sc.xk_bones(b_)), len(ta_), len(tb_),
                np.round(struct.unpack_from('<6f', a_, 0x18), 3), np.round(struct.unpack_from('<6f', b_, 0x18), 3)))
        else:
            fa, fb = np.frombuffer(a_[:len(b_)], np.uint8), np.frombuffer(b_[:len(a_)], np.uint8)
            ok = len(a_) == len(b_)
            print('  part %d %s: %d / %d bytes, identical %s, bytes equal %.4f' % (i, a_[:4], len(a_), len(b_), a_ == b_, (fa == fb).mean()))
        res['parts'] = res['parts'] and bool(ok)
    if len(pc) != len(px): print('  parts: ours %s, Xbox %s' % ([q[:4] for q in pc], [q[:4] for q in px]))
    # skeleton
    Bc, Bx = sc.xk_bones(ck), sc.xk_bones(xk)
    res['bones'] = len(Bc) == len(Bx)
    if res['bones']:
        par = all(a[1] == b[1] for a, b in zip(Bc, Bx))
        dv = max(np.abs(np.array(a[2:]) - np.array(b[2:])).max() for a, b in zip(Bc, Bx))
        dm = max(np.abs(sc.compose(a[5:8], a[2:5], a[8:11]) - sc.compose(b[5:8], b[2:5], b[8:11])).max() for a, b in zip(Bc, Bx))
        res['bones'] = par and dm < 1e-3
        print('  bones: %d, parents %s, max local-matrix diff %.2e (raw scale/euler/trans fields: %.2e%s)'
              % (len(Bc), 'same' if par else 'DIFFER', dm, dv, ', other euler triple for the same rotation' if dv > 1e-3 > dm else ''))
    else: print('  bones: %d vs %d  <-- DIFFER' % (len(Bc), len(Bx)))
    stc, Mc = sc.xk_slots(ck); stx, Mx = sc.xk_slots(xk)
    common = [s for s in stc if s in stx]
    em = max([np.abs(Mc[stc.index(s)] - Mx[stx.index(s)]).max() for s in common] or [0])
    print('  slots: %d (Xbox %d), same pairs %d, only ours %s, only Xbox %s, max matrix diff on common %.2e'
          % (len(stc), len(stx), len(common), [s for s in stc if s not in stx][:8], [s for s in stx if s not in stc][:8], em))
    res['slots'] = set(stc) == set(stx) and em < 2e-2
    # batches / groups
    Rc, Rx = parse(ck, False), parse(xk, False)
    def hconst(x, R):
        u = lambda o: struct.unpack_from('<I', x, o)[0]
        return (x[0x10:0x18], u(0x40), u(0x48), u(0x44) == u(0x4C) == u(R['offs_at']), u(0x50),
                sorted((g[0], g[1], g[4:8], g[10:13]) for g in R['grps']))
    res['xkmd header'] = hconst(ck, Rc) == hconst(xk, Rx)
    if not res['xkmd header']: print('  XKMD header constants differ: ours %s Xbox %s' % (hconst(ck, Rc), hconst(xk, Rx)))
    def bsum(x):
        R_, B_ = xkmd_batches(x); st_, _ = sc.xk_slots(x); out = defaultdict(int)
        for h, sl, cnt, g, recs in B_:
            nw = {0x152: 0, 0x156: 1, 0x15A: 3}[R_['grps'][g][0]]
            bones = (h[0],) if nw == 0 else tuple(sorted({st_[s][1] for s in sl[:nw + 1]} - ({0} if nw == 3 else set())))
            out[(bool(h[1] & 0x8000), nw, bones, bool(h[1] & 0x4000), h[3])] += recs[0][4]
        return out
    bc, bx = bsum(ck), bsum(xk)
    print('  groups (FVF, stride, verts, indices): ours %s' % [(hex(g[0]), g[1], g[2], g[8]) for g in Rc['grps']])
    print('                                        Xbox %s' % [(hex(g[0]), g[1], g[2], g[8]) for g in Rx['grps']])
    print('  batches: ours %d opaque + %d alpha, Xbox %d + %d; (alpha, weights, bones, textured, texture) keys same: %d, only ours %d, only Xbox %d'
          % (Rc['a'], Rc['b'], Rx['a'], Rx['b'], len(set(bc) & set(bx)), len(set(bc) - set(bx)), len(set(bx) - set(bc))))
    if set(bc) ^ set(bx):
        print('    only ours:', sorted(set(bc) - set(bx))[:10]); print('    only Xbox:', sorted(set(bx) - set(bc))[:10])
    res['batches'] = set(bc) == set(bx)
    print('  bbox: ours %s Xbox %s' % (np.round(struct.unpack_from('<6f', ck, 0x18), 3), np.round(struct.unpack_from('<6f', xk, 0x18), 3)))
    from xkv import verts
    from collections import Counter
    cols = lambda x, R: Counter(bytes(c).hex() for v in verts(x, R) for c in v['col'])
    cc, cx = cols(ck, Rc), cols(xk, Rx)
    near = lambda A, B: all(any(max(abs(a - b) for a, b in zip(bytes.fromhex(u), bytes.fromhex(v))) <= 2 for v in B) for u in A)
    res['colours'] = near(cc, cx) and near(cx, cc)       # within 2 per channel (Xbox rounds a few 1 LSB differently)
    print('  vertex colours (BGRA): ours %s, Xbox %s' % (dict(cc.most_common(3)), dict(cx.most_common(3))))
    # triangles (model space)
    ta = [q for q in xkmd_tris2(ck) if np.linalg.norm(np.cross(q[0][1] - q[0][0], q[0][2] - q[0][0])) > 1e-8]
    tb = [q for q in xkmd_tris2(xk) if np.linalg.norm(np.cross(q[0][1] - q[0][0], q[0][2] - q[0][0])) > 1e-8]
    def match(ta, tb, tol=0.02):
        T_ = cKDTree(np.array([q[0].mean(0) for q in tb])); ok = 0; uvbad = 0
        for P, UV, pal in ta:
            _, ii = T_.query(P.mean(0), k=min(4, len(tb)))
            for i in np.atleast_1d(ii):
                Q, U2, _ = tb[i]; D = np.linalg.norm(P[:, None] - Q[None], axis=2); perm = D.argmin(1)
                if D[np.arange(3), perm].max() < tol and len(set(perm)) == 3:
                    ok += 1; uvbad += np.abs(UV - U2[perm]).max() > 1e-3; break
        return ok, uvbad
    ok_a, uvb = match(ta, tb); ok_b, _ = match(tb, ta)
    print('  triangles (non-degenerate): ours %d, Xbox %d; ours found in Xbox %d, Xbox found in ours %d, UV diff > 1e-3: %d'
          % (len(ta), len(tb), ok_a, ok_b, uvb))
    res['geometry'] = ok_a == len(ta) and ok_b == len(tb) and uvb == 0
    # vertex weights
    va, vx = xkmd_vertex_infl(ck), xkmd_vertex_infl(xk)
    Tx = cKDTree(np.array([np.r_[v[0], 10 * v[1]] for v in vx]))   # uv within ~2e-3 (half a texel)
    wd = []; miss = 0
    for p_, uv, inf, al in va:
        cand = Tx.query_ball_point(np.r_[p_, 10 * uv], 0.02)      # coincident vertices may differ per batch
        if not cand: miss += 1; continue
        wd.append(min(max(abs(inf.get(b, 0) - vx[i][2].get(b, 0)) for b in set(inf) | set(vx[i][2])) for i in cand))
    wd = np.array(wd)
    print('  vertices (unique per batch): ours %d, Xbox %d; matched by position+uv %d; bone-weight diff max %.3f, >0.01: %d'
          % (len(va), len(vx), len(wd), wd.max() if len(wd) else 0, int((wd > 0.01).sum())))
    res['weights'] = miss == 0 and (wd <= 0.01).all()
    if png: render_pair(ck, ct, xk, xt, png)
    print('  ' + ', '.join('%s %s' % (k, 'ok' if v else 'DIFF') for k, v in res.items()))
    return res


def xftx_rgb(tx):
    """every XFTX entry as an h x w x 3 RGB array (P8 with its first palette, or 32-bit fmt 7)"""
    from make_costume_tex import order
    n = struct.unpack_from('<I', tx, 0xC)[0]; out = []
    for eo in struct.unpack_from('<%dI' % n, tx, 0x10):
        w, h, fmt = struct.unpack_from('<HHB', tx, eo); npal = tx[eo + 0xB]; po = struct.unpack_from('<I', tx, eo + 0xC)[0]
        idx = np.array(order(w, h))
        if fmt == 7:
            px = np.zeros((w * h, 4), np.uint8); px[idx] = np.frombuffer(tx[eo + po:eo + po + 4 * w * h], np.uint8).reshape(-1, 4)
            out.append(px[:, [2, 1, 0]].reshape(h, w, 3))
        else:
            lin = np.zeros(w * h, np.uint8); lin[idx] = np.frombuffer(tx[eo + po:eo + po + w * h], np.uint8)
            pal = np.frombuffer(tx[eo + struct.unpack_from('<I', tx, eo + 0x10)[0]:][:1024], np.uint8).reshape(256, 4)
            out.append(pal[:, [2, 1, 0]][lin].reshape(h, w, 3))
    return out


def render_png(pairs, path, size=360):
    """pairs: list of (label, xkmd, xftx); one row of front + side views per model"""
    from render import render
    from PIL import Image, ImageDraw
    rows = []
    for label, xk, tx in pairs:
        tex = [rgb[(np.arange(512) * rgb.shape[0]) // 512][:, (np.arange(256) * rgb.shape[1]) // 256]
               for rgb in xftx_rgb(tx)]      # render() samples a 256 x 512 sheet; one per entry (batch +6)
        tris = xkmd_tris2(xk)
        P = np.concatenate([q[0] for q in tris]); lo, hi = P.min(0), P.max(0); c = (lo + hi) / 2
        half = max(hi - lo) / 2 * 1.08 + 1e-3
        ims = [render(tris, tex, yaw, c, half, half, size / (2 * half)) for yaw in (0, 90, 180)]
        im = Image.fromarray(np.hstack(ims)); ImageDraw.Draw(im).text((4, 4), label, fill=(255, 255, 0))
        rows.append(im)
    W_ = max(r.width for r in rows); out = Image.new('RGB', (W_, sum(r.height for r in rows)))
    y = 0
    for r in rows: out.paste(r, (0, y)); y += r.height
    out.save(path)


def render_pair(ck, ct, xk, xt, path):
    render_png([('converted XL', ck, ct), ('Xbox twin', xk, xt)], path)


DEFAULT_VALIDATE = [43, 45, 65, 68, 84, 100, 122, 128, 131, 144, 156, 158, 160]
# the XL-only items the ported celebrations need (make_celebrations.NEEDS), and Yuan Shao's mahjong stage model: XL
# OPED.BNS sectors 0x2CCD x 0x1F, a bare TMD2 (stage type 0x19's model chunk), as a bare XKMD
BUILD_ITEMS = range(163, 183)
STAGE19 = (0x2CCD, 0x1F)


def build(png=False):
    """every converted file make_celebrations.py serves, into OUT_DIR (xl_163.bin .. xl_182.bin, stage19.bin)"""
    os.makedirs(OUT_DIR, exist_ok=True)
    LT = xl_table()
    for n in BUILD_ITEMS:
        c = convert(read_item(XL_BNS, LT, n))
        p = os.path.join(OUT_DIR, 'xl_%d.bin' % n); open(p, 'wb').write(c)
        if png:
            ct, ck = split_xbox_item(c)
            render_png([('XL %d converted' % n, ck, ct)], os.path.join(OUT_DIR, 'xl_%d.png' % n))
    with open(XL_BNS, 'rb') as f:
        f.seek(STAGE19[0] * 2048); k = tmd2_to_xkmd(f.read(STAGE19[1] * 2048))
    open(os.path.join(OUT_DIR, 'stage19.bin'), 'wb').write(k + bytes(-len(k) % 2048))
    print('%s: xl_%d..%d.bin, stage19.bin' % (OUT_DIR, BUILD_ITEMS[0], BUILD_ITEMS[-1]))


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['validate', 'convert', 'build'])
    ap.add_argument('args', nargs='*')
    ap.add_argument('--png')
    a = ap.parse_args()
    LT = xl_table()
    if a.cmd == 'validate':
        XT = xbox_table(); items = [int(v) for v in a.args] or DEFAULT_VALIDATE
        summary = []
        for n in items:
            bn = xbox_twin(n)
            if bn is None: print('XL %d: no Xbox twin (twins: XL 43-156, 158-162)' % n); continue
            try:
                r = compare(n, bn, read_item(XL_BNS, LT, n), read_item(XB_BNS, XT, bn),
                            png=os.path.join(SCRATCH, 'tmd2_val_%d_vs_%d.png' % (n, bn)))
                summary.append((n, bn, r))
            except NotImplementedError as ex:
                print('XL %d: skipped (%s)' % (n, ex))
            print()
        print('summary:')
        for n, bn, r in summary:
            print('  XL %3d / Xbox %3d: %s' % (n, bn, ', '.join(k for k, v in r.items() if not v) or 'all ok'))
    elif a.cmd == 'convert':
        n, out = int(a.args[0]), a.args[1]
        c = convert(read_item(XL_BNS, LT, n), verbose=True); open(out, 'wb').write(c)
        print('wrote %s (%d bytes, %d sectors)' % (out, len(c), len(c) // 2048))
        if a.png:
            ct, ck = split_xbox_item(c); render_png([('XL %d converted' % n, ck, ct)], a.png)
    else:
        build(png=bool(a.png))
