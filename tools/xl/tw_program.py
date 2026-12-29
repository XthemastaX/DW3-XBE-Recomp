r"""The program's own strings in Traditional Chinese for 中文 PS2's menus (lang\chinese_ps2\xlm\base_strings.bin /
base_texts.bin, read as the Korean menus' are: src/game/lang_german.cpp ReadPack(4)): the Japanese pack's strings.bin /
texts.bin (the Japanese Xbox program's words, tools\xl\jp_program_strings.py), each Japanese string put to Chinese, as
tools\xl\kr_program.py puts them to Korean:

    1. Moushouden's base program (SLPM_650.53) and the Taiwanese one (SLPM_651.63) have the same strings in the same
       order: paired by the gaps between their string pointers (port_korean.string_pointers) and, where that misses a
       table, by the table's shift (port_chinese_ps2.pointer_shift_pairs). A Japanese string found there takes its
       Taiwanese twin (Big5).
    2. Help lines (button codes ESC M n and words): word by word, the words paired from both programs' help lines
       (the disc's wording first, HELP_WORDS where it has none).
    3. The Xbox's own words (saves, controllers ...) and lines the pairing can't place: by hand (HAND, written for
       this pack in Taiwanese usage: 遊戲資料, 控制器, 儲存).
    4. A string with no kana or kanji (digits, marks): the same characters."""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'setup'))
import arch
import discs
import port_korean as PK
from kr_program import krst_write, has_jp, ESC

