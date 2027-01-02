// Right stick camera (camera_stick in settings.toml, off by default): the right stick turns the battle camera around
// the player and raises or lowers it, as the remaster's free camera. Mouse look (the SDK's [keyboard] mouse_look)
// moves the right stick, and this setting turns mouse look on by itself (input::MouseLookWanted) while keyboard play
// is on, so the mouse turns the camera too. The Xbox game reads nothing from the right stick.
//
// The battle cameras: 2 at 0x266720, 0x270 bytes each. +0x00 the negated up (the view's up is -it, the world's y is
// down), +0x20 pitch, +0x24 yaw, +0x30 eye, +0x40 the point looked at, +0xB0 an event camera runs it (cutscenes).
// 0xE1FD0 builds the view from them (D3DX LookAtRH(eye, target, up) at 0xE2112), 0xE3090 the shaders' camera.
//
// Each battle frame 0xB02E0 runs both players' camera controllers (0x5428B8, 0x60 bytes each: +0 the camera, +4 a
// recentre (left trigger) under way), and 0xAFE80 picks a mode for each: the plain follow 0xE56B0, the mounted ones
// (0xE57D0, 0xE5850), the recentres (0xE58E0, 0xE5960, 0xE59E0) and others. The plain follow calls 0xE41D0(camera,
// target, ..., height -160, near 500, far 700, 12), a lazy follow: it keeps the eye where it is around the player and
// only pulls it into 500 to 700 away (0xE0F40), eases its height to the target's + the height + a terrain slope term,
// and its pitch toward a slope goal (0xE1230), pushes it off walls, turns it a little when the player leaves the
// screen (0xE1960) and aims its yaw from the eye at the player (0xE36C0). So an eye turned around the player stays
// turned, and the left trigger's recentre still puts it behind the player.
//
// Hooks: before 0xE41D0's call in the plain follow (0xE5729): the eye turns around the target by the stick's x, the
// height argument ([esp + 0xC]) rises by the pitch offset the stick's y keeps; in 0xE1230 once it has its pitch goal
// (0xE137B, the goal at [esp + 0x14]): the goal tilts with the raised eye, so the player stays in the picture; after
// the call (0xE572E): the follow is over. Mounted (the unit's +0x38 a mount, flag 0x8000000 in [unit + 0x24]), 0xAFE80
// picks 0xE57D0 (a horse: height -160, 500 to 900) or 0xE5850 (by the mount's +0x22F: -210, 800 to 1000, an elephant?),
// the same follow with other numbers: the same hooks at their calls (0xE5843, 0xE58D1; done 0xE5848, 0xE58D6).
// Recentres and event cameras stay as the game has them. Below the lowest eye (about 35 over the feet) the view tilts up instead.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {

bool& GuardPlayers();   // src/game/guard_players.cpp
int GuardPort(uint32_t player);
int GuardFollowed();     // src/game/four_views.cpp: a bodyguard's own camera runs in its player's place, -1 none
bool GuardRecentring();

namespace {

constexpr uint32_t kCameras = 0x266720, kCameraSize = 0x270;
constexpr uint32_t kControllers = 0x5428B8, kControllerSize = 0x60;
constexpr uint32_t kBattleState = 0x3E4BC4, kTwoPlayers = 0x400;
constexpr uint32_t kPorts = 0x3A5CEC;  // the port of each player's controller, 4 none: player 1 may be on any
constexpr float kYawRate = 2.4f;      // radians a second at full tilt
constexpr float kPitchRate = kYawRate;  // up and down as fast as left and right
constexpr float kDeg = 3.14159265f / 180.0f;
// the eye this far over the target, seen from it: at the lowest about 35 over the feet on flat ground (the target is
// 100 over them, 500 to 700 away); below that the eye stays and the view looks up, up to kLookUp over the target
constexpr float kLowest = -7.0f * kDeg, kHighest = 40.0f * kDeg, kLookUp = 20.0f * kDeg;  // 0xE36C0 keeps the player on screen past about that
constexpr float kHeight = 160.0f;  // the plain follow's eye over its target (its -160)
constexpr float kEase = 8.0f;  // a second: how fast the player comes to the middle once the stick has the camera
constexpr float kDead = 0.24f;  // XInput's right stick dead zone, about 7849 / 32767

bool g_on = false;
struct Cam {
    float tilt = 0;   // the eye this much higher round the target than the game's (radians, up)
    float raise = 0;  // so this much over the game's height (world units, up)
    float pitch = 0;  // and the view's pitch turned this much (as +0x20: up)
    float dist = 600;
    std::chrono::steady_clock::time_point last{};
};
Cam g_cam[4];   // the players', then their bodyguards' (four views)
int g_follow = -1;  // the camera in the plain follow now

float F(uint32_t va) {
    float f;
    uint32_t v = ::kernel::R32(va);
    std::memcpy(&f, &v, 4);
    return f;
}
void WF(uint32_t va, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    ::kernel::W32(va, v);
}

float Axis(int16_t v) {
    float f = std::clamp(float(v) / 32767.0f, -1.0f, 1.0f);
    float a = std::fabs(f);
    if (a < kDead) return 0;
    return std::copysign((a - kDead) / (1.0f - kDead), f);
}

// the right stick for a camera: in two player games each player's controller, alone the most tilted of all
void Stick(int cam, float& x, float& y) {
    x = y = 0;
    bool two = (::kernel::R32(kBattleState) & kTwoPlayers) != 0;
    if (const int guard = GuardFollowed(); guard >= 0) {
        const int port = GuardPort(uint32_t(guard));
        const input::Pad p = port < 0 ? input::Pad{} : input::Poll(port);
        if (p.connected) x = Axis(p.rx), y = Axis(p.ry);
        return;
    }
    for (int port = 0; port < 4; port++) {
        if (two && uint32_t(port) != ::kernel::R32(kPorts + 4 * uint32_t(cam))) continue;
        // the other controllers play the bodyguards: the camera is player 1's alone
        if (!two && GuardPlayers() && uint32_t(port) != ::kernel::R32(kPorts)) continue;
        input::Pad p = input::Poll(port);
        if (!p.connected) continue;
        float px = Axis(p.rx), py = Axis(p.ry);
        if (std::fabs(px) > std::fabs(x)) x = px;
        if (std::fabs(py) > std::fabs(y)) y = py;
    }
}

bool Recentring(int cam) {
    if (GuardFollowed() >= 0) return GuardRecentring();
    for (uint32_t c = kControllers; c < kControllers + 2 * kControllerSize; c += kControllerSize)
        if (::kernel::R32(c) == uint32_t(cam) && ::kernel::R32(c + 4)) return true;
    return false;
}

// the pitch for an eye this high over the target, this far away (negative looks down, as +0x20)
float Pitch(float height, float dist) { return -std::atan2(height, std::max(dist, 1.0f)); }

}  // namespace

