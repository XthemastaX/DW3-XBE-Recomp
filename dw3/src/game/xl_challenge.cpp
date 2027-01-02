// XL's Challenge mode (notes\xl_challenge.md). Challenge asks Original / Xtreme as Musou and Free do
// (src/game/xl_mode.cpp, Dw3XtremeSelect). Original is the Xbox's own menu (XL's Original list unchanged: Endurance,
// Time Attack). Xtreme (XL mode on, where the overlay gives the menu XL's picture file 2027 in place of 0x4F9) lists
// XL's Speed Demon, Balancing Act, Combo Mania and Ironman as XL's picker does (SLUS 0x219EC0 with 4 rows): its nine
// picture slots take XL's Xtreme pictures, and the row builder (0x34C10) and row draw (0x34810) are done here for 4
// rows at XL's places. Picking one starts its stage (src/game/xl_variant.cpp runs it on the Xbox's challenge slots).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <iterator>
#include <fstream>
#include <istream>
#include <ostream>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
const char* GermanFormat(const char* en);              // src/game/lang_german.cpp: the pack's line, else en
uint32_t ServedPack();                                 // src/game/lang_german.cpp: 3 with 日本語
}
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/xl_bodyguards.h"
#include "game/menu_mouse.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
bool GuardChallenge();   // src/game/guard_challenge.cpp: a challenge for two to four
// ... Balancing Act there: each frame's falls, players 1 to 4 (n from 0) who stand on the bridge, their K.O.s, whose an enemy's fall is
void ChallengeBridgeFrame(X86Context& ctx);
uint32_t ChallengeOnDeck(int n);
int ChallengeKos();
uint32_t ChallengeFelled(uint32_t target);
bool ChallengeMate(uint32_t p);         // ... player p + 1's Warrior is one who joined
bool ChallengeAgain(uint32_t stage);    // ... CHANGE PLAYER with the select more can join at
void ChallengeEnding();                 // ... the end screen is up
int ChallengePoints();                  // ... Combo Mania: everyone's added
// src/game/guard_records.cpp: their own records, by the ranking pages' category - 3; false: the run doesn't count
bool GuardRecord(int list, uint32_t value);
uint32_t GuardRecordBest(int list);
bool GuardRecordsBuild(int cat);
}

namespace {
constexpr int kRows = 4;
// the picker's state (as the Xbox's: notes)
constexpr uint32_t kTex = 0x371B50;      // 9 pictures' TEX0, 8 bytes each
constexpr uint32_t kSlideOn = 0x371B30, kSlideT = 0x371BBC, kCursor = 0x371BC0, kPulse = 0x371BC4,
                   kFlash = 0x371BB4, kPreview = 0x371B44, kChoice = 0x371B48;
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;
constexpr uint32_t kSprite = 0xC9460, kPacket = 0xC8B60, kSend = 0xE7390, kName = 0x7FC20, kDigits = 0x8A3A0;
constexpr uint32_t kZ = 0x384, kRowSize = 0x9A0;
// the rows' packets: low memory (the draw chain keeps 28-bit addresses), .xlitem + 0x89000 (tools/xl/items_xbe.py)
constexpr uint32_t kRowsAt = 0x63B000;
// XL 2027's pictures for slots 0-8 in Xtreme: background, left strip, title, short bar, short overlay, the four
// names, the labels, (the Original previews, unused)
constexpr uint32_t kXtremePictures[9] = {0, 1, 2, 5, 6, 8, 9, 11, 12};

struct Record {
    uint32_t holder = 0x100;   // the character (0x100: none)
    uint32_t value = 0;
};
// XL's rankings, types 2-5 (Speed Demon's by time, fastest first; the others highest first): top 10 each, kept in
// xl_items.bin beside the save (src/game/xl_items.cpp). #1 is the menu's, the pause screen's and the split's record.
constexpr int kRanks = 10;
Record g_ranks[kRows][kRanks];
int g_last_rank = -1;          // the last run's place (its row on the ranking page), -1 none
// Ironman (XL type 5: Speed Demon, Balancing Act, Combo Mania back to back; XL 0x157BC4, challvs 0x5A7FB0): the stages'
// scores, whether the next stage follows these results, the BG Healing Scroll earned (a bodyguard item: given once
// XL's bodyguards are ported; saved in xl_items.bin after the rankings)
struct Iron {
    int score[3] = {};
    bool scored = false;   // this battle's stage scored (at the end screen)
} g_iron;
bool g_bg_scroll_earned = false;
int IronTotal(int n) {   // XL 0x144CE0: the first n stages' sum, 9999 at most
    int t = 0;
    for (int i = 0; i < n && i < 3; i++) t += g_iron.score[i];
    return std::min(t, 9999);
}
constexpr const char* kNames[kRows] = {"Speed Demon", "Balancing Act", "Combo Mania", "Ironman"};
int g_type = -1;               // the Xtreme challenge picked (0 Speed Demon .. 3 Ironman), -1 none
bool Ironman() { return ::kernel::G<uint16_t>(0x411928) == 10 && g_type == 3; }
uint32_t g_text = 0;           // guest buffer for a value's text

bool Xtreme() { return dw3::XlXtreme(); }

uint32_t Packet(int row, uint32_t buffer) { return kRowsAt + uint32_t(row * 2 + int(buffer)) * kRowSize; }

uint32_t Tex(int slot, int half) { return ::kernel::R32(kTex + uint32_t(slot) * 8 + uint32_t(half) * 4); }

// a sprite of picture slot `slot`'s (u, v, w, h) over (x0, y0)-(x1, y1)
void Sprite(X86Context& ctx, uint32_t sp, int slot, int u, int v, int w, int h, int x0, int y0, int x1, int y1) {
    ::kernel::CallGuest(ctx, kSprite, {sp, Tex(slot, 0), Tex(slot, 1), uint32_t(x0), uint32_t(y0), kZ, uint32_t(u),
                                       uint32_t(v), uint32_t(w), uint32_t(h), 2, 0, 1});
    ::kernel::G<uint16_t>(sp + 0x80) = uint16_t(x0 << 4), ::kernel::G<uint16_t>(sp + 0x82) = uint16_t(y0 << 4);
    ::kernel::G<uint16_t>(sp + 0x90) = uint16_t(x1 << 4), ::kernel::G<uint16_t>(sp + 0x92) = uint16_t(y1 << 4);
}

void Colour(uint32_t sp, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    ::kernel::G<uint8_t>(sp + 0x70) = r, ::kernel::G<uint8_t>(sp + 0x71) = g, ::kernel::G<uint8_t>(sp + 0x72) = b;
    ::kernel::G<uint8_t>(sp + 0x73) = a;
}
}  // namespace

// Ironman's BG Healing Scroll earned (src/game/xl_items.cpp gives it to saves from before the bodyguards had it)
bool XlBgScrollEarned() { return g_bg_scroll_earned; }

// the Xtreme challenge being played (0 Speed Demon, 1 Balancing Act, 2 Combo Mania, 3 Ironman), -1 none
int XlChallengeType() { return ::kernel::G<uint16_t>(0x411928) == 10 ? g_type : -1; }

// for the mouse (src/game/menu_mouse.cpp)
int dw3::XlChallengeRows() { return Xtreme() ? kRows : 0; }

// [[hook]] at 0x35087, the menu's picture esi found in its bank (eax, from 0xD88A0(bank ebx, esi)): in Xtreme, XL's
// Xtreme pictures (the bank is XL's 2027 there)
void Dw3XlChallengePicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Xtreme() || ctx.esi > 8) return;
    // (日本語: slot 8, unused in Xtreme, takes picture 10: the Japanese XL disc's 最高ポイント, Combination's and the
    // Triathlon's label, as Moushouden shows them)
    uint32_t pic = ctx.esi == 8 && dw3::ServedPack() >= 3 ? 10 : kXtremePictures[ctx.esi];
    ctx.eax = ::kernel::CallGuest(ctx, 0xD88A0, {ctx.ebx, pic});
}

// [[hook]] at 0x34C10, the rows' packets built (on_true 0x34E64, a ret): in Xtreme, 4 rows, here
bool Dw3XlChallengeBuild(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Xtreme()) return false;
    if (!g_text) g_text = mem::AllocSystem(32, 16);
    ::kernel::W32(kSlideOn, 0), ::kernel::W32(kPulse, 0), ::kernel::W32(kSlideT, 0);
    ::kernel::W32(kCursor, kRows), ::kernel::W32(kFlash, 0xFFFFFFFF);
    for (int row = 0; row < kRows; row++)
        for (uint32_t b = 0; b < 2; b++) {
            uint32_t pk = Packet(row, b);
            ::kernel::CallGuest(ctx, kPacket, {pk, kRowSize / 16 - 1});
            // the record holder's name and the value: set up as the game's builder does
            ::kernel::CallGuest(ctx, kName, {2, 0, 3, 0x280, 0x1C0, kZ, 0x60, 0x18, pk + 0x290, 1});
            ::kernel::CallGuest(ctx, kDigits, {pk + 0x360, 8, 0x280, 0x1C0, kZ, 0x10, 0x18, 0x1D299E});
        }
    LOGI("challenge: Xtreme list (%d rows)", kRows);
    return true;
}

// [[hook]] at 0x34810, the rows drawn (on_true 0x34C0A, a ret): in Xtreme, 4 rows at XL's places (XL 0x21BA80 with
// n = 4: rows 0x52 apart from 0x48, the short bar, the names stretched 64 -> 80 lines, BEST TIME for Speed Demon and HI
// SCORE for the others, the slide staggered by 12 frames from the bottom row)
bool Dw3XlChallengeRows(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Xtreme()) return false;
    if (!::kernel::R32(kSlideOn)) return true;   // rows off (as the game's own check)
    uint32_t buffer = ::kernel::R32(kBuffer) & 1, list = kLists + buffer * 32;
    int t = int(::kernel::R32(kSlideT));
    for (int row = 0; row < kRows; row++) {
        uint32_t pk = Packet(row, buffer);
        int s = std::clamp(t - (kRows - 1 - row) * 12, 0, 20);
        int x = s * 0x270 / 20 - 0x270, y = row * 0x52 + 0x48, h = 0x52;
        Sprite(ctx, pk + 0x10, 3, 0, 0, 8, h, x, y, x + 0x240, y + h);                       // the bar
        Sprite(ctx, pk + 0xB0, 3, 8, 0, 0x28, h, x + 0x240, y, x + 0x270, y + h);            // its end
        // with 日本語 Moushouden's row (the user's PS2 captures, 30 Nov): its picture (the name at the left, the
        // description on the top line: tools/xl/port_japanese_xl.py, 416 wide narrowed into the cell) drawn 416 x 64
        // again from x + 75, and the record on the bottom line: its label (ベストタイム / 最高撃破数 / 最高ポイント:
        // slot 8 = picture 10), the holder's name and the value under the description
        const bool ja = dw3::ServedPack() >= 3;
        if (ja) Sprite(ctx, pk + 0x150, 5, 0, row * 0x40, 0x180, 0x40, x + 75, y + 8, x + 75 + 416, y + 8 + 64);
        else Sprite(ctx, pk + 0x150, 5, 0, row * 0x40, 0x180, 0x40, x + 0x48, y, x + 0x1C8, y + 0x50);   // the name
        if (ja)
            Sprite(ctx, pk + 0x1F0, row >= 2 ? 8 : 6, 0, row == 0 ? 0x18 : 0, 0x80, 0x18, x + 220, y + 46, x + 348, y + 70);
        else Sprite(ctx, pk + 0x1F0, 6, 0, row == 0 ? 0x18 : 0, 0x80, 0x18, x + 0x1C8, y + 8, x + 0x248, y + 0x20);
        const Record& r = g_ranks[row][0];
        ::kernel::CallGuest(ctx, kName, {0, r.holder, 3, uint32_t(x + (ja ? 372 : 0x1F0)), uint32_t(y + (ja ? 46 : 0x1C)),
                                         kZ, 0x60, 0x18, pk + 0x290, 1});
        char text[32];
        if (row == 0) {   // Speed Demon: a time (frames)
            int v = int(r.value);
            std::snprintf(text, sizeof(text), "%2d'%02d\"%02d", v / 3600, v / 60 % 60, v % 60 * 100 / 60);
        } else {
            std::snprintf(text, sizeof(text), "%8d", int(r.value));
        }
        std::memcpy(::kernel::HostPtr(g_text), text, std::strlen(text) + 1);
        ::kernel::CallGuest(ctx, kDigits, {pk + 0x360, 8, uint32_t(x + 0x1C8), uint32_t(y + (ja ? 0x2E : 0x32)), kZ,
                                           0x10, 0x18, g_text});
        // the cursor's overlay
        Sprite(ctx, pk + 0x860, 4, 0, 0, 8, h, x, y, x + 0x240, y + h);
        Sprite(ctx, pk + 0x900, 4, 8, 0, 0x28, h, x + 0x240, y, x + 0x270, y + h);
        if (::kernel::R32(kCursor) == uint32_t(row)) {
            int a = int(::kernel::R32(kFlash));
            if (a < 0) {
                int p = int(::kernel::R32(kPulse));
                a = (p < 0x40 ? p : 0x80 - p) * 16 / 64;
            }
            Colour(pk + 0x860, 0x80, 0x80, 0x40, uint8_t(a)), Colour(pk + 0x900, 0x80, 0x80, 0x40, uint8_t(a));
        } else {
            Colour(pk + 0x860, 0, 0, 0, 0x50), Colour(pk + 0x900, 0, 0, 0, 0x50);
        }
        ::kernel::CallGuest(ctx, kSend, {list, pk, kRowSize / 16, 0, 0, 0});
    }
    return true;
}

