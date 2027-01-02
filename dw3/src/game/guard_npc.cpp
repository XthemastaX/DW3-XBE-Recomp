// Players 3 and 4 as NPCs (X, 26 Dec 2026), as Michael's "Play as NPCs" (mods.cpp) has it for players 1 and 2: with extra
// controllers playing the bodyguards, a Warrior bodyguard is any officer or troop the CPU uses.
//
// The unit's set-up makes a Warrior bodyguard from the officer picked on the Bodyguards page (0x41182D + p * 0x78): his
// character row (0x238778 + id * 15: +0 the name, +2 the model, +3 the colour, +4 the moveset, +6 .. +12 what the bow, the
// horse and the speeds have of his stats) and his record in the save (0x263D48). Here it gets the NPC's row; life, Musou,
// attack, defence and the weapon stay those of the officer picked, as players 1 and 2 keep theirs (and guard_level.cpp goes
// on raising and saving them). The NPC's own place on the stage isn't taken over: he may be in the battle too.
//
// In Versus Mode and in a challenge (X, 31 Dec 2026) the officer is the one picked on the Team Select: players 3 and 4 are
// Warriors there too, whichever bodyguards (the Xbox's or XL's) the other modes have. The stats and the weapon those modes
// give him (guard_versus.cpp) stay his; the records and the pause page show him.
//
// Who it is is settled as the battle is about to load ([[hook]] at 0x71960), after the Bodyguards page, for all of it: a
// comeback at a gate sets the unit up again.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();   // guard_players.cpp
bool GuardTeams();      // guard_versus.cpp: Versus Mode with players 3 and 4
bool ChallengeMate(uint32_t p);   // guard_challenge.cpp: player 3 + p is in the challenge
bool& NpcOn(int player);   // mods.cpp
bool& NpcWeapon();
uint32_t& NpcCharacter(int player);
void NpcGuardMoves(X86Context& ctx, uint32_t p, uint32_t unit, uint32_t npc);
namespace xlbg { bool On(); }   // xl_bodyguards.cpp: XL's own bodyguards fight, no Warrior
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kRows = 0x238778, kRowSize = 15, kOfficers = 41;
constexpr uint32_t kPlayerIn = 0x41181C, kWarrior = 0x41182C, kWarriorOfficer = 0x41182D, kStride = 0x78;
constexpr uint32_t kFlags = 0x3E4BC4, kDemo = 0x10, kMode = 0x411928, kSquad = 0x48;
constexpr uint8_t kBodyguard = 0xDC;   // the name number "Bodyguard"

uint32_t g_npc[2] = {};       // this battle's, 0 none
struct Weapon {
    uint32_t unit = 0;
    uint8_t own = 0, held = 0;
} g_weapon[2];                // the one it fights with when the NPC's is in its hand

uint8_t Row(uint32_t id, uint32_t at) { return G<uint8_t>(kRows + id * kRowSize + at); }

// does player p have a Warrior bodyguard of the Xbox's in this mode? In Versus Mode and a challenge only player 3 or 4
bool Warriors(uint32_t p) {
    const uint16_t mode = G<uint16_t>(kMode);
    return mode == 9 ? dw3::GuardTeams() : mode == 10 ? dw3::ChallengeMate(p) : !dw3::xlbg::On();
}
// player p's Warrior bodyguard: p, 2 it is none
uint32_t Whose(uint32_t unit) {
    if (!unit || G<uint8_t>(unit + 0x242) != 1) return 2;
    const uint32_t p = G<uint8_t>(unit + 0x248) - kSquad;
    return p < 2 && Warriors(p) && G<uint8_t>(kWarrior + p * kStride) == 1 && G<uint8_t>(kWarriorOfficer + p * kStride) < kOfficers ? p : 2;
}
}  // namespace

namespace dw3 {
uint32_t GuardNpc(uint32_t p) { return p < 2 ? g_npc[p] : 0; }
// the character row of a Warrior bodyguard, ~0 it is none
uint32_t GuardRow(uint32_t unit) {
    const uint32_t p = Whose(unit);
    if (p > 1) return ~0u;
    const uint32_t id = g_npc[p] ? g_npc[p] : G<uint8_t>(kWarriorOfficer + p * kStride);
    return Row(id, 2) == G<uint8_t>(unit + 0x252) ? id : ~0u;
}
// the weapon a unit fights with, whatever it holds
uint32_t GuardWeapon(uint32_t unit) {
    const uint8_t held = G<uint8_t>(unit + 0x257);
    for (const Weapon& w : g_weapon)
        if (unit && w.unit == unit && w.held == held) return w.own;
    return held;
}
}  // namespace dw3

