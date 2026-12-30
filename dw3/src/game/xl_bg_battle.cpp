// XL's bodyguards in battle and their growth (stage 1, battle side; research in side-session-notes
// xl_bodyguards_battle_plan.md, xl_bodyguards.md, xbox_bodyguards.md). With XL content on, XL's units (src/game/
// xl_bodyguards.h) replace the Xbox's bodyguards: the squad size, model, colour, stats, weapon, AI, orders and
// equipment of XL's unit init (SLUS_206.17 0x1BE4F0..0x1BEA28, AI 0x1BF850) and XL's experience and level-up after the
// battle (0x15A1C0, 0x15B6A0). With XL off every hook here returns at once: the Xbox's own system, as stock.
//
// Unit fields: XL +X is the Xbox's +X+0x10 for every bodyguard field (life 0x21C -> 0x22C ... floats 0x1E4 -> 0x1F4);
// player struct P = 0x4117B8 + p * 0x78 (the Xbox's), Player(p) = XL's (host copy, XL offsets).
// - Orders: XL's AI level is 0x14 + class + 4 * order, rows 20-35 of XL's 36-row AI table (the Xbox's 0x266628 has 20):
//   the Xbox's 32 reads of that table take XL's rows for levels 0x14-0x23 (hooks below), and the 4 places where XL
//   turns such a level back into the class level (XL 0x18B03C, 0x18B140, 0x18B4A8, 0x18B5C0) do the same here. XL's
//   Shield (order 3) holds the guards back through the same 12 tests that the Xbox makes for its own order 1 (helper
//   0xDA4B0 and two inline tests: XL inlined the same functions, so its 12 sites are the Xbox's 6): P+0x73 = 1 for
//   Shield, 0 for the others. Defense / Support change the AI flags (+0x23C) as XL.
// - Colours: the Xbox's soldier textures (XFTX, one 256x256 8-bit picture) hold 4 palettes per uniform: 40 = 10 uniforms
//   for models 0x29 / 0x2A / 0x2C / 0x32, 8 = 2 for 0x2B and 0x34-0x37 (count 0x21B142 + model * 0x120, the renderer
//   0x82250 takes palette colour * 4 + n unchecked). XL added its uniforms 10-17 (Male), 0-15 (Female), 2-17 (Nanman);
//   src/game/xl_soldier_tex.cpp serves XL's textures and raises the counts at each battle start. A colour the model
//   still lacks (soldier_tex.bin missing) is clamped (Male: the stage's own colour, others 0), logged once. The Lady
//   Guard (body Female) with xl_bg_lady_xl off keeps the Xbox's sheet: XL's colours by warmth onto its 2 uniforms
//   (Normal, Blue, Green, Yellow, Black -> 0 copper; Red, Purple, White, Peach -> 1 rose).
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "game/xl_bodyguards.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

int XlChallengeStage();   // src/game/xl_variant.cpp: the Xtreme challenge running, -1 none
void XlNoviceContinue();   // src/game/xl_novice.cpp

namespace dw3 {
bool XlLadyXlBattle();    // src/game/xl_soldier_tex.cpp: this battle's Lady Guards wear XL's sheet
}

