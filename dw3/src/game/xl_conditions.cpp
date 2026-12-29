// The Preparation screen's Conditions page for XL stages, as XL writes it (XL mode on). XL rewrote the page: defeat
// lines say "killed", and many stages name their leaders ("Dian Wei and Xu Zhu are defeated", "or all civilians are
// eliminated"). Its rules are per XL slot in SLUS_206.17 0x1F3180 (strings around file 0x1CD9A0); the stages ported so
// far are in kRules, by the Xbox slot that holds them. The Xbox builds the page at 0x29720 into four 128 byte lines
// (victory, its "or ..." line, defeat, its line) and joins them at 0x29AE8; for an XL stage the hook there writes
// XL's four instead. A real Xbox would need room for XL's text in the executable (a new section, later); there the
// port script's patches give the victory lines of slots 43-45 only.
// The page is English with the Subtitles setting alone: 0x29720 reads only the English names (0x237568) and never the
// language (0x2469D0). With the LANGUAGE row's 日本語 (its pack draws Shift-JIS text with the kanji routine) XL's lines
// are the Japanese XL disc's (formats.bin: tools/xl/port_japanese_xl.py) with the officers' Japanese names.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp: XL's German line for an English one (or en)
uint32_t ServedPack();                       // src/game/lang_german.cpp: 3 with 日本語
}

