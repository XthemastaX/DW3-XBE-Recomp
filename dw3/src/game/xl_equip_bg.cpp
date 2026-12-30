// XL's bodyguard info on Preparation > EQUIPMENT (and on the pause menu's Personal page, which the same draw serves).
// Research: notes\xl_equip_bg.md. With XL's bodyguards (src/game/xl_bodyguards.h), the summary's BODYGUARDS section
// shows XL's (SLUS_206.17 0x2008B0, the tail from 0x200F80) instead of the Xbox's ("2 Soldiers" / "Attack", or a Warrior
// bodyguard's name in font, 0x2BAD0 from 0x2C459):
// - XL's unit: the NUMBER / TYPE / ORDERS labels (bank B palette 0xA, 0xC0, 0x1B8.., 64 x 24 each) at (x + 8, 304 /
//   328 / 352) and beside them the deployed count (Player +0x77, "%d", font 0x10), the weapon type (+0x69, font 0xC; 9
//   and 8 further left for Crossbow) and the order (+0x6B: Attack, Defense, Support, Shield) at x + 0x50. The labels are
//   the Equipment packet's own: its init (0x2CA80) builds five row labels (GRADE, NUMBER, MODEL, TYPE, ORDERS at
//   +0x7580 + 0xA0 k) that its draw never places (they stay at (640, 448)); the type goes into its unused 8-letter slot
//   +0x8190, the count into the count's (+0x78A0), the order into the order's (+0x8810).
// - a Warrior bodyguard (Free Mode's WARRIOR BODYGUARD, src/game/xl_warrior.cpp): no labels or values; the officer's
//   face (64 x 80, drawn 48 x 60) at (x + 0x1C, 306) and name picture (0x7FC20 = XL 0x153180, colour 2) at (x + 0x10,
//   380), sent in a packet of ours after the page's (the face texture is one at a time: 0x894E0 sends it).
//   The Equipment tabs' BODYGUARDS label is greyed then (colour 0x20, XL 0x1F7B6C), as XL's page is locked
//   (src/game/xl_bg_page.cpp's error sound).
// XL content off, or the Xbox's own bodyguards (xl_bodyguards = Xbox, the Xbox's challenges): the Xbox panel untouched.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "common/settings_ui.h"
#include "core/log.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

int XlChallengeStage();   // src/game/xl_variant.cpp: the Xtreme challenge running, -1 none
namespace dw3 {
uint32_t ServedPack();                       // src/game/lang_german.cpp: 4 with 한국어's menus
const char* GermanFormat(const char* en);    // ... the pack's line for a port line, else en
}

namespace dw3 {
bool GermanList(uint32_t va, const char** list, int n);   // src/game/lang_german.cpp: the German XL disc's names
// this draw's bodyguard section is XL's (its unit or the Warrior bodyguard): the Japanese pack's Xbox rows not drawn
// over it (src/game/jp_names.cpp Dw3JpGuardValues; the user 30 Nov: both shown with 日本語)
bool g_xl_panel = false;
}
namespace {
namespace xb = dw3::xlbg;
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kPlayers = 0x4117B8, kPStride = 0x78;   // +0x64 active, +0x74 BG type (1 warrior), +0x75 officer
constexpr uint32_t kMode = 0x411928;                        // game mode (9, 10: the Xbox's challenges)
constexpr uint32_t kCharRows = 0x238778, kCharRowSize = 15; // byte 0 the name picture, byte 2 the face
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;
constexpr uint32_t kPacket = 0xC8B60, kSend = 0xE7390, kFontSetup = 0x80030, kText = 0x7F3F0, kName = 0x7FC20,
                   kFaceSend = 0x894E0;
constexpr uint32_t kZ = 0xFE00;
constexpr uint32_t kBlank = 0x1D299E;   // an empty string (the init's)
// the page's globals (0x2F830 fills them from player p)
constexpr uint32_t kShownType = 0x359C14, kShownOfficer = 0x34436C;
// the Equipment packet (0x5BC000 + buffer * 0xF5C0, [ebp - 0x24] in 0x2BAD0; [ebp - 0x14] the right panel's x)
constexpr uint32_t kFace = 0x9B0;                                   // the player's face sprite (0xA0)
constexpr uint32_t kLabelNumber = 0x7620, kLabelType = 0x7760, kLabelOrders = 0x7800;   // sprites (0xA0)
constexpr uint32_t kCountSlot = 0x78A0, kTypeSlot = 0x8190, kOrderSlot = 0x8810, kNameSlot = 0x9440;
constexpr int kCountMax = 11, kTypeMax = 8, kOrderMax = 7, kNameMax = 15;
// the Equipment tabs (0x23930 builds, 0x236D0 draws): tab t, buffer b at 0x2BB4D8 + b * 0x910 + t * 0x1220; its label
// sprite at +0x870 (colour +0x8E0)
constexpr uint32_t kTabs = 0x2BB4D8, kTabStride = 0x1220, kTabColour = 0x8E0;

const char* kTypes[5] = {"Sword", "Spear", "Pike", "Bow", "Crossbow"};   // XL 0x253370
[[maybe_unused]] const bool kTypesDe = dw3::GermanList(0x253370, kTypes, 5);
const char* kOrders[4] = {"Attack", "Defense", "Support", "Shield"};    // XL 0x253390
[[maybe_unused]] const bool kOrdersDe = dw3::GermanList(0x253390, kOrders, 4);

int g_player = 0;        // the page's player (0x2F830's)
bool g_warrior = false;  // this frame's panel shows the Warrior bodyguard (sent after the page's packet)
int g_officer = 0, g_x = 0;

struct Low {
    bool tried = false;
    uint32_t pk = 0;     // 2 buffers of kPkSize (the draw chain's 28-bit addresses: low user space)
    uint32_t str = 0;    // a string for the font calls
} g;
constexpr uint32_t kPkSize = 0x400;

bool Ready() {
    if (g.tried) return g.pk != 0;
    g.tried = true;
    uint32_t base = 0, size = 2 * kPkSize;
    uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + 2 * kPkSize > 0x10000000u) {
        LOGW("equipment: no low memory for XL's warrior face (%08X at %08X)", st, base);
        return false;
    }
    g.pk = base;
    g.str = mem::AllocSystem(64, 16);
    return true;
}

