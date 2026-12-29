r"""XL's Database pictures for the PC port's 4th Database category, BODYGUARD EQUIPMENT (src/game/xl_database.cpp).

The Xbox's Database bank is linkdataUS 1277 (8 TIM2s); XL's is LINKDAT2 2035 (9 TIM2s, the same format). XL's adds:
- #3, the category labels, 320 x 268 4-bit: OFFICERS / WEAPONS / ITEMS / BODYGUARD EQUIPMENT in rows of 68 lines
  (the Xbox's 1277 #3 is 320 x 200 with the first three);
- #8, BODYGUARD EQUIPMENT's category picture, 256 x 296 8-bit (the bodyguard with the spear).
Both are written as they are in XL's bank (their headers are the same as the Xbox bank's own), one TIM2 file each:
- xl\runan\db_labels.tm2: 2035 #3;
- xl\runan\db_bg_equip.tm2: 2035 #8.
The game converts them past everything the Database uses and points the label sprites at the first.
    py -3 make_database.py [out dir]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

OUT = arch.RUNAN


def tim2s(d):
    """the TIM2 files of a bank: [(offset, bytes)]"""
    out, k = [], -1
    while True:
        k = d.find(b'TIM2', k + 1)
        if k < 0: return out
        tot, = struct.unpack_from('<I', d, k + 16)
        out.append((k, bytes(d[k:k + 16 + tot])))


def main(outdir):
    pics = tim2s(arch.xl().get(2035))
    assert len(pics) == 9, len(pics)
    for i, name, size, it in ((3, 'db_labels.tm2', (320, 268), 4), (8, 'db_bg_equip.tm2', (256, 296), 5)):
        f = pics[i][1]
        w, h = struct.unpack_from('<HH', f, 16 + 0x14)
        assert (w, h) == size and f[16 + 0x13] == it, (i, w, h, f[16 + 0x13])
        os.makedirs(outdir, exist_ok=True)
        open(os.path.join(outdir, name), 'wb').write(f)
        print(name, w, 'x', h, len(f))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else OUT)
