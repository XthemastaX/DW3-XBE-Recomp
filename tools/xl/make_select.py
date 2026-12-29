"""Ru Nan on the Free Mode stage select (Xbox linkdataUS file 1270, the screen's picture bank; XL's is LINKDAT2 2024):
  - the stage card: picture 12 (Yellow Turban's) <- XL picture 35 (Ru Nan's night palace), same size
  - the stage name: row 0 (48 lines) of picture 9, the names, <- XL picture 9 row 0 ("Battle of Ru Nan"), its
    16 colours mapped to the nearest of the Xbox picture's 16
  - the matchup line: row 0 (32 lines) of picture 10 ("Han vs Turbans") cleared: Ru Nan's two sides have different
    matchups, and XL shows none for its stages
Writes the changed byte runs of file 1270:  py -3 make_select.py <out .bin> <out .json>"""
import json, os, struct, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

def pics(d):
    offs = []; k = d.find(b'TIM2')
    while k >= 0: offs.append(k); k = d.find(b'TIM2', k + 4)
    return offs

def parts(d, o):
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, o + 16)
    io = o + 16 + hdr
    return dict(tot=tot, w=w, h=h, it=it, io=io, img=img, co=io + img, clut=clut)

def pal(d, p):
    return np.frombuffer(d[p['co']:p['co'] + p['clut']], np.uint8).reshape(-1, 4).astype(int)

def nibbles(d, p, row0, rows):
    """4-bit pixels of rows [row0, row0 + rows) as an index array"""
    bpr = p['w'] // 2
    raw = np.frombuffer(d[p['io'] + row0 * bpr:p['io'] + (row0 + rows) * bpr], np.uint8)
    return np.stack([raw & 15, raw >> 4], -1).reshape(rows, p['w'])

def pack(ind):
    flat = ind.reshape(-1)
    return bytes((flat[0::2] | (flat[1::2] << 4)).astype(np.uint8))

def main(out_bin, out_json):
    xd = bytearray(arch.xbox().get(1270)); ld = arch.xl().get(2024)
    stock = bytes(xd)
    xo, lo = pics(xd), pics(ld)
    # card
    c = parts(xd, xo[12]); e = parts(ld, lo[35])
    assert (c['w'], c['h'], c['tot']) == (e['w'], e['h'], e['tot'])
    xd[xo[12]:xo[12] + 16 + c['tot']] = ld[lo[35]:lo[35] + 16 + e['tot']]
    # stage name row 0
    a = parts(xd, xo[9]); b = parts(ld, lo[9])
    pa, pb = pal(xd, a), pal(ld, b)
    remap = np.array([int(np.argmin(((pa - pb[i]) ** 2).sum(1))) for i in range(len(pb))])
    rows = remap[nibbles(ld, b, 0, 48)]
    at = a['io']; xd[at:at + 48 * a['w'] // 2] = pack(rows)
    # matchup row 0 cleared (colour 0 is transparent)
    m = parts(xd, xo[10]); xd[m['io']:m['io'] + 32 * m['w'] // 2] = bytes(32 * m['w'] // 2)
    # changed runs
    runs = []; i = 0; n = len(xd)
    while i < n:
        if xd[i] == stock[i]: i += 1; continue
        j = i
        while j < n and (xd[j] != stock[j] or (j + 8 < n and xd[j:j + 8] != stock[j:j + 8])): j += 1
        runs.append((i, j)); i = j
    blob = b''.join(bytes(xd[s:e]) for s, e in runs)
    open(out_bin, 'wb').write(blob)
    json.dump({'file': 1270, 'source': 'XL LINKDAT2 2024 (card 35, name row 0); matchup row cleared',
               'runs': [[s, e - s] for s, e in runs]}, open(out_json, 'w'), indent=1)
    print(len(runs), 'runs', len(blob), 'bytes')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
