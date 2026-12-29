// XL's Bodyguards page and XL's Custom growth screen (stage 1 of XL's bodyguards: the UI; research in the side-session
// notes xl_bodyguards_page_plan.md, xl_bodyguards.md, xl_bodyguards_battle_plan.md). With XL content on, XL's page
// (SLUS_206.17 0x205CF0: loop, 0x207450 values, 0x207970 draw) replaces the Xbox's Preparation > Equipment > Bodyguards
// page (0x21EA0); off, the Xbox page runs untouched. The page works on XL's data (src/game/xl_bodyguards.h): the four
// shared units and each player's working copy with XL's offsets, so XL's handlers port line for line.
//
// The loop runs here, a frame at a time through the menu frame (0x2FDC0), as the Xbox page's loop does: the game's own
// slide (0x2A4D50 / 0x2A4D5C, 12 frames, the Xbox page's and XL's alike) and cursor pulse (0x2AD19C) keep going, and the
// Xbox page's draw (0x20260, called from the frame while the slide is out) draws XL's layout instead. Pictures: the
// Xbox's menu atlases where XL's are the same (bank A linkdataUS 1, bank B linkdataUS 2: XL palette n = Xbox n up to
// 0x23, XL 0x2F = Xbox 0x31), and XL's own labels from xl\runan\bg_labels.tm2 (tools\xl\make_bodyguards.py: UNIT,
// GROWTH TYPE, UNIFORM, CHANGE EQUIPMENT, SEX, MEMBERS). Text: the Xbox menu font (0x80030 setup, 0x7F3F0 letters,
// 0x7EC90 width; XL's 0x153970 / 0x1539D0 / 0x154340 with the same arguments) and number font (0x8A3A0, XL 0x1C22B0).
//
// Input, XL's way on the Xbox pad: Up / Down move over the 7 rows (wrapping); A on rows 0-5 enters edit mode, where
// Left / Right change the row's value and B leaves it; B outside edit mode leaves the page. Row 6 (CHANGE EQUIPMENT)
// opens XL's BG equipment page (stage 2, RunEquip). With a Warrior bodyguard picked on the main menu
// (stage 4) the page is locked with the error sound, as XL's Equipment dispatcher (0x1F7240) does.
//
// The Custom growth screen (XL's results overlay, dbase 0x5B7E70 input, 0x5B8820 values, 0x5B7DE0 commit): after a
// battle, a player whose unit grows Custom and has points to give spends them on Rank, Life (Musou with it), Attack
// and Defense, entered where the player confirms the finished count-up (0xB3F61, XL state 7 -> 8), before the page
// slides out. XL edits its growth page in place (the default, on XL's growth page DrawResults, hook 0xB6AB9); the
// page helper's own panel over the page (DrawCustom, hook 0xB3CDC) is the other choice, kept for the user to pick.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/menu_mouse.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp
}

namespace dw3 {
bool& XlMode();
bool GermanActive();   // src/game/lang_german.cpp
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp: the pack's line, else en
std::filesystem::path GermanDir();
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: a pack's copy, if any
uint32_t ServedPack();   // src/game/lang_german.cpp: 3 with 日本語
}

namespace dw3 {
bool XlMusouCleared(uint32_t ch);   // src/game/xl_musou.cpp
bool XlTacticsUnlocked(int k);      // src/game/xl_costume_select.cpp
}  // namespace dw3
namespace dw3::xlbg {
// the battle side (src/game/xl_bg_battle.cpp): a Custom unit's points to give after a battle (0 none), and the points
// given (rank, life, attack, defense: XL dbase 0x5B7DE0's commit)
int CustomPoints(int p);
void SpendCustom(int p, const int add[4]);

// XL's four locked uniform colours: Yellow (5), White (6), Black (7), Peach (8). XL 0x206440 tests its save:
// [0x2B0214] / [0x2B0124] / [0x2B0064] == 10 for Yellow / Black / Peach are Zhang Jiao's (0x1B), Dong Zhuo's (0x11)
// and Diao Chan's (9) Musou progress (character record + 0x14; 10 = the course cleared, src/game/xl_musou.cpp), and
// [0x29CCF8] != 0 for White is Lu Bu's Tactics costume unlocked (src/game/xl_costume_select.cpp: all seven XL
// courses cleared and the special Chi Bi won)
bool ColourUnlocked(int colour) {
    switch (colour) {
    case 5: return XlMusouCleared(0x1B);
    case 6: return XlTacticsUnlocked(0);
    case 7: return XlMusouCleared(0x11);
    case 8: return XlMusouCleared(9);
    default: return true;
    }
}
}  // namespace dw3::xlbg

void XlTitleStale();   // src/game/xl_challenge.cpp: its title picture shares the texture place and id used here
bool g_equip_layout = false;   // the BG equipment page is up (src/game/taller_view.cpp lays it out by XlBgEquipOpen)

namespace dw3 {
bool GermanList(uint32_t va, const char** list, int n);   // src/game/lang_german.cpp: the German XL disc's names
}
namespace {
namespace xb = dw3::xlbg;
using ::kernel::CallGuest;
using ::kernel::CallGuest64;

// ---- the game's pieces ----
constexpr uint32_t kSlideState = 0x2A4D50;   // the page's slide: 1 in, 2 out, 0 still (0x21150 steps it)
constexpr uint32_t kSlideT = 0x2A4D5C;       // 0..12: 0 out of view
constexpr uint32_t kPulse = 0x2AD19C;        // the cursor's pulse, 0..0x2F
constexpr uint32_t kXboxCursor = 0x2A4D48;   // the Xbox page's cursor (5: none)
constexpr uint32_t kAbortA = 0x36DD84, kAbortB = 0x36DD80;   // set by the menu frame: leave the page at once
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;
constexpr uint32_t kMenuFrame = 0x2FDC0, kPadGone = 0x43B50, kPadScreen = 0xD7DF0, kPads = 0x3A57C8;
constexpr uint32_t kButton = 0xEA730, kSound = 0x19410;
constexpr uint32_t kHelpShow = 0x76270, kHelpHide = 0x76250, kHelpText = 0x221610, kHelpPacket = 0x3E4C20,
                   kHelpCount = 0x3E6C28;
constexpr uint32_t kPacket = 0xC8B60, kSprite = 0xC9460, kSend = 0xE7390, kFrame = 0x2A0B0, kBarBuild = 0x2A5F0,
                   kBarPlace = 0x2A450, kFontSetup = 0x80030, kText = 0x7F3F0, kWidth = 0x7EC90, kDigits = 0x8A3A0,
                   kBankA = 0x8A120, kBankB = 0x8A150, kConvert = 0xD8B50;
constexpr uint32_t kZ = 0xFE00;   // the menus' depth
// the results (0xB3D80 loop)
constexpr uint32_t kResultsFrame = 0xB3C90, kResultsAbort = 0x547720;
// sounds (the Xbox's menu set: 1 move, 2 decide, 3 change, 4 back, 5 can't)
constexpr uint32_t kMove = 1, kDecide = 2, kChange = 3, kBack = 4, kError = 5;

// the labels' texture: challenge_titles.tm2's place and id (16300, 0x296; the ids past 0x297 have no palette slot,
// 0xD88D0), which is only used on the results' ranking page and made again there (XlTitleStale)
constexpr uint32_t kLabelsPlace = 16300, kLabelsId = 0x296;

// the draw chain keeps PS2-style 28-bit addresses, so the packets live low: a block of the user space (the console's
// NtAllocateVirtualMemory; bottom up, so just above the executable), shared by the page and the Custom screen (never
// on screen together), two buffers
constexpr uint32_t kBufSize = 0x12000, kLowSize = 2 * kBufSize;
constexpr uint32_t kSpriteSize = 0xA0, kLetterSize = 0xD0, kFrameSize = 9 * kSpriteSize, kBarSize = 4 * 0xB0,
                   kWindowSize = 5 * 0xB0;
constexpr uint32_t kWindowBuild = 0x2A340, kWindowPlace = 0x2A1A0, kWraps = 0x7EBE0;

// ---- XL's tables (SLUS_206.17) ----
const char* kBodies[4] = {"Male", "Female", "Nanman Male", "Nanman Female"};          // 0x2533F0
[[maybe_unused]] const bool kBodiesDe = dw3::GermanList(0x2533F0, kBodies, 4);
const char* kRanks[4] = {"Private", "Sergeant", "Major", "Guard"};                    // 0x2533A0
[[maybe_unused]] const bool kRanksDe = dw3::GermanList(0x2533A0, kRanks, 4);
const char* kClasses[4] = {"Infantry", "Fighter", "Warrior", "Elite"};               // 0x2533B0
[[maybe_unused]] const bool kClassesDe = dw3::GermanList(0x2533B0, kClasses, 4);
const char* kTypes[5] = {"Sword", "Spear", "Pike", "Bow", "Crossbow"};               // 0x253370
[[maybe_unused]] const bool kTypesDe = dw3::GermanList(0x253370, kTypes, 5);
const char* kOrders[4] = {"Attack", "Defense", "Support", "Shield"};                  // 0x253390
[[maybe_unused]] const bool kOrdersDe = dw3::GermanList(0x253390, kOrders, 4);
const char* kGrowths[5] = {"Balanced", "Life/Musou", "Attack", "Defense", "Custom"};  // 0x253400
[[maybe_unused]] const bool kGrowthsDe = dw3::GermanList(0x253400, kGrowths, 5);
const char* kColours[9] = {"Normal", "Blue", "Red", "Green", "Purple", "Yellow", "White", "Black", "Peach"};
[[maybe_unused]] const bool kColoursDe = dw3::GermanList(0x2533C0, kColours, 9);
const char* kBgWeapons[15] = {"Iron Sword", "Long Sword", "Elder Sword", "Spear", "Dragon Spear",
                                    "Crescent Blade", "Long Pike", "Heavenly Spear", "Tiger's Chin", "Iron Bow",
                                    "Steel Bow", "Gale Bow", "Iron Crossbow", "Steel Crossbow", "Wind Crossbow"};
[[maybe_unused]] const bool kBgWeaponsDe = dw3::GermanList(0x253330, kBgWeapons, 15);
const char* kBgItems[10] = {"BG Peacock Urn", "BG Dragon Amulet", "BG Tiger Amulet", "BG Tortoise Amulet",
                                  "Huang's Bow (BG)", "BG Shell Armor", "BG Speed Scroll", "BG Wind Scroll",
                                  "BG Elixir", "BG Healing Scroll"};   // 0x253020
[[maybe_unused]] const bool kBgItemsDe = dw3::GermanList(0x253020, kBgItems, 10);
// a uniform colour's font colour (0x28D3F0 -> XL's letter colours 0x2C59C0, the bottom of each letter's gradient)
constexpr uint8_t kColourFont[9] = {9, 3, 1, 2, 5, 4, 7, 0, 8};
constexpr uint8_t kFontRgb[10][3] = {{0x30, 0x30, 0x30}, {0x80, 0x20, 0x20}, {0x20, 0x80, 0x20}, {0x20, 0x20, 0x80},
                                     {0x60, 0x60, 0x20}, {0x60, 0x20, 0x60}, {0x20, 0x60, 0x60}, {0x60, 0x60, 0x60},
                                     {0x80, 0x40, 0x60}, {0x48, 0x48, 0x48}};
constexpr int16_t kLifeLv[12] = {150, 160, 170, 180, 190, 200, 210, 220, 230, 240, 250, 260};   // 0x2553A0
constexpr int16_t kAtkLv[12] = {40, 50, 60, 70, 80, 90, 100, 110, 115, 120, 125, 130};          // 0x2553B8
constexpr int16_t kDefLv[12] = {40, 50, 60, 70, 80, 90, 100, 110, 115, 120, 125, 130};          // 0x2553E8
constexpr uint8_t kRankLife[4] = {0, 10, 20, 30};                                                // 0x255374
constexpr uint8_t kBgWeaponAttack[15] = {8, 15, 20, 7, 15, 20, 7, 15, 20, 7, 15, 20, 8, 15, 20}; // 0x285370 + 0x3B
// the bars' fill colours (the Xbox page's, the same as XL's): life, musou, attack, defense
constexpr uint8_t kBarRgb[4][3] = {{0x23, 0x5F, 0x5F}, {0x5F, 0x32, 0x4B}, {0x5F, 0x41, 0x32}, {0x23, 0x5F, 0x37}};

// ---- the stats shown (XL 0x207450: 0x1BC750 without equipment, then 0x201280's equipment bonus) ----
struct Stats {
    int value[4];   // life, musou, attack, defense
    int width[4];   // the bars, 0x88 at most
};

void AddBonus(int* b, uint8_t kind, uint8_t level) {   // a BG item kind's menu stat (0x28A4B0's mask: 8 / 4 / 0x10 / 0x20)
    if (kind < 4) b[kind] += level;
}

Stats StatsOf(const uint8_t* pl) {
    int bonus[4] = {};
    uint8_t w = pl[0x74], it = pl[0x75];
    if (w < xb::kWeapons) {   // XL 0x201280: the weapon's attack and its first three attribute slots
        const uint8_t* r = xb::D().weapons[w];
        if (r[0x0B] < xb::kWeapons) bonus[2] += kBgWeaponAttack[r[0x0B]];
        for (int s = 0; s < 3; s++)
            if (r[2 * s] != xb::kNoItem) AddBonus(bonus, r[2 * s], r[2 * s + 1]);
    }
    if (it < xb::kItems && xb::D().items[it][0] != xb::kNoItem) AddBonus(bonus, xb::D().items[it][0], xb::D().items[it][1]);
    bonus[0] = std::min(bonus[0], 150), bonus[1] = std::min(bonus[1], 150);
    bonus[2] = std::min(bonus[2], 100), bonus[3] = std::min(bonus[3], 100);
    Stats s;
    int life = std::min(kLifeLv[std::min<int>(pl[0x63], 11)] + kRankLife[pl[0x67] & 3], 400);   // XL 0x1BC750
    int def = kDefLv[std::min<int>(pl[0x65], 11)];
    if (pl[0x6B] == 3) def = int(float(def) * 1.5f);   // Shield
    s.value[0] = s.value[1] = life;
    s.value[2] = std::min<int>(kAtkLv[std::min<int>(pl[0x64], 11)], 250);
    s.value[3] = std::min(def, 250);
    for (int i = 0; i < 4; i++) {
        int cap = i < 2 ? 400 : 250;
        s.value[i] = std::min(s.value[i] + bonus[i], cap);
        s.width[i] = s.value[i] * 0x88 / cap;
    }
    return s;
}

// ---- drawing ----
struct Guest {
    bool tried = false, ok = false;
    uint32_t low = 0;              // the packets (kLowSize)
    uint32_t str = 0;              // a string for the game's text calls (64 bytes)
    uint32_t help = 0;             // the edit mode's help line
    std::vector<char> labels;      // bg_labels.tm2
    uint32_t labels_guest = 0, next = 0;
    uint32_t tex[2] = {};          // the labels' TEX0
    bool tex_ok = false;
} g;

// the edit help line and bg_labels.tm2 (the pack's with one active: read again after a pack switch)
void PackFiles() {
    static const char kEditHelp[] = "\x1bM5Change \x1bM1Return";   // XL's help 0xF ("M5Change M2Exit")
    const char* eh = dw3::GermanFormat(kEditHelp);   // (German active: the pack's line, formats.bin)
    std::memcpy(::kernel::HostPtr(g.help), eh, std::min<size_t>(std::strlen(eh), 63) + 1);
    // (German active: the pack's, from the German XL disc: tools\xl\port_german.py; 日本語: the Japanese XL disc's)
    std::filesystem::path lp = dw3::XlRunanFile("bg_labels.tm2");
    std::ifstream f(lp, std::ios::binary);
    g.labels.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (g.labels.size() < 64 || std::memcmp(g.labels.data(), "TIM2", 4) != 0) {
        LOGW("bodyguards: bg_labels.tm2 missing, XL's page without its UNIT / GROWTH TYPE / UNIFORM / SEX labels");
        g.labels.clear();
    } else {
        g.labels_guest = mem::AllocSystem(uint32_t(g.labels.size() + 15) & ~15u, 64);
        std::memcpy(::kernel::HostPtr(g.labels_guest), g.labels.data(), g.labels.size());
    }
    g.tex_ok = false;
}

bool Ready() {
    if (g.tried) {
        static uint32_t seen = 0;
        if (g.ok && dw3::PackChanged(seen)) PackFiles();   // (a pack switched)
        return g.ok;
    }
    g.tried = true;
    uint32_t base = 0, size = kLowSize;
    uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + kLowSize > 0x10000000u) {
        LOGW("bodyguards: no low memory for XL's page (%08X at %08X), the Xbox page stays", st, base);
        return false;
    }
    g.low = base;
    g.str = mem::AllocSystem(64, 16);
    g.help = mem::AllocSystem(64, 16);
    g.next = mem::AllocSystem(16, 16);
    PackFiles();
    LOGI("bodyguards: XL's page packets at %08X", g.low);
    g.ok = true;
    return true;
}

