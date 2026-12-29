// More Free Mode battles, by Gate Captain: his PS2 Xtreme Legends cheat ("More Free Mode Battles"), ported. The three
// Musou Mode-only battles of the base game (Mountain Bandit Campaign, Rogue Fortress, Pirate Attack; maps 20-22, one
// side each, slots 43-45) in Free Mode's stage list, each with its own card (stage select bank 1270, pictures 32-34).
// tools\mods\more_free_battles.py makes the same changes in default.xbe for a real Xbox.
//
// - The stage list (0xD07A0) shows a map when one of its slots is unlocked (0x87AD0 -> 0xBA320: byte 0x264B60 + slot).
//   The unlock pass (0xBA350) never unlocks maps 20-22, so slots 43-45 count as unlocked here.
// - "Proper unit": the unit setup (0x34500) runs Musou Mode's case for these slots (0x33980, which renumbers the
//   generic officers by troop type) in place of Free Mode's (0x33FD0). The PS2 cheat made all of Free Mode Musou Mode
//   (game mode 4) for it; here Free Mode stays Free Mode (mode 7), so its pause screen, interim saves, introductions
//   and loading screen are Free Mode's.
// - The side label of maps 20-22 on the stage select (0x265968, three forces per map) is 1, Allied Forces.
// - The slot force function (0x86520) gives slots 43-45 the player's kingdom, and a character it has none for falls to
//   0x865C4; the cheat makes that Allied Forces (1).
// - Fu Xi and Nu Wa (characters 39, 40) read past the troop table (0x238200) and crash the game on these maps; the
//   cheat gives them troop type 3.
#include <cstdint>

#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
}
int XlVariantBase(uint32_t slot);   // src/game/xl_variant.cpp: the stock slot a variant slot runs as, -1 none

namespace dw3 {

namespace {

bool g_on = true;

constexpr uint32_t kMusou = 4, kFree = 7;
constexpr uint32_t kSideForces = 0x265968, kTroops = 0x238200;
constexpr uint32_t kFirstSlot = 43, kLastSlot = 45;

struct Byte {
    uint32_t va;
    uint8_t on, stock;
    bool label;  // a side label: XL mode's overlay puts XL's own armies there (tools\xl\port_musou_battles.py)
};
constexpr Byte kBytes[] = {
    {kSideForces + 20 * 3, 1, 0, true},  // Mountain Bandit Campaign: Allied Forces
    {kSideForces + 21 * 3, 1, 0, true},  // Rogue Fortress
    {kSideForces + 22 * 3, 1, 0, true},  // Pirate Attack
    {kTroops + 39, 3, 7, false},         // Fu Xi's troops
    {kTroops + 40, 3, 7, false},         // Nu Wa's troops
};

}  // namespace

bool& FreeBattles() { return g_on; }

}  // namespace dw3

// [[hook]] at 0x85BBD, Free Mode's start, just after it stores game mode 7: the tables
void Dw3FreeBattlesEnter(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    for (const auto& b : dw3::kBytes) {
        if (b.label && dw3::XlXtreme()) continue;
        ::kernel::G<uint8_t>(b.va) = dw3::g_on ? b.on : b.stock;
    }
    if (dw3::g_on) LOGI("more Free Mode battles: on");
}

// [[hook]] at 0x34534, the unit setup's choice by game mode (ax; esi = the slot): Free Mode runs Musou Mode's case
// for slots 43-45
void Dw3FreeBattlesUnits(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_on || (ctx.eax & 0xFFFF) != dw3::kFree) return;
    if (ctx.esi < dw3::kFirstSlot || ctx.esi > dw3::kLastSlot) return;
    ctx.eax = (ctx.eax & ~0xFFFFu) | dw3::kMusou;
}

namespace dw3 {
int XlFreeSlotOpen(uint32_t slot);   // src/game/xl_musou.cpp
}
// [[hook]] at 0xBA320, a slot's unlocked check (slot at [esp + 4]): slots 43-45 are (on_true "ret")
bool Dw3FreeBattlesSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t slot = ::kernel::R32(ctx.esp + 4);
    // XL content: XTREME's stages by their own unlocks, the Musou-only battles (XL 95-97) included, as XL lists them
    // once their courses reach them; ORIGINAL's base stages all open, its Musou-only battles this mod's (src/game/xl_musou.cpp)
    if (int r = dw3::XlFreeSlotOpen(slot); r >= 0) {
        ctx.eax = uint32_t(r);
        return true;
    }
    // a side past the Xbox's slots (XL's Hu Lao Gate third side, slot 57; src/game/xl_variant.cpp) has no unlock byte
    // of its own (0x264B60 + slot holds the stock slots'): it is open when the slot it runs as (57: the coalition's
    // side, slot 2) is
    if (int b = XlVariantBase(slot); b >= 0) {
        ctx.eax = ::kernel::G<uint8_t>(0x264B60 + uint32_t(b)) ? 1 : 0;
        return true;
    }
    if (!dw3::g_on) return false;
    if (slot < dw3::kFirstSlot || slot > dw3::kLastSlot) return false;
    ctx.eax = 1;
    return true;
}

// [[hook]] at 0x865C4, the slot force function's fall-through for slots 43-45: Allied Forces (on_true "ret")
bool Dw3FreeBattlesForce(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_on) return false;
    ctx.eax = 1;
    return true;
}
