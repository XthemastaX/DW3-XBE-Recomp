// XL's combo grade and combo points (notes\xl_challenge.md; XL SLUS_206.17 0x245A10 on a hit, 0x2452B0 grading,
// 0x244520 per frame, 0x2439F0 reset). Each player's combo is graded 0-100 while it lasts: points for the kinds of
// attack used (each counted once a combo), for what was hit and its state, plus a bonus for how many different
// attacks were mixed in. Reaching 50 is a Good, 80 a Great, 100 a Perfect (a Perfect can repeat: the next hit starts a
// new chain carrying 1-5 points). When the combo ends, a grade of 30 or more (or any Perfect) adds grade + 100 a
// Perfect to the combo points total (99999 at most; XL's Musou Armor unlocks there), kept in xl_items.bin beside the
// XL items. The battle's Good / Great / Perfect counts feed XL's results bonus (100, 25 and 10 each, 3000 at most).
// XL's Seven Stars Blade (XL item 31, here 33) is meant to add 10 to the grade (its flag, set on each hit, 0x245AB0); XL
// reads the mask's low byte for it, so it is always 0 there: ported as meant.
//
// On screen as XL draws it (0x244230, 0x2452B0 / 0x2457C0, 0x244700, 0x2449C0, 0x244CB0, 0x2450B0, 0x244E70): the grade
// and "points" while the combo lasts, GOOD / GREAT! / PERFECT!! with their streak, burst and fire balls. The pieces
// are XL's picture 2039 in five palettes of its HUD picture (combo_116.tm2 ... combo_11a.tm2 in the XL overlay folder,
// written by tools/xl/port_musou_battles.py), made textures at each battle's start with the game's converter
// (0xD8B50) and drawn as the game's sprite packets (0xC9460, sent by 0xE7390) from the HUD's per player draw (0x433C0).
// The results bonus goes into the battle points (0x86A4A); Musou Armor is earned at 99999 (MusouArmor).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
void XlBeastTextureStale();                            // src/game/xl_items.cpp
void XlLightTextureStale();                            // src/game/xl_warrior.cpp
}
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
bool XlHasItem(uint32_t unit, uint32_t item);   // src/game/xl_items.cpp
}