// the labels' texture, made at each page entry (texture memory is the screen's)
void LabelsTexture(X86Context& ctx) {
    g.tex_ok = false;
    if (!g.labels_guest) return;
    ::kernel::W32(g.next, 0);
    uint64_t t = CallGuest64(ctx, kConvert, {g.labels_guest, kLabelsPlace, g.next, kLabelsId, 1});
    g.tex[0] = uint32_t(t), g.tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as 0xD8410(lo, hi, 2)
    g.tex_ok = true;
    XlTitleStale();
}

// a packet being filled this frame
struct Pk {
    X86Context& ctx;
    uint32_t start, at, end;
    int dx = 0;           // the slide
    uint32_t z = kZ;      // the depth (the results: 0x64)

    explicit Pk(X86Context& c) : ctx(c) {
        start = g.low + (::kernel::R32(kBuffer) & 1) * kBufSize;
        at = start + 0x10;
        end = start + kBufSize;
    }
    uint32_t Take(uint32_t n) {
        if (at + n > end) return 0;
        uint32_t r = at;
        at += n;
        return r;
    }
    void Send() {
        uint32_t len = (at - start - 0x10) / 16;
        if (!len) return;
        CallGuest(ctx, kPacket, {start, len});
        CallGuest(ctx, kSend, {kLists + (::kernel::R32(kBuffer) & 1) * 32, start, len + 1, 0, 0, 0});
    }
    // a picture's (u, v, w, h) over (x0, y0)-(x1, y1); a = 0: the sprite's own colour
    void Sprite(uint64_t tex, int u, int v, int w, int h, int x0, int y0, int x1, int y1, uint8_t r = 0, uint8_t gg = 0,
                uint8_t b = 0, uint8_t a = 0) {
        uint32_t sp = Take(kSpriteSize);
        if (!sp) return;
        x0 += dx, x1 += dx;
        // with 日本語 the HUD atlas's prep words (階級 / 称号 / 武勲ポイント) where the Japanese atlas has them, at their
        // own widths (src/game/jp_names.cpp kPrepWords: cut at the US places they showed halves, the user 30 Nov)
        if (dw3::ServedPack() >= 3 && h == 16 && (v == 0xB0 || v == 0xC0)) {
            static const int kWords[][4] = {{0x1D8, 0x36, 0x1D8, 0x28}, {0x20E, 0x2A, 0x200, 0x28}, {0x238, 0x40, 0x228, 0x50}};
            for (const auto& p : kWords)
                if (u == p[0] && w == p[1]) {
                    x1 = x0 + (x1 - x0) * p[3] / p[1];
                    u = p[2], w = p[3];
                    break;
                }
        }
        CallGuest(ctx, kSprite, {sp, uint32_t(tex), uint32_t(tex >> 32), uint32_t(x0), uint32_t(y0), z, uint32_t(u),
                                 uint32_t(v), uint32_t(w), uint32_t(h), 2, 0, 1});
        ::kernel::G<uint16_t>(sp + 0x80) = uint16_t(x0 << 4), ::kernel::G<uint16_t>(sp + 0x82) = uint16_t(y0 << 4);
        ::kernel::G<uint16_t>(sp + 0x90) = uint16_t(x1 << 4), ::kernel::G<uint16_t>(sp + 0x92) = uint16_t(y1 << 4);
        if (a) {
            ::kernel::G<uint8_t>(sp + 0x70) = r, ::kernel::G<uint8_t>(sp + 0x71) = gg, ::kernel::G<uint8_t>(sp + 0x72) = b;
            ::kernel::G<uint8_t>(sp + 0x73) = a;
            ::kernel::G<float>(sp + 0x74) = 1.0f;
        }
    }
    void Label(int u, int v, int w, int h, int x, int y, int dw = 0) {   // from bg_labels.tm2
        if (g.tex_ok) Sprite(uint64_t(g.tex[1]) << 32 | g.tex[0], u, v, w, h, x, y, x + (dw ? dw : w), y + h);
    }
    uint64_t BankA(uint32_t pal) { return CallGuest64(ctx, kBankA, {pal}); }
    uint64_t BankB(uint32_t pal) { return CallGuest64(ctx, kBankB, {pal}); }
    void Frame(int x, int y, int w, int h) {   // the menus' window (9 pieces)
        uint32_t sp = Take(kFrameSize);
        if (sp) CallGuest(ctx, kFrame, {sp, uint32_t(x + dx), uint32_t(y), z, uint32_t(w), uint32_t(h), 0});
    }
    // the feathered box (XL 0x1F0440 / 0x1F05F0 = Xbox 0x2A340 / 0x2A1A0: a dark centre, 8-pixel edges fading out)
    void Window(int x, int y, int w, int h) {
        uint32_t sp = Take(kWindowSize);
        if (!sp) return;
        CallGuest(ctx, kWindowBuild, {sp, uint32_t(x + dx), uint32_t(y), z, uint32_t(w), uint32_t(h), 8, 0x10, 8, 0x28,
                                      0x50});
        CallGuest(ctx, kWindowPlace, {sp, uint32_t(x + dx), uint32_t(y), uint32_t(w), uint32_t(h), 8, 0x50});
    }
    void Cursor(int x, int y, int w, int h, int alpha) {   // the menus' pulsing row bar
        uint32_t sp = Take(kBarSize);
        if (!sp) return;
        CallGuest(ctx, kBarBuild, {sp, uint32_t(x + dx), uint32_t(y), z, uint32_t(w), uint32_t(h), 0xA});
        CallGuest(ctx, kBarPlace, {sp, uint32_t(x + dx), uint32_t(y), uint32_t(w), uint32_t(h), 0xA, uint32_t(alpha)});
    }
    int Width(const char* s, int wrap, int scale) {
        std::memcpy(::kernel::HostPtr(g.str), s, std::min<size_t>(std::strlen(s) + 1, 63));
        ::kernel::G<char>(g.str + 63) = 0;
        return int(CallGuest(ctx, kWidth, {g.str, uint32_t(wrap), uint32_t(scale)}));
    }
    // menu font text at (x, y) (letters scale / 16 wide, `line` tall and apart, wrapping at `wrap`); colour: an XL font
    // colour (-1 the font's own)
    void Text(const char* s, int x, int y, int scale, int line, int wrap, int alpha = 0x80, int colour = -1,
              int box = 0) {
        size_t len = std::min<size_t>(std::strlen(s), 63);
        if (!len) return;
        uint32_t need = uint32_t(len) * kLetterSize;
        if (at + need > end) return;
        std::memcpy(::kernel::HostPtr(g.str), s, len);
        ::kernel::G<char>(g.str + len) = 0;
        CallGuest(ctx, kFontSetup, {uint32_t(scale), uint32_t(line), uint32_t(wrap), uint32_t(box ? box : line),
                                    uint32_t(x + dx), uint32_t(y), z});
        uint32_t n = CallGuest(ctx, kText, {at, 1, uint32_t(len), 0, g.str});
        n = std::min<uint32_t>(n, uint32_t(len));
        for (uint32_t i = 0; i < n; i++) {
            uint32_t c = at + i * kLetterSize;
            for (uint32_t k = 0; k < 4; k++) ::kernel::G<uint8_t>(c + 0x73 + k * 0x18) = uint8_t(alpha);
            if (colour >= 0)   // the two bottom corners (the emitter's gradient: grey top, the colour below)
                for (uint32_t k : {0xA0u, 0xB8u})
                    for (uint32_t j = 0; j < 3; j++) ::kernel::G<uint8_t>(c + k + j) = kFontRgb[colour][j];
        }
        at += n * kLetterSize;
    }
    // number font: n characters of s (padded as given) at (x, y), each w x h
    void Digits(const char* s, int n, int x, int y, int w, int h, int alpha = 0x80) {
        uint32_t need = uint32_t(n) * kSpriteSize;
        if (n <= 0 || at + need > end) return;
        std::memcpy(::kernel::HostPtr(g.str), s, std::min<size_t>(std::strlen(s) + 1, 63));
        ::kernel::G<char>(g.str + 63) = 0;
        CallGuest(ctx, kDigits, {at, uint32_t(n), uint32_t(x + dx), uint32_t(y), z, uint32_t(w), uint32_t(h), g.str});
        for (int i = 0; i < n; i++) ::kernel::G<uint8_t>(at + uint32_t(i) * kSpriteSize + 0x73) = uint8_t(alpha);
        at += need;
    }
    // a stat bar (bank A palette 0x18's 8 x 16 piece, 8 lines tall): the grey backing 0x88 wide, the fill
    void Bar(uint64_t tex, int x, int y, int width, int stat) {
        Sprite(tex, 0x1A8, 0xB0, 8, 0x10, x, y, x + 0x88, y + 8, 0x20, 0x20, 0x20, 0x40);
        if (width > 0)
            Sprite(tex, 0x1A8, 0xB0, 8, 0x10, x, y, x + width, y + 8, kBarRgb[stat][0], kBarRgb[stat][1],
                   kBarRgb[stat][2], 0x60);
    }
};

int PulseAlpha() {   // the Xbox page's cursor alpha from the pulse (0x20267..)
    int p = int(::kernel::R32(kPulse));
    return (p < 0x18 ? p : 0x30 - p) * 64 / 24 + 0x20;
}

// ---- the page ----
struct Page {
    bool open = false;    // drawn while the slide is out (XL mode)
    int p = 0;
    int cursor = 0;
    bool edit = false;
    Stats stats{};
} g_page;

int RowY(int row) { return row == 0 ? 118 : 130 + 24 * row; }

uint32_t Pad(int p) { return kPads + 4 + 0x144 * ::kernel::R32(0x3A5CEC + 4 * uint32_t(p)); }

// a button of player p (the game's ids: 1 up, 2 down, 4 left, 8 right on the repeat word; 0x110 confirm, 0x220 cancel)
bool Button(X86Context& ctx, int p, uint32_t id, bool repeat) {
    uint32_t pad = Pad(p);
    uint32_t saved = ctx.ecx;
    ctx.ecx = pad;
    uint32_t mask = CallGuest(ctx, kButton, {id});
    ctx.ecx = saved;
    return (::kernel::R16(pad + (repeat ? 0xFA : 0xF8)) & mask) != 0;
}

void Sound(X86Context& ctx, uint32_t n) { CallGuest(ctx, kSound, {n, 0x7F}); }

bool PadGone(X86Context& ctx) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    bool gone = CallGuest(ctx, kPadGone, {0}) != 0;
    if (!gone) {
        ctx.ecx = kPads;
        gone = CallGuest(ctx, kPadGone, {1}) != 0;
    }
    ctx.ecx = saved;
    return gone;
}

// the help line (0x76290's work, with any string)
void Help(X86Context& ctx, uint32_t str) {
    uint32_t w = CallGuest(ctx, kWidth, {str, 0x280, 0xE});
    CallGuest(ctx, kFontSetup, {0xE, 0x15, 0x280, 0x15, 0x268 - w, 0x198, 0xFFE0});
    ::kernel::W32(kHelpCount, CallGuest(ctx, kText, {kHelpPacket, 0, 0x40, 0, str}));
}
void HelpBrowse(X86Context& ctx) { Help(ctx, ::kernel::R32(kHelpText + 9 * 4)); }   // "M4Select M0Enter M1Return"
void HelpEdit(X86Context& ctx) { Help(ctx, g.help); }

