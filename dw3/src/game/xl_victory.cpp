// The battle's end with XL stages (XL mode on). At a battle's start (0x8BF80) the game lists the officers it watches
// (0x5870D0, 4 bytes each: side, unit, character, done; 13 entries): the player's commander, then every enemy unit
// that is a named character (character < 0x29) or a commander (rank 2), skipping one whose character an entry already
// has (0x8C0F0). Each frame (0x8C950) a listed commander's entry checks whether the enemy's first three units are all
// down (victory), and is retired when its own commander falls first. So a commander left off the list can't end the
// battle once the listed ones are gone.
// - Slot 4 (the base game's Surprise Attack, Sun Jian's side) also lists the player's second unit (0x8C03D). With XL's
//   Surprise Attack in slot 4 that is Yan Liang, whose generic character (51) Liu Biao shares, so Liu Biao was left
//   off: killing Sun Jian first and then Liu Biao never ended the battle. In XL mode slot 4 is XL's stage, so the
//   base game's extra entry goes.
// - Commanders are listed even when their character is already there, so a stage whose commanders share a generic
//   character ends as XL's does.
#include <cstdint>
#include <cstring>
#include <iterator>

#include "core/log.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();         // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
void XlApplyShiHuan();   // src/game/xl_shi_huan.cpp
void XlChiBiFleetStart(X86Context& ctx, bool fresh);   // src/game/xl_chi_bi.cpp
}

namespace {
constexpr uint32_t kSlot = 0x4117A4, kSurpriseAttack = 4;
bool g_restored = false;   // the next check pass runs the commander relist (Dw3XlVictoryRelist)
bool g_fresh = false;      // a battle just started (not from an interim save): XL's start-of-battle groups
uint32_t XlStage();        // below
constexpr uint32_t kList = 0x5870D0, kEntries = 12, kEnemy = 0x39CEB0, kUnitBytes = 0x48, kUnits = 255;
constexpr uint32_t kCharacters = 0x23877A;
}

// [[hook]] at 0x8C03D, slot 4's extra watched unit: skipped in XL mode (on_true 0x8C0B3)
bool Dw3XlVictoryExtra(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::XlXtreme() && ::kernel::G<uint8_t>(kSlot) == kSurpriseAttack;
}

// [[hook]] at 0x8C0FE, an enemy unit ([edi]) whose character was looked up among the eax entries (ecx = where it was
// found, eax if not): a commander is listed anyway. And the list's first check pass also runs the commander relist
// below (Dw3XlVictoryRelist), as after an interim save: Cheng Du's Zhuge Liang (a second commander) was missing from
// the live entries of a fresh battle and his defeat scene came only after a reload (user, 2026-11-08; GUESS why: the
// relist's and the retirement's log lines will say)
void Dw3XlVictoryCommander(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return;
    uint32_t record = ::kernel::R32(ctx.edi);
    if (::kernel::G<uint8_t>(record + 0x12) == 2) ctx.ecx = ctx.eax;
    g_restored = true;
    g_fresh = true;
}

// [[hook]] at 0x83594, He Fei Castle's setup (0x83580, map 18): al = (slot != 39) goes to [0x40B6D4]. XL (0x22EEE8)
// gives 0 for its 39 and 91, 1 otherwise; XL's 91 runs as slot 40 and 90 as 39 here, so on an XL stage XL's rule
void Dw3XlHeFeiCastle(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t xl = XlStage();
    if (!xl) return;
    ctx.eax = (ctx.eax & ~0xFFu) | (xl == 91 ? 0u : 1u);
}

// ---- XL stages: XL mode's own rules (XL's watched list, 0x220E60 / 0x222190) ----
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
int XlVariantSlot();                // src/game/xl_variant.cpp

namespace {
// the XL slot the battle runs (an XL stage in XTREME), or 0
uint32_t XlStage() {
    if (!dw3::XlXtreme()) return 0;
    int v = XlVariantSlot();
    uint32_t s = v >= 0 ? uint32_t(v) : ::kernel::G<uint8_t>(kSlot);
    uint32_t x = XlSlotOf(s);
    return x >= 56 ? x : 0;
}

// 0x401F0: the unit (battle table entry) is down: gone from the field, and not a unit of kind 1, 2 or 4
bool Down(uint32_t u) {
    uint8_t cl = ::kernel::G<uint8_t>(u + 0x39);
    if (cl < 0x4A) {
        uint32_t p = ::kernel::R32(::kernel::R32(0x3743C8) + 48u * cl);
        if (p && !::kernel::G<uint8_t>(p + 0x24A)) return false;
    } else if (!::kernel::G<uint8_t>(u + 0x3D)) {
        return false;
    }
    uint8_t kind = ::kernel::G<uint8_t>(::kernel::R32(u) + 0x15);
    return kind != 1 && kind != 2 && kind != 4;
}

// a side's commander check (0x8C98B / 0x8C9CF: the first 3 units, all down or not commanders): XL mode checks the first
// 4 (XL 0x220EA8, s0 = 4), which matters where the 4th is a commander too (Ru Nan's Yellow Turban side, Hu Lao Gate's
// coalition: with 3, the battle ended with one of the leaders XL names still up). 3 when all are down (the stock then
// compares edi with 3), else 0
uint32_t Commanders(uint32_t side_table) {
    uint32_t i = 0;
    for (; i < 4; i++) {
        uint32_t u = side_table + kUnitBytes * i;
        if (Down(u)) continue;
        if (::kernel::G<uint8_t>(::kernel::R32(u) + 0x12) == 2) break;
    }
    return i == 4 ? 3 : 0;
}
}  // namespace