namespace {
using namespace dw3::xlbg;
using ::kernel::G;
using ::kernel::R32;

// ---- XL's tables (SLUS_206.17) ----
constexpr uint8_t kRankLife[4] = {0, 10, 20, 30};          // 0x255374 rank -> life / musou bonus
constexpr uint8_t kRankBowPct[4] = {50, 60, 70, 80};       // 0x255378 rank -> bow attack / defense %
constexpr uint8_t kClassMoveStep[4] = {0, 0, 1, 2};        // 0x25537C class -> moveset step
constexpr uint8_t kClassAiFlagIdx[4] = {8, 9, 11, 12};     // 0x255380 class -> AI flag word (Xbox 0x1F3760)
constexpr uint8_t kClassAiLevel[4] = {2, 6, 10, 14};       // 0x255384 class -> AI level
constexpr uint8_t kModel[16] = {0x29, 0x2C, 0x2A, 0x32, 0x2B, 0x2B, 0x2B, 0x2B,
                                0x34, 0x34, 0x37, 0x35, 0x36, 0x36, 0x36, 0x36};   // 0x255390 [body * 4 + rank]
constexpr int16_t kBgLife[12] = {150, 160, 170, 180, 190, 200, 210, 220, 230, 240, 250, 260};      // 0x2553A0
constexpr int16_t kBgAttack[12] = {40, 50, 60, 70, 80, 90, 100, 110, 115, 120, 125, 130};          // 0x2553B8
constexpr int16_t kJump[12] = {120, 125, 130, 135, 140, 145, 150, 150, 150, 150, 150, 150};      // 0x2553D0 (attack lvl)
constexpr int16_t kBgDefense[12] = {40, 50, 60, 70, 80, 90, 100, 110, 115, 120, 125, 130};         // 0x2553E8
constexpr int16_t kSpeedA[12] = {110, 115, 120, 125, 130, 135, 140, 140, 140, 140, 140, 140};    // 0x255400 (defense lvl)
constexpr int16_t kSpeedB[12] = {81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 90, 90};                // 0x255418 (defense lvl)
constexpr int32_t kExpTable[26] = {0, 1000, 2000, 4000, 6000, 8000, 10000, 13000, 16000, 19000, 23000, 27000, 31000,
                                   35000, 39000, 44000, 49000, 54000, 59000, 64000, 69000, 75000, 81000, 87000, 93000,
                                   99999};                                                        // 0x255430
constexpr int kLevelOff[4] = {0x63, 0x64, 0x65, 0x67};   // 0x2554A0: life, attack, defense, rank (player struct)
constexpr int kLevelCap[4] = {11, 11, 11, 3};            // 0x2554B0
constexpr uint8_t kWeaponAttack[kWeapons] = {8, 15, 20, 7, 15, 20, 7, 15, 20, 7, 15, 20, 8, 15, 20};  // 0x285370[id]+0x3B
constexpr uint32_t kItemMask[kItems] = {0x08, 0x04, 0x10, 0x20, 0x40, 0x80, 0x01, 0x800, 0x1000, 0};  // 0x28A4B0 (low 32)
// XL 0x282B10 rows 20-35: AI level 0x14 + class + 4 * order (Attack, Defense, Support, Shield x Infantry .. Elite)
constexpr uint8_t kAiRows[16][12] = {
    {10, 4, 5, 81, 0, 90, 5, 0, 24, 6, 70, 0},      {25, 8, 5, 62, 4, 70, 5, 5, 40, 10, 50, 15},
    {40, 12, 5, 43, 12, 50, 5, 5, 55, 15, 30, 35},  {48, 16, 5, 31, 20, 30, 5, 40, 63, 23, 14, 55},
    {10, 0, 5, 85, 0, 90, 5, 4, 24, 0, 76, 0},      {25, 0, 5, 70, 4, 70, 5, 13, 40, 0, 60, 0},
    {40, 0, 5, 55, 12, 50, 5, 17, 55, 0, 45, 0},    {48, 0, 5, 47, 20, 30, 5, 56, 63, 0, 37, 0},
    {0, 14, 5, 81, 0, 90, 5, 0, 0, 0, 100, 0},      {0, 33, 5, 62, 0, 70, 5, 5, 0, 0, 100, 0},
    {0, 52, 5, 43, 0, 50, 5, 5, 0, 0, 100, 0},      {0, 64, 5, 31, 0, 30, 5, 40, 0, 0, 100, 0},
    {0, 0, 0, 100, 0, 90, 5, 0, 0, 0, 100, 0},      {0, 0, 0, 100, 0, 70, 5, 5, 0, 0, 100, 0},
    {0, 0, 0, 100, 0, 50, 5, 5, 0, 0, 100, 0},      {0, 0, 0, 100, 0, 30, 5, 40, 0, 0, 100, 0},
};
constexpr int kAiFirst = 20, kAiLast = 35;

enum { kAttackOrder = 0, kDefenseOrder = 1, kSupport = 2, kShield = 3 };
enum { kBalanced = 0, kCustom = 4 };

// ---- the Xbox ----
constexpr uint32_t kPlayers = 0x4117B8, kPStride = 0x78;
constexpr uint32_t kMode = 0x411928;            // game mode (9, 10: the challenges)
constexpr uint32_t kAiFlags = 0x1F3760;         // AI flag words; [13] = 0x77DC with the Bodyguard Manual
constexpr uint32_t kBattleUnits = 0x3743C8;     // the battle's unit table: leader of player p = [+ (p*3 + 0xD8) * 16]
constexpr uint32_t kOfficers = 0x3986F8;        // the battle officer table, 0x48 a squad (+0x2A members alive)
constexpr uint32_t kCharTable = 0x238778;       // 15-byte rows; byte 3 = the stage colour
constexpr uint32_t kModelColours = 0x21B142;    // + model * 0x120: the model's uniforms (texture palettes / 4)
constexpr uint32_t kRand = 0x14F238;            // rand(): 0..32767
constexpr uint32_t kMsg16 = 0x1D7848;           // message 16's text (30 bytes there)
constexpr char kMsgXbox[] = "Bodyguard has died in battle!";
constexpr char kMsgXl[] = "Bodyguard has retreated!";   // XL 0x2CBAE0 (XL's units persist)

uint32_t P(int p) { return kPlayers + uint32_t(p) * kPStride; }

bool g_exp_pending[2] = {};   // a battle with XL's bodyguards began: its experience is still to come
bool g_colour_logged = false;
struct Squad {               // SyncSquad's, from the character confirm to the battle's start
    bool open = false;       // the battle's squads are counted and it has not begun
    bool xl = false;         // the guest's count is XL's
    bool loaded = false;     // XL's unit was loaded for this battle
    uint8_t count = 0, hold = 0;   // the Xbox's own while XL's is in their place (P+0x72 with the leader, P+0x73)
};
Squad g_squad[2];

// XL's bodyguards take this player's battle: XL on, the player in, not the Xbox's own challenge modes, and in XL's
// challenges only with the debug kit (they have none: Dw3XlChallengeGuards)
bool XlBgUnit(int p) {
    if (!On() || p < 0 || p > 1 || !G<uint8_t>(P(p) + 0x64)) return false;
    bool challenge = XlChallengeStage() >= 0;
    if (challenge) return false;
    uint16_t mode = G<uint16_t>(kMode);
    return mode != 9 && mode != 10;
}

int Lv(const uint8_t* pl, int off, int cap) { return std::min<int>(pl[off], cap); }
int Clamp(int v, int hi) { return std::min(std::max(v, 0), hi); }

// the model's uniforms on the Xbox (soldier models: 10 or 2)
int Uniforms(uint8_t model) {
    int n = G<int16_t>(kModelColours + uint32_t(model) * 0x120);
    return n > 0 ? n : 1;
}

// XL 0x1BEC10: the unit's colour; `stage` is the colour the stage gives it (XL keeps it for colour Normal)
uint8_t Colour(const uint8_t* pl, uint8_t model, uint8_t stage) {
    int c = pl[0x71], body = pl[0x72] & 3, rank = pl[0x67] & 3, col, v;
    if (c) v = c - 1;
    else if (body != 1) v = -1;   // XL: return, the stage's colour stays
    else v = 0;
    static const uint8_t kXboxLady[9] = {0, 0, 1, 0, 1, 0, 1, 0, 1};   // Normal Blue Red Green Purple Yellow White Black Peach
    if (v < 0) col = stage;
    else if (body == 0) col = v + 10;
    else if (body == 1 && !dw3::XlLadyXlBattle()) col = kXboxLady[c < 9 ? c : 0];
    else if (body == 1) col = v + (rank >= 2 ? 8 : 0);
    else if (body == 2) col = v + 2;
    else col = v + 2 + (rank >= 2 ? 8 : 0);
    int n = Uniforms(model);
    if (col >= n) {
        int want = col;
        col = body == 0 ? stage : 0;
        if (col >= n) col = 0;
        if (!g_colour_logged) {
            g_colour_logged = true;
            LOGI("xl bodyguards: model %02X has %d uniforms, XL's colour %d (unit colour %d, body %d) shown as %d "
                 "(soldier_tex.bin missing?)", model, n, want, c, body, col);
        }
    }
    return uint8_t(col);
}

// XL 0x1950B0 with the BG table: one (kind, level) of a BG item or a BG weapon's attribute slot, Xbox unit offsets
// (the Xbox's own item code 0xE7610 for each effect, XL's caps)
void ApplyBg(uint32_t u, const uint8_t* rec) {
    uint8_t kind = rec[0], lv = rec[1];
    if (kind >= kItems) return;   // 0x28: empty
    uint32_t m = kItemMask[kind];
    G<uint32_t>(u + 0x280) |= m;   // (the Healing Scroll's bit 36 does not fit the Xbox's 32-bit mask: +0x250 below)
    auto add8 = [&](uint32_t off) { G<uint8_t>(u + off) = uint8_t(std::min(G<uint8_t>(u + off) + lv, 250)); };
    auto add16 = [&](uint32_t off) { G<int16_t>(u + off) = int16_t(std::min(G<int16_t>(u + off) + lv, 400)); };
    if (m & 0x01) {
        float& s = G<float>(u + 0x1F4);
        s = std::min(s + float(lv) / 10.0f, 16.0f);
        G<float>(u + 0x1F8) += 0.7f * float(lv) / 10.0f;
    } else if (m & 0x02) {
        float& j = G<float>(u + 0x1FC);
        j = std::min(j + float(lv) / 10.0f, 16.0f);
    } else if (m & 0x04) add16(0x262);   // musou max
    else if (m & 0x08) add16(0x230);     // life max (XL: the maximum only)
    else if (m & 0x10) add8(0x25A);
    else if (m & 0x20) add8(0x25B);
    else if (m & 0x40) add8(0x25C);
    else if (m & 0x80) add8(0x25D);
    else if (m & 0x100) add8(0x25E);
    else if (m & 0x200) add8(0x25F);
    else if (m & 0x400) G<int16_t>(u + 0x28E) += lv;
    else if (m & 0x800) G<float>(u + 0x284) += float(lv) / 100.0f;
    else if (m & 0x1000) G<int16_t>(u + 0x28A) += lv;
}

int WeaponId(const uint8_t* pl) {
    int id = pl[0x74];
    return id < kWeapons ? id : (pl[0x69] % 5) * 3;
}

// ---- growth (XL 0x15B6A0 after the player rank part) ----
int Points(int exp) {
    int i = 25;
    while (i > 0 && exp < kExpTable[i]) i--;
    return i;
}
int Spent(const uint8_t* pl) { return pl[0x63] + pl[0x64] + pl[0x65] + pl[0x67]; }
int Exp(const uint8_t* pl) {
    uint32_t e;
    std::memcpy(&e, pl + 0x44, 4);
    return int(std::min<uint32_t>(e, 99999));
}
void SetExp(uint8_t* pl, int e) {
    uint32_t v = uint32_t(Clamp(e, 99999));
    std::memcpy(pl + 0x44, &v, 4);
}

// at the experience `exp` (the results count it up: XL passes the shown value, dbase 0x5B8670); returns the points
// gained (XL's v >> 16: the results' GROWTH POINTS). `last`: the count's end, where a full growth type turns Balanced
int LevelUp(X86Context& ctx, int p, int exp, bool last) {
    uint8_t* pl = Player(p);
    pl[0x68] = uint8_t(std::min(exp / 30000, 3));   // class
    pl[0x66] = uint8_t(std::min(exp / 25000, 3));   // size
    int sum = Spent(pl), gain = Points(exp) - sum, gained = 0;
    // (XL returns 0 here when gain < 0, skipping the count below: not ported, the user's call)
    if (gain > 0) {
        gain = std::min(gain, 36 - sum);
        gained = gain;
        int growth = pl[0x73];
        auto into = [&](int off, int cap) {   // growth types 1-3: all points into one level, the rest carries
            if (pl[off] >= cap) return;
            int v = pl[off] + gain;
            if (v > cap) gain = v - cap, v = cap;
            else gain = 0;
            pl[off] = uint8_t(v);
        };
        if (growth == kBalanced) {
            uint8_t& rank = pl[0x67];
            auto rank_to = [&](int cap) {
                if (rank >= cap) return;
                int v = rank + gain;
                if (v > cap) gain = v - cap, v = cap;
                else gain = 0;
                rank = uint8_t(v);
            };
            if (exp >= 75000) rank_to(3);
            else if (exp >= 50000) rank_to(2);
            else if (exp >= 25000 && rank == 0) rank = 1, gain--;
            for (; gain > 0; gain--) {   // the lowest of life / attack / defense
                uint8_t &l = pl[0x63], &a = pl[0x64], &d = pl[0x65];
                uint8_t& low = l < a ? (l < d ? l : d) : (a < d ? a : d);
                low++;
            }
        } else if (growth == 1) into(0x63, 11);
        else if (growth == 2) into(0x64, 11);
        else if (growth == 3) into(0x65, 11);
        if (growth != kCustom) {
            for (; gain > 0; gain--) {   // the rest: a random one of the 4, the next if capped
                int r = int(float(::kernel::CallGuest(ctx, kRand, {})) * 4.0f / 32768.0f) & 3;
                for (int t = 0; t < 4; t++, r = (r + 1) & 3) {
                    if (pl[kLevelOff[r]] < kLevelCap[r]) {
                        pl[kLevelOff[r]]++;
                        break;
                    }
                }
            }
        }
    }
    // the results' end (dbase 0x5B86AC): a growth type whose level is full turns Balanced
    int g = pl[0x73];
    if (last && g >= 1 && g <= 3 && pl[0x62 + g] >= 11) pl[0x73] = kBalanced;
    pl[0x6A] = kMaxMembers[pl[0x66] & 3];   // deployed back to the most
    return gained;
}

Results g_results[2];
bool g_count_logged[2] = {};

void Commit(int p) {
    Store(p);
    std::memcpy(Unit(Player(p)[0x70]) + kExp, Player(p) + 0x44, 4);
}

void Message16() {
    const char* s = On() || WarriorMode() ? kMsgXl : kMsgXbox;   // XL's units and XL's Warrior bodyguard
    char buf[sizeof(kMsgXbox)] = {};
    std::memcpy(buf, s, std::strlen(s));
    std::memcpy(&G<char>(kMsg16), buf, sizeof(buf));
}

// one of the Xbox's 32 reads of the AI table 0x266628 (12-byte rows by AI level): XL's rows 20-35 for an XL guard
bool AiRead(X86Context& ctx, uint32_t index, int col, uint32_t& dst, bool word) {
    if (!On()) return false;
    int row = int(index / 12);
    if (row < kAiFirst || row > kAiLast) return false;
    uint32_t v = kAiRows[row - kAiFirst][col];
    dst = word ? (dst & 0xFFFF0000u) | v : v;
    (void)ctx;
    return true;
}

// XL's decode of an order level back to the class level (XL 0x18B03C etc.)
uint32_t Decode(uint32_t lvl) { return lvl >= 0x14 && lvl <= 0x23 ? kClassAiLevel[(lvl - 0x14) & 3] : lvl; }
}  // namespace