namespace {
// the Xbox's player control records (0x60 each): + 0x24 the player's unit
constexpr uint32_t kPlayers = 0x5428B8, kPlayerSize = 0x60, kPlayerUnit = 0x24;
// unit fields (XL's + 0x10 past + 0x198)
constexpr uint32_t kMotion = 0x3C, kState = 0x1A8, kClass = 0x242, kFlag243 = 0x243, kId = 0x251;
constexpr uint32_t kAttackFlags = 4;   // the hit's attack info

// XL's tables (SLUS 0x2CEAF0-0x2CEB14)
constexpr int kGradeTable[13] = {0, 0, 0, 2, 4, 7, 10, 15, 20, 25, 30, 40, 50};   // by distinct attack kinds

constexpr uint8_t kPerfectEnd = 0x5C, kGreatEnd = 0x50, kGoodEnd = 0x41;

struct Combo {
    uint8_t perfect_timer = kPerfectEnd, great_shown = 0, great_timer = kGreatEnd, good_shown = 0,
            good_timer = kGoodEnd;
    uint8_t window = 0;   // frames left in the combo (0x5C after a hit)
    int16_t curve = 0;    // attack-kind points, through Curve()
    int16_t base = 0;     // points, 100 at most
    uint32_t chain = 0;   // Perfects; odd: a Perfect reached, waiting for the next hit
    uint32_t mask = 0;    // kinds used: bits 0-18 attacks, 19-22 what was hit, 23 its state
    uint8_t slide = 0;    // the gauge's "points" sliding in (0-10)
    uint8_t pop = 0;      // the grade's number popping (0-15; back to 0 when it changes)
    bool bonus = false;   // the attacker has the Seven Stars Blade
};
Combo g_combo[2];
int g_perfects[2], g_greats[2], g_goods[2];   // this battle's
uint32_t g_total = 0;                          // the combo points total

int Curve(int c) { return c < 3 ? 0 : (c - 2) * 2; }

void AddBase(Combo& s, int v) {
    if (v > 0) s.base = int16_t(std::min(s.base + v, 100)), s.pop = 0;
}

// an attack kind's bit, its points through the curve
void Kind(Combo& s, uint32_t bit, int weight) {
    if (s.mask & bit) return;
    s.mask |= bit;
    int before = Curve(s.curve);
    s.curve = int16_t(std::min(s.curve + weight, 26));
    AddBase(s, Curve(s.curve) - before);
}

int Kinds(const Combo& s) {
    int n = 0;
    for (int i = 0; i < 19 && n < 12; i++)
        if (s.mask & (1u << i)) n++;
    return n;
}

// XL's grade: -1 with nothing yet, else 100 at most
int Grade(const Combo& s) {
    int g = s.base + kGradeTable[Kinds(s)];
    if (g == 0) return -1;
    if (s.bonus) g += 10;   // the Seven Stars Blade (XL 0x2437D0: after the -1 test)
    return std::min(g, 100);
}

int PlayerOf(uint32_t unit) {
    for (int p = 0; p < 2; p++)
        if (::kernel::R32(kPlayers + p * kPlayerSize + kPlayerUnit) == unit) return p;
    return -1;
}

// ---- drawing ----
constexpr uint32_t kConvert = 0xD8B50;   // (TIM2 file, place, &next place, id, 1) -> the texture's TEX0 (edx:eax)
constexpr uint32_t kSprite = 0xC9460;    // (sprite, tex0 lo, hi, x, y, z, u, v, w, h, blend, 0, 1)
constexpr uint32_t kPacket = 0xC8B60;    // (packet, length in 16 bytes after its header)
constexpr uint32_t kSend = 0xE7390;      // (list, packet, length in 16 bytes, 0, 0, 0)
constexpr uint32_t kBuffer = 0x5982A0;   // the frame's buffer (0 / 1)
constexpr uint32_t kLists = 0x456BC0;    // the HUD's draw list a buffer (32 bytes each)
constexpr uint32_t kSplit = 0x3E4BC4;    // bit 0x400: split screen
constexpr uint32_t kNormal = 2, kAdd = 1;  // blend modes (table 0x2655C0: 0x44, 0x48)
// the HUD's depth: XL's own HUD text's (0xFFE3, 1 - z / 65536 = 0.0005: the band src/game/taller_view.cpp and the 16:9
// extension treat as HUD, in front of 3D). 0x2000 was depth 0.875: behind models and not squeezed with the HUD in 16:9.
constexpr uint32_t kZ = 0xFFE3;
constexpr uint32_t kPlaceFirst = 16000;  // texture memory past what battles use (64 blocks a picture, then its palette)
constexpr uint32_t kIdFirst = 0x290;     // texture ids past the game's
constexpr int kSpriteSize = 0xA0, kMaxSprites = 38;
// the packets: the HUD's draw chain keeps PS2-style 28-bit addresses, so they live low, in .xlitem's spare memory
// (tools/xl/items_xbe.py: + 0x29200 to + 0x30000, under XL's item pictures): player, buffer
constexpr uint32_t kPacketsAt = 0x5DB200, kPacketSize = 0x10 + kMaxSprites * kSpriteSize;
static_assert(kPacketsAt + 4 * kPacketSize <= 0x5E2000, "past the spare memory");
enum Pal { kGold, kLetters, kBurst, kStreak, kBalls, kPals };

struct Textures {
    bool tried = false, stale = true;
    std::vector<uint8_t> file[kPals];
    uint32_t guest[kPals] = {};   // the files in guest memory
    uint32_t tex0[kPals][2] = {}; // the converted textures' registers
    uint32_t next = 0;            // guest dword for the converter's next place
    uint32_t packets[2][2] = {};  // player, buffer
} g_tex;

bool LoadFiles() {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) {   // (a pack switched: its pictures read again)
        g_tex.tried = false, g_tex.stale = true;
        for (uint32_t& a : g_tex.guest) a = 0;
    }
    if (g_tex.tried) return g_tex.guest[0] != 0;
    g_tex.tried = true;
    for (int i = 0; i < kPals; i++) {
        char name[32];
        std::snprintf(name, sizeof(name), "combo_%x.tm2", 0x116 + i);
        std::ifstream f(dw3::XlRunanFile(name), std::ios::binary);   // (German: the German XL disc's "punkte")
        g_tex.file[i].assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (g_tex.file[i].size() < 64 || std::memcmp(g_tex.file[i].data(), "TIM2", 4) != 0) {
            LOGW("combo: %s missing, no combo display", name);
            return false;
        }
    }
    for (int i = 0; i < kPals; i++) {
        uint32_t size = uint32_t(g_tex.file[i].size() + 15) & ~15u;
        g_tex.guest[i] = mem::AllocSystem(size, 64);
        if (!g_tex.guest[i]) return false;
        std::memcpy(::kernel::HostPtr(g_tex.guest[i]), g_tex.file[i].data(), g_tex.file[i].size());
    }
    g_tex.next = mem::AllocSystem(16, 16);
    for (auto& pl : g_tex.packets)
        for (auto& b : pl) b = kPacketsAt + uint32_t(&b - &g_tex.packets[0][0]) * kPacketSize;
    return g_tex.next != 0;
}

