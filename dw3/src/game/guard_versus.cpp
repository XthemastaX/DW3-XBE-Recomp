// Versus Mode two against two (X, 26 Dec 2026): with extra controllers playing the bodyguards, players 1 and 3
// fight players 2 and 4. The research behind it: four_player_versus_research.md in the co-op handover's folder.
//
// Versus Mode has no bodyguards, only because its player records say so: 0x86A90 fills them (0x4117B8 + p * 0x78) from the
// mode's own table (0x2463F0 + officer * 0x24: life, Musou, attack, defence ...), with a squad of 1 (+0x72). Nothing after
// that asks for the mode: with a Warrior (+0x74 = 1, his officer +0x75) and a squad of 2 each player gets one, on its own
// side, where guard_players.cpp looks for it. Who hits whom goes by the side, so 3 hits 2 and 4 and not 1.
//
// A Warrior is made with what the save has of his officer; here he gets what a player with that officer has in this mode.
// Lost is who has nobody left: Held (guard_players.cpp) keeps a beaten player's squad standing for as long as its own partner
// does, and the game's own look at the players' squads (0x8CAB0) ends the match after that. Nobody comes back or is revived.
//
// The Team Select (X's idea): the game's character select a second time, 1P there player 1's partner, 2P player 2's. Costumes
// work as on any select; the Warrior's go into +0x77 (WarriorCostume, cpu_costumes.cpp).
//
// Everyone for themselves (X, 26 Dec 2026): the same four, but a player and its own Warrior, one side to the game, are enemies
// too (Foes): each place that asks whether two units are enemies is asked again. A beaten player is kept while two of the four
// stand. The AI plays on for a controller left alone, against whoever is nearest instead of beside its player.
//
// The CPU's troops there ("With troops"; off, they are taken off): both armies fight the four and each other (X, 27 Dec 2026),
// whoever is nearest. A squad only knows the other side's squads, by its number and the places table (0x21F778): the player's is
// there where the nearest of the four is (GuardFreeFoe), and it marches to the nearest of the four and of those squads. Whoever
// sees an enemy goes for it (Engages).
// Wu Territory: Lu Bu, whom the Imperial Seal brings in, is on the side of whoever holds it, the enemy of everyone else.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "core/log.h"
#include "guard_banner.h"
#include "versus_bars.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();     // guard_players.cpp
int FreeControllers();
bool g_guard_versus = true;
bool& GuardVersus() { return g_guard_versus; }
bool g_guard_free = false;   // everyone for themselves, as last chosen on the main menu (VersusAsk)
bool g_guard_troops = true;  // ... the CPU's troops, against the four and each other, off: none
int AskBar(X86Context& ctx, const std::vector<uint8_t>& pixels, const uint8_t (&colours)[16][4], int row, uint32_t cancel);   // xl_mode.cpp
bool GuardTeams();
bool GuardFree();
int GuardStanding();
bool GuardChallenge();           // guard_challenge.cpp: a challenge for two to four
int ChallengeTeamSelect();       // ... its Team Select, as TeamSelect()
bool AutoPlays(uint32_t unit);   // guard_auto.cpp: the AI plays player 1 or 2
uint32_t AutoFoe(X86Context& ctx, uint32_t unit);   // ... who sees this one, 0 nobody
}
int XlChallengeStage();   // xl_variant.cpp: the Xtreme challenge that runs, -1 none
void Dw3FourViewsKo(X86Context& ctx, uint8_t* base);   // four_views.cpp: a K.O. for a steered bodyguard
void Dw3GuardBeats(X86Context& ctx, uint8_t* base);    // guard_players.cpp: ... its line

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMode = 0x411928, kVersus = 9, kSquad = 0x48;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78;   // +0x58 the officer, +0x64 there is one, +0x72 the squad, +0x74 Warrior, +0x75 his officer
constexpr uint32_t kStats = 0x2463F0, kStatsSize = 0x24;  // Versus Mode's: +0 life, +2 Musou, +4 attack, +5 defence
constexpr uint32_t kRows = 0x238778, kRowSize = 15, kWeapon = 13, kOfficers = 41;
constexpr int kMoreLife = 100, kMostLife = 400;           // a player's there (0x131C8)
constexpr uint32_t kPorts = 0x3A5CEC, kPads = 0x3A57CC, kPadSize = 0x144, kPadPlugged = 0xC8;
constexpr uint32_t kCanceled = 0x5952A8, kCostumes = 0x3ADE98;   // the select's: left with B; + 4 * slot the costume (into the record's +0x76)
constexpr uint32_t kSelectSlot = 0x372A34, kNobody = 0x29;

struct Partner {
    uint32_t officer = kNobody, costume = 0;
} g_partner[2];         // the Team Select's
bool g_picked = false;  // ... for the match about to be set up
bool g_teams = false;   // this match
bool g_free = false;    // ... everyone for themselves, as of the Team Select
bool g_troops = false;  // ... with the CPU's troops
uint32_t g_stage = 0;   // ... on this stage
bool g_ways = false;    // ... Lu Bu's ways worked out
int g_holder = 0;       // ... 1 to 4, who took the Imperial Seal last while Lu Bu could be had
std::atomic<int> g_won{0};   // the third or fourth player just won one, for words on the screen (without a banner)
int g_champion = 0;          // ... and who it is, 3 or 4, until the next match
std::vector<uint8_t> g_banner[2];   // their end banners, made as the game reads its own
std::atomic<int> g_select{0};   // the Team Select is on the screen: 1, 2 with one controller, player 2 picking for the AI

uint32_t Slot(uint32_t p) { return kSlots + p * kSlotSize; }
constexpr uint32_t kGroups = 0x3743C8, kGroupSize = 0x30, kLeader = 0x50;   // slot +0x50 the player's unit
constexpr uint32_t kStageAt = 0x10;                                         // the select's caller has the stage at [esp + 0x10]
constexpr uint32_t kSquads = 0x3986F8, kSquadSize = 0x48, kSquadsASide = 0xFF, kPlaces = 0x21F778, kPlaceSize = 0x10;
constexpr uint32_t kRoster = 0x394738, kRosterSize = 0x20, kRosterSide = 0x1FE0, kRosterSecond = 0x394710;   // the units file's rows, player 2's kept
constexpr uint32_t kWuTerritory = 4, kLuBu = 1;   // his squad, of both sides
constexpr uint32_t kChiBi = 8, kChiBiLine = 0x25;   // its "Defeat 20 enemy troops before the Enemy Player does!"
constexpr int kWaves = 4;                           // two against two there: how often each squad has to be beaten
int g_fallen[2][8] = {};                            // ... and how often each was, by side and number
constexpr float kSight = 2500, kGuardSight = 1500, kFightSight = 5000, kBeside = 700;   // on the way, at a post, in a fight
constexpr float kFar = 1e9f;
// Where the four begin, players 3 and 4 beside the middle between 1 and 2. Those two keep the game's own places but on Yi Ling
// (13450 apart). Checked against the maps' walls (four_player_versus_tools: flood.py, spot.py)
struct Spots {
    uint32_t stage;
    float x[4], z[4];
    bool all;   // players 1 and 2 as well
} constexpr kSpots[] = {
    {1, {21500, 18500, 20000, 20000}, {12500, 12500, 11300, 13700}, false},    // Hu Lao Gate
    {4, {37500, 41500, 37500, 41500}, {7500, 12500, 12500, 7500}, false},      // Wu Territory
    {7, {63500, 63500, 63500, 63500}, {29000, 28000, 30800, 26200}, false},    // Chang Ban, a bridge: one behind each
    {8, {26000, 29000, 27500, 27500}, {73000, 73000, 71300, 74200}, false},    // Chi Bi
    {12, {30500, 29500, 31200, 28800}, {41500, 41500, 42900, 42900}, false},   // Fan Castle
    {13, {18300, 19300, 18100, 19500}, {29500, 29500, 27900, 27900}, false},   // Mt. Ding Jun
    {14, {40800, 45200, 43000, 43000}, {17500, 17500, 15500, 19500}, true},    // Yi Ling
    {16, {9000, 10000, 10000, 9000}, {29000, 30000, 29000, 30000}, false},     // Jie Ting
};
const Spots* SpotsOf(uint32_t stage) {
    for (const Spots& s : kSpots)
        if (s.stage == stage) return &s;
    return nullptr;
}

