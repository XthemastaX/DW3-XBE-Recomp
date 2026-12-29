r"""The player's discs for the DW3 PC port's setup: reading them and telling exactly which release each is.

Two discs, both the USA releases (the port and every XL tool were made from them; other releases differ in code, data
and text, so they would build a broken game or none):
  - Xbox: Dynasty Warriors 3 (USA), its default.xbe SHA-1 3af888ff... (title 4B4F0003, region North America)
  - PS2:  Dynasty Warriors 3: Xtreme Legends (USA), SLUS-20617, its executable SLUS_206.17 with PCSX2 CRC C22D5152.
          A plain XL disc or a merged image that also has PS2 DW3's files (SLUS_202.77, linkdata.bns: the "Complete
          Edition" builds) both work; the data files XL's tools read are checked against the ones the port was made
          from (fingerprints.json), so a modded image (the voice-swapped "Voice Type C" builds) is caught too.

Each disc is given as an image (.iso) or as a folder of its files:
  - an Xbox image: an "xiso" (the game partition alone, opens to media\ and default.xbe) or a whole disc dump (Redump;
    Windows shows its DVD video part, VIDEO_TS / AUDIO_TS, the game partition starts 0x18300000 in);
  - a PS2 image: a plain ISO 9660 one (.iso; a .bin with 2352-byte sectors too).

Optional third: the Japanese XL disc, Shin Sangoku Musou 2 Moushouden (SLPM-65170), for XL's Japanese text only
(check_jp_xl; fingerprints.json 'xl_jp').

    py -3 discs.py <xbox image or folder> [<ps2 image or folder> [<Japanese XL image or folder>]]
                                                                      prints what each is and whether it is accepted
"""
import hashlib
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

XBOX_SHA1 = '3af888ff1abecfb406a7474502343fe029e49c6e'   # Dynasty Warriors 3 (USA), default.xbe
XBOX_PATCHED_SHA1 = '495c87dea2007bcac0972734fc6246ef175e1f4e'   # the same after the XL setup's table patches
XBOX_TITLE = 0x4B4F0003
XL_ELF = 'SLUS_206.17'
XL_CRC = 0xC22D5152
DW3_PS2_ELF = 'SLUS_202.77'   # PS2 DW3 (USA): on merged images beside XL's files, or the base game's own disc
JP_XL_ELF = 'SLPM_651.70'     # optional: Shin Sangoku Musou 2 Moushouden (Japan), XL's Japanese text (check_jp_xl)
KR_XL_ELF = 'SLPM_675.50'     # optional: Jin Samguk Mussang 2 Maengjangjeon (Korea), the Korean pack (check_kr_xl)

REGIONS = {1: 'North America', 2: 'Japan', 4: 'Europe / rest of world (PAL)'}


class DiscError(Exception):
    """a disc the setup can't use, with a message for the player"""


# ---------------------------------------------------------------------------------------------------------- Xbox ---

