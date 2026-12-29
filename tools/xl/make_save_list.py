r"""XL's Musou save list pictures for the PC port (src/game/xl_save_list.cpp), from LINKDAT2 2023 (XL's file 1269):
picture 7, its versions' stage names (152 x 120: Ru Nan, Diao Chan's Escape, You Ting, Wu Navy Skirmish, the Nanman
Campaign, 24 lines each), picture 8, ORIGINAL / XTREME (96 x 48), and picture 32, Ru Nan's night palace (128 x 64).
Writes xl\runan\save_list_names.tm2, save_list_modes.tm2 and save_list_ru_nan.tm2, each XL's picture as it is.
    py -3 make_save_list.py [out folder]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

PICS = {7: ('save_list_names.tm2', 152, 120), 8: ('save_list_modes.tm2', 96, 48), 32: ('save_list_ru_nan.tm2', 128, 64)}


def main(out):
    d = arch.xl().get(2023)
    ks = []; k = d.find(b'TIM2')
    while k >= 0: ks.append(k); k = d.find(b'TIM2', k + 4)
    os.makedirs(out, exist_ok=True)
    for j, (name, w, h) in PICS.items():
        tot, = struct.unpack_from('<I', d, ks[j] + 16)
        assert struct.unpack_from('<HH', d, ks[j] + 16 + 0x14) == (w, h), (j, name)
        data = d[ks[j]:ks[j] + 16 + tot]
        open(os.path.join(out, name), 'wb').write(data)
        print(os.path.join(out, name), len(data))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else arch.RUNAN)