namespace dw3::xlbg {
Results& ResultsOf(int p) { return g_results[p & 1]; }

int CustomPoints(int p) {
    const uint8_t* pl = Player(p);
    if (pl[0x73] != kCustom) return 0;
    int sum = Spent(pl), gain = Points(Exp(pl)) - sum;
    return std::max(0, std::min(gain, 36 - sum));
}

void SpendCustom(int p, const int add[4]) {   // XL dbase 0x5B7DE0: rank, life, attack, defense
    uint8_t* pl = Player(p);
    int left = CustomPoints(p);
    static const int kOff[4] = {0x67, 0x63, 0x64, 0x65}, kCap[4] = {3, 11, 11, 11};
    for (int i = 0; i < 4; i++) {
        int n = std::min({std::max(add[i], 0), left, kCap[i] - int(pl[kOff[i]])});
        if (n <= 0) continue;
        pl[kOff[i]] = uint8_t(pl[kOff[i]] + n);
        left -= n;
    }
    pl[0x6A] = kMaxMembers[pl[0x66] & 3];
    Commit(p);
}
}  // namespace dw3::xlbg

// ---- battle setup ----

// the character confirm's load of the player's bodyguard fields (0x86A90, esi = P, before its `pop ebx` at 0x86C15):
// XL's chosen unit into XL's player fields (XL 0x15A0D0)
void Dw3XlBgLoad(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!On()) return;
    int p = int((ctx.esi - kPlayers) / kPStride);
    if (p == 0 || p == 1) Load(p);
}