bool& CameraStick() { return g_on; }
// a camera was placed anew (0, 1 the players', 2, 3 their bodyguards'): nothing of the old turn is left
void CameraStickForget(uint32_t cam) {
    if (cam < 4) g_cam[cam] = {};
}
float CameraStickTilt(uint32_t cam) { return cam < 4 ? g_cam[cam].tilt / kDeg : 0; }

}  // namespace dw3

using namespace dw3;

// the stick's turn of a camera round its target; height: the follow's height argument to raise, 0 none. The camera's
// number, -1 when it was left alone
static int Turn(uint32_t cam, uint32_t target, uint32_t height) {
    const float kHeight = height ? -F(height) : dw3::kHeight;  // this follow's eye over its target
    input::MouseLookWanted(g_on);  // the mouse turns it too, without the keyboard window's mouse look setting
    if (!g_on || cam < kCameras || cam >= kCameras + 2 * kCameraSize) return -1;
    int i = int((cam - kCameras) / kCameraSize);
    Cam& c = g_cam[GuardFollowed() >= 0 ? i + 2 : i];
    auto now = std::chrono::steady_clock::now();
    float dt = std::clamp(std::chrono::duration<float>(now - c.last).count(), 0.0f, 0.05f);
    c.last = now;
    if (::kernel::R32(cam + 0xB0) || ::kernel::R32(0x599FE8)) return -1;  // an event camera: the follow leaves it alone too
    if (Recentring(i)) c.tilt = c.raise = c.pitch = 0;
    if (SettingsOpen()) dt = 0;  // the stick moves the settings screen's choice
    float sx, sy;
    Stick(i, sx, sy);
    bool moved = false;

    float tx = F(target), tz = F(target + 8);
    float ex = F(cam + 0x30), ez = F(cam + 0x38);
    float ox = ex - tx, oz = ez - tz;
    float d = std::sqrt(ox * ox + oz * oz);
    if (d > 1.0f) c.dist = d;
    // the game lets the player go about 3 degrees off the middle before its view follows (0xE36C0): what is left of that,
    // eased out rather than gone in one frame
    const float off = std::clamp(std::remainder(F(cam + 0x24) - std::atan2(-ox, -oz), 2 * 3.14159265f), -4 * kDeg, 4 * kDeg) *
                      std::exp(-kEase * dt);
    if (sx != 0 && dt > 0 && d > 1.0f) {
        // the view's right (LookAtRH: right = up x back, up = -[camera + 0], back = eye - target) on the ground: the eye
        // moves away from it, so the view turns toward it
        float ux = -F(cam), uy = -F(cam + 4), uz = -F(cam + 8);
        float bx = ox, by = F(cam + 0x34) - F(target + 4), bz = oz;
        float rx = uy * bz - uz * by, rz = ux * by - uy * bx;
        float rl = std::sqrt(rx * rx + rz * rz);
        if (rl > 1e-4f) {
            rx /= rl;
            rz /= rl;
            float a = sx * kYawRate * dt;
            float co = std::cos(a), si = std::sin(a);
            // offset' = offset cos a - right * |offset| sin a: the same length, turned by a
            WF(cam + 0x30, tx + ox * co - rx * d * si);
            WF(cam + 0x38, tz + oz * co - rz * d * si);
            moved = true;
        }
    }
    // stick up aims up: the eye goes down round the target (tried at 15:19: the other way aimed down); as an angle,
    // so it turns as fast as left and right
    float level = std::atan2(kHeight, c.dist);  // the game's angle
    // the tilt is kept as the stick left it: a wall that pushes the eye close makes the level steep for a moment, and
    // limited then it would stay low, looking up at the character, once the eye is free again
    float angle = std::clamp(level + c.tilt - sy * kPitchRate * dt, kLowest - kLookUp, kHighest);
    if (sy != 0 && dt > 0) c.tilt = angle - level;
    // not tilted: the game's own height and pitch to the bit. Worked out below, they came out a rounding error off in
    // some frames, each of which counted as a move and turned the view to the player at once: it shook until the stick
    // was used (X, 27 Dec 2026)
    const bool level_only = c.tilt == 0;
    if (level_only) angle = level;
    float orbit = level_only ? level : std::max(angle, kLowest);  // the eye's angle round the target
    float look = orbit - angle;               // past the lowest: the view tilts up, the eye stays
    float raise = level_only ? 0 : c.dist * std::tan(orbit) - kHeight;
    float pitch = level_only ? 0 : Pitch(kHeight + raise, c.dist) - Pitch(kHeight, c.dist) + look;
    if ((raise != c.raise || pitch != c.pitch) && dt > 0) {
        // at once: the game eases height and pitch toward their goals over about 35 frames, which would drag the
        // stick; moved together with the goals, the ease is left with the terrain's part
        float turn = pitch - c.pitch;
        WF(cam + 0x34, F(cam + 0x34) - (raise - c.raise));  // y is down
        WF(cam + 0x20, F(cam + 0x20) + turn);
        moved = true;
    }
    c.raise = raise;
    c.pitch = pitch;
    if (moved) {
        // the yaw at the target from the new eye and the point looked at from both (as 0xE0910 and 0xE07A0 have
        // them: yaw atan2(x, z), pitch -atan2(y, ground)), so the view follows at once
        float yaw = std::atan2(tx - F(cam + 0x30), tz - F(cam + 0x38)) + off;
        float lx = F(cam + 0x40) - F(cam + 0x30), lz = F(cam + 0x48) - F(cam + 0x38);
        float h = std::max(std::sqrt(lx * lx + lz * lz), 1.0f);
        WF(cam + 0x24, yaw);
        WF(cam + 0x40, F(cam + 0x30) + std::sin(yaw) * h);
        WF(cam + 0x44, F(cam + 0x34) - std::tan(F(cam + 0x20)) * h);
        WF(cam + 0x48, F(cam + 0x38) + std::cos(yaw) * h);
    }
    if (height && c.raise != 0) WF(height, F(height) - c.raise);  // the height is negative: up
    if (height) {
        // round the target, not straight up: the near and far distances (on the ground) shrink as the eye rises, so it
        // stays about as far away and looks down at the player rather than over the field
        float scale = std::cos(orbit) / std::cos(level);
        WF(height + 4, F(height + 4) * scale);
        WF(height + 8, F(height + 8) * scale);
    }
    return i;
}

