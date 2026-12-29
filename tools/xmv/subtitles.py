"""Movie subtitles: put XL's lines for a movie in place of a DW3 Xbox movie's lines.
    py -3 subtitles.py <game folder> <xl subtitle file> <xbox group> <xl first line> <xl line count>
The Xbox keeps them in linkdataUS.bns file 95 (English; 94 is Japanese): a count, offsets, then one line each,
"start frame<TAB>end frame<TAB>x<TAB>y<TAB>text", 73 lines in 18 groups, one per movie in the order S00, S01, S05,
S07_OP1, ... (each group's frames rise; the next group starts lower). XL's LINKDAT2 file 2021 is the same without x
and y (171 lines; 73-76 are Zhang Jiao's M00_00). The group keeps its line count (padded with a blank line at the
end of the movie) in case the game counts lines per movie. Lines get x, y 0 0 (the default place, wrapped)."""
import struct, sys

TAB = 0x2230E0      # default.xbe file offset of the linkdataUS.bns file table {start sector, count, size, 0}
SUBS = 95

def lines_of(d):
    n, = struct.unpack_from('<I', d, 0); offs = struct.unpack_from('<%dI' % n, d, 4)
    return [d[o:d.index(b'\0', o)] for o in offs]

def pack(lines):
    head = 4 + 4 * len(lines); out = bytearray(); offs = []
    for l in lines: offs.append(head + len(out)); out += l + b'\0'
    return struct.pack('<I', len(lines)) + struct.pack('<%dI' % len(lines), *offs) + bytes(out)

def groups(lines):
    fr = [int(l.split(b'\t')[0]) for l in lines]
    starts = [0] + [i for i in range(1, len(lines)) if fr[i] < fr[i - 1]] + [len(lines)]
    return list(zip(starts, starts[1:]))

def main(game, xl_file, group, first, count):
    xbe_p = game + r'\default.xbe'; ld_p = game + r'\media\linkdataUS.bns'
    xbe = bytearray(open(xbe_p, 'rb').read())
    s, c, z, _ = struct.unpack_from('<4I', xbe, TAB + 16 * SUBS)
    f = open(ld_p, 'r+b'); f.seek(s * 2048); lines = lines_of(f.read(z))
    xl = lines_of(open(xl_file, 'rb').read())[first:first + count]
    a, b = groups(lines)[group]
    new = []
    for l in xl:
        st, en, text = l.split(b'\t', 2)
        new.append(b'\t'.join([st, en, b'0', b'0', text.replace(b'\n', b' ').replace(b'\r', b'')]))
    last = int(new[-1].split(b'\t')[1])
    while len(new) < b - a: new.append(b'%d\t%d\t0\t0\t ' % (last + 1, last + 2))
    lines = lines[:a] + new + lines[b:]
    data = pack(lines)
    if len(data) > c * 2048: sys.exit('subtitles no longer fit in place')
    f.seek(s * 2048); f.write(data + bytes(c * 2048 - len(data))); f.close()
    struct.pack_into('<I', xbe, TAB + 16 * SUBS + 8, len(data)); open(xbe_p, 'wb').write(xbe)
    for l in new: print(' ', l.decode('latin-1'))

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]))