// Chi Bi's line for the four, by the words each language has there for the player: two against two 80 for 20 and a team for the player,
// everyone alone a line of its own. Empty: not that line. Two-byte signs are gone through whole
constexpr struct { const char *player, *team, *alone; } kChiBiWords[] = {
    {"the Enemy Player", "the Enemy Team", "Be the last one standing!"},   // English
    {"der gegnerische Spieler", "das gegnerische Team", "Bleibe als Letzter stehen!"},   // German
    {"le Joueur Ennemi", "l'\xADquipe ennemie", "Soyez le dernier debout!"},   // French
    {"\x83\x76\x83\x8C\x83\x43\x83\x84\x81\x5B", "\x83\x60\x81\x5B\x83\x80", "\x8D\xC5\x8C\xE3\x82\xCC\x88\xEA\x90\x6C\x82\xC9\x82\xC8\x82\xE9\x82\xDC\x82\xC5\x90\xED\x82\xA6\x81\x49"},   // Japanese
    {"\x8D\x52\x8A\x40\x8B\xEB\x8B\xA3", "\x8C\xFA", "\x8A\x6C\x8C\x6F\x8A\x6D\x88\xED\x8C\x6F\x88\x40\x8A\xF1\x8B\x8C\x89\x59\x8B\x8C\x89\xE5\x88\x4A"},   // Korean pack
    {"\x88\x62\x88\x78\x88\x6D\x88\x86\x88\x71\x88\x7E", "\x8F\x85\x89\x90", "\x91\xCB\x8A\xD3\x8E\xA3\x8B\xEA\x88\x88\x88\x8F\x88\x47"},   // Chinese pack, PS2
    {"\x8B\x8F\x8C\xC4", "\x8F\x85\x89\x90", "\x91\xCB\x8A\xD3\x8E\xA3\x8B\xEA\x88\x88\x88\x8F\x88\x47"},   // Chinese pack, Remaster
};
std::string ChiBiLine(const char* text, bool alone) {
    std::string s(text);
    const auto swap = [&s](const char* from, const char* to) {
        for (size_t i = 0; i < s.size(); i += uint8_t(s[i]) >= 0x81 && uint8_t(s[i]) <= 0x9F && i + 1 < s.size() ? 2 : 1)
            if (!s.compare(i, std::strlen(from), from)) return s.replace(i, std::strlen(from), to), true;
        return false;
    };
    // plain; the Japanese's and Chinese's wide ones; the Korean pack's own
    if (!swap("20", "80") && !swap("\x82\x51\x82\x4F", "\x82\x57\x82\x4F") && !swap("\x88\x54\x88\x52", "\x88\x5A\x88\x52")) return {};
    for (const auto& w : kChiBiWords)
        if (swap(w.player, w.team)) return alone ? w.alone : s;
    return alone ? std::string() : s;
}

uint32_t Player(uint32_t p) { return R32(Slot(p) + kLeader); }
uint32_t Warrior(uint32_t p) { return R32(kGroups) ? R32(R32(kGroups) + (kSquad + p) * kGroupSize + 4) : 0; }
bool Stands(uint32_t u) { return u && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0; }
// the player whose partner it is, 2 none; in a challenge too, where players 3 and 4 are Warriors as well
uint32_t Whose(uint32_t unit) {
    if (!(dw3::GuardTeams() || dw3::GuardChallenge()) || !unit || G<uint8_t>(unit + 0x242) != 1) return 2;
    const uint32_t p = uint32_t(G<uint8_t>(unit + 0x248)) - kSquad;
    return p < 2 ? p : 2;
}
// everyone for themselves: 1 to 4 the fighter, 0 none of them
int Fighter(uint32_t unit) {
    if (!unit) return 0;
    for (uint32_t p = 0; p < 2; p++)
        if (unit == Player(p)) return int(p) + 1;
    const uint32_t p = Whose(unit);
    return p < 2 ? int(p) + 3 : 0;
}
uint32_t FighterUnit(int n) { return n < 3 ? Player(uint32_t(n - 1)) : Warrior(uint32_t(n - 3)); }
uint32_t Squad(uint32_t side, uint32_t number) { return kSquads + (side * kSquadsASide + number) * kSquadSize; }
bool LuBuSquad(uint32_t number) { return number == kLuBu && G<uint8_t>(0x4117A5) == kWuTerritory; }
bool LuBu(uint32_t unit) { return LuBuSquad(G<uint8_t>(unit + 0x249)) && !Fighter(unit); }   // his guards too
// ... whether two are enemies: the four, the troops and them, the two armies, Lu Bu and everyone but who holds the Seal
bool Foes(uint32_t a, uint32_t b) {
    if (!a || !b || a == b || !dw3::GuardFree()) return false;
    const int fa = Fighter(a), fb = Fighter(b);
    if (fa && fb) return true;
    const bool la = !fa && LuBu(a), lb = !fb && LuBu(b);
    if (la && lb) return false;
    if (fa || fb) return !(la || lb) || (fa ? fa : fb) != g_holder;
    return la || lb || G<uint8_t>(a + 0x244) != G<uint8_t>(b + 0x244);
}
// ... of two sides and yet no enemies
bool Friends(uint32_t a, uint32_t b) {
    return a && b && dw3::GuardFree() && G<uint8_t>(a + 0x244) != G<uint8_t>(b + 0x244) && !Foes(a, b);
}
float Away(uint32_t a, uint32_t b) { return std::hypot(G<float>(a + 0x160) - G<float>(b + 0x160), G<float>(a + 0x168) - G<float>(b + 0x168)); }
// ... whom a CPU character has in sight: the nearest of the four and the other army, for Lu Bu and his guards the troops only when
// none of the four is there. It stays with one unless another is much nearer
uint32_t InSight(uint32_t me, float sight, bool fighters, bool others) {
    uint32_t foe = 0;
    float best = 0;
    const auto look = [&](uint32_t u) {
        if (!Stands(u)) return;
        float d = Away(me, u);
        if (d > sight || !Foes(me, u)) return;
        if (G<uint8_t>(me + 0x246) == G<uint8_t>(u + 0x248) && G<uint8_t>(me + 0x245) == G<uint8_t>(u + 0x243)) d *= 0.6f;
        if (!foe || d < best) foe = u, best = d;
    };
    if (fighters)
        for (int n = 1; n < 5; n++) look(FighterUnit(n));
    if (others && R32(kGroups))
        for (uint32_t g = 0; g < kSquad; g++)
            for (uint32_t i = 0; i < 9; i++) look(R32(R32(kGroups) + g * kGroupSize + i * 4));
    return foe;
}
// a decided match for everyone alone: 3 or 4 when that one is the last standing, 0 when it is player 1, 2 or nobody (the time)
int Champion() {
    if (!dw3::GuardFree() || (G<uint8_t>(0x411927) & 0x10)) return 0;
    if (!g_champion && dw3::GuardStanding() == 1)
        for (uint32_t p = 0; p < 2; p++)
            if (Stands(Warrior(p))) g_champion = int(p) + 3;
    return g_champion;
}
}  // namespace

