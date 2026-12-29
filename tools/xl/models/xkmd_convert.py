"""PS2 "PS2 " character model (+ its .INI skeleton with --ini: REQUIRED when the skeleton differs from the row's .INI) (DW3 / XL LINKDAT2) -> Xbox XKMD0020.

    py -3 xkmd_convert.py <xl_model_no> <xl_tm3_no> <out.xkm> [--ref XBOX_XKM_NO] [--lift XL_REF_MODEL_NO]

--ref   normal character's Xbox XKMD (linkdataUS number): weapon attach bones 32/33 and the slot order are copied.
--lift  reproduce the Xbox's Lu Bu-only face edits: face vertices raised by the head-bone difference measured
        between the reference PS2 model (this XL number) and --ref, plus its per-axis face-bone scales.
Geometry: bones, inverse binds and vertices all come from the PS2 nodes (see skel_convert.py); the face rig is
normalised as on the Xbox (face scale from the jaw).  Triangles are emitted as indexed lists (prim 5, oriented so
cross(e1, e2) . vertex normal > 0, like the Xbox's lists), one batch per (vertex group, bone set, palette, alpha).
"""
import numpy as np, os, struct, sys, argparse
from collections import OrderedDict, defaultdict
import skel_convert as sc
from ps2v import parse_ps2

F3 = np.diag([1., -1., -1.])
FACE = set(range(34, 51))
FVF = {0: (0x152, 36), 1: (0x156, 40), 2: (0x15A, 48)}


def tm3_alpha(tm3):
    """(pix 512x256 idx, [alpha arrays per palette, 256]) from a tm3, for the per-triangle alpha test."""
    from tx2 import tm3_decode
    w, h, pix, pals = tm3_decode(tm3)
    if pix.shape[0] < 512: pix = np.vstack([pix, np.zeros((512 - pix.shape[0], 256), pix.dtype)])
    return pix, [p[:, 3] for p in pals]


def tri_has_alpha(uv, pix, alph):
    """any texel inside the UV triangle with alpha below opaque (PS2 0x80)"""
    xs, ys = uv[:, 0] * 256, uv[:, 1] * 512
    x0, x1 = int(np.floor(xs.min())), int(np.ceil(xs.max())); y0, y1 = int(np.floor(ys.min())), int(np.ceil(ys.max()))
    X, Y = np.meshgrid(np.arange(x0, max(x1, x0 + 1)) + 0.5, np.arange(y0, max(y1, y0 + 1)) + 0.5)
    d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
    if abs(d) < 1e-9:
        m = np.ones_like(X, bool)
    else:
        l0 = ((ys[1] - ys[2]) * (X - xs[2]) + (xs[2] - xs[1]) * (Y - ys[2])) / d
        l1 = ((ys[2] - ys[0]) * (X - xs[2]) + (xs[0] - xs[2]) * (Y - ys[2])) / d
        m = (l0 >= -0.01) & (l1 >= -0.01) & (1 - l0 - l1 >= -0.01)
        if not m.any(): m = np.zeros_like(X, bool); m[0, 0] = True
    tx = (X[m].astype(int)) % 256; ty = (Y[m].astype(int)) % 512
    return bool((alph[pix[ty, tx]] < 0x80).any())


