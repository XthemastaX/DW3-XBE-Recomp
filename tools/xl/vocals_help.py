r"""The words in the Settings page's green box for LANGUAGE and VOCALS (the user, 24 Dec 2026; the help line before): what
the row is, and what a voice mod's TYPE B / TYPE C value holds (4 Dec), in each text language. src/game/xl_options.cpp
RowWords: the English line is the key, each language pack's formats.bin has its own (src/game/lang_german.cpp
GermanFormat; without one the English line).

    py -3 vocals_help.py <game folder> [Korean XL disc]

adds them to the packs installed in the game folder (lang\german, lang\french, xl\runan\jp, lang\korean\xlm with the
Korean disc for its font, lang\chinese_ps2\xlm, lang\chinese_re\xlm), a line already there replaced. The packs'
builders add them too (port_german.py, port_japanese_xl.py, tw_program.py), through rows() below."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))

# the English lines (also the keys). DW2 / DW4 in each language by its own title for the games
TYPE_B = 'DW2 voices, DW4 voices for new officers'
TYPE_C = 'DW4 voices for all officers'
LANG = 'Language of menus, text and subtitles'
VOC = 'Voice language. It can differ from the text'
LINES = {
    'de': {TYPE_B: 'DW2-Stimmen, DW4 für neue Offiziere', TYPE_C: 'DW4-Stimmen für alle Offiziere',
           LANG: 'Sprache der Menüs, Texte und Untertitel', VOC: 'Sprache der Stimmen, unabhängig vom Text'},
    'fr': {TYPE_B: 'Voix DW2, DW4 pour les nouveaux', TYPE_C: 'Voix DW4 pour tous les officiers',
           LANG: 'Langue des menus, des textes et des sous-titres', VOC: 'Langue des voix, indépendante du texte'},
    'jp': {TYPE_B: '真・三國無双の声、新武将は真・三國無双３', TYPE_C: '全武将に真・三國無双３の声',
           LANG: 'メニュー、文章、字幕の言語', VOC: '音声の言語。文章とは別に選択できます'},
    'kr': {TYPE_B: '진삼국무쌍 음성, 신규 무장은 진삼국무쌍３', TYPE_C: '모든 무장 진삼국무쌍３ 음성',
           LANG: '화면과 자막에 쓰이는 언어', VOC: '음성의 언어, 문장과 다르게 선택 가능'},
    'zh': {TYPE_B: '真三國無雙語音，新武將為真三國無雙３', TYPE_C: '全武將皆為真三國無雙３語音',
           LANG: '選單，文字與字幕的語言', VOC: '語音語言，可與文字不同'},
}
# the PAL packs' accented letters: the bytes their font's cells 96 on hold (port_german.py PAL_LETTERS)
PAL_LETTERS = dict(zip(range(0xA0, 0xB8), 'ÄÖÜäöüßÇÉçàâèéêëîïôûùœ°®'))
_PAL = {ch: b for b, ch in PAL_LETTERS.items()}


def pal(s):
    """a German / French line in the PAL bytes"""
    return bytes(_PAL[ch] if ch in _PAL else ord(ch) for ch in s)


def rows(lang, encode=None):
    """[(English bytes, the pack's bytes)] for a language; encode: str -> the pack's bytes (PAL / Shift-JIS by
    default; the Korean and Chinese packs' codecs: theirs)"""
    if encode is None:
        encode = pal if lang in ('de', 'fr') else (lambda s: s.encode('cp932'))
    return [(en.encode('latin-1'), encode(t)) for en, t in LINES[lang].items()]


def read_formats(path):
    with open(path, 'rb') as f:
        d = f.read()
    assert d[:4] == b'KRFM', path
    n, o, out = struct.unpack_from('<I', d, 4)[0], 8, []
    for _ in range(n):
        a = struct.unpack_from('<I', d, o)[0]
        e = d[o + 4:o + 4 + a]
        o += 4 + a
        b = struct.unpack_from('<I', d, o)[0]
        out.append((e, d[o + 4:o + 4 + b]))
        o += 4 + b
    return out


def patch(path, new):
    """formats.bin with the lines of new in it (a line with the same English replaced)"""
    keys = {e for e, _ in new}
    have = [(e, t) for e, t in read_formats(path) if e not in keys] + list(new)
    with open(path, 'wb') as f:
        f.write(b'KRFM' + struct.pack('<I', len(have)))
        for e, t in have:
            f.write(struct.pack('<I', len(e)) + e + struct.pack('<I', len(t)) + t)
    print(f'  {path}: {len(new)} LANGUAGE / VOCALS lines')


def jp_check(xbe):
    """the Japanese lines' characters all in the Xbox's Japanese font (its 2128 codes, VA 0x222E60)"""
    with open(xbe, 'rb') as f:
        d = f.read()
    base = struct.unpack_from('<I', d, 0x104)[0]
    n, at = struct.unpack_from('<II', d, 0x11C)
    for i in range(n):
        _, va, vs, ra, rs = struct.unpack_from('<IIIII', d, at - base + i * 56)
        if va <= 0x222E60 < va + rs:
            codes = set(struct.unpack_from('<2128I', d, ra + 0x222E60 - va))
            break
    for t in LINES['jp'].values():
        for ch in t:
            c = int.from_bytes(ch.encode('cp932'), 'big')
            assert c in codes, f'{ch} ({c:04X}) is not in the Japanese font'


def main(game, kr_disc=None):
    def has(*p):
        return os.path.isfile(os.path.join(game, *p))
    for lang, sub in (('de', 'german'), ('fr', 'french')):
        if has('lang', sub, 'formats.bin'):
            patch(os.path.join(game, 'lang', sub, 'formats.bin'), rows(lang))
    if has('xl', 'runan', 'jp', 'formats.bin'):
        if has('assets', 'default.xbe'):
            jp_check(os.path.join(game, 'assets', 'default.xbe'))
        patch(os.path.join(game, 'xl', 'runan', 'jp', 'formats.bin'), rows('jp'))
    if has('lang', 'korean', 'xlm', 'formats.bin'):
        if not kr_disc:
            print('  lang\\korean: give the Korean XL disc for its font (left as it is)')
        else:
            import discs, korean as K
            elf = discs.check_kr_xl(kr_disc).read('SLPM_675.50')
            codec = K.Codec(struct.unpack_from('<%dI' % K.KR_FONT_N, elf, K.KR_FONT))
            new = rows('kr', lambda s: codec.encode(s.encode('euc-kr')))
            assert not codec.missing, f'the Korean font lacks {codec.missing}'
            patch(os.path.join(game, 'lang', 'korean', 'xlm', 'formats.bin'), new)
    import chinese as C
    for sub in ('chinese_ps2', 'chinese_re'):
        if has('lang', sub, 'xlm', 'formats.bin'):
            codec = C.Codec()
            new = rows('zh', codec.encode_str)
            assert not codec.missing, f'the Chinese font lacks {dict(codec.missing)}'
            patch(os.path.join(game, 'lang', sub, 'xlm', 'formats.bin'), new)


if __name__ == '__main__':
    main(*sys.argv[1:3])