// once a session: which follow a turn first ran in, as the game picked it (near, far tell them apart)
static void Note(uint32_t esp) {
    static uint32_t seen = 0;
    uint32_t far_ = ::kernel::R32(esp + 0x14);
    uint32_t bit = far_ == 0x442F0000 ? 1 : far_ == 0x44610000 ? 2 : 4;  // 700 on foot, 900 horse, else
    if (seen & bit) return;
    seen |= bit;
    LOGI("camera_stick: turning a follow with height %.0f, near %.0f, far %.0f", F(esp + 0xC), F(esp + 0x10),
         F(esp + 0x14));
}

// [[hook]] at 0xE5729, the plain follow's call 0xE41D0(camera, target, b, height, near, far, speed): turn the eye
void Dw3CameraFollow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.esp) >= kCameras && g_on) Note(ctx.esp);
    g_follow = Turn(::kernel::R32(ctx.esp), ::kernel::R32(ctx.esp + 4), ctx.esp + 0xC);
}


// [[hook]] at 0xE137B in 0xE1230 (camera in esi), its pitch goal just stored at [esp + 0x14]: as much steeper as the
// raised eye looks down more
void Dw3CameraPitchGoal(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_follow < 0 || ctx.esi != kCameras + uint32_t(g_follow) * kCameraSize) return;
    const Cam& c = g_cam[GuardFollowed() >= 0 ? g_follow + 2 : g_follow];
    if (c.pitch != 0) WF(ctx.esp + 0x14, F(ctx.esp + 0x14) + c.pitch);
}

// [[hook]] at 0xE572E, after the plain follow's call
void Dw3CameraFollowDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_follow = -1;
}
