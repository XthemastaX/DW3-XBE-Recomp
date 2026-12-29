r"""XL's text in Traditional Chinese from the Remaster (DW3 Complete Edition Remastered's zh-Hant localization, the
player's own export: Content\Localization\Game\<culture>\Game.locres), for the Chinese packs' XL text overlay
(tools\xl\port_japanese_text.py, profile 'zh', run by tools\xl\port_chinese_ps2.py).

The Remaster's strings are keyed (EEPLabel EP<stage>_..., EECLabel, EETLabel, ESTLabel, ESMLabel, EStageSMESLabel,
ENALabel ...); its Japanese (ja-JP) is Moushouden's XL text line for line (measured 2 Dec: scripts 2063 exact + 185
close of 2250, dialogue 2004 + 67 of 2072, messages 558 + 92 of 650, intros 148 + 1 of 149). So ZhDisc answers the
Japanese XL disc's LINKDAT2 files (the numbering port_japanese_text.py reads) with each Japanese line put to the
Remaster's Chinese through its key: the line's normalised Japanese (colour codes, page timings and spaces out) found
among the Remaster's ja-JP (exact, else the closest at 0.75 or better); where several keys have it with different
Chinese (a short line two speakers say), the Chinese most of them have. The Chinese keeps the line's structure: its
colour tags as the game's codes (<Red> ESC G1, <Blue> G3, <Yellow> G4, <Green> G2, </> G7), as many timed pages as
the Japanese (\r + three digits, split at punctuation near the Japanese pages' proportions), the trailing line feed.
A line with no Remaster key keeps its Japanese (its kanji drawn; kana have no glyph). The files come back as UTF-8
text in the Japanese files' own formats; Utf8Codec re-encodes them with tools\xl\chinese.py's codec."""
import collections
import difflib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import korean as K
import port_japanese_text as P

TAGS = {'<Red>': '\x1bG1', '<Blue>': '\x1bG3', '<Yellow>': '\x1bG4', '<Green>': '\x1bG2', '</>': '\x1bG7'}
NAMESPACES = ('EEPLabel', 'EECLabel', 'EETLabel', 'ESTLabel', 'ESMLabel', 'EStageSMESLabel', 'ESPLabel', 'ENALabel',
              'EEnemyPositionID', 'EFlyThroughNameID', 'EUniqueDyingMESLabel', 'EBodyguardSMESLabel')
PAGE = re.compile(rb'(\r\d\d\d)')
# the few XL lines the Remaster has no key for (normalised Japanese -> Chinese; the disc's "誤" placeholders aside)
HAND = {'御免！': '失禮了！', '待たせたね、あんた': '讓你久等了', 'わたくしは甄姫': '我是甄姬', 'くっ…曹操め！': '可惡…曹操！',
        '美しさは罪…': '美麗是一種罪…'}
BREAK = set('。！？…，、」')


def norm(s):
    s = re.sub(r'<[^>]*>', '', s)
    s = re.sub('\x1b..', '', s)
    s = re.sub(r'\r\d\d\d', '', s)
    return re.sub(r'[\s　]', '', s)


def to_game(s):
    """the Remaster's string -> the game's text: tags as colour codes, button images out, line feeds out (the Xbox's
    boxes take one line a page)"""
    for t, c in TAGS.items():
        s = s.replace(t, c)
    s = re.sub(r'<img[^>]*/>', '', s)
    s = re.sub(r'<[^>]*>', '', s)
    return s.replace('\r\n', '').replace('\n', '')


