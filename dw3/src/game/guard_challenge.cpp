// Challenge Mode for two to four (X, 27 Dec 2026): the two Original ones, Time Attack and Endurance, together; of
// Xtreme Legends' Balancing Act together, Speed Demon a race and Combo Mania with a score each; Ironman, all three in a row, a team's.
//
// Challenge Mode runs on Versus Mode's own code and has room for player 2 everywhere; only its loop 0x85CE0 never asks for one:
// it calls the character select 0x380E0(mode, players, &first, &second) with 0 players, where Free Mode has 2 and lets a second
// controller press Start there. 0x86C30 then fills both player records, player 2 on side 1, the enemies'.
//
// The battle goes on while one of the two stands (Held, guard_players.cpp), with its revives and the way back after 30 seconds.
// Neither map has gates: beside the other one (Make). The records are their own (guard_records.cpp).
//
// Players 3 and 4: once player 2 is in, Start on another controller joins as 3, then 4, whatever its port. After the two have
// picked, the Team Select for those who joined, as in Versus Mode (guard_versus.cpp): they are the Warriors of players 1 and 2,
// with what a player has in this mode. guard_players.cpp gives each its controller (ChallengeSeat), four_views.cpp its screen.
// The AI plays for nobody here, but with the autopilot on, for tests.
//
// Endurance counts K.O.s for 90 minutes: everyone's together, shown in the battle and on the results (ChallengeTeam). Its officers
// come back two at a time, stronger, once player 1 is in the far corner from them (0xC2850); here once any of the four is
// (Dw3GuardChallengeWaves).
//
// Speed Demon: whoever is first in the goal's square ends it for all (condition 0x0F looks at the two players only: 3 and 4 in
// Dw3GuardChallengeGoal). Who fell is back where it lies, not beside somebody: that would be a short cut (ChallengeRace,
// guard_players.cpp). At the end the winner has the victory pose, the others the other one. Combo Mania: the scores are xl_combo.cpp's,
// the best when the time is up wins.
//
// Balancing Act (X, 27 Dec 2026): who falls off the bridge cries out, dies where the enemies do and is back after 30 seconds at an
// end of the bridge; the fall is nobody's K.O. It goes on while one of the four stands (ChallengeBridgeFrame, called by
// BalancingFrame in xl_challenge.cpp, whose rules for one player stay as they are). The enemies hunt the nearest on the deck.
//
// Ironman (X, 27 Dec 2026): the players stay the same over its three stages, whose scores are added up as for one: the time of whoever
// is first in Speed Demon's goal, all K.O.s on the bridge, everyone's points in Combo Mania. Nobody wins or loses alone there.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

int XlChallengeType();   // xl_challenge.cpp: the Xtreme challenge picked, -1 an Original one
int XlChallengeStage();  // xl_variant.cpp: the one that runs
int XlComboManiaScore(int person);   // xl_combo.cpp
void XlComboManiaStart();

namespace dw3 {
int ChallengeWon();
bool& GuardPlayers();       // guard_players.cpp
int PlayerBack(uint32_t player);
uint32_t FourViewsKos(uint32_t p);   // four_views.cpp: the K.O.s of player 3 + p
int XlIronStage(int i);              // xl_challenge.cpp: Ironman's stage i, its score, -1 not played yet
void GuardRecordsNewRun();           // guard_records.cpp
int& AutoPlayers();                  // guard_auto.cpp: whom the AI plays, for tests
void GuardPartners(const uint32_t officer[2], const uint32_t costume[2]);   // guard_versus.cpp: Warriors for the two
}
void Dw3FourViewsKo(X86Context& ctx, uint8_t* base);   // four_views.cpp: a K.O. for a steered bodyguard
void Dw3GuardBeats(X86Context& ctx, uint8_t* base);    // guard_players.cpp: ... its line

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMode = 0x411928, kStage = 0x4117A5, kFlags = 0x3E4BC4, kTwoPlayers = 0x400;
constexpr uint16_t kChallenge = 10;
constexpr uint32_t kTimeAttack = 21, kEndurance = 10, kSpeedDemon = 13, kComboMania = 21;   // their maps
constexpr uint32_t kBalancing = 18;
constexpr int kRace = 0, kBridge = 1, kScores = 2, kIron = 3;   // XlChallengeType(); XlChallengeStage() is never Ironman
// the bridge: x 72250 to 72750 along z, the deck at -4900 (y grows downward), level from z 51000 to 54000; the moat's bottom is
// at -3500 to 0. The enemies come in at z 51500, 53300 to 53500 and 54500
constexpr float kDeck = -4900, kBridgeX = 72500, kMiddle = 52500, kEnds[2] = {51200, 53900};
constexpr uint32_t kOutcome = 0x411927, kReached = 4, kTimeUp = 0x10;
constexpr uint32_t kNobody = 0x29;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78, kIn = 0x64, kOfficer = 0x58, kSide = 0x5C, kSquadOf = 0x54, kUnit = 0x50;
constexpr uint32_t kControls = 0x5428B8, kUnitAt = 0x24;   // player 1's control struct, its unit
constexpr float kBeside = 220;   // apart in the closing pose
constexpr uint32_t kRoster = 0x394738, kRosterSize = 0x20, kRosterSide = 0x1FE0, kRosterSecond = 0x394710;   // see guard_versus.cpp