G1, G2, G3, G4, G7 = '\x1bG1', '\x1bG2', '\x1bG3', '\x1bG4', '\x1bG7'
HAND = {
    'その他勢力': '其他勢力', '魏': '魏', '呉': '吳', '蜀': '蜀',
    '移動速度': '移動速度', '兵士': '士兵', '武将': '武將', '一般兵': '一般兵', '女兵': '女兵', '剣兵': '劍兵',
    '攻撃': '攻擊', '好敵手': '好對手', 'イメージムービー': '形象影片', '２３　イメージムービー': '２３　形象影片',
    '新獲得': '新獲得', '不要': '不需要', '討伐軍': '討伐軍', '残り': '剩餘',
    '画面内にある一番左の玉が見えるように、': '請調整至能看見畫面內最左邊的圓球，',
    f'この状態から{G3}無双モード{G7}を再開します。\nよろしいですか？': f'將從此狀態重新開始{G3}無雙模式{G7}。\n確定嗎？',
    'ＶＳモードを始めるには、\nコントローラが２つ必要です。': '開始ＶＳ模式，\n需要兩個控制器。',
    '再開するにはコントローラが２つ必要です。': '重新開始需要兩個控制器。',
    'ゲーム設定の各項目を初期の状態に戻します。よろしいですか？': '將遊戲設定的各項目恢復為初始狀態。確定嗎？',
    'コントローラ端子%dの設定を初期の状態に\n戻します。よろしいですか？': '將控制器端子%d的設定恢復為\n初始狀態。確定嗎？',
    'サウンド設定の各項目を初期の状態に\n戻します。よろしいですか？': '將聲音設定的各項目恢復為\n初始狀態。確定嗎？',
    '画面の明るさを初期の状態に戻します。\nよろしいですか？': '將畫面亮度恢復為初始狀態。\n確定嗎？',
    'ＶＳモードを終了します。よろしいですか？': '結束ＶＳ模式。確定嗎？',
    f'{G3}神速{G7}を終了します。よろしいですか？': f'結束{G3}神速{G7}。確定嗎？',
    f'{G3}斬合{G7}を終了します。よろしいですか？': f'結束{G3}斬合{G7}。確定嗎？',
    'プレイデータを読み込めません。\n\x1bM0を押して続行してください。': '無法讀取遊戲資料。\n請按\x1bM0繼續。',
    'プレイデータがあります。': '有遊戲資料。',
    'プレイデータがありません。': '沒有遊戲資料。',
    'プレイデータの保存に失敗しました。': '遊戲資料儲存失敗。',
    'プレイデータを保存しました。': '已儲存遊戲資料。',
    'プレイデータを読み込みます。': '讀取遊戲資料。',
    'プレイデータを読み込みました。': '已讀取遊戲資料。',
    'プレイデータがありません。\n新規作成しますか？': '沒有遊戲資料。\n是否新建？',
    'プレイデータを上書き保存します。先に\n保存されていたプレイデータは失われます。\n上書きを続行しますか？':
        '將覆蓋儲存遊戲資料。\n先前儲存的遊戲資料將會消失。\n是否繼續覆蓋？',
    'プレイデータを読み込みます。\n先に保存していない場合、\n現在のプレイデータは失われます。\n読み込みを続行しますか？':
        '讀取遊戲資料。\n若尚未儲存，\n目前的遊戲資料將會消失。\n是否繼續讀取？',
    '　　　　　　　　保存中': '　　　　　　　　儲存中',
    'プレイデータを読み込み中です。': '正在讀取遊戲資料。',
    'プレイデータの保存を中止しました。': '已中止儲存遊戲資料。',
    'プレイデータの読み込みを中止しました。': '已中止讀取遊戲資料。',
    'プレイデータが保存されていませんが、\n保存せずに続行してよろしいですか？': '遊戲資料尚未儲存，\n確定不儲存而繼續嗎？',
    'プレイデータを保存しますか？': '是否儲存遊戲資料？',
    f'中断して保存したプレイデータは、\n次に{G1}中断して保存{G7}したときや、\n{G1}ステージクリア後に保存{G7}したときに\n'
    f'失われます。\n{G3}無双モード{G7}を開始してよろしいですか？':
        f'中斷時儲存的遊戲資料，\n將在下次{G1}中斷並儲存{G7}時，\n或{G1}過關後儲存{G7}時\n消失。\n確定開始{G3}無雙模式{G7}嗎？',
    f'中断して保存したプレイデータは、\n次に{G1}中断して保存{G7}したときや、\n{G1}ステージクリア後に保存{G7}したときに\n'
    f'失われます。\n{G3}フリーモード{G7}を開始してよろしいですか？':
        f'中斷時儲存的遊戲資料，\n將在下次{G1}中斷並儲存{G7}時，\n或{G1}過關後儲存{G7}時\n消失。\n確定開始{G3}自由模式{G7}嗎？',
    'ゲームの保存に必要な空きブロックがありません。保存には%dブロック必要です。\n\x1bM0を押して保存せずに続けるか、\n'
    '\x1bM1を押して空きブロックを確保してください。':
        '沒有儲存遊戲所需的空白區塊。儲存需要%d個區塊。\n請按\x1bM0不儲存而繼續，\n或按\x1bM1確保空白區塊。',
    f'{G3}%s{G7}軍、{G1}%s{G7}軍と戦闘開始！': f'{G3}%s{G7}軍和{G1}%s{G7}軍開始戰鬥！',
    f'{G4}%s{G7}「申し訳ありません…」': f'{G4}%s{G7}「非常抱歉…」',
    f'{G2}プレイヤー２{G7}のコントローラで\n\x1bM9\x1bM:を押して続行してください。': f'請用{G2}玩家２{G7}的控制器\n按\x1bM9\x1bM:繼續。',
    'ゲームを終了します。\n途中の状態は保存されていませんが、\nよろしいですか？': '結束遊戲。\n目前的進度尚未儲存，\n確定嗎？',
    'ゲームを終了します。後で再開するために、\n途中の状態を保存しておきますか？': '結束遊戲。為了之後能繼續，\n是否儲存目前的進度？',
    f'{G2}プレイヤー２{G7}を離脱して\n{G2}プレイヤー１{G7}のみのプレイに切り替えます。\nよろしいですか？':
        f'{G2}玩家２{G7}將退出，\n切換為僅由{G2}玩家１{G7}進行遊戲。\n確定嗎？',
    f'{G2}プレイヤー２{G7}が参戦しました。': f'{G2}玩家２{G7}加入戰鬥。',
    'ディスクに問題があります。\nディスクが汚れているか、\n傷ついている可能性があります。': '光碟有問題。\n光碟可能有髒污\n或刮傷。',
    f'または{G3}民{G7}の全滅\n': f'或{G3}百姓{G7}全滅\n',
    f'{G1}%s{G7}、{G1}副頭領{G7}の撃破\n': f'擊破{G1}%s{G7}、{G1}副頭目{G7}\n',
    f'または{G3}%s{G7}の敵本陣突入\n': f'或{G3}%s{G7}攻入敵本陣\n',
    f'または{G1}%s{G7}の敵本陣突入\n': f'或{G1}%s{G7}攻入敵本陣\n',
    f'または{G3}%s{G7}の降伏\n': f'或{G3}%s{G7}投降\n',
    f'{G1}%s{G7}の五関突破\n': f'{G1}%s{G7}突破五關\n',
    f'{G3}%s{G7}の五関突破\n': f'{G3}%s{G7}突破五關\n',
    f'または{G3}%s{G7}の破壊\n': f'或{G3}%s{G7}被破壞\n',
    f'{G3}%s{G7}、{G3}%s{G7}、{G3}%s{G7}の死亡\n': f'{G3}%s{G7}、{G3}%s{G7}、{G3}%s{G7}死亡\n',
    f'{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}の撃破\n': f'擊破{G1}%s{G7}、{G1}%s{G7}、{G1}%s{G7}\n',
    f'または{G1}%s{G7}の宛城脱出\n': f'或{G1}%s{G7}逃出宛城\n',
    f'または{G3}%s{G7}の宛城脱出\n': f'或{G3}%s{G7}逃出宛城\n',
    f'{G3}%s{G7}の死亡\n': f'{G3}%s{G7}死亡\n',
    f'{G1}%s{G7}の撃破\n': f'擊破{G1}%s{G7}\n',
    f'この状態から{G3}フリーモード{G7}を再開します。\nよろしいですか？': f'將從此狀態重新開始{G3}自由模式{G7}。\n確定嗎？',
    '修羅': '修羅',
    # the death lines' names (the disc's death lines say 大哥, 翼德, 孟德, 元讓兄)
    '兄者': '大哥', '翼徳': '翼德', '孟徳': '孟德', '惇兄': '元讓兄',
}
EXTRA_TEXTS = {0x1D20B4: '魏'}   # (the Musou ending's force: lang_german.cpp takes 魏 / 吳 / 蜀 from the texts)
# the top right's mode label (character select, preparation, pause: the Latin letter sheet, 14 cells right-aligned;
# the mode names' table VA 0x21FFC0, Musou Mode's 0x21FFC4 -> "    MUSOU MODE"): STORY MODE with 中文 PS2 (the user,
# 2 Dec)
from kr_program import MODE_LABEL_VA
MODE_LABEL = b'    STORY MODE'
HELP_WORDS = {
    '戻る': '返回', '終了': '結束', '決定': '決定', '選択': '選擇', 'ページ切り替え': '切換頁面',
    'ソート': '排序', '戦闘再開': '繼續戰鬥', '勢力切替': '切換勢力', 'キャラクター選択': '選擇角色',
    'ランキング表示': '顯示排名', 'ステージ選択': '選擇關卡', 'シナリオ選択': '選擇劇情',
    'コース選択': '選擇路線', 'マップ回転': '旋轉地圖', '所有武器一覧': '持有武器一覽',
    '所有アイテム一覧': '持有道具一覽', '取捨選択やり直し': '重新取捨選擇',
    'モデル回転': '旋轉模型', '勢力別検索': '依勢力搜尋', '５０音検索': '依注音搜尋', 'タグ変更': '切換標籤',
    '武将選択': '選擇武將',
}
# the lines the port writes itself that the base game's screens show (formats.bin, English -> Chinese: the Quit Game
# question, the Database's years' ～, the counts the port draws)
FORMATS = {'Dynasty Warriors 3 will be closed. OK?': '真‧三國無雙２即將結束。確定嗎？', '~': '～'}
# the Settings > LANGUAGE row's help with 中文 PS2 shown (src/game/xl_options.cpp LangHelp: before the buttons)
FORMATS['LANGUAGE: Chinese (PS2)'] = '台灣版：中文字幕與國語配音'   # (no Latin: it is written full-width)
FORMATS['LANGUAGE: Chinese (RE)'] = '重製版：中文字幕與國語配音'
FORMATS.update({str(n): ''.join(chr(0xFF10 + int(c)) for c in str(n)) for n in range(21)})
import vocals_help   # (the LANGUAGE and VOCALS rows' lines)
FORMATS.update(vocals_help.LINES['zh'])


