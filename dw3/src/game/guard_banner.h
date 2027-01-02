// "Player 3 Victorious" and "Player 4 Victorious", the end banners the game doesn't have, made from its own "Player 1
// Victorious" (file 1271, block 0x4D: two TIM2 pictures of 256 x 64 in 16 colours, the glow and the letters on it). The digits
// here are drawn in the letters' style; the glow is worked out from the letters (it fits the game's own to 0.4 of 15 levels).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace guard_banner {

constexpr uint32_t kSize = 9 * 2048, kOne = 0x7797A279;   // a block; FNV-1a of the English "Player 1 Victorious"
constexpr int kWide = 256, kHigh = 64, kGlow = 16 + 64, kText = 8336 + 64;   // the pictures' pixels, two to a byte
constexpr int kDigitRows = 26, kDigitTop = 17;
constexpr const char* kDigits[2][kDigitRows] = {{
    "0000044444444400000",
    "0000488888888840000",
    "000489bdfffec984000",
    "0048aeffedffffb8400",
    "048affda889dfffa840",
    "048effc84489fffd840",
    "48afffd84048effe984",
    "489fffd84048dfff984",
    "048ceea84048effe840",
    "00489884448afffb840",
    "00048448889dffd8400",
    "0000448ccdefeb84000",
    "0000489fffffeb98400",
    "0000048cccdeffeb840",
    "000000488889dfffa84",
    "004444044448afffd84",
    "0488884000489effe84",
    "489cc98400048efff84",
    "48dffd8400489fffe84",
    "48fffe840048afffc84",
    "48effd844488dfff984",
    "48bffea8889cfffb840",
    "048beffedefffda8400",
    "00489cdfffedb884000",
    "0004888888888440000",
    "0000444444444000000",
}, {
    "00000000000044400000",
    "00000000000488840000",
    "000000000048dfe84000",
    "00000000048cffe84000",
    "0000000048cfffe84000",
    "000000048bffffe84000",
    "00000048affeffe84000",
    "00000489efcbffe84000",
    "0000048dfd8bffe84000",
    "000048cfe98bffe84000",
    "00048bfe988bffe84000",
    "0048bffa848bffe84000",
    "048affb8448bffe98400",
    "489efc88888bffe88840",
    "48dfeaaaaaacffeaaa84",
    "48ffffffffffffffff84",
    "48ffffffffffffffff84",
    "48bbbbbbbbbcffebbb84",
    "04888888888bffe88840",
    "00444444448bffe98400",
    "00000000048bffe84000",
    "00000000048bffe84000",
    "00000000048bffe84000",
    "00000000048bffe84000",
    "00000000004888840000",
    "00000000000444400000",
}};

inline uint32_t Sum(const uint8_t* d) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < kSize; i++) h = (h ^ d[i]) * 16777619u;
    return h;
}

// the block for player 3 or 4 from `one`, player 1's; empty when that isn't the English one
inline std::vector<uint8_t> Make(const uint8_t* one, int player) {
    if (player < 3 || player > 4 || Sum(one) != kOne) return {};
    // "Player" at 3 to 87 and "Victorious" at 112 to 250 of the 1's, 5 free on both sides of the digit
    constexpr int kName = 3, kNameWide = 85, kWord = 112, kWordWide = 139, kGap = 5, kRim = 2;
    const auto digit = kDigits[player - 3];
    const int wide = int(std::strlen(digit[0])) - 2 * kRim, left = (kWide - kNameWide - kWordWide - 2 * kGap - wide) / 2;
    const int at = left + kNameWide + kGap, word = at + wide + kGap;
    std::vector<uint8_t> text(kWide * kHigh);
    const auto was = [&](int x, int y) { return one[kText + (y * kWide + x) / 2] >> (x & 1 ? 4 : 0) & 15; };
    for (int y = 0; y < kHigh; y++) {
        for (int x = 0; x < kNameWide; x++) text[y * kWide + left + x] = uint8_t(was(kName + x, y));
        for (int x = 0; x < kWordWide; x++) text[y * kWide + word + x] = uint8_t(was(kWord + x, y));
    }
    for (int y = 0; y < kDigitRows; y++)
        for (int x = 0; digit[y][x]; x++) {
            const char c = digit[y][x];
            uint8_t& to = text[(kDigitTop + y) * kWide + at - kRim + x];
            to = std::max(to, uint8_t(c <= '9' ? c - '0' : c - 'a' + 10));
        }
    // the glow: the letters 2 wider all round, blurred
    constexpr int kReach = 12;
    float weight[2 * kReach + 1], all = 0;
    for (int i = -kReach; i <= kReach; i++) all += weight[i + kReach] = std::exp(-float(i * i) / (2 * 2.5f * 2.5f));
    std::vector<float> fat(text.size()), rows(text.size()), glow(text.size());
    const auto in = [](int x, int y) { return x >= 0 && x < kWide && y >= 0 && y < kHigh; };
    const auto each = [&](auto what) {
        for (int y = 0; y < kHigh; y++)
            for (int x = 0; x < kWide; x++) what(x, y, size_t(y * kWide + x));
    };
    each([&](int x, int y, size_t i) {
        for (int v = -2; v <= 2; v++)
            for (int u = -2; u <= 2; u++)
                if (u * u + v * v <= 4 && in(x + u, y + v)) fat[i] = std::max(fat[i], float(text[(y + v) * kWide + x + u]));
    });
    each([&](int x, int y, size_t i) {
        for (int v = -kReach; v <= kReach; v++)
            if (in(x, y + v)) rows[i] += fat[(y + v) * kWide + x] * weight[v + kReach] / all;
    });
    each([&](int x, int y, size_t i) {
        for (int u = -kReach; u <= kReach; u++)
            if (in(x + u, y)) glow[i] += rows[y * kWide + x + u] * weight[u + kReach] / all;
    });
    std::vector<uint8_t> out(one, one + kSize);
    for (size_t i = 0; i < text.size(); i += 2) {
        const auto level = [&](size_t k) { return uint8_t(std::min(15, int(glow[k] * 1.06f + 0.5f))); };
        out[kText + i / 2] = uint8_t(text[i] | text[i + 1] << 4);
        out[kGlow + i / 2] = uint8_t(level(i) | level(i + 1) << 4);
    }
    return out;
}

}  // namespace guard_banner
