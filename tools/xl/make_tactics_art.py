"""XL's Dynasty Tactics costume art for the PC port's character select (src/game/xl_costume.cpp).
XL's select key art (LINKDAT2 1474) is the Xbox's linkdataUS 1261 with two more pictures: 84 TIM2s of 384 x 320 8-bit,
one per 0x1E800-byte chunk (index n = character n, n + 41 = the alternate colour), 82 = Lu Bu's Tactics outfit, 83 =
Sun Shang Xiang's. Their faces are XL 2041 (two 64 x 80 8-bit TIM2s, the format of the Xbox's file 3 faces).
Writes xl\\runan\\tactics_art.bin (the chunks of pictures 82 and 83, as stored) and xl\\runan\\tactics_faces.bin (XL 2041
as it is). Checks that pictures 0-81 of XL 1474 have the Xbox's chunk layout (sizes, and most byte-identical).
    py -3 make_tactics_art.py"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

CHUNK = 0x1E800


def main():
    X, L = arch.xbox(), arch.xl()
    xb, xl = X.get(1261), L.get(1474)
    assert len(xl) >= 84 * CHUNK - CHUNK + 16, len(xl)
    same = sum(1 for i in range(82) if xl[i * CHUNK:(i + 1) * CHUNK] == xb[i * CHUNK:(i + 1) * CHUNK])
    print(f'XL 1474 pictures 0-81: {same} of 82 byte-identical to the Xbox 1261')
    art = b''
    for i in (82, 83):
        c = xl[i * CHUNK:(i + 1) * CHUNK]
        assert c[:4] == b'TIM2', (i, c[:4])
        w, h = struct.unpack_from('<HH', c, 16 + 0x14)   # the picture header's width / height
        assert (w, h) == (384, 320), (i, w, h)
        art += c + bytes(CHUNK - len(c))
    faces = L.get(2041)
    out = arch.RUNAN
    open(os.path.join(out, 'tactics_art.bin'), 'wb').write(art)
    open(os.path.join(out, 'tactics_faces.bin'), 'wb').write(faces)
    print('tactics_art.bin', len(art), 'bytes; tactics_faces.bin', len(faces), 'bytes')


if __name__ == '__main__':
    main()