def write_formats(out, codec, extra=()):
    r"""formats.bin ("KRFM", u32 n, n x {u32 length, English, u32 length, the pack's}: lang_german.cpp ReadPack(4)):
    FORMATS and extra ([(English bytes, the pack's codes)]: XL's lines, tools\xl\zh_xl_menus.py)"""
    rows = [(en.encode('latin-1'), codec.encode_str(zh)) for en, zh in FORMATS.items()]
    have = {e for e, _ in rows}
    rows += [(e, z) for e, z in extra if e not in have]
    with open(os.path.join(out, 'formats.bin'), 'wb') as f:
        f.write(b'KRFM' + struct.pack('<I', len(rows)))
        for e, z in rows:
            f.write(struct.pack('<I', len(e)) + e + struct.pack('<I', len(z)) + z)
    print(f'  formats.bin: {len(rows)} lines')


class Chinese:
    """a Japanese string (Shift-JIS bytes) -> Traditional Chinese (str), or None"""

    def __init__(self, jp_iso, tw_iso, jp_xbe=None):
        import port_chinese_ps2 as T
        jimg, timg = discs.check_jp_xl(jp_iso), T.check_tw(tw_iso)
        self.je, self.te = jimg.read(PK.JP_BASE_ELF), timg.read(T.TW_ELF)
        j2t = PK.string_pointers(self.je, self.te)
        j2t = {s: to for s, to in j2t.items() if T.chinese_text(PK.cstr(self.te, struct.unpack_from('<I', self.te, to)[0]))}
        if jp_xbe is not None:   # (the tables the gap matcher misses, pinned by the Japanese Xbox program's runs)
            xp = PK.xbe_jp_pointers(jp_xbe, PK.xbe_sections(jp_xbe))
            for _ in range(2):
                j2t.update(T.pointer_shift_pairs(self.je, self.te, j2t, {s for _, s in xp if s not in j2t}, xp))
        self.pairs = {j: PK.cstr(self.te, struct.unpack_from('<I', self.te, to)[0]).decode('cp950', 'replace')
                      for j, to in j2t.items()}
        self.words = {}
        for j, t in self.pairs.items():
            if b'\x1bM' not in j:
                continue
            a, b = ESC.split(j), re.split('(\x1b..)', t, flags=re.S)
            if len(a) != len(b) or [x.decode('latin-1') for x in a[1::2]] != b[1::2]:
                continue
            for x, y in zip(a[0::2], b[0::2]):
                x, y = x.strip(b' ').decode('cp932', 'replace').strip('　'), y.strip(' 　')
                if x and y and has_jp(x):
                    self.words.setdefault(x, y)
        for k, v in HELP_WORDS.items():   # (the disc's wording first)
            self.words.setdefault(k, v)

    def help(self, j):
        out = []
        for i, part in enumerate(ESC.split(j)):
            if i % 2:
                out.append(part.decode('latin-1'))
                continue
            t = part.decode('cp932')
            lead, word, tail = re.match('^(　*)(.*?)(　*)$', t, re.S).groups()
            if not word:
                out.append(t)
                continue
            if word not in self.words:
                return None
            out.append(lead + self.words[word] + tail)
        return ''.join(out)

    def __call__(self, j):
        if j in self.pairs:
            return self.pairs[j]
        try:
            t = j.decode('cp932')
        except UnicodeDecodeError:
            return None
        if t in HAND:
            return HAND[t]
        if b'\x1bM' in j:
            h = self.help(j)
            if h is not None:
                return h
        if not has_jp(t):
            return t
        return None