def convert(p, tm3, ref_x=None, lift_ref_p=None, verbose=True):
    # ---------- skeleton
    tw = {'face_scale': sc.face_scale(p), 'face_bones': sc.FACE_BONES, 'override': {}, 'trans_add': {}, 'face_scale_xyz': {}}
    if ref_x is not None:
        B = sc.xk_bones(ref_x)
        for b in (32, 33): tw['override'][b] = sc.compose(B[b][5:8], B[b][2:5], B[b][8:11])
        if lift_ref_p is not None:
            full = sc.xbox_tweaks(lift_ref_p, ref_x, lift_ref_p)
            tw['trans_add'] = full['trans_add']
            s_ref = full['face_scale']
            tw['face_scale_xyz'] = {b: tuple(np.array(v) / s_ref * tw['face_scale']) for b, v in full['face_scale_xyz'].items()}
    Wfin, loc, bp = sc.xbox_worlds_from_ps2(p, tw)
    nb = len(loc)
    Wp = sc.ps2_worlds(p); Wf = {k: sc.F @ Wp[k] @ sc.F for k in Wp}
    shift = np.zeros(3)
    if 11 in tw['trans_add']:
        shift = Wfin[11][3, :3] - Wf[11][3, :3]          # face vertices follow the lengthened head bone
    # ---------- vertices and triangles (model space)
    pix, alphas = tm3_alpha(tm3)
    V = []          # (model pos, model normal, {bone: w}, st)
    T = []          # (i0, i1, i2, palette, alpha)
    for b in parse_ps2(p):
        cbp = (b['tex2raw'] >> 37) & 0x3FFF; pal = {0: 0, 4: 1, 8: 2, 12: 3}[cbp]
        ids = []
        for v in b['verts']:
            m = np.zeros(3); n = np.zeros(3); inf = OrderedDict()
            for a, pp, nn, w in v['infl']:
                node = a // 4
                m += (np.r_[F3 @ np.array(pp), w] @ Wf[node])[:3]
                n += (F3 @ np.array(nn)) @ Wf[node][:3, :3]
                inf[node] = inf.get(node, 0.0) + w
                if node in FACE: m += w * shift
            n /= max(np.linalg.norm(n), 1e-12)
            V.append((m, n, inf, np.array(v['st']), v['adc'] & 0x8000)); ids.append(len(V) - 1)
        tris = []
        if (b['prim'] & 7) == 4:
            for i in range(2, len(ids)):
                if not V[ids[i]][4]: tris.append((ids[i - 2], ids[i - 1], ids[i]))
        else:
            tris = [(ids[i], ids[i + 1], ids[i + 2]) for i in range(0, len(ids) - 2, 3)]
        for t in tris:
            P = np.array([V[k][0] for k in t]); N = sum(V[k][1] for k in t)
            if np.linalg.norm(np.cross(P[1] - P[0], P[2] - P[0])) < 1e-10: continue
            if np.cross(P[1] - P[0], P[2] - P[0]) @ N < 0: t = (t[0], t[2], t[1])
            uv = np.array([V[k][3] for k in t])
            T.append((t, pal, tri_has_alpha(uv, pix, alphas[pal])))
    # ---------- classify triangles into batches
    batches = OrderedDict(); dropped = 0
    for t, pal, alpha in T:
        bones = []
        for k in t:
            for bn in V[k][2]:
                if bn not in bones: bones.append(bn)
        single = all(len(V[k][2]) == 1 for k in t)
        if single and len(bones) == 1:
            key = (0, bones[0], (), pal, alpha)
        else:
            if len(bones) > 3:
                tot = defaultdict(float)
                for k in t:
                    for bn, w in V[k][2].items(): tot[bn] += w
                bones = sorted(bones, key=lambda bn: -tot[bn])[:3]; dropped += 1
            bones = sorted(bones)
            base = 11 if all(bn == 11 or bn in FACE for bn in bones) else 0
            g = 1 if len(bones) == 2 else 2
            if len(bones) == 1: bones = [bones[0], base if base != bones[0] else 0]; g = 1
            key = (g, base, tuple(bones), pal, alpha)
        batches.setdefault(key, []).append(t)
    # ---------- slots
    if ref_x is not None:
        st, _ = sc.xk_slots(ref_x); order = [s[0] for s in st[:nb]]
    else:
        order = list(range(nb))
    pairs = []
    for (g, base, bones, pal, alpha) in batches:
        for bn in bones:
            if (base, bn) not in pairs and g: pairs.append((base, bn))
    slot_index = {b: k for k, b in enumerate(order)}
    for k, pr in enumerate(pairs): slot_index[pr] = nb + k
    mats = [loc[b] for b in order] + [Wfin[a] @ np.linalg.inv(Wfin[b]) for a, b in pairs]
    table = [(b, -1) for b in order] + pairs
    # ---------- vertex buffers and index buffers
    keys = sorted(batches, key=lambda k: (k[4], k[0], k[1], k[3], k[2]))     # opaque first, then alpha
    vb = {0: bytearray(), 1: bytearray(), 2: bytearray()}; nv = {0: 0, 1: 0, 2: 0}
    ibs = {0: [], 1: [], 2: []}; brecs = []
    for key in keys:
        g, base, bones, pal, alpha = key
        Winv = np.linalg.inv(Wfin[base if g else base])
        remap = OrderedDict()
        for t in batches[key]:
            for k in t: remap.setdefault(k, None)
        first = nv[g]
        for k in remap:
            m, n, inf, st_, _ = V[k]
            lp = (np.r_[m, 1] @ Winv)[:3]
            R3 = Winv[:3, :3]; ln = n @ R3; ln /= max(np.linalg.norm(ln), 1e-12)
            if g == 0: wts = []
            else:
                tot = sum(inf.get(bn, 0) for bn in bones) or 1.0
                ws = [inf.get(bn, 0) / tot for bn in bones]
                wts = ws[:1] if g == 1 else ws[:3]
            vb[g] += struct.pack('<3f', *lp) + struct.pack('<%df' % len(wts), *wts) + struct.pack('<3f', *ln) + \
                b'\xff\xff\xff\xff' + struct.pack('<2f', *st_)
            remap[k] = nv[g]; nv[g] += 1
        start = len(ibs[g])
        for t in batches[key]: ibs[g] += [remap[k] for k in t]
        brecs.append((key, [(5, first, nv[g] - first, start, len(batches[key]))]))
    # ---------- layout
    ng = 3; n_op = sum(1 for k, _ in brecs if not k[4]); n_al = len(brecs) - n_op
    offs_at = 0x5C + ng * 0x34; offs_end = offs_at + 4 * len(brecs)
    omat = (offs_end + 15) & ~15
    oslot = omat + 64 * len(mats); obone = oslot + 4 * len(table); obatch = obone + 40 * nb
    bbytes = []; o = obatch; boffs = []
    for key, recs in brecs:
        g, base, bones, pal, alpha = key
        flags = 0x4000 | (g << 1) | (0x8000 if alpha else 0)
        sl = [slot_index[(base, bn)] for bn in bones] + [0] * (4 - len(bones)) if g else [0, 0, 0, 0]
        hdr = struct.pack('<4H', base if g else base, flags, 0xFFFF, pal << 8) + struct.pack('<4H', *sl) + \
            struct.pack('<II', (len(bones) - 1) if g else 0, len(recs))
        body = b''.join(struct.pack('<5I', *r) for r in recs)
        boffs.append(o); bbytes.append(hdr + body); o += len(hdr) + len(body)
    oib = o; ib_off = {}
    ibdata = bytearray()
    for g in (0, 1, 2):
        ib_off[g] = oib + len(ibdata); ibdata += struct.pack('<%dH' % len(ibs[g]), *ibs[g])
    ovb = (oib + len(ibdata) + 3) & ~3
    vb_off = {}; vbdata = bytearray()
    for g in (0, 1, 2):
        vb_off[g] = ovb + len(vbdata); vbdata += vb[g]
    total = ovb + len(vbdata)
    allp = np.array([v[0] for v in V])
    bbox = list(allp.min(0)) + list(allp.max(0))
    out = bytearray(b'XKMD0020') + struct.pack('<II', total, offs_end) + bytes(8) + struct.pack('<6f', *bbox)
    out += struct.pack('<4I', len(mats), omat, nb, obone) + struct.pack('<4I', 0, obatch, 0, obatch)
    out += struct.pack('<3I', ng, n_op, n_al)
    for g in (0, 1, 2):
        fvf, stride = FVF[g]
        out += struct.pack('<13I', fvf, stride, nv[g], vb_off[g], 1, 0, 0, 101, len(ibs[g]), ib_off[g], 1, 0, 0)
    out += struct.pack('<%dI' % len(boffs), *boffs)
    out += bytes(omat - len(out))
    for m in mats: out += np.asarray(m, np.float32).tobytes()
    for a, b in table: out += struct.pack('<hh', a, b)
    for b in range(nb):
        s, e, t = sc.decompose(loc[b]) if b else (np.ones(3), np.zeros(3), np.zeros(3))
        out += struct.pack('<2H9f', slot_index[b], bp[b] & 0xFFFF, *s, *e, *t)
    for bb in bbytes: out += bb
    out += ibdata; out += bytes(ovb - len(out)); out += vbdata
    assert len(out) == total and struct.unpack_from('<I', out, 0x68)[0] == vb_off[0]
    if verbose:
        print('verts', nv, 'indices', {g: len(ibs[g]) for g in ibs}, 'batches', n_op, '+', n_al, 'alpha',
              'slots', len(mats), 'tris', len(T), 'tris with >3 bones (reduced)', dropped, 'size', total)
    return bytes(out)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('model', type=int); ap.add_argument('tex', type=int); ap.add_argument('out')
    ap.add_argument('--ref', type=int); ap.add_argument('--lift', type=int)
    ap.add_argument('--ini', help='also write the matching .INI skeleton (the game animates from the .INI, model table +0x20)')
    a = ap.parse_args()
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); import arch
    X, L = arch.xbox(), arch.xl()
    data = convert(L.get(a.model), L.get(a.tex), X.get(a.ref) if a.ref else None, L.get(a.lift) if a.lift else None)
    open(a.out, 'wb').write(data); print('wrote', a.out)
    if a.ini:
        from make_ini import make_ini
        ini, s = make_ini(L.get(a.model)); open(a.ini, 'wb').write(ini); print('wrote', a.ini, 'face scale %.4f' % s)
