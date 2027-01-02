// XL's BG item and BG weapon drops (stage 2 of XL's bodyguards; research in side-session-notes xl_bg_drops_research.md
// (XL) and xl_bg_drops_xbox.md (the Xbox)). With XL content on and XL's bodyguards deployed (a player whose unit fights
// with bodyguards), a random item box (code 0x18) or a random weapon box (code 0x16, and the 4th-weapon box that turns
// random) becomes a BG item / BG weapon: 30% of the boxes in Xtreme, 20% in Original (XL SLUS_206.17 0x152510 /
// 0x152870, one rand of 10). In battle XL shows the box's usual popup (0x1D4690 = the Xbox's 0x7E010): unchanged here.
// - BG item: the kind by XL's weights (0x1D0500 table 3: running totals 10 .. 81 of 81, so the Healing Scroll never
//   comes from a box), the level by XL's tiers (0x1D0820 with the BG levels) from the stage's row plus the picker's
//   combo bonus, 13 at most.
// - BG weapon (0x193EF0 with t0 = 0): the owner (P1, P2 when only P2 has bodyguards, else a coin), the tier from XL's
//   rows (0x285740), id = the owner's weapon type * 3 + min(tier, 2), XL's model, and 0-3 attributes (luck from the
//   picker, as XL) from XL's shuffled kinds with XL's levels (0x1D0670), at least one.
// The picked-up lists hold display stand-ins (the matching Xbox item; a 16-byte record with id 0x82 + the BG id and a
// marker in +0xC) so the Xbox's GET ITEM (0x7BA90) lists them, and its hooks here show XL's names and texts and grant
// as XL's results do (dbase 0x5AD4D0: new, higher level, or nothing; a BG weapon already owned goes to the Xbox's
// choose-again screen, as XL's 0x5AF3D0 offers the owned one against the new ones). Granted ones are saved in
// xl_items.bin (src/game/xl_bodyguards.cpp).
// GET ITEM runs as XL's (dbase 0x5ABA30 states 0x00-0x20): GET WEAPON, GET ITEM, then BODYGUARD WEAPON and BODYGUARD
// ITEM, each section with its own title slide and TOTAL / DISCARD. The Xbox's loop (0x7B3E0: weapons, then items) runs
// twice: first on the officers' weapons and items, then on the BG ones under XL's title (LINKDAT2 1478 #6), with XL's
// own pictures (LINKDAT2 2042 / 2043, from bg_equip_pics.bin).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "game/xl_bodyguards.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
bool XlNovice();   // src/game/xl_novice.cpp
bool GermanActive();   // src/game/lang_german.cpp
std::filesystem::path GermanDir();
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: a pack's copy, if any
}

namespace dw3 {
bool& XlMode();
void XlComboCounts(int p, int& perfects, int& greats);   // src/game/xl_combo.cpp
}  // namespace dw3
void XlItemsChanged();   // src/game/xl_items.cpp: xl_items.bin to be written
uint32_t XlBgEquipPicture(int i);   // src/game/xl_bg_page.cpp: bg_equip_pics.bin's picture i (0-15 weapons, 16-27 items)