// from Dw3XlChallengeGuards (src/game/xl_challenge.cpp), hook 0x41813: player p's group record `rec` (+0x10 the
// squad size with the player) after the challenge rule. XL's squad (Player +0x6A), the Shield order for the Xbox's
// hold-back tests (P+0x73), the counters for the experience (XL 0x15A5A0)
void XlBgGroup(int p, uint32_t rec) {
    Message16();
    if (p == 0 || p == 1) {
        g_results[p].shown = false;
        g_squad[p] = Squad{};
        g_squad[p].open = G<uint8_t>(P(p) + 0x64) != 0;
    }
    if (!XlBgUnit(p)) {
        if (p == 0 || p == 1) {
            g_exp_pending[p] = false;
            if (On())   // why XL's bodyguards are not in this battle (XL content on)
                LOGI("xl bodyguards: P%d not in this battle (active %u, mode %u, challenge %d)", p + 1,
                     G<uint8_t>(P(p) + 0x64), G<uint16_t>(kMode), XlChallengeStage());
        }
        return;
    }
    uint8_t* pl = Player(p);
    int most = kMaxMembers[pl[0x66] & 3];
    int n = pl[0x6A] ? std::min<int>(pl[0x6A], most) : most;
    Squad& s = g_squad[p];
    s.xl = s.loaded = true;
    s.count = G<uint8_t>(P(p) + 0x72), s.hold = G<uint8_t>(P(p) + 0x73);
    G<uint8_t>(rec + 0x10) = uint8_t(n);
    G<uint8_t>(P(p) + 0x72) = uint8_t(n);
    G<uint8_t>(P(p) + 0x73) = pl[0x6B] == kShield ? 1 : 0;
    SetCount(p, n - 1);
    g_exp_pending[p] = true;
    LOGI("xl bodyguards: P%d unit %d, %d with the leader, order %d, levels %d/%d/%d rank %d class %d, body %d, "
         "type %d, weapon %d, item %d, exp %d", p + 1, pl[0x70], n, pl[0x6B], pl[0x63], pl[0x64], pl[0x65], pl[0x67],
         pl[0x68], pl[0x72], pl[0x69], pl[0x74], pl[0x75], Exp(pl));
}

namespace dw3::xlbg {
void SyncSquad(int p) {
    if (p < 0 || p > 1 || !g_squad[p].open) return;
    Squad& s = g_squad[p];
    const uint32_t pg = P(p);
    int n = G<uint8_t>(pg + 0x72);
    const int before = n;
    if (XlBgUnit(p)) {
        if (!s.xl) s.count = G<uint8_t>(pg + 0x72), s.hold = G<uint8_t>(pg + 0x73);
        s.xl = true;
        if (!s.loaded) Load(p);   // the system was switched to XL's after the confirm, which loads the unit
        s.loaded = true;
        uint8_t* pl = Player(p);
        const int most = kMaxMembers[pl[0x66] & 3];
        n = pl[0x6A] ? std::min<int>(pl[0x6A], most) : most;
        G<uint8_t>(pg + 0x73) = pl[0x6B] == kShield ? 1 : 0;
        SetCount(p, n - 1);
        g_exp_pending[p] = true;
    } else if (s.xl) {
        s.xl = false;
        n = s.count;
        G<uint8_t>(pg + 0x73) = s.hold;
        g_exp_pending[p] = false;
    }
    if (n == before) return;
    // as the game's own setter, 0x86840: the player, the squad's record and its members alive
    G<uint8_t>(pg + 0x72) = uint8_t(n);
    const uint32_t entry = kOfficers + (R32(pg + 0x5C) * 0xFF + R32(pg + 0x54)) * 0x48;
    if (const uint32_t rec = R32(entry)) {
        G<uint8_t>(rec + 0x10) = uint8_t(n);
        G<uint8_t>(entry + 0x2A) = uint8_t(n);
    }
    LOGI("xl bodyguards: P%d's squad %d -> %d with the leader (%s)", p + 1, before, n, s.xl ? "XL's" : "the Xbox's");
}

void SquadsAtStart() {
    for (int p = 0; p < 2; p++) {
        SyncSquad(p);
        g_squad[p].open = false;
    }
}
}  // namespace dw3::xlbg

// [[hook]] at 0x40A0B, the battle's model preload, a player's bodyguards (ecx = P + 0x75; on_true 0x40A9C = the normal
// guards' path with edx = the model): XL's model by body and rank (Male: 0, the Xbox's Common case, its rank models
// 0x29 / 0x2C / 0x2A / 0x32 are in the base list 0x21F788), also when the Xbox's saved type is a Warrior bodyguard
bool Dw3XlBgPreload(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int((ctx.ecx - 0x41182D) / kPStride);
    if (!XlBgUnit(p)) return false;
    const uint8_t* pl = Player(p);
    int body = pl[0x72] & 3;
    ctx.edx = body == 0 ? 0 : kModel[body * 4 + (pl[0x67] & 3)];
    return true;
}

