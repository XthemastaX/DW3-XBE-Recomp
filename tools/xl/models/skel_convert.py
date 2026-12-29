"""PS2 "PS2 " skeleton (78 nodes) -> XKMD skeleton (53 bones, slot table, slot matrices).

Findings this encodes (Lu Bu 144/231 vs Xbox 218, SSX 146/233 vs 220):
  - PS2 header: +0x10 u16 nodes, u16 bones; +0x14 i32 parent[nodes]; then i32[nodes] (unused, -1);
    then nodes x {rot xyz, scale xyz, trans xyz} (f32).  Nodes 0..bones-1 are the bones (same index as XKMD bone),
    nodes >= bones are helpers inserted between a bone and its parent.
  - Node matrix (row vectors, D3D style) = S * Rx(rx) * Ry(ry) * Rz(rz), translation in row 3; world = local * world(parent).
  - XKMD frame = PS2 frame conjugated by F = diag(1,-1,-1):  W_x = F W_ps2 F.  XKMD bone 0 is the identity
    (PS2 node 0 holds the pelvis height, XKMD moves it to bone 1).
  - XKMD bone record: u16 slot, u16 parent bone (0xFFFF root), scale3, euler3 (x,y,z, same matrix order), trans3;
    its slot matrix (slot table entry (bone,-1)) = that local matrix.  XKMD parent = nearest bone ancestor in PS2.
  - Pair slots (base, b): base 0 -> inv(W_b); base 11 -> W_11 * inv(W_b) (base-space -> bone space, inverse bind).
  - Precision: the PS2 export rounded translations to 0.001 and some angles; the Xbox file has the full-precision
    source, so a PS2-derived skeleton matches the Xbox one to ~1e-3 (translations) / ~1e-5..7e-3 (rotations),
    never 1e-5.
  - Xbox-only edits (not in the PS2 data): face bones 34-47,49,50 (children of head 11 except 48/51/52) get a
    uniform scale s = |t48_ps2| / |(0,-4.052,5.963)| and bone 48 (jaw) translation is set to that constant
    (Lu Bu s=1.275, SSX 1.070; FA face motion is shared, so this normalises the face rig); rigid face vertices are
    stored divided by s.  Lu Bu only: eye bones 45/46 x-scale 1.543 instead of s, head bone 11 local x +1.133.
    Bones 32/33 (weapon/hand attach points) use values not present in the PS2 file at all.
    The slot order (bone -> slot) differs per model and is not derivable from the PS2 file (source-tool order).
"""
import numpy as np, os, struct, sys

F = np.diag([1., -1., -1., 1.])
JAW_STD = np.array([0.0, -4.052, 5.963])  # Xbox bone 48 translation in every checked model (GUESS: all models)


def Rx(a): c, s = np.cos(a), np.sin(a); return np.array([[1, 0, 0], [0, c, s], [0, -s, c]])
def Ry(a): c, s = np.cos(a), np.sin(a); return np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
def Rz(a): c, s = np.cos(a), np.sin(a); return np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]])


def compose(rot, scale, trans):
    m = np.eye(4); m[:3, :3] = np.diag(scale) @ Rx(rot[0]) @ Ry(rot[1]) @ Rz(rot[2]); m[3, :3] = trans; return m


def decompose(m):
    """local 4x4 -> (scale3, euler3, trans3) with m[:3,:3] = S Rx Ry Rz (row scale)."""
    s = np.linalg.norm(m[:3, :3], axis=1); r = m[:3, :3] / s[:, None]
    # r = Rx(a) Ry(b) Rz(c): r[0] = Ry Rz row0 = (cb*cc, cb*sc, -sb)
    b = -np.arcsin(np.clip(r[0, 2], -1, 1))
    if abs(np.cos(b)) > 1e-6:
        c = np.arctan2(r[0, 1], r[0, 0]); a = np.arctan2(r[1, 2], r[2, 2])
    else:  # gimbal: fix c = 0
        c = 0.0; a = np.arctan2(-r[2, 1], r[1, 1])
    return s, np.array([a, b, c]), m[3, :3].copy()


def ps2_nodes(p):
    nn, nb = struct.unpack_from('<HH', p, 0x10)
    par = struct.unpack_from('<%di' % nn, p, 0x14)
    o = 0x14 + 8 * nn
    N = [struct.unpack_from('<9f', p, o + 36 * i) for i in range(nn)]
    return nn, nb, par, N


def ps2_worlds(p):
    nn, nb, par, N = ps2_nodes(p); W = {}
    def w(i):
        if i not in W:
            L = compose(N[i][0:3], N[i][3:6], N[i][6:9]); W[i] = L if par[i] < 0 else L @ w(par[i])
        return W[i]
    for i in range(nn): w(i)
    return W


def bone_parents(p):
    nn, nb, par, N = ps2_nodes(p); out = []
    for b in range(nb):
        q = par[b]
        while q >= nb: q = par[q]
        out.append(q)
    return out