// [[hook]] at 0x34ED9, the rows' slide counted (eax = [0x371BBC], compared with 0x20, the 2-row end): XL's
// (n - 1) * 12 + 20 = 56 for 4 rows (on_true 0x34EE1, the slide going on)
bool Dw3XlChallengeSlide(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Xtreme() && int(ctx.eax) < (kRows - 1) * 12 + 20;
}

// [[hook]] at 0x34F34, a frame's background and preview about to be drawn: XL shows no preview in Xtreme
void Dw3XlChallengePreview(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (Xtreme()) ::kernel::W32(kPreview, 2);
}

// [[hook]] at 0x3535E, up from the top row (edi set to 1): to the last of 4
void Dw3XlChallengeUpWrap(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Xtreme()) ctx.edi = kRows - 1;
}

// [[hook]] at 0x35394, down (cursor edi): over 4 rows (on_true 0x3539E, where the cursor is stored)
bool Dw3XlChallengeDown(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Xtreme()) return false;
    ctx.edi = ctx.edi >= uint32_t(kRows - 1) ? 0 : ctx.edi + 1;
    return true;
}

// [[hook]] at 0x353C6, a challenge confirmed (cursor edi): the game's own confirm goes on (the choice to 0x371B48);
// in Xtreme the challenge is kept for the battle (on_true 0x353B0, the next frame, is unused)
bool Dw3XlChallengeConfirm(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_type = Xtreme() && ctx.edi < uint32_t(kRows) ? int(ctx.edi) : -1;
    if (g_type >= 0) LOGI("challenge: %s picked", kNames[g_type]);
    return false;
}

// [[hook]] at 0x35442, the menu's result (choice [0x371B48]; [esp+4] = &stage, [esp+8] = &side): in Xtreme, XL's
// stage for the challenge (XL's choice -> map: Speed Demon 13, Balancing Act 18, Combo Mania 21, Ironman from 13), or
// none (on_true 0x3547A, the menu's end)
bool Dw3XlChallengeResult(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Xtreme()) {
        g_type = -1;
        return false;
    }
    uint32_t choice = ::kernel::R32(kChoice);
    if (choice >= uint32_t(kRows)) {
        g_type = -1;
        return true;
    }
    static const uint32_t kStage[kRows] = {13, 18, 21, 13};
    g_type = int(choice);
    if (choice == 3) g_iron = Iron{};   // a fresh Ironman: its scores cleared (XL 0x144D80)
    ::kernel::W32(::kernel::R32(ctx.esp + 4), kStage[choice]);
    ::kernel::W32(::kernel::R32(ctx.esp + 8), 0);
    return true;
}

// [[hook]] at 0x351A4, after the menu's setup set its "nothing chosen" (2): 4 in Xtreme
void Dw3XlChallengeNone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (Xtreme()) ::kernel::W32(kChoice, kRows);
}

int XlChallengeStage();   // src/game/xl_variant.cpp

// The Xbox's own challenge code keyed on slots 54 / 55 is skipped while an Xtreme challenge runs on them:
// [[hook]] at 0x3449D, 0x344A4, the officer fill-in (Lu Bu and random officers over side 1's first records; on_true
// 0x344F4, its end): the challenge's units are its own
// Balancing Act's 8 officers come from XL's pool instead (0x21EE40 / 0x21F500, pool 0x28DAB0: a row by the stage's
// variant byte 0x4117A8 & 3; no squad size written)
bool Dw3XlChallengeNoFill(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int st = XlChallengeStage();
    if (st == 1) {
        static const uint16_t kPool[4][8] = {{12, 22, 27, 18, 35, 36, 17, 9}, {14, 33, 20, 19, 1, 2, 0, 10},
                                             {32, 25, 13, 16, 37, 38, 15, 6}, {11, 21, 28, 30, 5, 4, 23, 3}};
        const uint16_t* row = kPool[::kernel::G<uint8_t>(0x4117A8) & 3];
        for (uint32_t i = 0; i < 8; i++) ::kernel::G<uint16_t>(0x396718 + i * 0x20 + 0xA) = row[i];
    }
    return st >= 0;
}

// [[hook]] at 0xC5ED5, Endurance's officer backup at stage start (on_true 0xC5EDA, its ret)
bool Dw3XlChallengeNoBackup(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int st = XlChallengeStage();
    return st >= 0 && st != 1;   // Balancing Act keeps it (XL 0x22AD10): its waves restore from it
}

// [[hook]] at 0xC76EE, Endurance's waves each frame (on_true 0xC76F3, past them)
void BalancingFrame(X86Context& ctx);   // below

bool Dw3XlChallengeNoWaves(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st == 1) BalancingFrame(ctx);
    return st >= 0;
}

// [[hook]] at 0xBAB2A, 0xBAB42, Endurance / Time Attack records written (on_true 0xBAB40, 0xBAB5C, the returns):
// not for XL's challenges (their own records come later), nor for two to four, who have their own (guard_records.cpp)
bool Dw3XlChallengeNoRecord(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (XlChallengeStage() >= 0) return true;
    if (!dw3::GuardChallenge()) return false;
    const bool time = ::kernel::G<uint8_t>(0x4117A4) == 0x37;
    if (!time) dw3::GuardRecord(0, uint32_t(dw3::ChallengeKos()));
    else if (::kernel::G<uint8_t>(0x411927) & 4) dw3::GuardRecord(1, ::kernel::R32(0x411798));   // the goal reached
    return true;
}

// [[hook]] at 0x86AC4 and 0x86B62, a player's stats set up (0x86A90): VS and Challenge take fixed stats (0x2463F0) and
// rank 1; XL's Xtreme challenges use the character's own (life, Musou, attack, defense, rank: 0x263D48 and the rank
// table, as Musou and Free do; on_true 0x86ACA, 0x86B68)
bool Dw3XlChallengeOwnStats(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    bool own = XlChallengeType() >= 0;
    if (own) LOGI("challenge: own stats (eax %08X)", ctx.eax);
    return own;
}

// [[hook]] at 0x373FF, the character select's stats (mode ebx; on_true 0x37404, the character's own): the same in
// Xtreme challenges
bool Dw3XlChallengeSelectStats(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeType() >= 0;
}

// XL's dummies (SLUS 0x143E90 / 0x143FA0, 0x1824F0, 0x18AD70): in Balancing Act and Combo Mania every unit but the
// player keeps its life (no damage, no healing), and in Combo Mania the AI never engages or presses buttons, so the
// Guard Captains stand still and can't be killed (they still flinch and fall). Ironman's stages count too, so these
// test the stage running (src/game/xl_variant.cpp: 1 Balancing Act, 2 Combo Mania).
namespace {
bool LifeFrozen(uint32_t esp) {
    // enemies only (side 1, +0x244): the player and allies take damage and can die, as in XL. Balancing Act's enemies die
    // only by falling off the bridge (BalancingFrame)
    int st = XlChallengeStage();
    uint32_t unit = ::kernel::R32(esp + 4);
    return (st == 1 || st == 2) && unit && ::kernel::G<uint8_t>(unit + 0x244) == 1;
}
}  // namespace

// [[hook]] at 0x69820 and 0x69890, a unit's life changed (unit [esp+4], amount [esp+8]; on_true 0x69883, 0x6990F,
// their rets)
bool Dw3XlChallengeLife(X86Context& ctx, uint8_t* base) {
    (void)base;
    return LifeFrozen(ctx.esp);
}

// [[hook]] at 0xDF411, an AI unit's frame (XL 0x182574): in Combo Mania it always takes the thinking path, never the
// button presses (on_true 0xDF419)
bool Dw3XlChallengeAiThink(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 2;
}

// [[hook]] at 0xDF4D6, the AI's engage test (0xDAF20, XL 0x18AD70): none in Combo Mania (eax 0; on_true 0xDF4DB)
bool Dw3XlChallengeAiEngage(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() != 2) return false;
    ctx.eax = 0;
    return true;
}

// [[hook]] at 0xDF50B, the AI's call to its group's leader (0xDEB10, XL 0x183C60): not in Combo Mania (on_true 0xDF523)
bool Dw3XlChallengeAiGroup(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 2;
}

// ---- records: the rankings (g_ranks) and Speed Demon's best split ----
int XlComboManiaScore(int person);   // src/game/xl_combo.cpp: of player 1 to 4, from 0
namespace {
constexpr uint32_t kFrames = 0x411798, kOutcome = 0x411927, kPlayerChar = 0x411810;
// Speed Demon's split on its best run (XL 0x29CCD4): XL's records start at a 1-minute par for the checkpoint
constexpr uint32_t kParSplit = 3600;
uint32_t g_best_split = kParSplit;

// the challenge's value now (XL 0x212AA0): Speed Demon frames, Balancing Act K.O.s, Combo Mania its score
uint32_t Current(X86Context& ctx, int st) {
    if (st == 0) return ::kernel::R32(kFrames);
    if (st == 2 && dw3::GuardChallenge()) {   // each has a score: who paused it, at the end the best
        if (!(::kernel::G<uint8_t>(kOutcome) & 0x1F)) return uint32_t(XlComboManiaScore(::kernel::R32(0x538090) == 1 ? 1 : 0));
        int best = 0;
        for (int n = 0; n < 4; n++) best = std::max(best, XlComboManiaScore(n));
        return uint32_t(best);
    }
    if (st == 2) return uint32_t(XlComboManiaScore(0));
    if (st == 1 && dw3::GuardChallenge()) return uint32_t(dw3::ChallengeKos());
    return ::kernel::CallGuest(ctx, 0x401A0, {0});
}

struct Split {
    int state = 0;           // XL 0x4BD71C: 0 before the checkpoint, 1 for 5 s after it, 2 afterwards
    uint32_t at = 0;         // the frame it was passed (XL 0x4BD714)
    uint32_t last = 0;       // the last frame seen (a new battle starts lower)
} g_split;
}  // namespace

