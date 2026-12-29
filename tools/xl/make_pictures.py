"""Ru Nan's pictures, whole TIM2 pictures of the same size copied over the Xbox's:
  - splash: the blue loading splash (linkdataUS file 6, one 503808 byte entry per stage: a 640x448 picture and its
    "Battle of Ru Nan / Spring 184 A.D." overlays; Yellow Turban's is entry 0) <- XL LINKDAT2 2025 entry 0
  - loading_name: the stage name on the Now Loading screen (file 1259, a 320x128 picture per stage, the name in its
    lower half; Yellow Turban's is picture 0) <- XL LINKDAT2 2038 picture 30 ("Battle of Ru Nan")
The overview (stage introduction) pictures are not here: XL's Ru Nan ones are pictures the Xbox bank (file 1264) already
has (stock 0 for the Yellow Turbans side, 18, He Fei, for the Nanman side), picked by the scene picture table in
default.xbe.
Writes:  py -3 make_pictures.py <out .bin> <out .json>"""
import json, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch

def pics(d):
    out = []; k = d.find(b'TIM2')
    while k >= 0:
        tot, = struct.unpack_from('<I', d, k + 16); out.append((k, 16 + tot)); k = d.find(b'TIM2', k + 4)
    return out

def main(out_bin, out_json):
    x, l = arch.xbox(), arch.xl()
    blob = bytearray(); items = {}
    # splash: the whole entry
    data = l.get(2025)[:503808]
    items['splash'] = {'xl': 'LINKDAT2 2025 entry 0', 'xbox_file': 6, 'offset': 0, 'size': len(data)}; blob += data
    # loading name
    xo, lo = pics(x.get(1259)), pics(l.get(2038))
    (xk, xn), (lk, ln) = xo[0], lo[30]
    assert xn == ln, (xn, ln)
    items['loading_name'] = {'xl': 'LINKDAT2 2038 picture 30', 'xbox_file': 1259, 'offset': xk, 'size': ln}
    blob += l.get(2038)[lk:lk + ln]
    open(out_bin, 'wb').write(blob); json.dump(items, open(out_json, 'w'), indent=1)
    print({k: v['size'] for k, v in items.items()})

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
