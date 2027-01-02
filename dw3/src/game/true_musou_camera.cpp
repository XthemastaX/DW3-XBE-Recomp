// The True Musou close-up (Mods screen, mod_true_musou_camera; X's idea from the DW3 Remaster, 24 Dec): when a player
// starts a True Musou, the camera goes in to their head and shoulders, stays, and goes back to where it was.
//
// The game: a player's True Musou (motion 0xAD) at its start frame (0x8B5A6) stops the battle for 126 frames (flag
// 0x800 << player in 0x3E4BC4, counted by 0x705D0) and calls 0xE1EA0(player), a camera move: camera +0xB0 (its frames
// left, counted down by 0xE2EF0) 105, +0xB4 500 away, +0xB8 0.0838 radians a frame, so it turns round the player. While
// +0xB0 is set the follows (0xE41D0, 0xE3D60) call 0xE3C70 instead of their own: it turns the eye (+0x30), keeps it off
// walls (0xE28D0), and looks at the target (+0x40). When it ends the follow goes on from wherever the eye is.
//
// Here: 0xE1EA0 is not called (0x8B5F0); +0xB0 gets the whole freeze, +0xB4 0 (no turn), and 0xE3C70's eye and target are
// written over (0xE3D25, before it works out the angles from them). The path is src/game/true_musou_path.h. The head is
// node 11 of the actor's skeleton: its world matrices (one a frame buffer) at [node + 0x90 / + 0x94], row vectors, x up
// the bone, y through the face (which way: by the unit's yaw +0x54, ahead = sin, cos, as 0xE3D60 puts the eye behind
// it; taken as -y first, the camera showed the back of the head, X 24 Dec). The angle is the one with no wall behind it that shows the face best (an arm may
// be before it); with none, the game's own turn. Units standing between the camera and the head aren't drawn meanwhile
// (0x8BB8E, the list of the actors a view draws).
// A joint Musou keeps the game's camera (JointWaits: its cut-in follows), and "No pause before a Musou attack" skips
// both the freeze and the camera (0x8B5EF).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "core/log.h"
#include "game/true_musou_path.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;
using namespace true_musou;

constexpr uint32_t kCameras = 0x266720, kCameraSize = 0x270, kState = 0x3E4BC4;
constexpr uint32_t kActors = 0x3B0770, kActorUnit = 0xC8, kActorNodes = 0xBC;
constexpr int kSettle = 3;   // frames until both buffers hold the Musou's own pose

bool g_on = false;
uint32_t g_vectors = 0;      // guest: two places for the wall test, and its answers
struct Shot {
    bool on = false, chosen = false;
    uint32_t actor = 0, unit = 0;
    V eye, target;           // the battle's camera
    Head head;
    float angle = 0, far = 170;
    V now;                   // the eye this frame
} g_shot[4];                 // the players', their bodyguards' (guard_musou.cpp)

V Get(uint32_t a) { return {G<float>(a), G<float>(a + 4), G<float>(a + 8)}; }
void Put(uint32_t a, V v) { G<float>(a) = v.x, G<float>(a + 4) = v.y, G<float>(a + 8) = v.z; }

// node n's world matrices, the two buffers' middle; row -1 its place, 0 .. 2 its axes
bool Node(uint32_t actor, int n, int row, V& out) {
    const uint32_t set = R32(actor + kActorNodes);
    const uint32_t nodes = set ? R32(set + 8) : 0;
    if (!nodes || G<uint16_t>(set + 0x14) <= n) return false;
    const uint32_t a = R32(nodes + 0xA0 * uint32_t(n) + 0x90), b = R32(nodes + 0xA0 * uint32_t(n) + 0x94);
    if (!a || !b) return false;
    const uint32_t at = row < 0 ? 0x30u : 0x10u * uint32_t(row);
    out = (Get(a + at) + Get(b + at)) * 0.5f;
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}
bool ReadHead(const Shot& s, Head& h) {
    V up, axis;
    if (!Node(s.actor, 11, -1, h.joint) || !Node(s.actor, 11, 0, up) || !Node(s.actor, 11, 1, axis)) return false;
    if (Len(up) < 0.3f || Len(axis) < 0.3f) return false;
    h.up = up * (1 / Len(up)), h.face = Facing(axis, G<float>(s.unit + 0x54));
    const V from = h.joint - Get(s.unit + 0x160);   // the unit's middle, about 100 over the feet
    return Len(from) < 250;
}

// something solid between two places: the first of it seen from `from`
bool Wall(X86Context& ctx, int player, V from, V to, V& hit) {
    if (!g_vectors && !(g_vectors = mem::AllocSystem(0x40, 16))) return false;
    Put(g_vectors, from), G<float>(g_vectors + 0xC) = 1;
    Put(g_vectors + 0x10, to), G<float>(g_vectors + 0x1C) = 1;
    if (!::kernel::CallGuest(ctx, 0xE28D0, {uint32_t(player), g_vectors, g_vectors + 0x10, g_vectors + 0x20, g_vectors + 0x30, 1})) return false;
    hit = Get(g_vectors + 0x20);
    return true;
}