// the five textures, once a battle (the battle's start may drop what textures were there)
bool Ready(X86Context& ctx) {
    if (!LoadFiles()) return false;
    if (!g_tex.stale) return true;
    uint32_t place = kPlaceFirst;
    for (int i = 0; i < kPals; i++) {
        ::kernel::W32(g_tex.next, 0);
        uint64_t t = ::kernel::CallGuest64(ctx, kConvert, {g_tex.guest[i], place, g_tex.next, kIdFirst + i, 1});
        // as the game's own 0xD8410(lo, hi, 2) after each conversion
        g_tex.tex0[i][0] = uint32_t(t);
        g_tex.tex0[i][1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
        uint32_t n = ::kernel::R32(g_tex.next);
        place = n > place ? n : place + 0x48;
    }
    g_tex.stale = false;
    LOGI("combo: textures made (%u..%u)", kPlaceFirst, place);
    return true;
}

// a frame's sprites for one player
struct Batch {
    X86Context& ctx;
    uint32_t packet;
    int n = 0;
    // a quad showing the picture's (u, v, w, h) over (x0, y0)-(x1, y1), alpha 0-128
    void Quad(int pal, uint32_t blend, int u, int v, int w, int h, int x0, int y0, int x1, int y1, int alpha) {
        if (n >= kMaxSprites || alpha <= 0 || x1 <= x0 || y1 <= y0) return;
        uint32_t sp = packet + 0x10 + uint32_t(n) * kSpriteSize;
        ::kernel::CallGuest(ctx, kSprite,
                            {sp, g_tex.tex0[pal][0], g_tex.tex0[pal][1], uint32_t(x0), uint32_t(y0), kZ, uint32_t(u),
                             uint32_t(v), uint32_t(w), uint32_t(h), blend, 0, 1});
        // the screen corners (the builder made them the texture's size)
        ::kernel::G<uint16_t>(sp + 0x80) = uint16_t(x0 << 4);
        ::kernel::G<uint16_t>(sp + 0x82) = uint16_t(y0 << 4);
        ::kernel::G<uint16_t>(sp + 0x90) = uint16_t(x1 << 4);
        ::kernel::G<uint16_t>(sp + 0x92) = uint16_t(y1 << 4);
        ::kernel::G<uint8_t>(sp + 0x73) = uint8_t(std::min(alpha, 128));
        n++;
    }
    void Send(uint32_t buffer) {
        if (!n) return;
        ::kernel::CallGuest(ctx, kPacket, {packet, uint32_t(n * kSpriteSize / 16)});
        ::kernel::CallGuest(ctx, kSend, {kLists + buffer * 32, packet, uint32_t(n * kSpriteSize / 16 + 1), 0, 0, 0});
    }
};

// XL's picture: digits (u, w; v 0, h 32), "points" (176, 0, 80, 32), letters G O D R E A T P F C (v 32, 24 x 32),
// "!" (240, 32, 16, 32), the burst (0, 64, 128, 64), the streak (128, 64, 128, 24), the balls (128 + 42 f, 88, 42, 40)
constexpr int kDigitU[10] = {2, 22, 37, 52, 68, 85, 99, 116, 131, 147};
constexpr int kDigitW[10] = {18, 10, 14, 14, 16, 13, 17, 13, 16, 16};
constexpr int kPerfectU[7] = {169, 97, 73, 193, 97, 217, 145}, kGreatU[5] = {1, 73, 97, 121, 145};
constexpr int kGoodU[4] = {1, 25, 25, 49};
uint32_t g_rand = 1;
int Rand() { return int((g_rand = g_rand * 1103515245u + 12345u) >> 16 & 0x7FFF); }

void Gauge(Batch& b, Combo& s, bool split) {
    int n = Grade(s);
    if (n < 30 && s.chain == 0) return;
    if (s.perfect_timer < kPerfectEnd) n = 100, s.pop = 15;
    int a = s.window < 60 ? s.window * 128 / 60 : 128;
    int y0 = split ? 134 : 204, y1 = split ? 158 : 236;
    int x0 = 100;
    if (s.slide < 10) s.slide++, x0 = s.slide * 180 / 10 - 80;
    b.Quad(kGold, kNormal, 176, 0, 80, 32, x0, y0, x0 + 80, y1, a);
    int digits[3], count = 0;
    if (n < 0) digits[count++] = 0;
    else {
        digits[count++] = n % 10;
        if (n >= 10) digits[count++] = n / 10 % 10;
        if (n >= 100) digits[count++] = n / 100;
    }
    int xr = 96;
    for (int k = 0; k < count; k++) {
        int d = digits[k], w = kDigitW[d];
        if (s.pop < 15) {
            s.pop++;
            int e = 15 - s.pop, xc = xr - w / 2;
            int dy0 = split ? 134 - 3 * e / 4 : 204 - e;
            b.Quad(kGold, kNormal, kDigitU[d], 0, w, 32, xc - (e + w) / 2, dy0, xc + (e + w) / 2, y1, a);
        } else {
            b.Quad(kGold, kNormal, kDigitU[d], 0, w, 32, xr - w, y0, xr, y1, a);
        }
        xr -= w;
    }
}

// the letters (and "!") of a message, each growing in from 1.5 times its size
void Letters(Batch& b, const int* u, int letters, int bangs, int t, int end, int d, bool split) {
    for (int k = 0; k < letters + bangs; k++) {
        bool bang = k >= letters;
        int j = k - letters;
        int bw = bang ? (split ? 12 : 16) : (split ? 16 : 24), bh = split ? 20 : 32;
        int bx = bang ? 40 + (split ? 16 : 24) * letters + bw * j : 40 + (split ? 16 : 24) * k;
        int by = split ? 118 : 176;
        int tu = bang ? 240 : u[k], tw = bang ? 16 : 24;
        int x = bx, y = by, w = bw, h = bh, a;
        if (t >= end - 10) {
            a = (end - t) * 128 / 10;
        } else {
            int s = t - 4 * k;
            if (s < 0) continue;
            if (s < d) {
                int r = d - s;
                w = bw + bw * r / d / 2;
                h = bh + bh * r / d / 2;
                x = bx - (w - bw) / 2;
                y = by - (h - bh) / 2;
                a = s * 128 / d;
            } else {
                a = 128;
            }
        }
        b.Quad(kLetters, kNormal, tu, 32, tw, 32, x, y, x + w, y + h, a);
    }
}

// the streak under a message: it shoots right while its left end fades, then its tail catches up (XL fades its two
// ends separately; here in four slices)
void Streak(Batch& b, int t, int d, bool split) {
    int hh = 3 * d / 2, wf = 3 * d + 128;
    if (split) wf = 2 * wf / 3;
    int y = split ? 120 : 180, h = split ? 16 : 24;
    int x, w, al, ar;
    if (t < d) {
        x = 20, w = wf * t / d, al = (d - t) * 128 / d, ar = 128;
    } else if (t < hh) {
        x = 20 + wf * (t - d) / (hh - d), w = wf - (x - 20), al = 0, ar = (hh - t) * 128 / (hh - d);
    } else {
        return;
    }
    if (split) w /= 2;
    for (int i = 0; i < 4; i++) {
        int sx0 = x + w * i / 4, sx1 = x + w * (i + 1) / 4;
        int a = al + (ar - al) * (2 * i + 1) / 8;
        b.Quad(kStreak, kAdd, 128 + 32 * i, 64, 32, 24, sx0, y, sx1, y + h, a);
    }
}

void Perfect(Batch& b, const Combo& s, bool split) {
    int t = s.perfect_timer, end = kPerfectEnd, d = 30;
    Letters(b, kPerfectU, 7, 2, t, end, d, split);
    int q = end / 4;
    int a = t < q ? t * 80 / q : (end - t) * 80 / (end - q);
    for (int i = 0; i < 2; i++) {
        int r = split ? Rand() % 5 : Rand() % 10;
        if (split) {
            if (i == 0) b.Quad(kBurst, kAdd, 0, 64, 128, 64, 20, 108, 196, 148 - r, a);
            else b.Quad(kBurst, kAdd, 0, 64, 128, 64, 22, 108 + r, 194, 148, a);
        } else {
            if (i == 0) b.Quad(kBurst, kAdd, 0, 64, 128, 64, 0, 156, 280, 228 - r, a);
            else b.Quad(kBurst, kAdd, 0, 64, 128, 64, 2, 156 + r, 278, 228, a);
        }
    }
    Streak(b, t, d, split);
}

void Great(Batch& b, const Combo& s, bool split) {
    int t = s.great_timer, end = kGreatEnd, d = 20;
    Letters(b, kGreatU, 5, 1, t, end, d, split);
    static constexpr int kX[5] = {160, 50, 116, 70, 150}, kY[5] = {188, 202, 190, 180, 198};
    static constexpr int kSX[5] = {120, 44, 88, 72, 110}, kSY[5] = {126, 134, 128, 122, 132};
    int size = split ? 32 : 48;
    for (int i = 0; i < 5; i++) {
        int st = t - 4 * i;
        if (st < 0 || st >= 20) continue;
        int half = st < 4 ? (st + 1) * size / 4 / 2 : size / 2;
        int a = st < 4 ? 128 - 8 * st : (20 - st) * 128 / 16;
        int cx = split ? kSX[i] : kX[i], cy = split ? kSY[i] : kY[i];
        int f = (t + i) / 4 % 3;
        b.Quad(kBalls, kAdd, 128 + 42 * f, 88, 42, 40, cx - half, cy - half, cx + half, cy + half, a);
    }
    Streak(b, t, d, split);
}

void Good(Batch& b, const Combo& s, bool split) {
    int t = s.good_timer, end = kGoodEnd, d = 15;
    Letters(b, kGoodU, 4, 0, t, end, d, split);
    Streak(b, t, d, split);
}
// XL's Musou Armor (XL item 39, here 41) unlocks at 99999 combo points (XL dbase.bin 0x5AB950: it joins the battle's
// new items): here it joins the battle's picked-up items (0x4118A8, item and level a word, count 0x411916, 6 at most),
// so the results' GET ITEM grants it, as a dropped item would be
void MusouArmor() {
    constexpr uint32_t kOwned = 0x5B2000, kArmor = 41, kNone = 25, kPicked = 0x4118A8, kCount = 0x411916;
    if (::kernel::G<uint8_t>(kOwned + 2 * kArmor) != kNone) return;
    uint16_t n = ::kernel::R16(kCount);
    for (uint16_t i = 0; i < n; i++)
        if (::kernel::G<uint8_t>(kPicked + 2 * i) == kArmor) return;
    if (n >= 6) return;
    ::kernel::G<uint8_t>(kPicked + 2 * n) = uint8_t(kArmor);
    ::kernel::G<uint8_t>(kPicked + 2 * n + 1) = 0;
    ::kernel::G<uint16_t>(kCount) = uint16_t(n + 1);
    LOGI("combo: 99999 combo points, Musou Armor earned");
}
}  // namespace