// [[hook]] at 0x132A3, a player's bodyguard spawns (edi = p * 0x78, esi = the unit; on_true 0x13452 = the normal
// guards' weapon path): not the Xbox's Warrior branch nor its model / colour pick (set at 0x135F4)
bool Dw3XlBgGuardPath(X86Context& ctx, uint8_t* base) {
    (void)base;
    return XlBgUnit(int(ctx.edi / kPStride));
}

// [[hook]] at 0x135F4, `call 0x11AB0` (esi = eax = the unit, edi = p * 0x78, ebx = its group record pointer; the Xbox's
// stats all stored): XL's unit init over them (XL 0x1BF850's AI, 0x1BE4F0..0x1BE954). 0x11AB0 then masks the AI flags
// by the moveset (XL 0x1BE680, same masks) and picks a weapon model, replaced at 0x135F9.
void Dw3XlBgStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.edi / kPStride);
    if (!XlBgUnit(p)) return;
    const uint8_t* pl = Player(p);
    uint32_t u = ctx.esi;
    int rank = pl[0x67] & 3, cls = pl[0x68] & 3, body = pl[0x72] & 3, order = pl[0x6B] & 3, type = pl[0x69];
    int la = Lv(pl, 0x63, 11), aa = Lv(pl, 0x64, 11), da = Lv(pl, 0x65, 11);
    // AI (XL 0x1BF90C / 0x1BF964): the order's AI row, the class's flags (the leader's Bodyguard Manual: [13])
    uint32_t leader = R32(R32(kBattleUnits) + uint32_t(p * 3 + 0xD8) * 16);
    bool manual = leader && (R32(leader + 0x280) & 0x20000);
    G<uint8_t>(u + 0x240) = uint8_t(0x14 + cls + 4 * order);
    G<uint16_t>(u + 0x23C) = uint16_t(G<uint16_t>(kAiFlags + 2 * (manual ? 13 : kClassAiFlagIdx[cls])) | 0x1000);
    G<uint8_t>(u + 0x250) = 0;   // XL +0x240: no one-use item (the Healing Scroll sets it at 0x135F9)
    // the Shield hold (P+0x73) again: XlBgGroup set it at the character confirm, before the Preparation page could
    // change the order (a Shield hold left on stops archers firing, 0xDDDA0)
    G<uint8_t>(P(p) + 0x73) = order == kShield ? 1 : 0;
    // stats (XL 0x1BC750 without equipment)
    int life = std::min(kBgLife[la] + kRankLife[rank], 400);
    int atk = std::min<int>(kBgAttack[aa], 250);
    int def = kBgDefense[da];
    if (order == kShield) def = int(float(def) * 1.5f);
    def = std::min(def, 250);
    for (uint32_t off : {0x22Cu, 0x22Eu, 0x230u, 0x232u, 0x262u}) G<int16_t>(u + off) = int16_t(life);
    G<uint8_t>(u + 0x25A) = uint8_t(atk);
    G<uint8_t>(u + 0x25B) = uint8_t(def);
    // model, colour (the stage's: the char row of the group record's +0xC, as the Xbox's Common guards)
    uint8_t model = kModel[body * 4 + rank];
    uint8_t stage = G<uint8_t>(kCharTable + 3 + uint32_t(G<uint16_t>(R32(ctx.ebx) + 0xC)) * 15);
    G<uint8_t>(u + 0x252) = model;
    G<uint8_t>(u + 0x253) = Colour(pl, model, stage);
    // moveset / kind by weapon type
    int step = kClassMoveStep[cls];
    uint8_t motion, kind = 1;
    switch (type) {
        case 1: motion = step > 0 ? 0x15 : 0x14; break;
        case 2: motion = step > 0 ? 0x17 : 0x16; break;
        case 3: motion = 0x0E, kind = 2; break;
        case 4: motion = 0x0F, kind = 3; break;
        default: motion = uint8_t(0x10 + step); break;
    }
    G<uint8_t>(u + 0x254) = motion;
    G<uint8_t>(u + 0x241) = kind;
    // bow attack / defense; a Guard with a pike: bow defense 250
    G<uint8_t>(u + 0x25C) = uint8_t(std::min(atk * kRankBowPct[rank] / 100, 250));
    G<uint8_t>(u + 0x25D) = uint8_t(std::min(def * kRankBowPct[rank] / 100, 250));
    if (rank == 3 && type == 2) G<uint8_t>(u + 0x25D) = 250;
    // mounted, speeds (by the defense level), jump (by the attack level)
    G<uint8_t>(u + 0x25E) = uint8_t(atk);
    G<uint8_t>(u + 0x25F) = uint8_t(def);
    G<float>(u + 0x1F4) = float(kSpeedA[da]) / 10.0f;
    G<float>(u + 0x1F8) = float(kSpeedB[da]) / 10.0f;
    G<float>(u + 0x1FC) = float(kJump[aa]) / 10.0f;
}

// [[hook]] at 0x135F9, 0x11AB0 returned (esi = the unit, edi = p * 0x78): the BG weapon's model (XL 0x1BE718), the
// Healing Scroll (XL 0x1BE808), the orders (XL 0x1BE81C: Support's flags and bow, Defense's flags)
void Dw3XlBgOrders(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.edi / kPStride);
    if (!XlBgUnit(p)) return;
    const uint8_t* pl = Player(p);
    uint32_t u = ctx.esi;
    uint8_t m = D().weapons[WeaponId(pl)][0x0A];
    G<uint8_t>(u + 0x257) = m;   // XL's soldier bow / crossbow codes 0xAB / 0xAC are the Xbox's too (weapons_xbe.py)
    if (pl[0x75] == 9) G<uint8_t>(u + 0x250) = 0x10;   // the officers' one-use heal (Xbox AI 0xDAB90)
    int order = pl[0x6B] & 3;
    if (order == kSupport) {
        G<uint16_t>(u + 0x23C) = 0x1040;
        G<uint8_t>(u + 0x25C) = uint8_t(std::min(G<uint8_t>(u + 0x25C) * 50 / 100, 250));
        G<uint8_t>(u + 0x25D) = uint8_t(std::min(G<uint8_t>(u + 0x25D) + 20, 250));
    } else if (order == kDefenseOrder) {
        G<uint16_t>(u + 0x23C) &= 0xF03F;
    }
}