// the best angle; false: walls all round
bool Choose(X86Context& ctx, int player, uint32_t cam, Shot& s, uint32_t whose) {
    if (!ReadHead(s, s.head)) return false;
    V arms[2][4];
    for (int a = 0; a < 2; a++)
        for (int i = 0; i < 4; i++)
            if (!Node(s.actor, 12 + a + 2 * i, -1, arms[a][i])) return false;
    // as far as it takes for head and shoulders to fill this view's height
    const float wide = std::tan(std::clamp(G<float>(cam + 0x9C), 20.0f, 90.0f) * kPi / 360);
    const float aspect = float(R32(cam + 0xD4)) / float(std::max(2 * R32(cam + 0xD8), 1u));
    s.far = std::clamp(kHalfTall * aspect / wide, 150.0f, 240.0f);
    float best = 1e9f;
    for (int i = 0; i < kAngles; i++) {
        const float angle = kAngle[i] * kPi / 180, cost = Cost(s.head, arms, angle, s.far);
        V hit;
        if (cost >= best || Wall(ctx, player, Aim(s.head), Eye(s.head, angle, s.far + 25), hit)) continue;
        best = cost, s.angle = angle;
    }
    if (best < 1e9f) {
        const float yaw = G<float>(s.unit + 0x54), off = (s.head.face.x * std::sin(yaw) + s.head.face.z * std::cos(yaw));
        LOGI("true musou: player %u's close-up, %.0f degrees from the face, %.0f away (cost %.2f), face to body %.2f", whose, s.angle * 180 / kPi, s.far, best, off);
    }
    return best < 1e9f;
}
}  // namespace

namespace dw3 {
bool& TrueMusouCamera() { return g_on; }
int GuardFollowed();   // four_views.cpp
bool GuardDrawn();     // ... a bodyguard's view is being drawn
bool JointWaits(uint32_t unit);   // xl_warrior.cpp
// the close-up of `unit` (`actor` its model) with player p's camera, or its bodyguard's put there; false: the game's move
bool TrueMusouShot(uint32_t p, bool guard, uint32_t actor, uint32_t unit) {
    Shot& s = g_shot[p + (guard ? 2 : 0)];
    s = {};
    const uint32_t cam = kCameras + kCameraSize * p;
    if (!g_on || (!guard && JointWaits(unit)) || R32(cam + 0xB0)) return false;
    s.on = true, s.actor = actor, s.unit = unit;
    s.eye = s.now = Get(cam + 0x30), s.target = Get(cam + 0x40);
    W32(cam + 0xB0, kFrames + 1);
    G<float>(cam + 0xB4) = 0, G<float>(cam + 0xB8) = 0;
    return true;
}
}  // namespace dw3

// [[hook]] at 0x8B5F0, the call 0xE1EA0(player edi) as a True Musou starts (esi the actor, ebx its unit); on_true
// 0x8B5F5, the call done
bool Dw3TrueMusouStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.edi < 2 && dw3::TrueMusouShot(ctx.edi, false, ctx.esi, ctx.ebx);
}

// [[hook]] at 0xE3D25 in 0xE3C70 (esi the camera), its eye and target set, the angles not yet
void Dw3TrueMusouCamera(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t cam = ctx.esi, i = (cam - kCameras) / kCameraSize;
    if (cam < kCameras || i > 1) return;
    const bool guard = dw3::GuardFollowed() >= 0;   // player i's bodyguard's camera, in its place
    Shot& s = g_shot[i + (guard ? 2 : 0)];
    if (!s.on) return;
    const int n = kFrames + 1 - int(R32(cam + 0xB0));
    // another camera move, or this one is over
    if (n < 0 || n > kFrames || G<float>(cam + 0xB4) != 0 || (n > 1 && !(R32(kState) & (0x800u << i)))) {
        s.on = false;
        return;
    }
    if (!s.chosen && n >= kSettle) {
        if (!Choose(ctx, int(i), cam, s, i + (guard ? 3 : 1))) {   // the game's own turn (0xE1EA0)
            LOGI("true musou: no room for player %u's close-up, the game's camera", i + (guard ? 3 : 1));
            s.on = false;
            Put(cam + 0x30, s.eye);
            G<float>(cam + 0x34) = G<float>(cam + 0x74) - 80, G<float>(cam + 0xB4) = 500, G<float>(cam + 0xB8) = 0.0837758f;
            W32(cam + 0xB0, 0x69);
            return;
        }
        s.chosen = true;
    }
    V eye = s.eye, target = s.target;
    if (s.chosen) {
        Head h;
        if (ReadHead(s, h)) s.head.joint = s.head.joint + (h.joint - s.head.joint) * 0.3f;
        // the hold creeps in a little
        const float p = Part(n - (kSettle - 1) * (n < kFrames / 2)), creep = 1.05f - 0.1f * float(n) / kFrames;
        const V aim = Aim(s.head);
        eye = Between(aim, s.eye, Eye(s.head, s.angle, s.far * creep), p);
        target = s.target + (aim - s.target) * p;
        V hit;
        if (p > 0.05f && p < 0.999f && Wall(ctx, int(i), aim, eye, hit) && Len(hit - aim) > 110) eye = aim + (hit - aim) * 0.92f;
    }
    s.now = eye;
    Put(cam + 0x30, eye), Put(cam + 0x40, target);
}

// [[hook]] at 0x8BB8E in 0x8BAF0 (a view ebx's actors to draw; esi = the actor + 0xD2); on_true 0x8BB99, the next
bool Dw3TrueMusouHide(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx > 1) return false;
    const Shot& s = g_shot[ctx.ebx + (dw3::GuardDrawn() ? 2 : 0)];
    if (!s.on || !s.chosen) return false;
    if (!R32(kCameras + kCameraSize * ctx.ebx + 0xB0) || !(R32(kState) & (0x800u << ctx.ebx))) return false;
    const uint32_t unit = R32(ctx.esi - 0xD2 + kActorUnit);
    if (!unit || unit == s.unit || Len(s.now - s.head.joint) > 330) return false;
    return InTheWay(s.now, s.head.joint, Get(unit + 0x160));
}
