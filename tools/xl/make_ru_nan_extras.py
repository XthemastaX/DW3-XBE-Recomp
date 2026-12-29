r"""The Ru Nan install's three hand-made inputs (imports\runnan_test6\apply_ru_nan_test.py), made from the XL disc:
  - rn_vo.dat / rn_vo.json: Ru Nan's 25 voice clips (5 event lines, 20 in-battle dialogue lines) from XL's English
    VOICEU.BNS by XL's clip table (SLUS_206.17 0x156ED0), as Xbox ADPCM WAV clips with the stage porter's converter
    (port_musou_battles.py, as for every other XL stage), each for the Xbox clip slot it takes;
  - rn_night.dat / rn_night.json: XL's night versions of map 0's textures, lighting and cb2 / gb2 files (LINKDAT2
    2310-2313, copied as they are);
  - rn_subs.json: Zhang Jiao's movie (M00_00) subtitles, XL LINKDAT2 2021 lines 73-76.
Only the lists below are here; every byte comes from the player's disc.

    py -3 make_ru_nan_extras.py <out folder>"""
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'xmv'))
import arch  # noqa: E402

# Xbox clip slot <- XL clip: the event block 2578-2582, and the in-battle dialogue slots 287-306 (Ru Nan's)
VOICES = [(2578 + k, 2886 + k, 'event') for k in range(5)] + [(287 + k, 4686 + k, 'dialogue') for k in range(20)]
# Xbox linkdataUS file <- XL LINKDAT2 file
NIGHT = [(676, 2310, 'night textures'), (677, 2311, 'night lighting'), (685, 2312, 'night cb2'),
         (686, 2313, 'night gb2')]
SUBS_FILE, SUBS_FIRST, SUBS_COUNT = 2021, 73, 4


def pack(magic, items):
    blob = bytearray(magic.ljust(16, b'\0'))
    for it, data in items:
        it['off'], it['size'] = len(blob), len(data)
        blob += data
    return bytes(blob), [it for it, _ in items]


def main(out):
    import port_musou_battles as P
    os.makedirs(out, exist_ok=True)
    elf = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
    vu = open(os.path.join(arch.XD, 'VOICEU.BNS'), 'rb')

    def clip(idx):
        s, z = struct.unpack_from('<2I', elf, P.VOICE_TAB + 16 * idx)
        vu.seek(s * 2048)
        return P.wav(P.xbox_adpcm(P.adpcm(vu.read(z))))

    blob, items = pack(b'RUNANVOICE-PACK', [({'xbox_id': xb, 'xl_id': xl, 'kind': k}, clip(xl)) for xb, xl, k in VOICES])
    open(os.path.join(out, 'rn_vo.dat'), 'wb').write(blob)
    json.dump(items, open(os.path.join(out, 'rn_vo.json'), 'w'), indent=1)

    L = arch.xl()
    blob, items = pack(b'RUNANNIGHT-PACK', [({'xbox': xb, 'xl': xl, 'what': w}, L.get(xl)) for xb, xl, w in NIGHT])
    open(os.path.join(out, 'rn_night.dat'), 'wb').write(blob)
    json.dump(items, open(os.path.join(out, 'rn_night.json'), 'w'), indent=1)

    import subtitles
    lines = subtitles.lines_of(L.get(SUBS_FILE))[SUBS_FIRST:SUBS_FIRST + SUBS_COUNT]
    json.dump({'source': f'XL LINKDAT2.BNS file {SUBS_FILE}, lines {SUBS_FIRST}-{SUBS_FIRST + SUBS_COUNT - 1} '
                         '(movie M00_00)',
               'lines': [l.decode('latin-1') for l in lines]},
              open(os.path.join(out, 'rn_subs.json'), 'w'), indent=1)
    print(f'{out}: rn_vo ({len(VOICES)} clips), rn_night ({len(NIGHT)} files), rn_subs ({SUBS_COUNT} lines)')


if __name__ == '__main__':
    main(sys.argv[1])