// [[hook]] at 0x8C9B5, the player side's commander check done (edi = units looked at, 3 = all down)
void Dw3XlCommandersOwn(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlStage()) ctx.edi = Commanders(0x3986F8);
}

// [[hook]] at 0x8C9F3, the enemy side's commander check done
void Dw3XlCommandersEnemy(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (XlStage()) ctx.edi = Commanders(kEnemy);
}

// [[hook]] at 0x8C290, a watched officer defeated: the scene to play (eax = the officer's battle table entry, edi =
// where the script number goes; returns eax 1 with a script, 0 for the generic defeat, 0x8C200). The Xbox picks by map
// (map 9: Pang Tong -> script 3, Liu Zhang -> 5; ...), the base game's scenes. XL in XL mode picks by its own slot only
// (XL 0x2221A4-0x222300) and never by the map, so on an XL stage the base map's case played one of the XL version's
// own scenes (Cheng Du: Pang Tong's defeat played the traitors' punishment, the XL map file's script 3). XL's cases:
// 63 Zhuge Liang -> 1; 66 officer 9 with character 12 played -> 7; 67 officer 0xC -> 8, 0x18 -> 0x19, with character
// 9 played; 86 Meng Huo with character 27 played -> 8; 95 officer 0xF8 -> 1. "Played": 0x860F0(character, the player
// credited with the kill, 2 = either), as XL's 0x15BFE0 with gp-0x6D28. on_true "ret"
bool Dw3XlDefeatScene(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t xl = XlStage();
    if (!xl) return false;
    uint32_t obj = ctx.eax, out = ctx.edi;
    uint32_t officer = ::kernel::G<uint16_t>(::kernel::R32(obj) + 0xA);
    uint32_t who = ::kernel::G<uint8_t>(obj + 0x45);
    if (who > 2) who = 2;
    auto played = [&](uint32_t ch) { return ::kernel::CallGuest(ctx, 0x860F0, {ch, who}) != 0; };
    int script = -1;
    if (xl == 63 && officer == 0xA) script = 1;
    else if (xl == 66 && officer == 9 && played(0xC)) script = 7;
    else if (xl == 67 && officer == 0xC && played(9)) script = 8;
    else if (xl == 67 && officer == 0x18 && played(9)) script = 0x19;
    else if (xl == 86 && officer == 0x23 && played(0x1B)) script = 8;
    else if (xl == 95 && officer == 0xF8) script = 1;
    if (script >= 0) ::kernel::W32(out, uint32_t(script));
    LOGI("watched list: XL %u officer %u (side %u unit %u) defeated%s: %s", xl, officer, ::kernel::G<uint8_t>(obj + 0x34),
         ::kernel::G<uint8_t>(obj + 0x35), who == 2 ? " (no player credited)" : "",
         script >= 0 ? "XL's scene" : "the generic defeat");
    ctx.eax = script >= 0 ? 1 : 0;
    ctx.edi = out;
    return true;
}

// ---- Guan Du, Yuan Shao's side (XL 65): Cao Cao hides in a depot (XL 0x175E68) ----
// Action 9 (0xC4CB0 -> 0xC6450(side, unit, kind)) brings out the units led by (side, unit) whose record +0x15 is the
// kind. XL's own (0x175D90...) has a case for 65: side 1's unit 0 (Cao Cao, a commander) with kind 1 (XL 65's event
// 21: a player or one of Yuan Shao's first 8 units reached the castle's south-west end, area (5000-18999, 5000-18999))
// moves him into a depot instead: from the battle's variant ([0x4117A8], XL 0x334910) on, the first of depots 1-4
// whose cb2 group (opened by events 23-26 when its guard falls; the open mask [0x452CD0], XL gp-0x7948) is still
// shut; his record becomes side 1's record 230 + that depot (230 if all are open; records 230-233 are Cao Cao at the
// four depots, (625, 75), (665, 485), (725, 725), (365, 665)), spawned (+0x10 7), a commander (+0x12 2), kind 2;
// the unit is set up there from it (XL's inlined copy of 0xC24B0) and hidden: no squad (+0x39 0x4A), troops and
// life 0, gone (+0x3D 1), the group's appear time (+0x228) far off. Kind 2 is never counted as defeated (0x401F0).
// Events 27-34 (him in a depot's area with Yuan Shao or a player) then run action 9 with kind 2: for a hidden Cao
// Cao XL first gives back his life and troops from the record (XL 0x17637C) so the stock appear (0xC63B0) shows him.
// The Xbox's action 9 has none of this: he stayed where he was.
namespace {
constexpr uint32_t kRecBytes = 32, kRecords1 = 0x396718, kGroupMask = 0x452CD0, kVariant = 0x4117A8;
}