namespace dw3 {
uint32_t& XlComboTotal() { return g_total; }    // xl_items.cpp keeps it in xl_items.bin
}  // namespace dw3

// [[hook]] at 0x1541B, a player's hit counted (the damage routine 0x14xxx: attacker [ebp + 8], target esi, attack info
// ebx; after the target's hit count + 0x259 and the combo counter 0xB05A0, as XL calls its 0x245A10)
void Dw3XlComboHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t attacker = ::kernel::R32(ctx.ebp + 8), target = ctx.esi;
    int p = PlayerOf(attacker);
    if (p < 0) return;
    Combo& s = g_combo[p];
    if (s.chain & 1) {   // a Perfect was reached: this hit starts a new chain
        if (s.perfect_timer == 0) return;
        s.chain++;
        s.base = int16_t(std::min<uint32_t>(s.chain >> 1, 5));
        s.curve = 0;
        s.mask = 0;
        s.good_shown = s.great_shown = 0;
    }
    s.bonus = dw3::XlHasItem(attacker, 33);   // the Seven Stars Blade (XL sets its flag here on each hit)
    s.window = 0x5C;
    // what was hit, once a combo each
    if ((s.mask & 0x3C0000) != 0x3C0000) {
        uint8_t id = ::kernel::G<uint8_t>(target + kId);
        if (id < 0x29) {
            if (!(s.mask & 0x80000)) s.mask |= 0x80000, AddBase(s, 5);
        } else if (id < 0xD8) {
            if (!(s.mask & 0x100000)) s.mask |= 0x100000, AddBase(s, 3);
        } else if (!::kernel::G<uint8_t>(target + kFlag243)) {
            if (::kernel::G<uint8_t>(target + kClass) == 7) {
                if (!(s.mask & 0x400000)) s.mask |= 0x400000, AddBase(s, 1);
            } else if (!(s.mask & 0x200000)) {
                s.mask |= 0x200000, AddBase(s, 2);
            }
        }
    }
    // its state
    if (!(s.mask & 0x800000) && (::kernel::R32(target + kState) & 0xE0)) s.mask |= 0x800000, AddBase(s, 1);
    // the attack's kind
    uint32_t f = ::kernel::R32(ctx.ebx + kAttackFlags);
    int16_t motion = int16_t(::kernel::R16(attacker + kMotion));
    if (f & 0x800000) Kind(s, 0x40000, 15);
    else if (f & 0x8) Kind(s, 0x20000, 10);
    else if (f & 0x4) Kind(s, 0x10000, 7);
    else if (f & 0x40) Kind(s, 0x8000, 4);
    else if (f & 0x20) Kind(s, 0x4000, 4);
    else if (f & 0x1) {   // a charge attack
        if ((s.mask & 0x3FC0) == 0x3FC0) return;
        switch (motion) {
        case 0x9E: case 0xE9: Kind(s, 0x40, 4); break;
        case 0x9F: case 0xEA: Kind(s, 0x80, 2); break;
        case 0xA0: case 0xEB: Kind(s, 0x100, 3); break;
        case 0xA1: case 0xEC: Kind(s, 0x200, 3); break;
        case 0xA2: case 0xED: Kind(s, 0x400, 2); break;
        case 0xA3: case 0xEE: Kind(s, 0x1000, 3); break;
        case 0xA4: Kind(s, 0x800, 2); break;
        default: Kind(s, 0x2000, 3); break;
        }
    } else {              // a normal attack
        if ((s.mask & 0x3F) == 0x3F) return;
        switch (motion) {
        case 0x96: Kind(s, 0x01, 1); break;
        case 0x97: Kind(s, 0x02, 1); break;
        case 0x98: Kind(s, 0x04, 1); break;
        case 0x99: case 0x9A: case 0xE6: case 0xE7: Kind(s, 0x08, 1); break;
        case 0x9B: case 0x9C: case 0xE8: Kind(s, 0x10, 1); break;
        default: Kind(s, 0x20, 2); break;
        }
    }
}