bool Active(int p) { return ::kernel::G<uint8_t>(0x4117B8 + 0x78 * uint32_t(p) + 0x64) != 0; }

int MaxCount(const uint8_t* pl) { return xb::kMaxMembers[pl[0x66] & 3] - 1; }   // 0x255370[size] - 1

void Values(int p) { g_page.stats = StatsOf(xb::Player(p)); }

// XL 0x206650: the next unit (wrapping), passing the one the other player has; the old unit kept, the new one loaded
// with its full count
void ChangeUnit(int p, bool right) {
    uint8_t* pl = xb::Player(p);
    int other = p ^ 1;
    auto step = [&](int u) { return right ? (u == 3 ? 0 : u + 1) : (u == 0 ? 3 : u - 1); };
    int u = step(pl[0x70] & 3);
    if (Active(other) && xb::D().unit_of[other] == u) u = step(u);
    xb::Store(p);
    xb::D().unit_of[p] = uint8_t(u);
    xb::Load(p);
    xb::SetCount(p, pl[0x6A] - 1);
}

// the row's left / right (XL's jump table 0x2CE010)
void Change(X86Context& ctx, int p, int row, bool right) {
    uint8_t* pl = xb::Player(p);
    switch (row) {
    case 0:
        Sound(ctx, kChange);
        ChangeUnit(p, right);
        break;
    case 1: {   // 0x2065C0: 0..max, no wrap, a sound only when it changed
        int n = pl[0x6A] - 1, max = MaxCount(pl);
        if (right ? n < max : n > 0) {
            xb::SetCount(p, right ? n + 1 : n - 1);
            Sound(ctx, kChange);
        }
        break;
    }
    case 2: {   // 0x20619C: the BG weapon of the old type kept in the unit, the new type's taken
        Sound(ctx, kChange);
        int old = pl[0x69] % 5, t = right ? (old == 4 ? 0 : old + 1) : (old == 0 ? 4 : old - 1);
        uint8_t* u = xb::Unit(pl[0x70]);
        u[xb::kBgWeapon + old] = pl[0x74];
        pl[0x69] = uint8_t(t);
        pl[0x74] = u[xb::kBgWeapon + t];
        break;
    }
    case 3:   // 0x206244
        Sound(ctx, kChange);
        pl[0x6B] = uint8_t(((pl[0x6B] & 3) + (right ? 1 : 3)) % 4);
        break;
    case 4: {   // 0x206370: Life/Musou, Attack, Defense skipped once that level is 11
        Sound(ctx, kChange);
        int t = pl[0x73] % 5;
        for (int i = 0; i < 5; i++) {
            t = (t + (right ? 1 : 4)) % 5;
            if ((t == 1 && pl[0x63] >= 11) || (t == 2 && pl[0x64] >= 11) || (t == 3 && pl[0x65] >= 11)) continue;
            break;
        }
        pl[0x73] = uint8_t(t);
        break;
    }
    case 5: {   // 0x206440: the locked colours skipped
        Sound(ctx, kChange);
        int c = pl[0x71] % 9;
        for (int i = 0; i < 9; i++) {
            c = (c + (right ? 1 : 8)) % 9;
            if (c >= 5 && !xb::ColourUnlocked(c)) continue;
            break;
        }
        pl[0x71] = uint8_t(c);
        break;
    }
    default:
        break;
    }
    Values(p);
}

void MenuFrame(X86Context& ctx) {
    if (PadGone(ctx)) CallGuest(ctx, kPadScreen, {kMenuFrame});
    else CallGuest(ctx, kMenuFrame, {});
}

// ---- the BG equipment page (stage 2; XL 0x240C50 loop, 0x2416A0 init, 0x241850 slide, 0x2422D0 draw, the bars
// 0x1FD1F0 / 0x1FD6D0 with 0x201280; research: side-session-notes xl_bg_equip_research.md) ----
// Two tabs, toggled by Left / Right: the 15 BG weapon slots (a row per weapon type, a column per tier) and the 10 BG
// item slots (2 columns). A enters the tab's grid (weapons: only along the row the cursor starts on, the unit's type,
// as XL has no up / down there), A on a slot equips it (weapon: owned and of the unit's type; item: owned) after
// XL's 12-frame flight of its picture to the header, else the error sound; B leaves the grid, then the page. X on the
// items tab (outside the grid) takes the item off. Above the detail panel, XL's comparison bars: the unit's life,
// musou, attack and defense with the selection against without it.
// Pictures: XL's (LINKDAT2 2042 weapons, 2043 items; tools\xl\make_bg_equip.py): small ones for the grid and the
// headers from one atlas (bg_equip.tm2, converted at the page's entry at the combo HUD's place and palette id, which
// a battle makes again), the detail panel's 1:1 one converted as the selection changes (bg_equip_pics.bin) at the
// labels' place and id (the labels are made again on the way back to the Bodyguards page).
constexpr uint32_t kAtlasPlace = 16000, kAtlasId = 0x290;   // xl_combo.cpp's first place and id (battles only)
constexpr int kWeaponPic[2] = {64, 42}, kItemPic[2] = {42, 38};   // make_bg_equip.py's atlas cells
// with 日本語, a Japanese name's width at the 16-pixel glyphs it is drawn in (a cell a character); -1 otherwise (the
// wrap test 0x7EBE0 measures it in the last box's cell, 24: five kanji "wrapped", drawn small: the user 30 Nov)
int JpWidth(const char* s) {
    if (dw3::ServedPack() < 3) return -1;
    int n = 0;
    bool sjis = false;
    for (const uint8_t* c = reinterpret_cast<const uint8_t*>(s); *c; c++, n++)
        if ((*c >= 0x81 && *c <= 0x9F) || (*c >= 0xE0 && *c <= 0xFC)) {
            sjis = true;
            if (!c[1]) break;
            c++;
        }
    return sjis ? n * 0x10 : -1;
}
// with 日本語 a saved bodyguard name that is still XL's default shown as the Japanese XL disc's default (formats.bin:
// Royal Guard -> 近衛隊, Ma Yun Yuan -> 馬雲緑 ...; the save keeps it, names typed by the player stay as typed)
void ShownName(char (&n)[18]) {
    if (dw3::ServedPack() < 3) return;
    const char* t = dw3::GermanFormat(n);
    if (t != n) std::strncpy(n, t, 17), n[17] = 0;
}
const char* kEffects[10] = {"HP Max", "Musou Max", "Attack", "Defense", "Bow Attack", "Bow Defense", "Speed",
                                  "Reach", "Musou Increases", "Bodyguard will heal self only once"};   // 0x253050
[[maybe_unused]] const bool kEffectsDe = dw3::GermanList(0x253050, kEffects, 10);
// a comparison bar's base colour (half the full one, XL 0x1FD6D0)
constexpr uint8_t kBarHalf[4][3] = {{0x11, 0x2F, 0x2F}, {0x2F, 0x19, 0x25}, {0x2F, 0x20, 0x19}, {0x11, 0x2F, 0x1B}};

struct Equip {
    bool open = false;          // drawn instead of the Bodyguards page
    bool tried = false, ok = false;
    uint32_t atlas = 0, pics = 0, next = 0;   // guest copies: bg_equip.tm2, bg_equip_pics.bin, the converter's word
    std::vector<uint32_t> pic_at;             // bg_equip_pics.bin's files (guest addresses)
    uint32_t atlas_tex[2] = {}, detail_tex[2] = {}, detail_place = 0;
    bool atlas_ok = false;
    int detail = -1;            // the detail picture converted (0-15 weapons, 16-27 items), -1 none
    int p = 0, tab = 0, mode = 0, wc = 0, ic = 0;   // tab 0 weapons / 1 items; mode 0 the tabs, 1 a grid
    int shown_w = 0, shown_i = 0;                   // the header pictures (XL W+0x23A0 / +0x239C)
    int fly = 0;                // the equip flight, 12..1
    bool bars = false;          // the comparison bars shown
    int blink = 0;              // their pulse, 0..31
    uint8_t row0[0x90] = {}, row1[0x90] = {};   // with / without the selection (player struct copies)
} g_eq;

bool EquipFiles() {
    if (g_eq.tried) return g_eq.ok;
    g_eq.tried = true;
    auto load = [](const char* name, std::vector<char>& d) {
        std::ifstream f(app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
        d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    std::vector<char> atlas, pics;
    load("bg_equip.tm2", atlas);
    load("bg_equip_pics.bin", pics);
    if (atlas.size() < 64 || std::memcmp(atlas.data(), "TIM2", 4) != 0 || pics.size() < 4) {
        LOGW("bodyguards: bg_equip.tm2 / bg_equip_pics.bin missing, the BG equipment page without its pictures");
        return false;
    }
    uint32_t n = 0;
    std::memcpy(&n, pics.data(), 4);
    if (n != 28 || pics.size() < 4 + 8 * n) return false;
    g_eq.atlas = mem::AllocSystem(uint32_t(atlas.size() + 15) & ~15u, 64);
    g_eq.pics = mem::AllocSystem(uint32_t(pics.size() + 15) & ~15u, 64);
    g_eq.next = mem::AllocSystem(16, 16);
    if (!g_eq.atlas || !g_eq.pics || !g_eq.next) return false;
    std::memcpy(::kernel::HostPtr(g_eq.atlas), atlas.data(), atlas.size());
    std::memcpy(::kernel::HostPtr(g_eq.pics), pics.data(), pics.size());
    for (uint32_t i = 0; i < n; i++) {
        uint32_t off = 0;
        std::memcpy(&off, pics.data() + 4 + 8 * i, 4);
        g_eq.pic_at.push_back(g_eq.pics + off);
    }
    g_eq.ok = true;
    return true;
}

// the atlas at the page's entry; the detail picture's place follows it
void EquipTextures(X86Context& ctx) {
    g_eq.atlas_ok = false;
    g_eq.detail = -1;
    if (!EquipFiles()) return;
    ::kernel::W32(g_eq.next, 0);
    uint64_t t = CallGuest64(ctx, kConvert, {g_eq.atlas, kAtlasPlace, g_eq.next, kAtlasId, 1});
    g_eq.atlas_tex[0] = uint32_t(t), g_eq.atlas_tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
    uint32_t n = ::kernel::R32(g_eq.next);
    g_eq.detail_place = n > kAtlasPlace ? n : kAtlasPlace + 0x100;
    g_eq.atlas_ok = true;
    XlTitleStale();   // the detail picture takes the title's place and id
    LOGI("bodyguards: BG equipment pictures at %u, detail at %u", kAtlasPlace, g_eq.detail_place);
}

// the detail picture (XL draws it 1:1): converted when another one is wanted
bool DetailTexture(X86Context& ctx, int pic) {
    if (!g_eq.atlas_ok || pic < 0 || pic >= int(g_eq.pic_at.size())) return false;
    if (g_eq.detail != pic) {
        ::kernel::W32(g_eq.next, 0);
        uint64_t t = CallGuest64(ctx, kConvert, {g_eq.pic_at[pic], g_eq.detail_place, g_eq.next, kLabelsId, 1});
        g_eq.detail_tex[0] = uint32_t(t), g_eq.detail_tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
        g_eq.detail = pic;
    }
    return true;
}

// XL 0x1FD1F0(p, a1, a2, a3, t0, ..., 2): row 0 the unit with weapon (a1 ? equipped : a2) and item (a3 ? equipped :
// t0), row 1 with weapon (a1 ? equipped : none) and item (a3 ? equipped : none)
void Compare(int p, bool eq_w, int w, bool eq_i, int it) {
    const uint8_t* pl = xb::Player(p);
    std::memcpy(g_eq.row0, pl, 0x90), std::memcpy(g_eq.row1, pl, 0x90);
    if (!eq_w) g_eq.row0[0x74] = uint8_t(w), g_eq.row1[0x74] = 0xF;
    if (!eq_i) g_eq.row0[0x75] = uint8_t(it), g_eq.row1[0x75] = xb::kItemEmpty;
    g_eq.bars = true;
}

void EquipHelp(X86Context& ctx) {
    static uint32_t own[2] = {};
    static const char* const kOwn[2] = {"\x1bM5Select \x1bM0Equip \x1bM1Return",    // XL 0x36 (weapons)
                                        "\x1bM6Select \x1bM0Equip \x1bM1Return"};   // XL 0x37 (items)
    if (g_eq.mode == 0) {   // XL 0x34 / 0x35 = the Xbox's 38 / 11
        Help(ctx, ::kernel::R32(kHelpText + (g_eq.tab ? 11 : 38) * 4));
        return;
    }
    int i = g_eq.tab;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) own[0] = own[1] = 0;   // (a pack switched: its line again)
    if (!own[i]) {
        // (a pack's line: the German / French disc's, with 日本語 the Japanese one's, formats.bin)
        const char* t = dw3::GermanFormat(kOwn[i]);
        own[i] = mem::AllocSystem(64, 16);
        const size_t n = std::min<size_t>(std::strlen(t), 63);
        std::memcpy(::kernel::HostPtr(own[i]), t, n);
        ::kernel::G<char>(own[i] + uint32_t(n)) = 0;
    }
    Help(ctx, own[i]);
}

// XL 0x2416A0: the cursors and header pictures on what the unit has equipped
void EquipInit(int p) {
    const uint8_t* pl = xb::Player(p);
    g_eq.shown_i = pl[0x75];
    g_eq.ic = pl[0x75] < 10 ? pl[0x75] : 0;
    g_eq.shown_w = g_eq.wc = pl[0x74];
    if (g_eq.wc >= xb::kWeapons) g_eq.wc = (pl[0x69] % 5) * 3;   // (XL keeps +0x74, always a weapon of the type)
    g_eq.mode = 0;
}

// the X button (the Xbox Item page's Remove, 0x26B5A: 0x1EAA0(p, 0x400) on the pads)
bool RemovePressed(X86Context& ctx, int p) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    bool r = CallGuest(ctx, 0x1EAA0, {uint32_t(p), 0x400}) != 0;
    ctx.ecx = saved;
    return r;
}