constexpr uint32_t kPorts = 0x3A5CEC, kPads = 0x3A57CC, kPadSize = 0x144, kPadPlugged = 0xC8, kPadPressed = 0xF8;
constexpr uint32_t kCanceled = 0x5952A8, kCostumes = 0x3ADE98, kSelectSlot = 0x372A34, kJoined = 0x404810;
constexpr uint32_t kSquad = 0x48;   // the players' groups
constexpr uint32_t kSquads = 0x3986F8, kSquadSize = 0x48;
constexpr uint32_t kGroups = 0x3743C8, kGroupSize = 0x30, kKos = 0x24;
// Endurance's waves: side 1's squads, their entries as they were at the start, the corner to be in for each two officers
constexpr uint32_t kEnemies = 0x39CEB0, kStarts = 0x3953B8, kStartSize = 0x20, kEnemySquads = 0x58, kZones = 0x264FB8;
constexpr float kCell = 5000, kSeen = 2900, kRound = 1500;   // the game's own corners keep player 1 that far from any of them, and from their part

int g_joined[2] = {-1, -1};   // the ports of players 3 and 4
std::atomic<int64_t> g_ending{0};   // when Xtreme's end screen was last there
bool g_joining = false;       // the players' select runs
bool g_second = false;        // ... player 2 is in
uint32_t g_officer[2] = {kNobody, kNobody}, g_costume[2] = {};   // what 3 and 4 picked
std::atomic<int> g_team{0}, g_prompt[2] = {};   // for the picture
std::atomic<int64_t> g_fighting{0}, g_results{0};   // ... when an Endurance battle, a results page, was last there
std::atomic<int> g_first{0};     // Speed Demon: 1 to 4 who reached the goal, 0 nobody yet
std::unordered_map<uint32_t, int> g_hitter;   // Balancing Act: who of the four hit an enemy last
bool g_cried[4] = {};            // ... its fall was heard
std::atomic<bool> g_told{true};  // ... or Combo Mania: the winner was shown
bool g_machine = false;          // the autopilot had a part in the run

// whose Warrior it is, 2 none
uint32_t Mate(uint32_t unit) {
    if (!unit || G<uint8_t>(unit + 0x242) != 1) return 2;
    const uint32_t p = uint32_t(G<uint8_t>(unit + 0x248)) - kSquad;
    return p < 2 ? p : 2;
}
uint32_t Slot(uint32_t p) { return kSlots + p * kSlotSize; }
// whether a challenge is one two can play
bool Offered(uint32_t stage) {
    if (!dw3::GuardPlayers()) return false;
    const int type = XlChallengeType();
    return type < 0 ? stage == kTimeAttack || stage == kEndurance : (type == kRace && stage == kSpeedDemon) || (type == kBridge && stage == kBalancing) ||
                                                                   (type == kScores && stage == kComboMania) ||
                                                                   (type == kIron && (stage == kSpeedDemon || stage == kBalancing || stage == kComboMania));
}
int64_t Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
// player n's (0-3) character in the battle, 0 it has none or it is down
uint32_t Fighter(uint32_t n) {
    const uint32_t groups = R32(kGroups);
    if (!groups) return 0;
    for (uint32_t s = n < 2 ? 0 : 1; s < (n < 2 ? 1u : 9u); s++) {
        const uint32_t u = R32(groups + (kSquad + (n & 1)) * kGroupSize + s * 4);
        if (u && (n < 2 || G<uint8_t>(u + 0x242) == 1) && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0) return u;
    }
    return 0;
}
}  // namespace

