// XL's Novice difficulty (research: notes/xl_novice.md). XL keeps the Xbox's 0..3 difficulty and adds a Novice flag:
// Novice = Easy (profile 0x2469C4 == 0) + the flag. Everything that reads only the difficulty treats Novice as Easy;
// the places that also read XL's flag are ported here (section 2b of the notes). XL content off: none of this runs.
//
// - The profile's flag lives beside the save (xl_items.bin, tagged block "XLNV", after the save slots' modes): the
//   Xbox profile has no free field (its +0x30 is another option), and the shipping build must still load the save.
// - The battle's copy is taken at battle setup (0x8773B, the Xbox's copy of the profile difficulty, XL 0x158928).
// - The Options' difficulty row and XL's Beginner Mode prompt set the profile flag (src/game/xl_options.cpp).
//
// XL's Very Hard is harder than the Xbox's (notes/xl_novice.md section 2a). Which one a Very Hard battle plays is the
// F1 setting "Very Hard" (xl_very_hard in settings.toml): follow XL content (default), always XL's, always the Xbox's,
// or picked in Options, where Settings > Difficulty then also offers VERY HARD (XL) (the profile's choice, saved in
// the same block). The rules themselves: src/game/xl_very_hard.cpp, on dw3::XlVeryHardRules().
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>
#include <string>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool& XlMode();
uint32_t XlNoticesTreasure();   // src/game/xl_notices.cpp
uint32_t XlNoticesTreasureJp();
void XlNoticesApply();
}

namespace {
constexpr uint32_t kProfileDifficulty = 0x2469C4, kBattleDifficulty = 0x41192C;
constexpr char kTag[4] = {'X', 'L', 'N', 'V'};
constexpr uint8_t kVersion = 2;   // 2: + the profile's VERY HARD (XL)

bool g_profile = false;   // the profile's Novice flag (as XL's 0x29C9C0)
bool g_battle = false;    // this battle's (as XL's 0x334AF8)
bool g_saved = false;     // xl_items.bin had the block (false: a file from before it, or no file)
uint32_t g_vh_mode = 0;   // F1 "Very Hard": 0 follow XL content, 1 XL's, 2 the Xbox's, 3 picked in Options
bool g_vh_profile = false;   // Options' VERY HARD (XL) chosen (setting 3)
bool g_vh_battle = false;    // this battle plays XL's Very Hard
}  // namespace

namespace dw3 {
// the profile's flag (the Options row and the Beginner prompt set it with the difficulty)
bool& XlNoviceProfile() { return g_profile; }
// Novice shown / chosen in Options: the flag and Easy
bool XlNoviceSelected() { return XlMode() && g_profile && ::kernel::R32(kProfileDifficulty) == 0; }
// this battle is on Novice (XL's "diff == 0 && flag")
bool XlNovice() { return XlMode() && g_battle && ::kernel::R32(kBattleDifficulty) == 0; }
// xl_items.bin had a Novice block (the save was written by a build with Novice)
bool XlNoviceSaved() { return g_saved; }

// F1 "Very Hard" (0 follow XL content, 1 XL's, 2 the Xbox's, 3 picked in Options)
uint32_t& XlVeryHardMode() { return g_vh_mode; }
// Settings > Difficulty offers VERY HARD (XL) as a 6th value: setting 3 with XL content on
bool XlVeryHardOptionsRow() { return g_vh_mode == 3 && XlMode(); }
// the profile's VERY HARD (XL) (with difficulty 3; set by that Options value)
bool& XlVeryHardXlProfile() { return g_vh_profile; }
// this battle is on Very Hard with XL's rules
bool XlVeryHardRules() { return g_vh_battle && ::kernel::R32(kBattleDifficulty) == 3; }
}  // namespace dw3

void XlNoviceWrite(std::ostream& f) {
    uint8_t h[8] = {uint8_t(kTag[0]), uint8_t(kTag[1]), uint8_t(kTag[2]), uint8_t(kTag[3]), kVersion, 2,
                    uint8_t(g_profile ? 1 : 0), uint8_t(g_vh_profile ? 1 : 0)};
    f.write(reinterpret_cast<const char*>(h), sizeof(h));
}
void XlNoviceRead(std::istream& f) {
    uint8_t h[6], d[255] = {};
    g_profile = false;
    g_vh_profile = false;
    g_saved = false;
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, kTag, 4) || h[4] < 1 || h[5] < 1 ||
        !f.read(reinterpret_cast<char*>(d), h[5]))
        return;   // a file from before it: not Novice
    g_profile = d[0] != 0;
    g_vh_profile = h[5] >= 2 && d[1] != 0;   // version 1: none
    g_saved = true;
    LOGI("novice: profile flag %d, VERY HARD (XL) %d from the save", int(g_profile), int(g_vh_profile));
}

namespace {
void Decide(uint32_t difficulty);
}

// [[hook]] at 0x8773B, battle setup copying the profile difficulty to the battle's (eax = it): the flag likewise
void Dw3XlNoviceBattle(X86Context& ctx, uint8_t* base) {
    (void)base;
    Decide(ctx.eax);
}

// a Continue (an interim save resumed: src/game/xl_bg_battle.cpp's InterimContinue) skips the setup above: the same
// from the restored battle difficulty
void XlNoviceContinue() { Decide(::kernel::R32(kBattleDifficulty)); }

