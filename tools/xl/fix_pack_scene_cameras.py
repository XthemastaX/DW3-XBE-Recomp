r"""Repairs a built language pack's generic event scene files (base.ovl / base_tab.bin in lang\korean, lang\chinese_ps2,
lang\chinese_re), without remaking the pack.

Those packs take the Xbox's 1319 and 1322 (the officer meeting / defeat scenes with Japanese voices) whole from their
disc and re-encoded every piece as text (korean.encode_file), the camera tracks' first byte 'Q' included: a two-byte
full-width letter, each track a byte longer, and the game's scene camera read one byte off (only the sky in those
scenes; fixed in korean.py for new builds, and at run time by dw3\src\game\pack_scene_cameras.cpp for older packs).
Here each such track gets its 'Q' back and the file is laid out again; with the stock archive at hand (--stock, the
game folder's assets) the camera records are checked byte for byte against the stock file's.

    py -3 fix_pack_scene_cameras.py <lang folder> [...] [--stock <game folder>\assets]
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import korean as K


def read_ovl(p):
    d = open(p, 'rb').read()
    assert d[:4] == b'XLOV'
    n, = struct.unpack_from('<I', d, 4)
    o, runs = 8, []
    for _ in range(n):
        at, ln = struct.unpack_from('<QI', d, o)
        o += 12
        runs.append([at, d[o:o + ln]])
        o += ln
    return runs


def write_ovl(p, runs):
    with open(p, 'wb') as f:
        f.write(b'XLOV' + struct.pack('<I', len(runs)))
        for at, b in runs:
            f.write(struct.pack('<QI', at, len(b)) + b)


def read_rows(p):
    d = open(p, 'rb').read()
    assert d[:4] == b'KRTB'
    n, = struct.unpack_from('<I', d, 4)
    return [list(struct.unpack_from('<4I', d, 8 + 16 * i)) for i in range(n)]


def broken(p):
    """a camera track whose 'Q' became a two-byte letter"""
    return len(p) >= 9 and p[0] >= 0x80 and p[2:5] == b'\0\0\0' and struct.unpack_from('<I', p, 5)[0] == 8


def repair(d):
    """the file with its tracks' 'Q' back, and how many; None if it is not a file of records of pieces"""
    if K.kind(d) != 'dialogue':
        return None, 0
    recs, fixed = [], 0
    for r in K.entries(d):
        pieces = K.entries(r)
        out = []
        for p in pieces:
            if broken(p):
                p = b'Q' + p[2:]
                fixed += 1
            out.append(p)
        recs.append(K.pack_entries(out))
    return K.pack_entries(recs, 4), fixed


def stock_file(stock, f):
    r"""file f of the stock archive (the game folder's assets: default.xbe's table at 0x22F740, media\linkdataUS.bns)"""
    x = open(os.path.join(stock, 'default.xbe.stock') if os.path.isfile(os.path.join(stock, 'default.xbe.stock'))
             else os.path.join(stock, 'default.xbe'), 'rb').read()
    base, = struct.unpack_from('<I', x, 0x104)
    n, = struct.unpack_from('<I', x, 0x11C)
    sh = struct.unpack_from('<I', x, 0x120)[0] - base
    for i in range(n):
        va, vs, ra, rs = struct.unpack_from('<IIII', x, sh + i * 56 + 4)
        a = 0x22F740 + 16 * f
        if va <= a < va + rs:
            sec, _, size, _ = struct.unpack_from('<4I', x, ra + a - va)
            with open(os.path.join(stock, 'media', 'linkdataUS.bns'), 'rb') as ld:
                ld.seek(sec * 2048)
                return ld.read(size)
    return None


def main(argv):
    stock = None
    if '--stock' in argv:
        k = argv.index('--stock')
        stock = argv[k + 1]
        argv = argv[:k] + argv[k + 2:]
    for lang in argv:
        ovl, tab = os.path.join(lang, 'base.ovl'), os.path.join(lang, 'base_tab.bin')
        runs, rows = read_ovl(ovl), read_rows(tab)
        changed = 0
        for row in rows:
            f, sec, cnt, size = row
            a = sec * 2048
            run = next((r for r in runs if r[0] <= a and a + cnt * 2048 <= r[0] + len(r[1])), None)
            if run is None:
                continue
            o = a - run[0]
            d = run[1][o:o + size]
            new, fixed = repair(d)
            if not fixed:
                continue
            assert len(new) <= cnt * 2048
            if stock:
                s = stock_file(stock, f)
                sr, nr = K.entries(s), K.entries(new)
                same = [i for i in range(min(len(sr), len(nr))) if sr[i].rstrip(b'\0') == nr[i].rstrip(b'\0')]
                print(f'  {f}: records the same as the stock file\'s: {same} of {len(sr)}')
            run[1] = run[1][:o] + new + bytes(cnt * 2048 - len(new)) + run[1][o + cnt * 2048:]
            row[3] = len(new)
            changed += 1
            print(f'{lang}: file {f}: {fixed} camera tracks repaired ({size} -> {len(new)} bytes)')
        if changed:
            write_ovl(ovl, runs)
            with open(tab, 'wb') as fo:
                fo.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
        else:
            print(f'{lang}: nothing to repair')


if __name__ == '__main__':
    main(sys.argv[1:])
