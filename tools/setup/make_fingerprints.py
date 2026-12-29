r"""fingerprints.json for discs.py: the size and MD5 of each PS2 file the XL tools read, from the image the port was made
from (Dynasty Warriors 3: Xtreme Legends (USA), SLUS-20617; the merged "Complete Edition (USA)" image, whose XL
files are XL's disc's), and of PS2 DW3's two files the tools can use when an image has them.

    py -3 make_fingerprints.py <ps2 image or folder>"""
import json
import os
import sys

import discs

XL = ['SLUS_206.17', 'LINKDAT2.BNS', 'VOICEU.BNS', 'VOICEJ.BNS', 'BGM.BNS', 'OPED.BNS', 'LINKOVL.BNS']
XL_FOLDERS = ['MOVIE2\\', 'MOVIE4\\']
DW3 = ['SLUS_202.77', 'LINKDATA.BNS']


def main(path):
    img = discs.Ps2Image(path)
    names = XL + sorted(f for f in img.files if f.startswith(tuple(XL_FOLDERS)))
    out = {'source': os.path.basename(path), 'xl': {}, 'dw3': {}}
    for group, files in (('xl', names), ('dw3', DW3)):
        for f in files:
            out[group][f] = [img.size(f), img.md5(f)]
            print(group, f, *out[group][f], flush=True)
    with open(os.path.join(discs.HERE, 'fingerprints.json'), 'w', encoding='utf-8') as w:
        json.dump(out, w, indent=1)
        w.write('\n')


if __name__ == '__main__':
    main(sys.argv[1])
