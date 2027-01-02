// Versus Mode with everyone for themselves: a colour for each force (X, 27 Dec 2026). The game knows two sides, blue and
// red, for the names and life bars over the characters, the dots on the map and, always red, the life of whom a player hit last. Here
// six forces fight: the four players, in the colours their names have on the pause page (guard_pause.cpp), and the two armies.
// Lu Bu (the Imperial Seal) has the colour of the player he is with. Two against two stays blue and red.
#include <cstdint>

#include "kernel/kernel.h"

namespace dw3 {
bool GuardFree();                // guard_versus.cpp: everyone for themselves
int GuardForce(uint32_t unit);   // ... 1 to 4 a player's, 5 and 6 the armies of side 0 and 1; 0 not that kind of match
bool GuardBarsDrawn();           // four_views.cpp: a bodyguard's displays are being drawn, in its player's place
}

namespace {
using ::kernel::G;
using ::kernel::R32;

struct Rgb { uint8_t r, g, b; };
// the life bar from its left to its right end, both of 255
struct Force { Rgb left, right; } constexpr kForces[6] = {
    {{0xFF, 0x5A, 0x6C}, {0xAC, 0x08, 0x20}},   // player 1: red, the game's for side 1
    {{0x28, 0x80, 0x20}, {0x70, 0xFF, 0x48}},   // 2: green
    {{0x24, 0x80, 0x76}, {0x60, 0xFF, 0xE0}},   // 3: teal, the game's for side 0
    {{0x98, 0x78, 0x08}, {0xFF, 0xE4, 0x40}},   // 4: yellow
    {{0x18, 0x38, 0xA8}, {0x48, 0x80, 0xFF}},   // the army of side 0: blue
    {{0x68, 0x18, 0x98}, {0xD8, 0x60, 0xFF}},   // ... of side 1: purple
};
// names (of 128, times the picture) and dots
constexpr Rgb kTints[6] = {{0x80, 0x30, 0x30}, {0x30, 0x80, 0x30}, {0x28, 0x80, 0x80}, {0x80, 0x78, 0x20}, {0x38, 0x50, 0x80}, {0x70, 0x30, 0x80}};
constexpr Rgb kDots[6] = {{0x80, 0x08, 0x08}, {0x08, 0x70, 0x08}, {0x00, 0x78, 0x70}, {0x80, 0x78, 0x00}, {0x08, 0x20, 0x80}, {0x68, 0x08, 0x80}};
constexpr uint32_t kTarget = 0x3B8EE0, kTargetSize = 0x2230, kTargetLife = 0x1B0;   // the bar of whom a player hit last: its third quad

int g_hit[4] = {};   // whose life is on the bar: players 1 and 2's, players 3 and 4's

void Put(uint32_t at, const Rgb& c) { G<uint8_t>(at) = c.r, G<uint8_t>(at + 1) = c.g, G<uint8_t>(at + 2) = c.b; }
uint32_t Bar(uint32_t p) { return p + (dw3::GuardBarsDrawn() ? 2 : 0); }
}  // namespace

// [[hook]] at 0x8807B, the name over a unit ([ebp + 0x10]) about to be drawn, white above and its side's colour below (esi: its quads)
void Dw3GuardForceName(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int f = dw3::GuardForce(R32(ctx.ebp + 0x10));
    if (f) Put(ctx.esi + 0x108, kTints[f - 1]), Put(ctx.esi + 0x120, kTints[f - 1]);
}
// [[hook]] at 0x8891E, the life bar over a unit ([ebp + 0xC]) about to be drawn (esi: its quads)
void Dw3GuardForceLife(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int f = dw3::GuardForce(R32(ctx.ebp + 0xC));
    if (!f) return;
    const Force& c = kForces[f - 1];
    Put(ctx.esi + 0xF8, c.left), Put(ctx.esi + 0x118, c.left), Put(ctx.esi + 0x108, c.right), Put(ctx.esi + 0x128, c.right);
}
// [[hook]] at 0x89370, with names and life bars on, a soldier of the side of the one whose screen it is: no bar for a friend's, but
// here he is an enemy (on_true 0x89378)
bool Dw3GuardForceSoldier(X86Context& ctx, uint8_t* base) { (void)ctx, (void)base; return dw3::GuardFree(); }
// [[hook]] at 0x8FE7E, a dot on the map (ebx: +0 the unit, +8 its officers' glow, 0 to 0x78), its colour at [esp + 0x10]: of 128,
// an officer's or a player's comes and goes towards white, a soldier's stays
void Dw3GuardForceDot(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = R32(ctx.ebx);
    const int f = dw3::GuardForce(unit);
    if (!f) return;
    const Rgb& c = kDots[f - 1];
    int white = 0;   // of 256
    if (G<uint8_t>(unit + 0x242) <= 5) {
        const int at = G<uint8_t>(ctx.ebx + 8);
        white = 32 + (at < 0x3C ? at : at < 0x78 ? 0x78 - at : 0) * 2;
    }
    const uint8_t rgb[3] = {c.r, c.g, c.b};
    for (uint32_t i = 0; i < 3; i++) G<uint16_t>(ctx.esp + 0x10 + i * 2) = uint16_t(rgb[i] + (0x80 - rgb[i]) * white / 256);
}
// [[hook]] at 0x580F3, the bar of whom a player hit last (esi, its state) brought up to date from that unit (edi)
void Dw3GuardForceHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const uint32_t p = (ctx.esi - kTarget) / kTargetSize; p < 2) g_hit[Bar(p)] = dw3::GuardForce(ctx.edi);
}
// [[hook]] at 0x58150, that bar about to be drawn (ecx, esi its quads): its life. The game makes the quads anew for each battle, red
void Dw3GuardForceTarget(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = (ctx.ecx - kTarget) / kTargetSize;
    if (p > 1 || !dw3::GuardFree()) return;
    const int f = g_hit[Bar(p)];
    if (!f) return;
    const auto half = [](const Rgb& c) { return Rgb{uint8_t(c.r / 2), uint8_t(c.g / 2), uint8_t(c.b / 2)}; };   // of 128 there
    const Force& c = kForces[f - 1];
    // the game's red is dark on the left and light on the right
    const bool turned = f == 1;
    const Rgb left = half(turned ? c.right : c.left), right = half(turned ? c.left : c.right);
    const uint32_t at = ctx.esi + kTargetLife;
    Put(at + 0x70, left), Put(at + 0xA0, left), Put(at + 0x88, right), Put(at + 0xB8, right);
}