// [[hook]] at 0x13620, after the model load (0x45690, 0x793D0, 0x11890; esi = the unit, edi = p * 0x78), before
// 0xE7830 ORs the weapon model's flags: XL's equipment (0x194ED0 with the BG weapon, 0x1950B0 with the BG item)
void Dw3XlBgEquip(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.edi / kPStride);
    if (!XlBgUnit(p)) return;
    const uint8_t* pl = Player(p);
    uint32_t u = ctx.esi;
    int id = WeaponId(pl);
    const uint8_t* rec = D().weapons[id];
    for (int s = 0; s < 5; s++) ApplyBg(u, rec + 2 * s);
    uint32_t flags;
    std::memcpy(&flags, rec + 0x10, 4);   // (its u64 flags, low half: GUESS that XL's bits match the Xbox's there)
    G<uint32_t>(u + 0x280) |= flags;
    G<uint8_t>(u + 0x25A) = uint8_t(std::min(G<uint8_t>(u + 0x25A) + kWeaponAttack[id], 250));
    int item = pl[0x75];
    if (item < kItems) ApplyBg(u, D().items[item]);
}

// ---- orders: XL's AI rows ----
// [[hook]]s at the AI table reads (bool, on_true the next instruction): Dw3XlBgAi<addr>
#define AI_READ(name, dst, idx, scale, col, word)                                                  \
    bool name(X86Context& ctx, uint8_t* base) {                                                     \
        (void)base;                                                                                 \
        return AiRead(ctx, uint32_t(ctx.idx) * (scale), col, ctx.dst, word);                       \
    }
AI_READ(Dw3XlBgAiDAD77, ecx, edx, 4, 6, false)
AI_READ(Dw3XlBgAiDC48C, edx, ecx, 4, 7, false)
AI_READ(Dw3XlBgAiDC4C6, edx, ecx, 4, 8, false)
AI_READ(Dw3XlBgAiDC557, edx, ecx, 4, 6, false)
AI_READ(Dw3XlBgAiDC585, edx, ecx, 4, 2, false)
AI_READ(Dw3XlBgAiDC8E6, edx, ecx, 4, 5, true)
AI_READ(Dw3XlBgAiDCAEE, edx, ecx, 4, 11, false)
AI_READ(Dw3XlBgAiDCBC4, ecx, edx, 4, 8, false)
AI_READ(Dw3XlBgAiDCBDD, edx, ecx, 1, 9, false)
AI_READ(Dw3XlBgAiDCBE4, ecx, ecx, 1, 8, false)
AI_READ(Dw3XlBgAiDCC1A, edx, ecx, 1, 9, false)
AI_READ(Dw3XlBgAiDCC21, ecx, ecx, 1, 8, false)
AI_READ(Dw3XlBgAiDCC5B, edx, eax, 1, 9, false)
AI_READ(Dw3XlBgAiDCC62, eax, eax, 1, 8, false)
AI_READ(Dw3XlBgAiDCC95, edx, ecx, 4, 8, false)
AI_READ(Dw3XlBgAiDCE22, edx, ecx, 4, 5, true)
AI_READ(Dw3XlBgAiDCF17, edx, ecx, 4, 5, true)
AI_READ(Dw3XlBgAiDD096, ebx, edi, 1, 3, false)
AI_READ(Dw3XlBgAiDD0E6, ecx, edi, 1, 2, false)
AI_READ(Dw3XlBgAiDD120, eax, edi, 1, 1, false)
AI_READ(Dw3XlBgAiDD355, ecx, edi, 1, 5, true)
AI_READ(Dw3XlBgAiDD36C, edx, edi, 1, 1, false)
AI_READ(Dw3XlBgAiDD373, eax, edi, 1, 0, false)
AI_READ(Dw3XlBgAiDD3A6, edx, ecx, 4, 1, false)
AI_READ(Dw3XlBgAiDD43D, ecx, edx, 4, 4, false)
AI_READ(Dw3XlBgAiDD516, ebx, edi, 1, 3, false)
AI_READ(Dw3XlBgAiDD534, ecx, edi, 1, 2, false)
AI_READ(Dw3XlBgAiDD571, eax, edi, 1, 1, false)
AI_READ(Dw3XlBgAiDD764, edx, ecx, 4, 5, true)
AI_READ(Dw3XlBgAiDDBFB, edx, ecx, 4, 5, true)
AI_READ(Dw3XlBgAiDDCBC, edx, ecx, 4, 4, false)
AI_READ(Dw3XlBgAiDDD37, ecx, ecx, 4, 5, true)
#undef AI_READ

// [[hook]]s (after = true) at the AI level loads where XL decodes an order level to the class level
void Dw3XlBgAiLevelEdx(X86Context& ctx, uint8_t* base) {   // 0xDB0E5 (XL 0x18B03C)
    (void)base;
    if (On()) ctx.edx = Decode(ctx.edx);
}
void Dw3XlBgAiLevelEcx(X86Context& ctx, uint8_t* base) {   // 0xDB17B (XL 0x18B140)
    (void)base;
    if (On()) ctx.ecx = Decode(ctx.ecx);
}
void Dw3XlBgAiLevelEax(X86Context& ctx, uint8_t* base) {   // 0xDADEE (XL 0x18B4A8)
    (void)base;
    if (On()) ctx.eax = Decode(ctx.eax);
}
void Dw3XlBgAiLevelDl(X86Context& ctx, uint8_t* base) {    // 0xDAEB6 (XL 0x18B5C0)
    (void)base;
    if (On()) ctx.edx = (ctx.edx & ~0xFFu) | Decode(ctx.edx & 0xFF);
}

// ---- growth ----

namespace dw3 {
bool ModGuardianSecrets();   // src/game/mods.cpp
}