void Fly(X86Context& ctx) {   // XL: 12 frames of the picture flying to its header, no input
    for (g_eq.fly = 12; g_eq.fly > 0; g_eq.fly--) MenuFrame(ctx);
}

// the slot of the grids (the weapons' at x, y, the items' 212 right of it) under the pointer: 0-14 the weapons, 15-24
// the items, -1 none (src/game/menu_mouse.cpp)
int GridSlot(float px, float py, float x, float y) {
    px -= x, py -= y;
    if (px < 0 || py < 0 || py >= 225) return -1;
    const int r = int(py / 45);
    if (px < 180) return r * 3 + int(px / 60);
    if (px >= 212 && px < 312) return 15 + r * 2 + int((px - 212) / 50);
    return -1;
}

// XL 0x240C50: returns 9 when left, 1 / 2 on the menu frame's leave flags
uint32_t RunEquip(X86Context& ctx, int p) {
    uint8_t* pl = xb::Player(p);
    g_eq.p = p;
    g_eq.tab = 0;
    g_eq.bars = false;
    g_eq.fly = 0;
    EquipInit(p);
    EquipTextures(ctx);
    g_eq.open = true;
    g_equip_layout = true;
    EquipHelp(ctx);
    CallGuest(ctx, kHelpShow, {});
    ::kernel::W32(kSlideState, 1);
    do MenuFrame(ctx);
    while (::kernel::R32(kSlideState));
    uint32_t result = 9;
    dw3::MenuHover hover;
    for (;;) {
        if (PadGone(ctx)) {
            CallGuest(ctx, kPadScreen, {kMenuFrame});
            continue;
        }
        if (::kernel::R32(kAbortA) || ::kernel::R32(kAbortB)) {   // XL: returned as they are, no clean-up
            g_eq.open = false;
            g_equip_layout = false;
            return ::kernel::R32(kAbortA) ? 1 : 2;
        }
        // the mouse: WEAPON or ITEM (the header or its grid), then a slot of the one opened (a weapon in the
        // cursor's row, as left / right)
        float mx, my;
        if (::kernel::R32(0x3A5CEC + 4 * uint32_t(p)) == 0 && hover.Moved(dw3::kMenuBgEquip, mx, my)) {
            const int at = GridSlot(mx, my, 88, 180);
            if (g_eq.mode == 0) {
                const bool header = my >= 100 && my < 176;
                const int tab = header && mx >= 134 && mx < 246 ? 0 : header && mx >= 306 && mx < 418 ? 1
                                : at < 0 ? -1 : at < 15 ? 0 : 1;
                if (tab >= 0 && tab != g_eq.tab) {
                    g_eq.tab = tab;
                    Sound(ctx, kMove);
                    EquipHelp(ctx);
                }
            } else if (at >= 0 && at < 15 && g_eq.tab == 0 && at / 3 == g_eq.wc / 3 && at != g_eq.wc) {
                g_eq.wc = at;
                Sound(ctx, kMove);
            } else if (at >= 15 && g_eq.tab == 1 && at - 15 != g_eq.ic) {
                g_eq.ic = at - 15;
                Sound(ctx, kMove);
            }
        }
        if (g_eq.mode == 0) {
            if (Button(ctx, p, 0x220, false)) {
                Sound(ctx, kBack);
                break;
            } else if (Button(ctx, p, 4, false) || Button(ctx, p, 8, false)) {
                Sound(ctx, kMove);
                g_eq.tab ^= 1;
                EquipHelp(ctx);
            } else if (Button(ctx, p, 0x110, false)) {
                Sound(ctx, kDecide);
                g_eq.mode = 1;
                EquipHelp(ctx);
            } else if (g_eq.tab == 1 && RemovePressed(ctx, p)) {
                Sound(ctx, kChange);
                if (pl[0x75] < 10) {   // 0x15A500(p, 10)
                    pl[0x75] = xb::kItemEmpty;
                    g_eq.shown_i = xb::kItemEmpty;
                    g_eq.ic = 0;
                }
            }
            if (g_eq.tab == 0) Compare(p, false, g_eq.shown_w, true, 0);
            else if (g_eq.shown_i < 10) Compare(p, true, 0, false, g_eq.shown_i);
            else g_eq.bars = false;
        } else {
            int& c = g_eq.tab == 0 ? g_eq.wc : g_eq.ic;
            if (Button(ctx, p, 0x220, false)) {
                Sound(ctx, kBack);
                EquipInit(p);
                EquipHelp(ctx);
            } else if (Button(ctx, p, 0x110, false)) {
                if (g_eq.tab == 0) {
                    int id = xb::D().weapons[c][0x0B];
                    if (id < xb::kWeapons && id / 3 == pl[0x69] % 5) {
                        Sound(ctx, kChange);
                        Fly(ctx);
                        pl[0x74] = uint8_t(id);   // 0x15A520
                        g_eq.shown_w = id;
                    } else {
                        Sound(ctx, kError);
                    }
                } else {
                    int kind = xb::D().items[c][0];
                    if (kind < 10) {
                        Sound(ctx, kChange);
                        Fly(ctx);
                        pl[0x75] = uint8_t(kind);   // 0x15A500
                        g_eq.shown_i = kind;
                    } else {
                        Sound(ctx, kError);
                    }
                }
            } else if (g_eq.tab == 0) {   // along the row only
                if (Button(ctx, p, 8, true)) Sound(ctx, kMove), c = c % 3 == 2 ? c - 2 : c + 1;
                else if (Button(ctx, p, 4, true)) Sound(ctx, kMove), c = c % 3 == 0 ? c + 2 : c - 1;
            } else {
                if (Button(ctx, p, 1, true)) Sound(ctx, kMove), c = c - 2 < 0 ? c + 8 : c - 2;
                else if (Button(ctx, p, 2, true)) Sound(ctx, kMove), c = c + 2 >= 10 ? c - 8 : c + 2;
                else if (Button(ctx, p, 8, true)) Sound(ctx, kMove), c = c & 1 ? c - 1 : c + 1;
                else if (Button(ctx, p, 4, true)) Sound(ctx, kMove), c = c & 1 ? c - 1 : c + 1;
            }
            if (g_eq.tab == 0) {
                int id = xb::D().weapons[g_eq.wc][0x0B];
                if (id < xb::kWeapons) Compare(p, false, id, true, 0);
                else g_eq.bars = false;
            } else {
                int kind = xb::D().items[g_eq.ic][0];
                if (kind < 10) Compare(p, true, 0, false, kind);
                else g_eq.bars = false;
            }
        }
        if (g_eq.bars) g_eq.blink = (g_eq.blink + 1) % 32;
        MenuFrame(ctx);
    }
    g_eq.tab = 0;
    CallGuest(ctx, kHelpHide, {});
    g_eq.bars = false;
    ::kernel::W32(kSlideState, 2);
    do MenuFrame(ctx);
    while (::kernel::R32(kSlideState));
    g_eq.open = false;
    g_equip_layout = false;
    LOGI("bodyguards: BG equipment closed (player %d, BG weapon %u, BG item %u)", p, pl[0x74], pl[0x75]);
    return result;
}

// XL 0x2422D0 (and the bars, 0x1FD6D0): the headers slide in from the right, the grid from the left (12 frames)
void DrawEquip(X86Context& ctx) {
    int t = int(::kernel::R32(kSlideT));
    if (!t) return;
    Pk k(ctx);
    int xh = 640 - 502 * t / 12, xg = 388 * t / 12 - 300;   // at rest 138 / 88
    bool still = ::kernel::R32(kSlideState) == 0;
    const uint8_t* pl = xb::Player(g_eq.p);
    uint64_t atlas = uint64_t(g_eq.atlas_tex[1]) << 32 | g_eq.atlas_tex[0];
    auto wpic = [&](int i, int x0, int y0, int w, int h, uint8_t c) {   // atlas weapon picture i (15 "?")
        if (g_eq.atlas_ok)
            k.Sprite(atlas, (i % 4) * kWeaponPic[0], (i / 4) * kWeaponPic[1], kWeaponPic[0], kWeaponPic[1], x0, y0,
                     x0 + w, y0 + h, c, c, c, 0x80);
    };
    auto ipic = [&](int i, int x0, int y0, int w, int h, uint8_t c) {   // atlas item picture i (10 "?", 11 empty)
        if (g_eq.atlas_ok)
            k.Sprite(atlas, (i % 6) * kItemPic[0], 168 + (i / 6) * kItemPic[1], kItemPic[0], kItemPic[1], x0, y0,
                     x0 + w, y0 + h, c, c, c, 0x80);
    };
    char s[16];

    // the comparison bars (XL 0x1FD6D0 mode 2: window, labels, backing, the base without the selection, the
    // selection's part pulsing)
    if (g_eq.bars) {
        Stats with = StatsOf(g_eq.row0), without = StatsOf(g_eq.row1);
        uint64_t a18 = k.BankA(0x18), a22 = k.BankA(0x22);
        k.Window(410, 52, 208, 80);
        k.Sprite(a22, 0x140, 0xC0, 56, 64, 418, 60, 474, 124);
        int b = g_eq.blink, q = b < 16 ? b : 32 - b;
        const uint8_t pulse[4][3] = {
            {uint8_t(17 + 18 * q / 16), uint8_t(47 + 3 * q), uint8_t(47 + 3 * q)},
            {uint8_t(47 + 3 * q), uint8_t(25 + 25 * q / 16), uint8_t(37 + 38 * q / 16)},
            {uint8_t(47 + 3 * q), uint8_t(32 + 33 * q / 16), uint8_t(25 + 25 * q / 16)},
            {uint8_t(17 + 18 * q / 16), uint8_t(47 + 3 * q), uint8_t(27 + 28 * q / 16)}};
        for (int i = 0; i < 4; i++) {
            int y = 64 + 16 * i, w1 = without.width[i], w0 = with.width[i];
            k.Sprite(a18, 0x1A8, 0xB0, 8, 0x10, 474, y, 610, y + 8, 0x20, 0x20, 0x20, 0x40);
            if (w1 > 0)
                k.Sprite(a18, 0x1A8, 0xB0, 8, 0x10, 474, y, 474 + w1, y + 8, kBarHalf[i][0], kBarHalf[i][1],
                         kBarHalf[i][2], 0x60);
            if (w0 > w1)
                k.Sprite(a18, 0x1A8, 0xB0, 8, 0x10, 474 + w1, y, 474 + w0, y + 8, pulse[i][0], pulse[i][1],
                         pulse[i][2], 0x60);
        }
    }

    // the two header pictures (the tab's bright) and the tab labels
    wpic(g_eq.shown_w < xb::kWeapons ? g_eq.shown_w : 15, xh, 116, 80, 60, g_eq.tab == 0 ? 0x80 : 0x40);
    ipic(g_eq.shown_i < 10 ? g_eq.shown_i : 11, xh + 182, 116, 60, 60, g_eq.tab == 1 ? 0x80 : 0x40);
    uint64_t b8 = k.BankB(8);
    k.Sprite(b8, 0x80, 0x168, 112, 16, xh - 4, 100, xh + 108, 116);    // WEAPON
    k.Sprite(b8, 0x80, 0x178, 112, 16, xh + 168, 100, xh + 280, 116);  // ITEM
    // the grids: weapons (rows = types, columns = tiers), items (2 columns); the selected slot bright in a grid
    for (int c = 0; c < xb::kWeapons; c++) {
        int id = xb::D().weapons[c][0x0B];
        bool lit = g_eq.tab == 0 && g_eq.mode == 1 && c == g_eq.wc;
        wpic(id < xb::kWeapons ? id : 15, xg + 60 * (c % 3), 180 + 45 * (c / 3), 60, 45, lit ? 0x80 : 0x40);
    }
    for (int c = 0; c < xb::kItems; c++) {
        int kind = xb::D().items[c][0];
        bool lit = g_eq.tab == 1 && g_eq.mode == 1 && c == g_eq.ic;
        ipic(kind < 10 ? kind : 10, xg + 212 + 50 * (c % 2), 180 + 45 * (c / 2), 50, 45, lit ? 0x80 : 0x40);
    }
    // the cursor (XL's pulse: 0..47 -> alpha 32..96)
    int pu = int(::kernel::R32(kPulse)) % 48, alpha = pu < 32 ? 2 * pu + 32 : 2 * (64 - pu) + 32;
    if (g_eq.mode == 0) {
        if (g_eq.tab == 0) k.Cursor(xh, 116, 80, 60, alpha);
        else k.Cursor(xh + 182, 116, 60, 60, alpha);
    } else if (g_eq.tab == 0) {
        k.Cursor(xg + 60 * (g_eq.wc % 3), 180 + 45 * (g_eq.wc / 3), 60, 45, alpha);
    } else {
        k.Cursor(xg + 212 + 50 * (g_eq.ic % 2), 180 + 45 * (g_eq.ic / 2), 50, 45, alpha);
    }
    // the flight: from the slot to the header, n = 12..1
    if (g_eq.fly > 0) {
        int n = g_eq.fly;
        if (g_eq.tab == 0) {
            int sx = 88 + 60 * (g_eq.wc % 3), sy = 180 + 45 * (g_eq.wc / 3);
            int x0 = 138 + (sx - 138) * n / 12, y0 = 116 + (sy - 116) * n / 12;
            int w = 80 + (-20 * n) / 12, h = 60 + (-15 * n) / 12;
            int id = xb::D().weapons[g_eq.wc][0x0B];
            wpic(id < xb::kWeapons ? id : 15, x0, y0, w, h, 0x80);
        } else {
            int sx = 300 + 50 * (g_eq.ic % 2), sy = 180 + 45 * (g_eq.ic / 2);
            int x0 = 320 + (sx - 320) * n / 12, y0 = 116 + (sy - 116) * n / 12;
            int w = 60 + (-10 * n) / 12, h = 60 + (-15 * n) / 12;
            int kind = xb::D().items[g_eq.ic][0];
            ipic(kind < 10 ? kind : 10, x0, y0, w, h, 0x80);
        }
    }
    // the detail panel, with the slide still
    auto lineFor = [&](const char* str, int wrap) {   // XL 0x154520: a name that wraps goes in two short lines
        std::memcpy(::kernel::HostPtr(g.str), str, std::min<size_t>(std::strlen(str) + 1, 63));
        ::kernel::G<char>(g.str + 63) = 0;
        if (int w = JpWidth(str); w >= 0) return w > wrap ? 0xC : 0x18;
        return CallGuest(ctx, kWraps, {g.str, uint32_t(wrap), 0x10}) != 0 ? 0xC : 0x18;
    };
    if (still && g_eq.tab == 0) {
        const uint8_t* r = xb::D().weapons[g_eq.wc];
        int id = r[0x0B];
        if (id < xb::kWeapons) {
            k.Window(412, 128, 208, 280);
            if (DetailTexture(ctx, id))
                k.Sprite(uint64_t(g_eq.detail_tex[1]) << 32 | g_eq.detail_tex[0], 0, 0, 192, 128, 420, 136, 612, 264);
            k.Text(kBgWeapons[id], 428, 280, 0x10, lineFor(kBgWeapons[id], 0xC0), 0xC0, 0x80, 4, 0x18);
            k.Sprite(k.BankB(9), 0x80, 0x198, 88, 16, 468, 308, 556, 324);   // ATTACK
            std::snprintf(s, sizeof s, "+%2d", kBgWeaponAttack[id]);
            k.Digits(s, 3, 564, 304, 0x10, 0x18);
            uint64_t gem = k.BankA(0x32);   // XL palette 0x30
            for (int i = 0; i < 3; i++) {
                int kind = r[2 * i];
                if (kind == xb::kNoItem || kind >= 10) continue;
                k.Sprite(gem, 0x310, 0x50, 16, 16, 424, 332 + 24 * i, 440, 348 + 24 * i);
                k.Text(kEffects[kind], 444, 328 + 24 * i, 0x10, lineFor(kEffects[kind], 0x78), 0x78, 0x80, -1, 0x18);
                std::snprintf(s, sizeof s, "+%2d", std::min<int>(r[2 * i + 1], 99));
                k.Digits(s, 3, 564, 328 + 24 * i, 0x10, 0x18);
            }
        }
    } else if (still) {
        int kind = g_eq.mode == 0 ? g_eq.shown_i : xb::D().items[g_eq.ic][0];
        if (kind < 10) {
            k.Window(412, 152, 208, 256);
            if (DetailTexture(ctx, 16 + kind))
                k.Sprite(uint64_t(g_eq.detail_tex[1]) << 32 | g_eq.detail_tex[0], 0, 0, 160, 144, 436, 160, 596, 304);
            k.Text(kBgItems[kind], 428, 320, 0x10, lineFor(kBgItems[kind], 0xC0), 0xC0, 0x80, kind == 9 ? 1 : 3, 0x18);
            if (kind < 9) {
                k.Text(kEffects[kind], 420, 352, 0x10, lineFor(kEffects[kind], 0x78), 0x78, 0x80, -1, 0x18);
                int level = g_eq.mode == 0 ? xb::D().items[kind][1] : xb::D().items[g_eq.ic][1];
                std::snprintf(s, sizeof s, "+%2d", std::min(level, 99));
                k.Digits(s, 3, 564, 352, 0x10, 0x18);
            } else {
                k.Text(kEffects[9], 420, 352, 0xE, 0x15, 0xC0, 0x80, -1, 0x3F);
            }
        }
    }
    k.Send();
}

