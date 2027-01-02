// Players 3 and 4 stay inside the gates as players 1 and 2 do (X, 31 Dec 2026). Two things in the walls' routine hold
// a player back and nobody else: the walls of kind 1 across a gate (0x3DF55) and the squares outside the battle, which push him out
// again (0x3743D0 marks them 4, 0x759E7). Both go by bit 2 of the mask each character and each horse is moved with. A Warrior
// bodyguard with a controller gets it here as well, left to the AI too: somebody may take it over any moment, and its player can't
// follow it there. "Walk through gates" (mods.cpp) lifts it on foot for all four; on a horse it holds for everybody.
// One that is out there already (the AI led it before it had a controller, or it came back there) may walk in first: a player is
// pushed back to where he stood, so he would never get away.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();                // guard_players.cpp
uint32_t GuardUnit(uint32_t player);
}

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kPlayersOnly = 2, kOutside = 4;

// who stands with its body at `body` a player's bodyguard with a controller, and not outside yet?
bool Held(X86Context& ctx, uint32_t unit, uint32_t body) {
    if (!unit || !dw3::GuardPlayers() || (unit != dw3::GuardUnit(0) && unit != dw3::GuardUnit(1))) return false;
    const auto square = [&](uint32_t at) { return uint32_t(int(G<float>(at) / 5000) * 2 + 1); };
    const X86Context saved = ctx;
    const bool outside = ::kernel::CallGuest(ctx, 0x40030, {square(body + 0x170), square(body + 0x178), kOutside}) != 0;   // from where
    ctx = saved;
    static uint32_t last = 0;
    if (outside && last != unit) LOGI("guard bounds: %08X is outside already, free to walk in", unit);
    if (outside) last = unit;
    else if (last == unit) last = 0;
    return !outside;
}
}  // namespace

// [[hook]] at 0x75781, before Dw3WalkThroughGates: somebody on foot (unit [esp + 0x14], its body edi), ecx the mask, 1 or a player's 2
void Dw3GuardBounds(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ecx == 1 && Held(ctx, R32(ctx.esp + 0x14), ctx.edi)) ctx.ecx = kPlayersOnly;
}
// [[hook]] at 0x75989, a horse (its record [esp + 0x18], its rider + 0x210; its body edi), the mask at [esp + 0x4C]
void Dw3GuardBoundsHorse(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t& mask = G<uint32_t>(ctx.esp + 0x4C);
    if (!(mask & kPlayersOnly) && Held(ctx, R32(R32(R32(ctx.esp + 0x18)) + 0x210), ctx.edi)) mask |= kPlayersOnly;
}
