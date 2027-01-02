// Autopilot for players 1 and 2 (X, 27 Dec 2026; for trying things out alone): the title demo's AI plays them in a battle, with a
// controller only one person has, or none.
//
// The demo is a battle like any other with 0x10 in the flags 0x3E4BC4, asked wherever a player is treated as one. Set for real it
// takes the menus, the bars and the camera with it, so the three places that matter are asked again, for each player:
// - 0xB095D, the pad read into the unit (0x6EC80): the AI's buttons and direction stay, of the pad only Start and the map buttons count.
//   The camera's stick is read elsewhere and goes on working;
// - 0xDFB88, the AI's frame: a player only has its squad's place noted (0xDF780); here 0xDF3B0 thinks for it as for any squad's leader;
// - 0x42DCD, the squads' way (0x6F7D0): a player's squad is given one too.
// The demo's battles have the players' first aim in the stage's data. In a normal one there is none that lasts, so Aim picks the
// nearest enemy squad that is there (+0x3C, the number of a squad to march to), and another when it gets no nearer for long.
// A squad only marches to a place in the enemy's map square and waits there for it to come near. Not a player: whoever is within
// kSight without a wall between is gone for (AutoFoe, asked by Dw3GuardFreeLeads in guard_versus.cpp).
// Everyone for themselves (Versus Mode): guard_versus.cpp picks among the four.
//
// The demo's players can't be beaten: 0x69859 and 0x698E5 leave them 1 life. An option of its own here.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
int g_auto_players = 0;       // 1 player 1, 2 player 2, 3 both. Not saved: a battle that can't be steered would be a riddle
bool g_auto_unbeaten = false;
int& AutoPlayers() { return g_auto_players; }
bool& AutoUnbeaten() { return g_auto_unbeaten; }
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFlags = 0x3E4BC4, kDemo = 0x10, kStopped = 0x1C0, kLocked = 0x411927, kTime = 0x411798;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78, kThere = 0x64, kUnit = 0x50;
constexpr uint32_t kGroups = 0x3743C8, kGroupSize = 0x30, kNoGroup = 0x4A, kPlayerGroup = 0x48;
constexpr uint32_t kSquads = 0x3986F8, kSquadSize = 0x48, kSquadsASide = 0xFF, kNoSquad = 0xFF;
constexpr uint32_t kMenuButtons = (0x80 | 0x100 | 0x200) * 0x401;   // Start and the map's, just pressed and held
constexpr int32_t kLook = 30, kGiveUp = 1500, kLeave = 3600;         // frames: between two looks, without getting nearer, left out for
constexpr float kNearer = 300, kStays = 0.6f, kSight = 3500, kAimSight = 5000, kLeader = 0.5f;
constexpr int32_t kWaits = 600;                                      // frames near the squad it marches to, before walls don't count

struct Pilot {
    bool on = false;
    uint8_t home = 0;           // the squad's +0x37 before
    int32_t looked = 0, since = 0;
    uint32_t aim = kNoSquad;
    float best = 0;
    int32_t out[kSquadsASide] = {};   // not before then
} g_pilot[2];
std::atomic<int64_t> g_seen[2];       // when the AI last played it, for the words on the screen

int64_t Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
uint32_t Unit(uint32_t p) { return R32(kSlots + p * kSlotSize + kUnit); }
bool Wanted(uint32_t p) { return p < 2 && (dw3::g_auto_players >> p & 1) && !(R32(kFlags) & kDemo); }
// the AI plays it now
bool Plays(uint32_t p) {
    if (!Wanted(p) || (R32(kFlags) & kStopped) || (G<uint8_t>(kLocked) & 0x1F) || !R32(kGroups) || !G<uint8_t>(kSlots + p * kSlotSize + kThere)) return false;
    const uint32_t u = Unit(p);
    return u && !G<uint8_t>(u + 0x242) && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0;
}
uint32_t PlayerOf(uint32_t unit) { return !unit ? 2 : unit == Unit(0) ? 0 : unit == Unit(1) ? 1 : 2; }

