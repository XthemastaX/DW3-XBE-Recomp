// Three and four players: where somebody comes back at a gate (guard_players.cpp). The gate's own square (5000 wide) lies outside
// the battle: 0x3743D0 marks it 4, the AI neither sees nor leads anybody there, and the reinforcements only march out of it. So the
// lane is followed from the place they come from to the first open ground inside.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
// `call` runs a routine of the game; 0x20 bytes at `room` for its arguments. False: no way in was found, x and z stay
template <class Call>
bool InsideGate(Call call, uint32_t room, float& x, float& z) {
    constexpr int kStep = 500, kCell = 5000 / kStep;     // narrow lanes need steps that short
    constexpr int kHigh = 80000 / kStep, kWide = 2 * kHigh;   // map 6 is 40000 by 160000
    constexpr size_t kMost = 6000;
    constexpr uint32_t kWalls = 0x26;                    // what stops somebody on the ground
    const auto flag = [&](int a, int b, uint32_t what) {
        return call(0x40030, {uint32_t(a / kCell * 2 + 1), uint32_t(b / kCell * 2 + 1), what}) != 0;
    };
    const auto there = [&](int a, int b) {
        return a > 0 && b > 0 && a < kHigh && b < kWide && !call(0x3FFB0, {uint32_t(a / kCell), uint32_t(b / kCell)}) && !flag(a, b, 1);
    };
    const auto outside = [&](int a, int b) { return there(a, b) && flag(a, b, 4); };
    const auto clear = [&](int a, int b, int to_a, int to_b) {
        const int ca = a / kCell, cb = b / kCell, to_ca = to_a / kCell, to_cb = to_b / kCell;
        if ((ca != to_ca || cb != to_cb) && call(0x40030, {uint32_t(ca + to_ca + 1), uint32_t(cb + to_cb + 1), 1})) return false;
        const float line[8] = {float(a * kStep), 0, float(b * kStep), 1, float(to_a * kStep), 0, float(to_b * kStep), 1};
        for (uint32_t i = 0; i < 8; i++) ::kernel::G<float>(room + i * 4) = line[i];
        return !(call(0x3F2A0, {room, room + 0x10, 0}) & kWalls);
    };
    constexpr int kWay[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const int from_a = int(x / kStep), from_b = int(z / kStep);
    if (!outside(from_a, from_b)) return false;
    std::vector<uint8_t> seen(kHigh * kWide);
    std::vector<int> next{from_a * kWide + from_b};
    seen[next[0]] = 1;
    int found = -1;   // the first one inside, when none lies deeper
    for (size_t i = 0; i < next.size() && i < kMost; i++) {
        const int a = next[i] / kWide, b = next[i] % kWide;
        // the middle of a square of 1000 that is free
        if (a % 2 && b % 2 && !outside(a, b) && !call(0x3FF70, {uint32_t(a / 2), uint32_t(b / 2), 1})) {
            if (found < 0) found = next[i];
            bool deep = true;   // the gate's square isn't right beside it
            for (const auto& w : kWay) deep = deep && !outside(a + w[0] * 2, b + w[1] * 2);
            if (deep) { found = next[i]; break; }
        }
        for (const auto& w : kWay) {
            const int to_a = a + w[0], to_b = b + w[1];
            if (!there(to_a, to_b) || seen[to_a * kWide + to_b] || !clear(a, b, to_a, to_b)) continue;
            seen[to_a * kWide + to_b] = 1;
            next.push_back(to_a * kWide + to_b);
        }
    }
    if (found < 0) return false;
    x = float(found / kWide * kStep), z = float(found % kWide * kStep);
    return true;
}
}  // namespace dw3
