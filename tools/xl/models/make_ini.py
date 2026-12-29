"""Xbox character .INI (skeleton for animation) from a PS2 "PS2 " model.

The Xbox model table row +0x20 (u32) is the .INI file (RYOFU.INI 308, SHOUKOU.INI 309); the model loader 0x44711 loads
it into the model slot (+0xC).  An .INI is the PS2 model's header block [0x10 : mesh offset] (u16 nodes, u16 bones,
i32 parent[nodes], i32[nodes], nodes x {rot3, scale3, trans3}) with the Xbox face normalisation applied:
  s = |PS2 jaw (node 48) translation| / |(0, 4.052, -5.963)|   (Lu Bu 1.275, SSX 1.070)
  face helper node 53 gets scale (s, s, s); the translations of every node below 53 are divided by s.
Checked: 144 -> 308 and 146 -> 309 within the PS2's 0.001 rounding.

    py -3 make_ini.py <XL model no> <out.ini>      (no args: validate and write the two Tactics INIs)
"""
import os, struct, sys, numpy as np

JAW = np.array([0.0, 4.052, -5.963])


def make_ini(p):
    off = struct.unpack_from('<I', p, 8)[0]
    blk = bytearray(p[0x10:off])
    nn, nb = struct.unpack_from('<HH', blk, 0)
    par = struct.unpack_from('<%di' % nn, blk, 4)
    no = 4 + 8 * nn
    node = lambda i: list(struct.unpack_from('<9f', blk, no + 36 * i))
    s = float(np.linalg.norm(node(48)[6:9]) / np.linalg.norm(JAW))
    def under53(i):
        while i >= 0:
            i = par[i]
            if i == 53: return True
        return False
    n53 = node(53); n53[3:6] = [s, s, s]; struct.pack_into('<9f', blk, no + 36 * 53, *n53)
    for i in range(nn):
        if under53(i):
            n = node(i); n[6:9] = [v / s for v in n[6:9]]; struct.pack_into('<9f', blk, no + 36 * i, *n)
    return bytes(blk), s


def diff(a, b):
    nn = struct.unpack_from('<H', a, 0)[0]; no = 4 + 8 * nn
    ints = a[:no] == b[:no]
    fa = np.frombuffer(a[no:no + 36 * nn], np.float32); fb = np.frombuffer(b[no:no + 36 * nn], np.float32)
    return ints, float(np.abs(fa - fb).max())


if __name__ == '__main__':
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); import arch
    X, L = arch.xbox(), arch.xl()
    if len(sys.argv) > 2:
        ini, s = make_ini(L.get(int(sys.argv[1]))); open(sys.argv[2], 'wb').write(ini); print('s=%.4f wrote' % s, sys.argv[2])
    else:
        for xl, xb in ((144, 308), (146, 309)):
            ini, s = make_ini(L.get(xl)); ints, d = diff(ini, X.get(xb))
            print('XL %d -> INI vs Xbox %d: size %d/%d, int tables equal %s, max float diff %.2e (s=%.4f)' % (xl, xb, len(ini), len(X.get(xb)), ints, d, s))
        for xl, out in ((2129, 'out/ryofu_tactics.ini'), (2130, 'out/shoukou_tactics.ini')):
            ini, s = make_ini(L.get(xl)); open(out, 'wb').write(ini); print('wrote', out, len(ini), 's=%.4f' % s)
