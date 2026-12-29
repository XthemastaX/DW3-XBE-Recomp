"""Archive helpers: Xbox linkdataUS.bns, PS2 DW3 linkdata.bns and XL LINKDAT2.BNS files by number.

Where the tools read and write (the setup, tools\\setup\\setup.py, sets them through the environment; the defaults are
the development machine's):
  XD     DW3_XL_DIR    the XL disc's files (SLUS_206.17, LINKDAT2.BNS, VOICEU.BNS, BGM.BNS, OPED.BNS, LINKOVL.BNS,
                       MOVIE2\\, MOVIE4\\; PS2 DW3's SLUS_202.77 + linkdata.bns when the image has them)
  XBOX   DW3_XBOX_DIR  the stock Xbox game (default.xbe + media\\), XL's table patches applied to the xbe
  WORK   DW3_WORK      the work folder: WORK\\xl the game copy the stage porter patches, WORK\\oped_items
  RUNAN  DW3_RUNAN     the overlay folder the game reads (<game>\\xl\\runan)"""
import os, struct, sys
_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
XD = os.environ.get('DW3_XL_DIR') or os.path.join(os.path.expanduser('~'), 'Downloads',
                                                   'Dynasty Warriors 3 - Xtreme Legends Complete Edition (USA)')
XBOX = os.environ.get('DW3_XBOX_DIR') or os.path.join(_ROOT, 'dw3', 'assets')
WORK = os.environ.get('DW3_WORK') or os.path.join(_ROOT, 'xlwork')
RUNAN = os.environ.get('DW3_RUNAN') or os.path.join(_ROOT, 'xl', 'runan')


def xl_file(name):
    """an XL disc file: from XD, else WORK\\disc (the development machine's copies of OPED.BNS / LINKOVL.BNS)"""
    p = os.path.join(XD, name)
    return p if os.path.exists(p) else os.path.join(WORK, 'disc', name)


def has_ps2():
    """PS2 DW3's own files beside XL's (a merged "Complete Edition" image has them; the XL disc alone doesn't)"""
    return all(os.path.exists(os.path.join(XD, f)) for f in ('SLUS_202.77', 'linkdata.bns'))

def _ps2_table(elf, o):
    e = open(os.path.join(XD, elf), 'rb').read(); T = []
    while True:
        a, b, c, end = struct.unpack_from('<4I', e, o)
        if c != 0 or (T and end - a != T[-1][0] + T[-1][1]): break
        T.append((end - a, a, b)); o += 16
    return T

class Archive:
    def __init__(self, path, table): self.f = open(path, 'rb'); self.T = table
    def __len__(self): return len(self.T)
    def entry(self, i): return self.T[i]
    def get(self, i):
        s, c, z = self.T[i]; self.f.seek(s * 2048); return self.f.read(z)
    def head(self, i, n=64):
        s, c, z = self.T[i]; self.f.seek(s * 2048); return self.f.read(min(n, z))

def xbox():
    x = open(os.path.join(XBOX, 'default.xbe'), 'rb').read()
    T = [struct.unpack_from('<3I', x, 0x2230E0 + 16 * i) for i in range(2006)]
    return Archive(os.path.join(XBOX, 'media', 'linkdataUS.bns'), T)

def ps2(): return Archive(os.path.join(XD, 'linkdata.bns'), _ps2_table('SLUS_202.77', 0x1FF8D4))
def xl(): return Archive(os.path.join(XD, 'LINKDAT2.BNS'), _ps2_table('SLUS_206.17', 0x1914F4))