// ---- the Database's BODYGUARD EQUIPMENT (XL dbase 0x5AA7F0: the BG equipment panel in its mode 2, 0x2416A0(2)) ----
// View only. XL's mode 2 (ELF 0x2416A0 / 0x2422D0 / 0x241850 read for it): no unit, so no header pictures, no WEAPON /
// ITEM labels, no comparison bars (0x5AA7F0 never calls 0x1FD1F0), no equipping, no Remove and no flight; W+0x23AC 0
// (no unit) and W+0x2398 1 (always in a grid), both cursors on slot 0, the weapons' grid first. The cursor visits every
// slot, owned or "?": Up / Down move in the grid (wrapping), Left / Right along the row and, past its edge, into the
// other grid's row (wrapping round both), B (XL's Triangle) leaves. The grids at x 64, y 112, sliding in from the right
// (x = 640 - 48 t, t 0..12); the detail panels' tops at 0x60 (the equipment page's 0x80 / 0x98). The Database's frame
// draws its background (0x1BBE0, XL 0x5A8F40: sprite 0 only), the panel and the help line (Xbox help 29 = XL's 0x21,
// "Select / Return").
constexpr uint32_t kDbAbort = 0x5A0CAC, kDbBackground = 0x1BBE0, kDbHelpSet = 0x76290, kDbHelpStep = 0x762F0,
                   kDbHelpDraw = 0x76370, kDbSoundStep = 0x1A6C0, kDbPresent = 0xD7A00, kDbPads = 0x3A57C8,
                   kDbPress = 0x43A50, kDbRepeat = 0x439A0, kDbHelp = 29;

struct DbPage {
    int t = 0, slide = 0;   // XL W+0x2384 / +0x2380: 0..12; 1 in, 2 out, 0 still
    int pulse = 0;          // XL W+0x2388: the cursor's pulse, 0..47, stepped while the panel is in view
    bool left = false;      // the Database is being left at once (the game's reset flag)
} g_db;

bool DbPad(X86Context& ctx, uint32_t fn, uint32_t id) {   // the Database's pad tests (0x43A50 pressed, 0x439A0 repeat)
    uint32_t saved = ctx.ecx;
    ctx.ecx = kDbPads;
    bool r = CallGuest(ctx, fn, {id, 0}) != 0;
    ctx.ecx = saved;
    return r;
}

// XL 0x2422D0 in mode 2
void DrawEquipDb(X86Context& ctx) {
    int t = g_db.t;
    if (!t) return;
    Pk k(ctx);
    int xg = 640 - 48 * t, yg = 112;
    uint64_t atlas = uint64_t(g_eq.atlas_tex[1]) << 32 | g_eq.atlas_tex[0];
    auto wpic = [&](int i, int x0, int y0, int w, int h, uint8_t c) {   // atlas weapon picture i (15 "?")
        if (g_eq.atlas_ok)
            k.Sprite(atlas, (i % 4) * kWeaponPic[0], (i / 4) * kWeaponPic[1], kWeaponPic[0], kWeaponPic[1], x0, y0,
                     x0 + w, y0 + h, c, c, c, 0x80);
    };
    auto ipic = [&](int i, int x0, int y0, int w, int h, uint8_t c) {   // atlas item picture i (10 "?")
        if (g_eq.atlas_ok)
            k.Sprite(atlas, (i % 6) * kItemPic[0], 168 + (i / 6) * kItemPic[1], kItemPic[0], kItemPic[1], x0, y0,
                     x0 + w, y0 + h, c, c, c, 0x80);
    };
    char s[16];
    // the grids, the cursor's slot bright
    for (int c = 0; c < xb::kWeapons; c++) {
        int id = xb::D().weapons[c][0x0B];
        bool lit = g_eq.tab == 0 && c == g_eq.wc;
        wpic(id < xb::kWeapons ? id : 15, xg + 60 * (c % 3), yg + 45 * (c / 3), 60, 45, lit ? 0x80 : 0x40);
    }
    for (int c = 0; c < xb::kItems; c++) {
        int kind = xb::D().items[c][0];
        bool lit = g_eq.tab == 1 && c == g_eq.ic;
        ipic(kind < 10 ? kind : 10, xg + 212 + 50 * (c % 2), yg + 45 * (c / 2), 50, 45, lit ? 0x80 : 0x40);
    }
    int pu = g_db.pulse, alpha = pu < 32 ? 2 * pu + 32 : 2 * (64 - pu) + 32;
    if (g_eq.tab == 0) k.Cursor(xg + 60 * (g_eq.wc % 3), yg + 45 * (g_eq.wc / 3), 60, 45, alpha);
    else k.Cursor(xg + 212 + 50 * (g_eq.ic % 2), yg + 45 * (g_eq.ic / 2), 50, 45, alpha);
    // the detail panel, with the slide still: the equipment page's, its top at 0x60
    auto lineFor = [&](const char* str, int wrap) {
        std::memcpy(::kernel::HostPtr(g.str), str, std::min<size_t>(std::strlen(str) + 1, 63));
        ::kernel::G<char>(g.str + 63) = 0;
        if (int w = JpWidth(str); w >= 0) return w > wrap ? 0xC : 0x18;
        return CallGuest(ctx, kWraps, {g.str, uint32_t(wrap), 0x10}) != 0 ? 0xC : 0x18;
    };
    if (g_db.slide == 0 && g_eq.tab == 0) {
        const uint8_t* r = xb::D().weapons[g_eq.wc];
        int id = r[0x0B], y = 0x60 - 0x80;   // against the equipment page's
        if (id < xb::kWeapons) {
            k.Window(412, 128 + y, 208, 280);
            if (DetailTexture(ctx, id))
                k.Sprite(uint64_t(g_eq.detail_tex[1]) << 32 | g_eq.detail_tex[0], 0, 0, 192, 128, 420, 136 + y, 612,
                         264 + y);
            k.Text(kBgWeapons[id], 428, 280 + y, 0x10, lineFor(kBgWeapons[id], 0xC0), 0xC0, 0x80, 4, 0x18);
            k.Sprite(k.BankB(9), 0x80, 0x198, 88, 16, 468, 308 + y, 556, 324 + y);   // ATTACK
            std::snprintf(s, sizeof s, "+%2d", kBgWeaponAttack[id]);
            k.Digits(s, 3, 564, 304 + y, 0x10, 0x18);
            uint64_t gem = k.BankA(0x32);
            for (int i = 0; i < 3; i++) {
                int kind = r[2 * i];
                if (kind == xb::kNoItem || kind >= 10) continue;
                k.Sprite(gem, 0x310, 0x50, 16, 16, 424, 332 + 24 * i + y, 440, 348 + 24 * i + y);
                k.Text(kEffects[kind], 444, 328 + 24 * i + y, 0x10, lineFor(kEffects[kind], 0x78), 0x78, 0x80, -1,
                       0x18);
                std::snprintf(s, sizeof s, "+%2d", std::min<int>(r[2 * i + 1], 99));
                k.Digits(s, 3, 564, 328 + 24 * i + y, 0x10, 0x18);
            }
        }
    } else if (g_db.slide == 0) {
        int kind = xb::D().items[g_eq.ic][0], y = 0x60 - 0x98;
        if (kind < 10) {
            k.Window(412, 152 + y, 208, 256);
            if (DetailTexture(ctx, 16 + kind))
                k.Sprite(uint64_t(g_eq.detail_tex[1]) << 32 | g_eq.detail_tex[0], 0, 0, 160, 144, 436, 160 + y, 596,
                         304 + y);
            k.Text(kBgItems[kind], 428, 320 + y, 0x10, lineFor(kBgItems[kind], 0xC0), 0xC0, 0x80, kind == 9 ? 1 : 3,
                   0x18);
            if (kind < 9) {
                k.Text(kEffects[kind], 420, 352 + y, 0x10, lineFor(kEffects[kind], 0x78), 0x78, 0x80, -1, 0x18);
                std::snprintf(s, sizeof s, "+%2d", std::min<int>(xb::D().items[g_eq.ic][1], 99));
                k.Digits(s, 3, 564, 352 + y, 0x10, 0x18);
            } else {
                k.Text(kEffects[9], 420, 352 + y, 0xE, 0x15, 0xC0, 0x80, -1, 0x3F);
            }
        }
    }
    k.Send();
}

// the Database's frame with the page (as its Item page's 0x1DDA0: help step, background, page, help line, 0x1A6C0(0),
// present), the panel's slide and pulse stepped first (XL 0x241850)
void DbFrame(X86Context& ctx) {
    if (g_db.t) g_db.pulse = (g_db.pulse + 1) % 48;
    if (g_db.slide == 1 && ++g_db.t >= 12) g_db.t = 12, g_db.slide = 0;
    if (g_db.slide == 2 && --g_db.t <= 0) g_db.t = 0, g_db.slide = 0;
    CallGuest(ctx, kDbHelpStep, {});
    CallGuest(ctx, kDbBackground, {});
    DrawEquipDb(ctx);
    CallGuest(ctx, kDbHelpDraw, {});
    CallGuest(ctx, kDbSoundStep, {0});
    CallGuest(ctx, kDbPresent, {});
    if (::kernel::R32(kDbAbort)) g_db.left = true;
}

// XL dbase 0x5AA7F0: true when the Database is being left at once (a reset), as the Xbox's pages return it
bool RunEquipDb(X86Context& ctx) {
    g_eq.p = 0, g_eq.tab = 0, g_eq.mode = 1, g_eq.wc = 0, g_eq.ic = 0, g_eq.bars = false, g_eq.fly = 0;
    EquipTextures(ctx);
    g_db = DbPage{};
    CallGuest(ctx, kDbHelpSet, {kDbHelp});
    CallGuest(ctx, kHelpShow, {});
    g_db.slide = 1;
    do {
        DbFrame(ctx);
        if (g_db.left) return true;
    } while (g_db.slide);
    int& w = g_eq.wc;
    int& i = g_eq.ic;
    dw3::MenuHover hover;
    for (;;) {
        float mx, my;
        if (hover.Moved(dw3::kMenuCentred, mx, my)) {
            const int at = GridSlot(mx, my, 64, 112);
            if (at >= 0 && at != (g_eq.tab == 0 ? w : 15 + i)) {
                g_eq.tab = at < 15 ? 0 : 1;
                (at < 15 ? w : i) = at < 15 ? at : at - 15;
                Sound(ctx, kMove);
            }
        }
        bool weapons = g_eq.tab == 0;
        if (DbPad(ctx, kDbPress, 0x220)) {
            Sound(ctx, kBack);
            break;
        } else if (DbPad(ctx, kDbRepeat, 1)) {
            Sound(ctx, kMove);
            if (weapons) w = (w + 12) % 15;
            else i = (i + 8) % 10;
        } else if (DbPad(ctx, kDbRepeat, 2)) {
            Sound(ctx, kMove);
            if (weapons) w = (w + 3) % 15;
            else i = (i + 2) % 10;
        } else if (DbPad(ctx, kDbRepeat, 8)) {   // right: along the row, past it into the other grid's row
            Sound(ctx, kMove);
            if (weapons) {
                if (++w % 3 == 0) g_eq.tab = 1, i = (w / 3 - 1) * 2;
            } else if (++i % 2 == 0) {
                g_eq.tab = 0, w = (i / 2 - 1) * 3;
            }
        } else if (DbPad(ctx, kDbRepeat, 4)) {   // left
            Sound(ctx, kMove);
            if (weapons) {
                if (w % 3 == 0) g_eq.tab = 1, i = (w / 3) * 2 + 1;
                else w--;
            } else if (i % 2 == 0) {
                g_eq.tab = 0, w = (i / 2) * 3 + 2;
            } else {
                i--;
            }
        }
        DbFrame(ctx);
        if (g_db.left) return true;
    }
    CallGuest(ctx, kHelpHide, {});
    g_db.slide = 2;
    do {
        DbFrame(ctx);
        if (g_db.left) return true;
    } while (g_db.slide);
    g_eq.tab = 0;
    LOGI("database: BODYGUARD EQUIPMENT closed");
    return false;
}

}  // namespace

