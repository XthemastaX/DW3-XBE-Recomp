r"""The program's own strings in Korean for 한국어's menus (lang\korean\xlm\base_strings.bin / base_texts.bin, read with
the Korean XL menus: src/game/lang_german.cpp ReadPack(4)): the Japanese pack's strings.bin / texts.bin (the Japanese
Xbox program's words, tools\xl\jp_program_strings.py), each Japanese string put to Korean.

    1. Moushouden's base program (SLPM_650.53) and the Korean one (SLPM_675.23) have the same strings in the same order:
       paired by the gaps between their string pointers (port_korean.string_pointers, as the Korean pack's own program
       strings). A Japanese string found there takes its Korean twin.
    2. Help lines (button codes ESC M n and words): word by word, the words paired from both programs' help lines.
    3. The Xbox's own words (saves, controllers ...) and a few short words the pairing can't place: by hand (HAND).
    4. A string with no kana or kanji (digits, marks): the same characters.
The Korean pack's own files (text, voices, korean_maps.py) are not read or changed.

    py -3 kr_program.py <Japanese Xbox folder> <Japanese XL disc> <Korean XL disc> [out]"""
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

ESC = re.compile(rb'(\x1b..)', re.S)

# the Xbox's own words and what the pairing leaves (Japanese -> Korean, the Korean disc's wording where it has the
# word: 되돌아가기, 결정, 종료, 플레이 데이터 ...); \n as the Japanese line breaks
HAND = {
    'その他勢力': '기타 세력', '魏': '위', '呉': '오', '蜀': '촉',
    '移動速度': '이동속도', '兵士': '병사', '武将': '장수', '一般兵': '일반병', '女兵': '여병', '剣兵': '검병',
    '攻撃': '공격', '好敵手': '호적수', 'イメージムービー': '이미지 무비', '２３　イメージムービー': '２３　이미지 무비',
    '新獲得': '신규획득', '不要': '불필요', '討伐軍': '토벌군', '残り': '남음',
    '画面内にある一番左の玉が見えるように、': '화면 안의 가장 왼쪽 구슬이 보이도록',
    'この状態から\x1bG3無双モード\x1bG7を再開します。\nよろしいですか？':
        '이 상태에서 \x1bG3무쌍 모드\x1bG7를 재개합니다.\n괜찮습니까?',
    'ＶＳモードを始めるには、\nコントローラが２つ必要です。': 'ＶＳ 모드를 시작하려면\n컨트롤러가 ２개 필요합니다.',
    '再開するにはコントローラが２つ必要です。': '재개하려면 컨트롤러가 ２개 필요합니다.',
    'ゲーム設定の各項目を初期の状態に戻します。よろしいですか？': '게임 설정의 각 항목을 초기 상태로 되돌립니다. 괜찮습니까?',
    'コントローラ端子%dの設定を初期の状態に\n戻します。よろしいですか？':
        '컨트롤러 단자%d의 설정을 초기 상태로\n되돌립니다. 괜찮습니까?',
    'サウンド設定の各項目を初期の状態に\n戻します。よろしいですか？': '사운드 설정의 각 항목을 초기 상태로\n되돌립니다. 괜찮습니까?',
    '画面の明るさを初期の状態に戻します。\nよろしいですか？': '화면 밝기를 초기 상태로 되돌립니다.\n괜찮습니까?',
    'ＶＳモードを終了します。よろしいですか？': 'ＶＳ 모드를 종료합니다. 괜찮습니까?',
    '\x1bG3神速\x1bG7を終了します。よろしいですか？': '\x1bG3신속\x1bG7을 종료합니다. 괜찮습니까?',
    '\x1bG3斬合\x1bG7を終了します。よろしいですか？': '\x1bG3참합\x1bG7을 종료합니다. 괜찮습니까?',
    'プレイデータを読み込めません。\n\x1bM0を押して続行してください。':
        '플레이 데이터를 불러올 수 없습니다.\n\x1bM0을 눌러 계속하십시오.',
    'プレイデータがあります。': '플레이 데이터가 있습니다.',
    'プレイデータがありません。': '플레이 데이터가 없습니다.',
    'プレイデータの保存に失敗しました。': '플레이 데이터 저장에 실패했습니다.',
    'プレイデータを保存しました。': '플레이 데이터를 저장했습니다.',
    'プレイデータを読み込みます。': '플레이 데이터를 불러옵니다.',
    'プレイデータを読み込みました。': '플레이 데이터를 불러왔습니다.',
    'プレイデータがありません。\n新規作成しますか？': '플레이 데이터가 없습니다.\n새로 만들겠습니까?',
    'プレイデータを上書き保存します。先に\n保存されていたプレイデータは失われます。\n上書きを続行しますか？':
        '플레이 데이터를 덮어쓰기 저장합니다.\n먼저 저장되어 있던 플레이 데이터는 사라집니다.\n덮어쓰기를 계속하겠습니까?',
    'プレイデータを読み込みます。\n先に保存していない場合、\n現在のプレイデータは失われます。\n読み込みを続行しますか？':
        '플레이 데이터를 불러옵니다.\n먼저 저장하지 않은 경우\n현재의 플레이 데이터는 사라집니다.\n불러오기를 계속하겠습니까?',
    '　　　　　　　　保存中': '　　　　　　　　저장 중',
    'プレイデータを読み込み中です。': '플레이 데이터를 불러오는 중입니다.',
    'プレイデータの保存を中止しました。': '플레이 데이터 저장을 중지했습니다.',
    'プレイデータの読み込みを中止しました。': '플레이 데이터 불러오기를 중지했습니다.',
    'プレイデータが保存されていませんが、\n保存せずに続行してよろしいですか？':
        '플레이 데이터가 저장되어 있지 않습니다.\n저장하지 않고 계속해도 괜찮습니까?',
    'プレイデータを保存しますか？': '플레이 데이터를 저장하겠습니까?',
    '中断して保存したプレイデータは、\n次に\x1bG1中断して保存\x1bG7したときや、\n\x1bG1ステージクリア後に保存\x1bG7したときに\n'
    '失われます。\n\x1bG3無双モード\x1bG7を開始してよろしいですか？':
        '중단하고 저장한 플레이 데이터는\n다음에 \x1bG1중단하고 저장\x1bG7했을 때나\n\x1bG1스테이지 클리어 후에 저장\x1bG7했을 때\n'
        '사라집니다.\n\x1bG3무쌍 모드\x1bG7를 시작해도 괜찮습니까?',
    '中断して保存したプレイデータは、\n次に\x1bG1中断して保存\x1bG7したときや、\n\x1bG1ステージクリア後に保存\x1bG7したときに\n'
    '失われます。\n\x1bG3フリーモード\x1bG7を開始してよろしいですか？':
        '중단하고 저장한 플레이 데이터는\n다음에 \x1bG1중단하고 저장\x1bG7했을 때나\n\x1bG1스테이지 클리어 후에 저장\x1bG7했을 때\n'
        '사라집니다.\n\x1bG3프리 모드\x1bG7를 시작해도 괜찮습니까?',
    'ゲームの保存に必要な空きブロックがありません。保存には%dブロック必要です。\n\x1bM0を押して保存せずに続けるか、\n'
    '\x1bM1を押して空きブロックを確保してください。':
        '게임 저장에 필요한 빈 블록이 없습니다. 저장에는 %d블록이 필요합니다.\n\x1bM0을 눌러 저장하지 않고 계속하거나\n'
        '\x1bM1을 눌러 빈 블록을 확보하십시오.',
    '\x1bG3%s\x1bG7軍、\x1bG1%s\x1bG7軍と戦闘開始！': '\x1bG3%s\x1bG7군, \x1bG1%s\x1bG7군과 전투 개시!',
    '\x1bG4%s\x1bG7「申し訳ありません…」': '\x1bG4%s\x1bG7「죄송합니다…」',
    '\x1bG2プレイヤー２\x1bG7のコントローラで\n\x1bM9\x1bM:を押して続行してください。':
        '\x1bG2플레이어２\x1bG7의 컨트롤러로\n\x1bM9\x1bM:을 눌러 계속하십시오.',
    'ゲームを終了します。\n途中の状態は保存されていませんが、\nよろしいですか？':
        '게임을 종료합니다.\n도중의 상태는 저장되어 있지 않습니다만\n괜찮습니까?',
    'ゲームを終了します。後で再開するために、\n途中の状態を保存しておきますか？':
        '게임을 종료합니다. 나중에 재개하기 위해\n도중의 상태를 저장해 두겠습니까?',
    '\x1bG2プレイヤー２\x1bG7を離脱して\n\x1bG2プレイヤー１\x1bG7のみのプレイに切り替えます。\nよろしいですか？':
        '\x1bG2플레이어２\x1bG7를 이탈시키고\n\x1bG2플레이어１\x1bG7만의 플레이로 전환합니다.\n괜찮습니까?',
    '\x1bG2プレイヤー２\x1bG7が参戦しました。': '\x1bG2플레이어２\x1bG7가 참전했습니다.',
    'ディスクに問題があります。\nディスクが汚れているか、\n傷ついている可能性があります。':
        '디스크에 문제가 있습니다.\n디스크가 더럽거나\n손상되었을 가능성이 있습니다.',
    'または\x1bG3民\x1bG7の全滅\n': '또는 \x1bG3백성\x1bG7의 전멸\n',
    '\x1bG1%s\x1bG7、\x1bG1副頭領\x1bG7の撃破\n': '\x1bG1%s\x1bG7, \x1bG1부두령\x1bG7의 격파\n',
    'または\x1bG3%s\x1bG7の敵本陣突入\n': '또는 \x1bG3%s\x1bG7의 적 본진 돌입\n',
    'または\x1bG1%s\x1bG7の敵本陣突入\n': '또는 \x1bG1%s\x1bG7의 적 본진 돌입\n',
    'または\x1bG3%s\x1bG7の降伏\n': '또는 \x1bG3%s\x1bG7의 항복\n',
    '\x1bG1%s\x1bG7の五関突破\n': '\x1bG1%s\x1bG7의 오관 돌파\n',
    '\x1bG3%s\x1bG7の五関突破\n': '\x1bG3%s\x1bG7의 오관 돌파\n',
    'または\x1bG3%s\x1bG7の破壊\n': '또는 \x1bG3%s\x1bG7의 파괴\n',
    '\x1bG3%s\x1bG7、\x1bG3%s\x1bG7、\x1bG3%s\x1bG7の死亡\n': '\x1bG3%s\x1bG7, \x1bG3%s\x1bG7, \x1bG3%s\x1bG7의 사망\n',
    '\x1bG1%s\x1bG7、\x1bG1%s\x1bG7、\x1bG1%s\x1bG7の撃破\n': '\x1bG1%s\x1bG7, \x1bG1%s\x1bG7, \x1bG1%s\x1bG7의 격파\n',
    'または\x1bG1%s\x1bG7の宛城脱出\n': '또는 \x1bG1%s\x1bG7의 완성 탈출\n',
    'または\x1bG3%s\x1bG7の宛城脱出\n': '또는 \x1bG3%s\x1bG7의 완성 탈출\n',
    '\x1bG3%s\x1bG7の死亡\n': '\x1bG3%s\x1bG7의 사망\n',
    '\x1bG1%s\x1bG7の撃破\n': '\x1bG1%s\x1bG7의 격파\n',
}
# the Korean disc's wording, shorter where the Xbox's box is narrower (the Opening's variation row: 편집내용으로 재생
# wrapped to a second line under its box)
SHORTER = {'編集内容で再生': '편집내용 재생'}
# the top right's mode label (character select, preparation, pause: drawn from the Latin letter sheet, 14 cells
# right-aligned; the mode names' table VA 0x21FFC0, Musou Mode's entry 0x21FFC4 -> "    MUSOU MODE"): the Korean
# name romanized with 한국어 (the user, 2 Dec), ASCII as the sheet draws it
MODE_LABEL_VA, MODE_LABEL = 0x21FFC4, b'  MUSSANG MODE'
# US texts the Japanese pack has no copy of (its hooks write the Japanese words themselves): the Musou ending's force
# "Wei" (lang_german.cpp Dw3JpEndingForce takes 위 / 오 / 촉 from the texts)
EXTRA_TEXTS = {0x1D20B4: '위'}
# help words the two programs' lines don't pair (Japanese -> Korean)
HELP_WORDS = {
    '戻る': '되돌아가기', '終了': '종료', '決定': '결정', '選択': '선택', 'ページ切り替え': '페이지 전환',
    'ソート': '정렬', '戦闘再開': '전투 재개', '勢力切替': '세력 전환', 'キャラクター選択': '캐릭터 선택',
    'ランキング表示': '랭킹표시', 'ステージ選択': '스테이지 선택', 'シナリオ選択': '시나리오 선택',
    'コース選択': '코스 선택', 'マップ回転': '지도 회전', '所有武器一覧': '소유무기 일람',
    '所有アイテム一覧': '소유아이템 일람', '取捨選択やり直し': '제거선택 다시하기',
}