// a squad to be found on the map: men in it, arrived (its row's +0x15: 1, 2, 4 aren't) and not beaten, as 0x401F0 looks
bool There(uint32_t squad) {
    const uint32_t row = R32(squad);
    if (!row || !G<uint8_t>(row + 0x10)) return false;
    if (const uint8_t is = G<uint8_t>(row + 0x15); is == 1 || is == 2 || is == 4) return false;
    const uint8_t group = G<uint8_t>(squad + 0x39);
    if (group >= kNoGroup) return !G<uint8_t>(squad + 0x3D);
    const uint32_t leader = R32(R32(kGroups) + group * kGroupSize);
    return leader && !G<uint8_t>(leader + 0x24A);
}
// whom player p's squad marches to
void Aim(uint32_t p, uint32_t unit, uint32_t squad) {
    Pilot& a = g_pilot[p];
    const int32_t now = G<int32_t>(kTime);
    const uint32_t others = kSquads + (G<uint8_t>(squad + 0x34) ^ 1) * kSquadsASide * kSquadSize;
    const auto away = [&](uint32_t i) {
        const uint32_t q = others + i * kSquadSize;
        return std::hypot(G<float>(q + 4) - G<float>(unit + 0x160), G<float>(q + 8) - G<float>(unit + 0x168));
    };
    const bool gone = a.aim != kNoSquad && !There(others + a.aim * kSquadSize);
    if (gone || now - a.looked >= kLook || now < a.looked) {
        a.looked = now;
        const uint32_t was = a.aim;
        if (gone) a.aim = kNoSquad;
        if (a.aim != kNoSquad) {
            const float d = away(a.aim);
            if (d < a.best - kNearer) a.best = d, a.since = now;
            if (G<uint8_t>(unit + 0x247) >= 5) a.since = now;   // it fights
            if (now - a.since > kGiveUp) {
                LOGI("autopilot: player %u gets no nearer to squad %u (%.0f away), another one", p + 1, a.aim, d);
                a.out[a.aim] = now + kLeave;
                a.aim = kNoSquad;
            }
        }
        uint32_t next = kNoSquad;
        float best = 0;
        for (int all = 0; all < 2 && next == kNoSquad; all++)   // those left out when there is nobody else
            for (uint32_t i = 0; i < kSquadsASide; i++) {
                if (!There(others + i * kSquadSize) || (!all && a.out[i] > now)) continue;
                const float d = away(i) * (i == a.aim ? kStays : 1.0f);
                if (next == kNoSquad || d < best) next = i, best = d;
            }
        a.aim = next;
        if (next != was) {
            a.since = now, a.best = next == kNoSquad ? 0 : away(next);
            if (next == kNoSquad) LOGI("autopilot: player %u has no enemy squad to go to", p + 1);
            else LOGI("autopilot: player %u at %.0f, %.0f goes for squad %u, %.0f away", p + 1, G<float>(unit + 0x160), G<float>(unit + 0x168), next, a.best);
        }
    }
    if (!G<uint8_t>(squad + 0x3B)) G<uint8_t>(squad + 0x3C) = uint8_t(a.aim);   // (+0x3B: it has seen somebody itself)
}
}  // namespace

namespace dw3 {
// the AI plays this unit, a player's
bool AutoPlays(uint32_t unit) { return Plays(PlayerOf(unit)); }
// ... player 1 or 2 (0, 1) just now, for the words on the screen
bool AutoShown(uint32_t p) { return p < 2 && Now() - g_seen[p] < 250; }
// whom player `unit` sees and goes for: the nearest, officers rather than their men, no wall between
uint32_t AutoFoe(X86Context& ctx, uint32_t unit) {
    const uint32_t p = PlayerOf(unit), groups = R32(kGroups);
    if (p > 1) return 0;
    Pilot& a = g_pilot[p];
    const uint8_t side = G<uint8_t>(unit + 0x244);
    const bool one = G<uint8_t>(unit + 0x247) == 6;   // it goes for somebody already
    struct { uint32_t unit; float d; } near[4] = {};
    uint32_t leader = 0;
    for (uint32_t g = 0; g < kNoGroup; g++) {
        const uint32_t row = groups + g * kGroupSize;
        if (G<uint8_t>(row + 0x2E) || G<uint8_t>(row + 0x2F) == kNoSquad || G<uint8_t>(row + 0x2C) == side) continue;
        for (uint32_t n = 0; n < 9; n++) {
            const uint32_t u = R32(row + n * 4);
            if (!u || G<uint8_t>(u + 0x24A) || G<int16_t>(u + 0x22C) <= 0 || !(G<uint8_t>(u + 0x24F) & G<uint8_t>(unit + 0x24F))) continue;
            float d = std::hypot(G<float>(u + 0x160) - G<float>(unit + 0x160), G<float>(u + 0x168) - G<float>(unit + 0x168));
            const bool aim = !n && G<uint8_t>(row + 0x2F) == a.aim;
            if (aim && d < kAimSight) leader = u;
            if (d > (aim ? kAimSight : kSight)) continue;
            if (!n) d *= kLeader;
            if (one && G<uint8_t>(unit + 0x246) == g && G<uint8_t>(unit + 0x245) == n) d *= kStays;
            for (int k = 0; k < 4; k++)
                if (!near[k].unit || d < near[k].d) {
                    for (int j = 3; j > k; j--) near[j] = near[j - 1];
                    near[k] = {u, d};
                    break;
                }
        }
    }
    const X86Context saved = ctx;
    ctx.esp = (ctx.esp - 0x60) & ~0xFu;
    const uint32_t at = ctx.esp + 0x20;
    uint32_t foe = 0;
    for (const auto& s : near) {
        if (!s.unit) break;
        const float both[8] = {G<float>(unit + 0x160), 0, G<float>(unit + 0x168), 1, G<float>(s.unit + 0x160), 0, G<float>(s.unit + 0x168), 1};
        for (uint32_t i = 0; i < 8; i++) G<float>(at + i * 4) = both[i];
        if (CallGuest(ctx, 0x3F2A0, {at, at + 0x10, 0}) & 0x26) continue;   // a wall
        foe = s.unit;
        break;
    }
    ctx = saved;
    if (!foe && leader && G<int32_t>(kTime) - a.since > kWaits) foe = leader;   // round it, the game knows ways within a square
    return foe;
}
bool AutoTwo() { return (R32(kFlags) & 0x400) != 0; }
}