namespace dw3 {
bool GermanList(uint32_t va, const char** list, int n);   // src/game/lang_german.cpp: the German XL disc's names
}
namespace {
namespace xb = dw3::xlbg;
using ::kernel::G;
using ::kernel::R32;

// ---- the Xbox ----
constexpr uint32_t kItemList = 0x4118A8, kItemCount = 0x411916;       // (item, level) x 6
constexpr uint32_t kWeaponList = 0x4118B4, kWeaponCount = 0x41191C;   // 16-byte records x 6
constexpr uint32_t kRank = 0x411926;                                  // the stage's drop row
constexpr uint32_t kFrames = 0x411798, kRand = 0x14F238, kPlayers = 0x4117B8, kPStride = 0x78;
constexpr uint32_t kCopyWeapons = 0x3F3618, kChooseIds = 0x3F3600;   // GET ITEM's copies
constexpr uint32_t kCopyItems = 0x3F37BC, kCopyWeaponCount = 0x3F37C8, kCopyItemCount = 0x3F37CC;
constexpr uint32_t kChooseCount = 0x3F35FC;                          // the choose-again groups
constexpr uint32_t kNewWeapons = 0x642000, kNewItems = 0x5B2300;   // weapons: .xlweap + 0x2000 (weapons_xbe.py)     // "new" flags (items: .xlitem + 0x300)
// pictures: the texture manager (0xEBFC0 pixels, 0xEC0C0 a CLUT, 0xEC1D0 free) as the picture builders 0x89AE0 /
// 0x89E60 use it, and the draw list's upload (0xE7390, as 0x89A90 / 0x89E00 send theirs)
constexpr uint32_t kTexMgr = 0x5A0D00, kAlloc = 0x8CC30, kFree = 0x8CC50, kPlaceOf = 0xD8340, kClutOf = 0xD8380,
                   kUploadPixels = 0xEBFC0, kUploadClut = 0xEC0C0, kFreeUpload = 0xEC1D0, kSend = 0xE7390,
                   kConvert = 0xD8B50, kBuffer = 0x5982A0, kLists = 0x456BC0;
constexpr uint32_t kTexOk = 0x53544558, kPalOk = 0x5350414C;   // +0x60 of an uploaded texture / CLUT ('TEXS' / 'SPAL')
constexpr uint32_t kPicMark = 0x100;   // a picture id here: XL's BG picture kPicMark + id / kind
// the BG title: converted past the results bank (0x7D600, linkdata 1267 at palette ids 0x18-0x1D) with a palette id
// no screen uses (the stock game's go to 0x22F; QUIT GAME's 256 colours take 0x280-0x283, the port's others 0x28D-)
constexpr uint32_t kTitlePalette = 0x284;
constexpr int kMax = 6;
constexpr uint8_t kBgId = 0xAD;   // a stand-in weapon's id: 0xAD + the BG id, XL's own numbering (weapons 0-170, 0xAB none, 0xAC)
constexpr uint32_t kMarker = 0x80000000u, kPool = 0x100;   // +0xC: BG, the owned record (else picked index n)

// ---- XL's tables (SLUS_206.17) ----
constexpr uint8_t kStandIn[10] = {3, 2, 4, 5, 6, 7, 0, 11, 12, 17};   // the Xbox item a BG kind is shown as
constexpr uint8_t kLevels[10] = {8, 8, 5, 5, 3, 3, 3, 3, 3, 0};       // 0x28A4B0 + k * 16 + 0xA
constexpr uint8_t kWeight[10] = {10, 20, 30, 40, 50, 60, 70, 71, 81, 82};   // + 9, running; the roll takes row 8's 81
constexpr uint8_t kTier[14][4] = {   // 0x28A550: the level tier by row
    {100, 0, 0, 0}, {100, 0, 0, 0}, {100, 0, 0, 0}, {95, 100, 0, 0}, {90, 100, 0, 0}, {75, 95, 100, 0},
    {60, 90, 100, 0}, {35, 75, 95, 100}, {20, 50, 85, 100}, {10, 25, 65, 100}, {5, 15, 50, 100}, {5, 15, 40, 100},
    {5, 15, 30, 100}, {0, 0, 0, 0}};
constexpr uint8_t kWeaponTier[14][5] = {   // 0x285740: the weapon tier by row
    {100, 0, 0, 0, 0}, {100, 0, 0, 0, 0}, {90, 100, 0, 0, 0}, {60, 100, 0, 0, 0}, {30, 90, 100, 0, 0},
    {20, 70, 100, 0, 0}, {15, 50, 100, 0, 0}, {10, 40, 100, 0, 0}, {10, 30, 100, 0, 0}, {10, 25, 100, 0, 0},
    {10, 20, 100, 0, 0}, {5, 15, 100, 0, 0}, {5, 10, 100, 0, 0}, {0, 0, 0, 0, 0}};
constexpr int8_t kAttrMax[36] = {2, 4, 4, 5, 2, 4, 4, 5, 2, 2, 4, 4, 2, 2, 4, 4, 1, 1, 2, 3,   // 0x28A590
                                 1, 1, 2, 3, 1, 1, 2, 3, 1, 1, 2, 3, 1, 1, 2, 3};
constexpr uint8_t kLuck[4] = {2, 12, 32, 100};   // gp-0x7E08: 3, 2, 1, 0 attributes
constexpr uint8_t kModel[15] = {0x00, 0x03, 0x36, 0x06, 0x30, 0x31, 0x08, 0x09, 0x48,
                                0xAB, 0xAB, 0xAB, 0xAC, 0xAC, 0xAC};   // 0x285730
constexpr uint8_t kAttack[15] = {8, 15, 20, 7, 15, 20, 7, 15, 20, 7, 15, 20, 8, 15, 20};   // 0x285370 + id*64 + 0x3B
const char* kItemNames[10] = {"BG Peacock Urn", "BG Dragon Amulet", "BG Tiger Amulet", "BG Tortoise Amulet",
                                    "Huang's Bow (BG)", "BG Shell Armor", "BG Speed Scroll", "BG Wind Scroll",
                                    "BG Elixir", "BG Healing Scroll"};   // 0x253020
[[maybe_unused]] const bool kItemNamesDe = dw3::GermanList(0x253020, kItemNames, 10);
const char* kWeaponNames[15] = {"Iron Sword", "Long Sword", "Elder Sword", "Spear", "Dragon Spear",
                                      "Crescent Blade", "Long Pike", "Heavenly Spear", "Tiger's Chin", "Iron Bow",
                                      "Steel Bow", "Gale Bow", "Iron Crossbow", "Steel Crossbow",
                                      "Wind Crossbow"};   // 0x253330
[[maybe_unused]] const bool kWeaponNamesDe = dw3::GermanList(0x253330, kWeaponNames, 15);
const char* kElixirText = "Musou Increases";   // 0x253050[8] (the Xbox's Elixir says "Musou Charge")
[[maybe_unused]] const bool kElixirTextDe = dw3::GermanList(0x253070, &kElixirText, 1);
const char* kHealText = "Bodyguard will heal self only once";   // 0x253050[9]
[[maybe_unused]] const bool kHealTextDe = dw3::GermanList(0x253074, &kHealText, 1);

struct State {
    uint16_t item_mask = 0;          // bit n: picked item n is a BG item
    uint8_t item[kMax][2] = {};      // its (kind, level)
    uint8_t weapon[kMax][24] = {};   // the BG weapons picked (index n in their stand-in's marker)
    int weapons = 0;
    int picker = 0;                  // the player picking up (0x7A1D0's record)
    // GET ITEM
    int draw_item = -1;              // the BG kind of the item shown, -1 none
    const uint8_t* draw_weapon = nullptr;   // the BG weapon record shown (0x7CC40), null none
    uint8_t orig[xb::kWeapons][24] = {};    // the owned BG weapons when GET ITEM began (choose again restores them)
    uint32_t cur = 0;                // guest stand-ins of the owned ones (the choose-again screen's "current")
    // XL's sections: pass 0 stock, 1 the officers' weapons and items, 2 the BG ones
    int pass = 0;
    int n_w = 0, n_i = 0, b_w = 0, b_i = 0;   // normal / BG weapons and items
    uint8_t bg_w[kMax][16] = {};              // the BG stand-ins, kept for pass 2
    uint8_t bg_i[kMax][2] = {};
    uint32_t title_guest = 0, title_next = 0, title_tex[2] = {};
    bool title_tried = false, title_ok = false;
} g;

struct Pic {   // a picture as the builders make one: pixels and CLUT, each a texture object (0x8CC30(0x10, 0x80))
    uint32_t tex = 0, pal = 0;
    bool ok = false;
};
Pic g_wpic[xb::kWeapons], g_ipic[10];   // XL's 2042 #0-14, 2043 #0-9, made for the BG drops of a GET ITEM

int R(X86Context& ctx, int n) {   // XL's (int)(n * rand01)
    return int(float(n) * float(::kernel::CallGuest(ctx, kRand, {}) & 0x7FFF) / 32768.0f);
}

uint32_t Str(const char* s) {   // a guest copy of a string, made once
    static std::unordered_map<std::string, uint32_t> made;
    auto it = made.find(s);
    if (it != made.end()) return it->second;
    size_t n = std::strlen(s) + 1;
    uint32_t a = mem::AllocSystem(uint32_t(n + 15) & ~15u, 16);
    if (a) std::memcpy(::kernel::HostPtr(a), s, n);
    made.emplace(s, a);
    return a;
}

bool GuestIs(uint32_t a, const char* s) {
    if (!a) return false;
    size_t n = std::strlen(s);
    return std::memcmp(::kernel::HostPtr(a), s, n + 1) == 0;
}

bool Guards(int p) { return xb::Fighting(p) && xb::Player(p)[0x76] != 0; }

// XL 0x152510 / 0x152870: XL's units with bodyguards out, then one rand of 10: 30% in Xtreme, 20% in Original (XL's
// test is gp-0x79C4, 0x1525E4 / 0x152918: the Xtreme flag, written from the main menu's XTREME / ORIGINAL at 0x157AF0 /
// 0x157E98 / 0x158034; an earlier reading took it for a 2-player flag)
bool Roll(X86Context& ctx) {
    if (!xb::System() || !xb::On() || !(Guards(0) || Guards(1))) return false;
    return R(ctx, 10) >= (dw3::XlXtreme() ? 7 : 8);
}

int TierOf(X86Context& ctx, int row) {   // XL 0x1D0820 / 0x1D0670's tier
    if (dw3::XlNovice()) row = std::max(row - 2, 0);   // Novice: 2 rows lower (XL 0x1D06B4 / 0x1D0838)
    int r = R(ctx, 100), t = 0;
    while (t < 4 && r >= kTier[row][t]) t++;
    return t;
}

// the picker's combo bonus to the item row (XL 0x1526E4..: (15 Perfects + 5 Greats) / max(seconds, 300))
int Bonus(int p) {
    int perfects = 0, greats = 0;
    dw3::XlComboCounts(p, perfects, greats);
    float seconds = std::max(float(R32(kFrames)) / 60.0f, 300.0f), v = float(15 * perfects + 5 * greats) / seconds;
    return v >= 0.13f ? 2 : v >= 0.06f ? 1 : 0;
}

// a BG weapon record shown as an Xbox one: kinds as their Xbox items, the id 0x82 + id, the marker
void StandIn(const uint8_t* r, uint32_t marker, uint32_t out) {
    for (uint32_t s = 0; s < 5; s++) {
        uint8_t k = r[2 * s];
        G<uint8_t>(out + 2 * s) = k < 10 ? kStandIn[k] : 0x19;
        G<uint8_t>(out + 2 * s + 1) = k < 10 ? r[2 * s + 1] : 0;
    }
    uint8_t m = r[0x0A];
    G<uint8_t>(out + 0xA) = m;   // XL's 0xAB / 0xAC soldier bow / crossbow are the Xbox's too (tools/xl/weapons_xbe.py)
    G<uint8_t>(out + 0xB) = uint8_t(kBgId + std::min<int>(r[0x0B], 14));
    ::kernel::W32(out + 0xC, kMarker | marker);
}

int BgId(uint32_t rec) { return G<uint8_t>(rec + 0xB) - kBgId; }

// the BG record a stand-in shows (null: not a BG one). A picked one is decoded from its stand-in, which holds the whole
// record (kinds as their Xbox items, levels, model, id; XL's records are zero past + 0xB): the picked-up list comes back
// from an interim save on a Continue, but g.weapon is the host's, empty in a new session or another battle's (a
// Continue after a restart showed and granted a zeroed record: "Iron Sword", id 0, in the Tiger's Chin slot)
const uint8_t* RecordOf(uint32_t rec) {
    if (G<uint8_t>(rec + 0xB) < kBgId || !(R32(rec + 0xC) & kMarker)) return nullptr;
    uint32_t m = R32(rec + 0xC);
    if (m & kPool) return g.orig[std::min<uint32_t>(m & 0xFF, 14)];
    uint32_t n = m & 0xFF;
    if (n >= kMax) return nullptr;
    uint8_t* r = g.weapon[n];
    std::memset(r, 0, 24);
    for (uint32_t s = 0; s < 5; s++) {
        uint8_t x = G<uint8_t>(rec + 2 * s), k = 0;
        while (k < 10 && kStandIn[k] != x) k++;
        r[2 * s] = k < 10 ? k : xb::kNoItem;
        r[2 * s + 1] = k < 10 ? G<uint8_t>(rec + 2 * s + 1) : 0;
    }
    r[0x0A] = G<uint8_t>(rec + 0xA);
    r[0x0B] = uint8_t(std::min(BgId(rec), 14));
    return r;
}

void WriteItem(int n, uint8_t kind, uint8_t level) {
    G<uint8_t>(kItemList + 2 * uint32_t(n)) = kStandIn[kind];
    G<uint8_t>(kItemList + 2 * uint32_t(n) + 1) = level;
    g.item_mask = uint16_t(g.item_mask | 1u << n);
    g.item[n][0] = kind, g.item[n][1] = level;
}

// XL 0x193EF0 with t0 = 0: a BG weapon for the picking unit (the owner's player and the tier for the log)
void MakeWeapon(X86Context& ctx, uint32_t unit, uint8_t* r, int& owner_out, int& tier_out) {
    int row = std::min<int>(G<uint8_t>(kRank), 13);
    int rt = R(ctx, 100), tier = 0;
    while (tier < 5 && rt >= kWeaponTier[row][tier]) tier++;
    int owner = 0;
    if (Guards(1)) owner = (!xb::Fighting(0) || xb::Player(0)[0x76] == 0) ? 1 : R(ctx, 2) & 1;
    int type = xb::Player(owner)[0x69] % 5, id = type * 3 + std::min(tier, 2);
    owner_out = owner, tier_out = tier;
    std::memset(r, 0, 24);
    for (int s = 0; s < 5; s++) r[2 * s] = xb::kNoItem;
    r[0x0A] = kModel[id], r[0x0B] = uint8_t(id);
    // the attributes: their count by luck (the picker's: the Seven Star Orb's mask 0x400 and its luck +0x28E)
    int n = 100;
    if (R32(unit + 0x280) & 0x400) n = 10000 / (int(G<int16_t>(unit + 0x28E)) + 100);
    int rl = R(ctx, n), a = 0;
    while (a < 4 && rl >= kLuck[a]) a++;
    int count = 3 - a;
    if (dw3::XlNovice()) count = std::max(count - 1, 0);   // Novice: one fewer (XL 0x194494)
    int kinds[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    for (int i = 8; i >= 2; i--) std::swap(kinds[i], kinds[R(ctx, i) % 9]);
    bool bow = type >= 3;
    auto allowed = [&](int k) { return bow ? (k != 2 && k != 7) : k != 4; };
    int slot = 0;
    if (count > 0) {
        for (int i = 0; i < count && i < 9 && slot < 5; i++) {
            int k = kinds[i];
            if (!allowed(k)) {
                count++;
                continue;
            }
            // XL 0x1D0670: v = rand of the kind's most at the tier (tier 4 reads the next kind's first: XL's own
            // reading, kept; the last kind's past the table takes its own last), + a bonus at tiers 2-3, level 5v (1 at 0)
            int t = TierOf(ctx, row), at = std::min(k * 4 + t, 35);
            int v = R(ctx, kAttrMax[at]);
            if (k < 2) v += t == 3 ? 2 : t == 2 ? 1 : 0;
            else if (k < 4) v += t == 3 ? 1 : 0;
            r[2 * slot] = uint8_t(k), r[2 * slot + 1] = uint8_t(v ? 5 * v : 1);
            slot++;
        }
    } else {
        for (int k : kinds)
            if (allowed(k)) {
                r[0] = uint8_t(k), r[1] = 1;
                break;
            }
    }
}

// the weapon box's random path, before 0xE7990 ([esp] rank, [esp + 4] unit, [esp + 8] entry, [esp + 0xC] hi)
bool WeaponBox(X86Context& ctx) {
    int n = int(G<int16_t>(kWeaponCount));
    if (n < 0 || n >= kMax || !Roll(ctx)) return false;
    uint32_t unit = R32(ctx.esp + 4), entry = R32(ctx.esp + 8);
    uint8_t* r = g.weapon[n];
    int owner = 0, tier = 0;
    MakeWeapon(ctx, unit, r, owner, tier);
    StandIn(r, uint32_t(n), entry);
    const uint8_t* pl = xb::Player(owner);
    LOGI("bodyguards: BG weapon %s (id %u) picked up for P%d unit %u, type %u, tier %d (%02X %u, %02X %u, %02X %u)",
         kWeaponNames[r[0x0B]], r[0x0B], owner + 1, pl[0x70], pl[0x69], tier, r[0], r[1], r[2], r[3], r[4], r[5]);
    return true;
}

// ---- GET ITEM's BG sections ----
void PicFree(X86Context& ctx, Pic& p) {
    uint32_t saved = ctx.ecx;
    for (uint32_t o : {p.tex, p.pal}) {
        if (!o) continue;
        ctx.ecx = kTexMgr;
        ::kernel::CallGuest(ctx, kFreeUpload, {o});
        ::kernel::CallGuest(ctx, kFree, {o});
    }
    ctx.ecx = saved;
    p = Pic{};
}

// as the builders: an 8-bit w x h picture of a TIM2 file (pixels at + 0x40, its 256-colour CLUT after them)
void PicMake(X86Context& ctx, Pic& p, int file, uint32_t w, uint32_t h) {
    if (p.ok) return;
    uint32_t f = XlBgEquipPicture(file);
    if (!f) return;
    p.tex = ::kernel::CallGuest(ctx, kAlloc, {0x10, 0x80});
    p.pal = ::kernel::CallGuest(ctx, kAlloc, {0x10, 0x80});
    if (!p.tex || !p.pal) {
        PicFree(ctx, p);
        return;
    }
    uint32_t saved = ctx.ecx;
    uint32_t place = ::kernel::CallGuest(ctx, kPlaceOf, {0});
    ctx.ecx = kTexMgr;
    ::kernel::CallGuest(ctx, kUploadPixels, {p.tex, place, 0x13, w, h, f + 0x40});
    uint32_t clut = ::kernel::CallGuest(ctx, kClutOf, {0});
    ctx.ecx = kTexMgr;
    ::kernel::CallGuest(ctx, kUploadClut, {p.pal, clut, 0, 0x10, 0x10, f + 0x40 + w * h});
    ctx.ecx = saved;
    p.ok = R32(p.tex + 0x60) == kTexOk && R32(p.pal + 0x60) == kPalOk;
    if (!p.ok) {
        LOGW("bodyguards: no room for XL's BG picture %d in GET ITEM, the stand-in's shown", file);
        PicFree(ctx, p);
    }
}

void PicSend(X86Context& ctx, const Pic& p) {   // as 0x89A90 / 0x89E00: the CLUT, then the pixels
    uint32_t list = kLists + (R32(kBuffer) << 5);
    ::kernel::CallGuest(ctx, kSend, {list, p.pal, 8, 0, 0, 0});
    ::kernel::CallGuest(ctx, kSend, {list, p.tex, 8, 0, 0, 0});
}

// XL's BG sections: the BG stand-ins into the copies (pass 2), the loop's section state cleared (loop: the hook is in
// the loop 0x7B3E0, its locals [esp + 0xC] the weapon, + 0x10 the item, + 0x18 / + 0x1C the skips)
void EnterPass2(X86Context& ctx, bool loop) {
    if (g.b_w) std::memcpy(::kernel::HostPtr(kCopyWeapons), g.bg_w, 16 * size_t(g.b_w));
    for (int j = 0; j < g.b_i; j++) {
        G<uint8_t>(kCopyItems + 2 * uint32_t(j)) = g.bg_i[j][0];
        G<uint8_t>(kCopyItems + 2 * uint32_t(j) + 1) = g.bg_i[j][1];
    }
    ::kernel::W32(kCopyWeaponCount, uint32_t(g.b_w));
    ::kernel::W32(kCopyItemCount, uint32_t(g.b_i));
    // the item hooks index the copies: BG item j is picked item n_i + j
    for (int j = 0; j < g.b_i; j++) g.item[j][0] = g.item[g.n_i + j][0], g.item[j][1] = g.item[g.n_i + j][1];
    g.item_mask = uint16_t(g.item_mask >> g.n_i);
    ::kernel::W32(kChooseCount, 0);
    // XL 0x5AC8C4 clears the new flags between sections (the review views' "new")
    std::memset(::kernel::HostPtr(kNewWeapons), 0, 0x100);
    std::memset(::kernel::HostPtr(kNewItems), 0, 25);
    if (loop)
        for (uint32_t o : {0xCu, 0x10u, 0x18u, 0x1Cu}) ::kernel::W32(ctx.esp + o, 0);
    g.pass = 2;
    LOGI("bodyguards: GET ITEM's BODYGUARD sections (%d weapons, %d items)", g.b_w, g.b_i);
}
}  // namespace

namespace dw3::xlbg {
// the picked-up BG items in an interim save (src/game/xl_bg_battle.cpp's block): the list holds only their stand-ins,
// so a Continue (in a new session, or after another battle) would grant them as the Xbox's items. Bytes: the mask (2),
// then (kind, level) x 6. The BG weapons need none: their stand-ins hold them (RecordOf)
void DropsSave(uint8_t* out) {
    out[0] = uint8_t(g.item_mask), out[1] = uint8_t(g.item_mask >> 8);
    std::memcpy(out + 2, g.item, sizeof(g.item));
}
void DropsRestore(const uint8_t* in) {
    g.item_mask = uint16_t((in[0] | in[1] << 8) & ((1u << kMax) - 1));
    std::memcpy(g.item, in + 2, sizeof(g.item));
    for (int i = 0; i < kMax; i++)
        if (g.item[i][0] >= 10) g.item_mask = uint16_t(g.item_mask & ~(1u << i));
    if (g.item_mask) LOGI("bodyguards: continue: BG items in the picked-up list restored (mask %02X)", g.item_mask);
}

bool AddPickedItem(uint8_t kind, uint8_t level) {
    int n = int(G<int16_t>(kItemCount));
    if (kind >= 10 || n < 0 || n >= kMax) return false;
    for (int i = 0; i < n; i++)
        if ((g.item_mask >> i & 1) && g.item[i][0] == kind) return false;
    WriteItem(n, kind, level);
    G<int16_t>(kItemCount) = int16_t(n + 1);
    LOGI("bodyguards: %s (level %u) in the picked-up items", kItemNames[kind], level);
    return true;
}
}  // namespace dw3::xlbg

// [[hook]] at 0x41B20, the battle's picked-up lists cleared (battle init): no BG ones
void Dw3XlBgDropsClear(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g.item_mask = 0;
}

namespace dw3 { void GuardPicks(uint32_t control, uint32_t code); }   // (guard_players.cpp)
namespace dw3 { int DropPicker() { return g.picker; } }   // (src/game/hutao.cpp)

// [[hook]] at 0x7A243, a drop reached by a player (0x7A1D0: control record edi, its player at + 0): the picker
void Dw3XlBgPicker(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.picker = int(R32(ctx.edi) & 1);
    dw3::GuardPicks(ctx.edi, ctx.edx & 0xFFFF);
}

// [[hook]] at 0x797C7, a random item box (0x797A0) about to pick its item (0xC7B10; [esp] row, [esp + 8] the entry):
// XL's BG item instead (on_true 0x797CC: the count raised, return)
bool Dw3XlBgItemBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    int n = int(G<int16_t>(kItemCount));
    if (n < 0 || n >= kMax || !Roll(ctx)) return false;
    int row = std::min(int(G<uint8_t>(kRank)) + Bonus(g.picker), 13);
    int r = R(ctx, kWeight[8]), k = 0;   // XL 0x1D0500 table 3
    while (k < 9 && r >= kWeight[k]) k++;
    uint8_t level = 0;
    if (kLevels[k]) level = uint8_t(kLevels[k] * TierOf(ctx, row) + R(ctx, kLevels[k]) + 1);   // XL 0x1D0820
    uint32_t entry = R32(ctx.esp + 8);
    n = int((entry - kItemList) / 2);
    WriteItem(n, uint8_t(k), level);
    LOGI("bodyguards: %s level %u picked up (row %d)", kItemNames[k], level, row);
    return true;
}

