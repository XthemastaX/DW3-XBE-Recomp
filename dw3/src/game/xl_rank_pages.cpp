// XL's Challenge rankings in Options > Ranking: with XL content on, the Xbox's Ranking screen (Options overlay,
// category at [0x454120] + 0x2958) pages through 9 categories instead of 5: the Xbox's POINTS / K.O.'S / CLEAR TIME
// stage records, ENDURANCE, TIME ATTACK, then XL's SPEED DEMON, BALANCING ACT, COMBO MANIA and IRONMAN top 10s (XL's
// dbase ranking page numbers them 5-8 the same way: cat = challenge type + 3). The tables are the ones the challenges
// keep in xl_items.bin (src/game/xl_challenge.cpp, XlRankEntry).
//
// The Xbox's screen draws its title and value label as text (0x9CFF3 / 0x9D04D, from two 5-entry string tables), a
// background tint per category (0x244EC0 + cat * 12), and for categories 3+ ten rows from 0x248058 + cat * 0x50
// (holder 0x9D536, value 0x9D5E8) with the value formatted per category (0x9D619: "%8d" or m'ss"cc from frames).
// Each of those reads is redirected here for categories 5-8; the text goes through dw3::GermanFormat so the German
// pack can give its own words.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool& XlMode();
bool& GuardPlayers();   // src/game/guard_players.cpp: three and four players on
bool GuardRecordAt(int list, int players, int place, uint32_t& value);   // src/game/guard_records.cpp: by category - 3
void GuardRecordsDraw(X86Context& ctx, int list, int players);
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp: the pack's line, else en
}
void XlRankEntry(int type, int place, uint32_t& holder, uint32_t& value);   // src/game/xl_challenge.cpp

namespace {
constexpr uint32_t kOptState = 0x454120, kCat = 0x2958;
constexpr int kXboxCats = 5, kXlCats = 9;

// XL's titles and value labels (XL 2037 pictures 9 and 5: SPEED DEMON / BALANCING ACT / COMBO MANIA / IRONMAN;
// BEST TIME / K.O.'S / COMBO PTS. / SCORE)
constexpr const char* kTitles[4] = {"SPEED DEMON", "BALANCING ACT", "COMBO MANIA", "IRONMAN"};
constexpr const char* kLabels[4] = {"BEST TIME", "K.O.'S", "COMBO PTS.", "SCORE"};
// background tints (r, g, b as the Xbox's 0x244EC0: 0x20 lit, 0 off)
constexpr uint32_t kTint[4][3] = {{0x20, 0, 0x20}, {0x20, 0x10, 0}, {0, 0x10, 0x20}, {0x20, 0x20, 0x20}};

int Cat() {
    uint32_t st = ::kernel::G<uint32_t>(kOptState);
    return st ? int(::kernel::G<uint32_t>(st + kCat)) : 0;
}
int XlType(int cat) { return dw3::XlMode() && cat >= kXboxCats && cat < kXlCats ? cat - kXboxCats : -1; }

// a guest copy of a string (the draw keeps the pointer only for this frame's call)
uint32_t GuestText(int slot, const char* s) {
    static uint32_t buf = 0;
    constexpr uint32_t kSlot = 64;
    if (!buf) buf = mem::AllocSystem(kSlot * 8, 16);
    uint32_t at = buf + uint32_t(slot) * kSlot;
    char* p = static_cast<char*>(::kernel::HostPtr(at));
    std::snprintf(p, kSlot, "%s", s ? s : "");
    return at;
}

// a text box's glyph width (the draw 0x9B550's 6th argument, 16 = full size, at esp + at) narrowed until the text
// fits the box (width [0x23EB10]) on one line: the game's measure 0x7EBE0(text, width, glyph width) returns the
// lines past the first. "BALANCING ACT" wraps at full size.
void FitWidth(X86Context& ctx, uint32_t text, uint32_t at) {
    uint32_t box = ::kernel::G<uint32_t>(0x23EB10);
    uint32_t w = ::kernel::G<uint32_t>(ctx.esp + at);
    uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;   // the game pushes these after the hook
    while (w > 10 && ::kernel::CallGuest(ctx, 0x7EBE0, {text, box, w}) > 0) w--;
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
    ::kernel::W32(ctx.esp + at, w);
    // the argument before it (0xC) caps the letters drawn: "BALANCING ACT" lost its T
    uint32_t len = uint32_t(std::strlen(static_cast<const char*>(::kernel::HostPtr(text))));
    if (len > ::kernel::G<uint32_t>(ctx.esp + at - 4)) ::kernel::W32(ctx.esp + at - 4, len);
}

// ---- the challenges' records of two to four players (guard_records.cpp): Up and Down on their pages ----
int g_players = 1;         // whose: 1 the game's own
bool g_faces = false;      // the page was made: its faces are due
bool Together(int cat) {
    if (!dw3::GuardPlayers()) g_players = 1;
    return g_players > 1 && cat >= 3;
}
bool Turn(X86Context& ctx, int by) {
    if (!dw3::GuardPlayers() || Cat() < 3) return false;
    g_players = (g_players - 1 + by + 4) % 4 + 1;
    const X86Context saved = ctx;
    ::kernel::CallGuest(ctx, 0x19410, {1, 0x7F});
    ctx = saved;
    return true;
}
}  // namespace