// a challenge's XL item, when not owned yet, into the battle's picked-up items (XlChallengeResult)
static void Reward(int st) {
    static const uint8_t kReward[3] = {36, 39, 33};
    constexpr uint32_t kOwned = 0x5B2000, kNone = 25, kPicked = 0x4118A8, kCount = 0x411916;
    uint8_t item = kReward[st];
    if (::kernel::G<uint8_t>(kOwned + 2 * item) != kNone) return;
    uint16_t n = ::kernel::R16(kCount);
    for (uint16_t i = 0; i < n; i++)
        if (::kernel::G<uint8_t>(kPicked + 2 * i) == item) return;
    if (n >= 6) return;
    ::kernel::G<uint8_t>(kPicked + 2 * n) = item;
    ::kernel::G<uint8_t>(kPicked + 2 * n + 1) = 0;
    ::kernel::G<uint16_t>(kCount) = uint16_t(n + 1);
    LOGI("challenge: %s #1, item %u earned", kNames[st], item);
}

// a challenge's results (from src/game/xl_combo.cpp's results hook): the run goes into its top 10 (Speed Demon: only
// when it reached the goal). A new #1 earns the challenge's XL item when not owned yet (XL challvs 0x5AA06C: Speed Demon
// Beast Harness, Balancing Act Master's Cloak, Combo Mania Seven Stars Blade; here items 36, 39, 33), given with the
// battle's picked-up items so the results' GET ITEM shows it.
void XlChallengeResult(X86Context& ctx) {
    int st = XlChallengeStage();
    if (st < 0 || Ironman()) return;   // Ironman's stages go into its own table (IronmanResult)
    uint32_t v = Current(ctx, st), who = ::kernel::R32(kPlayerChar);
    if (dw3::GuardChallenge()) g_last_rank = -1;
    if (st == 0 && !(::kernel::G<uint8_t>(kOutcome) & 4)) return;   // no goal
    if (dw3::GuardChallenge()) {   // two to four: records of their own
        static const uint32_t kReach[3] = {5400, 100, 1000};
        if (dw3::GuardRecord(2 + st, v) && (st == 0 ? v <= kReach[0] : v >= kReach[st])) Reward(st);
        return;
    }
    Record* t = g_ranks[st];
    // XL 0x2402A0: below every entry at least as good (ties go under the older one); XL's reward (challvs 0x5A9C60)
    // goes to rank 1 counted as 1 + the entries strictly better, so a tie with #1 earns it too
    auto beats = [&](const Record& r) { return r.holder == 0x100 || (st == 0 ? v < r.value : v > r.value); };
    auto ties = [&](const Record& r) { return r.holder != 0x100 && r.value == v; };
    bool first = beats(t[0]) || ties(t[0]);
    int at = 0;
    while (at < kRanks && !beats(t[at])) at++;
    g_last_rank = at < kRanks ? at : -1;
    if (at < kRanks) {
        for (int i = kRanks - 1; i > at; i--) t[i] = t[i - 1];
        t[at] = Record{who, v};
        if (st == 0 && at == 0 && g_split.state) g_best_split = g_split.at;
        LOGI("challenge: %s rank %d: %u (character %u)", kNames[st], at + 1, v, who);
    }
    if (first) Reward(st);
}

// the rankings in xl_items.bin (src/game/xl_items.cpp): "XLRK", then per type 10 x {holder, value}, then Speed Demon's
// best split
namespace {
constexpr uint32_t kRankMagic = 0x4B524C58;   // "XLRK"
}  // namespace

// XL's starting tables (its ELF's data at 0x29CAF4 + type * 0x50, types 2-5; Xbox character ids) and #1's split
void XlRanksDefault() {
    g_bg_scroll_earned = false;
    static const uint32_t kDefault[kRows][kRanks][2] = {
        {{12, 5400}, {18, 6000}, {17, 6600}, {9, 7200}, {36, 7800}, {35, 8400}, {27, 9000}, {19, 9600}, {32, 10200},
         {21, 10800}},
        {{12, 100}, {17, 90}, {35, 80}, {18, 70}, {36, 60}, {9, 50}, {27, 40}, {25, 30}, {5, 20}, {2, 10}},
        {{9, 1000}, {12, 900}, {18, 800}, {36, 700}, {27, 600}, {17, 500}, {35, 400}, {29, 300}, {6, 200}, {0, 100}},
        {{12, 350}, {9, 320}, {17, 290}, {18, 260}, {35, 230}, {36, 200}, {27, 170}, {11, 140}, {14, 110}, {15, 80}},
    };
    for (int t = 0; t < kRows; t++)
        for (int r = 0; r < kRanks; r++) g_ranks[t][r] = Record{kDefault[t][r][0], kDefault[t][r][1]};
    g_best_split = kParSplit;
}

void XlRanksWrite(std::ostream& f) {
    uint32_t magic = kRankMagic;
    f.write(reinterpret_cast<const char*>(&magic), 4);
    for (auto& t : g_ranks)
        for (auto& r : t) f.write(reinterpret_cast<const char*>(&r.holder), 4), f.write(reinterpret_cast<const char*>(&r.value), 4);
    f.write(reinterpret_cast<const char*>(&g_best_split), 4);
    uint8_t scroll = g_bg_scroll_earned;   // Ironman's reward, earned (files from before it end here)
    f.write(reinterpret_cast<const char*>(&scroll), 1);
}

void XlRanksRead(std::istream& f) {
    XlRanksDefault();
    uint32_t magic = 0;
    if (!f.read(reinterpret_cast<char*>(&magic), 4) || magic != kRankMagic) return;
    Record t[kRows][kRanks];
    uint32_t split = kParSplit;
    for (auto& row : t)
        for (auto& r : row) f.read(reinterpret_cast<char*>(&r.holder), 4), f.read(reinterpret_cast<char*>(&r.value), 4);
    f.read(reinterpret_cast<char*>(&split), 4);
    if (!f) return;
    std::memcpy(g_ranks, t, sizeof(t));
    g_best_split = split;
    uint8_t scroll = 0;
    if (f.read(reinterpret_cast<char*>(&scroll), 1)) g_bg_scroll_earned = scroll != 0;
}

// [[hook]] at 0xAE727, the pause screen's record and current value (0xAE700; on_true 0xAE771, its ret): in Xtreme, the
// challenge's (Speed Demon: times, as Time Attack's; the others: values); for two to four in Original too, the team's
bool Dw3XlChallengePause(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    const bool together = dw3::GuardChallenge();
    if (st < 0) {
        if (!together) return false;
        const bool time = ::kernel::G<uint8_t>(0x4117A4) == 0x37;   // Time Attack; else Endurance
        ::kernel::W32(0x53B128, time ? 1 : 0);
        ::kernel::W32(0x538094, std::min<uint32_t>(dw3::GuardRecordBest(time ? 1 : 0), time ? 0x57030 : 9999));
        ::kernel::W32(0x53EF8C, time ? std::min<uint32_t>(::kernel::R32(kFrames), 0x57030) : uint32_t(std::clamp(dw3::ChallengeKos(), 0, 9999)));
        return true;
    }
    bool iron = Ironman();
    const Record& r = g_ranks[iron ? 3 : st][0];
    uint32_t best = together ? dw3::GuardRecordBest(iron ? 5 : 2 + st) : r.holder == 0x100 ? 0 : r.value, now = Current(ctx, st), cap = st == 0 && !iron ? 0x57030 : 9999;
    if (st == 0 && (::kernel::G<uint8_t>(kOutcome) & 0x11)) now = 0;   // XL: a failed run's time shows as 0
    if (iron) now = uint32_t(std::clamp(IronTotal(st + 1), 0, 9999));
    ::kernel::W32(0x53B128, st == 0 && !iron ? 1 : 0);
    ::kernel::W32(0x538094, std::min(best, cap));
    ::kernel::W32(0x53EF8C, std::min(now, cap));
    return true;
}

// [[hook]] at 0xAE82B, the pause screen's labels (slot al; on_true 0xAE836, BEST TIME / YOUR TIME): Speed Demon's are
// times
bool Dw3XlChallengePauseLabels(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() != 0 || Ironman()) return false;   // Ironman: scores throughout
    ::kernel::G<uint8_t>(ctx.esi) = 0, ::kernel::G<uint8_t>(ctx.esi - 0x30) = 0;   // as the skipped stores
    return true;
}

// [[hook]] at 0xAE836, the pause screen's time labels (slot 0x37's): Combo Mania runs on that slot but shows scores
// (on_true 0xAE87C, the score labels)
bool Dw3XlChallengePauseScore(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int st = XlChallengeStage();
    return st == 1 || st == 2;
}

// [[hook]] at 0x112E6, whether a squad is active yet (0x112D0; on_true 0x113D6, "yes"): Balancing Act's always are, as
// XL's slot 99 (Time Attack's slot 55 is the same on the Xbox)
bool Dw3XlChallengeAllActive(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 1;
}

// ---- Speed Demon's split time (XL 0x22A3E0, drawn in its time HUD 0x1EAF80 for slot 98) ----
// Passing z 50010 (the checkpoint) records the split. A line under the timer shows the best run's split before it, the
// difference for 5 s after it (blue faster, red slower), then the best time; the timer moves up 14 lines for it.
namespace {
constexpr uint32_t kBig = 0x3BF290, kSplitScreen = 0x3BF248;
// its packets: the Xtreme menu's rows' memory (unused in battle), 9 letters a buffer
constexpr uint32_t kSplitAt = kRowsAt, kSplitSize = 0x10 + 9 * 0xA0;
static_assert(2 * kSplitSize <= kRows * 2 * kRowSize, "past the rows' memory");
uint32_t g_split_text = 0;

bool SplitOn() { return XlChallengeStage() == 0 && !::kernel::R32(kSplitScreen); }

void SplitFrame() {
    uint32_t f = ::kernel::R32(kFrames);
    if (f < g_split.last) g_split = Split{};
    g_split.last = f;
    uint32_t unit = ::kernel::R32(0x5428B8 + 0x24);
    if (g_split.state == 0 && unit && ::kernel::G<float>(unit + 0x168) > 50010.0f) {   // z (XL +0x158)
        g_split.state = 1, g_split.at = f;
        LOGI("challenge: Speed Demon split %u", f);
    } else if (g_split.state == 1 && f - g_split.at >= 300) {
        g_split.state = 2;
    }
}

void Time(char* out, size_t n, const char* sign, uint32_t f) {
    std::snprintf(out, n, "%s%1u'%02u\"%02u", sign, f / 3600, f / 60 % 60, f % 60 * 100 / 60);
}
}  // namespace

// [[hook]] at 0x58E39, the time HUD's place (x edi, y ebx, size esi): in Speed Demon the timer moves up for the split
void Dw3XlSplitPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (SplitOn()) ctx.ebx -= 0xE;
}