void ManiaLabel(X86Context& ctx);   // below

// [[hook]] at 0x433C0, the HUD's per player draw (player [esp + 4]; the hit counter's): the combo's grade and messages
void Dw3XlComboHud(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = ::kernel::R32(ctx.esp + 4);
    if (p > 1) return;
    if (p == 0) ManiaLabel(ctx);
    Combo& s = g_combo[p];
    bool any = s.window > 0 || s.perfect_timer < kPerfectEnd || s.great_timer < kGreatEnd || s.good_timer < kGoodEnd;
    if (!any || !Ready(ctx)) return;
    uint32_t buffer = ::kernel::R32(kBuffer) & 1;
    bool split = (::kernel::R32(kSplit) & 0x400) != 0;
    Batch b{ctx, g_tex.packets[p][buffer]};
    if (s.window > 0) Gauge(b, s, split);
    if (s.perfect_timer < kPerfectEnd) Perfect(b, s, split);
    if (s.great_timer < kGreatEnd) Great(b, s, split);
    if (s.good_timer < kGoodEnd) Good(b, s, split);
    b.Send(buffer);
}

// ---- Combo Mania's score (XL 0x229870, slot 100, player 1 only) ----
// Each chain adds the highest grade it reaches (each rise of the grade adds the rise; the chain after a Perfect adds its
// whole grade), and a Perfect adds 50 more (shown as a "50" pop-up): 9999 at most. XL's group 5 / 6 trigger records
// (on a Perfect, on beating the record) are empty in its Combo Mania file, so nothing more. The score takes the K.O.
// counter's place on the HUD (XL 0x1C4620 / 0x1C47C0: hooks below) with "PT" for the K.O. label.
int XlChallengeStage();   // src/game/xl_variant.cpp: 2 = Combo Mania
namespace {
struct Mania {
    int score = 0, bonus = 0, last_grade = 0, last_perfects = 0;
} g_mania;

bool ManiaOn() { return XlChallengeStage() == 2; }

void ManiaFrame(const Combo& s) {
    g_mania.bonus = 0;
    int g = s.window > 0 ? std::max(Grade(s), 0) : 0;
    int pf = s.window > 0 ? int((s.chain + 1) >> 1) : 0;
    if (pf <= 0 && g <= 0) {
        g_mania.last_perfects = g_mania.last_grade = 0;
        return;
    }
    if (g != 0 && g != g_mania.last_grade) {
        g_mania.score += g_mania.last_grade == 100 ? g : g - g_mania.last_grade;
        if (g == 100) g_mania.bonus = 50, g_mania.score += 50;
        g_mania.score = std::min(g_mania.score, 9999);
    }
    g_mania.last_perfects = pf, g_mania.last_grade = g;
}
}  // namespace

int XlComboManiaScore() { return g_mania.score; }