class XboxImage:
    """an Xbox game: a folder of its files, or an image (xiso or whole disc dump) read in place"""
    SECTOR = 2048
    PARTITIONS = (0, 0x18300000, 0xFD90000, 0x2080000)   # xiso, whole XGD1 dump (DW3's), XGD2, XGD3
    MAGIC = b'MICROSOFT*XBOX*MEDIA'

    def __init__(self, path):
        self.path = path
        self.folder = os.path.isdir(path)
        if self.folder:
            return
        self.f = open(path, 'rb')
        size = os.path.getsize(path)
        for base in self.PARTITIONS:
            if base + 33 * self.SECTOR > size:
                continue
            self.f.seek(base + 32 * self.SECTOR)
            v = self.f.read(self.SECTOR)
            if v[:20] == self.MAGIC and v[0x7EC:0x7EC + 20] == self.MAGIC:
                self.base = base
                self.root_sector, self.root_size = struct.unpack_from('<II', v, 20)
                return
        raise DiscError(f'{os.path.basename(path)} is not an Xbox disc image (no Xbox game partition found). '
                        'Use an .iso of the Xbox disc: an xiso or a whole-disc dump.')

    def _read(self, sector, size, pos=0):
        self.f.seek(self.base + sector * self.SECTOR + pos)
        return self.f.read(size)

    def _entries(self, sector, size):
        """(name, sector, size, is_folder) of a folder table (a binary tree; walked in table order)"""
        t = self._read(sector, size)
        out, o = [], 0
        while o + 14 <= len(t):
            left, right, sec, sz, attr, nlen = struct.unpack_from('<HHIIBB', t, o)
            if left == 0xFFFF:   # padding to the next sector
                o = (o // self.SECTOR + 1) * self.SECTOR
                continue
            name = t[o + 14:o + 14 + nlen].decode('latin-1')
            out.append((name, sec, sz, bool(attr & 0x10)))
            o = (o + 14 + nlen + 3) & ~3
        return out

    def walk(self, sector=None, size=None, prefix=''):
        """every file: (path with \\, sector, size)"""
        if self.folder:
            for d, _, fs in os.walk(self.path):
                for f in fs:
                    p = os.path.join(d, f)
                    yield os.path.relpath(p, self.path), None, os.path.getsize(p)
            return
        if sector is None:
            sector, size = self.root_sector, self.root_size
        for name, sec, sz, folder in self._entries(sector, size):
            if folder:
                if sz:
                    yield from self.walk(sec, sz, prefix + name + '\\')
            else:
                yield prefix + name, sec, sz

    def find(self, name):
        for p, sec, sz in self.walk():
            if p.lower() == name.lower():
                return p, sec, sz
        return None

    def read(self, name):
        if self.folder:
            return open(os.path.join(self.path, name), 'rb').read()
        hit = self.find(name)
        if not hit:
            raise DiscError(f'{os.path.basename(self.path)} has no {name}.')
        return self._read(hit[1], hit[2])

    def extract(self, out, progress=None):
        """every file into out (the game's assets folder), folders as on the disc"""
        files = list(self.walk())
        total = sum(f[2] for f in files) or 1
        done = 0
        for p, sec, sz in files:
            dst = os.path.join(out, p)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, 'wb') as w:
                if self.folder:
                    with open(os.path.join(self.path, p), 'rb') as r:
                        while True:
                            b = r.read(8 << 20)
                            if not b:
                                break
                            w.write(b)
                else:
                    pos = 0
                    while pos < sz:
                        n = min(8 << 20, sz - pos)
                        w.write(self._read(sec, n, pos))
                        pos += n
            done += sz
            if progress:
                progress(done, total, p)


def xbe_info(x):
    """(title id, title name, region flags, version) from an xbe's certificate"""
    if x[:4] != b'XBEH':
        raise DiscError('default.xbe is not an Xbox executable.')
    base, = struct.unpack_from('<I', x, 0x104)
    cert, = struct.unpack_from('<I', x, 0x118)
    c = cert - base
    title_id, = struct.unpack_from('<I', x, c + 8)
    name = x[c + 12:c + 12 + 80].decode('utf-16-le', 'replace').split('\0')[0]
    region, = struct.unpack_from('<I', x, c + 0xA0)
    version, = struct.unpack_from('<I', x, c + 0xAC)
    return title_id, name, region, version


def check_xbox(path):
    """the Xbox disc: returns (image, default.xbe bytes); raises DiscError naming what it is when it isn't the one"""
    img = XboxImage(path)
    try:
        x = img.read('default.xbe')
    except (DiscError, OSError):
        raise DiscError(f'{os.path.basename(path)} has no default.xbe: it is not an Xbox game disc.')
    sha = hashlib.sha1(x).hexdigest()
    if sha == XBOX_SHA1:
        return img, x
    if sha == XBOX_PATCHED_SHA1:
        raise DiscError('This default.xbe already has the PC port\'s XL patches in it (it was copied from a game '
                        'folder). Use the Xbox disc image itself.')
    try:
        tid, name, region, ver = xbe_info(x)
    except (DiscError, struct.error):
        raise DiscError(f'{os.path.basename(path)}: its default.xbe is damaged or not an Xbox executable.')
    if tid != XBOX_TITLE:
        raise DiscError(f'This is "{name}" (title {tid:08X}), not Dynasty Warriors 3. The setup needs your '
                        'Dynasty Warriors 3 (USA) Xbox disc.')
    regions = ', '.join(v for k, v in REGIONS.items() if region & k) or f'region {region:#x}'
    if not region & 1:
        raise DiscError(f'This is the {regions} release of Dynasty Warriors 3 for Xbox. The PC port is made '
                        'from the USA (North America) release only: other releases have different code and won\'t '
                        'build. Use a Dynasty Warriors 3 (USA) Xbox disc.')
    raise DiscError(f'This Dynasty Warriors 3 Xbox disc ({regions}, version {ver:#x}) isn\'t the release the PC '
                    'port was made from: its default.xbe differs (SHA-1 ' + sha + '). It may be modded or a '
                    'different printing. Use an unmodified Dynasty Warriors 3 (USA) Xbox disc image.')