def split_pages(s, n, weights):
    """s split into n pages, each near its weight's share, at a mark (。！？…，、」) where there is one near"""
    if n <= 1:
        return [s]
    total = sum(weights) or n
    cuts, at = [], 0
    for w in weights[:-1]:
        at += w
        want = round(len(s) * at / total)
        best = min((i + 1 for i, ch in enumerate(s) if ch in BREAK and 0 < i + 1 < len(s)),
                   key=lambda i: abs(i - want), default=want)
        if abs(best - want) > max(4, len(s) // 6):
            best = want
        cuts.append(max(cuts[-1] if cuts else 0, min(best, len(s))))
    parts, prev = [], 0
    for c in cuts + [len(s)]:
        parts.append(s[prev:c])
        prev = c
    return parts


class Remaster:
    """the Remaster's Japanese -> Chinese, by normalised Japanese"""

    def __init__(self, loc):
        from movie_subs import locres
        ja = locres(os.path.join(loc, 'ja-JP', 'Game.locres'))
        self.zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
        self.by = collections.defaultdict(list)
        for k, v in ja.items():
            if k[0] in NAMESPACES and k in self.zh and self.zh[k] != k[1]:
                self.by[norm(v)].append(k)
        self.keys = list(self.by)
        self.found = collections.Counter()

    def __call__(self, jp_text):
        """a Japanese line (str) -> its Chinese (str, with tags), or None"""
        n = norm(jp_text)
        if len(n) < 1:
            return None
        ks = self.by.get(n)
        how = 'exact'
        if not ks and len(n) >= 3:
            m = difflib.get_close_matches(n, self.keys, 1, 0.75)
            ks = self.by[m[0]] if m else None
            how = 'close'
        if not ks:
            if n in HAND:
                self.found['hand'] += 1
                return HAND[n]
            self.found['none'] += 1
            return None
        self.found[how] += 1
        return collections.Counter(self.zh[k] for k in ks).most_common(1)[0][0]


class ZhDisc:
    """the Japanese XL disc's LINKDAT2 (port_japanese_text.JpDisc) with its text put to the Remaster's Chinese"""

    def __init__(self, jp_path, loc):
        self.jp = P.JpDisc(jp_path)
        self.R = Remaster(loc)
        self.cache = {}

    def line(self, t):
        """one text (Shift-JIS bytes, a text run) -> UTF-8 bytes"""
        if not t:
            return t
        jp = t.decode('cp932', 'replace')
        zh = self.R(jp)
        if zh is None:
            return jp.encode('utf-8')
        pages = PAGE.split(t)   # [text, code, text, code, text ...]
        texts, codes = pages[0::2], pages[1::2]
        tail = ''
        if texts[-1].endswith(b'\n'):
            tail = '\n'
        weights = [len(re.sub(rb'\x1b..', b'', x).strip(b'\n')) for x in texts]
        parts = split_pages(to_game(zh), len(texts), weights)
        out = ''
        for i, p in enumerate(parts):
            out += p
            if i < len(codes):
                out += codes[i].decode('latin-1')
        return (out + tail).encode('utf-8')

    def get(self, i):
        if i in self.cache:
            return self.cache[i]
        d = self.jp.get(i)
        k = K.kind(d)
        if k == 'strings':
            d = K.pack_strtab([self.line(s) for s in K.strtab(d)])
        elif k == 'script':
            n, = struct.unpack_from('<I', d, 0)
            offs = list(struct.unpack_from('<%dI' % n, d, 4)) + [len(d)]
            secs = [d[offs[a]:offs[a + 1]] for a in range(n)]
            secs[1] = K.pack_entries([self.entry(e) for e in K.entries(secs[1])])
            d = K.pack_entries(secs, 4)
        elif k == 'dialogue':
            d = K.pack_entries([K.pack_entries([self.entry(p) for p in K.entries(r)]) for r in K.entries(d)], 4)
        self.cache[i] = d
        return d

    def entry(self, e):
        k = K.text_run(e)
        return self.line(e[:k]) + e[k:]


class Utf8Codec:
    """the Chinese codec (tools\\xl\\chinese.py) for ZhDisc's UTF-8 texts"""

    def __init__(self, codec):
        self.codec = codec
        self.missing = codec.missing

    def encode(self, b):
        return self.codec.encode_str(b.decode('utf-8', 'replace'))
