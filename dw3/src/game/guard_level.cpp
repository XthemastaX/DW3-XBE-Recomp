// Players 3 and 4 no weaker than players 1 and 2, and growth items for everyone (a mod, X, 26 Dec 2026; mod_guard_level).
//
// A Warrior bodyguard is made from its officer's own record in the save (0x263D48 + officer * 0x24: life, Musou, attack,
// defence, weapon), so an officer nobody has built up is far behind: damage goes by (attack / defence) squared, and the
// weapon decides how long the combos are (0x69CBF: its info's flag 0x2000000, a 2nd weapon, or 0x4000000, a 3rd and up).
//
// One a controller is there for gets, for the battle, each stat at least as high as the higher of players 1 and 2 has it
// built up (their own, without items: 0x4117BC ..), and a weapon of at least the better one's rank: its officer's own if the
// save has one, else lent, the 3rd at most (the 4th and 5th have to be earned). What is higher stays. Players 1 and 2 are
// never raised, and the enemies stay as the game makes them for player 1. The record isn't touched by it.
// [[hook]]s in the unit's set-up 0x12B20, so a comeback at a gate has it again: 0x133EF, the record's stats just written,
// before what is derived from them (0x11980); 0x13411, its weapon written, before the models. Whoever joins later gets the
// stats and the combos at once (GuardJoins), the weapon itself with the next set-up.
//
// Life, Musou, attack and defence items (0x794E0, 0x79530, 0x79460, 0x794A0, by code in the table 0x221A28) count for
// everyone while a person plays a bodyguard. The game keeps a player's own in its slot and puts that in the save after the
// battle (0xBAB60); one a bodyguard took was gone after it. What the bodyguards' officers gain waits in g_gain and goes the
// same way at the same time; an interim save, which has no place for it, takes it at once.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool g_guard_level = true;
bool& GuardLevel() { return g_guard_level; }
bool& GuardPlayers();                    // guard_players.cpp
bool GuardSteered(uint32_t unit);
bool GuardPerson(uint32_t player);       // a controller is there for player's bodyguard
uint32_t GuardUnit(uint32_t player);     // the one a controller has, alive, 0 none
uint32_t GuardNpc(uint32_t player);      // guard_npc.cpp: the NPC it is instead of its officer, 0 none
uint32_t GuardWeapon(uint32_t unit);
}
namespace dw3::xlbg {
bool On();   // xl_bodyguards.cpp: XL's bodyguards fight, whatever kind the save has for the Xbox's
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFlags = 0x3E4BC4, kDemo = 0x10, kMode = 0x411928;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78;   // the players: +4 the stats, +0x58 officer, +0x64 there, +0x65 weapon
constexpr uint32_t kRecords = 0x263D48, kRecordSize = 0x24, kOfficers = 41;   // the save's: +0 the stats, +6 weapon
constexpr uint32_t kGroups = 0x3743C8, kSquad = 0x48, kGroupSize = 0x30;
constexpr uint32_t kOfficerRows = 0x238778, kOfficerRowSize = 15;   // +6 .. +9 what the bow and the horse have of attack, defence
constexpr uint32_t kItems = 0x221A28, kItemSize = 0xA0;

enum { kLife, kMusou, kAttack, kDefence, kStats };
const char* const kNames[kStats] = {"life", "Musou", "attack", "defence"};
constexpr int kMost[kStats] = {250, 250, 150, 150};       // built up (0x428D5, 0x4294E, 0x426B5, 0x427C5)
constexpr int kUnitMost[kStats] = {400, 400, 250, 250};
constexpr uint32_t kTaken[kStats] = {0x794E0, 0x79530, 0x79460, 0x794A0};    // an item's effect (amount, unit)

// a record's or a slot's stat
int Stat(uint32_t at, int s) {
    return s < kAttack ? G<int16_t>(at + uint32_t(s) * 2) : G<uint8_t>(at + 4 + uint32_t(s - kAttack));
}
void PutStat(uint32_t at, int s, int v) {
    if (s < kAttack) G<int16_t>(at + uint32_t(s) * 2) = int16_t(v);
    else G<uint8_t>(at + 4 + uint32_t(s - kAttack)) = uint8_t(v);
}
uint32_t Slot(uint32_t p) { return kSlots + p * kSlotSize; }
bool There(uint32_t p) { return G<uint8_t>(Slot(p) + 0x64) != 0; }

struct Level {
    uint32_t unit = 0;
    bool raised = false, joined = false;   // a person has played it in this battle
    int made[kStats] = {};                 // the stats it stands on, without items
};
Level g_level[2];
int g_gain[kOfficers][kStats] = {};   // since the save was read, not in it yet

bool Plays(uint32_t officer) {   // a player's character: its slot has the officer's stats
    return (There(0) && R32(Slot(0) + 0x58) == officer) || (There(1) && R32(Slot(1) + 0x58) == officer);
}
int Own(uint32_t officer, int s) {
    const int saved = Stat(kRecords + officer * kRecordSize, s);
    return std::max(saved, std::min(saved + g_gain[officer][s], kMost[s]));
}
int Players(int s) {
    int best = 0;
    for (uint32_t p = 0; p < 2; p++)
        if (There(p)) best = std::max(best, Stat(Slot(p) + 4, s));
    return best;
}
int Want(uint32_t p, uint32_t officer, int s) { return g_level[p].raised ? std::max(Own(officer, s), Players(s)) : Own(officer, s); }

bool Battle() {
    const uint16_t mode = G<uint16_t>(kMode);
    return dw3::g_guard_level && dw3::GuardPlayers() && mode != 9 && mode != 10 && !(R32(kFlags) & kDemo);
}
// player p's Warrior bodyguard: p, 2 it is none (one of XL's bodyguards has its own levels)
uint32_t Whose(uint32_t unit) {
    const uint32_t p = G<uint8_t>(unit + 0x248) - kSquad;
    return p < 2 && G<uint8_t>(unit + 0x242) == 1 && G<uint8_t>(Slot(p) + 0x74) == 1 && G<uint8_t>(Slot(p) + 0x75) < kOfficers &&
                   G<uint16_t>(kMode) != 9 && !dw3::xlbg::On()
               ? p
               : 2;
}
uint32_t OfficerOf(uint32_t p) { return G<uint8_t>(Slot(p) + 0x75); }   // whose record it has
uint32_t RowOf(uint32_t p) { return dw3::GuardNpc(p) ? dw3::GuardNpc(p) : OfficerOf(p); }   // who it is

// `by` more of a stat on a unit in the battle, with what is derived from it, as 0x42670 does for a player's; `given` of it
// is there already, without that
void Add(uint32_t unit, uint32_t character, int s, int by, int given = 0) {
    if (s == kLife || s == kMusou) {
        int16_t& most = G<int16_t>(unit + (s == kLife ? 0x230 : 0x262));
        most = int16_t(std::clamp(int(most) + by - given, 1, kUnitMost[s]));
        return;
    }
    const auto more = [&](uint32_t at, int n) { G<uint8_t>(at) = uint8_t(std::clamp(int(G<uint8_t>(at)) + n, 1, kUnitMost[s])); };
    const uint32_t k = uint32_t(s - kAttack), row = kOfficerRows + character * kOfficerRowSize + 6 + k;
    more(unit + 0x25A + k, by - given);
    more(unit + 0x25C + k, by * G<uint8_t>(row) / 100);
    more(unit + 0x25E + k, by * G<uint8_t>(row + 2) / 100);
}

// ---- weapons ----
// the owned ones, 16 bytes each, +0xB their id or none: the stock default.xbe's 130, or XL's (weapons_xbe.py) with 41 more,
// as the game's own code has where they are (0x24B77)
constexpr uint32_t kXlWeapons = 0x640000, kStockWeapons = 0x264340;
bool XlWeapons() { return R32(0x24B77) == kXlWeapons + 0xB; }
uint32_t NoWeapon() { return XlWeapons() ? 0xAB : 0x82; }
uint32_t WeaponOf(uint32_t officer, uint32_t rank) {
    if (rank >= 3) return (rank == 3 ? 0x30 : rank == 4 ? 0x59 : 130) + officer;
    return uint32_t(G<uint16_t>(0x21B158 + officer * 0x120)) + (rank == 2);
}
uint32_t Rank(uint32_t weapon) {
    if (weapon >= NoWeapon()) return 0;   // a soldier's
    return weapon >= 130 ? 5 : weapon >= 0x59 ? 4 : weapon >= 0x30 ? 3 : 1 + (weapon & 1);
}
bool Owns(uint32_t weapon) {
    return weapon < NoWeapon() && G<uint8_t>((XlWeapons() ? kXlWeapons : kStockWeapons) + weapon * 16 + 0xB) != NoWeapon();
}
uint32_t PlayersRank() {
    uint32_t best = 0;
    for (uint32_t p = 0; p < 2; p++)
        if (There(p)) best = std::max(best, Rank(G<uint8_t>(Slot(p) + 0x65)));
    return best;
}
// what an officer that carries `weapon` fights with beside players whose better one is of rank `players`
uint32_t WeaponFor(uint32_t officer, uint32_t weapon, uint32_t players) {
    const uint32_t rank = Rank(weapon);
    if (!rank || rank >= players) return weapon;
    const uint32_t lent = std::min(players, 3u);
    for (uint32_t r = players; r > rank && r >= lent; r--)   // its own, as good as theirs or the next best ...
        if (Owns(WeaponOf(officer, r))) return WeaponOf(officer, r);
    if (rank >= lent) return weapon;
    for (uint32_t r = players + 1; r <= 5; r++)   // ... or better
        if (Owns(WeaponOf(officer, r))) return WeaponOf(officer, r);
    return WeaponOf(officer, lent);
}
}  // namespace

