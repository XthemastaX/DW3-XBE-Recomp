"""XL's main menu XTREME / ORIGINAL bar for the PC port's Original/Xtreme selector.
XL keeps it in LINKDAT2 2022 (its title/menu bank) as picture 22, a 288x96 4-bit TIM2: two 48-line rows, XTREME on
top, ORIGINAL below. It is the same widget as the Xbox's NEW GAME / LOAD GAME bar (linkdataUS 1258 picture 39, same
size and format); the selector shows it in that bar's texture.
The game's menu bank holds each picture as a whole TIM2 file and converts it into its PS2-style texture memory with
0xD8B50; the selector converts this file into the bar picture's place and the original back afterwards.
Writes <out>: the TIM2 file (16 byte file header and the picture), as the bank holds them.
    py -3 make_menu.py <out .tm2> [picture: 22 XTREME / ORIGINAL (default), 23 NORMAL / WARRIOR BODYGUARD]"""
import os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

def main(out, picture=22):
    d = arch.xl().get(2022); k = -1
    for _ in range(picture + 1): k = d.find(b'TIM2', k + 1)   # the picture
    tot, clut, img, hdr, ncol, fmt, mip, ct, it, w, h = struct.unpack_from('<IIIHHBBBBHH', d, k + 16)
    assert (w, h, it, ncol) == (288, 96, 4, 16), (w, h, it, ncol)
    open(out, 'wb').write(d[k:k + 16 + tot])
    print(out, w, h)

if __name__ == '__main__':
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 22)