// [[hook]] at 0xC6450, action 9's worker (side [esp + 4], unit [esp + 8], kind [esp + 0xC]; on_true "ret")
bool Dw3XlCaoCaoHides(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t side = ::kernel::R32(ctx.esp + 4), unit = ::kernel::R32(ctx.esp + 8), kind = ::kernel::R32(ctx.esp + 12);
    if (side != 1 || unit != 0 || XlStage() != 65) return false;
    uint32_t entry = kEnemy, rec = ::kernel::R32(entry);
    if (!rec || ::kernel::G<uint8_t>(rec + 0x11) != 0 || ::kernel::G<uint8_t>(rec + 0x12) != 2) return false;
    if (kind != 1) {
        if (::kernel::G<uint8_t>(entry + 0x3D)) {   // hidden: life and troops back from the record (XL 0x17637C)
            ::kernel::G<uint16_t>(entry + 0x2E) = ::kernel::G<uint16_t>(rec + 8);
            ::kernel::G<uint8_t>(entry + 0x2A) = ::kernel::G<uint8_t>(rec + 0x10);
            LOGI("cao cao: XL 65, action 9 kind %u: he comes out at (%.0f, %.0f)", kind,
                 ::kernel::G<float>(entry + 4), ::kernel::G<float>(entry + 8));
        }
        return false;   // the stock appear
    }
    uint32_t mask = ::kernel::R32(kGroupMask), v = ::kernel::G<uint8_t>(kVariant), depot = 4;
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t k = (v + i) & 3;
        if (!((mask >> ((k + 1) & 31)) & 1)) {
            depot = k;
            break;
        }
    }
    uint32_t src = kRecords1 + kRecBytes * (230 + (depot < 4 ? depot : 0));
    for (uint32_t i = 0; i < kRecBytes; i += 4) ::kernel::W32(rec + i, ::kernel::R32(src + i));
    ::kernel::G<uint8_t>(rec + 0x10) = 7;
    ::kernel::G<uint8_t>(rec + 0x12) = 2;
    ::kernel::G<uint8_t>(rec + 0x15) = 2;
    uint32_t esi = ctx.esi;
    ctx.esi = entry;
    ::kernel::CallGuest(ctx, 0xC24B0, {});   // the unit from its record (esi = the entry)
    ctx.esi = esi;
    ::kernel::G<uint8_t>(entry + 0x39) = 0x4A;
    ::kernel::G<uint8_t>(entry + 0x2A) = 0;
    ::kernel::G<uint16_t>(entry + 0x2E) = 0;
    ::kernel::G<uint8_t>(entry + 0x3D) = 1;
    ::kernel::G<uint8_t>(entry + 0x38) = 0xFF;
    uint32_t group = ::kernel::G<uint8_t>(entry + 0x3E);
    ::kernel::W32(0x40E3C0 + (group + side * 12) * 0x240, 0x57E40);
    LOGI("cao cao: XL 65, action 9 kind 1: he hides in depot %u (record %u, variant %u, open groups %08X) at (%.0f, "
         "%.0f)", depot < 4 ? depot + 1 : 0, 230 + (depot < 4 ? depot : 0), v, mask, ::kernel::G<float>(entry + 4),
         ::kernel::G<float>(entry + 8));
    return true;
}

// ---- per-slot unit fixes (XL 0x2204A0; the Xbox's 0x33010) ----
// In Musou and Free Mode the unit setup (0x34500) calls 0x33010(slot edx, ebx = [0x4117A7], eax = [0x4117A8]) for the
// base slots' fixes (slot 10: one of four hidden records 230-233 in place of 230; 6 / 7, 12-24: officers swapped by the
// player's character, 0x32FC0). XL's 0x2204A0 has these for its base slots and, for its own, only 64 (below), 67
// (Diao Chan's drop, done at the spawn: src/game/xl_weapon_unlocks.cpp) and 96 (in the unit file). On an XL stage the
// Xbox's case for the base slot ran on XL's units (Wan Castle as slot 6, Guan Du as 10, ...), so it is skipped and XL's
// own runs. Records: side 0 at 0x394738, side 1 at 0x396718, 32 bytes each (XL 0x2FB4E0 / 0x2FD4C0).
namespace {
constexpr uint32_t kRecords0 = 0x394738, kRecordBytes = 32;
}