// [[hook]] at 0x58F3B, the time HUD sent (x edi): Speed Demon's split line under it
void Dw3XlSplitDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!SplitOn()) return;
    SplitFrame();
    static uint32_t logged = 0xFFFFFFFF;
    if (logged != g_split.last / 600) {   // every 10 s: the line's place, to check it is drawn
        logged = g_split.last / 600;
        LOGI("challenge: split line at x %d, state %d, z %.0f", int(ctx.edi) - 0x18, g_split.state,
             ::kernel::R32(0x5428B8 + 0x24) ? ::kernel::G<float>(::kernel::R32(0x5428B8 + 0x24) + 0x168) : 0.0f);
    }
    if (!g_split_text) g_split_text = mem::AllocSystem(32, 16);
    bool big = ::kernel::R32(kBig) != 0;
    int y = (big ? 0x20 : 0x30) - 0xE, size = big ? 0x18 : 0x10;
    char text[32];
    uint8_t r = 0x80, g = 0x80, b = 0x80;
    const Record& rec = g_ranks[0][0];
    if (g_split.state == 1 && g_best_split) {
        bool faster = g_split.at < g_best_split;
        uint32_t d = faster ? g_best_split - g_split.at : g_split.at - g_best_split;
        Time(text, sizeof(text), faster ? " -" : " +", d);
        if (d) faster ? (r = 0x60, g = 0x60, b = 0xA0) : (r = 0xA0, g = 0x60, b = 0x60);
    } else if (g_split.state == 1) {
        Time(text, sizeof(text), "  ", g_split.at);   // no record yet: the split itself
    } else if (g_split.state == 2) {
        Time(text, sizeof(text), "  ", rec.holder == 0x100 ? 0 : rec.value);
    } else {
        Time(text, sizeof(text), "  ", g_best_split);
    }
    std::memcpy(::kernel::HostPtr(g_split_text), text, std::strlen(text) + 1);
    uint32_t buffer = ::kernel::R32(kBuffer) & 1, pk = kSplitAt + buffer * kSplitSize;
    ::kernel::CallGuest(ctx, kPacket, {pk, 9 * 0xA0 / 16});
    ::kernel::CallGuest(ctx, kDigits, {pk + 0x10, 9, ctx.edi - 0x18, uint32_t(y + 0x1C), 0xFFFE, uint32_t(size),
                                       uint32_t(size), g_split_text});
    for (uint32_t i = 0; i < 9; i++) Colour(pk + 0x10 + i * 0xA0, r, g, b, 0x80), ::kernel::G<float>(pk + 0x84 + i * 0xA0) = 1.0f;
    ::kernel::CallGuest(ctx, kSend, {kLists + buffer * 32, pk, kSplitSize / 16, 0, 0, 0});
}

// ---- Balancing Act's rules each frame (XL 0x229BD0, slot 99; the Xbox has none: from the Endurance slot's frame hook) --
// Off the bridge is ground lower than its deck (deck y -4900; y grows downward). The player there ends the challenge
// (XL: action 0x1F, outcome bit 0, then the stage-end flag; the Xbox's banner for slot 54 is XL's for 99). An enemy
// there dies, credited to the player (0x129F0, 0xDA4E0 = XL 0x1BADB0, 0x18BE10), once it has landed or while still
// falling outside the moat (x 71010-73990). All enemies hunt the player (XL 0x229E40); K.O.s reaching the #1 record run
// the trigger group 9 once ("Wow! Good, Good!"); when groups 7 or 8 have fired and no enemy is left, a new wave
// (XL 0x22A1A0; Endurance's own 0xC26E0 also swaps officers): the backed-up squads come back stronger, 20 waves at most.
namespace {
constexpr uint32_t kP1Unit = 0x411808, kP1Inactive = 0x398735, kSide1 = 0x39CEB0, kRecSize = 0x48;
constexpr uint32_t kGroups = 0x3743C8, kFired = 0x587720, kActions = 0x586898, kWave = 0x585FC8, kBackup = 0x3953B8;
constexpr uint32_t kStageEnd = 0x3E4BB8, kKos = 0x4117DC;

struct Balance {
    uint32_t last = 0;
    bool ended = false;
} g_ba;


float F(uint32_t a) { return ::kernel::G<float>(a); }


void RunGroup(X86Context& ctx, uint32_t group) {
    for (uint32_t i = 0; i < 128; i++) {
        uint32_t a = kActions + i * 16;
        if (::kernel::R32(a) != group) continue;
        ::kernel::CallGuest(ctx, 0xC6D40, {uint32_t(int32_t(::kernel::G<int16_t>(a + 4))),
                                           uint32_t(int32_t(::kernel::G<int16_t>(a + 6))),
                                           uint32_t(int32_t(::kernel::G<int16_t>(a + 8))),
                                           uint32_t(int32_t(::kernel::G<int16_t>(a + 10))),
                                           uint32_t(int32_t(::kernel::G<int16_t>(a + 12))),
                                           uint32_t(int32_t(::kernel::G<int16_t>(a + 14)))});
    }
}

void NewWave(X86Context& ctx) {
    uint8_t w = ::kernel::G<uint8_t>(kWave);
    if (w < 20) ::kernel::G<uint8_t>(kWave) = ++w;
    for (uint32_t i = 0; i < 0x58; i++) {
        uint32_t rec = kSide1 + i * kRecSize, bk = kBackup + i * 0x20, info = ::kernel::R32(rec);
        bool take = (::kernel::G<uint8_t>(rec + 0x3D) && info && ::kernel::G<uint8_t>(info + 0x10) > 0) ||
                    ::kernel::G<uint8_t>(rec + 0x39) == 0x4A;
        if (!take || !info) continue;
        std::memcpy(::kernel::HostPtr(info), ::kernel::HostPtr(bk), 0x20);
        int e = ::kernel::G<uint8_t>(info + 0xE), f = ::kernel::G<uint8_t>(info + 0xF);   // as 0xC2753-0xC2822
        ::kernel::G<uint8_t>(info + 0xE) = uint8_t(std::min(250, e + w * e * e / 250));
        ::kernel::G<uint8_t>(info + 0xF) = uint8_t(std::min(250, f + w * f * f / 500));
        ::kernel::G<int16_t>(info + 8) = int16_t(std::min(400, ::kernel::G<int16_t>(info + 8) + w * 10));
        int lv = ::kernel::G<uint8_t>(info + 0x18), add = (w - 1) / 2;
        ::kernel::G<uint8_t>(info + 0x18) = uint8_t(std::min(7, (lv >> 4) + add) << 4 | std::min(7, (lv & 0xF) + add));
        uint32_t esi = ctx.esi;
        ctx.esi = rec;
        ::kernel::CallGuest(ctx, 0xC24B0, {});
        ctx.esi = esi;
        if (::kernel::G<uint8_t>(rec + 0x2A)) {
            uint8_t v = ::kernel::G<uint8_t>(bk + 0x15);
            ::kernel::G<uint8_t>(rec + 0x3D) = v != 0;
            ::kernel::G<uint8_t>(info + 0x15) = v;
        }
    }
    for (uint32_t g = 1; g < 0x30; g++)
        if (g != 9) ::kernel::G<uint8_t>(kFired + g) = 0;
    LOGI("challenge: Balancing Act wave %u", w);
}
}  // namespace

// For two to four (guard_challenge.cpp): the enemies hunt whoever is nearest of those on the bridge. A squad (order 1, 5) after
// players none of whom is there any more, and its members, look for somebody else. A player's squad is where its character lies, in
// the moat beside the bridge, and that is where they would run: it is where its Warrior stands, if that one does
static void HuntTogether(uint32_t groups) {
    struct Prey { uint32_t unit, squad; };
    const auto prey = [&](int n) {
        const uint32_t u = dw3::ChallengeOnDeck(n);
        return Prey{u, u ? 0x3986F8 + (::kernel::G<uint8_t>(u + 0x244) * 0xFFu + ::kernel::G<uint8_t>(u + 0x249)) * kRecSize : 0};
    };
    const Prey all[4] = {prey(0), prey(1), prey(2), prey(3)};
    for (int p = 0; p < 2; p++)
        if (const Prey& w = all[2 + p]; !all[p].unit && w.unit) {
            ::kernel::G<float>(w.squad + 4) = F(w.unit + 0x160), ::kernel::G<float>(w.squad + 8) = F(w.unit + 0x168);
            for (uint32_t i = 0; i < 2; i++) ::kernel::G<uint8_t>(w.squad + 0x22 + i) = ::kernel::G<uint8_t>(w.unit + 0x228 + i);
        }
    const auto nearest = [&](float x, float z) {
        const Prey* best = nullptr;
        float least = 1e30f;
        for (const Prey& w : all)
            if (const float d = w.unit ? std::hypot(F(w.unit + 0x160) - x, F(w.unit + 0x168) - z) : 1e30f; d < least) least = d, best = &w;
        return best;
    };
    const auto there = [&](auto&& is) { return std::any_of(std::begin(all), std::end(all), [&](const Prey& w) { return w.unit && is(w); }); };
    for (uint32_t r = 0; r < 255; r++) {
        const uint32_t rec = kSide1 + r * kRecSize;
        if (::kernel::G<uint8_t>(rec + 0x3D)) continue;
        const uint8_t order = ::kernel::G<uint8_t>(rec + 0x36), after = ::kernel::G<uint8_t>(rec + 0x38);
        if ((order != 5 && order != 1) || !there([&](const Prey& w) { return ::kernel::G<uint8_t>(w.unit + 0x249) == after; })) {
            const Prey* w = nearest(F(rec + 4), F(rec + 8));
            if (!w) return;
            ::kernel::G<uint8_t>(rec + 0x36) = 1;
            ::kernel::G<uint8_t>(rec + 0x38) = ::kernel::G<uint8_t>(w->unit + 0x249);
            if (const uint32_t info = ::kernel::R32(rec)) ::kernel::G<uint8_t>(info + 6) = 0, ::kernel::G<uint8_t>(info + 0x14) = 1;
            ::kernel::G<uint8_t>(rec + 0x26) = ::kernel::G<uint8_t>(w->squad + 0x26);
            ::kernel::G<uint8_t>(rec + 0x27) = ::kernel::G<uint8_t>(w->squad + 0x27);
            ::kernel::G<float>(rec + 0x14) = F(w->squad + 0x14);
            ::kernel::G<float>(rec + 0x18) = F(w->squad + 0x18);
        }
        const uint8_t grp = ::kernel::G<uint8_t>(rec + 0x39);
        if (grp >= 0x4A) continue;
        for (uint32_t k = 0; k < 9; k++) {
            const uint32_t u = ::kernel::R32(groups + grp * 0x30 + k * 4);
            if (!u || ::kernel::G<uint8_t>(u + 0x24A) || ::kernel::G<int16_t>(u + 0x22C) <= 0) continue;
            const uint8_t a = ::kernel::G<uint8_t>(u + 0x247), whose = ::kernel::G<uint8_t>(u + 0x246);
            const bool gone = whose >= 0x48 && whose < 0x4A && !there([&](const Prey& w) {
                return ::kernel::G<uint8_t>(w.unit + 0x248) == whose && ::kernel::G<uint8_t>(w.unit + 0x243) == ::kernel::G<uint8_t>(u + 0x245);
            });
            if ((a == 1 || a == 5 || a == 6) && !gone) continue;
            const Prey* w = nearest(F(u + 0x160), F(u + 0x168));
            if (!w) return;
            ::kernel::G<uint8_t>(u + 0x247) = 1;
            ::kernel::G<uint8_t>(u + 0x246) = ::kernel::G<uint8_t>(w->unit + 0x248);
            ::kernel::G<uint8_t>(u + 0x245) = ::kernel::G<uint8_t>(w->unit + 0x243);
        }
    }
}

