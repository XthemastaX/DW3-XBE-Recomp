// Versus Mode's pause page for four players (27 Dec 2026).
//
// The game's page has a row of four faces a side: the player and the officers of its side's squads (0xAEE30 lists them, 0xAE930
// draws them). On four of the eight stages both rows are full, so players 3 and 4 have places of their own beside the badges:
//   two against two: the game's page as it is, 3 at the right end of player 1's row, 4 at the left end of player 2's
//   everyone for themselves: only the four, each in the corner its screen has, with its K.O.s (the stage's officers are on
//     nobody's side)
// Whoever is beaten is grey, as the game does it with the officers.
//
// The 3P and 4P badges are drawn into the HUD's second picture (archive file 2, 256 x 560 in 16 colours) as the game reads it: under
// its 1P and 2P is room that every language leaves empty, and its palettes 30 and 31 are spare copies.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
uint32_t ServedPack();          // lang_german.cpp: the language, 0 English
bool GuardTeams();              // guard_versus.cpp: Versus Mode with four
bool GuardFree();               // ... everyone for themselves
uint32_t GuardFighter(int n);   // ... player n's (1 to 4) character, 0 none
bool GuardFighterStands(int n);
uint32_t FourViewsKos(uint32_t p);   // four_views.cpp: the K.O.s of bodyguard p's player
uint8_t WarriorCostume(uint32_t p);  // cpu_costumes.cpp
void CostumeFaceDraw(X86Context& ctx, uint32_t face, bool grey, uint32_t costume);   // xl_costume_select.cpp
}
void Dw3JpLoadName(X86Context& ctx, uint8_t* base);   // jp_names.cpp

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kSprite = 0xC9460, kPacket = 0xC8B60, kSend = 0xE7390, kName = 0x7FC20, kDigits = 0x8A3A0, kHudTexture = 0x8A150;
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0, kFade = 0x53B130;        // the fade: 0 to 0x80
constexpr uint32_t kFaces = 0x542894, kBeaten = 0x538220, kEmpty = 0x29;           // the page's lists: side * 16 + n * 4
constexpr uint32_t kEntries = 0x53EF90, kEntrySize = 0x390;                        // a face, its name and the shade behind that
constexpr uint32_t kRow = 0x40E3B8, kRowSide = 0x1B00, kRowNext = 0x240;           // the squads in a row, by number
constexpr uint32_t kSquads = 0x3986F8, kSquadSize = 0x48, kSquadsASide = 0xFF, kPlayersSquad = 0x48;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78, kPlayerKos = 0x4117DC;     // + 0x58 the officer, + 0x75 his Warrior's, + 0x76 the costume
constexpr uint32_t kRows = 0x238778, kRowSize = 15;                                // an officer's: + 0 the name, + 2 the face
constexpr uint32_t kZ = 0xC8, kSpriteSize = 0xA0;
constexpr int kKoSigns = 9;                                                        // "9999 K.O."
constexpr uint32_t kPacketSize = 0x10 + (1 + kKoSigns) * kSpriteSize;              // a badge and the K.O.s
constexpr uint32_t kBadgeV[4] = {0x1D8, 0x1E8, 0x200, 0x210}, kBadgePalette[4] = {4, 5, 30, 31};
constexpr uint32_t kNameColours[4] = {1, 2, 6, 4};   // red, green, teal, yellow (0x1D3760)

struct Place {
    int face_x, face_y, badge_x, badge_y;
    bool right;   // comes in from the right
};
constexpr Place kTeams[2] = {{440, 16, 520, 54, false}, {136, 336, 72, 374, true}};                       // 3 and 4
constexpr Place kCorners[4] = {{24, 16, 104, 28, false}, {552, 16, 488, 28, true}, {24, 336, 104, 348, false}, {552, 336, 488, 348, true}};

uint32_t g_mem = 0;   // by buffer and player: an entry, a packet
char* g_text = nullptr;
uint32_t g_text_at = 0;
bool Memory() {
    static bool tried = false;
    if (tried) return g_mem != 0;
    tried = true;
    // the frame's list keeps 28 bits of a packet's address: low memory, not AllocSystem's
    uint32_t at = 0, size = 2 * 4 * (kEntrySize + kPacketSize);
    g_text_at = mem::AllocSystem(16, 16);
    if (!g_text_at || mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at || at + size > 0x10000000u) {
        LOGW("guard pause: no low memory (%08X), the page stays the game's", at);
        return false;
    }
    g_text = static_cast<char*>(::kernel::HostPtr(g_text_at));
    g_mem = at;
    return true;
}