// the Database's 4th category (src/game/xl_database.cpp): XL's BODYGUARD EQUIPMENT page; true when the Database is
// being left at once (a reset)
bool XlBgDatabasePage(X86Context& ctx) {
    if (!Ready()) return false;
    LOGI("database: BODYGUARD EQUIPMENT");
    return RunEquipDb(ctx);
}

namespace {

// the page (XL 0x205CF0); returns the Xbox page's codes: 5 left, 1 / 2 the menu frame's leave flags
uint32_t RunPage(X86Context& ctx, int p) {
    uint8_t* pl = xb::Player(p);
    // XL: entering with the other player on the same unit moves this player to the next
    if (pl[0x70] != xb::D().unit_of[p]) xb::Load(p);
    int other = p ^ 1;
    if (Active(other) && xb::D().unit_of[other] == xb::D().unit_of[p]) {
        xb::D().unit_of[p] = uint8_t((xb::D().unit_of[p] + 1) & 3);
        xb::Load(p);
        pl[0x76] = pl[0x77] = uint8_t(pl[0x6A] - 1);
        pl[0x78] = 1;
    } else {
        xb::SetCount(p, std::clamp(pl[0x6A] - 1, 0, MaxCount(pl)));   // as the preparation screen keeps them (0x1ECDE8)
    }
    LabelsTexture(ctx);
    g_page.p = p, g_page.cursor = 0, g_page.edit = false, g_page.open = true;
    Values(p);
    HelpBrowse(ctx);
    CallGuest(ctx, kHelpShow, {});
    ::kernel::W32(kSlideState, 1);
    do MenuFrame(ctx);
    while (::kernel::R32(kSlideState));
    uint32_t result = 5;
    dw3::MenuHover hover;
    int settle = 0;   // frames until a click counts: the one that began the change doesn't
    for (;;) {
        if (PadGone(ctx)) {
            CallGuest(ctx, kPadScreen, {kMenuFrame});
            continue;
        }
        if (::kernel::R32(kAbortA)) {
            result = 1;
            break;
        }
        if (::kernel::R32(kAbortB)) {
            result = 2;
            break;
        }
        // the mouse: pointing at a row; while one is changed, a click on its value's left or right half (the arrows)
        // changes it and a click on another row goes on with that one
        if (float mx, my; ::kernel::R32(0x3A5CEC + 4 * uint32_t(p)) == 0) {
            bool clicked = false;
            const bool moved = hover.Moved(dw3::kMenuBgPage, mx, my), over = hover.At(dw3::kMenuBgPage, mx, my, clicked);
            int row = -1;
            for (int r = 0; r < 7 && over && mx >= 208 && mx < 476; r++)
                if (my >= RowY(r) && my < RowY(r) + 24) row = r;
            if (settle > 0) settle--;
            if (!g_page.edit) {
                if (moved && row >= 0 && row != g_page.cursor) {
                    g_page.cursor = row;
                    Sound(ctx, kMove);
                }
            } else if (row >= 0 && row < 6 && clicked && !settle) {
                if (row != g_page.cursor) {
                    g_page.cursor = row;
                    Sound(ctx, kMove);
                } else if (mx >= 324) {
                    Change(ctx, p, row, mx >= (row == 1 ? 374 : 400));
                }
            }
        }
        if (!g_page.edit) {
            if (Button(ctx, p, 0x220, false)) {
                Sound(ctx, kBack);
                ::kernel::W32(kXboxCursor, 5);
                ::kernel::W32(kSlideState, 2);
                CallGuest(ctx, kHelpHide, {});
                break;
            } else if (Button(ctx, p, 1, true)) {
                Sound(ctx, kMove);
                g_page.cursor = g_page.cursor == 0 ? 6 : g_page.cursor - 1;
            } else if (Button(ctx, p, 2, true)) {
                Sound(ctx, kMove);
                g_page.cursor = g_page.cursor == 6 ? 0 : g_page.cursor + 1;
            } else if (Button(ctx, p, 0x110, false)) {
                if (g_page.cursor == 6) {   // XL 0x205F78..0x206088: the BG equipment page
                    Sound(ctx, kDecide);
                    g_page.cursor = 7;   // no cursor while it slides out
                    CallGuest(ctx, kHelpHide, {});
                    ::kernel::W32(kSlideState, 2);
                    do MenuFrame(ctx);
                    while (::kernel::R32(kSlideState));
                    uint32_t r = RunEquip(ctx, p);
                    if (r != 9) {
                        result = r;
                        break;
                    }
                    xb::Store(p);   // 0x15A030
                    LabelsTexture(ctx);   // the detail picture took the labels' place
                    HelpBrowse(ctx);
                    CallGuest(ctx, kHelpShow, {});
                    Values(p);
                    g_page.open = true;
                    ::kernel::W32(kSlideState, 1);
                    do MenuFrame(ctx);
                    while (::kernel::R32(kSlideState));
                    g_page.cursor = 6;
                } else {
                    Sound(ctx, kDecide);
                    g_page.edit = true;
                    settle = 6;
                    HelpEdit(ctx);
                }
            }
        } else {
            if (Button(ctx, p, 0x220, false)) {
                Sound(ctx, kBack);
                g_page.edit = false;
                HelpBrowse(ctx);
            } else if (Button(ctx, p, 4, true)) {
                Change(ctx, p, g_page.cursor, false);
            } else if (Button(ctx, p, 8, true)) {
                Change(ctx, p, g_page.cursor, true);
            }
        }
        MenuFrame(ctx);
    }
    xb::Store(p);   // XL 0x15A030 on the way out
    g_page.edit = false;
    LOGI("bodyguards: XL's page closed (player %d, unit %u, %d bodyguards)", p, pl[0x70], pl[0x6A] - 1);
    return result;
}

// the page's frame (XL 0x207970's layout at rest, panel origin x 208, sliding in from x 640 as the Xbox page)
void DrawPage(X86Context& ctx) {
    int t = int(::kernel::R32(kSlideT));
    if (!t) return;
    Pk k(ctx);
    k.dx = (0x280 - 0x1B0 * t / 12) - 208;
    const uint8_t* pl = xb::Player(g_page.p);
    const uint8_t* unit = xb::Unit(pl[0x70]);
    const Stats& st = g_page.stats;
    uint64_t a13 = k.BankA(0x13), a18 = k.BankA(0x18), a22 = k.BankA(0x22), a23 = k.BankA(0x23), a31 = k.BankA(0x31);
    uint64_t b8 = k.BankB(8), b10 = k.BankB(0xA);
    char s[40];
    int count = pl[0x77], max = MaxCount(pl);

    // with 日本語 the Japanese XL program's layout (SLPM_651.70 0x207790, the US 0x207970's twin): its labels' places
    // and widths, its values in 24 x 24 kanji (right-aligned, centred or from a column as it places them)
    const bool ja = dw3::ServedPack() >= 3;
    auto jw = [](const char* t) { int w = JpWidth(t); return w < 0 ? -1 : w * 3 / 2; };   // (24-pixel kanji)
    // the rows' box, its header and the cursor
    k.Sprite(b8, 0x80, 0x188, ja ? 88 : 112, 16, 224, 94, ja ? 312 : 336, 110);   // BODYGUARDS
    k.Frame(208, 114, 256, 184);
    if (g_page.cursor < 7) k.Cursor(208, RowY(g_page.cursor), 256, 24, PulseAlpha());
    // the row labels
    k.Label(0, 0, 96, 24, ja ? 224 : 256, 118);              // UNIT
    k.Sprite(b10, 0xC0, 0x1B8, 64, 24, 240, 154, 304, 178);  // NUMBER
    k.Sprite(b10, 0xC0, 0x1D0, 64, 24, 240, 178, 304, 202);  // TYPE
    k.Sprite(b10, 0xC0, 0x1E8, 64, 24, 240, 202, 304, 226);  // ORDERS
    k.Label(0, 0x18, dw3::GermanActive() ? 112 : 96, 24, 224, 226);   // GROWTH TYPE (WACHSTUMSTYP 108 wide)
    k.Label(0, 0x30, 96, 24, ja ? 224 : 242, 250);           // UNIFORM
    k.Label(0, 0x48, ja ? 96 : 128, 24, ja ? 288 : 272, 274);   // CHANGE EQUIPMENT
    // the values: the unit's name (narrow letters, centred in 96 from x 352), the count and its maximum, then type,
    // orders, growth type and uniform centred in 72 from x 364 (a long one narrower)
    char name[18] = {};
    std::memcpy(name, unit + xb::kName, 16);
    ShownName(name);
    if (ja && jw(name) >= 0) k.Text(name, 400 - jw(name) / 2, 118, 0x18, 0x18, 0x78);
    else k.Text(name, 352 + (0x60 - k.Width(name, 0x78, 8)) / 2, 118, 8, 0x18, 0x78);
    std::snprintf(s, sizeof s, "%d", count);
    k.Digits(s, 1, 362, 154, 0x18, 0x18);
    std::snprintf(s, sizeof s, "/%d", max);
    k.Digits(s, 2, 398, 154, 0x10, 0x18);
    const char* vals[4] = {kTypes[pl[0x69] % 5], kOrders[pl[0x6B] & 3], kGrowths[pl[0x73] % 5], kColours[pl[0x71] % 9]};
    for (int i = 0; i < 4; i++) {
        if (ja && jw(vals[i]) >= 0) {   // (the growth type centred at 400, the others from 376)
            int x = i == 2 ? 400 - jw(vals[i]) / 2 : 376;
            k.Text(vals[i], x, 178 + 24 * i, 0x18, 0x18, 0x78, 0x80, i == 3 ? kColourFont[pl[0x71] % 9] : -1);
            continue;
        }
        int scale = k.Width(vals[i], 0x1E0, 0xC) > 0x48 ? 9 : 0xC;
        int x = 364 + (0x48 - k.Width(vals[i], 0x78, scale)) / 2;
        k.Text(vals[i], x, 178 + 24 * i, scale, 0x18, 0x78, 0x80, i == 3 ? kColourFont[pl[0x71] % 9] : -1);
    }
    // the edit arrows beside the row's value
    if (g_page.edit && g_page.cursor < 6) {
        int r = g_page.cursor, y = RowY(r) + 4, xl = 340, xr = 444;
        if (r == 0 || r == 4) xl = 332, xr = 452;
        if (r == 1) xl = 346, xr = 386;
        if (r != 1 || count > 0) k.Sprite(a31, 0x198, 0xC0, 16, 16, xl, y, xl + 16, y + 16);
        if (r != 1 || count < max) k.Sprite(a31, 0x1A8, 0xC0, 16, 16, xr, y, xr + 16, y + 16);
    }

    // the bottom left box: body, rank, class (right-aligned to x 280; a long one in two lines), points and the bars
    // no window around it: XL draws none here (user's PS2 capture, 2026-11-14), only the unit box above has one
    k.Label(0, 0x60, 40, 16, ja ? 152 : 128, 318);           // SEX
    const char* body = kBodies[unit[xb::kBody] & 3];
    bool wide = k.Width(body, 0x1E0, 0xE) > 0x60;
    if (ja && jw(body) >= 0) k.Text(body, 272 - jw(body), 314, 0x18, 0x18, 0x60);
    else k.Text(body, 280 - k.Width(body, 0x60, 0xE), wide ? 314 : 316, 0xE, wide ? 0xC : 0x15, 0x60);
    // a rank or class wider than its 96 (German "Fußsoldat") at a smaller size, so it stays right of its label
    auto value = [&](const char* v, int y) {
        if (ja && jw(v) >= 0) {   // (right-aligned at 272, 2 higher)
            k.Text(v, 272 - jw(v), y - 2, 0x18, 0x18, 0x1E0);
            return;
        }
        int sc = 0xE;
        while (sc > 0xA && k.Width(v, 0x1E0, sc) > 0x60) sc--;
        k.Text(v, 280 - k.Width(v, 0x1E0, sc), y + (0xE - sc), sc, 0x15, 0x1E0);
    };
    const int lx = ja ? 152 : 136;   // (the Japanese 階級 / 称号 40 wide from 152: Sprite cuts them there)
    k.Sprite(a23, 0x20E, 0xB0, 42, 16, lx, 342, lx + 42, 358);  // CLASS
    value(kRanks[pl[0x67] & 3], 340);
    k.Sprite(a23, 0x20E, 0xC0, 42, 16, lx, 366, lx + 42, 382);  // TITLE
    value(kClasses[pl[0x68] & 3], 364);
    k.Sprite(a23, 0x238, 0xC0, 64, 16, 288, 310, 352, 326);  // POINTS
    uint32_t exp;
    std::memcpy(&exp, unit + xb::kExp, 4);
    std::snprintf(s, sizeof s, "%5u", std::min<uint32_t>(exp, 99999));
    k.Digits(s, 5, 392, 310, 0x10, 0x10);
    k.Sprite(a22, 0x140, 0xC0, 56, 64, 288, 326, 344, 390); // LIFE MUSOU ATTACK DEFENSE
    for (int i = 0; i < 4; i++) k.Bar(a18, 344, 330 + 16 * i, st.width[i], i);

    // the members column: the 8 members (the deployed ones bright), the BG weapon and item
    // no window around it either (XL's has none)
    k.Label(0, 0x70, 88, 16, 488, 98, ja ? 88 : 112);        // MEMBERS
    for (int i = 0; i < 8; i++) {
        int a = i < count ? 0x80 : 0x20, y = 114 + 24 * i;
        std::snprintf(s, sizeof s, "%d", i + 1);
        k.Digits(s, 1, 500, y + 4, 0x14, 0x14, a);
        char m[18] = {};
        std::memcpy(m, unit + 0x11 + 0x11 * i, 16);
        ShownName(m);
        if (ja && jw(m) >= 0) k.Text(m, 576 - jw(m) / 2, y, 0x18, 0x18, 0xC0, a);   // (centred at 576)
        else k.Text(m, 528, y, 8, 0x18, 0xC0, a);
        k.Sprite(a13, 0x168, 0xA8, 8, 4, 488, y + 22, 632, y + 26);   // the separator (the score screen's line)
    }
    k.Sprite(b8, 0x80, 0x168, ja ? 88 : 112, 16, 488, 310, ja ? 576 : 600, 326); // WEAPON
    if (pl[0x74] < 15) {
        const char* w = kBgWeapons[pl[0x74]];
        if (ja && jw(w) >= 0) k.Text(w, 488, 326, 0x18, 0x18, 0x90);   // (5 kanji: 120 would wrap at 0x78)
        else k.Text(w, 488, 326, 0x10, k.Width(w, 0x1E0, 0x10) > 0x78 ? 0xC : 0x18, 0x78);
    }
    k.Sprite(b8, 0x80, 0x178, ja ? 88 : 112, 16, 488, 360, ja ? 576 : 600, 376); // ITEM
    if (pl[0x75] < 10) {
        const char* it = kBgItems[pl[0x75]];
        if (ja && jw(it) >= 0) k.Text(it, 488, 376, 0x18, 0x18, 0x90);
        else k.Text(it, 488, 376, 0x10, k.Width(it, 0x1E0, 0x10) > 0x90 ? 0xC : 0x18, 0x90);
    }
    k.Send();
}

// ---- the Custom growth screen ----
struct Custom {
    bool active = false;
    int p = 0, points = 0, cursor = -1, blink = 0;
    int add[4] = {};   // rank, life, attack, defense (XL 0x5D01E0..)
} g_custom;

constexpr int kCustomCap[4] = {3, 11, 11, 11};
constexpr int kCustomOff[4] = {0x67, 0x63, 0x64, 0x65};
// where the Custom points are given (dw3::XlBgCustomPanel, xl_bg_custom_panel in settings.toml): false = in place on
// XL's growth page, as XL (dbase 0x5B7E70 / 0x5B8820 / 0x5B9A90: DrawResults draws the points being given, the row's
// cursor and arrows); true = the page helper's own panel (DrawCustom, hook 0xB3CDC), with the bodyguards' part of the
// page under it hidden. The input (RunCustom) is the same for both.
bool g_custom_panel = false;
bool CustomInPlace() { return !g_custom_panel; }

// the page helper's own Custom panel over the growth page (xl_bg_custom_panel on): a frame with the unit's name, the
// points left, CLASS (XL's rank) and the 4 bars with the levels
void DrawCustom(X86Context& ctx) {
    Pk k(ctx);
    const uint8_t* pl0 = xb::Player(g_custom.p);
    uint8_t pl[0x90];
    std::memcpy(pl, pl0, sizeof pl);
    for (int i = 0; i < 4; i++) pl[kCustomOff[i]] = uint8_t(pl[kCustomOff[i]] + g_custom.add[i]);   // 0x5B8820
    Stats st = StatsOf(pl);
    const uint8_t* unit = xb::Unit(pl[0x70]);
    uint64_t a18 = k.BankA(0x18), a22 = k.BankA(0x22), a23 = k.BankA(0x23);
    char s[40];
    // the panel (placed over the growth page's middle: a guess, XL edits its own growth page in place)
    k.Frame(176, 104, 288, 232);
    char name[18] = {};
    std::memcpy(name, unit + xb::kName, 16);
    ShownName(name);
    k.Text(name, 320 - k.Width(name, 0x1E0, 0xC) / 2, 112, 0xC, 0x18, 0x1E0);
    k.Sprite(a23, 0x238, 0xC0, 64, 16, 200, 148, 264, 164);   // POINTS: the points left
    std::snprintf(s, sizeof s, "%2d", g_custom.points);
    k.Digits(s, 2, 280, 146, 0x14, 0x14);
    // the rows: rank (CLASS), then Life (with Musou), Attack, Defense by the stat names; the cursor blinks (XL: mod 48)
    static const int kRowY[4] = {182, 206, 238, 254}, kRowH[4] = {24, 32, 16, 16};
    if (g_custom.cursor >= 0 && g_custom.blink < 36) {
        int r = g_custom.cursor;
        k.Cursor(184, kRowY[r] - (r == 0 ? 4 : 0), 272, kRowH[r], 0x60);
    }
    k.Sprite(a23, 0x20E, 0xB0, 42, 16, 200, 182, 242, 198);   // CLASS (XL's rank)
    k.Text(kRanks[pl[0x67] & 3], 264, 180, 0xE, 0x15, 0x80, g_custom.add[0] ? 0x80 : 0x60, g_custom.add[0] ? 4 : -1);
    k.Sprite(a22, 0x140, 0xC0, 56, 64, 200, 206, 256, 270);   // LIFE MUSOU ATTACK DEFENSE
    for (int i = 0; i < 4; i++) k.Bar(a18, 264, 210 + 16 * i, st.width[i], i);
    for (int r = 1; r < 4; r++) {   // the level, raised ones in yellow
        std::snprintf(s, sizeof s, "Lv%d", pl[kCustomOff[r]] + 1);
        k.Text(s, 408, kRowY[r], 0xC, 0x10, 0x60, 0x80, g_custom.add[r] ? 4 : -1);
    }
    k.Send();
}

void CustomHelp(X86Context& ctx) {
    static uint32_t str[2] = {};
    static const char* const kText2[2] = {"\x1bM4Select \x1bM5Exp Points",                 // XL 0x2CC850
                                          "\x1bM4Select \x1bM5Exp Points \x1bM0Next"};     // + 0x2CC870
    int i = g_custom.points == 0 ? 1 : 0;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) str[0] = str[1] = 0;   // (a pack switched: its line again)
    if (!str[i]) {
        // (a pack's line, formats.bin: the Japanese XL disc's help 0x1D / 0x1E, or the Chinese packs' own)
        const char* t = dw3::GermanFormat(kText2[i]);
        str[i] = mem::AllocSystem(64, 16);
        const size_t n = std::min<size_t>(std::strlen(t), 63);
        std::memcpy(::kernel::HostPtr(str[i]), t, n);
        ::kernel::G<char>(str[i] + uint32_t(n)) = 0;
    }
    Help(ctx, str[i]);
    CallGuest(ctx, kHelpShow, {});
}