namespace dw3 {
// a match of two teams: nobody comes back
bool GuardTeams() { return g_teams && GuardPlayers() && G<uint16_t>(kMode) == kVersus; }
bool GuardPartner(uint32_t unit) { return Whose(unit) < 2; }
bool GuardRivals(uint32_t a, uint32_t b) { return Foes(a, b); }
// everyone for themselves: whose force a unit is of, 1 to 4 a player's (Lu Bu's is his who holds the Seal), 5 and 6 the armies of side 0
// and 1; 0 not that kind of match (guard_colours.cpp)
int GuardForce(uint32_t unit) {
    if (!unit || !GuardFree()) return 0;
    if (const int n = Fighter(unit)) return n;
    if (g_holder && LuBu(unit)) return g_holder;
    return G<uint8_t>(unit + 0x244) ? 6 : 5;
}
// everyone for themselves: whom a squad is after, the nearest of the four it is an enemy of; 0 not that kind of match
uint32_t GuardFreeFoe(uint32_t squad) {
    if (!GuardFree()) return 0;
    const bool his = LuBuSquad(G<uint8_t>(squad + 0x35));
    uint32_t foe = 0;
    float best = 0;
    for (int n = 1; n < 5; n++) {
        const uint32_t u = FighterUnit(n);
        if (!Stands(u) || (his && n == g_holder)) continue;
        const float d = std::hypot(G<float>(u + 0x160) - G<float>(squad + 4), G<float>(u + 0x168) - G<float>(squad + 8));
        if (!foe || d < best) foe = u, best = d;
    }
    return foe;
}
// ... a cell of 1000 near player 3 or 4, the AI's too: squads there are no mere numbers (four_views.cpp)
bool GuardFreeNear(uint32_t x, uint32_t z) {
    if (!GuardFree()) return false;
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t u = Warrior(p); Stands(u) && std::abs(int(G<uint8_t>(u + 0x22A)) - int(x)) <= 3 &&
                                           std::abs(int(G<uint8_t>(u + 0x22B)) - int(z)) <= 3)
            return true;
    return false;
}
// everyone for themselves
bool GuardFree() { return g_free && GuardTeams(); }
// two against two on Chi Bi, where the armies come in waves
bool GuardWaves() { return GuardTeams() && !GuardFree() && G<uint8_t>(0x4117A5) == kChiBi; }
// the line of the stage's messages about to be shown: what it says on Chi Bi for the four, in a copy, the game's own left alone
// (battle_msg_guard.cpp)
void GuardChiBiMessage(uint32_t lines, uint32_t id) {
    static uint32_t block = 0, own = 0;
    if (id != kChiBiLine) return;
    const uint32_t at = lines + 4 * id;
    if (block && R32(at) == block) W32(at, own);
    if (!GuardTeams() || G<uint8_t>(0x4117A5) != kChiBi) return;
    const std::string s = ChiBiLine(static_cast<const char*>(::kernel::HostPtr(R32(at))), GuardFree());
    if (s.empty() || s.size() > 255) return;
    if (!block) block = mem::AllocSystem(256, 16);
    if (!block) return;
    std::memcpy(::kernel::HostPtr(block), s.c_str(), s.size() + 1);
    own = R32(at);
    W32(at, block);
    LOGI("guard versus: Chi Bi's message for %s", GuardFree() ? "everyone alone" : "80 a side");
}
int GuardStanding() {
    int n = 0;
    for (uint32_t p = 0; p < 2; p++) n += Stands(Player(p)) + Stands(Warrior(p));
    return n;
}
uint32_t GuardFighter(int n) { return FighterUnit(n); }
bool GuardFighterStands(int n) { return Stands(FighterUnit(n)); }
// 3 or 4 once after that player won (settings_ui.cpp; the game's own words are for players 1 and 2)
int GuardWinner() { return g_won.exchange(0); }
// Versus Mode confirmed on the main menu, three or four controllers there: TEAM BATTLE / FREE-FOR-ALL on the menu's own
// two-choice bar, then NO TROOPS / WITH TROOPS for the second; canceled there, the first again. 0 go on, -1 canceled, -2 left
// idle. Each begins on what was chosen last
int VersusAsk(X86Context& ctx, uint32_t cancel) {
    int plugged = 0;
    for (uint32_t port = 0; port < 4; port++) plugged += R32(kPads + port * kPadSize + kPadPlugged) != 0;
    if (!g_guard_versus || !GuardPlayers() || plugged < 3) return 0;
    const auto pixels = [](const auto& runs) {
        std::vector<uint8_t> out(288 * 96 / 2);
        size_t at = 0;
        for (const uint8_t run : runs)
            for (int n = (run >> 4) + 1; n && at < out.size() * 2; n--, at++) out[at / 2] |= uint8_t((run & 15) << (at & 1) * 4);
        return out;
    };
    for (;;) {
        int row = AskBar(ctx, pixels(kTeamsBar), kVersusBarColours, g_guard_free, cancel);
        if (row < 0) return row == -3 ? 0 : row;
        g_guard_free = row == 1;
        if (g_guard_free) {
            row = AskBar(ctx, pixels(kTroopsBar), kVersusBarColours, g_guard_troops, cancel);
            if (row == -1) continue;
            if (row < 0) return row;
            g_guard_troops = row == 1;
        }
        LOGI("guard versus: the menu, %d controllers: %s", plugged, !g_guard_free ? "team battle" : g_guard_troops ? "free-for-all with troops" : "free-for-all, no troops");
        return 0;
    }
}
// the Team Select on the screen: 0 it isn't, 1 player 3 picks, 2 player 4, 3 player 2 for the AI, + 3 everyone for themselves
int TeamSelect() {
    if (const int who = ChallengeTeamSelect()) return who;
    const int on = g_select;
    return !on ? 0 : (!R32(kSelectSlot) ? 1 : on + 1) + (g_free ? 3 : 0);
}
}  // namespace dw3

