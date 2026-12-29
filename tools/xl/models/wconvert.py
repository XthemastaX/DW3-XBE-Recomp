r"""XL / PS2 rigid weapon mesh ("PS2 ", 1 node) -> Xbox weapon XKMD, and the linkdataUS 669 pack format.

Xbox weapon XKMD (all 87 in 669): 1 vertex group (FVF 0x152, 36-byte rigid vertices), 1 slot (bone 0, identity),
1 bone (identity), 1 opaque batch (+ 1 alpha batch 0xC000 when needed), batch u16[0] = 0, palette 0, +0x10 = 0.
Positions/normals = PS2 with y and z negated (F = diag(1,-1,-1)); UV = PS2 s,t (v normalised to the texture height).
Pack (669): u32 count, u32 size[count] (each a multiple of 16), entries from ((count+4)//4)*16, back to back.

    py -3 wconvert.py validate            (87 XL 542 entries vs Xbox 669, texture 541 vs 668)
    py -3 wconvert.py build [out_dir]     (41 5th meshes 2045-2085 -> weapon5.bin pack + weapon5.xft from 541 + 2044;
                                           out_dir defaults to <game folder>\xl\runan, read by the port's
                                           src/game/xl_weapon_meshes.cpp as mesh indices 0x60-0x88)
    py -3 wvalidate.py                    (the same check, against PS2 DW3's weapon texture 628)
    weapon5.bin (41 XKMD, the 669 pack format) / weapon5.xft (XFTX P8 256 x 1024: XL 541 rows 0-511, 2044 rows 512-639, see tex_5th)
"""
import os, sys, struct, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.dirname(HERE))
from wps2 import parse_weapon

F3 = np.diag([1., -1., -1.])


# ---------------------------------------------------------------- texture (TIM2 8-bit, one 256-entry CLUT)
SWZ = [(j & ~0x18) | ((j & 8) << 1) | ((j & 16) >> 1) for j in range(256)]