void Dw3GuardNpcBattle(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    for (uint32_t p = 0; p < 2; p++) {
        g_npc[p] = 0, g_weapon[p] = {};
        const uint32_t id = dw3::NpcCharacter(int(p) + 2), officer = G<uint8_t>(kWarriorOfficer + p * kStride);
        if (!dw3::GuardPlayers() || !dw3::NpcOn(int(p) + 2) || id < kOfficers || id > 0x194 || !Row(id, 0)) continue;
        if ((R32(kFlags) & kDemo) || !Warriors(p) || !G<uint8_t>(kPlayerIn + p * kStride)) continue;
        if (G<uint8_t>(kWarrior + p * kStride) != 1 || officer >= kOfficers) {
            LOGI("guard npc: player %u has no Warrior bodyguard to be NPC 0x%X", p + 1, id);
            continue;
        }
        g_npc[p] = id;
        LOGI("guard npc: player %u's Warrior (officer %u) is NPC 0x%X (model 0x%X, moveset 0x%X)", p + 1, officer, id, Row(id, 2), Row(id, 4));
    }
}

// [[hook]]s at 0x40A20, 0x40A42, 0x40A64 and 0x40A80, the battle's lists of movesets and models to load: a Warrior's row
// about to be looked at (its officer in edx or eax, ecx = 0x41182D + p * 0x78)
void Dw3GuardNpcListEdx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const uint32_t npc = dw3::GuardNpc((ctx.ecx - kWarriorOfficer) / kStride)) ctx.edx = npc;
}
void Dw3GuardNpcListEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const uint32_t npc = dw3::GuardNpc((ctx.ecx - kWarriorOfficer) / kStride)) ctx.eax = npc;
}
// ... in the unit's set-up (esi, edi = p * 0x78): 0x132B3, the model's (edx)
void Dw3GuardNpcModel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const uint32_t npc = dw3::GuardNpc(ctx.edi / kStride)) ctx.edx = npc;
}
// ... 0x1334D, the moveset's (ecx), the colour given: the NPC's own instead, and his name where it has one of its own
void Dw3GuardNpcMoves(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t npc = dw3::GuardNpc(ctx.edi / kStride);
    if (!npc) return;
    ctx.ecx = npc;
    G<uint8_t>(ctx.esi + 0x253) = Row(npc, 3);
    if (G<uint8_t>(ctx.esi + 0x251) != kBodyguard) G<uint8_t>(ctx.esi + 0x251) = Row(npc, 0);
}
// ... 0x133E7 (edi = the officer * 0x24 by now), whose part of the stats the bow, the horse and the speeds have (ecx). A bow or crossbow: the kind
// of fighter the game's own bodyguards with one are (0x134A2)
void Dw3GuardNpcStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t npc = dw3::GuardNpc(Whose(ctx.esi));
    if (!npc) return;
    ctx.ecx = npc;
    const uint8_t moves = Row(npc, 4);
    if (moves == 0x0E || moves == 0x0F) G<uint8_t>(ctx.esi + 0x241) = uint8_t(moves - 0x0C);
}
// ... 0x13435, its weapon and items applied: the closest playable moveset, and the CPU's weapon in its hand (0x11AB0 has it
// by the moveset, for a unit that is no bodyguard; what that does to the AI's flags +0x23C is undone)
void Dw3GuardNpcArmed(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = Whose(unit), npc = dw3::GuardNpc(p);
    if (!npc) return;
    dw3::NpcGuardMoves(ctx, p, unit, npc);
    g_weapon[p] = {};
    if (!dw3::NpcWeapon() || Row(npc, 13) != 0xFF) return;
    const uint8_t own = G<uint8_t>(unit + 0x257);
    const uint16_t ai = G<uint16_t>(unit + 0x23C);
    const X86Context saved = ctx;
    G<uint8_t>(unit + 0x242) = 2;
    ctx.eax = unit, ctx.ecx = 0xFF;
    CallGuest(ctx, 0x11AB0, {});
    ctx = saved;
    G<uint8_t>(unit + 0x242) = 1;
    G<uint16_t>(unit + 0x23C) = ai;
    g_weapon[p] = {unit, own, G<uint8_t>(unit + 0x257)};
}
