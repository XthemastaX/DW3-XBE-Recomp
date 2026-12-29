r"""The Japanese pack's pictures: py -3 port_japanese_pack.py <Shin Sangoku Musou 2 Xbox folder> [out]

The Japanese Xbox release (Shin Sangoku Musou 2, Japan, its folder with default.xbe and media\linkdata.bns) is the
US game's archive with 21 files different, all of them language files: the HUD and menu atlases (1, 2), the stage
splashes (6), the menu, Options, GET ITEM, results and Database picture banks (1258-1277), four small text files
(7-10) and the biographies (1278). Its movies, sounds, KANJI.TM2 and name_us.tm2 are the US ones. The US game shows
its menus and HUD in English whatever the subtitle language: this pack has the Japanese ones, served with the
LANGUAGE row's 日本語 (src/game/lang_german.cpp, pack 3, lang\japanese).

The pictures go into the US banks picture by picture where the two have the same size and format (the program's sprite
tables cut the same places out of both: checked on the Options screen), so every bank keeps the US layout; a picture
that differs keeps the US one (the Options bank's picture 11, the controller settings' controller: the US Duke).
The text files (7 the character select's descriptions, 8 Musou Mode's stage texts, 9 / 10 the endings, 1278 the
biographies) are the same string tables in Japanese, taken whole.

Where the two programs cut or place a picture differently:
- the Options' sprite table (sprites.bin, laid over the program's while the Japanese pictures are served:
  src/game/lang_german.cpp ServeSprites): the Japanese program's rectangles, sizes and places (the US one draws the
  gallery's and Settings' labels 20 to the left, under the ring), the rows src/game/xl_options.cpp moves keeping their
  US y, the controller's labels their US places (the controller picture stays the US one);
- the HUD atlas's six battle-prep words (士気 階級 所属武将 / 兵力 称号 武勲ポイント): the Japanese row as it is; the US
  program's cuts (MORALE CLASS OFFICERS / TROOPS TITLE POINTS, rectangles in its code) made the Japanese ones by
  src/game/jp_names.cpp (narrowed into the US places they looked pixelated: the user 18 Nov).

Out: lang\japanese\base.ovl / base_tab.bin (as the other packs': runs over the stock archive and file table rows,
src/game/xl_mode.cpp) and pack.json."""
import json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arch
import port_german as PG
import port_korean as P
from port_japanese_text import View, write_ovl

JP_TABLE = 0x21D700   # the Japanese default.xbe's file table (file offset; it holds a US-layout copy too, at 0x225460)
NFILES = 2006
TEXT_FILES = [7, 8, 9, 10, 1278]   # character select descriptions, Musou Mode's stage texts, endings, biographies
PICTURE_FILES = [1, 2, 6, 1258, 1259, 1260, 1267, 1268, 1269, 1270, 1271, 1272, 1273, 1274, 1275, 1277]
JP_APPEND = 0x70000000   # (past the other packs' appended files; the pictures fit in place, nothing is appended)


def jp_files(folder):
    x = open(os.path.join(folder, 'default.xbe'), 'rb').read()
    tab = [struct.unpack_from('<3I', x, JP_TABLE + 16 * i) for i in range(NFILES)]
    path = os.path.join(folder, 'media', 'linkdata.bns')
    size = os.path.getsize(path)
    if any(s * 2048 + z > size for s, c, z in tab[:2001]):
        raise SystemExit(f'{folder}: not the Japanese Xbox Shin Sangoku Musou 2 (its file table does not fit linkdata.bns)')
    f = open(path, 'rb')

    def get(i):
        s, c, z = tab[i]
        f.seek(s * 2048)
        return f.read(z)
    return get


def va_offset(x, va):
    """file offset of a virtual address in an xbe"""
    base = struct.unpack_from('<I', x, 0x104)[0]
    n, sh = struct.unpack_from('<II', x, 0x11C)
    for i in range(n):
        f, sva, vs, ra, rs = struct.unpack_from('<5I', x, sh - base + 56 * i)
        if sva <= va < sva + rs:
            return ra + va - sva
    raise ValueError(hex(va))