namespace {
void Decide(uint32_t difficulty) {
    bool was = g_battle;
    g_battle = dw3::XlMode() && g_profile && difficulty == 0;
    if (g_battle || was) LOGI("novice: battle on %s", g_battle ? "NOVICE" : "the profile's difficulty");
    dw3::XlNoticesApply();   // XL's or the Xbox's battle notices (src/game/xl_notices.cpp)
    bool vh_was = g_vh_battle;
    bool xl = g_vh_mode == 0 ? bool(dw3::XlMode()) : g_vh_mode == 1 ? true : g_vh_mode == 2 ? false
                                                                   : dw3::XlMode() && g_vh_profile;
    g_vh_battle = difficulty == 3 && xl;
    if (g_vh_battle || vh_was) LOGI("very hard: battle on %s", g_vh_battle ? "XL's Very Hard" : "the Xbox's rules");
}
}  // namespace

// ---- what Novice changes in battle (notes/xl_novice.md section 2b) ----
namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;
}  // namespace

// [[hook]] at 0x419E4, enemy officers' growth divisor on Easy (ebp = 0x90): Novice 0xA0, smaller gains (XL 0x10FBC4)
// on_true 0x41A08
bool Dw3XlNoviceGrowth(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlNovice()) return false;
    ctx.ebp = 0xA0;
    return true;
}

// [[hook]] at 0x86DEA, unit setup (edx = side, eax = the unit, cx = its +0x232 base): on Novice the player's side
// also gets the +0x23C bonus that Normal gives the enemy (XL 0x159684). on_true 0x86E2F (esi -> +0x232)
bool Dw3XlNoviceUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edx != 0 || !dw3::XlNovice()) return false;
    ctx.esi = (ctx.esi & 0xFFFF0000u) | uint16_t(G<uint16_t>(ctx.eax + 0x23C) + uint16_t(ctx.ecx));
    return true;
}

// [[hook]] at 0x79D46, a drop's colour class set (esi = the drop): Novice, all plain grey (no blue / red pulse;
// XL 0x1522A8). XL's rare drops: src/game/xl_items.cpp's Dw3XlItemSpawn
void Dw3XlNoviceDropColour(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlNovice()) G<uint8_t>(ctx.esi + 0x10E) = 2;
}

// [[hook]] at 0x797F4, an item's pickup (eax = [esp + 4] = the code): on Novice the rare items' fixed codes (0x26..0x31,
// XL's 0xE0..0xEB) give a random item box, code 0x18 (XL 0x15254C)
void Dw3XlNovicePickup(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t code = ctx.eax & 0xFFFF;
    if (!((code >= 0x26 && code <= 0x31) || (code >= 0xE0 && code <= 0xEB)) || !dw3::XlNovice()) return;
    ctx.eax = (ctx.eax & 0xFFFF0000u) | 0x18;
    W32(ctx.esp + 4, ctx.eax);
    LOGI("novice: item box %02X opens as a random item", code);
}

// [[hook]] at 0x79700, a weapon box's pickup (eax = its code): on Novice every box rolls a random weapon, code 0x16
// (XL 0x1528C0)
void Dw3XlNoviceWeaponBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax != 0x16 && dw3::XlNovice()) ctx.eax = 0x16;
}

// [[hook]] at 0xE7ADB, a random weapon's item slots (edi, before the cap at 5): Novice 2 fewer (XL 0x1942CC)
void Dw3XlNoviceWeaponSlots(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlNovice()) return;
    int n = int(ctx.edi) > 5 ? 5 : int(ctx.edi);
    ctx.edi = uint32_t(n - 2 > 0 ? n - 2 : 0);
}

// [[hook]] at 0xC7A86, an item's level (esi = the row, the stage's level): Novice 2 rows lower (XL 0x1D0848)
void Dw3XlNoviceItemLevel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlNovice()) ctx.esi = int(ctx.esi) > 2 ? ctx.esi - 2 : 0;
}

// a stage message about to be shown (src/game/battle_msg_guard.cpp, type 1, line id): on Novice the rare item's
// notice reads XL's "A treasure chest has appeared!" (XL 0x227D10), as its box now gives a random item. XL's check
// compares the whole line with its own text, which the Japanese stage files match on every stage; the English ones
// never do, in three wordings: the Xbox's "A Special Item has been discovered!", XL's stages' "A valuable item has
// been found!" (colour on "item", one or two "!") and XL's program's "A valuable item has been found!". All three are
// taken here. With F1 "Battle notices: XL's wording" (src/game/xl_notices.cpp) on only.
void XlNoviceMessage(uint32_t lines, uint32_t id) {
    if (!dw3::XlNovice()) return;
    // Subtitles: Japanese (0x2469D0) with XL's Japanese text (tools/xl/port_japanese_text.py): XL's own check, the
    // stage line "~kichouhin~ no hakken houkoku ari!" (a valuable item found) -> "~takarabako~ shutsugen!"
    bool jp = R32(0x2469D0) == 1;
    uint32_t to = jp ? dw3::XlNoticesTreasureJp() : dw3::XlNoticesTreasure();
    uint32_t text = R32(lines + 4 * id);
    if (!to || !text || text == to) return;
    const char* s = static_cast<const char*>(::kernel::HostPtr(text));
    std::string t(s, strnlen(s, 256));
    bool special = t.find("Special Item") != std::string::npos && t.find("has been discovered") != std::string::npos;
    bool valuable = t.find("valuable") != std::string::npos && t.find("item") != std::string::npos &&
                    t.find("has been found") != std::string::npos;
    if (jp) {   // Shift-JIS: "kichouhin" and "hakken"
        special = false;
        valuable = t.find("\x8B\x4D\x8F\x64\x95\x69") != std::string::npos && t.find("\x94\xAD\x8C\xA9") != std::string::npos;
    }
    if (!special && !valuable) return;
    W32(lines + 4 * id, to);
    LOGI("novice: message %u reads \"treasure chest\"", id);
}