namespace dw3 {
// a challenge with player 2 in it, from the select to its results
bool GuardChallenge() { return GuardPlayers() && G<uint16_t>(kMode) == kChallenge && G<uint8_t>(Slot(1) + kIn) != 0; }
// for the picture of the two screens (settings_ui.cpp): seconds until player p is back, 0 it isn't down
int ChallengeBack(uint32_t p) { return GuardChallenge() && (R32(kFlags) & kTwoPlayers) ? PlayerBack(p) : 0; }
// Speed Demon as a race
bool ChallengeRace() { return GuardChallenge() && XlChallengeStage() == kRace; }
// Combo Mania with a score each
bool ChallengeScores() { return GuardChallenge() && XlChallengeStage() == kScores; }
// Balancing Act together
bool ChallengeBridge() { return GuardChallenge() && XlChallengeStage() == kBridge; }
bool ChallengeAgain(uint32_t stage) { return Offered(stage); }   // xl_challenge.cpp: CHANGE PLAYER is the whole select, all can join again
// player p + 1's Warrior is player p + 3, who joined
bool ChallengeMate(uint32_t p) { return p < 2 && g_joined[p] >= 0 && GuardChallenge(); }
// whose Warrior it is, 0 or 1, 2 nobody's who joined
uint32_t ChallengeWarrior(uint32_t unit) {
    const uint32_t p = Mate(unit);
    return ChallengeMate(p) ? p : 2;
}
// how many play, and as whom: players 1 to 4, 0xFF nobody
int ChallengeParty(uint8_t officer[4]) {
    int n = 0;
    for (uint32_t p = 0; p < 4; p++) {
        const bool in = p < 2 ? G<uint8_t>(Slot(p) + kIn) != 0 : g_joined[p - 2] >= 0;
        officer[p] = in ? uint8_t(p < 2 ? R32(Slot(p) + kOfficer) : g_officer[p - 2]) : 0xFF;
        n += in;
    }
    return n;
}
void ChallengeMachine() { g_machine = true; }   // guard_players.cpp: a frame with the autopilot on
bool ChallengeByMachine() { return g_machine; }
int ChallengePoints() {
    int all = 0;
    for (int n = 0; n < 4; n++) all += n > 1 && g_joined[n - 2] < 0 ? 0 : XlComboManiaScore(n);
    return all;
}
int ChallengeBest() {
    const int won = ChallengeWon();
    return won > 4 ? 0 : won;
}
// who won: 1 to 4, 5 more than one with the best score, 0 nobody (yet), or it is Ironman, a team's
int ChallengeWon() {
    if (XlChallengeType() == kIron) return 0;
    if (ChallengeRace()) return G<uint8_t>(kOutcome) & kReached ? g_first.load() : 0;
    if (!ChallengeScores() || !(G<uint8_t>(kOutcome) & kTimeUp)) return 0;
    int best = 0, who = 5;
    for (int n = 0; n < 4; n++) {
        if (n > 1 && g_joined[n - 2] < 0) continue;
        const int score = XlComboManiaScore(n);
        if (score > best) best = score, who = n + 1;
        else if (score == best) who = 5;
    }
    return who;
}
// ... once, for the picture
int ChallengeWinner() {
    if (GuardChallenge() && !(G<uint8_t>(kOutcome) & 0x1F)) g_told = false;   // (a retry begins with the outcome before it)
    if (g_told) return 0;
    const int won = ChallengeWon();
    if (won) g_told = true;
    return won;
}
// which of the two Warriors the controller at a port plays, -1 it hasn't joined
int ChallengeSeat(uint32_t port) { return g_joined[0] == int(port) ? 0 : g_joined[1] == int(port) ? 1 : -1; }
// the Team Select on the screen: 1 player 3 picks, 2 player 4, 0 it isn't
int ChallengeTeamSelect() { return !g_team ? 0 : R32(kSelectSlot) ? 2 : 1; }
int ChallengeJoin(int k) { return g_prompt[k & 1]; }
// xl_challenge.cpp: its end screen is up
void ChallengeEnding() { g_ending = Now(); }
// 1 an Endurance battle is on the screen, 2 a challenge's results, 3 Xtreme's end screen, 0 neither. `kind`: 0 Endurance, 1 the race, 2
// Combo Mania, 3 Ironman but in its battles; everyone's K.O.s or points, -1 nobody plays that one; Ironman: its stages' scores
int ChallengeTeam(int kos[4], int& kind) {
    const int64_t now = Now();
    const int what = now - g_fighting < 250 ? 1 : now - g_results < 250 ? 2 : now - g_ending < 250 ? 3 : 0;
    if (!what || !GuardChallenge()) return 0;
    if (what > 1 && XlChallengeType() == kIron) {
        kind = 3;
        for (int n = 0; n < 4; n++) kos[n] = n < 3 ? XlIronStage(n) : -1;
        return what;
    }
    const int type = XlChallengeStage();
    kind = type == kRace ? 1 : type == kScores ? 2 : 0;
    if (type == kScores) {
        for (int n = 0; n < 4; n++) kos[n] = n > 1 && g_joined[n - 2] < 0 ? -1 : XlComboManiaScore(n);
        return what;
    }
    for (uint32_t p = 0; p < 2; p++) {
        kos[p] = std::max(0, int(R32(Slot(p) + kKos)));
        kos[2 + p] = g_joined[p] < 0 ? -1 : int(FourViewsKos(p));
    }
    return what;
}
// the race's closing pose of player p + 1, or its Warrior (player p + 3): 0x80 it won, 0x84 not, 0 it is no race
uint32_t ChallengeMotion(uint32_t p, bool warrior) {
    if (!ChallengeRace() || !(G<uint8_t>(kOutcome) & kReached)) return 0;
    return XlChallengeType() == kIron || g_first == int(p + (warrior ? 3 : 1)) ? 0x80 : 0x84;
}
// the closing pose of a Warrior, its spot `at`: players 3, 1, 2, 4 in a row. Same floor, no wall for 660 on either side
void ChallengePose(uint32_t unit, uint32_t at, float yaw) {
    const uint32_t p = Mate(unit);
    if (p > 1 || !GuardChallenge()) return;
    const float aside = p ? 2 * kBeside : -kBeside;
    G<float>(at) += std::cos(yaw) * aside, G<float>(at + 8) -= std::sin(yaw) * aside;
    LOGI("guard challenge: player %u poses at %.0f, %.0f", p + 3, G<float>(at), G<float>(at + 8));
}
}