namespace {

// the four lines, from the stack pointer at 0x29AE8
constexpr uint32_t kVictory = 0x10C, kVictoryOr = 0x0C, kDefeat = 0x18C, kDefeatOr = 0x8C, kLine = 128;
constexpr uint32_t kSides = 0x3986F8, kSideSize = 0x47B8, kObjectSize = 0x48;  // unit object pointers per side
constexpr uint32_t kOfficers = 0x238778, kNames = 0x237568;                   // officer table (15 bytes), name pointers
constexpr uint32_t kNameIndex = 0x32CFD4;  // the page's name per side and object (3 each): its pictures read them
constexpr uint32_t kSlot = 0x4117A4;

constexpr const char* kCivilians = "or all \x1bG3" "civilians\x1bG7 are eliminated\n";
constexpr const char* kDongZhuoEscapes = "or \x1bG3" "Dong Zhuo\x1bG7 escapes\n";
constexpr const char* kLiuBeiEscapes = "or \x1bG1" "Liu Bei\x1bG7 escapes\n";   // XL 0x2CD320 with Liu Bei (Chang Ban)

struct Rule {
    uint32_t slot;      // the Xbox slot holding the XL stage
    uint32_t xl_slot;   // XL's own
    int leaders[4];     // side 1's objects named in the victory line (-1: none; every one given)
    const char* victory_or;
    const char* defeat_or;
    // a whole line in place of the usual one (nullptr: none): victory with side 0's leader's name, defeat with side 1's
    // (XL's Diao Chan's Escape: "<Diao Chan> breaks through the five gates", XL SLUS 0x2CD280 / 0x2CD2D0)
    const char* victory_line = nullptr;
    const char* defeat_line = nullptr;
};
constexpr const char* kGatesOwn = "\x1bG3%s\x1bG7 breaks through the five gates\n";
constexpr const char* kGatesEnemy = "\x1bG1%s\x1bG7 breaks through the five gates\n";
constexpr Rule kRules[] = {
    {0, 56, {1, 2, 3, -1}, "", kCivilians},  // Battle of Ru Nan, Yellow Turbans: the three Han leaders
    {1, 57, {0, 1, 2, -1}, "", ""},          // Battle of Ru Nan, Nanman
    {2, 59, {0, -1, -1, -1}, "", ""},        // Hu Lao Gate, the coalition (XL's generic case): Dong Zhuo
    {3, 58, {0, 1, 2, 3}, "", ""},           // Hu Lao Gate, Dong Zhuo: the coalition's four leaders
    {57, 60, {0, 1, -1, -1}, "", ""},        // Hu Lao Gate, the Nanman (src/game/xl_variant.cpp): side 1's first two (XL 0x2CD490)
    {4, 61, {0, 1, -1, -1}, "", kCivilians},  // Surprise Attack (Zhang Jiao): two leaders, or civilians eliminated
    {6, 62, {0, 1, -1, -1}, kDongZhuoEscapes, ""},  // Wan Castle (Dong Zhuo): Zhang Xiu and Liu Bei, or Dong Zhuo escapes
    {8, 63, {0, 1, -1, -1}, "", ""},          // Wu Territory (Meng Huo's Nanman): two leaders
    {28, 82, {0, -1, -1, -1}, "", ""},        // Mt. Ding Jun (Dong Zhuo): XL's generic case, Liu Bei
    {35, 88, {0, -1, -1, -1}, "", ""},        // Jie Ting (Yuan Shao): XL's generic case (0x1F3180 has no case for 88)
    {41, 93, {0, -1, -1, -1}, "", ""},        // Wu Zhang Plains (Dong Zhuo): XL's generic case (none for 92-94)
    {42, 94, {0, -1, -1, -1}, "", ""},        // Wu Zhang Plains (Yuan Shao): XL's generic case
    {19, 76, {0, 1, -1, -1}, "", ""},         // Assault on Cheng Du (Meng Huo): side 1's first two (XL 0x1F42CC, 0x2CD490)
    {21, 77, {0, -1, -1, -1}, "", ""},        // Tong Gate (Dong Zhuo): XL's generic case (none for 77-79)
    {25, 81, {0, 1, -1, -1}, "", ""},         // Fan Castle (Yuan Shao): side 1's first two (XL 0x1F43C4)
    {37, 89, {0, 1, -1, -1}, "", ""},         // You Ting (Zhu Rong): side 1's first two (XL 0x1F499C)
    // Diao Chan's Escape (XL 0x1F3E44 / 0x1F3E88): Lu Bu's side loses when Diao Chan breaks through the five gates;
    // Diao Chan's side wins by breaking through them (XL clears the other side's name picture)
    {12, 66, {0, -1, -1, -1}, "", "", nullptr, kGatesEnemy},
    {13, 67, {-1, -1, -1, -1}, "", "", kGatesOwn, nullptr},
    {32, 86, {0, -1, -1, -1}, "", kCivilians},   // Nanman Campaign (Zhang Jiao): Meng Huo, or civilians eliminated
    // Nanman Campaign (Meng Huo): Liu Bei, Zhuge Liang and Sun Shang Xiang; the first two when Meng Huo or Zhu Rong is
    // played (XL 0x1F44FC: see Dw3XlConditions)
    {33, 87, {0, 1, 2, -1}, "", ""},
    {10, 64, {0, -1, -1, -1}, "", ""},        // Guan Du (Dong Zhuo): XL's generic case, Cao Cao
    {11, 65, {0, -1, -1, -1}, "", ""},        // Guan Du (Yuan Shao): XL's generic case, Cao Cao
    {39, 90, {0, -1, -1, -1}, "", ""},        // He Fei Castle (Lu Bu): Sun Ce; the defeat line: see Dw3XlConditions
    {40, 91, {0, 1, -1, -1}, "", ""},         // He Fei Castle (Meng Huo): Cao Cao and Zhuge Liang (XL 0x1F4BC0)
    {58, 92, {0, -1, -1, -1}, "", ""},        // He Fei Castle (Zhu Rong; the variant 58 as 39): XL's generic case
    {23, 78, {0, -1, -1, -1}, "", ""},        // He Fei (Dong Zhuo): XL's generic case, Sun Ce
    {24, 79, {0, -1, -1, -1}, "", ""},        // He Fei (Yuan Shao): XL's generic case, Sun Quan
    {59, 80, {0, 1, -1, -1}, "", ""},         // He Fei (Zhu Rong; the variant 59 as 23): Sun Ce and Da Qiao (XL 0x1F4344)
    {30, 83, {0, -1, -1, -1}, "", ""},        // Yi Ling (Lu Bu's): XL's generic case, Liu Bei
    {31, 84, {0, -1, -1, -1}, "", kCivilians},  // Yi Ling (Zhang Jiao): Liu Bei, or all civilians are eliminated
    {60, 85, {0, 1, -1, -1}, "", ""},         // Yi Ling (Meng Huo; the variant 60 as 30): Sun Quan and Zhuge Liang
    {14, 68, {0, -1, -1, -1}, "", kLiuBeiEscapes},  // Chang Ban (Dong Zhuo): Liu Bei, or Liu Bei escapes (XL 0x1F3ED4)
    {15, 69, {0, -1, -1, -1}, "", kLiuBeiEscapes},  // Chang Ban (Yuan Shao): the same (XL 0x1F3F0C)
    {61, 70, {0, -1, -1, -1}, "", kCivilians},      // Chang Ban (Zhang Jiao; the variant 61 as 14): Yuan Shao, or civilians
    // Chi Bi (map 8, the Xbox's three sides; XL 0x1F4008-0x1F422C; side 0's / 1's second object: XL gp 0x2F25B8 /
    // 0x2F6D70, one side apart)
    {16, 72, {0, -1, -1, -1}, "", ""},        // Lu Bu's: Dong Zhuo; the defeat line as XL 90's (Lu Bu and Diao Chan)
    {17, 73, {0, 1, -1, -1}, "", ""},         // Dong Zhuo's: Lu Bu and side 1's second (Diao Chan)
    {18, 74, {0, -1, -1, -1}, "", kCivilians},  // Zhang Jiao's: Cao Cao, or all civilians are eliminated
    // the fourth sides (variants on the stage select's fourth side, src/game/xl_fourth_side.cpp)
    {62, 71, {0, 1, -1, -1}, "", kLiuBeiEscapes},  // Chang Ban (Meng Huo; 62 as 14): two leaders, or Liu Bei escapes (XL 0x1F3F64)
    {63, 75, {0, 1, -1, -1}, "", ""},             // Chi Bi (Zhu Rong; 63 as 18): two leaders (XL 0x1F4248)
    {43, 95, {0, -1, -1, -1}, "", kCivilians},  // The Mountain Bandit Campaign (Zhang Jiao)
    {44, 96, {0, 1, -1, -1}, "", ""},           // Raid on the Rogue Fortress (Dong Zhuo): Dian Wei and Xu Zhu
    {45, 97, {0, 1, -1, -1}, "", ""},           // Wu Navy Skirmish (Zhu Rong): Zhou Yu and Xiao Qiao
};

// the name index of a side's unit object (0xFF: none)
uint32_t NameOf(uint32_t side, uint32_t object) {
    uint32_t unit = ::kernel::R32(kSides + side * kSideSize + object * kObjectSize);
    if (!unit) return 0xFF;
    return ::kernel::G<uint8_t>(kOfficers + ::kernel::R16(unit + 0xA) * 15);
}

// (日本語: the officer's Japanese name, the table's second half (name + 256) as the Japanese program's page uses)
const char* Name(uint32_t index) {
    const uint32_t at = dw3::ServedPack() >= 3 ? index + 256 : index;
    uint32_t p = index == 0xFF ? 0 : ::kernel::R32(kNames + 4 * at);
    return p ? static_cast<const char*>(::kernel::HostPtr(p)) : "";
}

void Put(uint32_t at, const char* text) {
    char line[kLine] = {};
    std::snprintf(line, sizeof(line), "%s", dw3::GermanFormat(text));
    std::memcpy(::kernel::HostPtr(at), line, sizeof(line));
}

}  // namespace

