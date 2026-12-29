"""XL's Dynasty Tactics Game Over pictures for the PC port (src/game/xl_costume_select.cpp, Dw3XlTacticsGameOver).
The Xbox's linkdataUS 5 holds 41 Game Over pictures (TIM2 640 x 448 8-bit, one per 0x8D-sector chunk, picture n =
character n). XL's LINKDAT2 4 is the same 41 plus two more: 41 = Lu Bu's Tactics outfit, 42 = Sun Shang Xiang's
(XL 0x20E960 picks them for player 1 in the Tactics costume). Writes xl\\runan\\tactics_gameover.bin (chunks 41 and 42
as stored) and checks that chunks 0-40 are the Xbox's.
    py -3 make_tactics_gameover.py"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arch

CHUNK = 0x8D * 2048   # 0x46800


def main():
    X, L = arch.xbox(), arch.xl()
    xb, xl = X.get(5), L.get(4)
    assert len(xl) >= 43 * CHUNK - CHUNK + 16, len(xl)
    same = sum(1 for i in range(41) if xl[i * CHUNK:(i + 1) * CHUNK] == xb[i * CHUNK:(i + 1) * CHUNK])
    print(f'XL 4 pictures 0-40: {same} of 41 byte-identical to the Xbox 5')
    out = b''
    for i in (41, 42):
        c = xl[i * CHUNK:(i + 1) * CHUNK]
        assert c[:4] == b'TIM2', (i, c[:4])
        w, h = struct.unpack_from('<HH', c, 0x24)
        assert (w, h) == (640, 448), (i, w, h)
        out += c + bytes(CHUNK - len(c))
    dst = os.path.join(arch.RUNAN, 'tactics_gameover.bin')
    open(dst, 'wb').write(out)
    print('tactics_gameover.bin', len(out), 'bytes')


if __name__ == '__main__':
    main()