// [[hook]] at 0xB4758, the results' setup of player p (ebp = p, edi = P, eax = this battle's merit from 0x869F0):
// XL's experience (0x15A1C0 without XL's extra merit 0x243910: the Xbox has none). The unit keeps the new total at once
// (XL's write-back 0x2129AC); the level-up follows the results' count (0x86367), which shows it counting from the old
// total, as XL's growth page (dbase 0x5B8470)
void Dw3XlBgExp(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.ebp);
    if (p < 0 || p > 1) return;
    if (!g_exp_pending[p]) {
        if (!XlBgUnit(p)) return;
        // XL's unit fought without its setup at the character confirm (0x41813): the bodyguard system was switched to
        // XL's after it (F1 at the Preparation pages). The squad the battle used is the guest's (P+0x72, the leader
        // in it), as InterimContinue's older saves
        uint8_t* pl = Player(p);
        int most = kMaxMembers[pl[0x66] & 3];
        int n = G<uint8_t>(P(p) + 0x72);
        n = n >= 1 && n <= most ? n : (pl[0x6A] ? std::min<int>(pl[0x6A], most) : most);
        SetCount(p, n - 1);
        LOGI("xl bodyguards: P%d results without this battle's setup: experience from the guest's squad (%d with the "
             "leader)", p + 1, n);
        g_exp_pending[p] = true;
    }
    g_exp_pending[p] = false;
    if (!XlBgUnit(p)) return;
    uint8_t* pl = Player(p);
    int start = pl[0x76];
    // members alive: the squad's live count (+0x2A, the leader in it; recounted each frame at 0x11EAC)
    uint32_t entry = kOfficers + (R32(ctx.edi + 0x5C) * 0xFF + R32(ctx.edi + 0x54)) * 0x48;
    int alive = G<uint8_t>(entry + 0x2A);
    uint32_t leader = R32(ctx.edi + 0x50);
    if (leader && G<uint8_t>(leader + 0x24A) == 0) alive--;
    alive = Clamp(alive, start);
    pl[0x77] = uint8_t(alive);
    pl[0x78] = start != 0 && alive >= start;   // XL clears it when a member falls
    int m = Clamp(int(ctx.eax), 99999);
    int g = (m / 2) / (start + 2) * (alive + 2 * pl[0x78]);
    if (dw3::ModGuardianSecrets()) g = g * 3 / 2;   // the Mods window's Guardian Secrets (src/game/mods.cpp)
    g = Clamp(g, 99999);
    int before = Exp(pl);
    SetExp(pl, before + g);
    Commit(p);
    Results& r = g_results[p];
    r = Results{};
    r.shown = true;
    r.exp_start = r.exp = before;
    r.exp_target = Exp(pl);
    g_count_logged[p] = false;
    LOGI("xl bodyguards: P%d merit %d, %d of %d alive: exp %d + %d = %d (levels %d/%d/%d rank %d class %d size %d, "
         "growth %d before the count)", p + 1, m, alive, start, before, g, Exp(pl), pl[0x63], pl[0x64], pl[0x65],
         pl[0x67], pl[0x68], pl[0x66], pl[0x73]);
}

// [[hook]] at 0x86367, 0x86190 after the player's rank (esi = p * 0x78, ebp = the merit counted so far; on_true
// 0x8645B = return the promotion flag): with XL on not the Xbox's ability growth (they stay as they are for XL off).
// The results' growth page calls this at each step of its count (0xB6C90: +4 a frame from [0x547750 + p * 0x34] to
// [0x547754 + p * 0x34], and once more with the target at its end or skip): XL's experience steps along (XL counts both
// by 4 a frame, dbase 0x5B85B8; the gain is at most half the merit, so it is there first) and XL's level-up runs at the
// shown experience (0x5B53E0), as XL. GROWTH POINTS add up the points gained (Custom: the points to give).
bool Dw3XlBgGrowth(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!On()) return false;
    int p = int(ctx.esi / kPStride);
    if (!XlBgUnit(p)) return true;
    uint8_t* pl = Player(p);
    Results& r = g_results[p];
    if (!r.shown) {   // no count from this battle's results (none set up): catch up at the full experience
        if (pl[0x73] != kCustom && Points(Exp(pl)) > Spent(pl)) {
            LevelUp(ctx, p, Exp(pl), true);
            Commit(p);
        }
        return true;
    }
    int merit = int(ctx.ebp);
    int from = int(R32(0x547750 + uint32_t(p) * 0x34)), to = int(R32(0x547754 + uint32_t(p) * 0x34));
    bool last = merit >= to;
    int exp = last ? r.exp_target : std::min(r.exp_target, r.exp_start + std::max(0, merit - from));
    r.exp = exp;
    int gained = LevelUp(ctx, p, exp, last);
    if (pl[0x73] == kCustom) r.points = gained;   // dbase 0x5B8628: Custom shows the points to give
    else r.points += gained;
    Commit(p);
    if (last && !g_count_logged[p]) {
        g_count_logged[p] = true;
        LOGI("xl bodyguards: P%d growth counted to exp %d: levels %d/%d/%d rank %d class %d size %d, growth %d, "
             "points %d", p + 1, r.exp, pl[0x63], pl[0x64], pl[0x65], pl[0x67], pl[0x68], pl[0x66], pl[0x73],
             r.points);
    }
    return true;
}

// ---- the pause page's bodyguard order (the Xbox's Personal page 0x24010; XL's unit page 0x1FCBEC) ----
// The Xbox flips its order byte P+0x73 between Attack and Defense (0x21AB0, Y on the page); XL's Square cycles its 4
// orders (0x206550 -> 0x15A580: Player +0x6B + 1, wrapping) and only refreshes the page: here the same, with P+0x73 =
// 1 for Shield (the Xbox's hold-back tests, XL's Shield) and the unit's stored order kept with it.
namespace {
const char* const kOrderNames[4] = {"Attack", "Defense", "Support", "Shield"};   // XL 0x253390
uint32_t g_order_str[4] = {};
bool g_pause_xl = false;   // the page's order shown is XL's (set by its refresh 0x2F830)

uint32_t OrderName(int o) {
    o &= 3;
    if (!g_order_str[o]) {
        g_order_str[o] = mem::AllocSystem(16, 16);
        std::memcpy(::kernel::HostPtr(g_order_str[o]), kOrderNames[o], std::strlen(kOrderNames[o]) + 1);
    }
    return g_order_str[o];
}
}  // namespace

// [[hook]] at 0x24106, the pause page's order button (`call 0x21AB0`, player ebx pushed; on_true 0x2410B, after the
// call): an XL unit's 4 orders
bool Dw3XlBgPauseOrder(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.ebx);
    if (!XlBgUnit(p)) return false;
    uint8_t* pl = Player(p);
    pl[0x6B] = uint8_t(((pl[0x6B] & 3) + 1) & 3);
    G<uint8_t>(P(p) + 0x73) = pl[0x6B] == kShield ? 1 : 0;   // as 0x86880
    Unit(pl[0x70])[kOrder] = pl[0x6B];
    LOGI("xl bodyguards: P%d order %s", p + 1, kOrderNames[pl[0x6B] & 3]);
    return true;
}

// [[hook]] at 0x2FA69, the pause page's refresh (0x2F830, edi = player) storing the order shown (edx = P+0x73) in
// 0x365CB0: XL's order 0-3 for an XL unit
void Dw3XlBgPauseOrderShown(X86Context& ctx, uint8_t* base) {
    (void)base;
    int p = int(ctx.edi);
    g_pause_xl = XlBgUnit(p);
    if (g_pause_xl) ctx.edx = Player(p)[0x6B] & 3;
}