void RunCustom(X86Context& ctx, int p) {
    g_custom = Custom{};
    g_custom.p = p;
    g_custom.points = dw3::xlbg::CustomPoints(p);
    g_custom.active = true;
    Sound(ctx, kChange);   // XL dbase 0x5B4A54: sound 3 as the page turns editable
    LOGI("bodyguards: Custom growth, player %d, %d points", p, g_custom.points);
    const uint8_t* pl = xb::Player(p);
    int shown = -1;
    for (;;) {
        int help = g_custom.points == 0 ? 1 : 0;
        if (help != shown) CustomHelp(ctx), shown = help;
        if (Button(ctx, p, 1, true)) {   // XL 0x5B7E70: up (from 0 to 3; from none, -1, to 2 as XL's -1 + 4 - 1)
            Sound(ctx, kMove);
            g_custom.cursor = g_custom.cursor <= 0 ? g_custom.cursor + 3 : g_custom.cursor - 1;
        } else if (Button(ctx, p, 2, true)) {
            Sound(ctx, kMove);
            g_custom.cursor = g_custom.cursor >= 3 ? 0 : g_custom.cursor + 1;
        } else if (Button(ctx, p, 8, true)) {   // right: a point in, up to the cap
            int r = g_custom.cursor;
            if (r >= 0 && g_custom.points > 0 && pl[kCustomOff[r]] + g_custom.add[r] < kCustomCap[r]) {
                Sound(ctx, kChange);
                g_custom.add[r]++, g_custom.points--;
            }
        } else if (Button(ctx, p, 4, true)) {   // left: a point back
            int r = g_custom.cursor;
            if (r >= 0 && g_custom.add[r] > 0) {
                Sound(ctx, kChange);
                g_custom.add[r]--, g_custom.points++;
            }
        } else if (g_custom.points == 0 && Button(ctx, p, 0x110, false)) {   // all given: Next commits (0x5B7DE0)
            dw3::xlbg::SpendCustom(p, g_custom.add);
            break;
        }
        g_custom.blink = (g_custom.blink + 1) % 48;
        if (PadGone(ctx)) CallGuest(ctx, kPadScreen, {kResultsFrame});
        else CallGuest(ctx, kResultsFrame, {});
        if (::kernel::R32(kResultsAbort)) break;   // a reset
    }
    g_custom.active = false;
    LOGI("bodyguards: Custom growth given: rank +%d, life +%d, attack +%d, defense +%d", g_custom.add[0],
         g_custom.add[1], g_custom.add[2], g_custom.add[3]);
}

// ---- the results' growth page with XL's unit (XL dbase 0x5B8B90 draw, 0x5B7380 its packet) ----
// The Xbox's second results page (set-up 0xB6DC0, count 0xB6C90, draw 0xB5F10 into its packet 0x547860[buffer], built
// by 0xB6F00) is PS2 DW3's, and XL's growth page is that page with XL's bodyguard part (XL's packet builder 0x5B7380 is
// the Xbox's 0xB6F00 with pieces added at the same offsets). XL moves the officer's part up (portrait, name, POINTS =
// merit, CLASS = officer rank with the ranks to go and its name, the 4 stats) and shows below it BODYGUARDS with the
// unit's experience (POINTS, counting up with the merit), its most members, CLASS (XL's rank, the label red at its
// most), TITLE (XL's class) and 4 bars with a label each (red at level 11), and at its left the UNIT's name, its GROWTH
// TYPE and GROWTH POINTS (the points gained; Custom: the points to give). Here the Xbox's draw runs, then (a hook before
// it sends its packet) the pieces XL shares are moved to XL's places with XL's values, the Xbox's one-piece stat label
// of the bodyguards is folded away, and XL's other pieces go into a packet of our own. XL's Custom points screen edits
// this page in place (dbase 0x5B7E70 input, 0x5B8820 values, 0x5B9A90 cursor): a blinking bar over the row (yellow;
// red at the level's most) between two arrows, the values with the points given, GROWTH POINTS the points left.
constexpr uint32_t kResPlayer = 0x547854, kResMerit = 0x54785C, kResToGo = 0x5477A0, kResRank = 0x5478E4,
                   kResBars = 0x547808, kRankNames = 0x237E10, kOfficerName = 0x7FC20;
constexpr uint32_t kResZ = 0x64;   // the results' depth

// a sprite of the Xbox's page packet at (x0, y0)-(x1, y1) (its corners at +0 and +0x10)
void PlaceAt(uint32_t pk, uint32_t off, int x0, int y0, int x1, int y1) {
    ::kernel::G<uint16_t>(pk + off) = uint16_t(x0 << 4), ::kernel::G<uint16_t>(pk + off + 2) = uint16_t(y0 << 4);
    ::kernel::G<uint16_t>(pk + off + 0x10) = uint16_t(x1 << 4);
    ::kernel::G<uint16_t>(pk + off + 0x12) = uint16_t(y1 << 4);
}
// a label at its most: XL tints it (0x60, 0x10, 0x10), else the grey it is built with (dbase 0x5B93D8)
void Tint(uint32_t colour, bool most) {
    ::kernel::G<uint8_t>(colour) = most ? 0x60 : 0x80;
    ::kernel::G<uint8_t>(colour + 1) = ::kernel::G<uint8_t>(colour + 2) = most ? 0x10 : 0x80;
}
uint32_t GuestText(const char* s) {
    std::memcpy(::kernel::HostPtr(g.str), s, std::min<size_t>(std::strlen(s) + 1, 63));
    ::kernel::G<char>(g.str + 63) = 0;
    return g.str;
}
// menu text into the Xbox's page packet (`max` letters at `at`, padded), as its draw does
void TextAt(X86Context& ctx, uint32_t at, int max, int scale, int line, int wrap, int x, int y, uint32_t str) {
    CallGuest(ctx, kFontSetup, {uint32_t(scale), uint32_t(line), uint32_t(wrap), 0x18, uint32_t(x), uint32_t(y), kResZ});
    CallGuest(ctx, kText, {at, 1, uint32_t(max), 1, str});
}
// right-aligned at the panel's x + 0x140, in two short lines when too wide (XL 0x154520 / 0x154340 = 0x7EBE0 / 0x7EC90)
void NameAt(X86Context& ctx, uint32_t at, int max, int wrap, int X, int y, uint32_t str) {
    bool two = CallGuest(ctx, kWraps, {str, uint32_t(wrap), 8}) != 0;
    int w = int(CallGuest(ctx, kWidth, {str, uint32_t(wrap), 8}));
    TextAt(ctx, at, max, 8, two ? 0xC : 0x18, wrap, X + 0x140 - w, y, str);
}