void At(uint32_t v, int x, int y) { G<int16_t>(v) = int16_t(x * 16), G<int16_t>(v + 2) = int16_t(y * 16), W32(v + 4, kZ); }
void Colour(uint32_t sprite, uint8_t r, uint8_t g, uint8_t b) { G<uint8_t>(sprite + 0x70) = r, G<uint8_t>(sprite + 0x71) = g, G<uint8_t>(sprite + 0x72) = b; }
void Send(X86Context& ctx, uint32_t packet, uint32_t size) { CallGuest(ctx, kSend, {kLists + R32(kBuffer) * 32, packet, size / 16, 0, 0, 0}); }

// an officer's face at (x, y) with his name under it, as 0xAEA3D does it with an entry of the game's
void Face(X86Context& ctx, uint8_t* base, uint32_t entry, uint32_t officer, uint32_t costume, bool beaten, uint32_t colour, int x, int y) {
    std::memcpy(::kernel::HostPtr(entry), ::kernel::HostPtr(kEntries + R32(kBuffer) * kEntrySize), kEntrySize);
    At(entry + 0x90, x, y), At(entry + 0xA0, x + 64, y + 80);
    const int l = x + 8, top = y + 64, bottom = top + 24;   // the shade: its two ends fade out, slanted
    const struct { uint32_t at; int x; bool low; } corners[] = {
        {0x120, l - 0x10, false}, {0x130, l + 8, false},    {0x140, l - 0x18, true}, {0x150, l, true},
        {0x1D0, l + 8, false},    {0x1E0, l + 0x50, false}, {0x1F0, l, true},        {0x200, l + 0x48, true},
        {0x280, l + 0x50, false}, {0x290, l + 0x68, false}, {0x2A0, l + 0x48, true}, {0x2B0, l + 0x60, true}};
    for (const auto& c : corners) At(entry + c.at, c.x, c.low ? bottom : top);
    // the name, through the hook that 0xAEC1E has for the Japanese ones
    uint32_t args[10] = {0, G<uint8_t>(kRows + officer * kRowSize), colour, uint32_t(l), uint32_t(y + 62), kZ, 0x48, 0x18, entry + 0x2C0, 1};
    ctx.esp -= sizeof(args);
    for (uint32_t i = 0; i < 10; i++) W32(ctx.esp + i * 4, args[i]);
    Dw3JpLoadName(ctx, base);
    for (uint32_t i = 0; i < 10; i++) args[i] = R32(ctx.esp + i * 4);
    ctx.esp += sizeof(args);
    CallGuest(ctx, kName, {args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8], args[9]});
    G<int16_t>(entry + 0x340) += 0x80, G<int16_t>(entry + 0x358) += 0x80;   // slanted too
    dw3::CostumeFaceDraw(ctx, G<uint8_t>(kRows + officer * kRowSize + 2), beaten, costume);
    Send(ctx, entry, kEntrySize);
}

// player n's badge at (x, y), and its K.O.s under it unless they are below 0
void Badge(X86Context& ctx, uint32_t packet, int n, int x, int y, bool right, int kos) {
    uint32_t at = packet + 0x10;
    const uint64_t texture = ::kernel::CallGuest64(ctx, kHudTexture, {kBadgePalette[n]});
    CallGuest(ctx, kSprite, {at, uint32_t(texture), uint32_t(texture >> 32), 0, 0, kZ, 0, kBadgeV[n], 0x30, 0x10, 2, 0, 1});
    At(at + 0x80, x, y), At(at + 0x90, x + 0x30, y + 0x10);
    at += kSpriteSize;
    if (kos >= 0) {
        // the number, and K.O. in smaller golden letters on its inner side
        const int digits = std::snprintf(g_text, 16, "%d", kos > 9999 ? 9999 : kos);
        const int left = right ? x + 0x30 - 16 * digits : x;
        CallGuest(ctx, kDigits, {at, uint32_t(digits), 0, 0, kZ, 16, 24, g_text_at});
        for (int i = 0; i < digits; i++, at += kSpriteSize) At(at + 0x80, left + 16 * i, y + 22), At(at + 0x90, left + 16 * i + 16, y + 46);
        std::memcpy(g_text, "K.O.", 5);
        CallGuest(ctx, kDigits, {at, 4, 0, 0, kZ, 12, 18, g_text_at});
        constexpr int kSteps[4] = {0, 7, 14, 21};   // the points are narrow
        const int word = right ? left - 33 : left + 16 * digits + 2;
        for (int i = 0; i < 4; i++, at += kSpriteSize) {
            At(at + 0x80, word + kSteps[i], y + 27), At(at + 0x90, word + kSteps[i] + 12, y + 45);
            Colour(at, 0x80, 0x68, 0x30);
        }
    }
    CallGuest(ctx, kPacket, {packet, (at - packet) / 16 - 1});
    Send(ctx, packet, at - packet);
}
}  // namespace

