// The freeze a player's Musou attack starts with, for the bodyguards that people play (X, 26 Dec 2026).
//
// A Musou attack that starts (0x8B5A6: motion 0xAD the True Musou, 0xA9 and 0xCC the others; on a horse 0x77AC6) stops the
// whole battle for a moment when it is a player's: flags of 0x3E4BC4, 0x800 << player for 126 frames (0x705D0, a True
// Musou, with a move of the camera, 0xE1EA0) or 0x2000 << player for 21 (0x70650). The player's view is darkened as long
// (0x70DD6), its controller rumbles, and a flash follows (0x48250). Anyone else's only gets a small light (0x8B67B).
//
// A bodyguard played by a person has all of it here, with its player's flags, as the game knows two players. MusouOf says
// whose it is: the darkening, the flash and the camera's move are for its own screen (four_views.cpp), the rumble for its
// controller. Without a screen of its own its player's view is darkened, and the camera stays.
// "No pause before a Musou attack" (mods.cpp) is for them as well. Nobody the AI plays stops the battle: not a bodyguard
// (GuardSteered), nor player 1 or 2 on autopilot, whom the game takes for a player (there and Dw3GuardMusouRiding).
#include <cstdint>
#include <initializer_list>

#include "core/log.h"
#include "game/guard_pad.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& MusouPause();                                                                   // mods.cpp: the mod that takes it away
bool GuardSteered(uint32_t unit);                                                     // guard_players.cpp
int GuardSteeredBy(uint32_t unit);
int& AutoPlayers();                                                                   // guard_auto.cpp: 1 player 1, 2 player 2, 3 both
bool AutoPlays(uint32_t unit);                                                        // the AI plays this player's unit
int GuardPort(uint32_t player);
bool GuardScreen(uint32_t player);                                                    // four_views.cpp
void GuardMusouCamera(X86Context& ctx, uint32_t player, uint32_t actor, uint32_t unit);
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFlags = 0x3E4BC4, kSet = 0x3E4BB8, kJoint = 0x30000, kSquad = 0x48;
constexpr uint32_t kGuards = 0x10;   // with the player in a flash's view: its bodyguard's screen
bool g_guards[2] = {};               // the last Musou freeze with this player's flags was its bodyguard's

bool g_shaking = false;   // a controller of ours, not player p's own
struct Motor {
    uint32_t which, frames, strength;   // 1 the big one, 0 the small one
};
void Shake(X86Context& ctx, uint32_t p, uint32_t port, std::initializer_list<Motor> motors) {
    const dw3::GuardPad pad(p, port);
    g_shaking = true;
    for (const Motor& m : motors) CallGuest(ctx, 0xAFDE0, {p, m.which, m.frames, m.strength});
    g_shaking = false;
}

void Rumble(X86Context& ctx, uint32_t p) {   // as 0x8B612 and 0x7060C
    const int port = dw3::GuardPort(p);
    if (port < 0) return;
    Shake(ctx, p, uint32_t(port), {{1, 0x28, 0xFF}, {0, 0x3C, 1}});
}

// a person's bodyguard starts a Musou attack: false, it is none, or a joint one, which has a pause of its own
bool Freeze(X86Context& ctx, uint32_t unit, uint32_t actor, bool true_musou) {
    const uint32_t p = G<uint8_t>(unit + 0x248) - kSquad;
    if (p > 1 || G<uint8_t>(unit + 0x242) != 1 || !dw3::GuardSteered(unit)) return false;
    if ((R32(kFlags) | R32(kSet)) & kJoint) {
        g_guards[p] = false;
        return false;
    }
    const X86Context saved = ctx;
    const bool screen = dw3::GuardScreen(p);
    CallGuest(ctx, 0x4BCB0, {screen ? p | kGuards : p, unit + 0x160, 1});
    if (true_musou) dw3::GuardMusouCamera(ctx, p, actor, unit);
    else Rumble(ctx, p);
    ctx = saved;
    W32(kSet, R32(kSet) | (true_musou ? 0x800u : 0x2000u) << p);
    g_guards[p] = true;
    LOGI("bodyguard musou: player %u's bodyguard %08X, %s: the battle stops for it%s", p + 1, unit, true_musou ? "a True Musou" : "a Musou",
         screen ? "" : ", no screen of its own");
    return true;
}
}  // namespace