// [[hook]] at 0x85EEE in Versus Mode's loop, its character select (0x380E0(9, 2, &1, &2)) just returned eax: 0 the game goes
// back to the title. The Team Select: the same screen once more, for the partners, with the ports of who picks them in the
// two port words (the screen names the port itself, "Controller port3"). Canceled there (on_true 0x85ED8): the players
// pick again
bool Dw3GuardVersusSelect(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_picked = g_teams = g_free = g_troops = false;
    g_champion = g_holder = 0;
    g_ways = false;
    const int people = dw3::FreeControllers();
    if (!ctx.eax || R32(kCanceled) || !dw3::g_guard_versus || !dw3::GuardPlayers() || people < 1) return false;
    const uint32_t ports[2] = {R32(kPorts), R32(kPorts + 4)}, costumes[2] = {R32(kCostumes), R32(kCostumes + 4)};
    // as Dw3GuardPlayers gives the controllers out: the first free one player 1's partner, the second player 2's. With one
    // only, the AI plays player 2's, and player 2 says who that is
    uint32_t theirs[2] = {ports[1], ports[1]};
    int n = 0;
    for (uint32_t port = 0; port < 4 && n < 2; port++)
        if (port != ports[0] && port != ports[1] && R32(kPads + port * kPadSize + kPadPlugged)) theirs[n++] = port;
    const X86Context saved = ctx;
    ctx.esp -= 0x40;
    const uint32_t at = ctx.esp + 0x20;   // the two picks
    W32(at, kNobody), W32(at + 4, kNobody);
    W32(kPorts, theirs[0]), W32(kPorts + 4, theirs[1]);
    g_stage = R32(saved.esp + kStageAt);
    g_free = dw3::g_guard_free && SpotsOf(g_stage);
    g_troops = g_free && dw3::g_guard_troops;
    LOGI("guard versus: Team Select, controllers %u and %u, stage %u, %s", theirs[0] + 1, theirs[1] + 1, g_stage,
         !g_free ? "two against two" : g_troops ? "everyone for themselves, two armies against all" : "everyone for themselves, no troops");
    g_select = n < 2 ? 2 : 1;
    const uint32_t went = CallGuest(ctx, 0x380E0, {kVersus, 2, at, at + 4});
    g_select = 0;
    const bool canceled = R32(kCanceled) != 0;
    for (uint32_t p = 0; p < 2; p++) g_partner[p] = {R32(at + p * 4), R32(kCostumes + p * 4)};
    W32(kPorts, ports[0]), W32(kPorts + 4, ports[1]);
    W32(kCostumes, costumes[0]), W32(kCostumes + 4, costumes[1]);
    ctx = saved;
    if (!went) {
        ctx.eax = 0;
        return false;
    }
    if (canceled) {
        LOGI("guard versus: Team Select canceled, the players pick again");
        return true;
    }
    g_picked = g_partner[0].officer < kOfficers && g_partner[1].officer < kOfficers;
    if (!g_picked) LOGW("guard versus: Team Select gave %u and %u, a match for two", g_partner[0].officer, g_partner[1].officer);
    return false;
}

namespace {
// the players' records just filled: g_partner their Warriors, with a costume that goes with the others'
void Partners() {
    Partner all[4] = {{R32(Slot(0) + 0x58), G<uint8_t>(Slot(0) + 0x76)}, {R32(Slot(1) + 0x58), G<uint8_t>(Slot(1) + 0x76)}, g_partner[0], g_partner[1]};
    for (uint32_t i = 2; i < 4; i++) {
        Partner& me = all[i];
        if (me.officer >= kOfficers) continue;   // (a challenge: nobody picked one)
        const uint32_t picked = me.costume, mate = i - 2;
        // a costume of its own files (2, 3) beside the other team's or the other partner's same officer in another look: there is
        // room for one such pair a battle, the players' own; so the plain one
        for (uint32_t o = 0; o < i; o++)
            if (me.costume > 1 && o != mate && all[o].officer == me.officer && all[o].costume != me.costume) me.costume = 0;
        // one officer more than once: the other colour while nobody has that, as the select does for its two (0x38083)
        const auto worn = [&](uint32_t costume) {
            for (uint32_t o = 0; o < i; o++)
                if (all[o].officer == me.officer && all[o].costume == costume) return true;
            return false;
        };
        if (me.costume < 2 && worn(me.costume) && !worn(me.costume ^ 1)) me.costume ^= 1;
        G<uint8_t>(Slot(mate) + 0x72) = 2;
        G<uint8_t>(Slot(mate) + 0x74) = 1;
        G<uint8_t>(Slot(mate) + 0x75) = uint8_t(me.officer);
        G<uint8_t>(Slot(mate) + 0x77) = uint8_t(me.costume);
        LOGI("guard partners: player %u (officer %u, costume %u) has officer %u for a partner, costume %u (picked %u)%s", mate + 1,
             all[mate].officer, all[mate].costume, me.officer, me.costume, picked,
             int(mate) < dw3::FreeControllers() ? "" : ", the AI's");
    }
}
}  // namespace
namespace dw3 {
// a challenge (guard_challenge.cpp): the same for it, kNobody none
void GuardPartners(const uint32_t officer[2], const uint32_t costume[2]) {
    for (uint32_t p = 0; p < 2; p++) g_partner[p] = {officer[p], costume[p]};
    Partners();
}
}  // namespace dw3

// [[hook]] at 0x85F1B, a little later, the two players' records just filled for the characters picked
void Dw3GuardVersusTeams(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    g_teams = g_picked && G<uint8_t>(Slot(0) + 0x64) && G<uint8_t>(Slot(1) + 0x64);
    g_picked = false;
    std::memset(g_fallen, 0, sizeof g_fallen);
    if (!g_teams) return;
    Partners();
}

// [[hook]] at 0x133EF, a Warrior bodyguard (esi) being set up: its record's life, Musou, attack and defence just written, the
// rest about to be derived
void Dw3GuardVersusStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = Whose(unit);
    if (p > 1) return;
    const uint32_t officer = G<uint8_t>(Slot(p) + 0x75);
    if (officer >= kOfficers) return;
    const bool xtreme = XlChallengeStage() >= 0;   // the gauge full and no arrows, as the players'
    if (xtreme) G<uint16_t>(unit + 0x260) = 0;
    if (xtreme && G<int16_t>(unit + 0x230) > 0) {   // the officer's own stats as they have grown, which it has by now
        G<int16_t>(unit + 0x232) = G<int16_t>(unit + 0x262);
        LOGI("guard partners: player %u's partner %08X (officer %u), its own stats: life %d, Musou %d, attack %u, defence %u", p + 1, unit, officer,
             G<int16_t>(unit + 0x230), G<int16_t>(unit + 0x262), G<uint8_t>(unit + 0x25A), G<uint8_t>(unit + 0x25B));
        return;
    }
    const uint32_t row = kStats + officer * kStatsSize;
    const int life = std::min(G<int16_t>(row) + (dw3::GuardTeams() ? kMoreLife : 0), kMostLife);   // (0x131BE: not in a challenge)
    for (uint32_t at : {0x22Cu, 0x22Eu, 0x230u}) G<int16_t>(unit + at) = int16_t(life);
    G<int16_t>(unit + 0x262) = G<int16_t>(row + 2);
    G<int16_t>(unit + 0x232) = xtreme ? G<int16_t>(row + 2) : int16_t(0);   // the gauge begins empty
    G<uint8_t>(unit + 0x25A) = G<uint8_t>(row + 4), G<uint8_t>(unit + 0x25B) = G<uint8_t>(row + 5);
    LOGI("guard partners: player %u's partner %08X (officer %u), side %u: life %d, Musou %d, attack %u, defence %u", p + 1, unit, officer,
         G<uint8_t>(unit + 0x244), life, G<int16_t>(row + 2), G<uint8_t>(row + 4), G<uint8_t>(row + 5));
}
// [[hook]] at 0x13411, its weapon (+0x257) written, the models about to be loaded: the mode's own, as the players' (0x130EE)
void Dw3GuardVersusWeapon(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = Whose(ctx.esi);
    if (p > 1) return;
    const uint32_t officer = G<uint8_t>(Slot(p) + 0x75);
    if (officer < kOfficers) G<uint8_t>(ctx.esi + 0x257) = G<uint8_t>(kRows + officer * kRowSize + kWeapon);
}

namespace dw3 {
// what player p's team poses with once a match is decided, as 0x70EF0 has it for the players: 0x80 won, 0x84 not (the time is
// up, or both commanders fell), 0 not at all, it is beaten
uint32_t GuardTeamPose(uint32_t p) {
    const uint32_t result = G<uint8_t>(0x411927);
    if (GuardFree()) {   // the last one standing wins; the game has players 1 and 2 pose by themselves
        if (result & 0x10) return 0x84;
        if (Champion() != int(p) + 3) return 0;
        LOGI("guard versus: player %u is the last one standing", p + 3);
        return 0x80;
    }
    if (result >> p & 1) return 0;
    if (result >> (p ^ 1) & 1) return 0x80;
    if ((result & 0x10) || (result & 0xC) == 0xC) return 0x84;
    return result >> (p + 2) & 1 ? 0x80 : 0x84;
}
}