// [[hook]] at 0x8A1B5, the HUD's second picture just read (eax the file), before it becomes a texture: the badges for 3 and 4,
// the game's "2P" with another figure
void Dw3GuardPauseBadges(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kWidth = 256, kHeight = 560, kPalettes = 0x40 + kWidth * kHeight / 2;
    static const char* const kFigures[2][11] = {
        {"FFFFFFFFFFFFC..", "FFFFFFFFFFFFFC.", ".........CFFFF.", "..........FFFF.", "...CFFFFFFFFFC.", "...FFFFFFFFFC..",
         "...CFFFFFFFFFC.", "..........FFFF.", ".........CFFFF.", "FFFFFFFFFFFFFC.", "FFFFFFFFFFFFC.."},
        {".......CFFFF...", "......CFFFFF...", ".....CFFFFFF...", "....CFFCFFFF...", "...CFFC.FFFF...", "..CFFC..FFFF...",
         ".CFFC...FFFF...", "CFFFFFFFFFFFFFF", "FFFFFFFFFFFFFFF", "........FFFF...", "........FFFF..."}};
    if (!ctx.eax) return;
    auto* f = static_cast<uint8_t*>(::kernel::HostPtr(ctx.eax));
    const auto half = [&](uint32_t at) { return uint32_t(f[at] | f[at + 1] << 8); };
    bool same = !std::memcmp(f, "TIM2", 4) && half(0x24) == kWidth && half(0x26) == kHeight && f[0x23] == 4 && half(0x1C) == 0x30;
    for (uint32_t y = kBadgeV[2]; same && y < kBadgeV[3] + 16; y++)
        for (uint32_t x = 0; same && x < 48; x += 2) same = !f[0x40 + (y * kWidth + x) / 2];
    for (uint32_t p = 30; same && p < 32; p++) same = !std::memcmp(f + kPalettes + p * 64, f + kPalettes + 12 * 64, 64);
    if (!same) {
        LOGW("guard pause: another HUD picture, no badges for players 3 and 4");
        return;
    }
    const auto get = [&](uint32_t x, uint32_t y) { return uint8_t(f[0x40 + (y * kWidth + x) / 2] >> (x & 1) * 4 & 15); };
    const auto put = [&](uint32_t x, uint32_t y, uint8_t v) {
        uint8_t& b = f[0x40 + (y * kWidth + x) / 2];
        b = uint8_t(x & 1 ? (b & 15) | v << 4 : (b & 0xF0) | v);
    };
    for (uint32_t n = 0; n < 2; n++) {
        for (uint32_t y = 0; y < 16; y++) {
            for (uint32_t x = 0; x < 48; x++) {
                uint8_t v = get(x, kBadgeV[1] + y);
                if (y >= 2 && y < 14 && x >= 6 && x < 22) {
                    v = get(22, kBadgeV[1] + y);   // the plain metal between its two signs
                    if (y < 13 && x < 21 && kFigures[n][y - 2][x - 6] != '.') v = kFigures[n][y - 2][x - 6] == 'F' ? 15 : 12;
                }
                put(x, kBadgeV[n + 2] + y, v);
            }
        }
        // 2P's green turned to the colours of their arrows on the map: teal, yellow
        for (uint32_t i = 0; i < 16; i++) {
            const uint8_t* was = f + kPalettes + 5 * 64 + i * 4;
            uint8_t* to = f + kPalettes + (30 + n) * 64 + i * 4;
            to[0] = n ? was[1] : was[0], to[1] = n ? uint8_t((was[1] * 7 + was[0]) / 8) : was[1], to[2] = n ? was[0] : was[1], to[3] = was[3];
        }
    }
}