int XlVariantSlot();   // src/game/xl_variant.cpp

namespace {
const Rule* XlRule() {
    if (!dw3::XlXtreme()) return nullptr;
    uint32_t slot = ::kernel::G<uint8_t>(kSlot);
    if (int v = XlVariantSlot(); v >= 0) slot = uint32_t(v);   // a variant (Hu Lao Gate's Nanman side, 57) runs as its base slot
    for (const auto& r : kRules)
        if (r.slot == slot) return &r;
    return nullptr;
}
}  // namespace

// [[hook]] at 0x2975D, the page's names filled (0x32CFD4), before the stock lines are written (on_true 0x29AE8): a
// stage with an XL rule skips them, its lines come from Dw3XlConditions. The stock ones could crash in XL mode: the
// overlay carries the real-Xbox install's victory formats (slots 43-45, two names in one, filled by that install's
// code patch), which the PC build's stock code fills with one name, so the second read whatever lay on the stack.
bool Dw3XlConditionsSkip(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlRule() != nullptr;
}

// [[hook]] at 0x29AE8, the four lines written, before they are joined
void Dw3XlConditions(X86Context& ctx, uint8_t* base) {
    (void)base;
    const Rule* rule = XlRule();
    if (!rule) return;
    char line[kLine];
    // victory: side 1's leaders, as many as XL names
    uint32_t names[4];
    int n = 0;
    for (int k = 0; k < 4 && rule->leaders[k] >= 0; k++) names[n++] = NameOf(1, uint32_t(rule->leaders[k]));
    // XL 87 (0x1F44FC): two names when a player is Meng Huo (35) or Zhu Rong (36), else three
    if (rule->xl_slot == 87)
        for (uint32_t p = 0; p < 2; p++) {
            uint32_t ch = ::kernel::R32(0x411810 + 0x78 * p);
            if (::kernel::G<uint8_t>(0x41181C + 0x78 * p) && (ch == 35 || ch == 36)) n = 2;
        }
    // the page's name pictures over the map, 3 a side: the game filled side 1's with its first three units (0x29747),
    // so the ones past XL's leaders are cleared (-1, the game's none), or a third unit shows as a leader (Wu
    // Territory's Ma Su)
    for (int k = 0; k < 3; k++) ::kernel::W32(kNameIndex + 4 * (3 + k), k < n ? names[k] : 0xFFFFFFFFu);
    if (rule->victory_line)
        std::snprintf(line, sizeof(line), dw3::GermanFormat(rule->victory_line), Name(NameOf(0, 0)));
    else if (n == 0)
        line[0] = 0;
    else if (n == 1)
        std::snprintf(line, sizeof(line), dw3::GermanFormat("\x1bG1%s\x1bG7 is defeated\n"), Name(names[0]));
    else if (n == 2)
        std::snprintf(line, sizeof(line), dw3::GermanFormat("\x1bG1%s\x1bG7 and \x1bG1%s\x1bG7 are defeated\n"), Name(names[0]),
                      Name(names[1]));
    else if (n == 3)
        std::snprintf(line, sizeof(line), dw3::GermanFormat("\x1bG1%s\x1bG7, \x1bG1%s\x1bG7, and \x1bG1%s\x1bG7 are defeated\n"),
                      Name(names[0]), Name(names[1]), Name(names[2]));
    else   // XL's four-name line (SLUS 0x2CD450: Hu Lao Gate, Dong Zhuo's side)
        std::snprintf(line, sizeof(line),
                      dw3::GermanFormat("\x1bG1%s\x1bG7, \x1bG1%s\x1bG7, \x1bG1%s\x1bG7 and \x1bG1%s\x1bG7 are defeated\n"),
                      Name(names[0]), Name(names[1]), Name(names[2]), Name(names[3]));
    Put(ctx.esp + kVictory, line);
    Put(ctx.esp + kVictoryOr, rule->victory_or);
    // defeat: side 0's leader is killed (or the stage's own line, with side 1's leader: XL then clears side 0's first
    // name picture, 0x1F3E60)
    if (rule->defeat_line) {
        std::snprintf(line, sizeof(line), dw3::GermanFormat(rule->defeat_line), Name(NameOf(1, 0)));
        ::kernel::W32(kNameIndex, 0xFFFFFFFFu);
    } else {
        std::snprintf(line, sizeof(line), dw3::GermanFormat("\x1bG3%s\x1bG7 is killed\n"), Name(NameOf(0, 0)));
    }
    Put(ctx.esp + kDefeat, line);
    Put(ctx.esp + kDefeatOr, rule->defeat_or);
    // XL 90 (0x1F4A18) and 72: with Lu Bu (12) or Diao Chan (9) played, "or <Diao Chan> is killed" after Lu Bu's line;
    // otherwise both in one line, "<Lu Bu> and <Diao Chan> are killed" (side 0's first two)
    if (rule->xl_slot == 90 || rule->xl_slot == 72) {   // XL 72 (Chi Bi, Lu Bu's: 0x1F4008) the same
        bool played = false;
        for (uint32_t p = 0; p < 2; p++) {
            uint32_t ch = ::kernel::R32(0x411810 + 0x78 * p);
            if (::kernel::G<uint8_t>(0x41181C + 0x78 * p) && (ch == 12 || ch == 9)) played = true;
        }
        if (played) {
            std::snprintf(line, sizeof(line), dw3::GermanFormat("or \x1bG3%s\x1bG7 is killed\n"), Name(NameOf(0, 1)));
            Put(ctx.esp + kDefeatOr, line);
        } else {
            std::snprintf(line, sizeof(line), dw3::GermanFormat("\x1bG3%s\x1bG7 and \x1bG3%s\x1bG7 are killed\n"), Name(NameOf(0, 0)),
                          Name(NameOf(0, 1)));
            Put(ctx.esp + kDefeat, line);
        }
    }
}

// XL's slot for an Xbox slot (src/game/xl_warrior.cpp's officer lists): with XL content on, the XL stage the slot holds
// (57: the Hu Lao Gate Nanman variant); otherwise, and for slots without an XL stage, the same number (XL's original
// battles have the Xbox's slots)
uint32_t XlSlotOf(uint32_t slot) {
    if (dw3::XlXtreme())
        for (const auto& r : kRules)
            if (r.slot == slot) return r.xl_slot;
    return slot;
}
