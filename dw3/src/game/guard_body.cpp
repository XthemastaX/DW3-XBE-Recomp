// What players 1 and 2 have in the battle and the Warrior bodyguards players 3 and 4 steer hadn't (X, 28 Dec 2026).
//
// Getting on and off a horse (motions 0x4C, 0x4D, 0x4F, 0x5A, 0x5B, 0x5D) and the bow (0x40 .. 0x4B): their clips are in an
// officer's second bank of motions, B (model row 0x21B140 + 0x120 * officer: +0x12; the rows with 0x10000000 in his action
// table), which the loader 0x44670 reads for the officers of players 1 and 2 only. Without it 0x44330 gives those rows the first clip
// of bank A. Here the Warriors' officers get theirs, in memory of our own: the game's heap is as full as before, and the model
// slot's +0x10 stays 0, so the game doesn't free it. An NPC (guard_npc.cpp) has them with a playable officer's moves only
// (NpcCloneType): there is no bank B for the troops' own.
//
// Walking: 0x75080 moves each character out of every other it stands in, but a player only out of the other player. A
// bodyguard was shoved aside by everyone it ran into. One with a controller counts as a player there.
//
// Knocked away: at half the strength or less ((attack / defence) squared, 0x15822 and 0x1585A) an attack that throws its target
// only makes it flinch. The enemy officers' attack is made from player 1's defence (0xC67A0), so a bodyguard with more than about 1.4
// times that stood through everything. For how it is hit, not for the damage, it has no more defence than player 1.
//
// Thrown bodies: whoever flies fast after a hit knocks down everybody within 100 of it, friend or foe (0x78850), but no player. So
// the enemies a bodyguard threw knocked it down itself. One with a controller is left out as a player is.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();                // guard_players.cpp
bool GuardSteered(uint32_t unit);
uint32_t GuardNpc(uint32_t p);       // guard_npc.cpp: the NPC player p's Warrior bodyguard is, 0 none
uint32_t NpcCloneType(uint32_t npc); // mods.cpp: the officer whose moves an NPC has with a top weapon, 0xFF none
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::HostPtr;
using ::kernel::R32;

constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78;   // the players: +0x64 there, +0x74 1 with a Warrior, +0x75 his officer
constexpr uint32_t kPlayer1 = 0x411808, kMode = 0x411928, kVersus = 9;
constexpr uint32_t kFileTable = 0x22F740, kModelRows = 0x21B140, kModelRowSize = 0x120, kOfficers = 41, kNoFile = 0x7D6;
constexpr uint32_t kBankMax = 0x3E000;

// ---- the second bank ----
struct Bank { uint32_t at = 0, slot = 0; } g_banks[4];   // our memory, the model slot it is for (0 none)

// a Warrior's officer?
bool Warrior(uint32_t type) {
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t player = kSlots + p * kSlotSize;
        if (!G<uint8_t>(player + 0x64) || G<uint8_t>(player + 0x74) != 1) continue;
        const uint32_t npc = dw3::GuardNpc(p);
        if (type == (npc ? dw3::NpcCloneType(npc) : G<uint8_t>(player + 0x75))) return true;
    }
    return false;
}

bool Load(X86Context& ctx, Bank& b, uint32_t file) {
    const uint32_t size = R32(kFileTable + file * 16 + 4) * 2048;
    if (!size || size > kBankMax) return false;
    if (!b.at) {
        uint32_t at = 0, room = kBankMax;
        if (mem::AllocateVirtual(at, room, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at) return false;
        b.at = at;
    }
    const uint32_t from = CallGuest(ctx, 0x32F50, {file});   // into the game's heap, for a moment
    if (!from) return false;
    std::memcpy(HostPtr(b.at), HostPtr(from), size);
    CallGuest(ctx, 0x8CC50, {from});
    return true;
}

// ---- hits ----
struct Hit { uint32_t unit = 0; float was = 0, is = 0; uint32_t attack = 0, defence = 0; } g_hit;

bool Steered(uint32_t unit) {
    return unit && G<uint8_t>(unit + 0x242) == 1 && dw3::GuardPlayers() && dw3::GuardSteered(unit);
}
}  // namespace

namespace dw3 {
// the bow and mounting motions in this file's care for a model slot, 0 none
uint32_t GuardBankOf(uint32_t slot) {
    for (const Bank& b : g_banks)
        if (b.slot && b.slot == slot) return b.at;
    return 0;
}
}