// ---- Balancing Act ----
namespace dw3 {
// the character of player n (0 to 3) that stands on the bridge or beside it, 0 it is down, falls or isn't there
uint32_t ChallengeOnDeck(int n) {
    const uint32_t u = Fighter(uint32_t(n));
    return u && G<float>(u + 0x64) < kDeck + 100 ? u : 0;
}
int ChallengeKos() {
    int all = 0;
    for (uint32_t p = 0; p < 2; p++) {
        all += std::max(0, int(R32(Slot(p) + kKos)));
        if (g_joined[p] >= 0) all += int(FourViewsKos(p));
    }
    return all;
}
// xl_combo.cpp: a hit
void ChallengeHit(uint32_t attacker, uint32_t target) {
    if (!attacker || !target || !ChallengeBridge() || G<uint8_t>(target + 0x244) != 1) return;
    for (uint32_t n = 0; n < 4; n++)
        if (Fighter(n) == attacker) g_hitter[target] = int(n);
}
// whose K.O. an enemy's fall is: who hit it last, else the nearest
uint32_t ChallengeFelled(uint32_t target) {
    uint32_t by = 0;
    if (const auto it = g_hitter.find(target); it != g_hitter.end()) {
        by = Fighter(uint32_t(it->second));
        g_hitter.erase(it);
    }
    if (by) return by;
    float best = 1e30f;
    for (uint32_t n = 0; n < 4; n++) {
        const uint32_t u = Fighter(n);
        if (!u) continue;
        const float away = std::hypot(G<float>(u + 0x160) - G<float>(target + 0x160), G<float>(u + 0x168) - G<float>(target + 0x168));
        if (away < best) best = away, by = u;
    }
    return by;
}
// each frame of it: whoever of the four is off the bridge, by the rule for the enemies (BalancingFrame)
void ChallengeBridgeFrame(X86Context& ctx) {
    if (G<uint8_t>(kOutcome) & 0x1F) return;
    g_fighting = Now();
    if (R32(0x411798) < 60) return;   // (their places aren't all known in the first frames)
    for (uint32_t n = 0; n < 4; n++) {
        const uint32_t u = Fighter(n);
        const float y = u ? G<float>(u + 0x64) : 0, ground = u ? G<float>(u + 0x198) : 0, x = u ? G<float>(u + 0x160) : 0;
        if (!u || ground <= kDeck + 1 || y < kDeck + 200) {
            g_cried[n] = false;
            continue;
        }
        const X86Context saved = ctx;
        if (!g_cried[n]) {
            g_cried[n] = true;
            CallGuest(ctx, 0x69590, {u, 7});   // its cry, as when a hit is its last (0x14FC9)
            LOGI("guard challenge: player %u falls off the bridge at %.0f, %.0f", n + 1, x, G<float>(u + 0x168));
        }
        if (y > ground - 10 || x <= 71010 || x >= 73990) {
            CallGuest(ctx, 0x129F0, {u});
            if (n < 2 && (!CallGuest(ctx, 0xE1E10, {n}) || int32_t(R32(R32(u + 0x24))) < 0)) CallGuest(ctx, 0xE16D0, {n});   // a camera move ends, as there
            LOGI("guard challenge: player %u is dead at the bottom, %.0f, %.0f, %.0f", n + 1, x, y, G<float>(u + 0x168));
        }
        ctx = saved;
    }
}
// somebody it has beaten lies below the bridge: nobody can help it there
bool ChallengeBelow(uint32_t unit) { return ChallengeBridge() && G<float>(unit + 0x64) > kDeck + 200; }
// where player n is back: the end of the bridge with fewer enemies, of two alike the one nearer to somebody who stands; a lane of
// its own, or the next that is free. It looks to the middle
bool ChallengeBridgeEnd(int n, float& x, float& y, float& z, float& yaw) {
    if (!ChallengeBridge()) return false;
    const uint32_t groups = R32(kGroups);
    int enemies[2] = {};
    float mate[2] = {1e30f, 1e30f};
    const auto each = [&](auto&& what) {
        for (uint32_t i = 0; i < (kSquad + 2) * 12; i++) {
            const uint32_t u = i % 12 < 9 ? R32(groups + i * 4) : 0;
            if (u && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0 && G<float>(u + 0x64) < kDeck + 100) what(u);
        }
    };
    each([&](uint32_t u) {
        for (int e = 0; e < 2; e++) {
            const float away = std::fabs(G<float>(u + 0x168) - kEnds[e]);
            if (G<uint8_t>(u + 0x244) == 1) enemies[e] += away < 800;
            else mate[e] = std::min(mate[e], away);
        }
    });
    const int e = enemies[0] != enemies[1] ? enemies[1] < enemies[0] : mate[1] < mate[0];
    const auto lane = [&](int k) { return kBridgeX - 180 + 120 * float((n + k) & 3); };
    int k = 0;
    for (; k < 4; k++) {
        bool taken = false;
        each([&](uint32_t u) { taken |= std::hypot(G<float>(u + 0x160) - lane(k), G<float>(u + 0x168) - kEnds[e]) < 90; });
        if (!taken) break;
    }
    x = lane(k & 3), y = kDeck, z = kEnds[e], yaw = z < kMiddle ? 0.0f : 3.1415927f;
    LOGI("guard challenge: player %d is back at the bridge's %s end (enemies there %d, at the other %d)", n + 1, e ? "far" : "near", enemies[e],
         enemies[e ^ 1]);
    return true;
}
}  // namespace dw3

