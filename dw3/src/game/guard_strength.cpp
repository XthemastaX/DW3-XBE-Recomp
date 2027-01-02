// Bodyguards as strong as their player (a mod, 25 Dec 2026), and those a controller plays beat the enemy's commander.
//
// A hit (0x150B0: attacker [ebp + 8], target esi) asks 0x14BA0 for its strength, (attack +0x25A / defence +0x25B) squared,
// and at 0.5 or less it staggers no one (0x1585A). The enemy officers' defence is made from player 1's attack (0xC67A0,
// times 1 to 1.6 by difficulty and rank), so players come out just above that and a bodyguard with a little less just
// below: his weapon's attack bonus is only given to players (0xE77CB). For the length of that question he has it, and
// no less attack and defence than his player. What else the hit code gives players alone he gets too: whole damage on
// officers (0x14C9F halves it), and less damage while little life is left (0x15262).
// His mark as no player (+0x242) stays: far more than hits hangs on it.
//
// An enemy commander (+0x242 = 2 on side 1) keeps 100 life against everyone but the players (0x15432). A bodyguard played
// by a person counts as one there, with this mod or without.
#include <algorithm>
#include <cstdint>
#include <iterator>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();                // guard_players.cpp
bool GuardSteered(uint32_t unit);
uint32_t GuardWeapon(uint32_t unit); // guard_npc.cpp
bool GuardPartner(uint32_t unit);    // guard_versus.cpp: of a team in Versus Mode, all of them as its players
uint32_t g_guard_strength = 0;       // 0 off, 1 those a controller plays, 2 the Warrior bodyguards always
uint32_t& GuardStrength() { return g_guard_strength; }
}

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kPlayers = 0x411808, kPlayerStride = 0x78, kWarrior = 0x24;   // +0x24: with a Warrior bodyguard
constexpr uint32_t kMode = 0x411928, kVersus = 9;
constexpr uint32_t kAttack = 0x25A, kDefence = 0x25B;   // +0x25C, +0x25E the first's for other hits, +0x25D, +0x25F the second's
constexpr uint32_t kStatMost = 250;

bool Bodyguard(uint32_t u) {
    return u && G<uint8_t>(u + 0x242) == 1 && uint8_t(G<uint8_t>(u + 0x248) - 0x48) < 2 && G<uint16_t>(kMode) != kVersus;
}
bool Played(uint32_t u) { return dw3::GuardPlayers() && Bodyguard(u) && dw3::GuardSteered(u); }
bool Strong(uint32_t u) {
    if (!dw3::g_guard_strength || !Bodyguard(u)) return false;
    if (Played(u)) return true;
    return dw3::g_guard_strength == 2 && G<uint8_t>(kPlayers + (G<uint8_t>(u + 0x248) - 0x48u) * kPlayerStride + kWarrior) == 1;
}

// the attack a player gets with the unit's weapon (0xE7780)
uint32_t WeaponBonus(uint32_t u) {
    uint32_t w = dw3::GuardWeapon(u);
    if (w == 0xFF) return 0;
    const uint32_t soldiers = R32(0x24B77) == 0x64000B ? 0xAB : 0x82;   // their bow and crossbow, after XL's 5th weapons or not
    if (w >= soldiers) return G<uint8_t>(0x268188 + (w - soldiers) * 0x38 + 0x33);
    if (w >= 0x59) w = G<uint8_t>(0x268C0A + (w - 0x59) * 0x10);
    return w < 0x59 ? G<uint8_t>(0x266E10 + w * 0x38 + 0x33) : 0;
}

struct Lent {   // three stats of a unit, for one question
    uint32_t at = 0;
    uint8_t was[3] = {};
    void Raise(uint32_t unit, uint32_t stat, uint32_t bonus) {
        const uint32_t player = R32(kPlayers + (G<uint8_t>(unit + 0x248) - 0x48u) * kPlayerStride);
        const uint32_t own = G<uint8_t>(unit + stat);
        const uint32_t to = std::max(std::min(own + bonus, kStatMost), player ? uint32_t(G<uint8_t>(player + stat)) : 0u);
        if (!own || to <= own) return;
        at = unit + stat;
        for (uint32_t i = 0; i < 3; i++) {
            uint8_t& s = G<uint8_t>(at + i * 2);
            was[i] = s;
            s = uint8_t(std::max<uint32_t>(s, std::min(s * to / own, kStatMost)));
        }
    }
    void Back() {
        if (!at) return;
        for (uint32_t i = 0; i < 3; i++) G<uint8_t>(at + i * 2) = was[i];
        at = 0;
    }
} g_attack, g_defence;
}  // namespace

// [[hook]]s at 0x151FC, before a hit's 0x14BA0 (attacker edi, target esi), and 0x15201, after it
void Dw3GuardStrengthLend(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_strength) return;
    if (Strong(ctx.edi)) {
        const uint32_t own = G<uint8_t>(ctx.edi + kAttack);
        g_attack.Raise(ctx.edi, kAttack, WeaponBonus(ctx.edi));
        static uint32_t told[4] = {};
        static uint32_t next = 0;
        if (std::find(std::begin(told), std::end(told), ctx.edi) == std::end(told)) {
            told[next++ % 4] = ctx.edi;
            LOGI("bodyguard strength: %08X hits with attack %u for %u (weapon +%u), target's defence %u", ctx.edi,
                 uint32_t(G<uint8_t>(ctx.edi + kAttack)), own, WeaponBonus(ctx.edi), uint32_t(G<uint8_t>(ctx.esi + kDefence)));
        }
    }
    if (Strong(ctx.esi)) g_defence.Raise(ctx.esi, kDefence, 0);
}
void Dw3GuardStrengthBack(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    g_attack.Back(), g_defence.Back();
}
// [[hook]] at 0x14C9F, half the damage on an officer unless the attacker edi is a player; on_true 0x14CC7
bool Dw3GuardWholeDamage(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Strong(ctx.edi) || dw3::GuardPartner(ctx.edi);
}
// [[hook]] at 0x15262, less damage for a player with little life left (target esi); on_true 0x15266
bool Dw3GuardLastLife(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Strong(ctx.esi) || dw3::GuardPartner(ctx.esi);
}
// [[hook]] at 0x15432, the commander's last 100 life (attacker edx, target esi); on_true 0x1547F: as from a player
bool Dw3GuardCommander(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Played(ctx.edx)) return false;
    if (G<uint8_t>(ctx.esi + 0x242) == 2 && G<uint8_t>(ctx.esi + 0x244) == 1 && G<int16_t>(ctx.esi + 0x22C) <= int32_t(ctx.edi))
        LOGI("bodyguard players: %08X beats the commander %08X", ctx.edx, ctx.esi);
    return true;
}