void BalancingFrame(X86Context& ctx) {
    auto sx = [](uint32_t a) { return uint32_t(int32_t(::kernel::G<int16_t>(a))); };
    uint32_t f = ::kernel::R32(kFrames);
    if (f < g_ba.last) g_ba = Balance{};
    g_ba.last = f;
    uint32_t groups = ::kernel::R32(kGroups);
    const bool together = dw3::GuardChallenge();
    if (together && !groups) return;
    if (together) dw3::ChallengeBridgeFrame(ctx);
    if (!together && ::kernel::G<uint8_t>(kP1Inactive)) return;
    uint8_t pg = ::kernel::G<uint8_t>(0x398731);   // the player's record's group
    if (!groups || pg >= 0x4A) return;
    uint32_t p1 = ::kernel::R32(groups + pg * 0x30);
    if (!p1) return;
    // the player landed below the deck: the end (XL repeats the action each frame until the stage ends; once here)
    float ground = F(p1 + 0x198);
    if (!together && ground > -4899.0f && !(F(p1 + 0x64) <= ground - 10.0f)) {
        if (!g_ba.ended) {
            g_ba.ended = true;
            ::kernel::CallGuest(ctx, 0xC6D40, {0x1F, 0, 0, 0, 0, 1});
            ::kernel::W32(kStageEnd, ::kernel::R32(kStageEnd) | 0x40);
            LOGI("challenge: Balancing Act over, %u K.O.s", ::kernel::R32(kKos));
        }
        return;
    }
    // ring-outs (XL 0x229D24): a unit on ground lower than the deck, landed or still falling outside the moat floor
    for (uint32_t r = 0; r < 255; r++) {
        uint32_t rec = kSide1 + r * kRecSize;
        uint8_t grp = ::kernel::G<uint8_t>(rec + 0x39);
        if (::kernel::G<uint8_t>(rec + 0x3D) || grp >= 0x4A) continue;
        for (uint32_t k = 0; k < 9; k++) {
            uint32_t u = ::kernel::R32(groups + grp * 0x30 + k * 4);
            if (!u) continue;
            float ug = F(u + 0x198);
            if (!(ug > -4899.0f)) continue;
            if (F(u + 0x64) <= ug - 10.0f) {
                float x = F(u + 0x160);
                if (x > 71010.0f && x < 73990.0f) continue;
            }
            if (::kernel::G<uint8_t>(u + 0x24A) || ::kernel::G<int16_t>(u + 0x22C) <= 0) continue;
            ::kernel::CallGuest(ctx, 0x129F0, {u});
            const uint32_t by = together ? dw3::ChallengeFelled(u) : p1;
            ::kernel::CallGuest(ctx, 0xDA4E0, {by ? by : p1, u, 0});
        }
    }
    // all enemies hunt the player (XL 0x229E40)
    uint32_t p1rec = 0x3986F8 + (::kernel::G<uint8_t>(p1 + 0x244) * 0xFFu + ::kernel::G<uint8_t>(p1 + 0x249)) * kRecSize;
    if (together) HuntTogether(groups);
    for (uint32_t r = 0; r < 255 && !together; r++) {
        uint32_t rec = kSide1 + r * kRecSize;
        if (::kernel::G<uint8_t>(rec + 0x3D)) continue;
        uint8_t order = ::kernel::G<uint8_t>(rec + 0x36);
        if (order != 5 && order != 1) {
            uint32_t info = ::kernel::R32(rec);
            ::kernel::G<uint8_t>(rec + 0x36) = 1;
            ::kernel::G<uint8_t>(rec + 0x38) = ::kernel::G<uint8_t>(p1 + 0x249);
            if (info) ::kernel::G<uint8_t>(info + 6) = 0, ::kernel::G<uint8_t>(info + 0x14) = 1;
            ::kernel::G<uint8_t>(rec + 0x26) = ::kernel::G<uint8_t>(p1rec + 0x26);
            ::kernel::G<uint8_t>(rec + 0x27) = ::kernel::G<uint8_t>(p1rec + 0x27);
            ::kernel::G<float>(rec + 0x14) = F(p1rec + 0x14);
            ::kernel::G<float>(rec + 0x18) = F(p1rec + 0x18);
        }
        uint8_t grp = ::kernel::G<uint8_t>(rec + 0x39);
        if (grp >= 0x4A) continue;
        for (uint32_t k = 0; k < 9; k++) {
            uint32_t u = ::kernel::R32(groups + grp * 0x30 + k * 4);
            if (!u || ::kernel::G<uint8_t>(u + 0x24A) || ::kernel::G<int16_t>(u + 0x22C) <= 0) continue;
            uint8_t a = ::kernel::G<uint8_t>(u + 0x247);
            if (a == 1 || a == 5 || a == 6) continue;
            ::kernel::G<uint8_t>(u + 0x247) = 1;
            ::kernel::G<uint8_t>(u + 0x246) = ::kernel::G<uint8_t>(p1 + 0x248);
            ::kernel::G<uint8_t>(u + 0x245) = ::kernel::G<uint8_t>(p1 + 0x243);
        }
    }
    // K.O.s reaching the #1 record: the first group-9 action, once ("Wow! Good, Good!")
    Record best = g_ranks[1][0];
    if (together) {   // theirs, the first time what the table for one starts with
        const uint32_t theirs = dw3::GuardRecordBest(3);
        best = Record{0, theirs ? theirs : 100};
    }
    if (best.holder != 0x100 && (together ? uint32_t(dw3::ChallengeKos()) : ::kernel::R32(kKos)) >= best.value) {
        for (uint32_t e = kActions; e <= kActions + 0x7F * 16; e += 16)
            if (::kernel::R32(e) == 9 && !::kernel::G<uint8_t>(kFired + 9)) {
                ::kernel::CallGuest(ctx, 0xC6D40, {sx(e + 4), sx(e + 6), sx(e + 8), sx(e + 10), sx(e + 12), sx(e + 14)});
                ::kernel::G<uint8_t>(kFired + 9) = 1;
            }
    }
    // enemies' max life kept at their life (XL 0x22A4F0)
    for (uint32_t r = 0; r < 255; r++) {
        uint32_t rec = kSide1 + r * kRecSize;
        uint8_t grp = ::kernel::G<uint8_t>(rec + 0x39);
        if (::kernel::G<uint8_t>(rec + 0x3D) || grp >= 0x4A) continue;
        for (uint32_t k = 0; k < 9; k++) {
            uint32_t u = ::kernel::R32(groups + grp * 0x30 + k * 4);
            if (u && ::kernel::G<int16_t>(u + 0x22C) > 0) ::kernel::G<int16_t>(u + 0x230) = ::kernel::G<int16_t>(u + 0x22C);
        }
    }
    // a new wave once the trigger chain's last group fired (7 or 8) and every record is finished (0x40250 = XL
    // 0x112170; 1 = finished)
    if (::kernel::G<uint8_t>(kFired + 7) || ::kernel::G<uint8_t>(kFired + 8)) {
        uint32_t r = 0;
        for (; r < 255; r++)
            if (!::kernel::CallGuest(ctx, 0x40250, {kSide1 + r * kRecSize})) break;
        if (r == 255) NewWave(ctx);
        else if (f % 600 == 0) LOGI("challenge: Balancing Act waits for record %u", r);
    }
}

// ---- the challenges' timer (XL's tick 0x1EB7C0): Balancing Act and Combo Mania count down, Speed Demon up; all three
// turn red for the last minute (the Xbox's Challenge mode counts up, red for the last 5 minutes) ----
// [[hook]] at 0x58D42, the time HUD's state (elapsed eax, limit edx; on_true 0x58D9A, the value)
bool Dw3XlTimerState(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0) return false;
    ::kernel::W32(0x3BD624, int(ctx.eax) >= int(ctx.edx) - 0xE10 ? 1 : 2);
    return true;
}

// [[hook]] at 0x58D9A, the time HUD's value (on_true 0x58D70, the time left)
bool Dw3XlTimerDown(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int st = XlChallengeStage();
    return st == 1 || st == 2;
}

// The end as XL's (0x1471D0 music, 0x146E30 pose, 0x214BB0 / 0x214FD0 banner): Speed Demon as Time Attack (goal: clear
// music and the victory pose; time up: time-up music and pose), Balancing Act and Combo Mania as Endurance (time up a
// clear, no pose).
// [[hook]] at 0x70734, the end music (outcome cl): Combo Mania takes Endurance's (time up = clear; on_true 0x70742).
// Its player can't die there.
bool Dw3XlChallengeJingle(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 2;
}

// [[hook]] at 0x70739, the end music: Speed Demon takes Time Attack's (on_true 0x70747)
bool Dw3XlChallengeJingleSpeed(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 0;
}

// [[hook]] at 0x70F3F, the player's end (pose and place) skipped on time up as Endurance's: Combo Mania too
// (on_true 0x70F48)
bool Dw3XlChallengeEndSkip(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 2;
}

// [[hook]] at 0x710A5, the player's end pose: Speed Demon's as Time Attack's (goal: victory; on_true 0x710AE)
bool Dw3XlChallengePose(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 0;
}

// [[hook]] at 0x573C7, the end banner's list (ids at [esp+0xC..0x18]; on_true 0x5745F): XL's (bank 1271 is XL's 2036
// while a challenge runs). Speed Demon: SPEED DEMON COMPLETED, "<character> Defeated", "Draw" by outcome; the others
// their COMPLETED. 0x5B: none.
bool Dw3XlBannerList(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0) return false;
    uint32_t ids[4] = {0x5B, 0x5B, 0x5B, 0x5B};
    if (st == 0) ids[0] = 0x56, ids[1] = ::kernel::R32(kPlayerChar) + 0x28, ids[2] = 0x5A;
    else ids[0] = st == 1 ? 0x57 : Ironman() ? 0x59 : 0x58;   // IRONMAN COMPLETED after its Combo Mania
    for (uint32_t i = 0; i < 4; i++) ::kernel::W32(ctx.esp + 0xC + 4 * i, ids[i]);
    return true;
}

// [[hook]] at 0x57484, the banner list's end (id eax; 0x53 on the Xbox): XL's ids run to 0x5A (on_true 0x57489)
bool Dw3XlBannerEnd(X86Context& ctx, uint8_t* base) {
    (void)base;
    return XlChallengeStage() >= 0 && int(ctx.eax) < 0x5B;
}

// [[hook]] at 0x56BC1, the banner shown (0 first): Combo Mania's is always its first (on_true 0x56BCF)
bool Dw3XlBannerFirst(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 2;
}

// [[hook]] at 0x56BC6, the banner shown: Speed Demon's by outcome (died, time up), as Time Attack's (on_true 0x56BD3)
bool Dw3XlBannerOutcome(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return XlChallengeStage() == 0;
}

// [[hook]] at 0x8445A, the loading picture's index (0x17 Endurance, 0x18 Time Attack; bank 1259 is XL's 2038 while a
// challenge runs): XL's names, 0x19 + the challenge (on_true 0x84489)
bool Dw3XlLoadingTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0) return false;
    ctx.eax = uint32_t(Ironman() ? 0x1C : 0x19 + st);   // IRONMAN on all three of its stages
    return true;
}

// [[hook]] at 0xC5410, trigger action 0x15 (a map switch; params at [esp+4]): logged in Xtreme challenges (Speed Demon's
// gate opens by switch 1, as the Xbox's own Mt. Ding Jun stage does)
void Dw3XlChallengeSwitchLog(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0) return;
    uint32_t a = ::kernel::R32(ctx.esp + 4);
    LOGI("challenge: action 0x15 (%u, %u), switches %08X", ::kernel::R32(a), ::kernel::G<uint8_t>(a + 4),
         ::kernel::R32(0x452CD0));
}

