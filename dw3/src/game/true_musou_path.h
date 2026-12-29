// The True Musou close-up's camera path (src/game/true_musou_camera.cpp): pure arithmetic, so it can be checked away from
// the game. World units, y down, as the game's.
#pragma once
#include <algorithm>
#include <cmath>

namespace true_musou {

struct V {
    float x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(V a) { return std::sqrt(Dot(a, a)); }

constexpr int kFrames = 126;            // the game's freeze (0x705D0: over 0x7D)
constexpr int kIn = 34, kOut = 30;      // there and back; the rest is held
constexpr float kHalfTall = 45.0f;      // half the height in the picture: head and shoulders
constexpr float kPi = 3.14159265f;

inline float Ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
// how much of the close-up at frame n (1 .. kFrames): 0 the battle's camera, 1 the close-up
inline float Part(int n) {
    if (n <= kIn) return Ease(float(n - 1) / float(kIn - 1));
    if (n > kFrames - kOut) return Ease(float(kFrames - n) / float(kOut));
    return 1;
}

// the head: joint its place, up along its bone, face the way it looks (both unit vectors)
struct Head {
    V joint, up, face;
};
// the way the face looks from the head's y axis, which runs through the face one way or the other: the way that agrees
// with where the body looks (yaw: ahead is sin, cos, as the game's recentre has it); no pose turns a head further than 90
inline V Facing(V axis, float yaw) {
    const V u = axis * (1 / std::max(Len(axis), 1e-6f));
    return u.x * std::sin(yaw) + u.z * std::cos(yaw) < 0 ? u * -1.0f : u;
}
inline V Aim(const Head& h) { return h.joint + h.up * 3.0f; }
inline V Face(const Head& h) { return h.joint + h.up * 9.0f + h.face * 8.0f; }

// the close-up's eye, turned angle (radians) from the face round the upright axis
inline V Eye(const Head& h, float angle, float far) {
    const float down = std::clamp(h.face.y * 0.45f, -0.05f, 0.17f), flat = std::sqrt(1 - down * down);
    const float yaw = std::atan2(h.face.x, h.face.z) + angle;
    return Aim(h) + V{std::sin(yaw) * flat, down, std::cos(yaw) * flat} * far;
}

// the closest two segments p-q and a-b come; along: where on p-q (0 .. 1)
inline float Gap(V p, V q, V a, V b, float& along) {
    const V d1 = q - p, d2 = b - a, r = p - a;
    const float A = Dot(d1, d1), E = Dot(d2, d2), F = Dot(d2, r), C = Dot(d1, r), B = Dot(d1, d2), D = A * E - B * B;
    float s = D > 1e-6f ? std::clamp((B * F - C * E) / D, 0.0f, 1.0f) : 0, t = E > 1e-6f ? (B * s + F) / E : 0;
    if (t < 0) t = 0, s = std::clamp(-C / std::max(A, 1e-6f), 0.0f, 1.0f);
    else if (t > 1) t = 1, s = std::clamp((B - C) / std::max(A, 1e-6f), 0.0f, 1.0f);
    along = s;
    return Len(p + d1 * s - (a + d2 * t));
}

// what an angle costs: away from the three-quarter view, and an arm (4 joints each, shoulder to wrist) before the face
constexpr int kAngles = 11;
constexpr float kAngle[kAngles] = {25, -25, 12, -12, 38, -38, 0, 50, -50, 62, -62};   // degrees
inline float Cost(const Head& h, const V (*arms)[4], float angle, float far) {
    const V eye = Eye(h, angle, far), face = Face(h);
    float cost = std::fabs(std::fabs(angle) - 25 * kPi / 180) * 1.2f;
    for (int a = 0; a < 2; a++)
        for (int i = 0; i < 3; i++) {
            float along;
            const float gap = Gap(eye, face, arms[a][i], arms[a][i + 1], along), wide = i == 2 ? 19.0f : 16.0f;   // the hand too
            if (along < 0.97f && gap < wide) cost += 0.4f + 2.0f * (1 - gap / wide);
        }
    return cost;
}

// the eye p of the way from the battle's camera (from) to the close-up (to), round the head: the shorter way, so it
// never goes through the character
inline V Between(V centre, V from, V to, float p) {
    const V a = from - centre, b = to - centre;
    const float ra = std::hypot(a.x, a.z), rb = std::hypot(b.x, b.z), ya = std::atan2(a.x, a.z);
    float turn = std::atan2(b.x, b.z) - ya;
    if (turn > kPi) turn -= 2 * kPi;
    if (turn < -kPi) turn += 2 * kPi;
    const float yaw = ya + turn * p, r = ra + (rb - ra) * p;
    return centre + V{std::sin(yaw) * r, a.y + (b.y - a.y) * p, std::cos(yaw) * r};
}

// someone standing at feet (y ignored) is in the way of the picture from eye to the head
inline bool InTheWay(V eye, V head, V feet) {
    const float dx = head.x - eye.x, dz = head.z - eye.z, d = std::hypot(dx, dz);
    if (d < 1) return false;
    const float px = feet.x - eye.x, pz = feet.z - eye.z, ahead = (px * dx + pz * dz) / d, side = std::fabs(px * dz - pz * dx) / d;
    return ahead > -45 && ahead < d - 30 && side < 40 + std::max(ahead, 0.0f) * 0.5f;
}

}  // namespace true_musou
