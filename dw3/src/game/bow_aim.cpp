// Mouse bow aim (mouse_bow_aim in settings.toml, on by default): with keyboard play, the mouse aims the bow of whoever
// plays with them (controller 1, mostly player 1) as a mouse aims, the angle following the mouse, where the game turns it by
// the left stick at a speed.
//
// Holding the right trigger draws the bow (0x6AFB0: motion 0x40, then 0x41 aiming; letting go puts it away, 0x42); X
// fires (0x47). Each battle frame the player's control 0xB0950 (CTRL = 0x5428B8 + p * 0x60: +0 the player, +8 / +0xC
// the left stick's x / y as -128..127, +0x1C the auto-aim's target, +0x24 the character) runs the aim 0xB07B0 while
// the motion's flags have bit 31 (the bow's stance). With the stick moved it turns the aim goal (character +0x1E0
// pitch, +0x1E4 yaw) by the stick at up to a degree a frame, pitch kept within 30 degrees of the body's (+0x50), yaw
// within 45 of its (+0x54); with the stick centred 0xB05F0 aims at an officer in front. 0x69FB0 eases the arrow's aim
// (+0x1E8 / +0x1EC) toward the goal by 2 degrees a frame at most.
//
// Hook at 0xB07B0 (eax = CTRL; on_true "ret"): that player's goal moves by the mouse; once the mouse has moved in this
// stance the auto-aim stays off until the bow is put away; a moved stick (keys or a controller) aims as the game does.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {

namespace {

bool g_on = true;
bool g_latched = false;  // the mouse aimed in this stance: no auto-aim
std::chrono::steady_clock::time_point g_last{};

constexpr uint32_t kPorts = 0x3A5CEC;   // the port of each player's controller, 4 none
constexpr uint32_t kInvert = 0x2469E4;  // per player: 1 (the default) the stick's up lowers the pitch value
constexpr float kPi = 3.14159265f;
constexpr float kPitchLimit = 30.0f * kPi / 180.0f, kYawLimit = 45.0f * kPi / 180.0f;

float& F(uint32_t va) { return ::kernel::G<float>(va); }

// v kept within limit of base, as the game: the difference wrapped into -pi..pi first
void Clamp(float& v, float base, float limit) {
    float d = std::remainder(v - base, 2 * kPi);
    v = base + std::clamp(d, -limit, limit);
}

}  // namespace

bool& MouseBowAim() { return g_on; }
void AimPlaces(X86Context& ctx, uint32_t v, bool guard);   // four_views.cpp

}  // namespace dw3

bool Dw3BowMouseAim(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    uint32_t ctrl = ctx.eax;
    const uint32_t player = ::kernel::R32(ctrl);
    const bool guard = ctrl != 0x5428B8 + player * 0x60;   // a bodyguard's controller (guard_players.cpp)
    AimPlaces(ctx, player, guard);
    if (!guard) input::MouseAimWanted(g_on);
    if (!g_on) return false;
    if (player > 1 || guard) return false;
    // the keyboard and mouse are controller 1, which player 2 may have; alone, any controller is player 1's
    const bool two = (::kernel::R32(0x3E4BC4) & 0x400) != 0;
    if (two ? ::kernel::R32(kPorts + 4 * player) != 0 : player != 0) return false;
    auto now = std::chrono::steady_clock::now();
    if (now - g_last > std::chrono::milliseconds(200)) g_latched = false;  // a new stance
    g_last = now;
    int dx = 0, dy = 0;
    float deg = 0;
    bool moved = input::TakeMouseAim(dx, dy, deg);
    uint32_t ch = ::kernel::R32(ctrl + 0x24);
    if (!ch || ::kernel::G<uint16_t>(ch + 0x3C) == 0x49) return false;  // the Musou volley aims itself
    if (::kernel::R32(ctrl + 8) || ::kernel::R32(ctrl + 0xC)) {   // the stick aims, as the game
        g_latched = false;
        return false;
    }
    if (!moved && !g_latched) return false;  // not aimed by the mouse yet: the game's auto-aim
    if (moved) {
        if (!g_latched) LOGI("bow aim: the mouse aims");
        g_latched = true;
        float k = deg * kPi / 180.0f;
        // the mouse up (dy < 0) as the stick's up: with the game's default it lowers the pitch value
        float sign = ::kernel::R32(kInvert + 4 * player) == 1 ? 1.0f : -1.0f;
        float& pitch = F(ch + 0x1E0);
        float& yaw = F(ch + 0x1E4);
        pitch += float(dy) * k * sign;
        yaw += float(dx) * k;
        Clamp(pitch, F(ch + 0x50), kPitchLimit);
        Clamp(yaw, F(ch + 0x54), kYawLimit);
    }
    ::kernel::W32(ctrl + 0x1C, 0);  // no auto-aim target, as the stick's path
    return true;
}
