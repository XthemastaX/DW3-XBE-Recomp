// Hu Tao's hands on the staff (src/game/hutao.cpp): pure arithmetic on an actor's local matrices, so it can be checked away
// from the game (tools\mods\genshin\preview_grip.py).
// Zhao Yun's motions turn joints; the spear hangs from the right hand's grip (node 32), the left hand meets it only with
// arms of his length, and both fists close to the size HIS hand makes. With hers: the staff stays where her right hand
// puts it (eased forward where it would cut into her coat), and each hand that holds it in his motion is turned in line
// with the shaft (as far as a wrist goes), brought onto it by its shoulder and elbow, and closed around it with the grip
// fitted to her own hand.
#pragma once
#include <algorithm>
#include <cmath>

namespace hutao_grip {

struct V {
    double x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V Cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double Len(V a) { return std::sqrt(Dot(a, a)); }
inline V Unit(V a) { return a * (1 / std::max(Len(a), 1e-9)); }

struct M {   // the game's: row vectors, r the three axes, t the place
    V r[3], t;
};
inline V Turn(V v, const M& m) { return m.r[0] * v.x + m.r[1] * v.y + m.r[2] * v.z; }
inline M Mul(const M& a, const M& b) { return {{Turn(a.r[0], b), Turn(a.r[1], b), Turn(a.r[2], b)}, Turn(a.t, b) + b.t}; }
inline M Back(const M& m) {   // the inverse turn
    return {{{m.r[0].x, m.r[1].x, m.r[2].x}, {m.r[0].y, m.r[1].y, m.r[2].y}, {m.r[0].z, m.r[1].z, m.r[2].z}}, {}};
}
inline M Axes(const M& m) { return {{m.r[0], m.r[1], m.r[2]}, {}}; }
inline M About(V axis, double angle) {   // axis a unit vector
    const double s = std::sin(angle), c = std::cos(angle), k = 1 - c;
    const V v = axis;
    return {{{c + v.x * v.x * k, v.z * s + v.x * v.y * k, -v.y * s + v.x * v.z * k},
             {-v.z * s + v.x * v.y * k, c + v.y * v.y * k, v.x * s + v.y * v.z * k},
             {v.y * s + v.x * v.z * k, -v.x * s + v.y * v.z * k, c + v.z * v.z * k}}, {}};
}
inline double Angle(V a, V b) { return std::atan2(Len(Cross(a, b)), Dot(a, b)); }
inline M Between(V a, V b, double part = 1, double most = 10) {   // the shortest turn taking a's direction to b's
    const V n = Cross(a, b);
    if (Len(n) < 1e-9 * Len(a) * Len(b)) return About({1, 0, 0}, 0);
    return About(Unit(n), std::min(Angle(a, b), most) * part);
}
inline M Euler(V a) {   // the game's joint turn: about x, then y, then z
    return Mul(Mul(About({1, 0, 0}, a.x), About({0, 1, 0}, a.y)), About({0, 0, 1}, a.z));
}
inline double Smooth(double x, double lo, double hi) {
    const double t = std::clamp((x - lo) / (hi - lo), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

// an arm's nodes from the chest (node 10) down to the grip, then the thumb's two joints, index + middle, ring + little
constexpr int kArm = 9, kAll = 15;
constexpr int kLeft[kAll] = {63, 13, 65, 15, 17, 67, 19, 69, 33, 21, 23, 25, 27, 29, 31};
constexpr int kRight[kAll] = {62, 12, 64, 14, 16, 66, 18, 68, 32, 20, 22, 24, 26, 28, 30};
// Zhao Yun's joint offsets along each arm (the grips' are the motion's)
constexpr double kHisHand = 9.57;
constexpr V kHisLeft[kArm] = {{32.9, 0.881, 0}, {}, {20.78, -0.141, 0}, {}, {27.35, 0, 0}, {20.88, 0, 0.653}, {}, {kHisHand, 0, 0}, {}};
constexpr V kHisRight[kArm] = {{32.88, 0.845, 0}, {}, {20.78, 0, 0}, {}, {27.35, 0, 0}, {20.88, 0, -0.683}, {}, {kHisHand, 0, 0}, {}};

// her right hand closed on the staff (the left is its mirror): the shaft's middle from the wrist (it runs along the
// wrist's y, the palm is at +z) and the six finger joints' turns. Fitted to her mesh: skin on the shaft, none inside it
constexpr V kShaft = {5.42, 0, 3.22};
constexpr V kClosed[6] = {{-0.65, 0.55, -0.58}, {0, 0, -0.54}, {0, 0, -0.97}, {0, 0, -0.77}, {0, 0, -0.62}, {0, 0, -0.5}};

// the officer's joint offsets and her fitted hand (Hu Tao's here; Raiden Shogun's for Guan Yu: src/game/raiden.cpp). coat: the
// half width and depth of the front the shaft is kept clear of
struct Fit {
    V his_left[kArm], his_right[kArm], shaft, closed[6];
    double wide, deep;
    double turn = 0.6;   // as far as the wrist goes to lie in line with the shaft
};
constexpr Fit kHuTao = {{kHisLeft[0], kHisLeft[1], kHisLeft[2], kHisLeft[3], kHisLeft[4], kHisLeft[5], kHisLeft[6], kHisLeft[7], kHisLeft[8]},
                        {kHisRight[0], kHisRight[1], kHisRight[2], kHisRight[3], kHisRight[4], kHisRight[5], kHisRight[6], kHisRight[7], kHisRight[8]},
                        kShaft, {kClosed[0], kClosed[1], kClosed[2], kClosed[3], kClosed[4], kClosed[5]}, 16.5, 12.8};

// Raiden Shogun for Guan Yu: his rig's offsets, her fist fitted to her polearm (tools\mods\raiden\grip_fit.py)
constexpr double kGuanYuHand = 12.946;
constexpr Fit kRaiden = {{{31.163, 4.123, 0}, {}, {26.873, 0, 0}, {}, {27.005, 0, 0}, {26.641, 0, 0}, {}, {kGuanYuHand, 0, 0}, {}},
                         {{31.163, 4.123, 0}, {}, {26.873, 0, 0}, {}, {27.005, 0, 0}, {26.641, 0, 0}, {}, {kGuanYuHand, 0, 0}, {}},
                         {5.33, 0, 3.05},
                         {{-2.409, 0.624, -0.546}, {0, 0, 0.1}, {0, 0, -1.204}, {0, 0, -0.855}, {0, 0, -0.964}, {0, 0, -0.607}}, 14, 16};

// Ma Chao's costume: his rig's offsets, her fist fitted to her staff (tools\mods\starrail\grip_fit.py)
constexpr double kMaChaoHand = 9.342;
constexpr Fit kGuinaifen = {{{32.115, 0.86, 0}, {}, {20.28, -0.137, 0}, {}, {30.046, 0, 0}, {22.849, 0, 0.637}, {}, {kMaChaoHand, 0, 0}, {}},
                            {{32.092, 0.825, 0}, {}, {20.28, 0, 0}, {}, {30.003, 0, 0}, {22.882, 0, -0.667}, {}, {kMaChaoHand, 0, 0}, {}},
                            {4.368, 0, 3.325},
                            {{-1.38, 0.742, -0.254}, {0, 0, 0.1}, {0, 0, -1.413}, {0, 0, -0.649}, {0, 0, -1.022}, {0, 0, -0.688}}, 13, 12, 0.8};

struct Arm {
    M l[kAll];   // local matrices; l[8].t the motion's
};
inline void Chain(const M (&l)[kArm], M (&w)[kArm]) {
    w[0] = l[0];
    for (int i = 1; i < kArm; i++) w[i] = Mul(l[i], w[i - 1]);
}

// one hand onto the shaft through S along D, the part `by` of the way. side: 1 the right hand, -1 the left; fist: the
// middle of the fist as the motion has it
inline void Hold(Arm& a, double side, V S, V D, V fist, double by, const Fit& fit) {
    M l[kArm], w[kArm];
    for (int i = 0; i < kArm; i++) l[i] = a.l[i];
    Chain(l, w);
    const V C = w[3].t, E = w[4].t, H = w[6].t;
    // the hand's line across the palm, taken towards the shaft's (either way round)
    const V across = w[6].r[1];
    const V line = Dot(across, D) < 0 ? D * -1 : D;
    const double open = Angle(across, line), fits = 1 - Smooth(open, 1.15, 1.45);   // 66 .. 83 degrees: it lies along the hand
    const M hand = Mul(Axes(w[6]), Between(across, line, by * fits, fit.turn));
    const double close = by * fits;
    const V middle = {fit.shaft.x, fit.shaft.y, fit.shaft.z * side};
    const V P = Turn(middle, hand) * fits + (fist - H) * (1 - fits);

    const double la = Len(E - C), lb = Len(H - E), reach = (la + lb) * 0.995;
    double t = Dot(fist - S, D);
    const V c = C + P;   // where the shoulder would be if the fist were the arm's end
    const double tc = Dot(c - S, D), h = Len(c - S - D * tc);
    if (h < reach) {
        const double m = std::sqrt(reach * reach - h * h);
        t = std::clamp(t, tc - m, tc + m);
    } else {
        t = tc;
    }
    const V to = H + (S + D * t - P - H) * by - C;
    double d = Len(to);
    if (d < 1e-3) return;
    const V n = to * (1 / d);
    d = std::clamp(d, std::fabs(la - lb) + 0.01, std::max(reach, std::min(Len(H - C), la + lb)));
    const double x = (la * la - lb * lb + d * d) / (2 * d), y = std::sqrt(std::max(la * la - x * x, 0.0));
    const V bend = E - C - n * Dot(E - C, n);   // the elbow stays on the side it was
    if (Len(bend) < 1e-3) return;
    const V to_elbow = n * x + Unit(bend) * y, to_hand = n * d - to_elbow;
    const M turn1 = Between(E - C, to_elbow), turn2 = Between(Turn(H - E, turn1), to_hand);
    const M arm = Mul(Axes(w[3]), turn1), fore = Mul(Mul(Axes(w[4]), turn1), turn2);
    auto put = [](M& local, const M& world, const M& parent) {
        const M q = Mul(world, Back(parent));
        for (int i = 0; i < 3; i++) local.r[i] = q.r[i];
    };
    put(a.l[3], arm, Axes(w[2]));
    put(a.l[4], fore, arm);
    put(a.l[6], hand, Mul(Axes(a.l[5]), fore));
    for (int k = 0; k < 6; k++) {
        const V e = fit.closed[k];
        const M shut = Euler({e.x * side, e.y * side, e.z});
        M& f = a.l[kArm + k];
        V r0 = f.r[0] * (1 - close) + shut.r[0] * close, r1 = f.r[1] * (1 - close) + shut.r[1] * close;
        if (Len(Cross(r0, r1)) < 0.05) continue;
        r0 = Unit(r0), r1 = Unit(r1 - r0 * Dot(r0, r1));
        f.r[0] = r0, f.r[1] = r1, f.r[2] = Cross(r0, r1);
    }
}

// how far forward (chest frame: x up, y back, z to her right) the shaft has to come to clear the front of her coat, when it
// crosses in front of her; his broader shoulders carry it clear of him
inline double Forward(V S, V D, const Fit& fit) {
    const double crosses = Smooth(std::fabs(D.z), 0.4, 0.7);
    if (crosses <= 0) return 0;
    const double front = 1 - Smooth((S - D * (S.z / D.z)).y, -5, 1);   // not when it passes behind or through her middle
    double need = 0;
    for (double at = -36; at <= 180; at += 2) {
        const V p = S + D * at;
        if (std::fabs(p.z) >= fit.wide) continue;
        const double q = p.z / fit.wide, coat = fit.deep * std::sqrt(1 - q * q * q * q) + 1.9;   // the shaft's radius and a little
        need = std::max(need, (p.y + coat) * Smooth(p.x, -26, -16) * (1 - Smooth(p.x, 30, 42)));
    }
    return std::min(need, 10.0) * crosses * front;
}

// both arms; hand: her hand's size / his. The grips' places come out at her size, with the staff where her right hand had it.
// Returns how far the left hand was put on the shaft (0 none .. 1)
inline double Solve(Arm& left, Arm& right, double hand, const Fit& fit = kHuTao) {
    M hl[kArm], hr[kArm], zl[kArm], zr[kArm];
    for (int i = 0; i < kArm; i++) {
        hl[i] = left.l[i], hr[i] = right.l[i];
        if (i < 8) hl[i].t = fit.his_left[i], hr[i].t = fit.his_right[i];
    }
    Chain(hl, zl), Chain(hr, zr);
    // the grips: the part of the place along the shaft (the spear sliding through the hand) stays, the rest is hand size
    M& staff = right.l[8];
    const V dir = Unit(staff.r[0]), along = dir * Dot(staff.t, dir);
    staff.t = (staff.t - along) * hand + along;
    left.l[8].t = left.l[8].t * hand;

    M l[kArm], r[kArm];
    for (int i = 0; i < kArm; i++) l[i] = left.l[i], r[i] = right.l[i];
    M wl[kArm], wr[kArm];
    Chain(l, wl), Chain(r, wr);
    M held = wr[8];
    const V D = Unit(held.r[0]);

    // his right fist on the shaft? (a toss lets go)
    auto off = [](V p, const M& shaft, double* at = nullptr) {
        const V d = Unit(shaft.r[0]), v = p - shaft.t;
        if (at) *at = Dot(v, d);
        return Len(v - d * Dot(v, d));
    };
    const double on_r = 1 - Smooth(off(Turn({0, 0, 3}, zr[7]) + zr[7].t, zr[8]), 6, 10);
    held.t.y -= Forward(held.t, D, fit) * on_r;
    const V S = held.t;
    if (on_r > 1e-3) {
        Hold(right, 1, S, D, Turn({0, 0, 3 * hand}, wr[7]) + wr[7].t, on_r, fit);
        for (int i = 0; i < kArm; i++) r[i] = right.l[i];
        Chain(r, wr);
        const M back = Back(wr[7]);   // the staff where it was
        staff = Mul(Axes(held), back);
        staff.t = Turn(held.t - wr[7].t, back);
    }
    double at = 0;
    const double o = off(zl[8].t, zr[8], &at);
    const double on_l = (1 - Smooth(o, 7, 13)) * Smooth(std::fabs(at), 4, 10);
    if (on_l > 1e-3) Hold(left, -1, S, D, wl[8].t, on_l, fit);
    return on_l;
}

}  // namespace hutao_grip
