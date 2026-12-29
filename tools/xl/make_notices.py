r"""XL's battle notices for the PC port (src/game/xl_notices.cpp), from the player's XL disc (SLUS_206.17).

XL's program has the generic battle notices as a table of 33 lines (SLUS 0x288EE0, the Xbox's 0x265A60 holds 38: its
rows 23-27, the bodyguards' lines, are there twice), all in the Xbox's order, worded by XL's own translators. XL also
has Novice's notice "A treasure chest has appeared!" (SLUS 0x2CE1A0's string), which the US release never shows
(its check text matches none of the stage files; the Japanese one does).

Writes <out dir>\notices.bin (default <game folder>\xl\runan): "XLNT", u32 count (34), count x (u32 offset), then the
lines, NUL-terminated: 0-32 the table, 33 the treasure chest line (a space put back after its colour code, as the
stage files' notices have one; XL's string has none: the Japanese text needs no space).
    py -3 make_notices.py [out dir]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

OUT = arch.RUNAN
TABLE, COUNT = 0x288EE0, 33


def main(outdir=OUT):
    d = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    ph, = struct.unpack_from('<I', d, 0x1C)
    off, va = struct.unpack_from('<II', d, ph + 4)
    delta = va - off

    def cstr(v):
        o = v - delta
        return d[o:d.index(b'\0', o)]

    lines = [cstr(struct.unpack_from('<I', d, TABLE - delta + 4 * k)[0]) for k in range(COUNT)]
    assert b'has begun battle with' in lines[0] and b'leave the rest to you' in lines[32], lines[0]
    i = d.find(b'\x1bG2treasure chest\x1bG7')
    assert i > 0
    treasure = d[d.rfind(b'\0', 0, i) + 1:d.index(b'\0', i)]
    treasure = treasure.replace(b'\x1bG7has', b'\x1bG7 has')
    lines.append(treasure)
    head = b'XLNT' + struct.pack('<I', len(lines))
    at = len(head) + 4 * len(lines)
    offs, body = [], b''
    for t in lines:
        offs.append(at + len(body))
        body += t + b'\0'
    data = head + struct.pack('<%dI' % len(lines), *offs) + body
    path = os.path.join(outdir, 'notices.bin')
    open(path, 'wb').write(data)
    print(path, len(data), 'bytes,', len(lines), 'lines')


if __name__ == '__main__':
    main(*sys.argv[1:])
