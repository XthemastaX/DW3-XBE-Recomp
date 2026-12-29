"""XL's character select slot labels for the PC port's Warrior bodyguard pick (src/game/xl_warrior.cpp).
XL keeps them in LINKDAT2 2028 (its character select bank) as picture 1, a 248x168 4-bit TIM2 with three 56-line rows:
1P CHARACTER SELECT, 2P CHARACTER SELECT, WARRIOR BODYGUARD SELECT. The Xbox's (linkdataUS 1260 picture 1) has the
same size and format, its third row plain CHARACTER SELECT (select mode 0xC's); the port converts XL's file in its
place when the select runs the warrior pick and shows the third row in slot 2.
Writes <out>: the TIM2 file (16 byte file header and the picture), as the bank holds them.
    py -3 make_select_label.py <out .tm2>"""
import os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch


def main(out):
    d = arch.xl().get(2028); k = -1
    for _ in range(2): k = d.find(b'TIM2', k + 1)   # picture 1
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, k + 16)
    assert (w, h, it, ncol) == (248, 168, 4, 16), (w, h, it, ncol)
    open(out, 'wb').write(d[k:k + 16 + tot])
    print(out, w, h)


if __name__ == '__main__':
    main(sys.argv[1])
