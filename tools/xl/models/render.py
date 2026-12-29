"""Software renderer for PS2 "PS2 " models and Xbox XKMD models (model space, Xbox frame), textured, flat-lit."""
import numpy as np, struct
from PIL import Image, ImageDraw
from ps2v import parse_ps2
from xkmd import parse
from xkv import verts
import skel_convert as sc

F3 = np.diag([1., -1., -1.])


def ps2_tris(p, shift=None):
    """triangles from a PS2 model: list of (P 3x3 model-space Xbox frame, UV 3x2, palette).
    shift(node) -> 3-vector added (weighted) to each influence of that node (for emulating Xbox edits)."""
    W = sc.ps2_worlds(p); Wf = {k: sc.F @ W[k] @ sc.F for k in W}
    out = []
    for b in parse_ps2(p):
        pal = (b['tex2raw'] >> 37) & 0x3FFF; pal = {0: 0, 4: 1, 8: 2, 12: 3}.get(pal, 0)
        strip = (b['prim'] & 7) == 4
        vs = []
        for v in b['verts']:
            q = np.zeros(3)
            for a, pp, n, w in v['infl']:
                node = a // 4
                q += (np.r_[F3 @ np.array(pp), w] @ Wf[node])[:3]
                if shift is not None: q += w * shift(node)
            vs.append((q, np.array(v['st']), v['adc'] & 0x8000))
        if strip:
            for i in range(2, len(vs)):
                if vs[i][2]: continue
                out.append((np.array([vs[i - 2][0], vs[i - 1][0], vs[i][0]]), np.array([vs[i - 2][1], vs[i - 1][1], vs[i][1]]), pal))
        else:
            for i in range(0, len(vs) - 2, 3):
                out.append((np.array([vs[i][0], vs[i + 1][0], vs[i + 2][0]]), np.array([vs[i][1], vs[i + 1][1], vs[i + 2][1]]), pal))
    return out


def xkmd_worlds(x):
    B = sc.xk_bones(x); st, M = sc.xk_slots(x)
    par = [b[1] if b[1] != 0xFFFF else -1 for b in B]; W = {}
    def w(i):
        if i not in W: W[i] = M[B[i][0]] if par[i] < 0 else M[B[i][0]] @ w(par[i])
        return W[i]
    for i in range(len(B)): w(i)
    return W


def xkmd_tris(x):
    R = parse(x); V = verts(x, R); W = xkmd_worlds(x); out = []
    for bo, h, ext, recs in R['batches']:
        g = struct.unpack_from('<I', x, bo + 16)[0]; G = V[g]; Wb = W[h[0]]; pal = h[3] >> 8
        for prim, mn, nv, start, pc in recs:
            ib = G['ib']
            if prim == 6:
                idx = ib[start:start + pc + 2]; tri = [idx[i:i + 3] for i in range(pc)]
            else:
                idx = ib[start:start + 3 * pc]; tri = [idx[3 * i:3 * i + 3] for i in range(pc)]
            for t in tri:
                if len(set(t.tolist())) < 3: continue
                P = np.c_[G['pos'][t], np.ones(3)] @ Wb
                out.append((P[:, :3], G['uv'][t], pal))
    return out


def tex_rgb(pix, pals):
    """pix HxW indices (H padded to 512 if needed), pals list of 256x4 RGBA -> list of HxWx3 per palette"""
    if pix.shape[0] < 512: pix = np.vstack([pix, np.zeros((512 - pix.shape[0], pix.shape[1]), pix.dtype)])
    return [p[:, :3][pix] for p in pals]


def render(tris, texs, yaw_deg, center, half_w, half_h, scale, light=(0.3, 0.4, 1.0)):
    ya = np.radians(yaw_deg); c, s = np.cos(ya), np.sin(ya)
    Ry = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    Wd, Hd = int(2 * half_w * scale), int(2 * half_h * scale)
    img = np.full((Hd, Wd, 3), 40, np.uint8); zb = np.full((Hd, Wd), -1e9)
    L = np.array(light); L = L / np.linalg.norm(L)
    for P, UV, pal in tris:
        Q = (P - center) @ Ry.T
        n = np.cross(Q[1] - Q[0], Q[2] - Q[0]); nn = np.linalg.norm(n)
        if nn < 1e-9: continue
        shade = 0.35 + 0.65 * abs(n @ L) / nn
        xs = (Q[:, 0] + half_w) * scale; ys = (half_h - Q[:, 1]) * scale; zs = Q[:, 2]
        x0, x1 = int(max(0, np.floor(xs.min()))), int(min(Wd - 1, np.ceil(xs.max())))
        y0, y1 = int(max(0, np.floor(ys.min()))), int(min(Hd - 1, np.ceil(ys.max())))
        if x0 > x1 or y0 > y1: continue
        X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
        if abs(d) < 1e-12: continue
        l0 = ((ys[1] - ys[2]) * (X - xs[2]) + (xs[2] - xs[1]) * (Y - ys[2])) / d
        l1 = ((ys[2] - ys[0]) * (X - xs[2]) + (xs[0] - xs[2]) * (Y - ys[2])) / d
        l2 = 1 - l0 - l1
        m = (l0 >= 0) & (l1 >= 0) & (l2 >= 0)
        if not m.any(): continue
        z = l0 * zs[0] + l1 * zs[1] + l2 * zs[2]
        sub = zb[y0:y1 + 1, x0:x1 + 1]; m &= z > sub
        if not m.any(): continue
        u = l0 * UV[0, 0] + l1 * UV[1, 0] + l2 * UV[2, 0]; v = l0 * UV[0, 1] + l1 * UV[1, 1] + l2 * UV[2, 1]
        T = texs[min(pal, len(texs) - 1)]
        tu = np.clip((u * 256).astype(int) % 256, 0, 255); tv = np.clip((v * 512).astype(int) % 512, 0, 511)
        col = (T[tv, tu] * shade).astype(np.uint8)
        sub[m] = z[m]; img[y0:y1 + 1, x0:x1 + 1][m] = col[m]
    return img
