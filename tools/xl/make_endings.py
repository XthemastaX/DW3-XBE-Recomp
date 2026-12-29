r"""XL's Musou endings for its seven Xtreme characters (src/game/xl_musou.cpp), into xl\runan:
  ending_text7.bin .. ending_text10.bin  XL's LINKDAT2 2858-2861, the Xbox's files 7-10 (character epilogues, per-stage
                                         recap lines, closing history, closing title) with XL's lines for the seven
                                         (recap 112 + 7 k + stage, history 12 + k, closing 12 + 6 k + rank - 1, k in
                                         XL's order Lu Bu, Diao Chan, Dong Zhuo, Yuan Shao, Zhang Jiao, Meng Huo, Zhu
                                         Rong); XL breaks its lines by hand, the Xbox wraps them itself, so breaks
                                         become spaces
  ending_pic_<character>_<0|1>.tm2       XL's ending portrait (2863 + character) and full-body art (2906 + character)
                                         for the seven, where the Xbox's files 12 + c / 53 + c are placeholders
    py -3 make_endings.py [out dir]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

SEVEN = [0x09, 0x0C, 0x11, 0x12, 0x1B, 0x23, 0x24]


def strings(d):
    n, = struct.unpack_from('<I', d, 0)
    offs = [struct.unpack_from('<I', d, 4 + 4 * i)[0] for i in range(n)]
    return [d[o:d.index(b'\0', o)] for o in offs]


def pack(lines):
    head = 4 + 4 * len(lines)
    out, offs = b'', []
    for l in lines:
        offs.append(head + len(out))
        out += l + b'\0'
    return struct.pack('<I', len(lines)) + b''.join(struct.pack('<I', o) for o in offs) + out


def main(out):
    L = arch.xl()
    for xbox, xl in ((7, 2858), (8, 2859), (9, 2860), (10, 2861)):
        lines = [l.replace(b'\r', b'').replace(b'\n', b' ').replace(b'  ', b' ') for l in strings(L.get(xl))]
        open(os.path.join(out, f'ending_text{xbox}.bin'), 'wb').write(pack(lines))
        print(f'ending_text{xbox}.bin: XL {xl}, {len(lines)} lines')
    for c in SEVEN:
        for i, f in enumerate((2863 + c, 2906 + c)):
            d = L.get(f)
            assert d[:4] == b'TIM2', (c, f)
            open(os.path.join(out, f'ending_pic_{c}_{i}.tm2'), 'wb').write(d)
    print('ending pictures for', ', '.join(map(str, SEVEN)))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN)