void DrawResults(X86Context& ctx, int p) {
    xb::Results& r = xb::ResultsOf(p);
    if (!r.tex) {   // the labels' texture, once for these results (texture memory is the screen's)
        LabelsTexture(ctx);
        r.tex = true;
    }
    uint32_t pk = ::kernel::R32(ctx.ebp - 0x20);   // the page's packet this frame
    int X = int(::kernel::R32(ctx.ebp - 0x14));     // the panel's x (sliding)
    uint32_t rec = ::kernel::R32(ctx.ebp - 0x30);   // the player's results record (0x547728 + p * 0x34)
    char s[40];

    // the officer's part at XL's places (dbase 0x5B8D24..0x5B9060)
    PlaceAt(pk, 0x1D0, X + 0x20, 0x58, X + 0x60, 0xA8);   // portrait
    CallGuest(ctx, kOfficerName, {0, ::kernel::R32(rec + 8), 3, uint32_t(X + 0x10), 0xB4, kResZ, 0x60, 0x20,
                                  pk + 0x1F0, 1});
    PlaceAt(pk, 0x340, X + 0x80, 0x58, X + 0xC0, 0x68);   // POINTS (merit)
    std::snprintf(s, sizeof s, "%5d", int(::kernel::R32(kResMerit)));
    CallGuest(ctx, kDigits, {pk + 0x360, 5, uint32_t(X + 0xF0), 0x50, kResZ, 0x10, 0x18, GuestText(s)});
    PlaceAt(pk, 0x700, X + 0x80, 0x78, X + 0xAA, 0x88);   // CLASS (officer rank)
    uint32_t togo = ::kernel::R32(kResToGo);
    if (togo) std::snprintf(s, sizeof s, "%3d", int(togo));
    else std::snprintf(s, sizeof s, "MAX");
    CallGuest(ctx, kDigits, {pk + 0x720, 3, uint32_t(X + 0xB0), 0x70, kResZ, 0x10, 0x18, GuestText(s)});
    NameAt(ctx, pk + 0x900, 0x12, 0x60, X, 0x70, ::kernel::R32(kRankNames + 4 * ::kernel::R32(kResRank)));
    PlaceAt(pk, 0x1820, X + 0x80, 0x90, X + 0xB8, 0xD0);  // LIFE MUSOU ATTACK DEFENSE, the officer's bars
    for (uint32_t i = 0; i < 4; i++) {
        int y = 0x94 + 16 * int(i);
        PlaceAt(pk, 0x18C0 + i * 0xA0, X + 0xB8, y, X + 0x140, y + 8);
        PlaceAt(pk, 0x1B40 + i * 0xA0, X + 0xB8, y, X + 0xB8 + int(::kernel::R32(kResBars + 4 * i)), y + 8);
    }

    // the unit as shown: Custom's points being given count already (dbase 0x5B8820)
    uint8_t pl[0x90];
    std::memcpy(pl, xb::Player(p), sizeof pl);
    bool editing = CustomInPlace() && g_custom.active && g_custom.p == p;
    if (editing)
        for (int i = 0; i < 4; i++) pl[kCustomOff[i]] = uint8_t(pl[kCustomOff[i]] + g_custom.add[i]);
    Stats st = StatsOf(pl);
    const uint8_t* unit = xb::Unit(pl[0x70]);
    bool most[4] = {pl[0x67] >= 3, pl[0x63] >= 11, pl[0x64] >= 11, pl[0x65] >= 11};   // rank, life, attack, defense

    if (g_custom_panel && g_custom.active && g_custom.p == p) {   // the panel is up: no bodyguards' part under it
        uint32_t none = GuestText("");
        for (uint32_t off : {0x1DC0u, 0x1F30u, 0x2650u, 0x2D70u}) PlaceAt(pk, off, 0, 0, 0, 0);
        for (uint32_t i = 0; i < 4; i++) PlaceAt(pk, 0x2E10 + i * 0xA0, 0, 0, 0, 0), PlaceAt(pk, 0x3090 + i * 0xA0, 0, 0, 0, 0);
        TextAt(ctx, pk + 0x1DE0, 1, 0x10, 0x18, 0x10, X + 0x130, 0xFC, none);   // blanks
        TextAt(ctx, pk + 0x1F50, 8, 8, 0x18, 0x48, X + 0x100, 0x114, none);
        TextAt(ctx, pk + 0x2670, 8, 8, 0x18, 0x48, X + 0x100, 0x12C, none);
        return;
    }

    // the bodyguards' part: the pieces XL's packet shares with the Xbox's, at XL's places (dbase 0x5B9294..0x5B976C)
    PlaceAt(pk, 0x1DC0, X + 0x14, 0xD8, X + 0x84, 0xE8);  // BODYGUARDS (XL's packet 0x1D40, the same picture)
    std::snprintf(s, sizeof s, "%d", xb::kMaxMembers[pl[0x66] & 3] - 1);
    TextAt(ctx, pk + 0x1DE0, 1, 0x10, 0x18, 0x10, X + 0x130, 0xFC, GuestText(s));
    PlaceAt(pk, 0x1F30, X + 0x80, 0x11C, X + 0xAA, 0x12C);   // CLASS: XL's rank
    Tint(pk + 0x1F20, most[0]);
    // (the packet's slots hold 8 letters: a longer name, German's Fussoldat / Infantrie, is drawn below by XL's own
    // pieces, right-aligned the same)
    const char* rank = kRanks[pl[0x67] & 3];
    const char* cls = kClasses[pl[0x68] & 3];
    bool long_rank = std::strlen(rank) > 8, long_cls = std::strlen(cls) > 8;
    NameAt(ctx, pk + 0x1F50, 8, 0x48, X, 0x114, GuestText(long_rank ? "" : rank));
    PlaceAt(pk, 0x2650, X + 0x80, 0x134, X + 0xAA, 0x144);   // TITLE: XL's class
    NameAt(ctx, pk + 0x2670, 8, 0x48, X, 0x12C, GuestText(long_cls ? "" : cls));
    PlaceAt(pk, 0x2D70, X + 0x80, 0x14C, X + 0x80, 0x14C);   // the Xbox's one-piece LIFE..DEFENSE: folded away
    for (uint32_t i = 0; i < 4; i++) {
        int y = 0x150 + 16 * int(i);
        PlaceAt(pk, 0x2E10 + i * 0xA0, X + 0xB8, y, X + 0x140, y + 8);
        PlaceAt(pk, 0x3090 + i * 0xA0, X + 0xB8, y, X + 0xB8 + st.width[i], y + 8);
    }

    // XL's own pieces
    Pk k(ctx);
    k.z = kResZ;
    if (long_rank) k.Text(rank, X + 0x140 - k.Width(rank, 0x80, 8), 0x114, 8, 0x18, 0x80);
    if (long_cls) k.Text(cls, X + 0x140 - k.Width(cls, 0x80, 8), 0x12C, 8, 0x18, 0x80);
    uint64_t a22 = k.BankA(0x22), a23 = k.BankA(0x23), a31 = k.BankA(0x31);
    for (int i = 0; i < 4; i++) {   // LIFE, MUSOU, ATTACK, DEFENSE one by one, red at level 11 (life's for musou too)
        bool m = most[i < 2 ? 1 : i];
        uint8_t c = m ? 0x10 : 0x80;
        k.Sprite(a22, 0x140, 0xC0 + 16 * i, 56, 16, X + 0x80, 0x14C + 16 * i, X + 0xB8, 0x15C + 16 * i,
                 m ? 0x60 : 0x80, c, c, 0x80);
    }
    k.Sprite(a23, 0x238, 0xC0, 64, 16, X + 0x80, 0xE8, X + 0xC0, 0xF8);   // POINTS: the unit's experience
    std::snprintf(s, sizeof s, "%5d", r.exp);
    k.Digits(s, 5, X + 0xF0, 0xE0, 0x10, 0x18);
    k.Label(0, 0, 96, 24, X + 0x14, 0xEC);                                // UNIT and its name
    char name[18] = {};
    std::memcpy(name, unit + xb::kName, 16);
    ShownName(name);
    k.Text(name, X + 0x14 + (0x58 - k.Width(name, 0xC0, 8)) / 2, 0x106, 8, 0x18, 0xC0);
    k.Label(0, 0x18, dw3::GermanActive() ? 112 : 96, 24, X + 0x14, 0x120);   // GROWTH TYPE and its name
    const char* growth = kGrowths[pl[0x73] % 5];
    int scale = pl[0x73] == 1 ? 9 : 0xC;
    k.Text(growth, X + 0x14 + (0x58 - k.Width(growth, 0x78, scale)) / 2, 0x13A, scale, 0x18, 0x78);
    if (dw3::ServedPack() == 4) k.Label(0, 0x80, 128, 24, X + 0x14, 0x154, 104);   // 성장포인트: 128 wide, narrowed
    else k.Label(0, 0x80, 96, 24, X + 0x14, 0x154);                       // GROWTH POINTS
    std::snprintf(s, sizeof s, "%02d", std::clamp(editing ? g_custom.points : r.points, 0, 99));
    k.Digits(s, 2, X + 0x34, 0x16E, 0x10, 0x18);

    // XL's Custom points screen: the row's cursor and arrows (dbase 0x5B9A90..0x5B9EC4)
    if (editing && g_custom.cursor >= 0) {
        static const int kRowY[4] = {0x112, 0x14A, 0x16A, 0x17A}, kRowH[4] = {0x1C, 0x24, 0x14, 0x14};
        int row = g_custom.cursor & 3, y = kRowY[row], h = kRowH[row], b = g_custom.blink;
        bool full = pl[kCustomOff[row]] >= kCustomCap[row];
        uint32_t sp = k.Take(kBarSize);
        if (sp) {   // the menus' bar (XL 0x1F0210 / 0x1F0340 = 0x2A5F0 / 0x2A450), fading downward
            int alpha = (b < 0x18 ? b : 0x30 - b) * 64 / 24 + 0x20;
            CallGuest(ctx, kBarBuild, {sp, uint32_t(X + 0x7E), uint32_t(y), kResZ, 0xC4, uint32_t(h), 0xA});
            for (uint32_t j = 0; j < 4; j++) {
                for (uint32_t v = 0; v < 4; v++) {
                    uint32_t q = sp + j * 0xB0 + 0x68 + v * 0x10;
                    bool top = v < 2;
                    ::kernel::G<uint8_t>(q) = top ? 0xF0 : 0;
                    ::kernel::G<uint8_t>(q + 1) = top ? (full ? 0x10 : 0xF0) : 0;
                    ::kernel::G<uint8_t>(q + 2) = top ? 0x10 : 0;
                    ::kernel::G<uint8_t>(q + 3) = top ? 0x60 : 0;
                    ::kernel::G<float>(q + 4) = 1.0f;
                }
            }
            CallGuest(ctx, kBarPlace, {sp, uint32_t(X + 0x7E), uint32_t(y), 0xC4, uint32_t(h), 6, uint32_t(alpha)});
        }
        if (g_custom.add[row] > 0) k.Sprite(a31, 0x198, 0xC0, 16, 16, X + 0x70, y, X + 0x80, y + h);
        if (g_custom.points > 0 && !full) k.Sprite(a31, 0x1A8, 0xC0, 16, 16, X + 0x140, y, X + 0x150, y + h);
    }
    k.Send();
}
}  // namespace

// XL's Bodyguards page in place of the Xbox's (taller_view.cpp lays it out by this too): XL content on and the
// packets' low memory there
bool XlBgPageOn() { return dw3::xlbg::System() && Ready(); }
bool XlBgEquipOpen() { return XlBgPageOn() && g_equip_layout; }

// [[hook]] at 0x21EA6, the Bodyguards page (0x21EA0, player [ebp + 8]) after its frame setup (on_true 0x22394, its
// epilogue, the code in eax): with XL content on, XL's page. A Warrior bodyguard (stage 4, xlbg::On() false) locks it
// with the error sound, as XL.
bool Dw3XlBgPage(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlBgPageOn()) return false;
    int p = int(::kernel::R32(ctx.ebp + 8) & 1);
    if (!xb::On()) {
        Sound(ctx, kError);
        ctx.eax = 5;
        return true;
    }
    ctx.eax = RunPage(ctx, p);
    return true;
}

// [[hook]] at 0x20266, the Bodyguards page's draw (0x20260, from the menu frame) after its frame setup (on_true
// 0x2113E, its epilogue): with XL content on, XL's layout instead
bool Dw3XlBgPageDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlBgPageOn()) return false;
    if (g_eq.open) DrawEquip(ctx);
    else if (g_page.open) DrawPage(ctx);
    if (!::kernel::R32(kSlideT) && !::kernel::R32(kSlideState)) g_page.open = false;
    return true;
}

// [[hook]] at 0xB3F61, the results' growth page (state 7) confirmed with its count-up done, before it slides out
// (player [esp + 0x10]): a Custom unit with points to give spends them first
void Dw3XlBgCustom(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::xlbg::System() || !Ready()) return;
    int p = int(::kernel::R32(ctx.esp + 0x10) & 1);
    if (!xb::ResultsOf(p).shown || dw3::xlbg::CustomPoints(p) <= 0) return;
    RunCustom(ctx, p);
}

// [[hook]] at 0xB3CDC, the results' frame (0xB3C90) with its pages drawn, before the help line (0x76370): the page
// helper's Custom panel over them (xl_bg_custom_panel on)
void Dw3XlBgCustomDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_custom.active && !CustomInPlace()) DrawCustom(ctx);
}

// [[hook]] at 0xB6AB9, the results' second page's draw (0xB5F10; ebp frame: [ebp - 0x20] its packet, [ebp - 0x14] the
// panel's x, [ebp - 0x30] the player's results record) with all its pieces placed, before it sends them: with XL's
// unit in this battle, XL's growth page (and on it XL's Custom points screen, RunCustom)
void Dw3XlBgResultsDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::xlbg::System() || !Ready()) return;
    int p = int(::kernel::R32(kResPlayer) & 1);
    if (xb::ResultsOf(p).shown) DrawResults(ctx, p);
}

// xl_bg_custom_panel in settings.toml (src/common/game_info.cpp): XL's Custom points on the page helper's panel instead
// of in place on XL's growth page
namespace dw3 {
bool& XlBgCustomPanel() { return g_custom_panel; }
}  // namespace dw3

// bg_equip_pics.bin's picture i (0-15 weapons, 16-27 items; a TIM2 file, guest memory), loaded once; 0 when missing.
// GET ITEM's BG sections show them too (src/game/xl_bg_drops.cpp)
uint32_t XlBgEquipPicture(int i) {
    if (!EquipFiles() || i < 0 || i >= int(g_eq.pic_at.size())) return 0;
    return g_eq.pic_at[i];
}