// [[hook]]s at 0x9F3CF, 0x9F478, Ranking: Down, Up, which move among the stages on the pages that have them (on_true 0x9F54B, the
// next button)
bool Dw3GuardRankPageDown(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Turn(ctx, 1);
}
bool Dw3GuardRankPageUp(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Turn(ctx, -1);
}
namespace dw3 {
bool RankPageTurn(X86Context& ctx) { return Turn(ctx, 1); }   // menu_mouse.cpp: a click on the label
}

// [[hook]] at 0x9D536, Ranking: a row's holder (row esi) about to become his name's picture: none (on_true 0x9D58F, the next
// row, its line in eax), the faces are drawn there
bool Dw3GuardRankPageName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Together(Cat())) return false;
    ::kernel::W32(::kernel::G<uint32_t>(kOptState) + (ctx.esi + 0x16) * 8 + 0x26C4, 0);   // no letters in it
    ctx.eax = ::kernel::G<uint32_t>(ctx.esp + 0xC);
    g_faces = true;
    return true;
}

// [[hook]] at 0x9BBC9, a frame of the Options drawn
void Dw3GuardRankPageDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_faces) return;
    g_faces = false;
    if (Together(Cat())) dw3::GuardRecordsDraw(ctx, Cat() - 3, g_players);
}

// [[hook]] at 0x9F3C4, Ranking: left from the first category (ecx = 4, the last): XL's last with XL content
void Dw3XlRankPageLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlMode()) ctx.ecx = kXlCats - 1;
}

// [[hook]] at 0x9F537, Ranking: right (edx = (cat + 1) % 5 about to be stored): % 9 with XL content
void Dw3XlRankPageRight(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlMode()) ctx.edx = uint32_t((Cat() + 1) % kXlCats);
}

// [[hook]] at 0x9CFFA, Ranking: the title's text (eax, from 0x23D9E8 + cat * 4)
void Dw3XlRankPageTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    int t = XlType(Cat());
    if (t < 0) return;
    ctx.eax = GuestText(t, dw3::GermanFormat(kTitles[t]));
    FitWidth(ctx, ctx.eax, 8);   // pushed so far: the box's x, 0xC, the glyph width
}

// [[hook]] at 0x9D054, Ranking: the value label's text (ecx, from 0x23D9FC + cat * 4)
void Dw3XlRankPageLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    int t = XlType(Cat());
    static const char* const kPlayers[3] = {"2 PLAYERS", "3 PLAYERS", "4 PLAYERS"};
    const bool together = Together(Cat());
    if (t < 0 && !together) return;
    ctx.ecx = GuestText(4 + std::max(t, 0), dw3::GermanFormat(together ? kPlayers[g_players - 2] : kLabels[t]));
    FitWidth(ctx, ctx.ecx, 12);   // pushed so far: y, x, 0xC, the glyph width
}

// [[hook]] at 0x9D08D, Ranking: the background tint (ebx, edx and [esp + 0x84], from 0x244EC0 + cat * 12)
void Dw3XlRankPageTint(X86Context& ctx, uint8_t* base) {
    (void)base;
    int t = XlType(Cat());
    if (t < 0) return;
    ctx.ebx = kTint[t][0], ctx.edx = kTint[t][1];
    ::kernel::W32(ctx.esp + 0x84, kTint[t][2]);
}

// [[hook]] at 0x9D536, Ranking: a row's holder (cat eax, row esi; on_true 0x9D543 with the character in eax)
bool Dw3XlRankPageHolder(X86Context& ctx, uint8_t* base) {
    (void)base;
    int t = XlType(int(ctx.eax));
    if (t < 0) return false;
    uint32_t holder, value;
    XlRankEntry(t, int(ctx.esi), holder, value);
    ctx.eax = holder;   // 0x100 (none) shows as officer 0, as the Xbox's out-of-range ids
    return true;
}

// [[hook]] at 0x9D5E8, Ranking: a row's value (cat eax, row edi; on_true 0x9D5F5 with the value in eax)
bool Dw3XlRankPageValue(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Together(int(ctx.eax))) {
        uint32_t v = 0;
        dw3::GuardRecordAt(int(ctx.eax) - 3, g_players, int(ctx.edi), v);
        ctx.eax = v;
        return true;
    }
    int t = XlType(int(ctx.eax));
    if (t < 0) return false;
    uint32_t holder, value;
    XlRankEntry(t, int(ctx.edi), holder, value);
    ctx.eax = value;
    return true;
}

// [[hook]] at 0x9D619, Ranking: a value's text (cat ecx, value eax, 9-byte buffer at esp + 0x18; on_true 0x9D681):
// Speed Demon's as m'ss"cc from frames like the Xbox's times, the others as "%8d"
bool Dw3XlRankPageFormat(X86Context& ctx, uint8_t* base) {
    (void)base;
    int t = XlType(int(ctx.ecx));
    const bool together = Together(int(ctx.ecx));   // (the row in edi)
    if (t < 0 && !together) return false;
    int v = int(ctx.eax);
    char s[32];
    if (together && !v) {
        std::snprintf(s, sizeof s, "      --");
    } else if (t == 0 || (together && ctx.ecx == 4)) {
        int sec = v / 60, cs = (v % 60) * 100 / 60;
        std::snprintf(s, sizeof s, "%2d'%02d\"%02d", sec / 60, sec % 60, cs);
    } else {
        std::snprintf(s, sizeof s, "%8d", v);
    }
    char* out = static_cast<char*>(::kernel::HostPtr(ctx.esp + 0x18));
    std::memcpy(out, s, 8);
    out[8] = 0;
    return true;
}