namespace dw3 {
// a character select about to run: whether players 3 and 4 may join there, `second` player 2 is in already, `keep` who joined
// at the last one stays in while the controller is there (guard_join.cpp too, for Free and Musou Mode)
void JoinOpen(bool on, bool second, bool keep) {
    for (int k = 0; k < 2; k++)
        if (!on || !second || !keep || g_joined[k] < 0 || !R32(kPads + uint32_t(g_joined[k]) * kPadSize + kPadPlugged) ||
            uint32_t(g_joined[k]) == R32(kPorts) || uint32_t(g_joined[k]) == R32(kPorts + 4))
            g_joined[k] = -1;
    if (g_joined[0] < 0) std::swap(g_joined[0], g_joined[1]);
    g_officer[0] = g_officer[1] = kNobody;
    g_joining = on, g_second = on && second;
    if (on) W32(kSelectSlot, 0);   // the last select's still, until the first frame of picking
    g_prompt[0] = g_prompt[1] = 0;
}
bool JoinTeamOpen() { return g_team != 0; }
int JoinedPort(int k) { return g_joined[k]; }
uint32_t JoinedOfficer(int k) { return g_officer[k]; }
uint32_t JoinedCostume(int k) { return g_costume[k]; }
// that select just returned eax (0 the game goes back to the title), player 2's pick `second`: the same screen, as in `mode`, for
// those who joined, their ports in the two port words. True: canceled there. Eax 0 if the game goes back to the title from there
bool JoinTeam(X86Context& ctx, uint32_t mode, uint32_t second) {
    const bool ours = g_joining;
    g_joining = false;
    g_prompt[0] = g_prompt[1] = 0;
    if (!ours || !ctx.eax || R32(kCanceled) || second == kNobody || g_joined[0] < 0) return false;
    const bool both = g_joined[1] >= 0;
    const uint32_t ports[2] = {R32(kPorts), R32(kPorts + 4)}, costumes[2] = {R32(kCostumes), R32(kCostumes + 4)};
    const X86Context saved = ctx;
    ctx.esp -= 0x40;
    const uint32_t at = ctx.esp + 0x20;   // the two picks
    W32(at, kNobody), W32(at + 4, kNobody);
    W32(kPorts, uint32_t(g_joined[0]));
    W32(kSelectSlot, 0);
    if (both) W32(kPorts + 4, uint32_t(g_joined[1]));
    CallGuest(ctx, 0x7EAA0, {0, 0});   // nobody joins any more
    LOGI("guard join: Team Select for %d, mode %u", both ? 2 : 1, mode);
    g_team = 1;
    const uint32_t went = CallGuest(ctx, 0x380E0, {mode, both ? 2u : 0u, at, at + 4});
    g_team = 0;
    const bool canceled = R32(kCanceled) != 0;
    for (uint32_t p = 0; p < 2; p++) g_officer[p] = p && !both ? kNobody : R32(at + p * 4), g_costume[p] = R32(kCostumes + p * 4);
    W32(kPorts, ports[0]), W32(kPorts + 4, ports[1]);
    W32(kCostumes, costumes[0]), W32(kCostumes + 4, costumes[1]);
    ctx = saved;
    if (!went) {
        ctx.eax = 0;
        return false;
    }
    if (canceled) LOGI("guard join: Team Select canceled, the players pick again");
    return canceled;
}
}  // namespace dw3