// [[hook]]s at 0x79713 (the weapon box, code 0x16) and 0x7978B (a 4th weapon's box already owned: random), before
// 0xE7990: XL's BG weapon instead (on_true 0x79718 / 0x79790: the count raised, return)
bool Dw3XlBgWeaponBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    return WeaponBox(ctx);
}

// ---- GET ITEM (0x7BA90) ----
// [[hook]] at 0x7A640, its set-up (before the lists are copied): XL lists the BG ones after the others (dbase 0x5ABA30:
// officer weapons, items, then BG weapons, BG items); here BG weapons after the weapons, BG items after the items.
// The owned BG weapons are noted for the choose-again screen.
void Dw3XlBgGetItemInit(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.draw_item = -1;
    g.draw_weapon = nullptr;
    g.pass = 0;
    g.title_ok = false;
    for (Pic& p : g_wpic) PicFree(ctx, p);   // (left by a GET ITEM that did not end through 0x7BB0E)
    for (Pic& p : g_ipic) PicFree(ctx, p);
    std::memcpy(g.orig, xb::D().weapons, sizeof(g.orig));
    if (!g.cur) g.cur = mem::AllocSystem(16 * xb::kWeapons, 16);
    if (g.cur)
        for (int id = 0; id < xb::kWeapons; id++) StandIn(g.orig[id], kPool | uint32_t(id), g.cur + 16 * uint32_t(id));
    if (!xb::System()) return;
    // items (a BG bit whose entry is not its kind's stand-in is another battle's: dropped)
    int n = std::clamp<int>(G<int16_t>(kItemCount), 0, kMax);
    g.item_mask = uint16_t(g.item_mask & ((1u << n) - 1));
    for (int i = 0; i < n; i++)
        if ((g.item_mask >> i & 1) && (g.item[i][0] >= 10 || G<uint8_t>(kItemList + 2 * i) != kStandIn[g.item[i][0]]))
            g.item_mask = uint16_t(g.item_mask & ~(1u << i));
    uint8_t e[kMax][2], bg[kMax][2];
    int order[kMax], k = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++)
            if (int((g.item_mask >> i) & 1) == pass) order[k++] = i;
    for (int i = 0; i < n; i++) {
        e[i][0] = G<uint8_t>(kItemList + 2 * i), e[i][1] = G<uint8_t>(kItemList + 2 * i + 1);
        bg[i][0] = g.item[i][0], bg[i][1] = g.item[i][1];
    }
    uint16_t mask = 0;
    for (int i = 0; i < n; i++) {
        int s = order[i];
        G<uint8_t>(kItemList + 2 * i) = e[s][0], G<uint8_t>(kItemList + 2 * i + 1) = e[s][1];
        g.item[i][0] = bg[s][0], g.item[i][1] = bg[s][1];
        if (g.item_mask >> s & 1) mask = uint16_t(mask | 1u << i);
    }
    g.item_mask = mask;
    // weapons (their stand-ins carry their own index)
    n = std::clamp<int>(G<int16_t>(kWeaponCount), 0, kMax);
    uint8_t w[kMax][16];
    std::memcpy(w, ::kernel::HostPtr(kWeaponList), 16 * size_t(n));
    k = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++)
            if ((RecordOf(kWeaponList + 16 * uint32_t(i)) != nullptr) == (pass == 1)) order[k++] = i;
    for (int i = 0; i < n; i++) std::memcpy(::kernel::HostPtr(kWeaponList + 16 * uint32_t(i)), w[order[i]], 16);
}