uint32_t Str(const char* s) {
    if (!g.str) g.str = mem::AllocSystem(64, 16);
    size_t n = std::strlen(s);
    if (n > 63) n = 63;
    std::memcpy(::kernel::HostPtr(g.str), s, n);
    G<char>(g.str + n) = 0;
    return g.str;
}

// XL's bodyguards take player p's battle (as src/game/xl_bg_battle.cpp's XlBgUnit)
bool XlUnit(int p) {
    if (!xb::On() || p < 0 || p > 1 || !G<uint8_t>(kPlayers + uint32_t(p) * kPStride + 0x64)) return false;
    if (XlChallengeStage() >= 0) return false;
    uint16_t mode = G<uint16_t>(kMode);
    return mode != 9 && mode != 10;
}
bool WarriorShown() { return xb::WarriorMode() && R32(kShownType) == 1 && R32(kShownOfficer) < 0x29; }

// a sprite's corners (+0x80, +0x90)
void Place(uint32_t sp, int x0, int y0, int x1, int y1) {
    G<uint16_t>(sp + 0x80) = uint16_t(x0 << 4), G<uint16_t>(sp + 0x82) = uint16_t(y0 << 4);
    G<uint16_t>(sp + 0x90) = uint16_t(x1 << 4), G<uint16_t>(sp + 0x92) = uint16_t(y1 << 4);
}
// the row labels: at XL's rows, or back where the init leaves them (640, 448: off the screen)
void Labels(uint32_t pk, int x) {
    const uint32_t at[3] = {kLabelNumber, kLabelType, kLabelOrders};
    for (int k = 0; k < 3; k++) {
        if (x < 0) Place(pk + at[k], 0x280, 0x1C0, 0x2C0, 0x1D8);
        else Place(pk + at[k], x + 8, 304 + 24 * k, x + 0x48, 328 + 24 * k);
    }
}
// menu font into a slot of the page's packet (`max` letters, padded with blanks), as the page's draw does
void SlotText(X86Context& ctx, uint32_t at, int max, int scale, int wrap, int x, int y, uint32_t str) {
    CallGuest(ctx, kFontSetup, {uint32_t(scale), 0x18, uint32_t(wrap), 0x18, uint32_t(x), uint32_t(y), kZ});
    CallGuest(ctx, kText, {at, 1, uint32_t(max), 1, str});
}
}  // namespace

namespace dw3 { int EquipPagePlayer() { return g_player; } }   // (src/game/hutao.cpp)

// [[hook]] at 0x2F844, the page refresh 0x2F830 (Equipment, Personal, the pause's order) with edi = its player
void Dw3XlEquipBgPlayer(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_player = int(ctx.edi & 1);
    xb::SyncSquad(g_player);   // (on Preparation only: the count shown is the battle's)
}

