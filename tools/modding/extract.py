r"""Copies files out of your own game folder to start a mod from: linkdataUS.bns archive files by number, or all of
them, as the game has them now (with Xtreme Legends set up, XL's changed files are in xl\runan's overlay, not here:
these are the Xbox game's files).

    python\python.exe tools\modding\extract.py <file number> [more numbers ...] [--out <folder>]
    python\python.exe tools\modding\extract.py --all [--out <folder>]
    python\python.exe tools\modding\extract.py --list            sizes of all 2006 files

Run from the game folder (the one with DW3.exe). Files land in <folder> (default: extracted\) as <number>.bin, ready
to edit and put in your mod's linkdata\ folder. MODDING.md says more."""
import os
import struct
import sys

TABLE = 0x2230E0   # default.xbe file offset of linkdataUS's file table: {first sector, sectors, size, 0} per file
FILES = 2006


def table(game):
    x = open(os.path.join(game, 'assets', 'default.xbe'), 'rb').read()
    return [struct.unpack_from('<3I', x, TABLE + 16 * i) for i in range(FILES)]


def main(argv):
    game = os.getcwd()
    if not os.path.exists(os.path.join(game, 'assets', 'media', 'linkdataUS.bns')):
        sys.exit('Run this from the game folder (the one with DW3.exe and assets\\), after the setup.')
    out = 'extracted'
    if '--out' in argv:
        i = argv.index('--out'); out = argv[i + 1]; del argv[i:i + 2]
    T = table(game)
    if '--list' in argv:
        for i, (s, c, z) in enumerate(T):
            print(f'{i:4d} {z:10d} bytes')
        return 0
    nums = list(range(FILES)) if '--all' in argv else [int(a) for a in argv if a.isdigit()]
    if not nums:
        print(__doc__)
        return 2
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(game, 'assets', 'media', 'linkdataUS.bns'), 'rb') as f:
        for n in nums:
            if not 0 <= n < FILES:
                print(f'{n}: no such file (0-{FILES - 1})'); continue
            s, c, z = T[n]
            f.seek(s * 2048)
            open(os.path.join(out, f'{n}.bin'), 'wb').write(f.read(z))
            if len(nums) < 20:
                print(f'{n}: {z} bytes -> {os.path.join(out, f"{n}.bin")}')
    print(f'{len(nums)} files in {out}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