// [[hook]] at 0x7A600, an item's class (ecx = its index; on_true 0x7A63B, the ret with eax): a BG item against the
// owned BG items as XL's dbase 0x5AD4D0: 0 new, the Healing Scroll owned 3, a higher level 2, else 3 (nothing)
bool Dw3XlBgItemClass(X86Context& ctx, uint8_t* base) {
    (void)base;
    int i = int(ctx.ecx);
    if (i < 0 || i >= kMax || !(g.item_mask >> i & 1)) return false;
    int k = g.item[i][0] % 10;
    const uint8_t* owned = xb::D().items[k];
    ctx.eax = owned[0] >= xb::kNoItem ? 0 : k == 9 ? 3 : owned[1] < g.item[i][1] ? 2 : 3;
    return true;
}

// [[hook]] at 0x7A5E0, an item granted (ecx = its index; on_true 0x7A5FF, its ret): a BG item into the owned ones
// (slot = kind, XL 0x2B13A8 + k * 2)
bool Dw3XlBgItemGrant(X86Context& ctx, uint8_t* base) {
    (void)base;
    int i = int(ctx.ecx);
    if (i < 0 || i >= kMax || !(g.item_mask >> i & 1)) return false;
    int k = g.item[i][0] % 10;
    xb::D().items[k][0] = uint8_t(k), xb::D().items[k][1] = g.item[i][1];
    XlItemsChanged();
    LOGI("bodyguards: %s level %u now owned", kItemNames[k], g.item[i][1]);
    return true;
}