// [[hook]] at 0x34528, the call of 0x33010 (on_true 0x3452D: skipped)
bool Dw3XlUnitFixes(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::XlApplyShiHuan();   // Shi Huan's model (src/game/xl_shi_huan.cpp), every battle
    uint32_t xl = XlStage();
    if (!xl) return false;
    if (xl == 64 && ::kernel::CallGuest(ctx, 0x860F0, {0x11, 2}) == 0) {
        // Guan Du, Dong Zhuo's side, Dong Zhuo not played (XL 0x220548): his record 0 becomes one of the four records
        // 230-233 by the battle's variant [0x4117A8] (Dong Zhuo at another place), spawned at the start (+0x10 = 7),
        // a commander (+0x12 = 2), kind 2 (+0x15: not counted among the defeated, 0x401F0)
        uint32_t v = ::kernel::G<uint8_t>(0x4117A8), src = kRecords0 + kRecordBytes * (230 + v);
        for (uint32_t i = 0; i < kRecordBytes; i += 4) ::kernel::W32(kRecords0 + i, ::kernel::R32(src + i));
        ::kernel::G<uint8_t>(kRecords0 + 0x10) = 7;
        ::kernel::G<uint8_t>(kRecords0 + 0x12) = 2;
        ::kernel::G<uint8_t>(kRecords0 + 0x15) = 2;
        LOGI("unit fixes: XL 64 (Guan Du): Dong Zhuo from record %u (variant %u)", 230 + v, v);
    }
    return true;
}

// ---- officer encounters (XL 0x2217F0) ----
// The battle's second list (0x5870A0: the enemy's named officers and commanders, built at 0x8BF80) is checked each frame
// (0x8C870, XL 0x220EB4): the first time a player of the other side comes near a listed officer (0x8C800 -> 0x73A80,
// XL 0x1495F0; [0x423850] = that player), 0x8C480 queues the meeting: action 4 with a map script for the slot's cases,
// else action 5 with 0 (the generic "officer appears"). The Xbox's 0x8C480 has the base slots' cases (by slot 2-44); XL's
// 0x2217F0 has its own, by XL slot, so on an XL stage the base slot's cases applied and XL's scenes never played (You
// Ting: Zhu Rong meeting Da Qiao, who takes an arrow). XL's cases for its slots (XL 0x221CD0-0x222090; "Ch" = a player's
// character, 0x860F0(Ch, that player) as XL's 0x15BFE0(Ch, gp-0x6D28)): officer -> script
namespace {
struct Meeting {
    uint8_t xl_slot, character;   // the XL slot, the meeting player's character
    uint16_t officer;
    int8_t script;                // -1: no meeting queued at all
};
constexpr Meeting kMeetings[] = {
    {58, 0xC, 1, -1},       // Hu Lao Gate (Dong Zhuo's): Lu Bu meets Guan Yu once XL event 9 fired: nothing (below)
    {60, 0x24, 9, 5},       // Hu Lao Gate (Nanman): Zhu Rong meets Diao Chan
    {62, 0xC, 1, 2},        // Wan Castle: Lu Bu meets Guan Yu
    {62, 0xC, 2, 3},        //             and Zhang Fei
    {66, 0xC, 0x1F, 0xA},   // Diao Chan's Escape (Lu Bu's): not ported yet
    {66, 0xC, 0x19, 0x12}, {66, 0xC, 5, 0xE}, {66, 0xC, 4, 0x16}, {66, 0xC, 1, 0x17}, {66, 0xC, 2, 0xF},
    {66, 0xC, 0x16, 0x10}, {66, 0xC, 9, 5},
    {67, 9, 0x18, 0xB},     // Diao Chan's Escape (Diao Chan's): not ported yet
    {67, 9, 8, 0x13}, {67, 9, 3, 0xC}, {67, 9, 0x1D, 0x14}, {67, 9, 0, 0xD}, {67, 9, 0x14, 0x15}, {67, 9, 0x16, 0x11},
    {67, 9, 0xC, 5},
    {72, 0xC, 0x11, 8},     // Chi Bi (Lu Bu's): Lu Bu or Diao Chan meets Dong Zhuo
    {72, 9, 0x11, 9},
    {73, 0x11, 0xC, 8},     // Chi Bi (Dong Zhuo's): Dong Zhuo meets Lu Bu, or Diao Chan
    {73, 0x11, 9, 9},
    {75, 0x24, 0x1E, 6},    // Chi Bi (Zhu Rong's): not ported yet
    {77, 0x11, 0x13, 2},    // Tong Gate: Dong Zhuo meets Ma Chao
    {87, 0x23, 0xA, 5},     // Nanman Campaign (Meng Huo's): not ported yet
    {89, 0x24, 0x25, 1},    // You Ting: Zhu Rong meets Da Qiao
    // 90 (He Fei Castle, Lu Bu meets Sun Ce, XL 0x222090) depends on positions: not ported (the stage isn't either)
};
constexpr uint32_t kMeetingPlayer = 0x423850, kEventFired = 0x587720;
}  // namespace

