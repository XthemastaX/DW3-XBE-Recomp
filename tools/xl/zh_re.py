r"""中文 RE: the base game in the Remaster's Traditional Chinese (DW3 Complete Edition Remastered's zh-Hant, the player's
own export), for tools\xl\port_chinese_ps2.py --re (lang\chinese_re: the 中文 PS2 pack's layout and the Taiwanese
disc's font, its text, dialogue, movies' sound and combat voices from the Remaster; notes\chinese_tw.md).

The Taiwanese disc's LINKDATA has the Japanese base game's numbering (Moushouden's SLPM_650.53 table), so the base
files the 中文 PS2 pack takes from it (korean_maps.BASE_FILES) are here Moushouden's own Japanese base files with
each line put to the Remaster's Chinese through its Japanese (tools\xl\zh_xl.Remaster: the same lookup as XL's lines,
over every namespace that carries the base game's text), as ZhBase.get. A line with no Remaster key keeps the
Taiwanese disc's line at the same place (the files have the same records), else its Japanese."""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "setup"), os.path.join(HERE, "..", "voices")]
import discs
import korean as K
import port_korean as PK
import zh_xl

# the base lines the Remaster has no key for: unused lines (the Taiwanese disc has "Ｄｍｙ" there), put in Chinese so
# no kana is left (normalised Japanese -> Chinese)
HAND = {'兄者っ、呂布は俺に任せろ！': '大哥，呂布交給我吧！', '関羽、張飛。いま助太刀に参るぞ！': '關羽、張飛，我這就來助你們一臂之力！',
        'こうるさい連中だな…': '真是一群煩人的傢伙…', '…そうだな': '…說得也是', 'もうすぐだ': '快到了',
        '一体、ワシにどうしろというんだ……': '到底要我怎麼做才好……', '関羽どの、お久しゅうござる！': '關羽大人，好久不見！',
        '準備が整いました': '準備已經就緒', 'その程度の計、見抜けぬ司馬懿と思うたか': '這種程度的計策，以為我司馬懿看不穿嗎'}


class Remaster(zh_xl.Remaster):
    """zh_xl.Remaster over every namespace (namespaces None) or the given ones, with HAND"""

    def __init__(self, loc, namespaces=None):
        from movie_subs import locres
        ja = locres(os.path.join(loc, 'ja-JP', 'Game.locres'))
        self.zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
        self.by = collections.defaultdict(list)
        for k, v in ja.items():
            if (namespaces is None or k[0] in namespaces) and k in self.zh and self.zh[k] != k[1]:
                self.by[zh_xl.norm(v)].append(k)
        self.keys = list(self.by)
        self.found = collections.Counter()

    def __call__(self, jp_text):
        jp_text = jp_text.replace('\\n', '')   # (the biographies' literal "\n" breaks)
        r = super().__call__(jp_text)
        if r is None and zh_xl.norm(jp_text) in HAND:
            return HAND[zh_xl.norm(jp_text)]
        return r

    def exact(self, jp_text):
        """only an exact match (short program strings: a close one may be another word)"""
        ks = self.by.get(zh_xl.norm(jp_text))
        return collections.Counter(self.zh[k] for k in ks).most_common(1)[0][0] if ks else None


OFFICER0 = 1759   # (Moushouden's base officer line files: 1759 .. 1803, korean_maps.BASE_FILES' 1600 + 2 c)