// [[hook]] at 0x7C380, the item shown ([esp + 4] its index): BG or not, for the draw hooks below
void Dw3XlBgItemShown(X86Context& ctx, uint8_t* base) {
    (void)base;
    int i = int(R32(ctx.esp + 4));
    g.draw_item = i >= 0 && i < kMax && (g.item_mask >> i & 1) ? g.item[i][0] % 10 : -1;
}

// [[hook]]s in the item box's fill (0x7D350): its name (0x7D426 ecx, 0x7D443 eax, 0x7D4A8 eax), its stat text
// (0x7D501 edx, 0x7D537 ecx) and its special text (0x7D58D eax): XL's names (0x253020) and texts (0x253050)
void Dw3XlBgItemNameEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_item >= 0) ctx.ecx = Str(kItemNames[g.draw_item]);
}
void Dw3XlBgItemNameEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_item >= 0) ctx.eax = Str(kItemNames[g.draw_item]);
}
void Dw3XlBgItemTextEdx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_item == 8) ctx.edx = Str(kElixirText);
}
void Dw3XlBgItemTextEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_item == 8) ctx.ecx = Str(kElixirText);
}
void Dw3XlBgItemSpecialText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_item == 9) ctx.eax = Str(kHealText);
}

// [[hook]] at 0x7B4C2, a weapon's "already have" test (edi = its index; on_true 0x7B4DE with ebx 1 owned / 0 new):
// a BG weapon against the owned BG weapons (XL: owned when that id's record holds an id < 15)
bool Dw3XlBgWeaponOwned(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t rec = kCopyWeapons + 16 * ctx.edi;
    if (!RecordOf(rec)) return false;
    int id = std::min(BgId(rec), 14);
    ctx.ebx = xb::D().weapons[id][0x0B] < xb::kWeapons ? 1 : 0;
    return true;
}