// ---- Balancing Act's archers (XL 0x184E30's slot-99 code; bowmen and crossbows, Xbox 0xDDDA0) ----
// They use the melee range bands (XL 0x187260 = Xbox 0xDD7A0: shooting from about 600 away, not 6000), off the bridge's
// middle span (z 51550-53450) they only walk at their target, and they never back off or hold still for a squad order.
// [[hook]] at 0xDDDAC, the archer's range band (unit esi; on_true 0xDDDB1)
bool Dw3XlArcherBands(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() != 1) return false;
    uint32_t ecx = ctx.ecx;
    ctx.ecx = ctx.esi;
    ::kernel::CallGuest(ctx, 0xDD7A0, {});
    ctx.ecx = ecx;
    return true;
}

// [[hook]] at 0xDDEE5, the archer's back-off (flags cl; unit esi; on_true 0xDDF4D, walk to the target and return)
bool Dw3XlArcherSpan(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() != 1) return false;
    ctx.ecx &= ~4u;
    float z = ::kernel::G<float>(ctx.esi + 0x168);
    return z < 51550.0f || z > 53450.0f;
}

// [[hook]] at 0xDDF3A, the archer's squad order (4: hold; on_true 0xDDF44, past it)
bool Dw3XlArcherOrder(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() != 1) return false;
    ctx.eax &= ~0xFFu;
    return true;
}

// [[hook]] at 0x6E7FB, a challenge's end: results, or straight back to the menu when failed (outcome & 0x11) on any
// slot but Endurance's. XL always shows the results in its challenges (0x1448E0: 0x5B4390(0xA, ..)); on_true 0x6E814
void XlTitleStale();   // below

// The run is ranked here, before the results (so a reward is in the picked-up items), and XL's GET ITEM screen
// (Xbox 0x7BA90, which Musou and Free show after their points screen; the Xbox's Challenge never calls it) shows and
// grants it before the results' rank screen and save prompt.
void IronmanScore(X86Context& ctx);   // below
void IronmanRank();

bool Dw3XlChallengeResults(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0) return false;
    XlTitleStale();   // texture memory is the battle's until now: the title is made again on the results
    if (Ironman()) {
        IronmanScore(ctx);
        IronmanRank();   // END CHALLENGE: the total so far (XL dbase 0x5B4D44: unplayed stages 0)
    }
    XlChallengeResult(ctx);
    // Hall of Warriors (track 30, looped) from GET ITEM on, as XL (0x1448E0); the results' own request (0xB48DF) then
    // finds it playing and keeps it
    ::kernel::CallGuest(ctx, 0x17390, {0x1E, 0xFFFFFFFFu});
    ::kernel::CallGuest(ctx, 0x7BA90, {});
    return true;
}

// ---- the ranking page after a challenge's results (the Xbox's, from PS2 DW3: 0xB8160 builds it by category, 3
// Endurance and 4 Time Attack; XL's dbase 0x5B5D60 adds the Xtreme tables as categories 5-8, titled from XL 2037
// picture 9, in xl\runan\challenge_titles.tm2) ----
namespace {
// the page's arrays (10 dwords each; 0xB8937 walks them from their ends): holders, values, flags (0: this run, 2:
// another), rank numbers
constexpr uint32_t kRankCat = 0x5479FC, kRankChar = 0x547A48, kRankValue = 0x5478B4, kRankFlag = 0x5479C4,
                   kRankNo = 0x547A04;
struct Title {
    bool tried = false, ready = false;
    uint32_t guest = 0, next = 0, tex[2] = {};
} g_title;

void TitleLoad(X86Context& ctx) {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_title.tried = false, g_title.ready = false;   // (a pack switched)
    if (!g_title.tried) {
        g_title.tried = true;
        std::ifstream f(dw3::XlRunanFile("challenge_titles.tm2"), std::ios::binary);
        std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4) != 0) {
            LOGW("challenge: challenge_titles.tm2 missing, the ranking page keeps its title");
            return;
        }
        g_title.guest = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
        g_title.next = mem::AllocSystem(16, 16);
        std::memcpy(::kernel::HostPtr(g_title.guest), d.data(), d.size());
    }
    if (!g_title.guest) return;
    uint64_t t = ::kernel::CallGuest64(ctx, 0xD8B50, {g_title.guest, 16300, g_title.next, 0x296, 1});
    g_title.tex[0] = uint32_t(t), g_title.tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
    g_title.ready = true;
}
}  // namespace

void XlTitleStale() { g_title.ready = false; }

// an Xtreme ranking's entry (type 0 Speed Demon .. 3 Ironman, place 0-9) for the Options' Ranking pages
// (src/game/xl_rank_pages.cpp)
void XlRankEntry(int type, int place, uint32_t& holder, uint32_t& value) {
    const Record& r = g_ranks[std::clamp(type, 0, kRows - 1)][std::clamp(place, 0, kRanks - 1)];
    holder = r.holder, value = r.value;
}

// [[hook]] at 0xB41E7, the ranking page's category after a challenge (on_true 0xB41F4, which adds 3 to eax): an Xtreme
// challenge's is 5 + its type (Speed Demon 5 .. Ironman 8)
bool Dw3XlRankCategory(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0) return false;
    ctx.eax = uint32_t(5 + (Ironman() ? 3 : st) - 3);
    return true;
}

// [[hook]] at 0xB8188, the ranking page built (category eax; on_true 0xB89A7, the rank numbers' ties and the return):
// for categories 5-8 the Xtreme table, this run's row lit
bool Dw3XlRankBuild(X86Context& ctx, uint8_t* base) {
    (void)base;
    int cat = int(ctx.eax);
    if (dw3::GuardRecordsBuild(cat)) {   // two to four: their own, Original's categories 3 and 4 too
        g_title.ready = false;
        if (cat >= 5) TitleLoad(ctx);
        return true;
    }
    if (cat < 5 || cat > 8) return false;
    int type = cat - 5;
    ::kernel::W32(kRankCat, uint32_t(cat));
    for (int i = 0; i < kRanks; i++) {
        const Record& r = g_ranks[type][i];
        ::kernel::W32(kRankChar + 4u * i, r.holder);
        ::kernel::W32(kRankValue + 4u * i, r.value);
        ::kernel::W32(kRankFlag + 4u * i, (Ironman() ? 3 : XlChallengeStage()) == type && i == g_last_rank ? 0 : 2);
        ::kernel::W32(kRankNo + 4u * i, uint32_t(i));
    }
    g_title.ready = false;
    TitleLoad(ctx);
    return true;
}

// [[hook]] at 0xB7E4F, a ranking value's format (category eax: 2 and 4 are times): Speed Demon's too (on_true 0xB7E79)
bool Dw3XlRankTime(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.eax == 5;
}

// [[hook]] at 0xB4B8E, the ranking page's challenge title (TEX0 edx / ecx, row eax): XL's name for an Xtreme table
// (also the CHALLENGE RESULTS page's, which comes first)
void Dw3XlRankTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0) return;
    if (!g_title.ready) TitleLoad(ctx);
    if (!g_title.ready) return;
    ctx.edx = g_title.tex[0], ctx.ecx = g_title.tex[1];
    ctx.eax = uint32_t(Ironman() ? 3 : st);
}

// ---- the player's start in XL's challenges (XL 0x1BDDA8, 0x1BDF74: full Musou in Challenge, no arrows in 98-100) ----
void XlEndReset();   // below

// The port gives the challenges the character's own stats (Dw3XlChallengeOwnStats), which brought the normal battles'
// bodyguards and 20 arrows along: taken away here.
// [[hook]] at 0x131B0, the player's unit set up (unit esi; its maximum Musou is set): full Musou, no arrows
void Dw3XlChallengeStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0) return;
    XlEndReset();
    ::kernel::G<uint16_t>(ctx.esi + 0x232) = ::kernel::G<uint16_t>(ctx.esi + 0x262);
    ::kernel::G<uint16_t>(ctx.esi + 0x260) = 0;
}

// [[hook]] at 0x41813, a player's group at battle load (its def eax; + 0x10 the bodyguard count with the player, just
// copied from 0x41182A): the player alone
void XlBgGroup(int p, uint32_t rec);   // src/game/xl_bg_battle.cpp: XL's bodyguards (ebp = the player)
void Dw3XlChallengeGuards(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() >= 0 && !dw3::ChallengeMate(ctx.ebp)) ::kernel::G<uint8_t>(ctx.eax + 0x10) = 1;
    XlBgGroup(int(ctx.ebp), ctx.eax);   // (keeps the rule above: no bodyguards in challenges)
}

// ---- Ironman (XL type 5) ----
// A stage's score (challvs 0x5A7FB0): Speed Demon 0 when failed, else by its time t (frames): t <= 5400: 100 +
// (5400 - t) / 5; t <= 6300: 50 + 50 (6300 - t) / 900; slower: 50 - 50 (t - 6300) / 4500 (no floor); Balancing Act
// its K.O.s; Combo Mania its score / 6. A failed stage scores 0 and the chain goes on (XL: results mode 3 for slots
// 98 / 99 whatever the outcome). After Combo Mania the total (9999 at most) is ranked in Ironman's table; a #1 (ties
// too) earns the BG Healing Scroll.
void IronmanScore(X86Context& ctx) {
    if (g_iron.scored) return;
    g_iron.scored = true;
    int st = XlChallengeStage(), v = 0;
    if (st == 0) {
        int t = int(::kernel::R32(kFrames));
        if (::kernel::G<uint8_t>(kOutcome) & 0x11) v = 0;
        else if (t <= 5400) v = 100 + (5400 - t) / 5;
        else if (t <= 6300) v = 50 + 50 * (6300 - t) / 900;
        else v = 50 - 50 * (t - 6300) / 4500;
    } else if (st == 1) {
        v = dw3::GuardChallenge() ? dw3::ChallengeKos() : int(::kernel::CallGuest(ctx, 0x401A0, {0}));
    } else {
        v = (dw3::GuardChallenge() ? dw3::ChallengePoints() : XlComboManiaScore(0)) / 6;
    }
    g_iron.score[st] = v;
    LOGI("challenge: Ironman stage %d: %d (total %d)", st + 1, v, IronTotal(st + 1));
}

// a #1 earns the BG Healing Scroll (XL challvs 0x5AA100..0x5AA15C): when not owned yet it joins the picked-up
// items as a BG item, and GET ITEM grants it as XL's results do (the flag also gives it to older saves at load)
static void IronmanReward() {
    if (!g_bg_scroll_earned) LOGI("challenge: Ironman #1: the BG Healing Scroll earned");
    g_bg_scroll_earned = true;
    if (dw3::xlbg::D().items[9][0] == dw3::xlbg::kNoItem) dw3::xlbg::AddPickedItem(9, 0);
}

// the total ranked (XL 0x212AA0 type 5): after Combo Mania, or when ended early
void IronmanRank() {
    uint32_t total = uint32_t(std::max(IronTotal(3), 0)), who = ::kernel::R32(kPlayerChar);
    if (dw3::GuardChallenge()) {   // a team's: its own records
        g_last_rank = -1;
        if (dw3::GuardRecord(5, total) && total >= 350) IronmanReward();
        return;
    }
    Record* t = g_ranks[3];
    auto beats = [&](const Record& r) { return r.holder == 0x100 || total > r.value; };
    bool first = beats(t[0]) || (t[0].holder != 0x100 && t[0].value == total);
    int at = 0;
    while (at < kRanks && !beats(t[at])) at++;
    g_last_rank = at < kRanks ? at : -1;
    if (at < kRanks) {
        for (int i = kRanks - 1; i > at; i--) t[i] = t[i - 1];
        t[at] = Record{who, total};
        LOGI("challenge: Ironman rank %d: %u (character %u)", at + 1, total, who);
    }
    if (first) IronmanReward();
}