class ZhBase(zh_xl.ZhDisc):
    """Moushouden's base LINKDATA (by the base file numbers) with its lines put to the Remaster's Chinese; get(i)
    answers as tb.get(i) does in port_chinese_ps2.build_base, in UTF-8 (zh_xl.Utf8Codec encodes it)"""

    def __init__(self, jp_path, loc, tw=None):
        img = discs.check_jp_xl(jp_path)
        self.jp = PK.Bns(img, 'LINKDATA.BNS', PK.ps2_table(img.read(PK.JP_BASE_ELF), PK.JP_BASE_TAB))
        self.R = Remaster(loc)
        self.tw = tw   # (the Taiwanese disc's LINKDATA: a string table's line with no Remaster key)
        self.cache = {}
        self.from_tw = self.from_xl = 0
        self.jp_path = jp_path
        self.xl = None

    def get(self, i):
        if i in self.cache:
            return self.cache[i]
        d = self.jp.get(i)
        if K.kind(d) != 'strings':
            return super().get(i)
        js = K.strtab(d)
        ts = None
        if self.tw is not None:
            try:
                t = self.tw.get(i)
                ts = K.strtab(t) if K.kind(t) == 'strings' else None
            except Exception:
                ts = None
        xj = self.xl_officer(i)
        out = []
        for q, s in enumerate(js):
            if xj and zh_xl.norm(s.decode('cp932', 'replace')) == 'ダミー' and q < len(xj) and                     zh_xl.norm(xj[q].decode('cp932', 'replace')) != 'ダミー':
                s = xj[q]   # (XL's line in its place: the overlay fills the officers' "Dummy" lines with XL's)
                self.from_xl += 1
            z = self.line(s)
            unmatched = z == s.decode('cp932', 'replace').encode('utf-8')
            if unmatched and ts and len(ts) == len(js) and \
                    zh_xl.norm(s.decode('cp932', 'replace')) not in ('', '誤', 'Q', 'ダミー'):
                z = ts[q].decode('cp950', 'replace').encode('utf-8')
                self.from_tw += 1
            out.append(z)
        self.cache[i] = K.pack_strtab(out)
        return self.cache[i]

    def xl_officer(self, i):
        """the Japanese XL disc's lines of base officer file i (Moushouden's 1759 + c, the Xbox's 1600 + 2 c: XL's US
        table SLUS VA 0x289010, the Japanese disc's file the US one's - 47, as port_japanese_text reads them), or None"""
        c = i - OFFICER0
        if not 0 <= c < 45:
            return None
        import arch
        if self.xl is None:
            self.xl = zh_xl.P.JpDisc(self.jp_path)
            us = open(os.path.join(arch.XD, 'SLUS_206.17'), 'rb').read()
            self.xl_files = struct.unpack_from('<45I', us, 0x289010 - 0xFF800)
        return K.strtab(self.xl.get(self.xl_files[c] - 47))


def program_strings(R, xbe, telf, slots, codec):
    """strings.bin's (Xbox pointer VA, codes): the Xbox's Japanese string at each of 中文 PS2's slots put to the
    Remaster's Chinese by its exact Japanese, else the Taiwanese executable's string there (chinese_maps.STRING_SLOTS)"""
    xp = dict(PK.xbe_jp_pointers(xbe, PK.xbe_sections(xbe)))
    out, n = [], collections.Counter()
    for va, to in slots:
        jp = xp.get(va)
        zh = R.exact(jp.decode('cp932', 'replace')) if jp else None
        if zh is not None and '%' not in jp.decode('cp932', 'replace') and '{' not in zh and '<' not in zh:
            out.append((va, codec.encode_str(zh_xl.to_game(zh))))
            n['remaster'] += 1
        else:
            out.append((va, codec.encode(PK.cstr(telf, struct.unpack_from('<I', telf, to)[0]))))
            n['taiwanese'] += 1
    return out, n


ENDINGS_JP = 2763   # (port_japanese_xl.ENDINGS_JP: the Japanese XL disc's LINKDAT2 2763-2766, XL's ending files 7-10)
ENDING_COLS = 20    # (tw_base.WRAP's files 7-10: the Chinese ending's lines broken as the base characters' are)


def endings(jp_path, R, codec, out):
    r"""XL's Musou endings for the seven in Chinese (xlm\ending_text7.bin .. 10: src/game/xl_musou.cpp swaps them in
    with XTREME, XlRunanFile serves the slot pack's xlm copy): the Japanese XL disc's files entry for entry, each line
    put to the Remaster's Chinese (R: Remaster), broken at ENDING_COLS cells; a line with no Remaster key keeps its
    Japanese. Returns (found, kept)"""
    import chinese as C
    import port_japanese_text as P
    D = P.JpDisc(jp_path)
    found = kept = 0
    for k in range(4):
        lines = []
        for s in K.strtab(D.get(ENDINGS_JP + k)):
            jp = s.decode('cp932', 'replace')
            zh = R(jp) if zh_xl.norm(jp) else None
            if zh is None:
                lines.append(jp.encode('utf-8'))
                kept += bool(zh_xl.norm(jp))
                continue
            found += 1
            lines.append(C.wrap_str(zh_xl.to_game(zh).strip(), ENDING_COLS, True).encode('utf-8'))
        d = K.encode_file(zh_xl.Utf8Codec(codec), K.pack_strtab(lines), 'strings')
        open(os.path.join(out, f'ending_text{7 + k}.bin'), 'wb').write(d)
    return found, kept