// [[hook]] at 0x7A5A0, a weapon granted (eax = its index in the copies: a new one, or the one taken on the choose-
// again screen; on_true 0x7A5D7, its ret): a BG weapon into the owned ones (XL 0x2B13C0 + id * 24)
bool Dw3XlBgWeaponGrant(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t rec = kCopyWeapons + 16 * ctx.eax;
    const uint8_t* r = RecordOf(rec);
    if (!r) return false;
    int id = std::min(BgId(rec), 14);
    std::memcpy(xb::D().weapons[id], r, 24);
    XlItemsChanged();
    LOGI("bodyguards: BG weapon %s now owned", kWeaponNames[id]);
    return true;
}

// [[hook]] at 0x7CBB1, the choose-again screen's list made (0x7CB90: the current one at eax = 0x264340 + id * 16,
// group ecx): a BG group's current is the owned BG weapon
void Dw3XlBgChooseCurrent(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = R32(kChooseIds + 4 * ctx.ecx);
    if (id >= kBgId && id < kBgId + xb::kWeapons && g.cur) ctx.eax = g.cur + 16 * (id - kBgId);
}

// [[hook]] at 0x7A9CD, the choice made (eax = the group's id, edx = 0x264340 + id * 16 about to be kept as the
// backup): a BG group's backup is its owned stand-in
void Dw3XlBgChooseBackup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax >= kBgId && ctx.eax < kBgId + xb::kWeapons && g.cur) ctx.edx = g.cur + 16 * (ctx.eax - kBgId);
}