namespace dw3 {
// whether the freeze with player's flags is for its own view, or (guard) for its bodyguard's
bool MusouOf(uint32_t player, bool guard) { return g_guards[player & 1] == guard; }
// Unit's Musou attack starts, `player`'s for the game (0x42630: 0 or 1, else the unit's own address): does the battle stop
// for it? Only for one a person plays.
bool MusouStops(uint32_t unit, uint32_t player) {
    const bool ai = AutoPlays(unit), stops = player < 2 && !ai;
    if (stops) g_guards[player] = false;
    LOGI("musou: %08X (officer %u, kind %u, group %02X) starts motion %02X, %s", unit, G<uint8_t>(unit + 0x252), G<uint8_t>(unit + 0x242),
         G<uint8_t>(unit + 0x248), G<uint16_t>(unit + 0x3C), stops ? "a player's: the battle stops" : ai ? "a player's on autopilot: no stop" : "no player's: no stop");
    return stops;
}

// The flashes, for the view about to be drawn: each on the screen of who it is for. A task's +0x2E4 is its view, 2 and up
// for all; a view of two players' is its bodyguard's too. `back`: as they were
void MusouFlashes(uint32_t view, bool guard, bool back) {
    constexpr uint32_t kList = 0x452764, kNext = 8, kUpdate = 0x364, kFlash = 0x48220, kView = 0x2E4;
    static uint32_t at[8];
    static uint8_t was[8];
    static uint32_t n = 0;
    if (back) {
        while (n) n--, G<uint8_t>(at[n]) = was[n];
        return;
    }
    n = 0;
    uint32_t left = 0x400;
    for (uint32_t task = R32(kList); task && left && n < 8; task = R32(task + kNext), left--) {
        if (R32(task + kUpdate) != kFlash) continue;
        const uint8_t whose = G<uint8_t>(task + kView);
        if ((whose & ~kGuards) > 1) continue;
        at[n] = task + kView, was[n++] = whose;
        const bool here = (whose & 1) == view && ((whose & kGuards) != 0) == guard;
        G<uint8_t>(task + kView) = uint8_t(here ? view : view ^ 1);
    }
}
}  // namespace dw3

// [[hook]] at 0x15026, a character (esi) hit ([ebp + 0x10] it blocked, its +0x1D0 5 a third kind): the game shakes a player's
// controller from here, a bodyguard's as much for whoever plays it (X, 27 Dec 2026)
void Dw3GuardHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = G<uint8_t>(unit + 0x248) - kSquad;
    if (p > 1 || G<uint8_t>(unit + 0x242) != 1) return;
    const int port = dw3::GuardSteeredBy(unit);
    if (port < 0) return;
    const bool blocked = R32(ctx.ebp + 0x10) != 0;
    const X86Context saved = ctx;
    if (R32(unit + 0x1D0) == 0x40A00000) Shake(ctx, p, uint32_t(port), {{0, 0x0F, 1}});
    else if (blocked) Shake(ctx, p, uint32_t(port), {{1, 0x0A, 0x80}, {0, 0x0A, 1}});
    else Shake(ctx, p, uint32_t(port), {{1, 0x14, 0xA0}, {0, 0x14, 1}});
    ctx = saved;
    static bool told[4] = {};
    if (!told[port]) LOGI("bodyguard players: controller %d shakes, its bodyguard was hit", port + 1);
    told[port] = true;
}

// [[hook]] at 0xAFDE0(player, motor, frames, strength), a player's controller about to shake; on_true 0xAFE71, its ret: not on
// autopilot (guard_auto.cpp), as in the title's demo
bool Dw3AutoStill(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = R32(ctx.esp + 4);
    return !g_shaking && p < 2 && (dw3::AutoPlayers() >> p & 1);
}

// [[hook]] at 0x8B67B (after Dw3JointStartGuard), a Musou attack of no player at its start frame (ebx the unit, esi its
// model); on_true 0x8B803, past its small light
bool Dw3GuardMusou(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::MusouPause()) return false;
    if (!Freeze(ctx, ctx.ebx, ctx.esi, G<uint16_t>(ctx.ebx + 0x3C) == 0xAD)) {
        LOGI("musou: %08X (officer %u, kind %u, group %02X) starts motion %02X, the CPU's: no stop", ctx.ebx, G<uint8_t>(ctx.ebx + 0x252),
             G<uint8_t>(ctx.ebx + 0x242), G<uint8_t>(ctx.ebx + 0x248), G<uint16_t>(ctx.ebx + 0x3C));
        return false;
    }
    G<uint16_t>(ctx.ebx + 0x1BE) = 0;
    return true;
}

// [[hook]] at 0x77AC6, a rider (ecx) about to start one, before the game sees to a player's; on_true 0x77C69, where anyone
// else's goes on (edi 0x16)
bool Dw3GuardMusouRiding(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (G<uint8_t>(ctx.ecx + 0x242)) {
        if (!dw3::MusouPause()) Freeze(ctx, ctx.ecx, 0, false);
        return false;
    }
    if (dw3::MusouStops(ctx.ecx, G<uint8_t>(ctx.ecx + 0x243) ? 2u : uint32_t(G<uint8_t>(ctx.ecx + 0x248)) - kSquad)) return false;
    ctx.edi = 0x16;
    return true;
}

// [[hook]] at 0x7060C, a True Musou's freeze over, player esi's controller about to rumble; on_true 0x70626, with the 8
// arguments of its two calls on the stack
bool Dw3GuardMusouOver(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi > 1 || !g_guards[ctx.esi]) return false;
    const X86Context saved = ctx;
    Rumble(ctx, ctx.esi);
    ctx = saved;
    ctx.esp -= 0x20;
    return true;
}