def main(jp_xbox, jp_iso, tw_iso, out, codec, C=None):
    r"""base_strings.bin / base_texts.bin in out (the pack's xlm folder); codec: tools\xl\chinese.py's (the pack's
    codes); C: a Chinese() already made"""
    import jp_program_strings as JS
    jx = open(os.path.join(jp_xbox, 'default.xbe'), 'rb').read()
    texts, slots, _ = JS.pairs(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(), jx)
    C = C or Chinese(jp_iso, tw_iso, jx)
    missing = []
    for src, dst in ((slots, 'base_strings.bin'), (texts, 'base_texts.bin')):
        got = []
        for va in sorted(src):
            j = src[va]
            t = C(j)
            if t is None:
                missing.append((dst, va, j))
                continue
            got.append((va, codec.encode_str(t)))
        if dst == 'base_texts.bin':
            have = {va for va, _ in got}
            got += [(va, codec.encode_str(t)) for va, t in EXTRA_TEXTS.items() if va not in have]
        else:
            # (the program's other Japanese strings the pack's own strings.bin and the pairing above leave: 討伐軍, the
            # death lines' names ...; not the Japanese name editor's kana)
            import chinese_maps
            us = open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read()
            done = {va for va, _ in got} | {va for va, _ in chinese_maps.STRING_SLOTS}
            for va, j in PK.xbe_jp_pointers(us, PK.xbe_sections(us)):
                if va in done or re.fullmatch('[ぁ-ゖァ-ヺ]', j.decode('cp932', 'replace')):
                    continue
                t = C(j)
                if t is not None:
                    got.append((va, codec.encode_str(t)))
                    done.add(va)
            # (the mode label at the screen's top right, Latin letters: kr_program.MODE_LABEL)
            got = [(va, s) for va, s in got if va != MODE_LABEL_VA] + [(MODE_LABEL_VA, MODE_LABEL)]
        krst_write(os.path.join(out, dst), got)
        print(f'  {dst}: {len(got)} Chinese strings')
    for dst, va, j in missing:
        print(f'  left English: {dst} {va:#x} {j.decode("cp932", "replace")[:50]!r}')
    return missing