// [[hook]] at 0x8C480, a listed officer met (esi = the officer's battle table entry): on an XL stage XL's cases
// (on_true "ret": 0x8C480 returns nothing its callers use)
bool Dw3XlMeeting(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t xl = XlStage();
    if (!xl) return false;
    uint32_t obj = ctx.esi, officer = ::kernel::G<uint16_t>(::kernel::R32(obj) + 0xA);
    uint32_t player = ::kernel::R32(kMeetingPlayer);
    int script = -2;   // -2: none of XL's cases, the generic meeting
    for (const Meeting& m : kMeetings) {
        if (m.xl_slot != xl || m.officer != officer) continue;
        if (::kernel::CallGuest(ctx, 0x860F0, {m.character, player}) == 0) continue;
        // Hu Lao Gate, Dong Zhuo's side: Lu Bu meeting Guan Yu queues nothing once XL's event 9 fired (XL 0x221CF8:
        // its flag 0x3650B0 + 9, the Xbox's 0x587720 + 9); before that, the generic meeting
        if (xl == 58 && !::kernel::G<uint8_t>(kEventFired + 9)) continue;
        script = m.script;
        break;
    }
    uint32_t side = ::kernel::G<uint8_t>(obj + 0x34), unit = ::kernel::G<uint8_t>(obj + 0x35);
    if (script != -1) {
        uint32_t type = script >= 0 ? 4 : 5, param = script >= 0 ? uint32_t(script) : 0;
        ::kernel::CallGuest(ctx, 0xC6D40, {type, param, side, unit, 0, 1});
    }
    LOGI("officer met: XL %u, player %u meets officer %u (side %u unit %u): %s", xl, player + 1, officer, side, unit,
         script >= 0 ? "XL's scene" : script == -1 ? "nothing (XL)" : "the generic meeting");
    if (script >= 0) LOGI("officer met:   action 4, map script %d", script);
    return true;
}

// [[hook]] at 0x8C8B8, the meeting pass (0x8C870) about to test a watched entry's character (al): Meng Huo's (0x23)
// and Zhang Jiao's (0x1B) entries scan the enemy's first 7 / 5 units for a player nearby instead of the listed unit
// (the base game's Nanman Campaign has Meng Huo's decoys in side 1 units 1-6, Zhang Jiao's illusions likewise) and
// meet the unit found. XL in XL mode (0x220E9C: gp-0x79C4 set) skips both scans and checks the listed unit itself. On
// XL 86 the Meng Huo scan met Dailai Dongzhu (side 1 unit 6) as Meng Huo's entry: the generic encounter of a generic
// officer, whose encounter text (op 18, 0x60240) found no line for his class and took entry 0 of XL's map-15 list,
// Zhuge Liang's name and lines; and Meng Huo's own entry was spent. On an XL stage al = 0: the listed unit's path
void Dw3XlMeetingDecoys(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = ctx.eax & 0xFF;
    if ((c != 0x23 && c != 0x1B) || !XlStage()) return;
    ctx.eax &= ~0xFFu;
}

// [[hook]] at 0x8CA2A, a watched entry retired (ebx = its done byte, esi = the officer's battle table entry): log
void Dw3XlVictoryRetired(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return;
    uint32_t obj = ctx.esi;
    LOGI("watched list: entry %u retired: side %u unit %u officer %u rank %u, credited %u", (ctx.ebx - 0x5870D3) / 4,
         ::kernel::G<uint8_t>(obj + 0x34), ::kernel::G<uint8_t>(obj + 0x35),
         ::kernel::G<uint16_t>(::kernel::R32(obj) + 0xA), ::kernel::G<uint8_t>(::kernel::R32(obj) + 0x12),
         ::kernel::G<uint8_t>(obj + 0x45));
}

// Interim saves keep the watched list (0x5870A0-0x587267, restored at 0xBB140), so a save made before the fixes above
// comes back without the commanders they add. After a restore, the next check pass (0x8C943) puts every enemy
// commander missing from the list into a retired entry (retired ones are never read again; entry 12 is left alone,
// as its last bytes are other data at 0x587100).