// [[hook]] at 0x2C978, the pause page's draw, the order's name (eax = 0x2381D8[[0x365CB0]], 7 letters at most): XL's
// order names (Support, Shield; the Xbox's table has Attack, Defense only)
void Dw3XlBgPauseOrderName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pause_xl && On()) ctx.eax = OrderName(int(R32(0x365CB0)));
}

// XL's bodyguards take player p's battle (src/game/xl_bg_drops.cpp's drops ask it)
namespace dw3::xlbg {
bool Fighting(int p) { return XlBgUnit(p); }
}  // namespace dw3::xlbg

// ---- interim saves ----
// The interim save keeps the guest's players (P+0x72 the squad, P+0x73 the Shield hold) and the battle, but a Continue
// goes from the save straight into the battle runner (0x6E690 with -1): neither the character confirm's load (0x86A90)
// nor the battle setup (0x41813, XlBgGroup) runs, so the experience was never armed (g_exp_pending) and the deployed
// count (Player +0x6A / +0x76) was the unit's default from xl_items.bin's read: no experience after a continued battle.
// The interim save records them here; the Continue puts them back (XL keeps its whole player struct in the save).
namespace {
constexpr uint8_t kInterimTag[4] = {'X', 'L', 'B', 'S'};
constexpr uint8_t kInterimVersion = 2;   // 2: the picked-up BG items after the players (DropsSave)
struct Interim {
    uint8_t pending = 0;   // XL's unit fought: its experience is still to come
    uint8_t unit = 0;      // Player +0x70
    uint8_t count = 0;     // Player +0x6A: deployed, the leader included
    uint8_t start = 0;     // Player +0x76: bodyguards at the battle's start
    uint8_t alive = 0;     // Player +0x77
    uint8_t full = 0;      // Player +0x78
};
Interim g_interim[2];
bool g_interim_valid = false;   // the block was in xl_items.bin (or an interim save was made this session)
uint8_t g_interim_drops[kDropState] = {};
bool g_interim_drops_valid = false;   // version 2 on: the battle's picked-up BG items (src/game/xl_bg_drops.cpp)
}  // namespace

namespace dw3::xlbg {
void InterimSave() {
    for (int p = 0; p < 2; p++) {
        const uint8_t* pl = Player(p);
        Interim& s = g_interim[p];
        s = Interim{};
        s.pending = g_exp_pending[p] && XlBgUnit(p);
        s.unit = pl[0x70], s.count = pl[0x6A], s.start = pl[0x76], s.alive = pl[0x77], s.full = pl[0x78];
    }
    DropsSave(g_interim_drops);
    g_interim_drops_valid = true;
    g_interim_valid = true;
    LOGI("xl bodyguards: interim save: P1 %s (unit %u, %u deployed), P2 %s (unit %u, %u deployed)",
         g_interim[0].pending ? "pending" : "none", g_interim[0].unit, g_interim[0].start,
         g_interim[1].pending ? "pending" : "none", g_interim[1].unit, g_interim[1].start);
}

void InterimWrite(std::ostream& f) {
    uint8_t d[6 + 2 * sizeof(Interim) + kDropState] = {kInterimTag[0], kInterimTag[1], kInterimTag[2], kInterimTag[3],
                                                       kInterimVersion, uint8_t(2 * sizeof(Interim) + kDropState)};
    std::memcpy(d + 6, g_interim, sizeof(g_interim));
    std::memcpy(d + 6 + sizeof(g_interim), g_interim_drops, kDropState);
    f.write(reinterpret_cast<const char*>(d), sizeof(d));
}

void InterimRead(std::istream& f) {
    for (auto& s : g_interim) s = Interim{};
    g_interim_valid = false;
    g_interim_drops_valid = false;
    uint8_t h[6];
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, kInterimTag, 4) || h[4] < 1) return;
    uint8_t d[255] = {};
    if (!f.read(reinterpret_cast<char*>(d), h[5]) || h[5] < sizeof(g_interim)) return;   // later versions add bytes
    std::memcpy(g_interim, d, sizeof(g_interim));
    g_interim_valid = true;
    if (h[4] >= 2 && h[5] >= sizeof(g_interim) + kDropState) {
        std::memcpy(g_interim_drops, d + sizeof(g_interim), kDropState);
        g_interim_drops_valid = true;
    }
}

// from the Continue's hook (0x6E6AE, Dw3XlWarriorContinue in src/game/xl_warrior.cpp), after the players are restored
// and the Warrior bodyguard's mode is set
void InterimContinue() {
    ::XlNoviceContinue();   // Novice, XL's Very Hard and XL's notices for the resumed battle (src/game/xl_novice.cpp)
    Message16();
    if (g_interim_drops_valid) DropsRestore(g_interim_drops);   // (older saves: the session's own, as before)
    for (int p = 0; p < 2; p++) {
        g_squad[p] = Squad{};   // the save's squads stay
        g_results[p].shown = false;
        g_exp_pending[p] = false;
        if (!XlBgUnit(p)) {
            if (On()) LOGI("xl bodyguards: continue: P%d not in this battle", p + 1);
            continue;
        }
        uint8_t* pl = Player(p);
        const Interim& s = g_interim[p];
        const char* from = "the interim save";
        if (g_interim_valid && s.pending) {
            int other = p ^ 1;
            if (s.unit < kUnits && pl[0x70] != s.unit && D().unit_of[other] != s.unit) {   // the save's unit
                Store(p);
                D().unit_of[p] = s.unit;
                Load(p);
            }
            pl[0x6A] = s.count, pl[0x76] = s.start, pl[0x77] = s.alive, pl[0x78] = s.full;
        } else if (g_interim_valid) {
            continue;   // the save says XL's unit had no experience to come
        } else {
            // a save from before the block: the squad the battle setup wrote into the guest's player (P+0x72)
            int most = kMaxMembers[pl[0x66] & 3];
            int n = G<uint8_t>(P(p) + 0x72);
            n = n >= 1 && n <= most ? n : (pl[0x6A] ? std::min<int>(pl[0x6A], most) : most);
            SetCount(p, n - 1);
            from = "the guest's squad (an older save)";
        }
        g_exp_pending[p] = true;
        LOGI("xl bodyguards: continue: P%d unit %u restored from %s: %d bodyguards at the start, Shield hold %u, "
             "exp %d, experience to come", p + 1, pl[0x70], from, pl[0x76], G<uint8_t>(P(p) + 0x73), Exp(pl));
    }
}
}  // namespace dw3::xlbg