# ----------------------------------------------------------------------------------------------------------- PS2 ---

class Ps2Image:
    """a PS2 disc: a folder of its files, or an ISO 9660 image (2048-byte sectors, or 2352-byte raw .bin)"""

    def __init__(self, path):
        self.path = path
        self.folder = os.path.isdir(path)
        self.files = {}   # upper-case path with \ -> (sector, size)
        if self.folder:
            for d, _, fs in os.walk(path):
                for f in fs:
                    p = os.path.join(d, f)
                    self.files[os.path.relpath(p, path).upper()] = (p, os.path.getsize(p))
            return
        self.f = open(path, 'rb')
        for raw, off in ((2048, 0), (2352, 24), (2352, 16)):
            self.raw, self.off = raw, off
            pvd = self._read(16, 2048)
            if pvd[1:6] == b'CD001' and pvd[0] == 1:
                break
        else:
            raise DiscError(f'{os.path.basename(path)} is not a PS2 disc image (no ISO 9660 volume). Use an .iso '
                            'of the PS2 disc.')
        rsec, rsize = struct.unpack_from('<I', pvd, 156 + 2)[0], struct.unpack_from('<I', pvd, 156 + 10)[0]
        self._dir(rsec, rsize, '')

    def _read(self, sector, size, pos=0):
        if self.raw == 2048:
            self.f.seek(sector * 2048 + pos)
            return self.f.read(size)
        out = bytearray()
        s, p = sector + pos // 2048, pos % 2048
        while len(out) < size:
            self.f.seek(s * self.raw + self.off + p)
            out += self.f.read(min(2048 - p, size - len(out)))
            s, p = s + 1, 0
        return bytes(out)

    def _dir(self, sector, size, prefix):
        d = self._read(sector, size)
        o = 0
        while o < len(d):
            n = d[o]
            if n == 0:   # to the next sector
                o = (o // 2048 + 1) * 2048
                continue
            sec, sz = struct.unpack_from('<I', d, o + 2)[0], struct.unpack_from('<I', d, o + 10)[0]
            flags, nl = d[o + 25], d[o + 32]
            name = d[o + 33:o + 33 + nl].decode('latin-1')
            o += n
            if name in ('\0', '\1'):
                continue
            name = name.split(';')[0]
            if flags & 2:
                self._dir(sec, sz, prefix + name + '\\')
            else:
                self.files[(prefix + name).upper()] = (sec, sz)

    def has(self, name):
        return name.upper() in self.files

    def size(self, name):
        return self.files[name.upper()][1]

    def open_range(self, name):
        """(file object, start offset) to read a file in place (the tools' archives are big)"""
        e = self.files[name.upper()]
        if self.folder:
            return open(e[0], 'rb'), 0
        if self.raw != 2048:
            raise DiscError('raw .bin images can be checked but not read in place: extract the files first')
        return open(self.path, 'rb'), e[0] * 2048

    def read(self, name, size=None, pos=0):
        e = self.files[name.upper()]
        n = e[1] - pos if size is None else size
        if self.folder:
            with open(e[0], 'rb') as f:
                f.seek(pos)
                return f.read(n)
        return self._read(e[0], n, pos)

    def extract(self, out, names, progress=None):
        """the named files (paths with \\) into out, folders as on the disc; a file already there whole is kept"""
        total = sum(self.size(n) for n in names) or 1
        done = 0
        for n in names:
            dst = os.path.join(out, n)
            size = self.size(n)
            if os.path.exists(dst) and os.path.getsize(dst) == size:
                done += size
                continue
            os.makedirs(os.path.dirname(dst) or out, exist_ok=True)
            tmp = dst + '.part'
            with open(tmp, 'wb') as w:
                pos = 0
                while pos < size:
                    k = min(16 << 20, size - pos)
                    w.write(self.read(n, k, pos))
                    pos += k
                    if progress:
                        progress(done + pos, total, n)
            os.replace(tmp, dst)
            done += size

    def md5(self, name, progress=None):
        h = hashlib.md5()
        total, pos = self.size(name), 0
        while pos < total:
            n = min(16 << 20, total - pos)
            h.update(self.read(name, n, pos))
            pos += n
            if progress:
                progress(pos, total, name)
        return h.hexdigest()


def pcsx2_crc(elf):
    """PCSX2's game CRC: the XOR of the executable's 32-bit words"""
    c = 0
    n = len(elf) // 4
    for w in struct.unpack_from('<%dI' % n, elf):
        c ^= w
    return c


def boot_elf(img):
    """the executable SYSTEM.CNF boots (BOOT2 = cdrom0:\\SLUS_206.17;1)"""
    if not img.has('SYSTEM.CNF'):
        return None
    for line in img.read('SYSTEM.CNF').decode('latin-1').splitlines():
        k, _, v = line.partition('=')
        if k.strip().upper() == 'BOOT2':
            return v.strip().split('\\')[-1].split(':')[-1].split(';')[0]
    return None


def fingerprints():
    with open(os.path.join(HERE, 'fingerprints.json'), encoding='utf-8') as f:
        return json.load(f)


def check_ps2(path, full=False, progress=None):
    """the XL disc: returns (image, has PS2 DW3's files); raises DiscError naming what it is when it isn't the one.
    full: also checks every XL data file against fingerprints.json (minutes: they are big)"""
    img = Ps2Image(path)
    boot = boot_elf(img)
    name = os.path.basename(path)
    if not img.has(XL_ELF):
        if boot and boot.upper() == DW3_PS2_ELF.replace('_', '_'):
            raise DiscError(f'{name} is PS2 Dynasty Warriors 3, not Xtreme Legends. The XL content needs the '
                            'Dynasty Warriors 3: Xtreme Legends (USA) disc, SLUS-20617.')
        if boot:
            code = boot.replace('_', '-').replace('.', '')
            region = ('a European (PAL)' if code.startswith('SLES') or code.startswith('SCES') else
                      'a Japanese' if code.startswith(('SLPM', 'SLPS', 'SCPS')) else
                      'an Asian' if code.startswith(('SLKA', 'SCAJ', 'SLAJ')) else 'another')
            raise DiscError(f'{name} is {region} PS2 disc ({code}), not Dynasty Warriors 3: Xtreme Legends (USA). '
                            'The XL content is made from the USA release only (SLUS-20617): other releases have '
                            'different files and text.')
        raise DiscError(f'{name} is not a PS2 game disc the setup knows (no SYSTEM.CNF / {XL_ELF}).')
    crc = pcsx2_crc(img.read(XL_ELF))
    if crc != XL_CRC:
        raise DiscError(f'{name}: its {XL_ELF} (CRC {crc:08X}) isn\'t the USA Xtreme Legends executable the port '
                        f'was made from (CRC {XL_CRC:08X}). The image may be modded or patched; use an unmodified '
                        'Dynasty Warriors 3: Xtreme Legends (USA) image.')
    fp = fingerprints()
    for f, (size, md5) in fp['xl'].items():
        if not img.has(f):
            raise DiscError(f'{name} is missing {f}: it is an incomplete or trimmed image.')
        if img.size(f) != size:
            raise DiscError(f'{name}: {f} is {img.size(f)} bytes, the USA disc\'s is {size}: the image is modded '
                            '(a voice or translation patch?) or damaged. Use an unmodified image.')
        if full and img.md5(f, progress) != md5:
            raise DiscError(f'{name}: {f} differs from the USA disc\'s (same size, other contents): the image is '
                            'modded or damaged. Use an unmodified image.')
    has_dw3 = all(img.has(f) and img.size(f) == s for f, (s, _) in fp.get('dw3', {}).items()) and bool(fp.get('dw3'))
    return img, has_dw3


def check_jp_xl(path, full=False, progress=None):
    """the optional Japanese XL disc (Shin Sangoku Musou 2 Moushouden, Japan, SLPM-65170), for XL's Japanese text
    (tools\\xl\\port_japanese_text.py): returns the image; raises DiscError naming what it is when it isn't the one.
    Its executable is checked whole (MD5), the other files the tool reads by size (full: by MD5 too, minutes)"""
    img = Ps2Image(path)
    name = os.path.basename(path)
    fp = fingerprints().get('xl_jp', {})
    if not img.has(JP_XL_ELF):
        boot = boot_elf(img)
        what = (f'another PS2 disc ({boot.replace("_", "-").replace(".", "")})' if boot else
                'not a PS2 game disc the setup knows')
        raise DiscError(f'{name} is {what}, not Shin Sangoku Musou 2 Moushouden (Japan, SLPM-65170). XL\'s '
                        'Japanese text is made from that disc only.')
    for f, (size, md5) in fp.items():
        if not img.has(f):
            raise DiscError(f'{name} is missing {f}: it is an incomplete or trimmed image.')
        if img.size(f) != size:
            raise DiscError(f'{name}: {f} is {img.size(f)} bytes, the Japanese disc\'s is {size}: the image is modded '
                            'or damaged. Use an unmodified image.')
        if (f == JP_XL_ELF or full) and img.md5(f, progress) != md5:
            raise DiscError(f'{name}: {f} differs from the Japanese disc\'s (same size, other contents): the image is '
                            'modded, patched or another printing. Use an unmodified image.')
    return img


def check_kr_xl(path, full=False, progress=None):
    """the optional Korean XL disc (Jin Samguk Mussang 2 Maengjangjeon, Korea, SLPM-67550), for the Korean
    language pack (tools/xl/port_korean.py): returns the image; raises DiscError naming what it is otherwise. Its
    executables are checked whole (MD5), the other files the tool reads by size (full: by MD5 too, minutes)"""
    img = Ps2Image(path)
    name = os.path.basename(path)
    fp = fingerprints().get('xl_kr', {})
    if not img.has(KR_XL_ELF):
        boot = boot_elf(img)
        what = (f'another PS2 disc ({boot.replace("_", "-").replace(".", "")})' if boot else
                'not a PS2 game disc the setup knows')
        raise DiscError(f'{name} is {what}, not Jin Samguk Mussang 2 Maengjangjeon (Korea, SLPM-67550). The '
                        'Korean pack is made from that disc only.')
    for f, (size, md5) in fp.items():
        if not img.has(f):
            raise DiscError(f'{name} is missing {f}: it is an incomplete or trimmed image.')
        if img.size(f) != size:
            raise DiscError(f'{name}: {f} is {img.size(f)} bytes, the Korean disc\'s is {size}: the image is modded '
                            'or damaged. Use an unmodified image.')
        if (f.startswith('SLPM') or full) and img.md5(f, progress) != md5:
            raise DiscError(f'{name}: {f} differs from the Korean disc\'s (same size, other contents): the image is '
                            'modded, patched or another printing. Use an unmodified image.')
    return img


def main(argv):
    ok = True
    if not argv:
        print(__doc__)
        return 2
    try:
        img, x = check_xbox(argv[0])
        print(f'Xbox: {argv[0]}: Dynasty Warriors 3 (USA), default.xbe {XBOX_SHA1} - OK')
    except DiscError as e:
        print(f'Xbox: {argv[0]}: {e}')
        ok = False
    if len(argv) > 1:
        full = '--full' in argv
        try:
            img, has_dw3 = check_ps2(argv[1], full)
            print(f'PS2:  {argv[1]}: Dynasty Warriors 3: Xtreme Legends (USA), {XL_ELF} CRC {XL_CRC:08X} - OK'
                  + (' (with PS2 DW3\'s files)' if has_dw3 else '') + ('' if full else ' (sizes checked; --full: contents)'))
        except DiscError as e:
            print(f'PS2:  {argv[1]}: {e}')
            ok = False
    if len(argv) > 2 and argv[2] != '--full':
        try:
            check_jp_xl(argv[2], '--full' in argv)
            print(f'JP:   {argv[2]}: Shin Sangoku Musou 2 Moushouden (Japan), {JP_XL_ELF} - OK')
        except DiscError as e:
            print(f'JP:   {argv[2]}: {e}')
            ok = False
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main([a for a in sys.argv[1:] if a != '--full'] + (['--full'] if '--full' in sys.argv else [])))