// [[hook]] at 0xBB153, the watched lists just restored from an interim save
void Dw3XlVictoryRestored(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::XlApplyShiHuan();
    // what the save brought back: the watched entries (live / retired) and the queued actions (0x587100, 24 bytes
    // each, count [0x58785E]; type +0x14: 4 a map script, 5 the generic meeting / defeat), all kept as saved
    uint32_t live = 0, retired = 0;
    for (uint32_t e = 0; e < kEntries; e++) {
        uint32_t a = kList + 4 * e;
        if (::kernel::G<uint8_t>(a + 3)) retired++;
        else live++;
    }
    int16_t queued = ::kernel::G<int16_t>(0x58785E);
    LOGI("continue: watched list %u live, %u retired; %d queued actions kept", live, retired, queued);
    for (int16_t q = 0; q < queued && q < 64; q++) {
        uint32_t a = 0x587100 + 24u * uint32_t(q);
        LOGI("continue:   queued action %u (%u, %u, %u, %u)", ::kernel::R32(a + 0x14), ::kernel::R32(a),
             ::kernel::R32(a + 4), ::kernel::R32(a + 8), ::kernel::R32(a + 0xC));
    }
    if (dw3::XlXtreme()) g_restored = true;
    g_fresh = false;   // the save has the battle's opened groups
}

// [[hook]] at 0x8C943, the watched list's check pass begins
void Dw3XlVictoryRelist(X86Context& ctx, uint8_t* base) {
    (void)base;
    // Not ported (GUESS-level, left out): XL's battle start (XL 0x146154) also turns some stages' gate groups per slot:
    // 56 / 57 group 7 (0x167AE0, the event action's open), 91 group 3 (72 / 73's groups 1 and 2, the Chi Bi fleet, and
    // 63's groups 2 and 3 are done below)
    // (0x167A10: the group's gates swung by +-0.0087 over 180 frames, the group shown, no mask bit). Whether that opens
    // or closes them depends on the gates' start pose in the cb2 (63's events open groups 2 and 3 themselves later), so
    // it needs XL running to check; doing it wrong would break the stages already confirmed (63, Ru Nan).
    // Chi Bi, Lu Bu's and Dong Zhuo's sides (XL 72 / 73 over slots 16 / 17): the fleet, xl_chi_bi.cpp
    if ((g_fresh || g_restored) && dw3::XlXtreme()) {
        dw3::XlChiBiFleetStart(ctx, g_fresh);
        // XL 63 (Meng Huo's side of Nanman, Wu's territory, slot 8): XL's battle start (0x14618C) swings groups 2 and 3
        // a quarter turn too, with no mask bit. Its gates turn about their middle, so the cb2 pose and a half turn are
        // both shut and a quarter turn is open: the start leaves them open, and the events' open (0x167AE0: the mask bit,
        // the Xbox's own quarter turn animated) shuts them behind Zhuge Liang. Without the start the events opened them
        // (user 2026-11-13). A continue's 0x932F0 turns the gates of groups with the mask bit from the cb2 pose a quarter
        // turn; ours adds one more either way: open before the event, shut after it.
        if (XlStage() == 63) {
            X86Context saved = ctx;
            int swung = 0;
            for (uint32_t gate = ::kernel::R32(0x452CF4), n = 0; gate && n < 256; gate = ::kernel::R32(gate + 0x44), n++) {
                uint8_t group = ::kernel::G<uint8_t>(gate + 0x4C), dir = ::kernel::G<uint8_t>(gate + 0x4D);
                if ((group != 2 && group != 3) || dir > 1) continue;
                ctx.ebx = gate;
                ctx.eax = 1;
                ctx.ecx = 0xB4;
                ::kernel::CallGuest(ctx, 0x929F0, {dir == 0 ? 0x3C0EFA35u : 0xBC0EFA35u, 1});
                swung++;
            }
            ctx = saved;
            LOGI("xl 63: groups 2 and 3's %d gates a quarter turn (%s, mask %08X)", swung, g_fresh ? "battle start" : "continue",
                 ::kernel::R32(0x452CD0));
        }
    }
    g_fresh = false;
    if (!g_restored) return;
    g_restored = false;
    if (!dw3::XlXtreme()) return;
    // The meeting list (0x5870A0, 12 entries: side, unit, character, met) is in the save too. Builds before the decoy
    // fix (Dw3XlMeetingDecoys, 0x8C8B8) spent Meng Huo's entry on XL 86 when a player came near Dailai Dongzhu (side 1
    // unit 6), and saves made since carry it spent, so his encounter never comes (user, dw3_179). On XL 86 a restored
    // Meng Huo entry marked met while he is still up is opened again (GUESS-level cost: one met legitimately before the
    // save plays once more)
    if (XlStage() == 86) {
        for (uint32_t e = 0; e < kEntries; e++) {
            uint32_t a = 0x5870A0 + 4 * e;
            if (::kernel::G<uint8_t>(a + 2) != 0x23 || !::kernel::G<uint8_t>(a + 3)) continue;
            uint32_t side = ::kernel::G<uint8_t>(a), unit = ::kernel::G<uint8_t>(a + 1);
            if (side != 1 || unit >= kUnits) continue;
            uint32_t entry = kEnemy + kUnitBytes * unit;
            if (!::kernel::R32(entry) || Down(entry)) continue;
            ::kernel::G<uint8_t>(a + 3) = 0;
            LOGI("officer met: XL 86, the restored meeting entry %u of Meng Huo (side 1 unit %u) was spent: opened again",
                 e, unit);
        }
    }
    for (uint32_t u = 0; u < kUnits; u++) {
        uint32_t record = ::kernel::R32(kEnemy + kUnitBytes * u);
        if (!record || !::kernel::G<uint8_t>(record + 0x10) || ::kernel::G<uint8_t>(record + 0x12) != 2) continue;
        // listed = in any entry, live or retired: a retired entry is a defeat already handled (its scene played or
        // queued; the queue is in the save too, 0x587100). Counting live entries only put a defeated commander back
        // live after every Continue, so his defeat scene came again each time (user, dw3_218: officer 10 of XL 87 four
        // times). And one already down is never put back (his defeat is past; a scene the save queued plays from the
        // restored queue)
        bool listed = false;
        for (uint32_t e = 0; e < kEntries && !listed; e++) {
            uint32_t a = kList + 4 * e;
            listed = ::kernel::G<uint8_t>(a) == 1 && ::kernel::G<uint8_t>(a + 1) == u;
        }
        if (listed || Down(kEnemy + kUnitBytes * u)) continue;
        for (uint32_t e = 0; e < kEntries; e++) {
            uint32_t a = kList + 4 * e;
            if (!::kernel::G<uint8_t>(a + 3)) continue;
            if (::kernel::G<uint8_t>(a) <= 1 && ::kernel::G<uint8_t>(a + 1) < kUnits &&
                ::kernel::R32(0x3986F8 + 0x47B8 * ::kernel::G<uint8_t>(a) + kUnitBytes * ::kernel::G<uint8_t>(a + 1)) &&
                !Down(0x3986F8 + 0x47B8 * ::kernel::G<uint8_t>(a) + kUnitBytes * ::kernel::G<uint8_t>(a + 1)) &&
                ::kernel::G<uint8_t>(a + 2) != 0)
                continue;   // a retired entry of an officer still up (retired by his commander's fall): kept
            uint16_t officer = ::kernel::G<uint16_t>(record + 0xA);
            ::kernel::G<uint8_t>(a) = 1;
            ::kernel::G<uint8_t>(a + 1) = uint8_t(u);
            ::kernel::G<uint8_t>(a + 2) = ::kernel::G<uint8_t>(kCharacters + 15 * officer);
            ::kernel::G<uint8_t>(a + 3) = 0;
            LOGI("watched list: enemy commander %u (officer %u), up and on no entry, put back in entry %u", u, officer,
                 e);
            break;
        }
    }
}