def tim2_p8(d):
    """(w, h, index bytes, [palette as RGBA bytes in CSM1-stored order]) of a single-picture 8-bit TIM2"""
    assert d[:4] == b'TIM2'
    o = 16
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o)
    assert it == 5 and (ct & 0x1f) == 3, (it, ct)
    io = o + hdr; co = io + img
    pix = d[io:io + w * h]
    pals = [d[co + 1024 * k:co + 1024 * (k + 1)] for k in range(ncol // 256)]
    return w, h, pix, pals


def tex_5th(t541, t2044):
    """the texture XL's 5th weapon meshes (2045-2085) are drawn with: (w, h, index bytes, palettes) of 256 x 1024.
    XL 0x1956F0 uploads 541 (256 x 512) to VRAM area 0xB (TBP 5760, with its CLUT) and 2044 (256 x 128) to area 0xC
    (TBP 6272 = 5760 + 512 rows' blocks, no CLUT of its own: the two CLUTs are identical anyway), then makes the
    slots 87-127 texture with 0x181630(area 0xB, ..., 256, 1024): one 256 x 1024 texture whose rows 0-511 are 541 and
    rows 512-639 are 2044. The meshes' T is normalised to those 1024 rows (their T * 1024 fills 0-639; a few dozen
    vertices reach past 640, into area 0xD, left 0 here)."""
    w0, h0, p0, pals0 = tim2_p8(t541)
    w1, h1, p1, pals1 = tim2_p8(t2044)
    assert (w0, h0, w1, h1) == (256, 512, 256, 128) and pals0[0] == pals1[0]
    return 256, 1024, bytes(p0) + bytes(p1) + bytes(256 * (1024 - 640)), pals0


def tex_alpha(d):
    """(pix 2D index array, alpha[256] in logical order) for the alpha test; d = a TIM2 file or tex_5th's tuple"""
    w, h, pix, pals = d if isinstance(d, tuple) else tim2_p8(d)
    p = np.frombuffer(pals[0], np.uint8).reshape(256, 4)[SWZ]
    return np.frombuffer(pix, np.uint8).reshape(h, w), p[:, 3].copy()


def tri_alpha(uv, pix, alpha, margin=0.5):
    """any texel in the triangle's UV bounding box (+margin texels) with alpha below opaque (PS2 0x80).
    The Xbox's alpha batches come from source material data that the PS2 file lacks; against the 87 Xbox
    weapons this rule finds 882/1089 alpha triangles (207 missed) and adds 493 of 11897 opaque ones."""
    h, w = pix.shape
    xs, ys = uv[:, 0] * w, uv[:, 1] * h
    x0, x1 = int(np.floor(xs.min() - margin)), int(np.ceil(xs.max() + margin))
    y0, y1 = int(np.floor(ys.min() - margin)), int(np.ceil(ys.max() + margin))
    X, Y = np.meshgrid(np.arange(x0, max(x1, x0 + 1)), np.arange(y0, max(y1, y0 + 1)))
    return bool((alpha[pix[Y % h, X % w]] < 0x80).any())


# ---------------------------------------------------------------- mesh
def convert_weapon(p, tex):
    pix, alpha = tex_alpha(tex)
    import skel_convert as sc
    nn, nb, par, N = sc.ps2_nodes(p)
    M = sc.F @ sc.compose(N[0][0:3], N[0][3:6], N[0][6:9]) @ sc.F      # the single node's transform (Xbox frame)
    verts = {}; vlist = []; tris = {False: [], True: []}
    def vid(v):
        pos = (np.r_[F3 @ np.array(v['p']), 1] @ M)[:3]; n = (F3 @ np.array(v['n'])) @ M[:3, :3]; n /= max(np.linalg.norm(n), 1e-12)
        key = (tuple(np.round(pos, 5)), tuple(np.round(n, 4)), v['st'])
        if key not in verts:
            verts[key] = len(vlist); vlist.append((pos, n, v['st']))
        return verts[key]
    for b in parse_weapon(p):
        vs = b['verts']
        if (b['prim'] & 7) == 4:
            idx = [(i - 2, i - 1, i) for i in range(2, len(vs)) if not vs[i]['adc']]
        else:
            idx = [(i, i + 1, i + 2) for i in range(0, len(vs) - 2, 3)]
        for t in idx:
            ids = [vid(vs[k]) for k in t]
            P = np.array([vlist[k][0] for k in ids]); N = sum(vlist[k][1] for k in ids)
            cr = np.cross(P[1] - P[0], P[2] - P[0])
            if np.linalg.norm(cr) < 1e-10: continue
            if cr @ N < 0: ids = [ids[0], ids[2], ids[1]]
            uv = np.array([vlist[k][2] for k in ids])
            tris[tri_alpha(uv, pix, alpha)].append(ids)
    # layout (same as the Xbox's weapon XKMDs)
    kinds = [k for k in (False, True) if tris[k]]
    nbatch = len(kinds)
    offs_end = 0x5C + 0x34 + 4 * nbatch
    omat = (offs_end + 15) & ~15; oslot = omat + 64; obone = oslot + 4; obatch = obone + 40
    bb = bytearray(); boffs = []; ib = []
    for k in kinds:
        start = len(ib)
        for t in tris[k]: ib += t
        boffs.append(obatch + len(bb))
        bb += struct.pack('<4H', 0, 0xC000 if k else 0x4000, 0xFFFF, 0) + bytes(8) + struct.pack('<II', 0, 1)
        bb += struct.pack('<5I', 5, 0, len(vlist), start, len(tris[k]))
    oib = obatch + len(bb); ibd = struct.pack('<%dH' % len(ib), *ib)
    ovb = (oib + len(ibd) + 3) & ~3
    vb = b''.join(struct.pack('<3f3fI2f', *pos, *n, 0xFFFFFFFF, *st) for pos, n, st in vlist)
    total = ovb + len(vb)
    P = np.array([v[0] for v in vlist])
    out = bytearray(b'XKMD0020') + struct.pack('<II', total, offs_end) + bytes(8) + struct.pack('<6f', *P.min(0), *P.max(0))
    out += struct.pack('<4I', 1, omat, 1, obone) + struct.pack('<4I', 0, obatch, 0, obatch)
    out += struct.pack('<3I', 1, 1 if tris[False] else 0, 1 if tris[True] else 0)
    out += struct.pack('<13I', 0x152, 36, len(vlist), ovb, 1, 0, 0, 101, len(ib), oib, 1, 0, 0)
    out += struct.pack('<%dI' % nbatch, *boffs)
    out += bytes(omat - len(out)) + np.eye(4, dtype=np.float32).tobytes() + struct.pack('<hh', 0, -1)
    out += struct.pack('<2H9f', 0, 0xFFFF, 1, 1, 1, 0, 0, 0, 0, 0, 0)
    out += bb + ibd + bytes(ovb - oib - len(ibd)) + vb
    assert len(out) == total
    return bytes(out)


def pack(entries):
    n = len(entries); ents = [e + bytes(-len(e) % 16) for e in entries]
    head = struct.pack('<I', n) + struct.pack('<%dI' % n, *map(len, ents))
    head += bytes(((n + 4) // 4) * 16 - len(head))
    return head + b''.join(ents)


def unpack(d):
    n = struct.unpack_from('<I', d, 0)[0]; sizes = struct.unpack_from('<%dI' % n, d, 4)
    o = ((n + 4) // 4) * 16; out = []
    for s in sizes: out.append(d[o:o + s]); o += s
    return out


def tex_xftx(d):
    from make_costume_tex import xftx
    w, h, pix, pals = d if isinstance(d, tuple) else tim2_p8(d)
    return xftx(w, h, pix, pals)


if __name__ == '__main__':
    import arch
    X, L = arch.xbox(), arch.xl()
    if sys.argv[1] == 'validate':
        from render import xkmd_tris
        from tricmp import tri_compare
        tex = L.get(541); xb = unpack(X.get(669)); ps = unpack(L.get(542))
        tot = [0, 0]; bad = []; alpha_agree = [0, 0]
        for k in range(87):
            c = convert_weapon(ps[k], tex)
            a, b = xkmd_tris(c), xkmd_tris(xb[k])
            ca = np.array([t[0].mean(0) for t in a]); cb = np.array([t[0].mean(0) for t in b])
            from scipy.spatial import cKDTree
            ok = 0; uvmax = 0
            T = cKDTree(cb)
            for P, UV, pal in a:
                _, i = T.query(P.mean(0)); Q, U2, _ = b[i]
                D = np.linalg.norm(P[:, None] - Q[None], axis=2); perm = D.argmin(1)
                if D[np.arange(3), perm].max() < 0.01 and len(set(perm)) == 3:
                    ok += 1; uvmax = max(uvmax, np.abs(UV - U2[perm]).max())
            tot[0] += ok; tot[1] += max(len(a), len(b))
            # alpha batch agreement (does each have an alpha batch)
            ha = struct.unpack_from('<I', c, 0x58)[0]; hb = struct.unpack_from('<I', xb[k], 0x58)[0]
            alpha_agree[0] += (ha == hb); alpha_agree[1] += 1
            if ok != len(a) or len(a) != len(b) or uvmax > 0.004: bad.append((k, len(a), len(b), ok, round(float(uvmax), 4)))
        print('triangles matched %d / %d' % tuple(tot), 'meshes with any difference:', bad)
        print('alpha-batch presence agrees on %d / %d meshes' % tuple(alpha_agree))
        t = tex_xftx(tex); x = X.get(668)
        print('texture 541 -> XFTX vs 668: size %d/%d, identical %s, pixel bytes equal %.4f' % (
            len(t), len(x), t == x, np.mean(np.frombuffer(t, np.uint8)[:len(x)] == np.frombuffer(x, np.uint8)[:len(t)])))
    elif sys.argv[1] == 'build':
        out = sys.argv[2] if len(sys.argv) > 2 else arch.RUNAN; os.makedirs(out, exist_ok=True)
        tex = tex_5th(L.get(541), L.get(2044))
        ents = [convert_weapon(L.get(2045 + k), tex) for k in range(41)]
        open(os.path.join(out, 'weapon5.bin'), 'wb').write(pack(ents))
        open(os.path.join(out, 'weapon5.xft'), 'wb').write(tex_xftx(tex))
        print('wrote weapon5.bin (%d entries, %d bytes) and weapon5.xft' % (len(ents), len(pack(ents))))