def krst_read(p):
    d = open(p, 'rb').read()
    if d[:4] != b'KRST':
        return []
    n, = struct.unpack_from('<I', d, 4)
    out, o = [], 8
    for _ in range(n):
        va, ln = struct.unpack_from('<II', d, o)
        out.append((va, d[o + 8:o + 8 + ln]))
        o += 8 + ln
    return out


def krst_write(p, entries):
    with open(p, 'wb') as f:
        f.write(b'KRST' + struct.pack('<I', len(entries)))
        for va, s in entries:
            f.write(struct.pack('<II', va, len(s)) + s)


def has_jp(t):
    return bool(re.search('[぀-ヿ一-鿿々]', t))


class Korean:
    def __init__(self, jp_iso, kr_iso):
        jimg, kimg = discs.check_jp_xl(jp_iso), discs.check_kr_xl(kr_iso)
        self.je, self.ke = jimg.read(PK.JP_BASE_ELF), kimg.read(PK.KR_BASE_ELF)
        j2k = PK.string_pointers(self.je, self.ke)
        self.pairs = {j: PK.cstr(self.ke, struct.unpack_from('<I', self.ke, ko)[0]) for j, ko in j2k.items()}
        # help words, from the help lines both programs have (same codes, the words between them)
        self.words = dict(HELP_WORDS)
        for j, k in self.pairs.items():
            if b'\x1bM' not in j:
                continue
            a, b = ESC.split(j), ESC.split(k)
            if len(a) != len(b) or a[1::2] != b[1::2]:
                continue
            for x, y in zip(a[0::2], b[0::2]):
                x, y = x.strip(b' ').decode('cp932', 'replace').strip('　'), y.decode('euc-kr', 'replace').strip(' 　')
                if x and y and has_jp(x):
                    self.words.setdefault(x, y)

    def help(self, j):
        out = []
        for i, part in enumerate(ESC.split(j)):
            if i % 2:
                out.append(part)
                continue
            t = part.decode('cp932')
            lead, word, tail = re.match('^(　*)(.*?)(　*)$', t, re.S).groups()
            if not word:
                out.append(t.encode('euc-kr'))
                continue
            if word not in self.words:
                return None
            out.append((lead + self.words[word] + tail).encode('euc-kr'))
        return b''.join(out)

    def __call__(self, j):
        """a Japanese string (Shift-JIS bytes) -> Korean (EUC-KR bytes), or None"""
        try:
            if j.decode('cp932') in SHORTER:
                return SHORTER[j.decode('cp932')].encode('euc-kr')
        except UnicodeDecodeError:
            pass
        if j in self.pairs:
            return self.pairs[j]
        try:
            t = j.decode('cp932')
        except UnicodeDecodeError:
            return None
        if t in HAND:
            return HAND[t].encode('euc-kr')
        if b'\x1bM' in j:
            h = self.help(j)
            if h is not None:
                return h
        if not has_jp(t):
            try:
                return t.encode('euc-kr')
            except UnicodeEncodeError:
                return None
        return None