// [[hook]] at 0x8C21F, Musou Mode: does meeting / defeating this officer (ecx = its character, < 0x29) play a scene?
// The Xbox reads a mask per (player's kingdom * 4 + side, map) from 0x23A0F8, which has rows for Wei, Wu and Shu only;
// XL's seven are kingdoms 3-6, whose rows run into other data (Yuan Shao's Hu Lao Gate: Dong Zhuo's defeat played a
// scene with an event motion the player has no bank for, and crashed). XL in XL mode (0x222564) reads a mask per slot
// instead (SLUS 0x28E1B0, one bit per character): here for XL's stages in XTREME (on_true 0x8C282: eax = the answer)
bool Dw3XlMusouSceneMask(X86Context& ctx, uint8_t* base) {
    (void)base;
    static constexpr uint64_t kMask[42] = {   // XL 56-97
        0x8020c80e, 0, 0x480e, 0x400000, 0x1200, 0x2180008000, 0x4007, 0, 0x20000428, 0x1060082a,       // 56-65
        0x82400000, 0, 0x6, 0x2, 0x20044006, 0x400, 0x1000100, 0, 0x4c84b, 0x40000000,               // 66-75
        0x4400, 0x80004, 0x3000100, 0, 0, 0x3010180, 0x104401, 0x100001, 0x400, 0x2000480,           // 76-85
        0x1800000400, 0x86400, 0x50e00038, 0x6100002080, 0x3000000, 0xc00, 0, 0x6, 0, 0,             // 86-95
        0x10, 0x4002000140};                                                                         // 96-97
    uint32_t x = XlStage();
    if (!x) return false;
    ctx.eax = uint32_t((kMask[x - 56] >> (ctx.ecx & 63)) & 1);
    return true;
}