namespace dw3 {
// a person moves player p's bodyguard
void GuardJoins(uint32_t p, uint32_t unit) {
    if (!Battle() || p > 1 || Whose(unit) != p) return;
    Level& l = g_level[p];
    if (l.joined && l.raised && l.unit == unit) return;
    const uint32_t officer = OfficerOf(p);
    l.unit = unit, l.joined = true, l.raised = true;
    // one set up for it has all this; one that wasn't, or came with a loaded battle, may lack it
    for (int s = 0; s < kStats; s++) {
        l.made[s] = Want(p, officer, s);
        const int has = s == kLife ? G<int16_t>(unit + 0x230) : s == kMusou ? G<int16_t>(unit + 0x262) : G<uint8_t>(unit + 0x25A + uint32_t(s - kAttack));
        if (has >= l.made[s]) continue;
        Add(unit, RowOf(p), s, l.made[s] - has);
        if (s == kLife) G<int16_t>(unit + 0x22C) = G<int16_t>(unit + 0x22E) = int16_t(G<int16_t>(unit + 0x22C) + l.made[s] - has);
        LOGI("guard level: player %u's bodyguard (officer %u) joins: %s %d -> %d", p + 1, officer, kNames[s], has, l.made[s]);
    }
    const uint32_t weapon = dw3::GuardWeapon(unit), better = Rank(WeaponFor(officer, weapon, PlayersRank()));
    if (better > Rank(weapon)) {   // the combos of it
        W32(unit + 0x280, R32(unit + 0x280) | (better == 2 ? 0x2000000u : 0x4000000u));
        LOGI("guard level: ... with the combos of a weapon of rank %u", better);
    }
}
// a battle is over (its gains stay until they are in the save)
void GuardLevelForget() {
    for (Level& l : g_level) l = {};
}
// what the bodyguards' officers gained, into the save's records
void GuardGainsSaved() {
    for (uint32_t o = 0; o < kOfficers; o++)
        for (int s = 0; s < kStats; s++) {
            if (!g_gain[o][s]) continue;
            const uint32_t at = kRecords + o * kRecordSize;
            const int was = Stat(at, s), now = Own(o, s);
            PutStat(at, s, now);
            g_gain[o][s] = 0;
            LOGI("guard level: officer %u keeps %s %d -> %d", o, kNames[s], was, now);
        }
}
void GuardGainsForget() { std::memset(g_gain, 0, sizeof(g_gain)); }
}  // namespace dw3