namespace dw3 {
// a unit's power-up timers counted down this frame (xl_items.cpp's 0x793F0 hook): for a player's unit, its combo's
// grading (XL 0x2452B0 while the combo lasts) and its countdown (XL 0x244520)
void XlComboFrame(uint32_t unit) {
    int p = PlayerOf(unit);
    if (p < 0) return;
    Combo& s = g_combo[p];
    if (p == 0 && ManiaOn()) ManiaFrame(s);
    if (s.window > 0) {
        int g = Grade(s);
        if (g >= 100) {
            if (!(s.chain & 1)) {
                s.perfect_timer = 0;
                s.chain++;
                s.great_timer = kGreatEnd;
                s.good_timer = kGoodEnd;
                g_perfects[p] = std::min(g_perfects[p] + 1, 100);
                LOGI("combo: P%d PERFECT (%u in this combo)", p + 1, (s.chain + 1) >> 1);
            }
        } else if (g >= 80) {
            if (!s.great_shown) {
                s.great_shown = 1, s.great_timer = 0, s.good_timer = kGoodEnd;
                g_greats[p] = std::min(g_greats[p] + 1, 150);
                LOGI("combo: P%d GREAT (grade %d)", p + 1, g);
            }
        } else if (g >= 50) {
            if (!s.good_shown) {
                s.good_shown = 1, s.good_timer = 0;
                g_goods[p] = std::min(g_goods[p] + 1, 200);
                LOGI("combo: P%d GOOD (grade %d)", p + 1, g);
            }
        }
        if (--s.window == 0) {   // the combo ends
            g = Grade(s);
            if (g >= 30 || s.chain != 0) {
                g_total = std::min<uint32_t>(uint32_t(int(g_total) + g + 100 * int((s.chain + 1) >> 1)), 99999);
                LOGI("combo: P%d ended at grade %d, %u Perfects: combo points %u", p + 1, g, (s.chain + 1) >> 1,
                     g_total);
                if (g_total >= 99999) MusouArmor();
            }
            s.good_shown = s.great_shown = 0;
            s.mask = 0, s.curve = 0, s.base = 0, s.chain = 0, s.pop = 0, s.slide = 0;
        }
    }
    if (s.perfect_timer < kPerfectEnd && ++s.perfect_timer == kPerfectEnd) s.pop = 0;
    if (s.great_timer < kGreatEnd) s.great_timer++;
    if (s.good_timer < kGoodEnd) s.good_timer++;
}

// a unit's power-up timers cleared (xl_items.cpp's 0x793D0 hook): a player's unit starts a battle
void XlComboReset(uint32_t unit) {
    int p = PlayerOf(unit);
    if (p < 0) return;
    g_combo[p] = Combo{};
    g_perfects[p] = g_greats[p] = g_goods[p] = 0;
    if (p == 0) g_mania = Mania{};
    g_tex.stale = true;
    XlBeastTextureStale(), XlLightTextureStale();   // the next battle's unit may be at the same address
}

// the pause menu closed (src/game/soft_reset.cpp's 0x704F0 hook): its pages (the Preparation screen's code) load their
// pictures into texture memory the combo display's sit in (the user 4 Dec: the combo grade showing the weapon pictures
// or a white slate after a pause), so they are made again before the next draw
void XlComboTexturesStale() { g_tex.stale = true; }

// the battle's Perfects and Greats so far (XL's player bytes + 0x84 / + 0x85)
void XlComboCounts(int p, int& perfects, int& greats) {
    perfects = p >= 0 && p < 2 ? g_perfects[p] : 0;
    greats = p >= 0 && p < 2 ? g_greats[p] : 0;
}

// XL's results bonus (0x243910): 100 a Perfect, 25 a Great, 10 a Good, 3000 at most
int XlComboBonus(int p) {
    return std::min(100 * g_perfects[p] + 25 * g_greats[p] + 10 * g_goods[p], 3000);
}
}  // namespace dw3

// [[hook]] at 0x86A4A, a player's battle points summed (0x86A20, player info ecx: 0x4117B8, 0x78 each; the four point
// categories + 0x34-0x40 in eax, before the 99999 cap and the add to + 0x30): XL's combo bonus added (XL 0x159E80)
void Dw3XlComboPoints(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t at = ctx.ecx - 0x4117B8;
    if (at % 0x78 || at / 0x78 > 1) return;
    int p = int(at / 0x78), bonus = dw3::XlComboBonus(p);
    if (!bonus) return;
    ctx.eax += uint32_t(bonus);
    LOGI("combo: P%d results bonus %d (%d Perfect, %d Great, %d Good)", p + 1, bonus, g_perfects[p], g_greats[p],
         g_goods[p]);
    g_perfects[p] = g_greats[p] = g_goods[p] = 0;
}

// [[hook]] at 0x86A02, a player's battle points as the results show them (0x869F0, player info ecx; the four
// categories in eax, before the cap): with XL's combo bonus, as XL's 0x15A2A0 (the bonus itself goes into the career
// points at the next battle's start, 0x86A4A)
void Dw3XlComboResults(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t at = ctx.ecx - 0x4117B8;
    if (at % 0x78 || at / 0x78 > 1) return;
    ctx.eax += uint32_t(dw3::XlComboBonus(int(at / 0x78)));
}


