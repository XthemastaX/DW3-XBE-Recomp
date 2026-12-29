r"""XL's screens in Traditional Chinese for 中文 PS2 (lang\chinese_ps2\xlm: lists.txt, strings.bin, xtreme.bin and XL's
lines in formats.bin, read as the Korean XL menus' are: src/game/lang_german.cpp ReadPack(4)). Run by
tools\xl\tw_base.py when the Remaster's localization is given.

The Korean menus read the Korean XL disc (tools\xl\port_japanese_xl.py with tools\xl\xl_src.KrSrc); there is no
Chinese XL disc. So port_japanese_xl's own builders run on Moushouden as it is (xl_src.JpSrc: XL's list names, items,
weapons, bodyguard lists, stage titles, the port's lines), and each Japanese value is put to Chinese:
    1. the Taiwanese program's pairing and hand lines (tools\xl\tw_program.Chinese: the base game's words, help lines
       word by word, the Conditions lines);
    2. the Remaster's ja-JP -> zh-Hant (every namespace: item and weapon names, bodyguard terms, stage names ...);
    3. ZH_WORDS: the port's words the Remaster words otherwise (the challenges' names ...).
A value with none is left out (the game keeps its English there, not unreadable Japanese). XL's pictures: tools\xl\
zh_xl_pictures.py (drawn in Chinese over the Japanese disc's)."""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import port_japanese_xl as PX
import jp_program_strings as JS
import zh_xl

TAGS = zh_xl.TAGS
# the port's words FORMATS puts together (Moushouden's words, by the English line), in the Remaster's wording where it
# has them (ETermID / its challenge names), else written for this pack
ZH_WORDS = {
    b'SPEED DEMON': '疾馳', b'BALANCING ACT': '流星', b'COMBO MANIA': '連擊', b'IRONMAN': '統一',
    b'BEST TIME': '最佳時間', b"K.O.'S": '最高擊破數', b'COMBO PTS.': '分數', b'SCORE': '獲得分數',
    b'\x1bM6Select \x1bM7\x1bM8Page \x1bM0Enter \x1bM1Return': '\x1bM6選擇　\x1bM7\x1bM8切換頁面　\x1bM0決定　\x1bM1返回',
    b'\x1bM5Select \x1bM0Enter \x1bM1Return': '\x1bM5選擇　\x1bM0決定　\x1bM1返回',
    b'Empty': '無',
}


G1, G3, G7 = '\x1bG1', '\x1bG3', '\x1bG7'
# XL's own lines no other source words (Conditions lines, the bodyguard data messages, XL items' effects), written for
# this pack in Taiwanese usage
HAND = {
    f'{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}の撃破\n': f'擊破{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}\n',
    f'{G1}%s{G7}、{G1}%s{G7}の撃破\n': f'擊破{G1}%s{G7}、{G1}%s{G7}\n',
    f'{G3}%s{G7}、{G3}%s{G7}の死亡\n': f'{G3}%s{G7}、{G3}%s{G7}死亡\n',
    f'または{G3}%s{G7}の死亡\n': f'或{G3}%s{G7}死亡\n',
    'この護衛兵データは、現在中断データで使用されているので、変更できません': '此護衛兵資料正被中斷資料使用，無法變更',
    'この護衛兵データをクリアして、新たに作成します。\nよろしいですか？': '將清除此護衛兵資料並重新建立。\n確定嗎？',
    '作成した護衛兵データは、\nセーブを行わなずにゲームを終了した場合\n次回以降のプレイ時には反映されません':
        '建立的護衛兵資料，\n若不儲存就結束遊戲，\n下次遊玩時將不會反映',
    '作成した護衛兵データをセーブします。\nよろしいですか？': '將儲存建立的護衛兵資料。\n確定嗎？',
    '武将データが変更されました。セーブしますか？': '武將資料已變更。是否儲存？',
    '武将データの変更は、\nセーブを行わなずにゲームを終了した場合\n次回以降のプレイ時には反映されません':
        '武將資料的變更，\n若不儲存就結束遊戲，\n下次遊玩時將不會反映',
    '護衛兵の名前はこれでよろしいですか？': '護衛兵的名字這樣可以嗎？',
    '護衛部隊の名前はこれでよろしいですか？': '護衛部隊的名字這樣可以嗎？',
    'どんな攻撃を受けても気絶しない': '受到任何攻擊都不會暈眩', '必ず受け身を取るようになる': '必定會做出受身',
    '最後に乗った馬の位置がわかる': '可得知最後騎乘的馬匹位置', '自軍の士気上昇率増加': '我軍士氣上升率增加',
    '南蛮の戦い': '南蠻平定戰',   # (XL's Nanman Campaign: the base stage's name, as the disc and the US XL disc call it)
}
for side in (G1, G3):
    for who in ('%s', '劉備', '董卓'):
        HAND[f'または{side}{who}{G7}の逃亡成功\n'] = f'或{side}{who}{G7}逃脫成功\n'
