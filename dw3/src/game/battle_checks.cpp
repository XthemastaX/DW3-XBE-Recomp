// Three small checks in a battle that the game doesn't make itself.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {
using ::kernel::G;
using ::kernel::R32;
}  // namespace

// [[hook]] at 0x8AF08, a player's attack with the third element about to draw its trail, copies of the character in 13 meshes of
// their own (0x42381C). 0x8A670 makes those for one player only. None made: no trail (on_true 0x8B1E2)
bool Dw3NoTrail(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return R32(0x42381C) == 0;
}

// [[hook]] at 0x70F6B, a player (edi its number, its controls in esi) about to pose as the battle is over: without a unit or
// its models it is left out (on_true 0x710D0, the next one)
bool Dw3PlayerPoses(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = ctx.edi, unit = R32(ctx.esi + 0x20);
    if (p > 1 || !unit) return !unit;
    const bool made = R32(unit + 0x34) && R32(unit + 0x1C0 + (R32(ctx.esi) & 1) * 4);
    if (!made) LOGI("battle: player %u has no models, no pose", p + 1);
    return !made;
}

// [[hook]] at 0x77AC6, a rider (ecx) about to start a Musou attack: only a player's own (the squads 0x48 and 0x49) stops the
// battle for a moment; on_true 0x77C69, where anyone else's goes on (edi 0x16)
bool Dw3MusouRiding(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (G<uint8_t>(ctx.ecx + 0x242)) return false;
    if (!G<uint8_t>(ctx.ecx + 0x243) && uint32_t(G<uint8_t>(ctx.ecx + 0x248)) - 0x48 < 2) return false;
    ctx.edi = 0x16;
    return true;
}
