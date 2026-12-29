r"""XL's Movie Gallery movies for the PC port (src/game/xl_options.cpp, the Options' Movie Gallery with XL content on):
the Xtreme set's movies the overlay doesn't have yet, converted from XL's disc (PSS) to xl\runan\movie\<NAME>.XMV.

The gallery's Xtreme set (XL opt 0x5C5090[22..49], ELF movie ids 24-51, path table 0x256290) plays MOVIE2\OPENING,
MOVIE4\M00_00 .. M19_01 (English; MOVIE2 holds the same with Japanese audio) and MOVIE2\EDMO_ETC. The overlay already
has opening.xmv (XL's opening), M00_01, M01_00 and M01_02 (port_musou_battles.py). The gallery plays one file for both
of the game's languages, so no ...U.XMV copies are made here (port_musou_battles.py makes them for the stage movies).
Each conversion takes minutes (pss2xmv.py); files already there are skipped.
    py -3 port_gallery_movies.py [out dir] [name ...]"""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

XTREME = ['OPENING', 'M00_00', 'M00_01', 'M01_00', 'M01_02', 'M05_00', 'M05_01', 'M07_00', 'M07_01', 'M07_02',
          'M07_03', 'M08_00', 'M08_01', 'M08_02', 'M11_00', 'M11_01', 'M11_02', 'M14_00', 'M14_01', 'M14_02',
          'M15_00', 'M15_01', 'M18_00', 'M18_01', 'M18_02', 'M19_00', 'M19_01', 'EDMO_ETC']


def source(name):
    if name in ('OPENING', 'EDMO_ETC'):
        return os.path.join(arch.XD, 'MOVIE2', name + '.PSS')
    return os.path.join(arch.XD, 'MOVIE4', name + '.PSS')


def main(out, names):
    os.makedirs(out, exist_ok=True)
    for name in names:
        dst = os.path.join(out, name + '.XMV')
        if os.path.isfile(dst) or (os.path.isfile(os.path.join(out, name + '.xap'))
                                   and os.path.isfile(os.path.join(out, name + 'U.XMV'))):
            print('have', dst, '(or its English movie with the Japanese audio patch, port_japanese.py)')
            continue
        s00 = os.path.join(out, 's00.xmv')
        if name == 'M00_00' and os.path.isfile(s00):   # XL's Zhang Jiao movie, already converted for Ru Nan
            shutil.copyfile(s00, dst)
            print('copied', s00, '->', dst)
            continue
        print('converting', source(name), '->', dst, flush=True)
        subprocess.check_call([sys.executable, os.path.join(HERE, '..', 'xmv', 'pss2xmv.py'), source(name), dst])


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(arch.RUNAN, 'movie')
    names = [n.upper() for n in sys.argv[2:]] or [n for n in XTREME if n != 'OPENING']
    main(out, names)