// [[hook]] at 0x2C470, the Equipment / Personal draw (0x2BAD0) with its BODYGUARDS header placed, before the Xbox's
// bodyguard text (count and kind, or the warrior's name; then the order): XL's (on_true 0x2C991, the face and send)
bool Dw3XlEquipBgPanel(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_warrior = false;
    dw3::g_xl_panel = false;
    if (!xb::System()) return false;
    uint32_t pk = R32(ctx.ebp - 0x24);
    int x = int(R32(ctx.ebp - 0x14));
    bool warrior = WarriorShown();
    if (!warrior && !XlUnit(g_player)) {
        Labels(pk, -1);
        return false;
    }
    SlotText(ctx, pk + kNameSlot, kNameMax, 0xC, 0x78, x, 0x1C0, kBlank);
    if (warrior) {
        Labels(pk, -1);
        SlotText(ctx, pk + kCountSlot, kCountMax, 0x10, 0x30, x, 0x1C0, kBlank);
        SlotText(ctx, pk + kTypeSlot, kTypeMax, 0xC, 0x78, x, 0x1C0, kBlank);
        SlotText(ctx, pk + kOrderSlot, kOrderMax, 0xC, 0x60, x, 0x1E0, kBlank);
        g_warrior = true;
        g_officer = int(R32(kShownOfficer));
        g_x = x;
        dw3::g_xl_panel = true;
        return true;
    }
    const uint8_t* pl = xb::Player(g_player);
    Labels(pk, x);
    char s[16];
    std::snprintf(s, sizeof s, "%d", int(pl[0x77]));
    // (한국어: the font's full-width digits, as the Korean disc: the Korean menus' formats.bin)
    const char* count = dw3::ServedPack() == 4 ? dw3::GermanFormat(s) : s;
    SlotText(ctx, pk + kCountSlot, kCountMax, 0x10, 0x30, x + 0x50, 0x130, Str(count));
    int type = pl[0x69] % 5;
    bool wide = type == 4;   // Crossbow: XL's smaller letters, 8 further left
    SlotText(ctx, pk + kTypeSlot, kTypeMax, wide ? 9 : 0xC, 0x78, x + (wide ? 0x48 : 0x50), 0x148, Str(kTypes[type]));
    SlotText(ctx, pk + kOrderSlot, kOrderMax, 0xC, 0x60, x + 0x50, 0x160, Str(kOrders[pl[0x6B] & 3]));
    dw3::g_xl_panel = true;
    return true;
}

// [[hook]] at 0x2C9BD, the same draw's epilogue, its packet sent: the Warrior bodyguard's face and name, in a packet of
// ours (the face picture is sent by 0x894E0 before the sprite that shows it; the page's own face is the player's)
void Dw3XlEquipBgFace(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_warrior || !Ready()) return;
    g_warrior = false;
    uint32_t buf = R32(kBuffer) & 1;
    uint32_t page = R32(ctx.ebp - 0x24);
    uint32_t start = g.pk + buf * kPkSize, at = start + 0x10;
    // the face: the page's face sprite (its picture's TEX0, 64 x 80), at XL's place and size (48 x 60)
    std::memcpy(::kernel::HostPtr(at), ::kernel::HostPtr(page + kFace), 0xA0);
    Place(at, g_x + 0x1C, 306, g_x + 0x4C, 366);
    at += 0xA0;
    // the name picture (its sprite and tags, 0xD0 for a name; measured as src/game/xl_options.cpp does)
    constexpr uint32_t kNameRoom = 0x200;
    std::memset(::kernel::HostPtr(at), 0, kNameRoom);
    uint32_t row = kCharRows + uint32_t(g_officer) * kCharRowSize;
    CallGuest(ctx, kName, {0, G<uint8_t>(row), 2, uint32_t(g_x + 0x10), 0x17C, kZ, 0x78, 0x18, at, 1});
    uint32_t used = 0;
    for (uint32_t q = 0; q < kNameRoom; q += 16)
        for (uint32_t j = 0; j < 16; j++)
            if (G<uint8_t>(at + q + j)) used = q + 16;
    at += used;
    uint32_t len = (at - start - 0x10) / 16;
    CallGuest(ctx, kPacket, {start, len});
    CallGuest(ctx, kFaceSend, {G<uint8_t>(row + 2), 0});
    CallGuest(ctx, kSend, {kLists + buf * 32, start, len + 1, 0, 0, 0});
}

// [[hook]] at 0x2385B, the Equipment tabs' draw (0x236D0) about to send a tab's packet (esi): with a Warrior bodyguard
// the BODYGUARDS tab's label greyed (XL 0x1F7B6C: colour 0x20; the page is locked), else the build's 0x80
void Dw3XlEquipBgTab(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t off = ctx.esi - kTabs;
    if (ctx.esi < kTabs || off / kTabStride != 2) return;
    uint32_t c = ctx.esi + kTabColour;
    uint8_t want = xb::WarriorMode() ? 0x20 : 0x80;
    if (G<uint8_t>(c) == want) return;
    if (want == 0x80 && G<uint8_t>(c) != 0x20) return;   // only undo our own grey
    G<uint8_t>(c) = G<uint8_t>(c + 1) = G<uint8_t>(c + 2) = want;
}