// [[hook]] at 0x45F7F, a battle about to load its models: none of the last one's
void Dw3GuardBanksForget(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    for (Bank& b : g_banks) b.slot = 0;
}
// [[hook]] at 0x4482C in the loader's first pass (esi = the model slot + 0x80, [ebp - 0xC] its officer): no player's, so no bank B
void Dw3GuardBankLoad(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t slot = ctx.esi - 0x80, type = R32(ctx.ebp - 0xC);
    for (Bank& b : g_banks)
        if (b.slot == slot) b.slot = 0;
    if (!dw3::GuardPlayers() || type >= kOfficers || !Warrior(type)) return;
    const uint32_t file = G<uint16_t>(kModelRows + type * kModelRowSize + 0x12);
    Bank* const b = std::find_if(std::begin(g_banks), std::end(g_banks), [](const Bank& f) { return !f.slot; });
    if (file == kNoFile || file >= 0x1000 || b == std::end(g_banks)) return;
    if (!Load(ctx, *b, file)) {
        LOGW("guard body: officer %u's bow and mounting motions (file %u) not loaded", type, file);
        return;
    }
    b->slot = slot;
    LOGI("guard body: officer %u has his bow and mounting motions (file %u, at %08X)", type, file, b->at);
}
// [[hook]] at 0x44A38, his action table about to get its clips (0x44330; esi the model slot, ecx its bank B)
void Dw3GuardBank(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ecx) return;
    for (const Bank& b : g_banks)
        if (b.slot && b.slot == ctx.esi) ctx.ecx = b.at;
}

// [[hook]]s in 0x75080, a character about to be moved out of another: 0x75218 is it a player (its unit ecx; on_true 0x7521C),
// 0x75228 is the other one, only then it moves (its unit edx; on_true 0x75230)
bool Dw3GuardStandsFirm(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Steered(ctx.ecx);
}
bool Dw3GuardShoves(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Steered(ctx.edx);
}

// [[hook]] at 0x15201, after Dw3GuardStrengthBack: a hit's strength just worked out (attacker edi, target esi, the attack ebx; the
// strength at esp + 0x30), which from here on only decides how the target takes it
void Dw3GuardKnocked(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_hit = {};
    const uint32_t from = ctx.edi, unit = ctx.esi, one = R32(kPlayer1);
    if (!Steered(unit) || !one || G<uint16_t>(kMode) == kVersus || G<uint8_t>(from + 0x242) < 2) return;
    // the two stats of each kind of hit, as 0x14BA0 takes them
    const uint32_t flags = R32(ctx.ebx + 4), more = flags & 0x400 ? 4 : flags & 0x20000000 ? 2 : 0;
    const auto of = [&](uint32_t u, uint32_t stat) { return float(G<uint8_t>(u + stat)) * float(G<uint8_t>(u + stat + more)); };
    const float attack = of(from, 0x25A), defence = of(one, 0x25B);
    float& strength = G<float>(ctx.esp + 0x30);
    g_hit = {unit, strength, strength, G<uint8_t>(from + 0x25A), G<uint8_t>(unit + 0x25B)};
    if (defence > 0 && attack / defence > strength) g_hit.is = strength = attack / defence;
}
// [[hook]] at 0x158D5, how it takes it is decided (target esi, the attack [ebp + 0x10], the motion [esp + 0x18]), for the log
void Dw3GuardKnockedHow(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t attack = R32(ctx.ebp + 0x10), meant = G<uint8_t>(attack + 0x12);
    if (!g_hit.unit || g_hit.unit != ctx.esi) return;
    const Hit hit = g_hit;
    g_hit = {};
    if (!(R32(R32(ctx.esi + 0x20) + meant * 16) & 0x400)) return;   // one that throws
    static int told = 0;
    if (told++ < 200)
        LOGI("guard body: %08X hit to be thrown (motion %02X; attack %u, defence %u, strength %.2f, as player 1 %.2f): motion %02X", hit.unit,
             meant, hit.attack, hit.defence, hit.was, hit.is, R32(ctx.esp + 0x18) & 0xFFF);
}

// [[hook]] at 0x78A3B in 0x78850, a thrown body (edi) about to knock somebody down (esi, both as 0x75080 has them); on_true 0x78B64,
// the next one
bool Dw3GuardBowledOver(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.esi + 0xB8);
    if (!Steered(unit)) return false;
    static uint32_t last = 0;
    static int told = 0;
    const uint32_t body = R32(ctx.edi + 0xB8);
    if (body != last && told++ < 100) LOGI("guard body: %08X not knocked down by %08X flying past", unit, body);   // not each frame
    last = body;
    return true;
}