// ---- the after-battle score screen's COMBO row (XL dbase.bin 0x5BA850 / 0x5BA440) ----
// The screen (0xB5170, per frame; record 0x547728 + player * 0x34, player [0x5479A0]) keeps its full packet; COMBO is
// a packet of its own after the HUD's in .xlitem's spare memory: a separator line, the label (XL's sheet, 2037 picture
// 3: u 0x9A v 0xA8, 102 x 24) and 7 digits, at XL's place (label and digits at line 328, the line at 352). It counts up
// after BONUS (0xB5AA9) by 4 a frame into the shown total (0xB5A82), as XL's does.
namespace {
constexpr uint32_t kScorePacketsAt = kPacketsAt + 4 * kPacketSize, kScoreSize = 0x10 + 9 * kSpriteSize;
static_assert(kScorePacketsAt + 2 * kScoreSize <= 0x5E2000, "past the spare memory");
constexpr uint32_t kRecords = 0x547728, kRecordSize = 0x34, kScorePlayer = 0x5479A0;

struct Score {
    bool tried = false, stale = true;
    std::vector<uint8_t> file;
    uint32_t guest = 0, text = 0, next = 0;
    uint32_t label[2] = {}, line[2] = {};
    int shown = 0;
} g_score;

int ScoreTarget() {
    uint32_t p = ::kernel::R32(kScorePlayer);
    return p < 2 ? dw3::XlComboBonus(int(p)) : 0;
}

bool ScoreReady(X86Context& ctx) {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_score.tried = false;   // (a pack switched)
    if (!g_score.tried) {
        g_score.tried = true;
        std::ifstream f(dw3::XlRunanFile("score_labels.tm2"), std::ios::binary);
        g_score.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (g_score.file.size() < 64 || std::memcmp(g_score.file.data(), "TIM2", 4) != 0) {
            LOGW("combo: score_labels.tm2 missing, no COMBO row");
            g_score.file.clear();
            return false;
        }
        g_score.guest = mem::AllocSystem(uint32_t(g_score.file.size() + 15) & ~15u, 64);
        g_score.text = mem::AllocSystem(16, 16);
        g_score.next = mem::AllocSystem(16, 16);
        std::memcpy(::kernel::HostPtr(g_score.guest), g_score.file.data(), g_score.file.size());
    }
    if (g_score.file.empty() || !g_score.guest) return false;
    if (!g_score.stale) return true;
    uint64_t t = ::kernel::CallGuest64(ctx, kConvert, {g_score.guest, 16200, g_score.next, kIdFirst + 5, 1});
    g_score.label[0] = uint32_t(t);
    g_score.label[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);
    uint64_t l = ::kernel::CallGuest64(ctx, 0x8A120, {0x13});   // the separator lines' texture, as the screen's
    g_score.line[0] = uint32_t(l), g_score.line[1] = uint32_t(l >> 32);
    std::memset(::kernel::HostPtr(g_score.text), 0, 16);
    for (int b = 0; b < 2; b++) {
        uint32_t pk = kScorePacketsAt + uint32_t(b) * kScoreSize;
        ::kernel::CallGuest(ctx, kPacket, {pk, 9 * kSpriteSize / 16});
        ::kernel::CallGuest(ctx, kSprite, {pk + 0x10, g_score.line[0], g_score.line[1], 0x280, 0x1C0, 0x64, 0x168, 0xA8,
                                           8, 4, 2, 0, 1});
        ::kernel::CallGuest(ctx, kSprite, {pk + 0xB0, g_score.label[0], g_score.label[1], 0x280, 0x1C0, 0x64, 0x9A, 0xA8,
                                           0x66, 0x18, 2, 0, 1});
        ::kernel::CallGuest(ctx, 0x8A3A0, {pk + 0x150, 7, 0x280, 0x1C0, 0x64, 0x10, 0x18, g_score.text});
    }
    g_score.stale = false;
    return true;
}
}  // namespace

// [[hook]] at 0xB5AE0, the score screen set up for a player: the COMBO row from 0
void Dw3XlScoreStart(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_score.shown = 0;
    g_score.stale = true;
}

// [[hook]] at 0xB5840, the count started (arg 0) or skipped to the end (arg 1)
void Dw3XlScoreCount(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_score.shown = ::kernel::R32(ctx.esp + 4) ? ScoreTarget() : 0;
}

// [[hook]] at 0xB5AA9, BONUS counted up: COMBO next, by 4 a frame (on_true 0xB5A60, the shown total's sum), then the
// count's end as before
bool Dw3XlScoreCountCombo(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    int target = ScoreTarget();
    if (g_score.shown == target) return false;
    g_score.shown = g_score.shown < target ? std::min(g_score.shown + 4, target) : std::max(g_score.shown - 4, target);
    return true;
}

// [[hook]] at 0xB5A82, the shown total summed (eax): with COMBO's shown value
void Dw3XlScoreSum(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.eax += uint32_t(g_score.shown);
}

// [[hook]] at 0xB546A, an officer's name placed (index edi; its x at [esp + 0x2C], the panel's x at [esp + 0x28], y in
// eax): XL's 4 columns of 5 (88 wide, 28 apart)
void Dw3XlScoreName(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t i = ctx.edi;
    ::kernel::W32(ctx.esp + 0x2C, ::kernel::R32(ctx.esp + 0x28) + 88 * (i % 4));
    ctx.eax = 96 + 28 * (i / 4);
}

// [[hook]] at 0xB55CD, CLEAR TIME's time placed (ecx = the panel's x edi + 0x78): XL's + 0x90
void Dw3XlScoreTime(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.ecx = ctx.edi + 0x90;
}

// [[hook]] at 0xB57EF, the score screen's packet ready to send, the digit call's 8 arguments still on the stack
// (list at [esp + 0x4C], the separators' alpha in bl, POINTS' slide at [esp + 0x64]): the COMBO row's packet, sent
// after it
void Dw3XlScoreDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ScoreReady(ctx)) return;
    uint32_t pk = kScorePacketsAt + (::kernel::R32(kBuffer) & 1) * kScoreSize;
    int slide = int(::kernel::R32(ctx.esp + 0x64));
    int x = ::kernel::R32(kScorePlayer) == 0 ? 0x110 + slide : 0x20 - slide;
    uint32_t line = pk + 0x10, label = pk + 0xB0;
    ::kernel::G<uint16_t>(line + 0x80) = 0, ::kernel::G<uint16_t>(line + 0x82) = 0x1600;
    ::kernel::G<uint16_t>(line + 0x90) = 0x2800, ::kernel::G<uint16_t>(line + 0x92) = 0x1640;
    ::kernel::G<uint8_t>(line + 0x73) = uint8_t(ctx.ebx & 0xFF);
    ::kernel::G<uint16_t>(label + 0x80) = uint16_t((x - 0x18) << 4), ::kernel::G<uint16_t>(label + 0x82) = 0x1480;
    ::kernel::G<uint16_t>(label + 0x90) = uint16_t((x - 0x18 + 0x66) << 4), ::kernel::G<uint16_t>(label + 0x92) = 0x1600;
    char text[16];
    std::snprintf(text, sizeof(text), "%7d", g_score.shown);
    std::memcpy(::kernel::HostPtr(g_score.text), text, 8);
    ::kernel::CallGuest(ctx, 0x8A3A0, {pk + 0x150, 7, uint32_t(x + 0xE0), 0x148, 0x64, 0x10, 0x18, g_score.text});
    ::kernel::CallGuest(ctx, kSend, {::kernel::R32(ctx.esp + 0x4C), pk, 9 * kSpriteSize / 16 + 1, 0, 0, 0});
}