def main(jp_xbox, jp_iso, kr_iso, out=None, encode=None):
    r"""jp_xbox: the Japanese Xbox folder (its program's words paired with the US one's, as the Japanese pack's:
    tools\xl\jp_program_strings.py); encode: EUC-KR -> the pack's codes (the Korean XL menus' codec,
    tools\xl\xl_src.KrSrc.enc)"""
    import jp_program_strings as JS
    out = out or os.path.join(arch._ROOT, 'lang', 'korean', 'xlm')
    if encode is None:   # (on its own: the Korean XL menus' codec, as port_japanese_xl.py --kr makes it)
        import port_japanese_text as PJ, xl_src
        encode = xl_src.KrSrc(PJ.JpDisc(kr_iso, 'kr'), PJ.JpDisc(jp_iso)).enc
    texts, slots, _ = JS.pairs(open(os.path.join(arch.XBOX, 'default.xbe'), 'rb').read(),
                               open(os.path.join(jp_xbox, 'default.xbe'), 'rb').read())
    K = Korean(jp_iso, kr_iso)
    missing = []
    for src, dst in ((slots, 'base_strings.bin'), (texts, 'base_texts.bin')):
        got = []
        for va in sorted(src):
            j = src[va]
            k = K(j)
            if k is None:
                missing.append((dst, va, j))
                continue
            got.append((va, encode(k)))
        if dst == 'base_texts.bin':
            have = {va for va, _ in got}
            got += [(va, encode(t.encode('euc-kr'))) for va, t in EXTRA_TEXTS.items() if va not in have]
        else:
            got = [(va, s) for va, s in got if va != MODE_LABEL_VA] + [(MODE_LABEL_VA, MODE_LABEL)]
        krst_write(os.path.join(out, dst), got)
        print(f'{dst}: {len(got)} Korean strings')
    for dst, va, j in missing:
        print(f'  left English: {dst} {va:#x} {j.decode("cp932", "replace")[:50]!r}')
    return missing


if __name__ == '__main__':
    main(*sys.argv[1:5])
