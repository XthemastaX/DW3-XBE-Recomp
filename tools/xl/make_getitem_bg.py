r"""XL's BODYGUARD WEAPON / BODYGUARD ITEM title for GET ITEM in the PC port (src/game/xl_bg_drops.cpp).

XL's results bank LINKDAT2 1478 has the Xbox's results bank (linkdataUS 1267) as its pictures #0-#5 and one more,
#6: a 320 x 128 8-bit TIM2 with "BODYGUARD WEAPON" (v 0) and "BODYGUARD ITEM" (v 64), which XL's GET ITEM draws as
the title of its two bodyguard sections (dbase 0x5B4040: 320 wide at (16, 16), 64 tall). It is written as it is, a
one-picture TIM2 file like the Xbox's own bank pictures (TBW 0), to xl\runan\getitem_bg_title.tm2.

The BG weapon / item pictures there (LINKDAT2 2042 / 2043) are make_bg_equip.py's bg_equip_pics.bin.
    py -3 make_getitem_bg.py [out dir]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch


def entries(d):
    """the TIM2 files of an XL picture archive (u32 count, count u32 sizes in 16-byte units, data 16-aligned)"""
    n, = struct.unpack_from('<I', d, 0)
    sizes = struct.unpack_from('<%dI' % n, d, 4)
    at = (4 + 4 * n + 15) & ~15
    out = []
    for s in sizes:
        out.append(bytes(d[at:at + 16 * s]))
        at += 16 * s
    return out


def main(outdir):
    pics = entries(arch.xl().get(1478))
    assert len(pics) == 7, len(pics)
    t = pics[6]
    assert t[:4] == b'TIM2' and struct.unpack_from('<H', t, 6)[0] == 1
    w, h = struct.unpack_from('<HH', t, 16 + 0x14)
    assert (w, h) == (320, 128) and t[16 + 0x13] == 5, (w, h, t[16 + 0x13])   # 8-bit with a 256-colour CLUT
    tot, = struct.unpack_from('<I', t, 16)
    t = t[:16 + tot]
    os.makedirs(outdir, exist_ok=True)
    open(os.path.join(outdir, 'getitem_bg_title.tm2'), 'wb').write(t)
    print('getitem_bg_title.tm2', len(t))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN)