// [[hook]] at 0xC579A, how a battle ends: the result's bit in dl (1, 2 a player's team, 4, 8 a commander of side 1, 0, 0x10 time)
void Dw3GuardVersusEnd(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::GuardTeams()) LOGI("guard versus: the match is over, result %02X (before %02X)", ctx.edx & 0xFF, G<uint8_t>(0x411927));
}

// ---- everyone for themselves ----
namespace {
// player p's partner about to be made (its squad `rec`, the place in the formation `matrix`): in a corner of its own
struct {
    uint32_t rec = 0, matrix = 0;
    uint8_t was[0x48], place[0x40];
} g_moved;
}

// [[hook]] at 0x425E8, the units of the stage read, the players' among them found, the squads about to be made of them: the troops
// taken off (not Lu Bu, who isn't there yet), players 1 and 2 to places of their own where the game has them far apart
void Dw3GuardFreeUnits(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!dw3::GuardFree()) return;
    const Spots* spots = SpotsOf(G<uint8_t>(0x4117A5));
    int off = 0;
    if (!g_troops)
        for (uint32_t side = 0; side < 2; side++)
            for (uint32_t i = 0; i < kSquadsASide; i++) {
                const uint32_t row = kRoster + side * kRosterSide + i * kRosterSize;
                bool player = false;
                for (uint32_t p = 0; p < 2; p++) player |= R32(Slot(p) + 0x5C) == side && R32(Slot(p) + 0x54) == i;
                if (player || LuBuSquad(i) || !G<uint8_t>(row + 0x10)) continue;
                std::memset(::kernel::HostPtr(row), 0, kRosterSize);
                off++;
            }
    if (spots && spots->all)
        for (uint32_t p = 0; p < 2; p++) {
            const uint32_t row = kRoster + R32(Slot(p) + 0x5C) * kRosterSide + R32(Slot(p) + 0x54) * kRosterSize;
            for (const uint32_t at : {row, kRosterSecond}) {
                if (at == kRosterSecond && p == 0) continue;
                G<uint16_t>(at) = uint16_t(spots->x[p] / 100), G<uint16_t>(at + 2) = uint16_t(spots->z[p] / 100);
                G<uint8_t>(at + 4) = p ? 6 : 2;   // towards each other
            }
        }
    LOGI("guard versus: everyone for themselves on map %u: %s (%d squads off)%s", G<uint8_t>(0x4117A5), g_troops ? "two armies against all" : "no troops", off,
         spots && spots->all ? ", players 1 and 2 nearer" : "");
}

// [[hook]]s at 0x13969, a follower about to be made (0x12B20: [esp] its squad, [esp + 4] the formation's matrix), and 0x1396E,
// after it: players 3 and 4 begin in places of their own (kSpots), not beside players 1 and 2
void Dw3GuardFreeCorner(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_moved.rec = 0;
    if (!dw3::GuardFree()) return;
    const uint32_t rec = R32(ctx.esp), matrix = R32(ctx.esp + 4), p = uint32_t(G<uint8_t>(rec + 0x39)) - kSquad;
    const Spots* spots = SpotsOf(G<uint8_t>(0x4117A5));
    if (p > 1 || !spots) return;
    const float x = spots->x[p + 2], z = spots->z[p + 2];
    LOGI("guard versus: player %u begins at %.0f, %.0f (player %u at %.0f, %.0f)", p + 3, x, z, p + 1, G<float>(rec + 4), G<float>(rec + 8));
    g_moved.rec = rec, g_moved.matrix = matrix;
    std::memcpy(g_moved.was, ::kernel::HostPtr(rec), sizeof(g_moved.was));
    std::memcpy(g_moved.place, ::kernel::HostPtr(matrix), sizeof(g_moved.place));
    G<float>(rec + 4) = x, G<float>(rec + 8) = z;
    G<float>(rec + 0x1C) = std::atan2((spots->x[0] + spots->x[1]) / 2 - x, (spots->z[0] + spots->z[1]) / 2 - z);   // towards the middle
    G<uint8_t>(rec + 0x22) = uint8_t(x / 5000), G<uint8_t>(rec + 0x23) = uint8_t(z / 5000);
    for (uint32_t i = 0; i < 16; i++) G<float>(matrix + i * 4) = i == 15 ? 1.0f : 0.0f;
}
void Dw3GuardFreeCornerBack(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_moved.rec) return;
    const uint32_t unit = ctx.esi;
    G<float>(unit + 0x54) = G<float>(unit + 0x0C) = G<float>(g_moved.rec + 0x1C);
    std::memcpy(::kernel::HostPtr(g_moved.rec), g_moved.was, sizeof(g_moved.was));
    std::memcpy(::kernel::HostPtr(g_moved.matrix), g_moved.place, sizeof(g_moved.place));
    g_moved.rec = 0;
}

// Are these two enemies? The game compares their sides (+0x244), one of them in a register: for enemies of one side on_true, past
// the jump taken for friends, for friends of two (the troops) the other's side into the register. [[hook]]s at the comparisons:
namespace {
bool Asked(uint32_t a, uint32_t b, uint32_t& side, uint32_t other) {
    if (Foes(a, b)) return true;
    if (Friends(a, b)) side = (side & ~0xFFu) | G<uint8_t>(other + 0x244);
    return false;
}
}
bool Dw3GuardFreeMelee(X86Context& ctx, uint8_t* base) { (void)base; return Asked(ctx.ecx, ctx.eax, ctx.edx, ctx.eax); }       // 0x16ABC: a blow
bool Dw3GuardFreeShot(X86Context& ctx, uint8_t* base) { (void)base; return Asked(R32(ctx.ebx), ctx.eax, ctx.edx, ctx.eax); }   // 0x31BD6, 0x31DE9: arrows, a rider
bool Dw3GuardFreeHorse(X86Context& ctx, uint8_t* base) { (void)base; return Asked(ctx.ebx, ctx.esi, ctx.eax, ctx.ebx); }       // 0x79199: run down
bool Dw3GuardFreeAim(X86Context& ctx, uint8_t* base) { (void)base; return Asked(R32(ctx.ecx), ctx.ebx, ctx.eax, ctx.ebx); }    // 0xB0676: the bow's aim (al is in eax's place)
bool Dw3GuardFreeBar(X86Context& ctx, uint8_t* base) { (void)base; return Asked(ctx.esi, ctx.ecx, ctx.eax, ctx.ecx); }         // 0x110FC: whose life is shown
// [[hook]] at 0x795A6, a player's food for its squad too: not for a rival (on_true 0x795AB)
bool Dw3GuardFreeFood(X86Context& ctx, uint8_t* base) { (void)ctx, (void)base; return dw3::GuardFree(); }