// [[hook]] at 0x133EF, a Warrior bodyguard (esi) being set up: its record's life, Musou, attack and defence just written, the
// rest about to be derived
void Dw3GuardLevelStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = Whose(unit);
    if (p > 1) return;
    Level& l = g_level[p];
    const bool joined = l.joined;   // back after a fall
    l = {};
    if (!Battle()) return;
    const uint32_t officer = OfficerOf(p);
    l.unit = unit, l.raised = dw3::GuardPerson(p), l.joined = joined;
    int was[kStats];
    for (int s = 0; s < kStats; s++) {
        was[s] = s == kLife ? G<int16_t>(unit + 0x230) : s == kMusou ? G<int16_t>(unit + 0x262) : G<uint8_t>(unit + 0x25A + uint32_t(s - kAttack));
        l.made[s] = std::max(was[s], Want(p, officer, s));
    }
    for (uint32_t at : {0x22Cu, 0x22Eu, 0x230u}) G<int16_t>(unit + at) = int16_t(l.made[kLife]);
    for (uint32_t at : {0x232u, 0x262u}) G<int16_t>(unit + at) = int16_t(l.made[kMusou]);
    G<uint8_t>(unit + 0x25A) = uint8_t(l.made[kAttack]), G<uint8_t>(unit + 0x25B) = uint8_t(l.made[kDefence]);
    LOGI("guard level: player %u's bodyguard (officer %u)%s: life %d -> %d, Musou %d -> %d, attack %d -> %d, defence %d -> %d", p + 1,
         officer, l.raised ? "" : ", no controller for it", was[kLife], l.made[kLife], was[kMusou], l.made[kMusou], was[kAttack],
         l.made[kAttack], was[kDefence], l.made[kDefence]);
}
// [[hook]] at 0x13411, its weapon (+0x257) written, the models about to be loaded
void Dw3GuardLevelWeapon(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.esi, p = Whose(unit);
    if (p > 1 || !Battle() || g_level[p].unit != unit || !g_level[p].raised) return;
    const uint32_t officer = OfficerOf(p), had = G<uint8_t>(unit + 0x257), now = WeaponFor(officer, had, PlayersRank());
    if (now == had) return;
    G<uint8_t>(unit + 0x257) = uint8_t(now);
    LOGI("guard level: player %u's bodyguard (officer %u): weapon %u (rank %u) -> %u (rank %u, %s)", p + 1, officer, had, Rank(had), now,
         Rank(now), Owns(now) ? "its own" : "lent");
}