OPT_SPRITES = 0x23DB00     # the US program's Options sprite table (36-byte sprites: u|v<<16, w|h<<16, screen w, h, x, y,
JP_OPT_SPRITES = 0x233E30  # ...three drawing words) and the Japanese default.xbe's (file offset)
OPT_COUNT = 0x270
KEEP_Y = set(range(5, 0x17)) | {0x1D, 0x23}   # (src/game/xl_options.cpp moves these rows)
CONTROLLER = 0x133                             # the controller picture (the US one kept)
# its labels' boxes (0x149-0x158: the US program's as they are; the Japanese program arranges its own boxes other ways, so
# its rows of the picture at the US places drew other boxes' shapes, the user 30 Nov) and its words (0x159-0x160: the
# Japanese words at the US places)
CONTROLLER_BOXES = range(0x149, 0x159)
CONTROLLER_LABELS = range(0x159, 0x161)
# x of Japanese labels moved: Settings' 初期設定に戻す (0x23) centred as the rows above it (the Japanese program's x 62
# sat 13 to the right on the port's row, the user 30 Nov)
X_FIX = {0x23: 49}


def sprite_words(us_xbe, jp_xbe):
    """[(va, US word, Japanese word)] of the Options' sprites the two programs draw differently"""
    so, jo = va_offset(us_xbe, OPT_SPRITES), JP_OPT_SPRITES
    out = []
    for i in range(OPT_COUNT):
        a = struct.unpack_from('<9I', us_xbe, so + 36 * i)
        b = struct.unpack_from('<9I', jp_xbe, jo + 36 * i)
        if i == CONTROLLER or i in CONTROLLER_BOXES:
            continue
        fields = (0, 1) if i in CONTROLLER_LABELS else (0, 1, 2, 3, 4) if i in KEEP_Y else (0, 1, 2, 3, 4, 5)
        out += [(OPT_SPRITES + 36 * i + 4 * k, a[k], X_FIX.get(i, b[k]) if k == 4 else b[k]) for k in fields
                if a[k] != (X_FIX.get(i, b[k]) if k == 4 else b[k])]
    return out


HUD_ATLAS = 1
HUD_SLOTS = (472, 526, 569, 632)        # the US words' columns (MORALE | CLASS | OFFICERS, TROOPS | TITLE | POINTS)
HUD_BANDS = ((176, 194), (194, 208))    # their two rows




# The Database's officers by their readings (lang\japanese\db_readings.bin, src/game/jp_names.cpp): the Japanese
# program's officer records (0x21A4A4, 0x1C each: the name, then its reading in katakana) are the US records' (0x218504,
# 0x18 each) in the same order; it sorts its index by the readings and groups it under ア カ サ タ ナ ハ マ ヤ ラ ワ.
# "JPDB", u32 officers, then each officer's reading: u8 length, its Shift-JIS bytes
DB_OFFICERS, DB_RECORDS, DB_STRIDE = 0xD7, 0x21A4A8, 0x1C


def db_readings(jp_xbe):
    import jp_program_strings as JS
    J = JS.Image(jp_xbe)
    out = bytearray(b'JPDB' + struct.pack('<I', DB_OFFICERS))
    for i in range(DB_OFFICERS):
        q = J.u32(DB_RECORDS + DB_STRIDE * i)
        r = (J.cstr(q) or b'')[:255] if q else b''
        out += bytes([len(r)]) + r
    return bytes(out)


# The endings' scenes (media\oped.bns, the "Opening Edit" engine: src/game/oped_trace.cpp) carry their narration's
# text and its glyphs themselves: the Japanese disc's file is the US one's size and layout, its endings' part (from
# sector 38460) Japanese. lang\japanese\oped.ovl holds the bytes that differ (runs, gaps under GAP joined), laid over
# the US file's reads with 日本語 (src/game/xl_mode.cpp Filter)
OPED_GAP = 4096


def oped_runs(us_path, jp_path):
    import numpy as np
    u = np.fromfile(us_path, np.uint8)
    j = np.fromfile(jp_path, np.uint8)
    if len(u) != len(j):
        print('oped.bns: the two files differ in size, left out')
        return []
    diff = np.flatnonzero(u != j)
    runs = []
    if len(diff) == 0:
        return runs
    start = prev = int(diff[0])
    for k in diff[1:]:
        k = int(k)
        if k - prev > OPED_GAP:
            runs.append((start, j[start:prev + 1].tobytes()))
            start = k
        prev = k
    runs.append((start, j[start:prev + 1].tobytes()))
    return runs