namespace {
// Lu Bu's way about Wu Territory. The game's own (0x70020, a few points a cell of 5000) has him go to and fro at the gate he
// comes in by, there for a player to come near. These see every place of the arena between them (route.py, hunt.py)
constexpr float kWay[][2] = {{42000, 3000},  {41900, 5600},  {39800, 6600},  {39800, 9000},  {38000, 10200}, {41400, 11300},
                             {41500, 9000},  {44000, 8800},  {44000, 11300}, {42700, 8700},  {42700, 11500}, {42700, 13300},
                             {39000, 12200}, {36500, 12800}, {36400, 8200},  {37200, 6800},  {43200, 6500}};
constexpr int kWays = int(std::size(kWay));
float g_step[kWays][kWays], g_way[kWays][kWays];   // from one straight to another, and at all; g_ways: worked out
// no wall between two places, by the game's own test; `at` has room for them
bool Clear(X86Context& ctx, uint32_t at, const float* a, const float* b) {
    const float both[8] = {a[0], 0, a[1], 1, b[0], 0, b[1], 1};
    for (uint32_t i = 0; i < 8; i++) G<float>(at + i * 4) = both[i];
    return !(CallGuest(ctx, 0x3F2A0, {at, at + 0x10, 0}) & 0x26);
}
float Apart(const float* a, const float* b) { return std::hypot(a[0] - b[0], a[1] - b[1]); }
// where he walks to now to get from a to b: into to
void Way(X86Context& ctx, uint32_t at, const float* a, const float* b, float* to) {
    to[0] = b[0], to[1] = b[1];
    if (Clear(ctx, at, a, b)) return;
    if (!g_ways) {
        for (int i = 0; i < kWays; i++)
            for (int j = 0; j < kWays; j++)
                g_step[i][j] = i == j ? 0 : Clear(ctx, at, kWay[i], kWay[j]) && Clear(ctx, at, kWay[j], kWay[i]) ? Apart(kWay[i], kWay[j]) : kFar;
        std::memcpy(g_way, g_step, sizeof(g_way));
        for (int k = 0; k < kWays; k++)
            for (int i = 0; i < kWays; i++)
                for (int j = 0; j < kWays; j++) g_way[i][j] = std::min(g_way[i][j], g_way[i][k] + g_way[k][j]);
        g_ways = true;
    }
    float from[kWays], on[kWays], best = kFar;
    for (int i = 0; i < kWays; i++) {
        from[i] = Clear(ctx, at, a, kWay[i]) ? Apart(a, kWay[i]) : kFar;
        on[i] = Clear(ctx, at, kWay[i], b) ? Apart(kWay[i], b) : kFar;
    }
    int first = -1, last = -1;
    for (int i = 0; i < kWays; i++)
        for (int j = 0; j < kWays; j++)
            if (const float d = from[i] + g_way[i][j] + on[j]; d < best) best = d, first = i, last = j;
    if (first < 0) return;
    if (from[first] < 150) {   // there: on to the next
        if (first == last) return;
        int next = first;
        best = kFar;
        for (int k = 0; k < kWays; k++)
            if (const float d = g_step[first][k] + g_way[k][last]; k != first && d < best) best = d, next = k;
        first = next;
    }
    to[0] = kWay[first][0], to[1] = kWay[first][1];
}

// `me` (its group's row) goes for `foe`: fought as 0xDE640 fights a target, walked to as 0xDE5D6 does while it isn't in reach
void GoesFor(X86Context& ctx, uint32_t me, uint32_t row, uint32_t foe) {
    const X86Context saved = ctx;
    G<uint8_t>(me + 0x246) = G<uint8_t>(foe + 0x248), G<uint8_t>(me + 0x245) = G<uint8_t>(foe + 0x243);
    G<uint8_t>(me + 0x247) = 6;   // fights a target
    ctx.esi = me;
    const uint32_t reach = CallGuest(ctx, 0xDC140, {foe});
    ctx = saved;
    const uint8_t rides = G<uint8_t>(me + 0x241);
    if (!reach) {
        ctx.ecx = me, ctx.eax = foe + 0x160;
        if (LuBu(me)) {
            ctx.esp = (ctx.esp - 0x60) & ~0xFu;
            const uint32_t at = ctx.esp + 0x20;
            const float a[2] = {G<float>(me + 0x160), G<float>(me + 0x168)}, b[2] = {G<float>(foe + 0x160), G<float>(foe + 0x168)};
            float to[2];
            Way(ctx, at, a, b, to);
            G<float>(at) = to[0], G<float>(at + 4) = 0, G<float>(at + 8) = to[1], G<float>(at + 12) = 1;
            ctx.ecx = me, ctx.eax = at;
        }
        CallGuest(ctx, 0xDBDD0, {uint32_t(G<uint8_t>(foe + 0x24F))});
    } else if (rides == 2 || rides == 3) {
        ctx.eax = row, ctx.ecx = me;
        CallGuest(ctx, 0xDDDA0, {foe});
    } else if (rides == 4) {
        ctx.eax = foe, ctx.ecx = me;
        CallGuest(ctx, 0xDDB30, {});
    } else {
        ctx.eax = me, ctx.ebx = foe;
        CallGuest(ctx, 0xDD9A0, {row});
    }
    ctx = saved;
}
// one of the troops, or Lu Bu, of `squad`: whom it sees it fights; false, nobody there, it does as its squad does
bool Engages(X86Context& ctx, uint32_t me, uint32_t squad, uint32_t row) {
    if (!dw3::GuardFree() || Fighter(me)) return false;
    if (const uint8_t does = G<uint8_t>(squad + 0x36); does == 3 || does == 4) return false;   // it retreats
    const bool his = LuBu(me);
    const uint8_t post = G<uint8_t>(R32(squad) + 0x14);   // 7, 8 hold a place
    const float sight = his ? kSight : G<uint8_t>(squad + 0x36) == 5 ? kFightSight : post == 7 || post == 8 ? kGuardSight : kSight;
    uint32_t foe = InSight(me, sight, true, !his);
    if (!foe && his) foe = InSight(me, kSight, false, true);
    if (!foe && his) foe = InSight(me, kFar, true, false);   // nobody near: after the nearest of the four
    if (!foe) return false;
    static uint32_t frames = 0;
    if (!(frames++ % 1200))
        LOGI("guard versus: side %u's squad %u goes for %s %d, %.0f away", G<uint8_t>(me + 0x244), G<uint8_t>(me + 0x249),
             Fighter(foe) ? "player" : LuBu(foe) ? "Lu Bu, squad" : "the other army's squad", Fighter(foe) ? Fighter(foe) : int(G<uint8_t>(foe + 0x249)),
             Away(me, foe));
    GoesFor(ctx, me, row, foe);
    return true;
}
// one of the four played by the AI (n, 1 to 4), for itself: the nearest of the others, or a nearer one of the troops
void FightsAlone(X86Context& ctx, uint32_t me, uint32_t row, int n) {
    static uint32_t after[4] = {};
    uint32_t foe = 0, &was = after[n - 1];
    float best = 0;
    for (const uint32_t u : {FighterUnit(1), FighterUnit(2), FighterUnit(3), FighterUnit(4), InSight(me, kBeside, false, true)}) {
        if (u == me || !Stands(u)) continue;
        const float d = Away(me, u) * (u == was ? 0.6f : 1.0f);   // it stays with one unless another is much nearer
        if (!foe || d < best) foe = u, best = d;
    }
    if (foe != was && (!foe || Fighter(foe)))
        LOGI("guard versus: player %d's AI goes for %s%d", n, foe ? "player " : "nobody, ", Fighter(foe));
    was = foe;
    if (!foe)
        W32(me + 0x1A4, 0), W32(me + 0x1AC, 0);
    else
        GoesFor(ctx, me, row, foe);
}
}  // namespace