// Ironman's running total, for the results' value (src/game/xl_combo.cpp's results hooks)
bool XlIronman(int* total) {
    if (!Ironman()) return false;
    int st = XlChallengeStage();
    if (total) *total = std::clamp(IronTotal(st + 1), 0, 9999);
    return true;
}

namespace dw3 {
// Ironman's stage i, its score (guard_challenge.cpp, for the picture); -1 it wasn't played yet
int XlIronStage(int i) { return Ironman() && i <= XlChallengeStage() ? g_iron.score[i] : -1; }
void XlPassword(int16_t life_max, int16_t musou_max, uint32_t chr, uint32_t type, uint32_t v50, uint32_t v54,
                bool v54_random, bool speed_random, float speed, char out[27]);   // src/game/xl_password.cpp
}

// ---- XL's pause / end-of-challenge screen (notes: side-session-notes challenge_end_screen.md) ----
// XL calls its Challenge pause screen (challvs 0x5A7DE0) again when a challenge ends, after the result banner: the
// frozen frame, the record and value, RANK and a menu: mode 0 (pause) CONTINUE / RETRY / CHANGE PLAYER / END
// CHALLENGE; 1 (a failed Speed Demon) blank / RETRY / ...; 2 GET PASSWORD / ...; 3 (between Ironman's stages) NEXT
// CHALLENGE / .... The Xbox kept that screen's code (0xAFD10: capture 0xAF340, values 0xAE700, loop 0xAFB60, draw
// 0xAF670) but not its menu: Start resumes, Back asks "Exit ... Mode. OK?". In Xtreme the loop here replaces 0xAFB60 and
// draws XL's rows, RANK and password with the system font (0x8A3A0) after the screen's own sprites.
namespace {
enum Choice { kNoChoice = -1, kContinue, kRetry, kChange, kEnd, kNext };
struct EndScreen {
    bool shown = false;     // the end screen has run this battle
    bool ending = false;    // the screen being run is the end screen (not the pause)
    bool active = false;    // the Xtreme screen is up (its draw hooks act)
    int mode = 0, cursor = 0, rank = 0;
    int pw = 0;             // the password view, 0 (hidden) .. 128 (the frame collapsed)
    int choice = kNoChoice; // for the challenge loop after the battle
    char password[27] = {};
} g_end;

constexpr uint32_t kBanner = 0x3B8EC4;       // the result banner's state (0x56E70; 4: closing)
constexpr uint32_t kFlags = 0x3E4BC4;        // bits 0/1 pause by P1/P2, 0x100 quit
constexpr uint32_t kQuit = 0x538248;         // the screen's leave flag (reset too)
constexpr uint32_t kZoom = 0x53EF84, kTextFade = 0x53EF80, kValueFade = 0x53CD98, kValueAlpha = 0x538240;
// the packets: the battle HUD's (src/game/xl_combo.cpp; rebuilt each battle frame, not drawn under this screen)
constexpr uint32_t kEndAt = 0x5DB200;
constexpr int kEndSprites = 76;
constexpr uint32_t kEndSize = 0x10 + kEndSprites * 0xA0;
static_assert(kEndAt + 2 * kEndSize <= 0x5DB200 + 4 * (0x10 + 38 * 0xA0), "past the HUD's packets");

const char* RowText(int mode, int row) {
    static const char* const kFirst[4] = {"CONTINUE", "", "GET PASSWORD", "NEXT CHALLENGE"};
    static const char* const kRest[3] = {"RETRY", "CHANGE PLAYER", "END CHALLENGE"};
    return row == 0 ? kFirst[mode] : kRest[row - 1];
}

// XL's rank for the screen (challvs 0x5A9C60): 1 + the entries strictly better; 0 ("--") when failed or off the table
int ScreenRank(X86Context& ctx, int st) {
    bool iron = Ironman();
    if (st == 0 && !iron && (::kernel::G<uint8_t>(kOutcome) & 0x11)) return 0;
    uint32_t v = iron ? uint32_t(std::max(IronTotal(3), 0)) : Current(ctx, st);
    const Record* t = g_ranks[iron ? 3 : st];
    bool by_time = st == 0 && !iron;
    int r = 1;
    for (int i = 0; i < kRanks; i++)
        if (t[i].holder != 0x100 && (by_time ? t[i].value < v : t[i].value > v)) r++;
    return r > kRanks ? 0 : r;
}

// the password (XL challvs 0x5AA194 -> 0x21E6A0, src/game/xl_password.cpp): the character, the type, the shown value,
// Speed Demon's split time (Ironman: its three stage scores packed in both values), the player's life and Musou
// maximums. XL's random fillers stay random; the split's speed is random here (XL snapshots it at the split).
void MakePassword(X86Context& ctx, int st) {
    bool iron = Ironman();
    uint32_t unit = ::kernel::R32(0x5428B8 + 0x24);
    int16_t life = unit ? ::kernel::G<int16_t>(unit + 0x230) : 0, musou = unit ? ::kernel::G<int16_t>(unit + 0x262) : 0;
    uint32_t v50 = 0, v54 = 0;
    bool random54 = false;
    if (iron) {
        uint32_t sd = uint32_t(std::min(g_iron.score[0], 9999)), ba = uint32_t(g_iron.score[1]), cm = uint32_t(g_iron.score[2]);
        v50 = (sd & 0x3FFF) | (ba & 0x1F) << 14;
        v54 = ((ba >> 5) & 0xFF) << 11 | (cm & 0x7FF);
    } else if (st == 0) {
        v50 = (::kernel::G<uint8_t>(kOutcome) & 0x11) ? 0 : std::min<uint32_t>(Current(ctx, st), 0x57030);
        v54 = g_split.state ? g_split.at : 0;
    } else {
        v50 = std::min<uint32_t>(Current(ctx, st), 9999);
        random54 = true;
    }
    dw3::XlPassword(life, musou, ::kernel::R32(kPlayerChar), iron ? 3 : uint32_t(st), v50, v54, random54, true, 0.0f,
                    g_end.password);
}

uint32_t Pad() {
    uint32_t player = ::kernel::R32(0x538090);
    return 0x3A57CC + 0x144 * ::kernel::R32(0x3A5CEC + 4 * player);
}
// a button (the game's ids: 1 up, 2 down on the repeat word; 0x110 confirm, 0x220 cancel, 0x10 Start on the press word)
bool Button(X86Context& ctx, uint32_t id, bool repeat) {
    uint32_t pad = Pad();
    uint32_t saved = ctx.ecx;
    ctx.ecx = pad;
    uint32_t mask = ::kernel::CallGuest(ctx, 0xEA730, {id});
    ctx.ecx = saved;
    return (::kernel::R16(pad + (repeat ? 0xFA : 0xF8)) & mask) != 0;
}
void Sound(X86Context& ctx, uint32_t n) { ::kernel::CallGuest(ctx, 0x19410, {n, 0x7F}); }
void Fades(int v) {
    ::kernel::W32(kZoom, uint32_t(v)), ::kernel::W32(kTextFade, uint32_t(v)), ::kernel::W32(kValueFade, uint32_t(v));
}

// one frame of the screen (as 0xAFB60: with the "controller removed" screen when a pad is gone)
void Frame(X86Context& ctx) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = 0x3A57C8;
    bool gone = ::kernel::CallGuest(ctx, 0x43B50, {0}) || (ctx.ecx = 0x3A57C8, ::kernel::CallGuest(ctx, 0x43B50, {1}));
    ctx.ecx = saved;
    if (gone) ::kernel::CallGuest(ctx, 0xD7DF0, {0xAF670});
    else ::kernel::CallGuest(ctx, 0xAF670, {});
}

// the loop (XL 0x5A8720): 0 open, 1 zoom in, 2 menu, 3 close, 4 zoom out; 5 / 6 / 7 the password view
void Run(X86Context& ctx) {
    if (::kernel::R32(kQuit)) return;
    g_end.active = true;
    g_end.pw = 0;
    int state = 0;
    int rows_from = g_end.mode == 1 ? 1 : 0;
    dw3::MenuHover hover;   // the mouse pointing at a row (src/game/menu_mouse.cpp)
    for (;;) {
        switch (state) {
        case 0:
            Sound(ctx, 1);
            Fades(8);
            state = 1;
            break;
        case 1:
            if (!::kernel::R32(kZoom)) state = 2;
            break;
        case 2:
            if (int at = hover.Row(dw3::kMenuPicture, 0, 340, 0xFE, 0x14, 0x14, 4); at >= rows_from && at != g_end.cursor) {
                g_end.cursor = at;
                Sound(ctx, 0);
            }
            if (Button(ctx, 1, true)) {
                g_end.cursor = g_end.cursor <= rows_from ? 3 : g_end.cursor - 1;
                Sound(ctx, 0);
            } else if (Button(ctx, 2, true)) {
                g_end.cursor = g_end.cursor >= 3 ? rows_from : g_end.cursor + 1;
                Sound(ctx, 0);
            } else if (Button(ctx, 0x110, false)) {
                Sound(ctx, 2);
                if (g_end.mode == 2 && g_end.cursor == 0) {
                    state = 5;
                } else {
                    static const int kChoice[4][4] = {{kContinue, kRetry, kChange, kEnd},
                                                      {kNoChoice, kRetry, kChange, kEnd},
                                                      {kNoChoice, kRetry, kChange, kEnd},
                                                      {kNext, kRetry, kChange, kEnd}};
                    g_end.choice = kChoice[g_end.mode][g_end.cursor];
                    state = 3;
                }
            } else if (g_end.mode == 0 && (Button(ctx, 0x10, false) || Button(ctx, 0x220, false))) {
                g_end.choice = kContinue;   // Start / back: resume, as the Xbox's pause
                state = 3;
            }
            break;
        case 3:
            Sound(ctx, 1);
            Fades(-8);
            state = 4;
            break;
        case 4:
            if (!::kernel::R32(kZoom)) {
                g_end.active = false;
                return;
            }
            break;
        case 5:   // the frame collapses to its right edge, the password under it
            g_end.pw = std::min(g_end.pw + 8, 128);
            if (g_end.pw == 128) state = 6;
            break;
        case 6:
            if (Button(ctx, 0x110, false) || Button(ctx, 0x220, false)) Sound(ctx, 1), state = 7;
            break;
        case 7:
            g_end.pw = std::max(g_end.pw - 8, 0);
            if (!g_end.pw) state = 2;
            break;
        }
        Frame(ctx);
        if (::kernel::R32(kQuit)) {   // a reset (0xAF670 from [0x5A0CAC])
            g_end.choice = kNoChoice;
            g_end.active = false;
            return;
        }
    }
}


struct Texts {
    X86Context& ctx;
    uint32_t pk;
    int n = 0;
    void Add(const char* str, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, int alpha) {
        int len = int(std::strlen(str));
        if (!len || alpha <= 0 || n + len > kEndSprites) return;
        std::memcpy(::kernel::HostPtr(g_text), str, size_t(len) + 1);
        uint32_t sp = pk + 0x10 + uint32_t(n) * 0xA0;
        ::kernel::CallGuest(ctx, kDigits, {sp, uint32_t(len), uint32_t(x), uint32_t(y), 0x64, uint32_t(w), uint32_t(h), g_text});
        for (int i = 0; i < len; i++) {
            uint32_t c = sp + uint32_t(i) * 0xA0;
            ::kernel::G<uint8_t>(c + 0x70) = r, ::kernel::G<uint8_t>(c + 0x71) = g, ::kernel::G<uint8_t>(c + 0x72) = b;
            ::kernel::G<uint8_t>(c + 0x73) = uint8_t(std::min(alpha, 128));
            ::kernel::G<float>(c + 0x74) = 1.0f;
        }
        n += len;
    }
};
}  // namespace