def hud_words(d):
    """the merged atlas with each Japanese battle-prep word in its English word's place"""
    import numpy as np
    from PIL import Image
    import port_musou_battles as M
    d = bytearray(d)
    p, c = PG._tim(d, M.pics(d)[0])
    ind = PG._rows(d, p, 0, p['h'])
    alpha = c[:, 3]
    clear = int(np.argmin(alpha))
    x0, x1 = HUD_SLOTS[0], HUD_SLOTS[-1]
    for y0, y1 in HUD_BANDS:
        band = ind[y0:y1, x0:x1].copy()
        on = (alpha[band] > 30).any(0)
        runs, x = [], 0
        while x < len(on):
            if on[x]:
                s0 = x
                while x < len(on) and on[x]:
                    x += 1
                runs.append([s0, x])
            x += 1
        while len(runs) > 3:   # the three words: the runs joined across the smallest gaps
            g = min(range(len(runs) - 1), key=lambda j: runs[j + 1][0] - runs[j][1])
            runs[g:g + 2] = [[runs[g][0], runs[g + 1][1]]]
        if len(runs) != 3:
            print(f'HUD words: {len(runs)} words in rows {y0}-{y1}, left as they are')
            continue
        ind[y0:y1, x0:x1] = clear
        for (a, b), s0, s1 in zip(runs, HUD_SLOTS, HUD_SLOTS[1:]):
            word, room = band[:, a:b], s1 - s0 - 2
            if word.shape[1] > room:   # narrowed: resampled as colour, back to the palette's nearest
                rgba = Image.fromarray(c[word].astype(np.uint8), 'RGBA')
                small = np.asarray(rgba.resize((room, word.shape[0]), Image.LANCZOS)).astype(int)
                dist = ((small[:, :, None, :] - c[None, None, :, :]) ** 2).sum(-1)
                word = dist.argmin(-1)
            at = s0 + (s1 - s0 - word.shape[1]) // 2 - x0
            ind[y0:y1, x0 + at:x0 + at + word.shape[1]] = word
    # (the K.O. count's 人, the Japanese program's third sprite of the orb with its gold palette, is drawn by
    # src/game/jp_names.cpp Dw3JpKoPerson from the atlas's own 人)
    PG._put(d, p, 0, ind)
    print('HUD words: the battle-prep words at the US places')
    return bytes(d)