# help words the base game's help lines don't have (tw_program.Chinese.help puts lines together word by word)
HELP_WORDS = {'成長項目選択': '選擇成長項目', '成長値増減': '增減成長值', '次へ': '下一步', 'シーン変更': '變更場景',
              '新旧切替': '切換新舊', '再生': '播放', '１文字削除': '刪除１字', 'ランダム': '隨機', '名前決定': '決定名字'}
# Japanese kanji forms Traditional Chinese writes otherwise (for names of kanji alone: stage names ...)
KYUJI = str.maketrans('蛮呉戦撃関黄乱将伝帰対闘覚剣鉄竜歩図国県駆変険陣兵', '蠻吳戰擊關黃亂將傳歸對鬥覺劍鐵龍步圖國縣驅變險陣兵')
NUMBERED = re.compile('^([０-９]+　)(.+)$')


class Translator:
    def __init__(self, loc, C, codec):
        from movie_subs import locres
        ja = locres(os.path.join(loc, 'ja-JP', 'Game.locres'))
        zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
        votes = collections.defaultdict(collections.Counter)
        for k, v in ja.items():
            if k in zh and zh[k] != k[1] and v != k[1]:
                votes[zh_xl.norm(v)][zh[k]] += 1
        self.by = {n: c.most_common(1)[0][0] for n, c in votes.items() if n}
        self.C, self.codec = C, codec
        for k, v in HELP_WORDS.items():
            C.words.setdefault(k, v)
        self.found = collections.Counter()
        self.missing = []

    def text(self, zh):
        for t, c in TAGS.items():
            zh = zh.replace(t, c)
        zh = re.sub(r'<[^>]*>', '', zh)
        return self.codec.encode_str(zh)

    def __call__(self, j):
        """a Japanese value (Shift-JIS bytes) -> the pack's codes, or None"""
        if not j:
            return None
        t = self.C(j)
        if t is not None:
            self.found['program'] += 1
            return self.codec.encode_str(t)
        try:
            jt = j.decode('cp932')
        except UnicodeDecodeError:
            return None
        if jt in HAND:
            self.found['hand'] += 1
            return self.codec.encode_str(HAND[jt])
        m = NUMBERED.match(jt)   # (the Movie Gallery's "１　猛将乱舞": the number kept, the title put to Chinese)
        if m:
            zh = self.by.get(zh_xl.norm(m.group(2)))
            if zh is not None:
                self.found['remaster'] += 1
                return self.text(m.group(1) + zh)
        zh = self.by.get(zh_xl.norm(jt))
        if zh is not None and zh.count('%') == jt.count('%'):
            self.found['remaster'] += 1
            tail = '\n' if jt.endswith('\n') and not zh.endswith('\n') else ''
            return self.text(zh + tail)
        if not re.search('[ぁ-ヿ]', jt):   # (kanji alone, a name: its Traditional forms)
            zh = jt.translate(KYUJI)
            if all(self.codec.code(ch) is not None for ch in zh if ord(ch) > 0x7F):
                self.found['kanji'] += 1
                return self.codec.encode_str(zh)
        self.found['none'] += 1
        self.missing.append(jt)
        return None


# ---- XL's battle notices (src/game/xl_notices.cpp: with a slot pack in the Japanese slot, its menus' own
# notices_jp.bin in the Xbox's Japanese rows; "XLNT", the 33 lines in XL's order and the treasure chest line, an empty
# line keeping the Xbox's row: the base pack's, the Taiwanese disc's) ----
NOTICE_NAMES = {'関羽': '關羽', '張飛': '張飛', '夏侯惇': '夏侯惇', '夏侯淵': '夏侯淵'}
NOTICE_HAND = {'\x1bG2宝箱\x1bG7出現！': '\x1bG2寶箱\x1bG7出現！'}
_SLOT = re.compile(r'%([sd])')
_RSLOT = re.compile(r'%([sd])(\d)')


def _shape(s):
    """a line's words with its colour codes / tags and its slots' numbers out: the key both forms share"""
    s = re.sub('\x1b..', '', s)
    s = re.sub(r'<[^>]*>', '', s)
    return _RSLOT.sub(r'%\1', s)