// [[hook]] at 0xC29B5, event condition type 7's "unit in area" (eax = the unit's battle table entry; on_true 0xC29BC:
// the area test without the "gone from the field" one): XL's Guan Du (64 / 65, XL 0x2259D8) tests a commander
// (record +0x12 = 2) of kind 1 or 2 by his cell even while he is hidden, so Cao Cao hidden in a depot (above) is found
// there by events 27-34 when a player reaches it; the Xbox's test said no for any unit gone (+0x3D), so he never came
bool Dw3XlHiddenInArea(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t x = XlStage();
    if (x != 64 && x != 65) return false;
    uint32_t rec = ::kernel::R32(ctx.eax);
    if (!rec || ::kernel::G<uint8_t>(rec + 0x12) != 2) return false;
    uint8_t kind = ::kernel::G<uint8_t>(rec + 0x15);
    return kind == 1 || kind == 2;
}

// [[hook]] at 0x3453A, Musou Mode's per-slot unit setup about to run (0x33980(slot eax = esi): the base stories'
// officer swaps per slot, e.g. Fan Castle's slot 25 puts Sun Ce over side 1 unit 4; on_true 0x34551: pop esi, ret):
// on an XL stage the base slot's swaps ran on XL's units (XL 81, Yuan Shao's course: Gan Ning became Sun Ce, whose
// meeting scene then crashed), so it is skipped as 0x33010 is (above). The Musou-only battles (slots 43-45: XL 95-97)
// keep it: it puts the player's own character in side 0's first record there
bool Dw3XlMusouUnitSetup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!XlStage()) return false;
    uint32_t slot = ctx.esi;
    return slot < 43 || slot > 45;
}

// ---- XL's officer titles in the encounter scenes (XL 0x1304A0, strings at 0x24FEC0; user 2026-11-13) ----
// The title over a met officer is the stage text's line 8 * k + 7 for the officer's place k in the stage's character
// list (Xbox 0x603D0 -> 0x60350; XL the same at 0x130728). XL mode first checks 11 (stage, character) pairs and draws
// its own string for them, with the same flag and draw calls (0x552B0(1) / 0x551A0 = XL's 0x1C1BD0 / 0x1C1C00).
// [[hook]] at 0x603D0 (the function's entry; [0x3C08F4] = the met officer's character): on_true "ret"
bool Dw3XlOfficerTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    struct Title {
        uint8_t stage, character;
        const char* text;
    };
    static const Title kTitles[] = {
        {57, 0x0B, "King of Wei   Cao Cao"},
        {71, 0x01, "Shu Front General   Guan Yu"},
        {71, 0x02, "Shu Right General   Zhang Fei"},
        {71, 0x0A, "Shu Prime Minister   Zhuge Liang"},
        {70, 0x0E, "Allied Forces General   Liu Bei"},
        {71, 0x0E, "Shu Emperor   Liu Bei"},
        {74, 0x03, "Cao Cao's General   Xiahou Dun"},
        {75, 0x03, "Cao Cao's Cavalier General   Xiahou Dun"},
        {75, 0x0B, "King of Wei   Cao Cao"},
        {75, 0x16, "Wei Front General   Zhang Liao"},
        {85, 0x0A, "Wu Strategist   Zhuge Liang"},
    };
    static uint32_t guest[std::size(kTitles)] = {};
    uint32_t stage = XlStage();
    if (!stage) return false;
    uint8_t character = ::kernel::G<uint8_t>(0x3C08F4);
    for (size_t i = 0; i < std::size(kTitles); i++) {
        if (kTitles[i].stage != stage || kTitles[i].character != character) continue;
        if (!guest[i]) {
            size_t n = std::strlen(kTitles[i].text) + 1;
            guest[i] = mem::AllocSystem(uint32_t((n + 15) & ~15u), 16);
            std::memcpy(::kernel::HostPtr(guest[i]), kTitles[i].text, n);
        }
        constexpr uint32_t kFlags = 0x3C08C8;
        if (::kernel::R32(kFlags) & 2) {
            ::kernel::W32(kFlags, ::kernel::R32(kFlags) & ~2u);
            ::kernel::CallGuest(ctx, 0x552B0, {1});
        }
        ::kernel::CallGuest(ctx, 0x551A0, {guest[i]});
        ::kernel::W32(kFlags, ::kernel::R32(kFlags) | 2u);
        LOGI("xl titles: XL %u, character %u: \"%s\"", stage, character, kTitles[i].text);
        return true;
    }
    return false;
}