// [[hook]] at 0xDF504, the AI about to think for a follower (ecx; esi its squad, eax its row of the group table) as its squad does,
// 0xDEF10; on_true 0xDF509, after it. Players 3 and 4's here for themselves: the nearest of the others, or a nearer one of the troops
bool Dw3GuardFreeThinks(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t me = ctx.ecx, row = ctx.eax, p = Whose(me);
    if (!dw3::GuardFree()) return false;
    if (p > 1) return Engages(ctx, me, ctx.esi, row);
    FightsAlone(ctx, me, row, int(p) + 3);
    return true;
}
// [[hook]] at 0xDEE43, a squad's leader (edi; ebp the squad, ebx the row), its place just noted in the squad, about to think in
// 0xDED60; on_true 0xDEEE2, its end
bool Dw3GuardFreeLeads(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::AutoPlays(ctx.edi)) {   // player 1 or 2 on autopilot, in any battle
        if (dw3::GuardFree()) {
            FightsAlone(ctx, ctx.edi, ctx.ebx, Fighter(ctx.edi));
            return true;
        }
        if (G<uint8_t>(ctx.ebp + 0x36) == 5) return false;   // the squad fights as any does
        const uint32_t foe = dw3::AutoFoe(ctx, ctx.edi);
        if (foe) GoesFor(ctx, ctx.edi, ctx.ebx, foe);
        return foe != 0;
    }
    return Engages(ctx, ctx.edi, ctx.ebp, ctx.ebx);
}

// [[hook]] at 0x42FB6, the squads' places (0x21F778) just written for this frame: the players' are always there to be found by the
// other side's squads; where, for a squad, Places has (guard_players.cpp)
void Dw3GuardFreePlaces(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!dw3::GuardFree() || !R32(kPlaces)) return;
    for (uint32_t p = 0; p < 2; p++)
        G<uint8_t>(R32(kPlaces) + (R32(Slot(p) + 0x5C) * kSquadsASide + R32(Slot(p) + 0x54)) * kPlaceSize + 5) = 0;
    static uint32_t frames = 0;
    if (!g_troops || ++frames % 600 || !R32(kGroups)) return;
    int stand[2] = {}, players[2] = {}, army[2] = {};   // for the log: how many of each side there are, and whom they fight
    for (uint32_t g = 0; g < kSquad; g++)
        for (uint32_t i = 0; i < 9; i++) {
            const uint32_t u = R32(R32(kGroups) + g * kGroupSize + i * 4), side = u ? G<uint8_t>(u + 0x244) : 2;
            if (side > 1 || !Stands(u)) continue;
            stand[side]++;
            if (G<uint8_t>(u + 0x247) == 6) (G<uint8_t>(u + 0x246) >= kSquad ? players : army)[side]++;
        }
    LOGI("guard versus: near the players side 0 has %d (%d after players, %d after side 1), side 1 %d (%d after players, %d after side 0)",
         stand[0], players[0], army[0], stand[1], players[1], army[1]);
}
// [[hook]] at 0x6FA75, the cell of 5000 a squad (esi) is to march to (bl and [esp + 0x18], [esp + 0x19]), the enemy player's as a rule:
// the nearest of the four's or of the other side's squads'. Not while it holds its place, retreats, or if none is on its level
void Dw3GuardFreeMarch(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t squad = ctx.esi;
    if (!dw3::GuardFree() || !G<uint8_t>(squad + 0x37) || G<uint8_t>(squad + 0x36) == 3 || G<uint8_t>(squad + 0x36) == 4) return;
    if (G<uint8_t>(R32(squad) + 0x14) != 1) return;   // 1 goes for a squad
    const uint8_t level = G<uint8_t>(squad + 0x3A);
    const uint32_t foe = dw3::GuardFreeFoe(squad);
    uint32_t cell = 0;
    float best = 0;
    const auto look = [&](float x, float z, uint32_t at) {
        const float d = std::hypot(x - G<float>(squad + 4), z - G<float>(squad + 8));
        if (!cell || d < best) cell = at, best = d;
    };
    if (foe && G<uint8_t>(foe + 0x24F) & level) look(G<float>(foe + 0x160), G<float>(foe + 0x168), foe + 0x228);
    for (uint32_t i = 0; i < kSquadsASide; i++) {   // as 0x72530 picks one: there, no gate, not on the run, no player's
        const uint32_t q = Squad(G<uint8_t>(squad + 0x34) ^ 1, i), info = R32(q);
        if (!info || G<uint8_t>(q + 0x3D) || !G<uint8_t>(info + 0x10) || G<uint8_t>(info + 0x13) == 6) continue;
        if (const uint32_t g = G<uint8_t>(q + 0x39) - kSquad; g < 2) continue;   // (0x4A: far from everyone, a mere number)
        if (const uint8_t in = G<uint8_t>(info + 0x15); in == 1 || in == 2 || in == 4) continue;
        if (const uint8_t does = G<uint8_t>(q + 0x36); does >= 2 && does <= 4) continue;
        if (G<uint8_t>(q + 0x3A) & level) look(G<float>(q + 4), G<float>(q + 8), q + 0x22);
    }
    if (!cell) return;
    const uint8_t x = G<uint8_t>(cell), z = G<uint8_t>(cell + 1);
    ctx.ebx = (ctx.ebx & ~0xFFu) | x;
    G<uint8_t>(ctx.esp + 0x18) = x, G<uint8_t>(ctx.esp + 0x19) = z;
}
// [[hook]] at 0x8CA50, whether a commander, squad 0 of either side, fell: that ends no match for everyone alone unless it is the
// player (on_true 0x8CAA3)
bool Dw3GuardFreeCommanders(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return dw3::GuardFree() && (R32(Slot(0) + 0x54) || R32(Slot(1) + 0x54));
}
// [[hook]] at 0xC6F40, the stage's script about to do something (edi: +4 what), its event having happened. Two of the stages have
// a win of their own there (0x1F 2 or 3, side 1 or 0 has lost): Chi Bi one side without a soldier left, Fan Castle a commander's
// fall. Not for everyone alone (on_true 0xC6FBF, on to the next)
bool Dw3GuardFreeScript(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int side = G<int16_t>(ctx.edi + 6);
    if (!dw3::GuardFree() || G<int16_t>(ctx.edi + 4) != 0x1F || (side != 2 && side != 3)) return false;
    LOGI("guard versus: side %d has lost by the stage's own rule, the four fight on", 3 - side);
    return true;
}
// [[hook]] at 0x120B6, a squad (edi) has lost its last soldier and is about to count as beaten. Two against two on Chi Bi it is
// filled up again where it began (0xC24B0, as at the start, and as the soldiers of a gate come back at 0x12883) until it was
// beaten kWaves times (on_true 0x120C2); 0x13A20 puts it on the field as it does any
bool Dw3GuardVersusWave(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t squad = ctx.edi, at = (squad - kSquads) / kSquadSize, side = at / kSquadsASide, number = at % kSquadsASide;
    if (!dw3::GuardWaves() || side > 1 || number >= std::size(g_fallen[0]) || !G<uint8_t>(R32(squad) + 0x12)) return false;
    const int fallen = ++g_fallen[side][number];
    LOGI("guard versus: side %u's squad %u beaten, %d of %d", side, number, fallen, kWaves);
    if (fallen >= kWaves) return false;
    const X86Context saved = ctx;
    ctx.esi = squad;
    CallGuest(ctx, 0xC24B0, {});
    ctx = saved;
    G<uint8_t>(squad + 0x39) = 0x4A, G<uint8_t>(squad + 0x3A) = 1, G<uint8_t>(squad + 0x3D) = 0;
    return true;
}
// [[hook]] at 0xC3476, a stage's script has counted a side's soldiers (ebx, the side's squads just gone through by esi): none left
// is no loss while a squad is still to come back (one on its last wave is not: its bodies may still lie there)
void Dw3GuardVersusWavesLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t side = (ctx.esi - kSquads) / (kSquadSize * kSquadsASide) - 1;
    if (ctx.ebx || side > 1 || !dw3::GuardWaves()) return;
    for (uint32_t n = 0; n < std::size(g_fallen[0]); n++) {
        const uint32_t squad = Squad(side, n), info = R32(squad);
        if (info && G<uint8_t>(info + 0x12) && G<uint8_t>(info + 0x10) && g_fallen[side][n] < kWaves - 1) ctx.ebx = 1;
    }
}
// [[hook]] at 0xDA4F6, on Chi Bi (only): whoever of a side is beaten (edi), its other side's player has the K.O., by whomever (the
// argument at +0x18). With four players each has its own K.O.s, as everywhere (on_true 0xDA587)
bool Dw3GuardVersusChiBi(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::GuardFree() || (dw3::GuardTeams() && Fighter(R32(ctx.esp + 0x18)));
}