// ---- Combo Mania on the HUD: the score in the K.O. counter (0x406778 + player * 0x1D70; its counter at + 0x1D60:
// flash, value, pop-up timer, pop-up value) ----
namespace {
constexpr uint32_t kHudPlayers = 0x406778, kHudSize = 0x1D70, kCounter = 0x1D60;
// "PT" (XL's 0x1C22B0 call in 0x1C4620): a packet of two letters a buffer, after the score screen's
constexpr uint32_t kPtAt = kScorePacketsAt + 2 * kScoreSize, kPtSize = 0x10 + 2 * kSpriteSize;
static_assert(kPtAt + 2 * kPtSize <= 0x5E2000, "past the spare memory");
uint32_t g_pt_text = 0;

void HideKoLabel(uint32_t p) {   // XL: the label packet's second sprite's alpha 0, every frame
    for (uint32_t b = 0; b < 2; b++) ::kernel::G<uint8_t>(kHudPlayers + p * kHudSize + b * 0x150 + 0x123) = 0;
}
}  // namespace

// [[hook]] at 0x80339, the K.O. counter's frame (K.O.s in eax; counter esi = 0x4084D8 + player * 0x1D70): Combo
// Mania's score for player 1
void Dw3XlManiaCounter(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ManiaOn() || ctx.esi != kHudPlayers + kCounter) return;
    ctx.eax = uint32_t(g_mania.score);
    HideKoLabel(0);
}

// [[hook]] at 0x80364, the counter's pop-up (counter esi, value ecx; on_true 0x8039A, its end): in Combo Mania "50"
// for each Perfect (XL 0x1C4620's slot-100 branch) in place of the next 50 K.O.s
bool Dw3XlManiaPopup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ManiaOn() || ctx.esi != kHudPlayers + kCounter) return false;
    uint32_t c = ctx.esi;
    int timer = int(::kernel::R32(c + 8));
    if (timer == 0) {
        int b = g_mania.bonus;
        if (b == 0) ::kernel::W32(c + 0xC, 0);
        else if (int(::kernel::R32(c + 0xC)) < b) ::kernel::W32(c + 0xC, uint32_t(b)), ::kernel::W32(c + 8, 0x18);
    } else {
        ::kernel::W32(c + 8, uint32_t(timer - 1));
    }
    return true;
}

// [[hook]] at 0x80282, the counter set up for a battle (player's HUD esi): Combo Mania starts at its score, no pop-up
void Dw3XlManiaCounterStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ManiaOn() || ctx.esi != kHudPlayers) return;
    ::kernel::W32(ctx.esi + kCounter + 4, uint32_t(g_mania.score));
    ::kernel::W32(ctx.esi + kCounter + 0xC, 0);
}

// "PT" beside the score (XL's 590, 388), green as XL's; from the HUD's per player draw (Dw3XlComboHud)
void ManiaLabel(X86Context& ctx) {
    if (!ManiaOn() || (::kernel::R32(kSplit) & 0x400)) return;
    if (!g_pt_text) {
        g_pt_text = mem::AllocSystem(16, 16);
        std::memcpy(::kernel::HostPtr(g_pt_text), "PT", 3);
    }
    uint32_t buffer = ::kernel::R32(kBuffer) & 1;
    uint32_t pk = kPtAt + buffer * kPtSize;
    ::kernel::CallGuest(ctx, kPacket, {pk, 2 * kSpriteSize / 16});
    ::kernel::CallGuest(ctx, 0x8A3A0, {pk + 0x10, 2, 590, 388, kZ, 20, 20, g_pt_text});   // XL's place: beside the score
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t sp = pk + 0x10 + i * kSpriteSize;
        ::kernel::G<uint8_t>(sp + 0x70) = 0x20, ::kernel::G<uint8_t>(sp + 0x71) = 0xA0;
        ::kernel::G<uint8_t>(sp + 0x72) = 0x20, ::kernel::G<uint8_t>(sp + 0x73) = 0x80;
        ::kernel::G<float>(sp + 0x74) = 1.0f;
    }
    ::kernel::CallGuest(ctx, kSend, {kLists + buffer * 32, pk, kPtSize / 16, 0, 0, 0});
}

// [[hook]] at 0xB469B, the results' type (eax: 0 Endurance, by K.O.s; 1 Time Attack, by time): Speed Demon by time,
// Balancing Act by K.O.s, Combo Mania by its score (in the K.O. column)
void XlChallengeResult(X86Context& ctx);   // src/game/xl_challenge.cpp

bool XlIronman(int* total);   // src/game/xl_challenge.cpp

void Dw3XlResultsType(X86Context& ctx, uint8_t* base) {
    (void)base;
    int st = XlChallengeStage();
    if (st < 0) return;
    // the run itself is ranked at the battle's end (Dw3XlChallengeResults); Ironman shows its total, a number
    ctx.eax = st == 0 && !XlIronman(nullptr) ? 1 : 0;
}

// [[hook]] at 0xB475B, a player's K.O.s for the results (ecx; player info edi): Combo Mania's score for player 1
void Dw3XlResultsKos(X86Context& ctx, uint8_t* base) {
    (void)base;
    int total = 0;
    if (ctx.edi == 0x4117B8 && XlIronman(&total)) ctx.ecx = uint32_t(total);   // Ironman: its running total
    else if (ManiaOn() && ctx.edi == 0x4117B8) ctx.ecx = uint32_t(g_mania.score);
}