// [[hook]] at 0x79850, an item's pickup (0x797F0) just applied (esi = its code, edi = the unit): a growth item is everybody's
void Dw3GuardGrowth(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t code = ctx.esi, unit = ctx.edi;
    if (!Battle() || code > 0x17 || !unit || !(g_level[0].joined || g_level[1].joined)) return;
    const uint32_t item = kItems + code * kItemSize;
    const int s = int(std::find(kTaken, kTaken + kStats, R32(item + 8)) - kTaken), amount = int(R32(item + 4));
    if (s >= kStats || amount <= 0) return;
    // who took it: a player or a bodyguard somebody plays
    const uint32_t squad = G<uint8_t>(unit + 0x248) - kSquad;
    if (squad > 1) return;
    const bool player = !G<uint8_t>(unit + 0x242);
    if (!player && !(dw3::GuardSteered(unit) && Whose(unit) == squad)) return;
    const X86Context saved = ctx;
    // the officers' own first: Own() of one that a player plays is in its slot
    for (uint32_t p = 0; p < 2; p++) {
        if (!g_level[p].joined) continue;
        const uint32_t o = OfficerOf(p);
        if (o < kOfficers && !Plays(o)) g_gain[o][s] += std::max(0, std::min(Own(o, s) + amount, kMost[s]) - Own(o, s));
    }
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t u = R32(R32(kGroups) + (kSquad + p) * kGroupSize);
        if (!There(p) || !u || (player && p == squad)) continue;
        CallGuest(ctx, kTaken[s], {uint32_t(amount), u});
        if (!G<uint8_t>(u + 0x24A)) CallGuest(ctx, 0x7E010, {code, u});   // the words over it
    }
    ctx = saved;
    for (uint32_t p = 0; p < 2; p++) {
        Level& l = g_level[p];
        if (!l.joined) continue;
        const uint32_t o = OfficerOf(p);
        const int want = Want(p, o, s), by = want - l.made[s];
        const bool took = !player && p == squad;
        l.made[s] = want;
        const uint32_t u = took ? unit : dw3::GuardUnit(p);   // a beaten one is made anew when it comes back
        if (u && Whose(u) == p) Add(u, RowOf(p), s, by, took ? amount : 0);
    }
    LOGI("guard level: %s's item %02X, %s +%d, is everybody's: players %d, %d; officers %u %d, %u %d", player ? "a player" : "a bodyguard",
         code, kNames[s], amount, There(0) ? Stat(Slot(0) + 4, s) : 0, There(1) ? Stat(Slot(1) + 4, s) : 0, OfficerOf(0),
         g_level[0].joined ? Own(OfficerOf(0), s) : 0, OfficerOf(1), g_level[1].joined ? Own(OfficerOf(1), s) : 0);
}

// [[hook]] at 0xBAB60, the players' stats about to go into the save's records after a battle
void Dw3GuardGainsKept(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::GuardGainsSaved();
}
// [[hook]] at 0x86C30, the players' slots filled from the save's records: what they had gained and not kept is gone, here too
void Dw3GuardGainsGone(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::GuardGainsForget();
}