// [[hook]] at 0xB095D, a player's (control struct esi) pad about to be read into its unit; on_true 0xB097D, past it and the bow's aim
bool Dw3AutoPad(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t control = ctx.esi, p = R32(control);
    if (!Plays(p) || R32(control + 0x24) != Unit(p)) return false;
    const uint32_t u = Unit(p), buttons = R32(u + 0x1A4), way = R32(u + 0x1AC), turn = R32(u + 0x1CC);
    const X86Context saved = ctx;
    CallGuest(ctx, 0x6EC80, {control});
    ctx = saved;
    W32(u + 0x1A4, (buttons & ~kMenuButtons) | (R32(u + 0x1A4) & kMenuButtons));
    W32(u + 0x1AC, way), W32(u + 0x1CC, turn);
    g_seen[p] = Now();
    return true;
}
// [[hook]] at 0xDFB88, the AI's frame come to a player (esi; edi its squad, ebp its row of the group table); on_true 0xDFBCB, past
// what a player gets
bool Dw3AutoThinks(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, squad = ctx.edi, p = PlayerOf(unit);
    if (p > 1) return false;
    Pilot& a = g_pilot[p];
    if (!Plays(p)) {
        if (a.on) {   // its squad as a player's again; 0xDF780 does the rest
            G<uint8_t>(squad + 0x3B) = 0, G<uint8_t>(squad + 0x3C) = kNoSquad, G<uint8_t>(squad + 0x37) = a.home;
            G<uint8_t>(squad + 0x46) = 0;
            W32(unit + 0x1A4, 0), W32(unit + 0x1AC, 0);
            LOGI("autopilot: player %u is on its own again", p + 1);
            a.on = false;
        }
        return false;
    }
    if (!a.on || G<int32_t>(kTime) < a.looked) {
        const uint8_t home = a.on ? a.home : G<uint8_t>(squad + 0x37);
        a = {};
        a.on = true, a.home = home, a.looked = G<int32_t>(kTime) - kLook;
        LOGI("autopilot: the AI plays player %u%s", p + 1, dw3::g_auto_unbeaten ? ", who can't be beaten" : "");
    }
    G<uint8_t>(squad + 0x37) = 1;   // else it goes home first
    if (const uint8_t does = G<uint8_t>(squad + 0x36); does == 3 || does == 4) G<uint8_t>(squad + 0x36) = 0;   // it never retreats
    Aim(p, unit, squad);
    const X86Context saved = ctx;
    ctx.ebx = squad;
    CallGuest(ctx, 0xDF3B0, {unit, ctx.ebp});
    ctx = saved;
    return true;
}
// [[hook]] at 0x42DCD, a player's squad (eax) isn't given a way but in the demo; on_true 0x42DD6, it is
bool Dw3AutoMarches(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t group = G<uint8_t>(ctx.eax + 0x39);
    return (group == kPlayerGroup || group == kPlayerGroup + 1) && Plays(group - kPlayerGroup);
}
// [[hook]]s at 0x69859 and 0x698E5, a player (ecx) lost life, all of it perhaps; on_true 0x69862, 0x698EE: 1 is left
bool Dw3AutoUnbeaten(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::g_auto_unbeaten && Wanted(PlayerOf(ctx.ecx));
}
// [[hook]] at 0xDB400, a squad come to a place on its way waits there for a follower (esi) of its leader (edx) still far off; on_true
// 0xDB436, on to the next one: a player doesn't, players 3 and 4 may be anywhere and the others catch up (0xDF220)
bool Dw3AutoWaits(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::AutoPlays(ctx.edx);
}