// [[hook]] at 0x7A9FE, the current one kept: its new flag (0x3F3578 + id, 0x82 bytes) not for a BG id (on_true
// 0x7AA05)
bool Dw3XlBgChooseKeep(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.eax >= kBgId && ctx.eax < kBgId + xb::kWeapons;
}

// [[hook]] at 0x7B740, choose again (the backups back into 0x264340 + id * 16 = edx, group eax): a BG group's owned
// weapon back as it was (XL dbase: the backups restored)
void Dw3XlBgChooseRestore(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = R32(kChooseIds + 4 * ctx.eax);
    if (id < kBgId || id >= kBgId + xb::kWeapons || !g.cur) return;
    ctx.edx = g.cur + 16 * (id - kBgId);
    std::memcpy(xb::D().weapons[id - kBgId], g.orig[id - kBgId], 24);
}

// [[hook]] at 0x7CC48, the weapon box's fill (0x7CC40, record ebp; GET ITEM and the choose-again screen): BG or not
void Dw3XlBgWeaponShown(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.draw_weapon = xb::System() ? RecordOf(ctx.ebp) : nullptr;
}

// [[hook]] at 0x7CC94, its attack (cl, from the model's info): XL's BG weapon attack
void Dw3XlBgWeaponAttack(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon) ctx.ecx = (ctx.ecx & ~0xFFu) | kAttack[g.draw_weapon[0x0B] % 15];
}

// [[hook]] at 0x7CDE8, the 4th weapon's mark (ids 0x59 up; eax = the id): none on a BG one
void Dw3XlBgWeaponMark(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon) ctx.eax = 0;
}

// [[hook]]s at its name (0x7CE03 edx, 0x7CE18 ecx, 0x7CE71 edx): XL's BG weapon names (0x253330)
void Dw3XlBgWeaponNameEdx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon) ctx.edx = Str(kWeaponNames[g.draw_weapon[0x0B] % 15]);
}
void Dw3XlBgWeaponNameEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon) ctx.ecx = Str(kWeaponNames[g.draw_weapon[0x0B] % 15]);
}

// [[hook]]s at its attribute texts (0x7D13F eax, 0x7D187 ecx): the BG Elixir's is XL's "Musou Increases"
void Dw3XlBgWeaponAttrEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon && GuestIs(ctx.eax, "Musou Charge")) ctx.eax = Str(kElixirText);
}
void Dw3XlBgWeaponAttrEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.draw_weapon && GuestIs(ctx.ecx, "Musou Charge")) ctx.ecx = Str(kElixirText);
}

// [[hook]] at 0x89E06, a weapon picture (0x89E00, id edi; 0x82 shows picture 0x59): XL's BG weapon picture (kPicMark +
// id, from the hooks below) sent as 0x89E00 sends its own (on_true 0x89E5B: pop edi, pop esi, ret); else a BG stand-in's
// id (0x83 up) as 0x82, the "?"
bool Dw3XlBgWeaponPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi >= kPicMark && ctx.edi < kPicMark + xb::kWeapons) {
        const Pic& p = g_wpic[ctx.edi - kPicMark];
        if (p.ok) {
            PicSend(ctx, p);
            return true;
        }
        ctx.edi = 0xAB;   // the "?"
    }
    if (xb::System() && ctx.edi >= kBgId && ctx.edi < kBgId + xb::kWeapons) ctx.edi = 0xAB;
    return false;
}

// ---- XL's four sections (dbase 0x5ABA30): GET WEAPON, GET ITEM, BODYGUARD WEAPON, BODYGUARD ITEM ----
// [[hook]] at 0x7A6B3, GET ITEM's set-up with both lists copied (BG ones last, Dw3XlBgGetItemInit), before the counters
// are cleared and the pictures built: with BG drops the copies keep the officers' (pass 1) and the BG ones wait for
// pass 2; with only BG drops pass 2 starts at once (the loop's start, 0x7B41E, then opens on its weapons or items).
// XL's BG pictures are made here, those of this GET ITEM's BG drops (the choose-again screen's owned one has the
// same id)
void Dw3XlBgGetItemSplit(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.pass = 0;
    if (!xb::System()) return;
    int nw = std::clamp<int>(int(R32(kCopyWeaponCount)), 0, kMax);
    int ni = std::clamp<int>(int(R32(kCopyItemCount)), 0, kMax);
    int bw = 0, bi = 0;
    for (int i = 0; i < nw; i++)
        if (RecordOf(kCopyWeapons + 16 * uint32_t(i))) bw++;
    for (int i = 0; i < ni; i++)
        if (g.item_mask >> i & 1) bi++;
    if (!bw && !bi) return;
    g.n_w = nw - bw, g.n_i = ni - bi, g.b_w = bw, g.b_i = bi;
    std::memcpy(g.bg_w, ::kernel::HostPtr(kCopyWeapons + 16 * uint32_t(g.n_w)), 16 * size_t(bw));
    for (int j = 0; j < bi; j++) {
        g.bg_i[j][0] = G<uint8_t>(kCopyItems + 2 * uint32_t(g.n_i + j));
        g.bg_i[j][1] = G<uint8_t>(kCopyItems + 2 * uint32_t(g.n_i + j) + 1);
    }
    ::kernel::W32(kCopyWeaponCount, uint32_t(g.n_w));
    ::kernel::W32(kCopyItemCount, uint32_t(g.n_i));
    g.pass = 1;
    for (int j = 0; j < bw; j++) {
        int id = std::min(BgId(kCopyWeapons + 16 * uint32_t(g.n_w + j)), 14);
        PicMake(ctx, g_wpic[id], id, 192, 128);   // 2042 #id
    }
    for (int j = 0; j < bi; j++) {
        int k = g.item[g.n_i + j][0] % 10;
        PicMake(ctx, g_ipic[k], 16 + k, 160, 144);   // 2043 #k
    }
    LOGI("bodyguards: GET ITEM with %d / %d weapons and %d / %d items of the bodyguards", bw, nw, bi, ni);
    if (!g.n_w && !g.n_i) EnterPass2(ctx, false);
}