def render_word(text, font, size, stroke, height):
    """a word's white lettering as alpha (0-255), height lines tall, drawn large and scaled down"""
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
    k = 4
    f = ImageFont.truetype(font, size * k)
    im = Image.new('L', (len(text) * size * k * 2, size * k * 3), 0)
    ImageDraw.Draw(im).text((size * k // 2, size * k // 2), text, font=f, fill=255, stroke_width=stroke * k,
                            stroke_fill=255)
    a = np.array(im)
    ys, xs = np.where(a.any(1))[0], np.where(a.any(0))[0]
    a = a[ys[0]:ys[-1] + 1, xs[0]:xs[-1] + 1]
    w = max(1, round(a.shape[1] * height / a.shape[0]))
    return np.array(Image.fromarray(a).resize((w, height), Image.LANCZOS)).astype(int)


QUIT_CAPTION = ('QUIT GAME', 'arialbi.ttf', 16, 0, 22, 13)     # text, font, size, stroke, top line, height
QUIT_WORD = ('ゲーム終了', 'simsun.ttc', 48, 2, 41, 45)          # (the disc's rows: caption 22-34, word 41-86)
QUIT_CENTRE = 195


def quit_banners_base(jp_menu, us_menu, picture=24, rows=None, word=QUIT_WORD, caption=QUIT_CAPTION):
    """QUIT GAME's banner lettering for the main menu with 日本語 (src/game/quit_game.cpp, as the other packs'
    quit_banners_base.tm2): the Japanese disc's banner rows (1258 picture 24: 再開 ... オプション) and a ninth row in
    their style, a small QUIT GAME over ゲーム終了 (Windows' SimSun: no Mincho on every PC, its Song style the
    closest), white on the picture's alpha ramp. (word / caption: text, font (a Windows font's file name, or a path),
    size, stroke, top line, height[, widest[, slant]]: the slant a shear to the right, x per line)"""
    import numpy as np
    import make_quit as MQ
    jp = MQ.Pic4(jp_menu, MQ.tim2s(jp_menu)[picture])   # (the Japanese XL disc's 2022 has them as #5)
    hdr = MQ.Pic4(MQ.banners_base(us_menu)[0], 0).hdr   # (the US set's 368 x 1008 header)
    row = np.zeros((112, jp.w), int)
    from PIL import Image
    for spec in (caption, word):
        text, font, size, stroke, top, height = spec[:6]
        a = render_word(text, os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', font), size, stroke,
                        height)
        if len(spec) > 7 and spec[7]:   # (leaning as the disc's lettering)
            sh = spec[7]
            a = np.array(Image.fromarray(a.astype(np.uint8)).transform(
                (a.shape[1] + int(height * sh), height), Image.AFFINE, (1, sh, -height * sh, 0, 1, 0),
                Image.BICUBIC)).astype(int)
        if len(spec) > 6 and spec[6] and a.shape[1] > spec[6]:   # (no wider than the disc's widest words)
            a = np.array(Image.fromarray(a.astype(np.uint8)).resize((spec[6], height), Image.LANCZOS)).astype(int)
        x0 = QUIT_CENTRE - a.shape[1] // 2
        part = row[top:top + height, x0:x0 + a.shape[1]]
        np.maximum(part, a, out=part)
    level = jp.pal[:, 3].astype(int) * 2
    ind = np.abs(row[..., None] - level[None, None, :]).argmin(-1).astype(np.uint8)
    # (rows: the picture's 112-line rows in the Xbox's order, for a picture laid out otherwise)
    top = jp.ind if rows is None else np.concatenate([jp.ind[112 * r:112 * r + 112] for r in rows], 0)
    return MQ.write4(hdr, np.concatenate([top, ind], 0), jp.pal)


def merged(us, jp):
    """the US bank with each of the Japanese bank's pictures that has the same size and format; (bank, taken, kept)"""
    out = bytearray(us)
    pu, pj = PG.tim2_pictures(us), PG.tim2_pictures(jp)
    taken = kept = 0
    for k, (o, n) in enumerate(pu):
        if k < len(pj):
            oj, nj = pj[k]
            same = nj == n and us[o + 16 + 12:o + 16 + 24] == jp[oj + 16 + 12:oj + 16 + 24]   # header size .. w, h
            if same:
                out[o:o + n] = jp[oj:oj + n]
                taken += 1
                continue
        kept += 1
    return bytes(out), taken, kept


def main(folder, out=None, remaster=None):
    out = out or os.path.join(arch._ROOT, 'lang', 'japanese')
    os.makedirs(out, exist_ok=True)
    get = jp_files(folder)
    V = View(arch.XBOX, arch.RUNAN)
    new = {}
    for i in PICTURE_FILES:
        us, jp = V.get(i, False), get(i)
        if us == jp:
            continue
        if not PG.tim2_pictures(us):
            print(f'file {i}: no pictures, left out')
            continue
        d, taken, kept = merged(us, jp)
        # (the HUD atlas's battle-prep words: the Japanese row as it is, cut at the Japanese places by
        # src/game/jp_names.cpp Dw3JpPrepWordCut; hud_words, which narrowed them into the US places, is not used)
        if taken:
            new[i] = d
        print(f'file {i}: {taken} Japanese pictures' + (f', {kept} kept as the US ones' if kept else ''))
    for i in TEXT_FILES:   # (the same string tables, in Japanese: taken whole)
        new[i] = get(i)
        print(f'file {i}: the Japanese text ({len(new[i])} bytes)')
    # XL's movies' subtitles in Japanese (the Japanese XL disc has none): the Remaster's, as file 94 (the Xbox's
    # Japanese lines first), when its localization is given (tools\xl\movie_subs.py; or DW3_REMASTER_LOC)
    remaster = remaster or os.environ.get('DW3_REMASTER_LOC')
    if remaster and os.path.isdir(remaster):
        import movie_subs as MS
        d, report, missing = MS.japanese(remaster, V)
        new[MS.SUBS_JA] = d
        print(f"file {MS.SUBS_JA}: the movies' subtitles with XL's in the Remaster's Japanese ({missing} lines without)")
    runs, rows = P.place(V, new, JP_APPEND)
    write_ovl(os.path.join(out, 'base.ovl'), runs)
    reads = db_readings(open(os.path.join(folder, 'default.xbe'), 'rb').read())
    with open(os.path.join(out, 'db_readings.bin'), 'wb') as f:
        f.write(reads)
    print(f"Database: {DB_OFFICERS} officers' readings")
    oped = oped_runs(os.path.join(arch.XBOX, 'media', 'oped.bns'), os.path.join(folder, 'media', 'oped.bns'))
    write_ovl(os.path.join(out, 'oped.ovl'), oped)
    print(f'oped.bns: {len(oped)} runs, {sum(len(d) for _, d in oped)} bytes of the Japanese endings')
    with open(os.path.join(out, 'base_tab.bin'), 'wb') as f:
        f.write(b'KRTB' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<4I', *r) for r in rows))
    with open(os.path.join(out, 'quit_banners_base.tm2'), 'wb') as f:
        f.write(quit_banners_base(get(1258), V.get(1258, False)))
    print('quit_banners_base.tm2: the main menu banners with QUIT GAME')
    import jp_program_strings as JS
    texts, slots, n_off = JS.pairs(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                                   open(os.path.join(folder, 'default.xbe'), 'rb').read())
    JS.write(os.path.join(out, 'texts.bin'), texts)
    JS.write(os.path.join(out, 'strings.bin'), slots)
    print(f'program strings: {len(texts)} texts, {len(slots)} pointers ({n_off} officers)')
    reads = JS.readings(open(os.path.join(folder, 'default.xbe'), 'rb').read())
    JS.write_readings(os.path.join(out, 'readings.bin'), reads)
    print(f'readings: {len(reads)} names with their furigana')
    import jp_text_boxes as JB
    bx = JB.boxes(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                  open(os.path.join(folder, 'default.xbe'), 'rb').read())
    JB.write(os.path.join(out, 'boxes.bin'), bx)
    print(f'text boxes: {len(bx)} set up as the Japanese program has them')
    import jp_name_pictures as JN
    pic, drawn, missing, _, leaders, name_reads, name_small = JN.build(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                                      open(os.path.join(folder, 'media', 'KANJI.TM2'), 'rb').read(),
                                      open(os.path.join(folder, 'media', 'name_us.tm2'), 'rb').read(), reads)
    with open(os.path.join(out, 'name_us.tm2'), 'wb') as f:
        f.write(pic)
    with open(os.path.join(out, 'name_leaders.bin'), 'wb') as f:
        f.write(leaders)
    with open(os.path.join(out, 'name_readings.bin'), 'wb') as f:
        f.write(name_reads)
    with open(os.path.join(out, 'name_small.bin'), 'wb') as f:
        f.write(name_small)
    print(f'name pictures: {drawn} names and the side headers in Japanese'
          + (f' ({"".join(missing)} drawn in MS Gothic)' if missing else ''))
    words = sprite_words(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                         open(os.path.join(folder, 'default.xbe'), 'rb').read())
    with open(os.path.join(out, 'sprites.bin'), 'wb') as f:
        f.write(b'SPRT' + struct.pack('<I', len(words)) + b''.join(struct.pack('<3I', *w) for w in words))
    print(f'sprites: {len(words)} words of the Options sprite table')
    with open(os.path.join(out, 'pack.json'), 'w', encoding='utf-8') as f:
        json.dump({'language': 'Japanese', 'slot': 'Japanese', 'disc': 'Shin Sangoku Musou 2 (Xbox, Japan)',
                   'text': True, 'pictures': True}, f, ensure_ascii=False, indent=1)
    print(f'pack written to {out}: {len(new)} files, '
          f'{sum(1 for r in rows if r[1] * 2048 >= JP_APPEND)} appended')


if __name__ == '__main__':
    main(*sys.argv[1:4])