// [[hook]] at 0xAEF06, the page's lists filled: a beaten player whose squad is kept standing for its partner is grey; with
// everyone for themselves the rows stay empty
void Dw3GuardPauseLists(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!dw3::GuardTeams() || !Memory()) return;
    for (uint32_t side = 0; side < 2; side++) {
        for (uint32_t n = 0; n < 4; n++) {
            const uint32_t at = side * 16 + n * 4, number = G<uint8_t>(kRow + side * kRowSide + n * kRowNext);
            if (number == 0xFF) continue;
            const uint32_t group = G<uint8_t>(kSquads + (number + side * kSquadsASide) * kSquadSize + 0x39);
            if (group - kPlayersSquad < 2 && !dw3::GuardFighterStands(int(group - kPlayersSquad) + 1)) W32(kBeaten + at, 1);
            if (dw3::GuardFree()) W32(kFaces + at, kEmpty);
        }
    }
    LOGI("guard pause: %s, standing %d %d %d %d", dw3::GuardFree() ? "everyone alone" : "two against two", dw3::GuardFighterStands(1),
         dw3::GuardFighterStands(2), dw3::GuardFighterStands(3), dw3::GuardFighterStands(4));
}

// [[hook]] at 0xAEC9C, a row's faces drawn, its BOSS and badge next (on_true 0xAEDA7, the next row): none for everyone alone
bool Dw3GuardPauseTags(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::GuardFree() || !Memory()) return false;
    ctx.ebx = R32(ctx.esp + 0x30);   // as 0xAED50 has it
    return true;
}

// [[hook]] at 0xAEDB5, both rows drawn: the players who have no place in them
void Dw3GuardPauseDraw(X86Context& ctx, uint8_t* base) {
    if (!dw3::GuardTeams() || !Memory()) return;
    const X86Context saved = ctx;
    const float fade = float(int32_t(R32(kFade))) / 128;
    const int slide = int(416 * (1 - std::sin((fade < 0 ? 0 : fade > 1 ? 1 : fade) * 1.5707964f)));   // as the rows (0x59120)
    const bool free = dw3::GuardFree();
    for (int n = free ? 0 : 2; n < 4; n++) {
        const Place& p = free ? kCorners[n] : kTeams[n - 2];
        const uint32_t side = uint32_t(n) & 1, slot = kSlots + side * kSlotSize;
        const uint32_t officer = n < 2 ? R32(slot + 0x58) : G<uint8_t>(slot + 0x75);
        const uint32_t costume = n < 2 ? G<uint8_t>(slot + 0x76) : dw3::WarriorCostume(side);
        const uint32_t mem = g_mem + (R32(kBuffer) * 4 + uint32_t(n)) * (kEntrySize + kPacketSize);
        const int dx = p.right ? slide : -slide;
        const int kos = !free ? -1 : int(n < 2 ? R32(kPlayerKos + side * kSlotSize) : dw3::FourViewsKos(side));
        // the name's colour: its team's as in the rows, or its badge's
        const uint32_t colour = free ? kNameColours[n] : side ? 1 : 3;
        if (officer < kEmpty) Face(ctx, base, mem, officer, costume, !dw3::GuardFighterStands(n + 1), colour, p.face_x + dx, p.face_y);
        Badge(ctx, mem + kEntrySize, n, p.badge_x + dx, p.badge_y, p.right, kos);
    }
    ctx = saved;
}

// [[hook]] at 0xAF4D5, a button prompt's box just set (0x80030; edi 0 Resume, 4 Exit): up into the free space between the
// clock and the lower row, whose left has players now. Side by side as the game has them; the longer words of the other
// languages would run into the frozen picture there: one over the other
void Dw3GuardPausePrompts(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::GuardTeams() || !Memory()) return;
    constexpr uint32_t kTextX = 0x40481C, kTextLeft = 0x406668, kTextRight = 0x404824, kTextY = 0x404834, kTextTop = 0x404838, kTextBottom = 0x404830;
    const bool stacked = dw3::ServedPack() != 0;
    const uint32_t up = !stacked ? 98 : ctx.edi ? 88 : 112;
    for (const uint32_t at : {kTextY, kTextTop, kTextBottom}) W32(at, R32(at) - up);
    if (!stacked || !ctx.edi) return;
    const uint32_t left = R32(kTextLeft) - uint32_t(G<int16_t>(0x1D6CAC));
    for (const uint32_t at : {kTextX, kTextLeft, kTextRight}) W32(at, R32(at) - left);
}