// [[hook]] at 0x7B7E2, the weapons' section done (state 7; ecx the next: 8 items, 0x10 none): pass 1 without items
// goes to the BG ones (on_true 0x7B7E4 with edi: 0 BG weapons, 8 BG items)
bool Dw3XlBgGetItemWeaponsDone(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass != 1 || ctx.ecx != 0x10) return false;
    EnterPass2(ctx, true);
    ctx.edi = g.b_w ? 0 : 8;
    return true;
}

// [[hook]] at 0x7BA3D, the items' section done (state 0xF, mov edi, 0x10): pass 1 goes to the BG ones (on_true 0x7BA42)
bool Dw3XlBgGetItemItemsDone(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass != 1) return false;
    EnterPass2(ctx, true);
    ctx.edi = g.b_w ? 0 : 8;
    return true;
}

// [[hook]] at 0x7D674, the results bank (0x7D600) converted ([esp + 0xC] its next texture place): with BG drops XL's
// BODYGUARD WEAPON / ITEM title (1478 #6, xl\runan\getitem_bg_title.tm2) past it, as the loader's own (0xD8410(.., 2))
void Dw3XlBgGetItemTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.title_ok = false;
    if (g.pass == 0) return;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g.title_tried = false, g.title_guest = 0;   // (a pack switched)
    if (!g.title_tried) {
        g.title_tried = true;
        // (German active: the pack's, the German XL disc's LEIBWACHE title; 日本語: the Japanese XL disc's)
        std::filesystem::path p = dw3::XlRunanFile("getitem_bg_title.tm2");
        std::ifstream f(p, std::ios::binary);
        std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4) != 0) {
            LOGW("bodyguards: getitem_bg_title.tm2 missing, GET ITEM's BG sections keep the GET WEAPON / ITEM title");
        } else {
            g.title_guest = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
            g.title_next = mem::AllocSystem(16, 16);
            if (g.title_guest) std::memcpy(::kernel::HostPtr(g.title_guest), d.data(), d.size());
        }
    }
    if (!g.title_guest || !g.title_next) return;
    uint32_t place = R32(ctx.esp + 0xC) & 0xFFFF;
    ::kernel::W32(g.title_next, 0);
    uint64_t t = ::kernel::CallGuest64(ctx, kConvert, {g.title_guest, place, g.title_next, kTitlePalette, 1});
    g.title_tex[0] = uint32_t(t), g.title_tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
    g.title_ok = true;
    static uint32_t logged = 0;
    if (logged != place) {
        logged = place;
        LOGI("bodyguards: GET ITEM's BG title at texture places %u-%u", place, R32(g.title_next) & 0xFFFF);
    }
}

// [[hook]] at 0x7BEBA, the title window sent (0x7BD50, packet esi; its title sprite at + 0x430, v = section * 64):
// pass 2's is XL's 1478 #6 (dbase 0x5B4040: TEX0 [0x5D0070], 320 wide at (16, 16)): the sprite's TEX0 (+ 0x60, from
// 0xC8F90 at + 0x50), u1 (+ 0x88), x1 (+ 0x90) and the region clamp's max u (+ 0x40)
void Dw3XlBgGetItemTitleDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass != 2 || !g.title_ok) return;
    uint32_t s = ctx.esi + 0x430;
    ::kernel::W32(s + 0x60, g.title_tex[0]);
    ::kernel::W32(s + 0x64, g.title_tex[1]);
    G<uint16_t>(s + 0x88) = uint16_t(320 * 16 + 8);
    G<uint16_t>(s + 0x90) = uint16_t((0x10 + 320) * 16);
    ::kernel::W32(s + 0x40, (R32(s + 0x40) & ~(0x3FFu << 14)) | (319u << 14));
}

// [[hook]] at 0x7D854, the weapon box's picture (edx, the id of its record 0x3FE654): a BG one's XL picture
void Dw3XlBgWeaponPicBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass != 2 || !RecordOf(0x3FE654)) return;
    int id = std::min(BgId(0x3FE654), 14);
    if (g_wpic[id].ok) ctx.edx = kPicMark + uint32_t(id);
}

// [[hook]] at 0x7DC38, the choose-again screen's picture (eax, the id of its first record 0x3F3800)
void Dw3XlBgWeaponPicChoose(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass != 2 || !RecordOf(0x3F3800)) return;
    int id = std::min(BgId(0x3F3800), 14);
    if (g_wpic[id].ok) ctx.eax = kPicMark + uint32_t(id);
}

// [[hook]] at 0x7D9D0, the item box's picture (edx, its item): a BG one's XL picture
void Dw3XlBgItemPicBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g.pass == 2 && g.draw_item >= 0 && g_ipic[g.draw_item].ok) ctx.edx = kPicMark + uint32_t(g.draw_item);
}

// [[hook]] at 0x89A98, an item picture (0x89A90, [esp + 0xC] the picture): XL's BG item picture sent as 0x89A90 sends
// its own (on_true 0x89AD4: pop edi, pop esi, ret)
bool Dw3XlBgItemPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t i = R32(ctx.esp + 0xC);
    if (i < kPicMark || i >= kPicMark + 10 || !g_ipic[i - kPicMark].ok) return false;
    PicSend(ctx, g_ipic[i - kPicMark]);
    return true;
}

// [[hook]] at 0x7BB0E, GET ITEM over (before the stock pictures are freed): XL's BG pictures freed, the sections done
void Dw3XlBgGetItemDone(X86Context& ctx, uint8_t* base) {
    (void)base;
    for (Pic& p : g_wpic) PicFree(ctx, p);
    for (Pic& p : g_ipic) PicFree(ctx, p);
    g.pass = 0;
    g.title_ok = false;
    g.draw_item = -1;
    g.draw_weapon = nullptr;
}
