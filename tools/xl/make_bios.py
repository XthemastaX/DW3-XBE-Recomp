"""Officer biographies with XL's real typo fixes (user, 2026-11-07), for both modes.

XL's own biography file (LINKDAT2 1480) differs from the Xbox's (linkdataUS 0x4FE = 1278) in 14 texts; only the fixes
are taken (#47 marital -> martial, #37 Two Xiaos -> Two Qiaos, #70 / #157 a doubled period, #114 serve -> serve Yuan
Shao, #104 tens -> several tens). XL's own slips are left out (#12 burnished, #93 had rose, #209 insuring, double
spaces). Writes xl\\runan\\bios.bin: the Xbox file with those texts, which src/game/xl_bios.cpp serves in place of
file 1278 (past the archive's end, in either mode).
    py -3 make_bios.py
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

FILE = 0x4FE
FIXES = {47: 'martial', 37: 'Qiaos', 70: 'period', 157: 'period', 114: 'Yuan Shao', 104: 'several'}


def lines_of(d):
    n, = struct.unpack_from('<I', d, 0)
    offs = struct.unpack_from('<%dI' % n, d, 4)
    return [d[o:d.index(b'\0', o)] for o in offs]


def pack(lines):
    head = 4 + 4 * len(lines)
    out, offs = bytearray(), []
    for l in lines:
        offs.append(head + len(out))
        out += l + b'\0'
    return struct.pack('<I', len(lines)) + struct.pack('<%dI' % len(lines), *offs) + bytes(out)


def main():
    xb = arch.xbox().get(FILE)
    xl = arch.xl().get(1480)
    a, b = lines_of(xb), lines_of(xl)
    assert len(a) == len(b) == 215
    assert pack(a) == xb[:len(pack(a))], 'the Xbox file is not count + offsets + strings'
    out = list(a)
    for i, what in FIXES.items():
        assert a[i] != b[i], i
        out[i] = b[i]
        print('#%d (%s): taken from XL' % (i, what))
    d = pack(out)
    d += b'\0' * ((-len(d)) % 4)
    dst = os.path.join(arch.RUNAN, 'bios.bin')
    open(os.path.normpath(dst), 'wb').write(d)
    print('wrote', os.path.normpath(dst), len(d), 'bytes (stock', len(xb), ')')


if __name__ == '__main__':
    main()