def xbox_worlds_from_ps2(p, tweaks=None):
    """XKMD-frame world matrices of the bones (dict), local matrices (list) and parents.
    tweaks: None (pure PS2) or dict from xbox_tweaks()."""
    nn, nb, par, N = ps2_nodes(p)
    Wp = ps2_worlds(p); bp = bone_parents(p)
    Wx = {b: F @ Wp[b] @ F for b in range(nb)}; Wx[0] = np.eye(4)
    loc = [Wx[b] if bp[b] < 0 else Wx[b] @ np.linalg.inv(Wx[bp[b]]) for b in range(nb)]
    if tweaks:
        loc = [l.copy() for l in loc]
        for b, m in tweaks.get('override', {}).items(): loc[b] = m.copy()
        s = tweaks.get('face_scale')
        if s:
            for b in tweaks['face_bones']:
                sc = tweaks.get('face_scale_xyz', {}).get(b, (s, s, s))
                loc[b][:3, :3] = np.diag(sc) @ (loc[b][:3, :3] / np.linalg.norm(loc[b][:3, :3], axis=1)[:, None])
            loc[48][3, :3] = JAW_STD
        for b, d in tweaks.get('trans_add', {}).items(): loc[b][3, :3] += d
        Wx = {}
        for b in range(nb): Wx[b] = loc[b] if bp[b] < 0 else loc[b] @ Wx[bp[b]]
    return Wx, loc, bp


def face_scale(p):
    nn, nb, par, N = ps2_nodes(p)
    return float(np.linalg.norm(N[48][6:9]) / np.linalg.norm(JAW_STD))


FACE_BONES = list(range(34, 48)) + [49, 50]


def xbox_tweaks(p, ref_xkm=None, ref_ps2=None):
    """The Xbox-only skeleton edits. Face scale from the PS2 jaw; with a reference (normal character's Xbox XKMD
    and PS2 model) also copy the weapon attach bones 32/33, the per-axis face scales and the head offset."""
    t = {'face_scale': face_scale(p), 'face_bones': FACE_BONES, 'override': {}, 'trans_add': {}, 'face_scale_xyz': {}}
    if ref_xkm is not None:
        B = xk_bones(ref_xkm)
        for b in (32, 33):
            t['override'][b] = compose(B[b][5:8], B[b][2:5], B[b][8:11])
        s_ref = B[34][2]
        for b in FACE_BONES:
            sc = np.array(B[b][2:5]) / s_ref
            if np.abs(sc - 1).max() > 1e-3: t['face_scale_xyz'][b] = tuple(sc * t['face_scale'])
        if ref_ps2 is not None:
            _, lref, _ = xbox_worlds_from_ps2(ref_ps2)
            d = np.array(B[11][8:11]) - lref[11][3, :3]
            if np.abs(d).max() > 1e-2: t['trans_add'][11] = d
    return t


def xk_bones(x):
    nb, ob = struct.unpack_from('<2I', x, 0x38)
    return [struct.unpack_from('<2H9f', x, ob + 40 * i) for i in range(nb)]


def xk_slots(x):
    ns, om = struct.unpack_from('<2I', x, 0x30)
    st = [struct.unpack_from('<hh', x, om + ns * 64 + 4 * i) for i in range(ns)]
    M = np.frombuffer(x[om:om + ns * 64], np.float32).reshape(ns, 4, 4).astype(float)
    return st, M


def build_skeleton(p, slot_order, pairs, tweaks=None):
    """bones records, slot table, slot matrices for an XKMD.
    slot_order: list of 53 bones (slot k -> bone); pairs: list of (base, bone) after them."""
    Wx, loc, bp = xbox_worlds_from_ps2(p, tweaks)
    slot_of = {b: k for k, b in enumerate(slot_order)}
    bones = []
    for b in range(len(loc)):
        s, e, t = decompose(loc[b]) if b else (np.ones(3), np.zeros(3), np.zeros(3))
        bones.append((slot_of[b], bp[b] & 0xFFFF, *s, *e, *t))
    table = [(b, -1) for b in slot_order] + list(pairs)
    mats = [loc[b] for b in slot_order]
    for a, b in pairs:
        mats.append(Wx[a] @ np.linalg.inv(Wx[b]))
    return bones, table, np.array(mats), Wx


def compare(p, x, tweaks=None, verbose=True):
    """Build from PS2 with the reference's slot order/pairs and diff against the reference XKMD."""
    B = xk_bones(x); st, M = xk_slots(x)
    order = [s[0] for s in st[:len(B)]]; pairs = st[len(B):]
    bones, table, mats, Wx = build_skeleton(p, order, pairs, tweaks)
    worst = []
    for b in range(len(B)):
        Lx = compose(B[b][5:8], B[b][2:5], B[b][8:11]); Lc = compose(bones[b][5:8], bones[b][2:5], bones[b][8:11])
        worst.append((np.abs(Lx[:3, :3] - Lc[:3, :3]).max(), np.abs(Lx[3, :3] - Lc[3, :3]).max(), B[b][:2] == bones[b][:2]))
    em = np.abs(mats - M).max(axis=(1, 2))
    if verbose:
        for b, (r, t, ok) in enumerate(worst):
            flag = '' if (r < 1e-2 and t < 2e-3 and ok) else '  <--'
            print('bone %2d rot %.1e trans %.1e slot/parent %s%s' % (b, r, t, 'ok' if ok else 'DIFF', flag))
        print('slot matrices: max err %.2e, >1e-2: %s' % (em.max(), [k for k in range(len(em)) if em[k] > 1e-2]))
    return worst, em


if __name__ == '__main__':
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); import arch
    X, L = arch.xbox(), arch.xl()
    for name, xn, ln in (('Lu Bu', 218, 144), ('SSX', 220, 146)):
        x = X.get(xn); p = L.get(ln)
        print('=====', name, 'pure PS2')
        w, em = compare(p, x, None, verbose=False)
        print(' rot max %.1e trans max %.1e (all bones)' % (max(a for a, _, _ in w), max(b for _, b, _ in w)))
        print('=====', name, 'with Xbox tweaks (face scale from jaw; 32/33, eye scale, head offset from the reference)')
        compare(p, x, xbox_tweaks(p, x, p))