// [[hook]] at 0x85D5C, the loop about to run the character select ([esp] mode, players, &first, &second; the stage at
// +0x20): for two as Free Mode's, Start on another controller joins. Each time anew: nobody is left over from the one before
void Dw3GuardChallengeSelect(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t stage = R32(ctx.esp + 0x20), on = Offered(stage);
    W32(R32(ctx.esp + 12), kNobody);
    CallGuest(ctx, 0x7EAA0, {on, on});   // whether it listens, its prompt built
    if (on) W32(ctx.esp + 4, 2);
    dw3::JoinOpen(on != 0, false, false);
    LOGI("guard challenge: stage %u, %s", stage, on ? "a second player can join" : "for one");
}

// [[hook]] at 0x376D0, a frame of any character select: Start (or A, as for player 2: 0x7EB02) on a controller nobody has
void Dw3GuardChallengeJoin(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_joining) return;
    if (R32(kJoined) || R32(kSelectSlot) == 1) g_second = true;   // (the first is 0 again once player 2 picks)
    bool more = false;
    for (uint32_t port = 0; g_second && port < 4; port++) {
        const uint32_t pad = kPads + port * kPadSize;
        if (port == R32(kPorts) || port == R32(kPorts + 4) || dw3::ChallengeSeat(port) >= 0 || !R32(pad + kPadPlugged)) continue;
        const int k = g_joined[0] < 0 ? 0 : 1;
        if (g_joined[k] >= 0) break;
        const uint32_t saved = ctx.ecx;
        ctx.ecx = pad;
        const uint32_t start = CallGuest(ctx, 0xEA730, {0x110});
        ctx.ecx = saved;
        if (G<uint16_t>(pad + kPadPressed) & start) {
            g_joined[k] = int(port);
            CallGuest(ctx, 0x19410, {0xA, 0x7F});
            LOGI("guard join: controller %u joins as player %d", port + 1, 3 + k);
        } else {
            more = true;
        }
    }
    g_prompt[0] = g_joined[0] >= 0 ? 2 : more;
    g_prompt[1] = g_joined[1] >= 0 ? 2 : g_joined[0] >= 0 && more;
}

// [[hook]] at 0x85D64, that select just returned eax, 0 the game goes back to the title: the same screen for players 3 and 4.
// Canceled there (on_true 0x85D4E): the players pick, and join, again
bool Dw3GuardChallengeTeam(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::JoinTeam(ctx, kChallenge, R32(ctx.esp + 4));
}

// [[hook]] at 0x85D91, the two players' records just filled: the Warriors of those who joined
void Dw3GuardChallengeWarriors(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (g_joined[0] >= 0 && dw3::GuardChallenge()) dw3::GuardPartners(g_officer, g_costume);
}

// [[hook]] at 0x417D5, a player's (ebp) squad found: the one that has its officer, so with one officer twice player 2 got player
// 1's, the same place and group. The game's own search for a free one then (on_true 0x41770), which it does for all others
bool Dw3GuardChallengeSquad(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebp != 1 || !dw3::GuardChallenge() || R32(Slot(0) + kSide) != R32(Slot(1) + kSide) ||
        R32(Slot(0) + kSquadOf) != R32(Slot(1) + kSquadOf))
        return false;
    LOGI("guard challenge: both are officer %u, player 2 gets a squad of its own", ctx.esi);
    return true;
}

// [[hook]] at 0x85D8C, both characters picked, 0x86C30(first, second, second's side) next: player 2 on player 1's
void Dw3GuardChallengeSide(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t second = R32(ctx.esp + 4);
    if (second == kNobody || !Offered(R32(ctx.esp + 0x20))) return;
    W32(ctx.esp + 8, 0);
    if (R32(ctx.esp) == second && R32(kCostumes) == R32(kCostumes + 4)) W32(kCostumes + 4, R32(kCostumes) ? 0 : 1);   // as Versus Mode, 0x38083
    LOGI("guard challenge: two together, officers %u and %u", R32(ctx.esp), second);
}