// [[hook]] at 0x796CF, a player (esi) took the Imperial Seal: eax, whose (0x42630), is the player's number, a Warrior's own address:
// its player's then, whose side Lu Bu comes to (0xC7940). Everyone for themselves: who has him. Between two of one side the game
// changes nothing: its line for the other case (0xC7A0D) here
void Dw3GuardSeal(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = Whose(unit);
    if (p < 2) {
        LOGI("guard versus: player %u took the Imperial Seal", p + 3);
        ctx.eax = p;
    }
    if (!dw3::GuardFree() || G<uint8_t>(0x4117A5) != kWuTerritory) return;
    const int me = Fighter(unit);
    if (!me || ctx.eax > 1) return;
    const uint32_t side = R32(Slot(ctx.eax) + 0x5C), here = Squad(side, kLuBu), there = Squad(side ^ 1, kLuBu);
    const auto is = [](uint32_t squad) { return G<uint8_t>(R32(squad) + 0x15); };   // 0 in, 2 not yet, 4 the other side has him
    const bool first = is(there) == 2, comes = !first && is(there) != 4 && !G<uint8_t>(there + 0x3D);
    const bool same = !first && !comes && is(here) != 4 && !G<uint8_t>(here + 0x3D);
    if (!first && !comes && !same) return;   // beaten
    const int was = g_holder;
    g_holder = me;
    LOGI("guard versus: Lu Bu is with player %d%s", me, first ? ", he comes" : comes ? ", from the other side" : me == was ? " still" : ", within the side");
    if (!same || me == was) return;
    constexpr uint32_t kLines = 0x587100, kLinesSize = 0x18, kLinesNumber = 0x58785E;
    const int n = G<int16_t>(kLinesNumber);
    if (n >= 0x40) return;
    if (n > 0) std::memmove(::kernel::HostPtr(kLines + kLinesSize), ::kernel::HostPtr(kLines), uint32_t(n) * kLinesSize);
    const uint32_t line[6] = {0x15, G<uint16_t>(R32(here) + 0x0A), 0, 0, 1, 1};
    for (uint32_t i = 0; i < 6; i++) W32(kLines + i * 4, line[i]);
    G<int16_t>(kLinesNumber) = int16_t(n + 1);
}

// [[hook]] at 0xDA788, where a unit (edi) beaten by one of its side (esi) ends up, nothing counted: a player's K.O. counts, as 0xDA698
// and 0xDA6B9 have it (not when the third argument leaves the counting out, 0xDA67D). The squads' own counts stay alone:
// both are in the same force
void Dw3GuardFreeKo(X86Context& ctx, uint8_t* base) {
    if (R32(ctx.esp + 0x20) || !Fighter(ctx.esi) || !Foes(ctx.esi, ctx.edi)) return;
    const X86Context saved = ctx;
    if (!G<uint8_t>(ctx.esi + 0x242)) {
        CallGuest(ctx, 0xD6740, {ctx.esi, ctx.edi});
        ctx = saved;
    } else {
        Dw3FourViewsKo(ctx, base);
        Dw3GuardBeats(ctx, base);
        ctx = saved;
    }
    LOGI("guard versus: %08X beat %08X of its own side, counted", ctx.esi, ctx.edi);
}
// [[hook]] at 0x157B0, a player (ebx) has hit someone (esi), noted as its enemy for the bar if of the other side (0xDA7C0)
void Dw3GuardFreeHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Foes(ctx.ebx, ctx.esi)) return;
    G<uint8_t>(ctx.ebx + 0x246) = G<uint8_t>(ctx.esi + 0x248), G<uint8_t>(ctx.ebx + 0x245) = G<uint8_t>(ctx.esi + 0x243);
}

// [[hook]] at 0x706FF, Versus Mode's music for the end: player 3 or 4 won, so the victory's (on_true 0x70791), not the draw's
bool Dw3GuardFreeMusic(X86Context& ctx, uint8_t* base) { (void)ctx, (void)base; return Champion() != 0; }

// [[hook]] at 0x5749F, one of the end banners read (eax the block, ebx which: 0 "Player 1 Victorious"): players 3 and 4's are
// made from it
void Dw3GuardFreeBannerRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx || !ctx.eax || !dw3::GuardFree()) return;
    const auto* one = static_cast<const uint8_t*>(::kernel::HostPtr(ctx.eax));
    for (int p = 0; p < 2; p++) g_banner[p] = guard_banner::Make(one, p + 3);
    if (g_banner[0].empty()) LOGI("guard versus: another language's end banner, plain words for players 3 and 4");
}
// [[hook]] at 0x56B4F, which of the banners the end shows (0 to 2 in this mode: player 1, player 2, draw; on_true 0x56C48, it in
// ecx): player 3 or 4's in the fourth place, which this mode leaves empty. Its two pictures are handed over as 0x574A6 does
bool Dw3GuardFreeBanner(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kPlace = 3, kHandles = 0x3B8480, kPalettes = 0x160, kPage = 7, kTextures = 0x5A0D00;
    const int who = Champion();
    if (!who) return false;
    const auto& d = g_banner[who - 3];
    const uint32_t pictures = R32(kTextures), pictures_used = R32(kTextures + 8), palettes = R32(kTextures + 4), palettes_used = R32(kTextures + 12);
    static uint32_t block = 0;
    if (!block) block = mem::AllocSystem(guard_banner::kSize, 64);
    if (d.empty() || !block || pictures_used + 2 > pictures || palettes_used + 2 > palettes) {
        LOGI("guard versus: no end banner for player %d (textures %u of %u, palettes %u of %u)", who, pictures_used, pictures, palettes_used, palettes);
        g_won = who;
        return false;
    }
    std::memcpy(::kernel::HostPtr(block), d.data(), d.size());
    const X86Context saved = ctx;
    for (uint32_t half = 0; half < 2; half++) {
        const uint32_t picture = CallGuest(ctx, 0xD88A0, {block, half});
        // 64 bits: the picture's place, and its palette's in the upper half
        const uint64_t handle = ::kernel::CallGuest64(ctx, 0xD8AA0, {picture, half << 8, kPlace << 6, kPage, kPalettes + kPlace * 2 + half, 1});
        W32(kHandles + kPlace * 16 + half * 8, uint32_t(handle)), W32(kHandles + kPlace * 16 + half * 8 + 4, uint32_t(handle >> 32));
    }
    ctx = saved;
    LOGI("guard versus: \"Player %d Victorious\" (textures %u of %u, palettes %u of %u, %08X %08X, %08X %08X)", who, R32(kTextures + 8), pictures, R32(kTextures + 12), palettes,
         R32(kHandles + kPlace * 16), R32(kHandles + kPlace * 16 + 4), R32(kHandles + kPlace * 16 + 8), R32(kHandles + kPlace * 16 + 12));
    ctx.ecx = kPlace;
    return true;
}