void XlEndReset() {
    g_end.shown = g_end.ending = g_end.active = false;
    g_iron.scored = false;
}

// [[hook]] at 0x7125D, the battle loop's top (the last frame presented; on_true 0x7167E, the loop's exit): in Xtreme,
// once the result banner starts to close (its state 4; the jingle done, the banner still whole in the frame), XL's
// end screen through the pause (0x70420, its sound / vibration bracket), then the battle ends
bool Dw3XlEndScreen(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0 || g_end.shown || ::kernel::R32(kBanner) != 4 || (::kernel::R32(kFlags) & 0x100)) return false;
    g_end.shown = true;
    bool iron = Ironman();
    if (iron) IronmanScore(ctx);
    bool failed = (::kernel::G<uint8_t>(kOutcome) & 0x11) != 0;
    g_end.mode = iron ? (st < 2 ? 3 : 2) : (st == 0 && failed ? 1 : 2);
    if (dw3::GuardChallenge() && g_end.mode != 3) g_end.mode = 1;   // two to four: no password, which is a run's by one, and no rank
    g_end.cursor = g_end.mode == 1 ? 1 : 0;
    g_end.rank = g_end.mode == 3 ? 0 : ScreenRank(ctx, st);
    g_end.choice = kNoChoice;
    if (g_end.mode == 2) MakePassword(ctx, st);
    LOGI("challenge: end screen, mode %d, rank %d", g_end.mode, g_end.rank);
    g_end.ending = true;
    ::kernel::W32(kFlags, ::kernel::R32(kFlags) | 1);
    ::kernel::CallGuest(ctx, 0x70420, {});
    ::kernel::W32(kFlags, ::kernel::R32(kFlags) & ~3u);
    g_end.ending = false;
    if (g_end.choice == kNoChoice && !(::kernel::R32(kFlags) & 0x100)) g_end.choice = kEnd;
    LOGI("challenge: end screen choice %d", g_end.choice);
    return true;
}

// [[hook]] at 0xAFD4E, the mode-10 pause screen about to fill its values and run (0xAFD10; on_true 0xAFD58, its
// return: [0x538248] 0 resumes, 1 quits): in Xtreme XL's screen; the pause's RETRY / CHANGE PLAYER / END CHALLENGE quit
// the battle, the choice then read by the challenge loop (Dw3XlChallengeAgain)
bool Dw3XlScreenRun(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0) return false;
    if (!g_text) g_text = mem::AllocSystem(32, 16);
    if (!g_end.ending) {
        g_end.mode = 0, g_end.cursor = 0, g_end.rank = 0, g_end.choice = kNoChoice;
    }
    ::kernel::CallGuest(ctx, 0xAE700, {});
    Run(ctx);
    if (!g_end.ending && g_end.choice != kContinue && g_end.choice != kNoChoice) ::kernel::W32(kQuit, 1);
    return true;
}

// [[hook]] at 0xAE201, the screen's bands, PAUSE and remaining time ready to send (0xADF00, block esi): no button
// legend (the rows are there); the pause: PAUSE and the time above the rows (XL: PAUSE at y 0x68); the end screen
// without them (XL 0x5AB274)
void Dw3XlScreenBands(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_end.active) return;
    uint32_t b = ctx.esi;
    ::kernel::G<uint8_t>(b + 0x663) = 0;   // the legend sprite's alpha
    for (uint32_t i = 0; i < 5; i++) {
        uint32_t sp = b + 0x2D0 + i * 0xA0;
        if (g_end.mode) ::kernel::G<uint8_t>(sp + 0x73) = 0;
        else ::kernel::G<uint16_t>(sp + 0x82) = 0x68 << 4, ::kernel::G<uint16_t>(sp + 0x92) = (0x68 + 0x20) << 4;
    }
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t sp = b + 0x690 + i * 0xA0;
        if (g_end.mode) ::kernel::G<uint8_t>(sp + 0x73) = 0;
        else ::kernel::G<uint16_t>(sp + 0x82) = 0x90 << 4, ::kernel::G<uint16_t>(sp + 0x92) = (0x90 + 0x18) << 4;
    }
}

// [[hook]] at 0xADD3B, the frozen frame's quad (0xADC50: left [esp+0x84], top [esp+0xC], right [esp+0xAC], bottom
// [esp+0x10]): the password view folds it to its right edge (XL 0x5AB7C0 phase 2: left -> 608, top -> 336)
void Dw3XlScreenInset(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_end.active || !g_end.pw) return;
    int x0 = int(::kernel::R32(ctx.esp + 0x84)), y0 = int(::kernel::R32(ctx.esp + 0xC));
    ::kernel::W32(ctx.esp + 0x84, uint32_t(x0 + (608 - x0) * g_end.pw / 128));
    ::kernel::W32(ctx.esp + 0xC, uint32_t(y0 + (336 - y0) * g_end.pw / 128));
}

// [[hook]] at 0xAF69E, the screen's frame drawn (0xAF670): XL's rows (0x5AA9D4), RANK (0x5AAE50) and password
void Dw3XlScreenDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_end.active || !g_text) return;
    uint32_t buffer = ::kernel::R32(kBuffer) & 1;
    Texts t{ctx, kEndAt + buffer * kEndSize};
    int a = std::min<int>(::kernel::G<uint8_t>(kValueAlpha), 128);
    for (int row = 0; row < 4; row++) {
        bool on = row == g_end.cursor;
        // (German active: the German XL disc's words; a long row narrower, inside the panel left of the picture)
        const char* s = dw3::GermanFormat(RowText(g_end.mode, row));
        int len = int(std::strlen(s));
        int w = len > 15 ? std::max(9, 240 / len) : 16;
        t.Add(s, 0x20, 0xFE + 0x14 * row, w, 16, on ? 0xA0 : 0x80, on ? 0xA0 : 0x80, on ? 0x20 : 0x80, a);
    }
    const bool together = g_end.mode && dw3::GuardChallenge();
    if (together) dw3::ChallengeEnding();   // who won, in RANK's place (settings_ui.cpp)
    if (!together && (g_end.mode == 1 || g_end.mode == 2)) {
        t.Add(dw3::GermanFormat("RANK"), 0x20, 0xB0, 24, 24, 0xB0, 0x40, 0x20, a);
        int r = g_end.rank;
        if (r == 0) {
            t.Add("--", 0x98, 0xB0, 24, 24, 0x20, 0x20, 0x60, a);
        } else {
            char n[4];
            std::snprintf(n, sizeof n, "%d", r);
            uint8_t k = uint8_t(8 * (r - 1));
            t.Add(n, r == 10 ? 0x9C : 0xA4, 0x98, 32, 48, uint8_t(0xA0 - k), 0xC0, uint8_t(0x20 + k), a);
        }
    }
    if (g_end.pw) {
        static const uint8_t kCol[3][3] = {{0x80, 0xC0, 0x40}, {0x88, 0xB8, 0x30}, {0x90, 0xB0, 0x20}};
        for (int line = 0; line < 3; line++) {
            char l[10];
            std::memcpy(l, g_end.password + 9 * line, 9);
            l[9] = 0;
            t.Add(l, 300, 164 + 40 * line, 32, 32, kCol[line][0], kCol[line][1], kCol[line][2], a * g_end.pw / 128);
        }
    }
    if (!t.n) return;
    ::kernel::CallGuest(ctx, kPacket, {t.pk, uint32_t(t.n * 0xA0 / 16)});
    ::kernel::CallGuest(ctx, kSend, {kLists + buffer * 32, t.pk, uint32_t(t.n * 0xA0 / 16 + 1), 0, 0, 0});
}

// [[hook]] at 0x6E7F1, the challenge battle over (0x6E7D0): after the end screen's RETRY / CHANGE PLAYER the run is
// still ranked and a reward given (GET ITEM), with no results, save prompt or Game Over; NEXT CHALLENGE goes straight
// on (on_true 0x6E827). END CHALLENGE and the pause's quit take the stock paths.
bool Dw3XlEndChoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlChallengeStage() < 0 || (::kernel::R32(kFlags) & 0x100)) return false;
    int c = g_end.choice;
    if (c != kRetry && c != kChange && c != kNext) return false;
    if (c != kNext) {
        if (Ironman()) {
            if (XlChallengeStage() == 2) IronmanRank();   // XL 0x1449F8: only after the last stage
        } else {
            XlChallengeResult(ctx);
            if (::kernel::R16(0x411916)) {   // a reward: XL's GET ITEM, with Hall of Warriors
                ::kernel::CallGuest(ctx, 0x17390, {0x1E, 0xFFFFFFFFu});
                ::kernel::CallGuest(ctx, 0x7BA90, {});
            }
        }
    }
    return true;
}

// [[hook]] at 0x85DA8 too, before the next one: CHANGE PLAYER with the controllers played by several, or by one where more could
// join: the loop's own select again, with all that goes with it (guard_challenge.cpp; on_true 0x85D4E)
bool Dw3XlChallengeAgainAll(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_end.choice != kChange || !dw3::ChallengeAgain(::kernel::R32(ctx.esp + 0x10))) return false;
    if (Ironman()) {   // from its first stage
        g_iron = Iron{};
        ::kernel::W32(ctx.esp + 0x10, 13);
    }
    g_end.choice = kNoChoice;
    ::kernel::CallGuest(ctx, 0x17390, {0x1C, 0xFFFFFFFFu});   // the menus' music
    LOGI("challenge: change player, the whole select");
    return true;
}

// [[hook]] at 0x85DA8, the challenge loop after a battle (0x85CE0: characters [esp+4] / [esp+8], side [esp+0xC], map
// [esp+0x10]; on_true 0x85D71, the stage's setup): the screen's choice (XL 0x157BC4). NEXT CHALLENGE: Ironman's next
// stage (13 -> 18 -> 21). RETRY: the same stage again (Ironman: from its first). CHANGE PLAYER: the character select,
// then the same stage (Ironman: from its first). END CHALLENGE: the stock path (the main menu).
bool Dw3XlChallengeAgain(X86Context& ctx, uint8_t* base) {
    (void)base;
    int c = g_end.choice;
    g_end.choice = kNoChoice;
    if (XlChallengeType() < 0) return false;
    bool iron = Ironman();
    if (c == kNext && iron) {
        uint8_t map = ::kernel::G<uint8_t>(0x4117A5);
        ::kernel::W32(ctx.esp + 0x10, map == 13 ? 18 : 21);
        ::kernel::W32(ctx.esp + 0xC, 0);
        return true;
    }
    if (c != kRetry && c != kChange) return false;
    if (iron) {
        g_iron = Iron{};
        ::kernel::W32(ctx.esp + 0x10, 13);
        ::kernel::W32(ctx.esp + 0xC, 0);
    }
    if (c == kRetry) return true;
    ::kernel::CallGuest(ctx, 0x17390, {0x1C, 0xFFFFFFFFu});   // the menus' music, as the loop's start
    uint32_t ok = ::kernel::CallGuest(ctx, 0x380E0, {0xA, 0, ctx.esp + 8, ctx.esp + 4});
    LOGI("challenge: change player: %u, cancel %u", ok, ::kernel::R32(0x5952A8));
    return ok && !::kernel::R32(0x5952A8);   // cancel: the stock path back to the picker; else the stage
}