// [[hook]] at 0x425E8, the stage's units read, before squads are made of them (Dw3GuardFreeUnits too): player 2 beside player 1,
// 500 to its side (Endurance, where they look across: 570, away from the nearest enemies), looking the same way; the race runs
// along z, so there and in Combo Mania it is x. The bridge has room for 200: the four stand in a square, their Warriors 300 behind.
// The game's own place for it is another corner, behind walls
void Dw3GuardChallengePlaces(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!dw3::GuardChallenge() || !Offered(G<uint8_t>(kStage))) return;
    g_first = 0;
    XlComboManiaStart();
    g_hitter.clear();
    for (bool& c : g_cried) c = false;
    const uint8_t stage = G<uint8_t>(kStage);
    const bool xtreme = XlChallengeType() >= 0, next = XlChallengeType() == kIron && stage != kSpeedDemon;
    dw3::GuardRecordsNewRun();
    g_machine = (next && g_machine) || dw3::AutoPlayers();
    const int dx = xtreme && stage == kBalancing ? -2 : xtreme ? 5 : G<uint8_t>(kStage) == kEndurance ? -4 : 0, dz = xtreme ? 0 : dx ? 4 : 5;
    const auto row = [](uint32_t p) { return kRoster + R32(Slot(p) + kSide) * kRosterSide + R32(Slot(p) + kSquadOf) * kRosterSize; };
    const uint32_t first = row(0);
    for (const uint32_t at : {row(1), kRosterSecond}) {
        G<uint16_t>(at) = uint16_t(G<uint16_t>(first) + dx), G<uint16_t>(at + 2) = uint16_t(G<uint16_t>(first + 2) + dz);
        G<uint8_t>(at + 4) = G<uint8_t>(first + 4);
    }
    LOGI("guard challenge: player 1 (squad %u) at %u, %u, player 2 (side %u, squad %u) at %u, %u", R32(Slot(0) + kSquadOf),
         G<uint16_t>(first) * 100, G<uint16_t>(first + 2) * 100, R32(Slot(1) + kSide), R32(Slot(1) + kSquadOf),
         G<uint16_t>(row(1)) * 100, G<uint16_t>(row(1) + 2) * 100);
}

// [[hook]] at 0xDA587, someone (edi) beaten by [esp + 0x18]: by player 3 or 4 in a challenge, its own K.O. and nobody else's
// (on_true 0xDA612, the end)
bool Dw3GuardChallengeMateKo(X86Context& ctx, uint8_t* base) {
    const uint32_t unit = R32(ctx.esp + 0x18), p = Mate(unit);
    if (p > 1 || !dw3::GuardChallenge() || G<uint8_t>(ctx.edi + 0x244) != 1) return false;
    const X86Context saved = ctx;
    ctx.esi = unit;
    Dw3FourViewsKo(ctx, base);
    Dw3GuardBeats(ctx, base);
    ctx = saved;
    if (!G<uint8_t>(ctx.edi + 0x243))   // its squad's leader: whose blow it was, as 0xD6776
        G<uint8_t>(kSquads + (0xFF + G<uint8_t>(ctx.edi + 0x249)) * kSquadSize + 0x45) = uint8_t(p);
    G<uint8_t>(ctx.edi + 0x246) = G<uint8_t>(unit + 0x248), G<uint8_t>(ctx.edi + 0x245) = G<uint8_t>(unit + 0x243);
    return true;
}

// [[hook]] at 0xDA5A2, an enemy (edi) beaten in Challenge Mode, about to be player 1's whoever did it ([esp + 0x18]): player 2's
// own are player 2's (on_true 0xDA5AF, which has just taken player 1's unit into esi)
bool Dw3GuardChallengeKo(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t second = R32(Slot(1) + kUnit);
    if (!dw3::GuardChallenge() || !second || R32(ctx.esp + 0x18) != second) return false;
    ctx.eax = G<uint8_t>(ctx.edi + 0x249);
    ctx.esi = second;
    return true;
}

// [[hook]] at 0x70F8A, the battle won, a player (edi) about to pose where 0x5EDB0 says ([esp + 0x30] the place, [esp + 0x28] the
// way it faces): one spot for a whole part of the map, so both stood in each other. Player 2 beside player 1; its unit and its
// camera both take the place from here. Time Attack's three spots have the same floor and no wall for 300 on either side
void Dw3GuardChallengePose(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi != 1 || !dw3::GuardChallenge()) return;
    const uint32_t at = ctx.esp + 0x30, first = R32(kControls + kUnitAt);
    if (!first || std::hypot(G<float>(first + 0x60) - G<float>(at), G<float>(first + 0x68) - G<float>(at + 8)) >= kBeside) return;
    const float yaw = G<float>(ctx.esp + 0x28);
    G<float>(at) += std::cos(yaw) * kBeside, G<float>(at + 8) -= std::sin(yaw) * kBeside;
    LOGI("guard challenge: player 2 poses beside player 1, at %.0f, %.0f", G<float>(at), G<float>(at + 8));
}