def notices(jp_iso, loc, codec):
    """XL's notices in Chinese (the Remaster's ESMESLabel / EBodyguardSMESLabel / EUniqueDyingMESLabel), as the file's
    bytes; a line the Remaster words with its slots in another order (the game fills them in order) left empty"""
    import struct
    import port_japanese_text as PJ
    from movie_subs import locres
    ja = locres(os.path.join(loc, 'ja-JP', 'Game.locres'))
    zh = locres(os.path.join(loc, 'zh-Hant', 'Game.locres'))
    by = {}
    for k, v in ja.items():
        if k in zh and k[0] in ('ESMESLabel', 'EBodyguardSMESLabel', 'EUniqueDyingMESLabel'):
            by.setdefault(_shape(v), zh[k])
    D = PJ.JpDisc(jp_iso)
    lines = [D.cstr(struct.unpack_from('<I', D.elf, PJ.JP_NOTICES + 4 * k)[0]) for k in range(PJ.NOTICES_N)]
    i = D.elf.find('\x1bG2宝箱\x1bG7出現'.encode('cp932'))
    lines.append(D.elf[D.elf.rfind(b'\0', 0, i) + 1:D.elf.index(b'\0', i)])
    out, kept = [], []
    for k, b in enumerate(lines):
        jt = b.decode('cp932')
        z = NOTICE_HAND.get(jt)
        m = re.match('^(\x1bG\\d)(.+?)(\x1bG7)「(.+)」$', jt)   # (a parting line: the speaker, then the words)
        if z is None and m:
            words = by.get(_shape(m.group(4)))
            who = NOTICE_NAMES.get(m.group(2), m.group(2))
            if words:
                z = f'{m.group(1)}{who}{m.group(3)}「{words}」'
        if z is None:
            r = by.get(_shape(jt))
            if r is not None:
                order = [int(n) for _, n in _RSLOT.findall(r)]
                # (the colours XL's line has, in its order: its enemy and its ally line read alike without them, 曹操軍
                # 士気低下 red and blue, and took one colour, the user 2 Dec)
                colours = re.findall('\x1bG[0-6]', jt)
                opens = re.findall(r'<(?!/)[^>]*>', r)
                if (order == sorted(order) and [t for t, _ in _RSLOT.findall(r)] == _SLOT.findall(jt)
                        and len(opens) == len(colours)):
                    z = _RSLOT.sub(r'%\1', r)
                    it = iter(colours)
                    z = re.sub(r'<(?!/)[^>]*>', lambda m_: next(it), z).replace('</>', '\x1bG7')
        if z is None:
            kept.append(k)
            out.append(b'')
        else:
            out.append(codec.encode_str(z))
    head = b'XLNT' + struct.pack('<I', len(out))
    at, offs, body = len(head) + 4 * len(out), [], b''
    for t in out:
        offs.append(at + len(body))
        body += t + b'\0'
    print(f"  XL's battle notices: {len(out) - len(kept)} of {len(out)} the Remaster's"
          f"{', lines ' + str(kept) + ' the disc' + chr(39) + 's' if kept else ''}")
    return head + struct.pack('<%dI' % len(out), *offs) + body


def main(jp_iso, loc, out, codec, C):
    """XL's lists.txt, strings.bin, xtreme.bin into out; returns [(English, Chinese)] for formats.bin"""
    import port_japanese_text as PJ
    import xl_src
    D = xl_src.JpSrc(PJ.JpDisc(jp_iso))
    T = Translator(loc, C, codec)
    L = PX.lists(D)
    names = {va: T(s) for va, s in L.items()}
    with open(os.path.join(out, 'lists.txt'), 'wb') as f:
        f.write(b''.join(b'%X ' % va + s + b'\n' for va, s in sorted(names.items()) if s))
    slots, _ = PX.strings_and_readings(D)
    JS.write(os.path.join(out, 'strings.bin'), {va: c for va, s in slots.items() if (c := T(s))})
    xtreme = {}
    for k in range(23):
        for us, jp in ((PX.STAGE_TITLES, 0x250A80), (PX.STAGE_TITLES + 4 * 24, 0x250AE0)):
            c = T(D.ptr_str(jp, k))
            if c:
                xtreme[us + 4 * k] = c
    JS.write(os.path.join(out, 'xtreme.bin'), xtreme)
    F = []
    keep = PX.KR_WORDS
    for en, j in PX.formats(D):
        if en in ZH_WORDS:
            F.append((en, T.text(ZH_WORDS[en])))
            continue
        c = T(j)
        if c:
            F.append((en, c))
    have = {e for e, _ in F}
    F += [(en, T.text(w)) for en, w in ZH_WORDS.items() if en not in have]
    print(f"  XL's screens: {sum(1 for s in names.values() if s)} of {len(names)} list names, "
          f"{len(T.missing) and 'some'} left English; from the program {T.found['program']}, the Remaster "
          f"{T.found['remaster']}, none {T.found['none']}")
    for m in sorted(set(T.missing))[:40]:
        print('    left English:', repr(m[:40]))
    return F