// [[hook]] at 0xC287D, Endurance: two of its officers (pair esi) are both beaten, and player 1's place decides whether they and
// their men are back. Here anyone's of the four who stands, but not in front of somebody else (on_true 0xC28B2, the next pair)
bool Dw3GuardChallengeWaves(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::GuardChallenge()) return false;
    const uint32_t pair = ctx.esi, zone = kZones + pair * 4;
    struct { float x, z; } at[4];
    int n = 0, who = 0;
    for (uint32_t p = 0; p < 4; p++) {
        const uint32_t u = Fighter(p);
        if (!u) continue;
        const float x = G<float>(u + 0x160), z = G<float>(u + 0x168);
        const int cx = int(x / kCell), cz = int(z / kCell);
        if (cx >= G<uint8_t>(zone) && cx <= G<uint8_t>(zone + 2) && cz >= G<uint8_t>(zone + 1) && cz <= G<uint8_t>(zone + 3)) who = int(p) + 1;
        at[n].x = x, at[n].z = z, n++;
    }
    if (!who) return true;
    const uint8_t a = G<uint8_t>(kEnemies + pair * 2 * kSquadSize + 0x3E), b = G<uint8_t>(kEnemies + (pair * 2 + 1) * kSquadSize + 0x3E);
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;   // their part of the map
    for (uint32_t i = 0; i < kEnemySquads; i++) {   // those who come: of the two officers' groups (0xC273C)
        const uint8_t group = G<uint8_t>(kEnemies + i * kSquadSize + 0x3E);
        if (group != a && group != b) continue;
        const float x = G<uint16_t>(kStarts + i * kStartSize) * 100.0f, z = G<uint16_t>(kStarts + i * kStartSize + 2) * 100.0f;
        for (int k = 0; k < n; k++)
            if (std::hypot(at[k].x - x, at[k].z - z) < kSeen) return true;
        x0 = std::min(x0, x), x1 = std::max(x1, x), z0 = std::min(z0, z), z1 = std::max(z1, z);
    }
    for (int k = 0; k < n; k++)
        if (at[k].x > x0 - kRound && at[k].x < x1 + kRound && at[k].z > z0 - kRound && at[k].z < z1 + kRound) return true;
    const X86Context saved = ctx;
    ctx.eax = pair;
    CallGuest(ctx, 0xC26E0, {});
    ctx = saved;
    LOGI("guard challenge: Endurance's officers %u and %u are back (player %d is far from them), wave %u, %u + %u + %u + %u K.O.s", pair * 2 + 1,
         pair * 2 + 2, who, G<uint8_t>(0x585FC8), R32(Slot(0) + kKos), R32(Slot(1) + kKos), dw3::FourViewsKos(0), dw3::FourViewsKos(1));
    return true;
}

// [[hook]] at 0xC76EE, each frame of a battle in Endurance's slot, before its waves: the team's K.O.s are on the screen
void Dw3GuardChallengeFrame(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (dw3::GuardChallenge() && XlChallengeType() < 0 && !(G<uint8_t>(kOutcome) & 0x1F)) g_fighting = Now();
}

// [[hook]] at 0xB3C90, each frame of the results, their step in esi: the pages with a player's K.O.s (0xB3D30)
void Dw3GuardChallengeTotal(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t step = ctx.esi;
    if (((step >= 10 && step <= 13) || step == 0x17) && (XlChallengeType() >= 0 || G<uint8_t>(kStage) == kEndurance) && dw3::GuardChallenge())
        g_results = Now();
}

// [[hook]] at 0xC334C, neither player is in the goal's square (condition esi: its corners at +0xC, +0xE as x * 100 + z, in
// thousands): player 3 or 4, by its character as 0xC2A40 does for a squad (on_true 0xC3358, reached by number ebx)
bool Dw3GuardChallengeGoal(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::ChallengeRace()) return false;
    const int from = G<int16_t>(ctx.esi + 0xC), to = G<int16_t>(ctx.esi + 0xE);
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t u = dw3::ChallengeMate(p) ? Fighter(2 + p) : 0;
        if (!u) continue;
        const int x = int(G<float>(u + 0x160)) / 1000, z = int(G<float>(u + 0x168)) / 1000;
        if (x < from / 100 || x > to / 100 || z < from % 100 || z > to % 100) continue;
        ctx.ebx = 2 + p;
        return true;
    }
    return false;
}

// [[hook]] at 0xC335A, somebody is there (ebx, from 0): the winner, once
void Dw3GuardChallengeFirst(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::ChallengeRace() || g_first || (G<uint8_t>(kOutcome) & 0x1F)) return;
    uint32_t who = ctx.ebx & 3;
    if (const uint32_t u = who < 2 ? R32(Slot(who) + kUnit) : 0; u && G<uint8_t>(u + 0x24A) && dw3::ChallengeMate(who) && Fighter(2 + who))
        who += 2;   // (it lies somewhere: its squad's place is its Warrior's)
    g_first = int(who) + 1;
    LOGI("guard challenge: the race: player %d is first in the goal, after %u frames", g_first.load(), R32(0x411798));
}

// [[hook]] at 0x710A5, the closing pose of a player (edi) about to be picked: who lost the race has the other one (on_true
// 0x710B7)
bool Dw3GuardChallengeLost(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.edi < 2 && dw3::ChallengeMotion(ctx.edi, false) == 0x84;
}
