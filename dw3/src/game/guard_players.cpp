// (25 Dec 2026) Controllers that play no character steer the players' bodyguards.
//
// Every character runs the same action code 0x6CB00 from three fields of its unit: +0x1A4 the buttons (bits 0-9 newly
// pressed, 10-19 held; 0x80 Start, 0x100 / 0x200 the map ones), +0x1AC / +0x1AE the direction in the world. For a player
// 0x6EC80(control) writes them from the pad (0x3A57CC + port * 0x144, the port [0x3A5CEC + player * 4], turned by the
// view 0x598A40 + player * 0x40); for all others the AI 0xDF9E0 presses them. 0x42D20 is the others' frame: first
// everyone acts (0x42C20), then the AI thinks for the next frame.
//
// [[hook]] at 0x42D39, before 0x42C20: for each free port 0x6EC80 itself fills a bodyguard's fields, over the AI's. One
// player: the free controllers take the player's bodyguards in order; two players: one each, in turns, so with the
// Xbox's own Warrior bodyguards (one a player, 0x41182C + p * 0x78) four people play four officers. A controller left
// alone for kIdle gives its bodyguard back to the AI until it is used again. Without a screen of its own (four_views.cpp)
// the camera stays the player's: past kReach from the player a bodyguard can't walk further away, and one left behind
// past kLost runs back by the AI.
//
// Horses: the game lets only its players (unit +0x242 = 0) get on and off one (0x6AD70); the rest of riding asks no one.
// The mark itself stays as it is: the game would count the bodyguard as one of its two players.
// Items: 0x7A1D0(control), each player's look for one within reach, with our control struct. What works at once is the
// bodyguard's; the boxes kept for after the battle are its player's.
// Beaten, with no other bodyguard left to play: back after kBackAfter at the nearest open gate of the own side (the table
// 0x374818 the reinforcements come from), else next to the player. 0x12B20 makes the unit as at the battle's start.
// Players 1 and 2 the same, in a two player battle with a third or fourth controller for a bodyguard (used or not): a beaten one is out
// (unit +0x24A) and comes back as the bodyguards do. The game loses the battle when a player's squad counts as beaten
// (0x8CB07: 0x401F0, 0x401B0, 0x40250 all look at its leader's +0x24A): those are told it stands for as long as someone
// else does (Held). Before that 0x11FF0 breaks up a player's squad whose leader has no life left (+0x39 0x4A, +0x3D 1: beaten
// whatever the leader says), in the frame of the fall: not a held one's. With nobody left standing they get the truth, and
// the battle is lost as ever.
// Enemies: a squad goes for a squad of the other side by where that one stands, and that is its leader. A bodyguard played
// far from its player was nobody's aim, and one hit by it lost interest at once. The places the search reads are a copy
// of all squads' ([0x21F778], 0x10 each) that nothing else does: before each search (0x73A80, 0x72530, 0x73D30) a player's
// squad stands there where the nearest character of it with a controller does (Places). Whom of the squad an enemy then
// attacks was always the nearest of its members.
// A player who lies there while the others go on: its squad doesn't count as beaten (Held), so whoever was after it stayed
// after it, and soldiers whose target is down stand still (0xDE5EC): the others were left alone (X, 27 Dec). With nobody of the
// squad on their feet the copy says beaten (+5), and they look for another.
// Far away: the game puts a follower more than one map square (5000 each, +0x228 / +0x229) from its leader next to the
// leader's square, every frame (0xDF220). Not one with a controller: it went no further than that and jumped back (Dw3GuardStays).
// Left to the AI for kFetch it is put back again (X, 26 Dec: they got lost, up to 34000 away), with the horse it rides, which
// the game's own bodyguards never do (Dw3GuardFetched).
// Their horses stay where they were left, as the players' do: a horse without a rider and without a model (nobody sees it) goes
// (0x784A1), but not within a map square of a player nor a player's last one (0x5428E8 + p * 0x60) (Dw3GuardHorseStays).
// A beaten one lies there until it comes back (Dw3GuardBodyStays), as the players do.
// Its bow is aimed as a player's, by its controller (0xB07B0).
// Revive (mod_revive, two player battles): a person standing within kNear of a beaten one for kReviveTime gets it up where it
// lies, with half its life; a hit on the helper starts that over. Being beaten is only +0x24A (0x121A0) and no life, so
// the same unit goes on, with the game's own getting up (motions 0x7A from 0x2F, 0x7C from 0x30, as 0x6B730). Nothing hits it
// (0x150B0) until kSafe after it stands. Then it can't be revived again for kCool; the way back at a gate runs on
// meanwhile and ends that. The shout is the messages' own of "I defeated an Officer!" (sound 10, 0xC4890).
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "core/log.h"
#include "game/guard_gate.h"
#include "game/guard_pad.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t GuardNpc(uint32_t p);        // guard_npc.cpp: the NPC player p's Warrior bodyguard is, 0 none
bool GuardTeams();                    // guard_versus.cpp: Versus Mode two against two: nobody comes back
bool GuardFree();                     // ... or everyone for themselves: a player's bodyguard is its enemy
uint32_t GuardFreeFoe(uint32_t squad); // ... whom a squad is after there, of all four
int GuardStanding();                  // ... how many of the four stand
bool GuardPartner(uint32_t unit);
bool GuardChallenge();                // guard_challenge.cpp: a challenge for two to four
bool ChallengeRace();                 // ... Speed Demon, a race
bool ChallengeBridge();               // ... Balancing Act
bool ChallengeBelow(uint32_t unit);   // ... it lies in the moat there
bool ChallengeBridgeEnd(int n, float& x, float& y, float& z, float& yaw);   // ... where player n (0 to 3) is back
void ChallengeMachine();              // ... the autopilot is on: its run doesn't count
int ChallengeSeat(uint32_t port);     // ... whose Warrior a controller plays there, -1 it hasn't joined
int JoinSeat(uint32_t port);          // guard_join.cpp: ... in Free or Musou Mode, -1 nobody's in particular
int& AutoPlayers();                   // guard_auto.cpp, for tests
uint32_t GuardRow(uint32_t unit);     // ... a Warrior bodyguard's row in the characters' table, an NPC's too, ~0 it is none
bool g_guard_players = false;
bool g_keyboard_alone = false;
bool g_revive = true;
bool& GuardPlayers() { return g_guard_players; }
bool& KeyboardAlone() { return g_keyboard_alone; }
bool& ReviveMates() { return g_revive; }
bool GuardScreen(uint32_t player);    // four_views.cpp: its bodyguard has a screen now
void GuardViewSwap(uint32_t player);
void GuardMapNote();                  // guard_map.cpp: where they are, for the battle's history
void GuardNames(uint32_t player);     // ... the names and life bars over the characters there: on, off
void PlayerCamera(X86Context& ctx, uint32_t player, uint32_t unit);   // four_views.cpp: placed behind it at once
void ReviveShout(X86Context& ctx);   // battle_sound.cpp
uint32_t GuardFallen(uint32_t player);
void GuardJoins(uint32_t player, uint32_t unit);   // guard_level.cpp
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFlags = 0x3E4BC4, kTwoPlayers = 0x400, kDemo = 0x10, kStopped = 0x1C0;
constexpr uint32_t kControls = 0x5428B8, kControlSize = 0x60, kUnitAt = 0x24;   // each player's: +0x24 the character
constexpr uint32_t kPorts = 0x3A5CEC, kPads = 0x3A57CC, kPadSize = 0x144, kPadPlugged = 0xC8;
constexpr uint32_t kReadPad = 0x6EC80;
constexpr uint32_t kGroups = 0x3743C8, kSquad = 0x48, kGroupSize = 0x30;   // group 0x48 + player: 9 units, the first the player
constexpr uint32_t kLocked = 0x411927;   // & 0x1F: 0x6EC80 reads no pad
constexpr uint32_t kActions = 0x7F | (0x7F << 10);   // without Start and the two map buttons, which are the players'
constexpr uint32_t kNamesPressed = 0x200;   // the Name / Health button, just pressed
constexpr int kIdle = 300;   // frames (5 seconds)
constexpr int kFetch = 300;  // ... more until a far one is put next to its player
// the AI itself turns back past 1300
constexpr float kReach = 1800, kLost = 2600, kBack = 900;

constexpr uint32_t kTime = 0x411798;                  // the battle's, in frames
constexpr uint32_t kBackAfter = 30 * 60;
constexpr uint32_t kSquads = 0x3986F8, kSquadSize = 0x48;   // side * 0xFF + number
constexpr uint32_t kPlayerSquad = 0x41180C, kPlayerSide = 0x411814, kPlayerStride = 0x78;
constexpr uint32_t kGates = 0x374818, kGateSize = 12, kGateCount = 16;   // cell x, z, side; +4 open from, +8 until

constexpr uint32_t kPlaces = 0x21F778, kPlaceSize = 0x10;   // +2, +3 cell, +4 ground (1, 2 on a bridge), +8, +0xC x, z
constexpr uint32_t kPlayerIn = 0x41181C;                    // whether there is such a player

struct Seat {   // (a new one: see Stuck)
    uint32_t unit = 0;
    int idle = kIdle;
    bool lost = false;
    bool fresh = true;    // its controller wasn't read yet
    uint32_t stuck = 0;   // the actions held from before it was, until they are let go
    int owner = -1;
    uint32_t slot = 0;
    float x = 0, z = 0;   // where it was last
    bool aiming = false;   // in the bow's stance: where to, and whom at by itself
    float pitch = 0, yaw = 0;
    uint32_t target = 0;
};
Seat g_seat[4];
struct Fallen {   // a player's bodyguard to come back
    uint32_t wait = 0, slot = 0;   // frames left, 0 none
    float x = 0, z = 0;
    uint32_t unit = 0;   // lies there until then
};
Fallen g_fallen[2];
struct Out {   // a player to come back
    uint32_t wait = 0;
    float x = 0, z = 0;
    uint8_t mode = 0, killer = 0xFF;   // its squad's +0x36, +0x38 while it stood
};
Out g_out[2];
constexpr int kReviveTime = 2 * 60, kCool = 60 * 60, kSafe = 90;
constexpr float kHorseStays = 5000;   // 0x1D31A0, squared
constexpr float kNear = 220, kStillNear = 280;   // to begin, to go on
struct Down {   // a person's (0, 1 the players, 2, 3 their bodyguards) revives
    int cool = 0;       // frames until the next may begin
    int progress = 0, by = -1;
    uint32_t saved = 0; // the unit revived last: nothing hits it for `safe` frames more
    int safe = 0;
};
Down g_down[4];
int16_t g_life[6] = {};   // the frame before: the players', the seats'
std::atomic<uint32_t> g_revive_shown[4];   // for the picture (ReviveState): state, seconds << 8, progress << 16, by whom << 24
bool g_seated[4] = {};   // by port: had a bodyguard in this battle
uint32_t g_horse[4] = {};   // by port: the last horse it rode, while there is such a horse
uint32_t g_control = 0;   // a control struct of our own for 0x6EC80

float F(uint32_t va) { return G<float>(va); }
bool Alive(uint32_t u) {
    return u && G<uint8_t>(u + 0x242) == 1 && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0;
}
uint32_t Guard(uint32_t player, uint32_t slot) {
    return R32(R32(kGroups) + (kSquad + player) * kGroupSize + slot * 4);
}

// whose bodyguard it is, -1 no longer one
int Owner(uint32_t unit, bool two) {
    for (uint32_t p = 0; p < (two ? 2u : 1u); p++)
        for (uint32_t s = 1; s < 9; s++)
            if (Guard(p, s) == unit) return int(p);
    return -1;
}

uint32_t Pick(uint32_t player) {
    for (uint32_t s = 1; s < 9; s++) {
        const uint32_t u = Guard(player, s);
        if (Alive(u) && std::none_of(std::begin(g_seat), std::end(g_seat), [&](const Seat& t) { return t.unit == u; }))
            return u;
    }
    return 0;
}

// the unit g_control's owner is
uint32_t Leader(uint32_t player) { return R32(kControls + player * kControlSize + kUnitAt); }

// its squad's entry
uint32_t Squad(uint32_t p) {
    return kSquads + (R32(kPlayerSide + p * kPlayerStride) * 0xFF + R32(kPlayerSquad + p * kPlayerStride)) * kSquadSize;
}

bool AnyGuard(uint32_t p) {
    for (uint32_t s = 1; s < 9; s++)
        if (Alive(Guard(p, s))) return true;
    return false;
}

// a beaten player's unit while the battle goes on without it
bool Held(uint32_t unit) {
    if (!dw3::g_guard_players || !unit || !(R32(kFlags) & kTwoPlayers)) return false;
    if ((unit != Leader(0) && unit != Leader(1)) || G<uint8_t>(unit + 0x242) || !G<uint8_t>(unit + 0x24A)) return false;
    if (R32(kFlags) & kStopped) return g_out[unit == Leader(1)].wait != 0;   // the battle just decided: it stays as it is
    if (dw3::GuardFree()) return dw3::GuardStanding() > 1;       // until one is left
    if (dw3::GuardTeams()) return AnyGuard(unit == Leader(1));   // its own partner stands, a person's or the AI's
    if (!dw3::GuardChallenge() && std::none_of(std::begin(g_seated), std::end(g_seated), [](bool u) { return u; })) return false;
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t u = Leader(p); u && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0) return true;
    for (uint32_t port = 0; port < 4; port++)
        if (const Seat& s = g_seat[port]; g_seated[port] && s.unit && s.owner >= 0 && (Alive(s.unit) || AnyGuard(uint32_t(s.owner))))
            return true;
    return false;
}

// the nearest to a place of player p's character and its bodyguards with a controller; 0 the player's own. With the player down
// and none of those, any bodyguard
uint32_t Nearest(uint32_t p, float x, float z) {
    auto away = [&](uint32_t u) { return std::hypot(F(u + 0x160) - x, F(u + 0x168) - z); };
    const uint32_t leader = Leader(p);
    float best = leader && !G<uint8_t>(leader + 0x24A) ? away(leader) : 1e30f;
    uint32_t unit = 0;
    for (const Seat& s : g_seat)
        if (s.unit && s.owner == int(p) && s.idle < kIdle && !s.lost && Alive(s.unit))
            if (const float d = away(s.unit); d < best) best = d, unit = s.unit;
    for (uint32_t s = 1; !unit && s < 9 && leader && G<uint8_t>(leader + 0x24A); s++)
        if (const uint32_t u = Guard(p, s); Alive(u)) unit = u;
    return unit;
}
// player p lies there and so does everyone of its squad
bool AllDown(uint32_t p) {
    const uint32_t leader = Leader(p);
    return leader && G<uint8_t>(leader + 0x24A) && !AnyGuard(p);
}

// the players' squads in the places `squad` is about to search
void Places(uint32_t squad) {
    if (!dw3::g_guard_players || !R32(kPlaces)) return;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t side = R32(kPlayerSide + p * kPlayerStride);
        if (!G<uint8_t>(kPlayerIn + p * kPlayerStride) || side == G<uint8_t>(squad + 0x34)) continue;
        const uint32_t own = Squad(p), at = R32(kPlaces) + (own - kSquads) / kSquadSize * kPlaceSize;
        const uint32_t foe = dw3::GuardFreeFoe(squad), unit = foe ? foe : Nearest(p, F(squad + 4), F(squad + 8));
        G<uint8_t>(at + 2) = G<uint8_t>(unit ? unit + 0x228 : own + 0x22);
        G<uint8_t>(at + 3) = G<uint8_t>(unit ? unit + 0x229 : own + 0x23);
        G<uint8_t>(at + 4) = G<uint8_t>(unit ? unit + 0x24F : own + 0x3A);
        W32(at + 8, R32(unit ? unit + 0x160 : own + 4));
        W32(at + 12, R32(unit ? unit + 0x168 : own + 8));
        G<uint8_t>(at + 5) = !foe && AllDown(p) ? 1 : G<uint8_t>(own + 0x3D);
    }
}

// every 10 seconds, for the log: how many enemies are after each player and each bodyguard played
void NoteAims() {
    static uint32_t frames = 0;
    if (++frames % 600) return;
    int after[2][9] = {};
    for (uint32_t g = 0; g < kSquad; g++)
        for (uint32_t i = 0; i < 9; i++) {
            const uint32_t u = R32(R32(kGroups) + g * kGroupSize + i * 4);
            if (!u || G<uint8_t>(u + 0x24A)) continue;
            const uint32_t whose = G<uint8_t>(u + 0x246) - kSquad, slot = G<uint8_t>(u + 0x245), mode = G<uint8_t>(u + 0x247);
            if (whose < 2 && slot < 9 && (mode == 5 || mode == 6)) after[whose][slot]++;
        }
    for (uint32_t port = 0; port < 4; port++) {
        const Seat& s = g_seat[port];
        if (!s.unit || s.owner < 0 || s.idle >= kIdle || !Leader(uint32_t(s.owner))) continue;
        const uint32_t leader = Leader(uint32_t(s.owner));
        LOGI("bodyguard players: enemies after controller %u's bodyguard: %d, after player %d: %d (%.0f apart)", port + 1,
             after[s.owner][s.slot % 9], s.owner + 1, after[s.owner][0],
             std::hypot(F(s.unit + 0x160) - F(leader + 0x160), F(s.unit + 0x168) - F(leader + 0x168)));
    }
}

void Forget() {
    for (Seat& s : g_seat) s = {};
    for (Fallen& f : g_fallen) f = {};
    for (Out& o : g_out) o = {};
    for (bool& u : g_seated) u = false;
    for (Down& d : g_down) d = {};
    for (int16_t& l : g_life) l = 0;
    for (uint32_t& h : g_horse) h = 0;
    for (auto& s : g_revive_shown) s = 0;
}

// the first open ground inside the battle from where reinforcements come from at the nearest open gate of the side (0x127B0
// has that found): the gate's square itself is outside, the AI stood there for good (run 69; X)
bool Gate(X86Context& ctx, uint8_t side, float x, float z, float& at_x, float& at_z) {
    constexpr float kCell = 5000;
    const int32_t now = G<int32_t>(kTime);
    const uint32_t squad = g_control + 0x100, cell = g_control + 0x180;
    float best = 1e30f;
    for (uint32_t i = 0; i < kGateCount; i++) {
        const uint32_t gate = kGates + i * kGateSize;
        if (G<uint8_t>(gate + 2) != side || G<int32_t>(gate + 4) > now || G<int32_t>(gate + 8) <= now) continue;
        const uint32_t cx = G<uint8_t>(gate), cz = G<uint8_t>(gate + 1);
        const float away = std::hypot((float(cx) + 0.5f) * kCell - x, (float(cz) + 0.5f) * kCell - z);
        if (away >= best) continue;
        G<float>(squad + 0x14) = -1;   // stays when there is no room
        W32(cell, cx), W32(cell + 4, cz);
        CallGuest(ctx, 0x72950, {squad, cell});
        if (G<float>(squad + 0x14) < 0) continue;
        best = away, at_x = G<float>(squad + 0x14), at_z = G<float>(squad + 0x18);
    }
    if (best >= 1e30f) return false;
    if (!dw3::InsideGate([&](uint32_t what, std::initializer_list<uint32_t> with) { return CallGuest(ctx, what, with); }, cell, at_x, at_z))
        LOGI("bodyguard players: no way in from the gate at %.0f, %.0f", at_x, at_z);
    return true;
}

// player p's squad member `slot` made in `unit` as at the battle's start, at the nearest gate to where it fell; with none
// open next to `beside`; in a race right where `beside` is, its own body; in Balancing Act at an end of the bridge
void Make(X86Context& ctx, uint32_t p, uint32_t unit, uint32_t slot, float fell_x, float fell_z, uint32_t beside) {
    const uint32_t squad = Squad(p);
    float x = F(beside + 0x160), z = F(beside + 0x168);
    const float to_x = beside == unit ? fell_x : x, to_z = beside == unit ? fell_z : z;
    float deck = 0, looks = 0;
    const bool race = dw3::ChallengeRace(), bridge = dw3::ChallengeBridgeEnd(int(slot ? 2 + p : p), x, deck, z, looks);
    const bool gate = bridge || (!race && Gate(ctx, G<uint8_t>(squad + 0x34), fell_x, fell_z, x, z));
    const float yaw = bridge ? looks : std::atan2(to_x - x, to_z - z);   // towards the others
    struct { uint32_t at; uint8_t place[0x10]; } spot[] = {{0x60, {}}, {0x160, {}}, {0x170, {}}, {0x180, {}}, {0x190, {}}};
    for (auto& s : spot) std::memcpy(s.place, ::kernel::HostPtr(beside + s.at), 0x10);
    const float beside_yaw = F(beside + 0x54);
    if (!gate && !race && beside != unit && dw3::GuardChallenge()) {   // a few steps from the other, not on it
        for (int way = 0; way < 8; way++) {
            const float turn = beside_yaw + float(way + 2) * 0.785398f, dx = std::sin(turn) * 300, dz = std::cos(turn) * 300;
            const float line[8] = {x, F(beside + 0x164), z, 1, x + dx, F(beside + 0x164), z + dz, 1};
            const uint32_t at = g_control + 0x180;
            for (uint32_t i = 0; i < 8; i++) G<float>(at + i * 4) = line[i];
            if (CallGuest(ctx, 0x3F2A0, {at, at + 0x10, 0}) & 0x26) continue;   // a wall
            for (auto& s : spot) {
                float place[3];
                std::memcpy(place, s.place, sizeof(place));
                if (std::hypot(place[0] - x, place[2] - z) > 200) continue;   // no place
                place[0] += dx, place[2] += dz;
                std::memcpy(s.place, place, sizeof(place));
            }
            x += dx, z += dz;
            break;
        }
    }

    // its squad's place for as long as it is made
    uint8_t was[kSquadSize];
    std::memcpy(was, ::kernel::HostPtr(squad), sizeof(was));
    G<float>(squad + 4) = x, G<float>(squad + 8) = z, G<float>(squad + 0x1C) = gate ? yaw : beside_yaw;
    G<uint8_t>(squad + 0x22) = uint8_t(x / 5000), G<uint8_t>(squad + 0x23) = uint8_t(z / 5000);
    if (gate) G<uint8_t>(squad + 0x3A) = 1;   // the ground
    const uint32_t matrix = g_control + 0x200;   // no place in the formation: nothing but the 1 at its end
    for (uint32_t i = 0; i < 16; i++) G<float>(matrix + i * 4) = i == 15 ? 1.0f : 0.0f;
    const uint32_t type = CallGuest(ctx, 0x41850, {squad}) & 0xFF, eax = ctx.eax;
    ctx.eax = unit;
    CallGuest(ctx, 0x12B20, {squad, matrix, 0x7FFF, slot, 1, type});
    ctx.eax = eax;
    std::memcpy(::kernel::HostPtr(squad), was, sizeof(was));
    G<float>(unit + 0x54) = G<float>(unit + 0x0C) = gate ? yaw : beside_yaw;
    if (!gate)   // where the other stands, on a bridge or under it
        for (const auto& s : spot) std::memcpy(::kernel::HostPtr(unit + s.at), s.place, 0x10);
    if (bridge) {   // its height too, which the game finds with its models: until then it would be in the moat still
        for (const uint32_t at : {0x60u, 0x160u, 0x170u})
            G<float>(unit + at) = x, G<float>(unit + at + 4) = deck, G<float>(unit + at + 8) = z, G<float>(unit + at + 12) = 1;
        for (const uint32_t at : {0x190u, 0x194u, 0x198u}) G<float>(unit + at) = deck;
    }
    G<int16_t>(unit + 0x22C) = G<int16_t>(unit + 0x22E) = G<int16_t>(unit + 0x230);
    LOGI("bodyguard players: player %u's %s is back, %08X (officer %u, life %d) %s at %.0f, %.0f; fell at %.0f, %.0f", p + 1,
         slot ? "bodyguard" : "own character", unit, G<uint8_t>(unit + 0x252), G<int16_t>(unit + 0x230),
         bridge ? "on the bridge" : gate ? "at a gate" : "without a gate", x, z, fell_x, fell_z);
}

// a challenge: someone of the four who stands, 0 nobody
uint32_t Standing() {
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t u = Leader(p); u && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0) return u;
    for (uint32_t p = 0; p < 2; p++)
        for (uint32_t s = 1; s < 9; s++)
            if (const uint32_t u = Guard(p, s); Alive(u)) return u;
    return 0;
}

// a race, the bridge: it is back in the middle of enemies, so nothing hits it for a moment, as after a revive (Revives counts)
void Spared(uint32_t i, uint32_t unit) {
    if ((dw3::ChallengeRace() || dw3::ChallengeBridge()) && dw3::g_revive) g_down[i].saved = unit, g_down[i].safe = kSafe;
}

// player p's bodyguard put in the battle again; false: no room yet
bool Return(X86Context& ctx, uint32_t p) {
    const Fallen& f = g_fallen[p];
    const uint32_t leader = Leader(p), place = R32(kGroups) + (kSquad + p) * kGroupSize + f.slot * 4;
    if (!leader || G<uint8_t>(Squad(p) + 0x39) != kSquad + p) return false;
    uint32_t body = 0;   // a race: as it lies there, its unit may be the new one's
    if (dw3::ChallengeRace() && f.unit) {
        body = g_control + 0x900 + p * 0x300;
        if (R32(place) == f.unit) std::memcpy(::kernel::HostPtr(body), ::kernel::HostPtr(f.unit), 0x290);   // (else from the try before)
        if (std::hypot(F(body + 0x160) - f.x, F(body + 0x168) - f.z) > 2000) body = 0;
    }
    if (const uint32_t old = R32(place)) {   // the beaten one goes, as 0x12325 takes one away
        if (old != f.unit || !G<uint8_t>(old + 0x24A)) return false;
        if (const uint32_t horse = R32(old + 0x38)) W32(horse + 0x210, 0), W32(old + 0x38, 0);
        if (G<uint8_t>(old + 0x1B2)) CallGuest(ctx, 0x457C0, {old});   // its models
        G<uint8_t>(old + 0x24B) = 0, G<uint8_t>(old + 0x248) = 0x4A, G<uint8_t>(old + 0x243) = 9;
        W32(place, 0);
    }
    const uint32_t unit = CallGuest(ctx, 0x11180, {});
    if (!unit) return false;
    const uint32_t mate = dw3::GuardChallenge() && G<uint8_t>(leader + 0x24A) ? Standing() : 0;   // no gate there: at one who stands
    Make(ctx, p, unit, f.slot, f.x, f.z, body ? body : mate ? mate : leader);
    W32(place, unit);
    g_down[2 + p] = {};
    Spared(2 + p, unit);
    return true;
}

// player p's own character, in the unit it has
void Rise(X86Context& ctx, uint32_t p) {
    const Out& o = g_out[p];
    const uint32_t unit = Leader(p), other = Leader(p ^ 1), squad = Squad(p);
    if (G<uint8_t>(unit + 0x1B2)) CallGuest(ctx, 0x457C0, {unit});   // its models, as when a beaten one goes
    if (const uint32_t horse = R32(unit + 0x38)) W32(horse + 0x210, 0), W32(unit + 0x38, 0);
    G<uint8_t>(squad + 0x36) = o.mode, G<uint8_t>(squad + 0x38) = o.killer;
    const uint32_t mate = dw3::ChallengeRace() ? 0 : other && !G<uint8_t>(other + 0x24A) ? other : dw3::GuardChallenge() ? Standing() : 0;
    Make(ctx, p, unit, 0, o.x, o.z, mate ? mate : unit);
    dw3::PlayerCamera(ctx, p, unit);
    g_down[p] = {};
    Spared(p, unit);
}

// players 1 and 2: who is out, and back in time
void Players(X86Context& ctx) {
    for (uint32_t p = 0; p < 2; p++) {
        Out& o = g_out[p];
        const uint32_t unit = Leader(p);
        if (!unit) continue;
        if (!Held(unit)) {
            if (o.wait) LOGI("bodyguard players: nobody stands, player %u stays down", p + 1);
            o.wait = 0;
            if (!G<uint8_t>(unit + 0x24A)) o.mode = G<uint8_t>(Squad(p) + 0x36), o.killer = G<uint8_t>(Squad(p) + 0x38);
            continue;
        }
        if (!o.wait) {
            o.wait = kBackAfter, o.x = F(unit + 0x160), o.z = F(unit + 0x168);
            LOGI("bodyguard players: player %u fell at %.0f, %.0f, %s", p + 1, o.x, o.z,
                 dw3::GuardFree() ? "the others fight on" : dw3::GuardTeams() ? "its partner fights on" : "back in 30 seconds");
        } else if (!dw3::GuardTeams() && --o.wait == 0) {
            Rise(ctx, p);
        }
    }
}

// ---- getting a beaten one up ----
bool Near(uint32_t a, uint32_t b, float within) {
    return G<uint8_t>(a + 0x24F) == G<uint8_t>(b + 0x24F) && std::fabs(F(a + 0x164) - F(b + 0x164)) < 250 &&
           std::hypot(F(a + 0x160) - F(b + 0x160), F(a + 0x168) - F(b + 0x168)) < within;
}
// the unit of a person that lies there, 0 none
uint32_t DownUnit(uint32_t i) { return i < 2 ? (g_out[i].wait ? Leader(i) : 0) : dw3::GuardFallen(i - 2); }
bool GettingUp(uint32_t unit) {
    const uint32_t motion = G<uint16_t>(unit + 0x3C);
    return motion >= 0x7A && motion <= 0x7D;
}
void GetUp(X86Context& ctx, uint32_t i, uint32_t unit) {
    const uint32_t motion = G<uint16_t>(unit + 0x3C);
    if (i < 2) {
        const uint32_t squad = Squad(i);
        G<uint8_t>(squad + 0x36) = g_out[i].mode, G<uint8_t>(squad + 0x38) = g_out[i].killer;
        g_out[i].wait = 0;
    } else {
        g_fallen[i - 2] = {};
    }
    if (const uint32_t horse = R32(unit + 0x38)) W32(horse + 0x210, 0), W32(unit + 0x38, 0);
    const int16_t life = int16_t(std::max(1, G<int16_t>(unit + 0x230) / 2));
    G<uint8_t>(unit + 0x24A) = 0;
    G<int16_t>(unit + 0x22C) = G<int16_t>(unit + 0x22E) = life;
    W32(unit + 0x1A8, R32(unit + 0x1A8) & 0xC);   // no burning, no hit still to come; the attack and defence items' stay
    G<int16_t>(unit + 0x1BA) = 0;
    W32(unit + 0x21C, 0), W32(unit + 0x1A4, 0), W32(unit + 0x1AC, 0);
    const X86Context saved = ctx;
    CallGuest(ctx, 0x69920, {0, motion == 0x30 ? 0x7Cu : 0x7Au, unit});
    dw3::ReviveShout(ctx);
    ctx = saved;
    LOGI("bodyguard players: %uP revived by %dP at %.0f, %.0f, %08X, life %d", i + 1, g_down[i].by + 1, F(unit + 0x160),
         F(unit + 0x168), unit, life);
    g_down[i] = {kCool, 0, -1, unit, kSafe};
}
void Revives(X86Context& ctx) {
    struct Helper {
        uint32_t unit;
        int who;
        bool hit;
    } helpers[6];
    uint32_t n = 0;
    const auto add = [&](uint32_t unit, int who, int16_t& last) {
        const int16_t life = unit ? G<int16_t>(unit + 0x22C) : int16_t(0);
        if (unit) helpers[n++] = {unit, who, life < last};
        last = life;
    };
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t u = Leader(p);
        add(u && !G<uint8_t>(u + 0x24A) && G<int16_t>(u + 0x22C) > 0 ? u : 0, int(p), g_life[p]);
    }
    for (uint32_t port = 0; port < 4; port++) {
        const Seat& s = g_seat[port];
        add(s.owner >= 0 && s.idle < kIdle && !s.lost && Alive(s.unit) ? s.unit : 0, s.owner + 2, g_life[2 + port]);
    }
    for (uint32_t i = 0; i < 4; i++) {
        Down& d = g_down[i];
        if (d.cool) d.cool--;
        if (d.safe && !GettingUp(d.saved)) d.safe--;
        const uint32_t unit = DownUnit(i), motion = unit ? G<uint16_t>(unit + 0x3C) : 0;
        if (!unit || dw3::ChallengeBelow(unit)) {
            d.progress = 0, d.by = -1, g_revive_shown[i] = 0;
            continue;
        }
        const Helper* with = nullptr;
        if (!d.cool && (motion == 0x2F || motion == 0x30))   // it lies
            for (uint32_t h = 0; h < n; h++)
                if (!helpers[h].hit && Near(helpers[h].unit, unit, helpers[h].who == d.by ? kStillNear : kNear) &&
                    (!with || helpers[h].who == d.by))
                    with = &helpers[h];
        if (!with || with->who != d.by) d.progress = 0;
        d.by = with ? with->who : -1;
        if (with && ++d.progress >= kReviveTime) {
            GetUp(ctx, i, unit);
            g_revive_shown[i] = 0;
            continue;
        }
        g_revive_shown[i] = d.cool ? 1 | uint32_t((d.cool + 59) / 60) << 8
                            : with ? 3 | uint32_t(d.progress * 255 / kReviveTime) << 16 | uint32_t(d.by) << 24
                                   : 2;
    }
}
void NoRevives() {
    for (auto& s : g_revive_shown) s = 0;
}
// beside a beaten one: its controller isn't left alone while it waits there
bool Waits(uint32_t unit) {
    if (!dw3::g_revive || dw3::GuardTeams()) return false;
    for (uint32_t i = 0; i < 4; i++)
        if (const uint32_t u = DownUnit(i); u && u != unit && Near(unit, u, kStillNear)) return true;
    return false;
}

// What a controller's record says (0x3A57CC + port * 0x144: +4 the last report's buttons, +6 A ... right trigger, +0xE the
// sticks, +0x120 the report's number)
void LogPad(uint32_t port, const char* when) {
    const uint32_t r = kPads + port * kPadSize;
    LOGI("bodyguard players: controller %u %s: buttons %04X, A B X Y %d %d %d %d, black white %d %d, triggers %d %d, sticks %d %d "
         "%d %d, report %u", port + 1, when, G<uint16_t>(r + 4), G<uint8_t>(r + 6), G<uint8_t>(r + 7), G<uint8_t>(r + 8),
         G<uint8_t>(r + 9), G<uint8_t>(r + 10), G<uint8_t>(r + 11), G<uint8_t>(r + 12), G<uint8_t>(r + 13), G<int16_t>(r + 14),
         G<int16_t>(r + 16), G<int16_t>(r + 18), G<int16_t>(r + 20), R32(r + 0x120));
}
// X, 26 Dec 2026: player 3 stood with the bow drawn from a battle's first frame on, its trigger held as far as the game knew,
// and couldn't put it away. What is held as a controller gets its bodyguard doesn't count until it was let go once
uint32_t Stuck(Seat& s, uint32_t port, uint32_t actions) {
    const uint32_t held = actions >> 10 & 0x7F;
    if (s.fresh) {
        s.fresh = false, s.stuck = held;
        LogPad(port, held ? "holds something already, not counted until it is let go" : "at the start");
    } else if (s.stuck & ~held) {
        s.stuck &= held;
        if (!s.stuck) LogPad(port, "let go");
    }
    return actions & ~(s.stuck | s.stuck << 10);
}

bool Ready() {
    if (g_control) return true;
    uint32_t at = 0, size = 0x1000;
    if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at)
        return false;
    g_control = at;
    return true;
}
}  // namespace

namespace dw3 {
void GuardPlayersForget() { Forget(); }   // the battle is over
// controllers plugged in that play neither of the two players; in a challenge those that joined
int FreeControllers() {
    int n = 0;
    const bool challenge = GuardChallenge();
    for (uint32_t port = 0; port < 4; port++)
        n += (!challenge || ChallengeSeat(port) >= 0) && port != R32(kPorts) && port != R32(kPorts + 4) && R32(kPads + port * kPadSize + kPadPlugged);
    return n;
}
// whether one is there for player's Warrior bodyguard, as Dw3GuardPlayers gives them out (asked while the battle is set up)
bool GuardPerson(uint32_t player) {
    constexpr uint32_t kIn = 0x41181C, kWarrior = 0x41182C;   // by player: there, with a Warrior bodyguard
    const bool two = G<uint8_t>(kIn + kPlayerStride) != 0;
    int n = 0;
    for (uint32_t port = 0; port < 4; port++)
        n += port != R32(kPorts) && !(two && port == R32(kPorts + 4)) && R32(kPads + port * kPadSize + kPadPlugged);
    if (!two) return player == 0 && n > 0;
    return n > 1 || (n == 1 && (player == 0 || G<uint8_t>(kWarrior) != 1));   // a second one's goes to who has one
}
// player's bodyguard that has a controller, 0 none (alive)
uint32_t GuardUnit(uint32_t player) {
    for (const Seat& s : g_seat)
        if (s.unit && s.owner == int(player) && Alive(s.unit)) return s.unit;
    return 0;
}
// how it is with getting a beaten person (0, 1 the players, 2, 3 their bodyguards) up: 0 not beaten or can't be, 1 not yet for
// `seconds`, 2 it can, 3 person `by` is at it, `part` of the way
int ReviveState(uint32_t person, int& seconds, float& part, int& by) {
    const uint32_t s = g_revive_shown[person & 3];
    seconds = int(s >> 8 & 0xFF), part = float(s >> 16 & 0xFF) / 255, by = int(s >> 24);
    return int(s & 0xFF);
}
// a unit that a controller moves now
bool GuardSteered(uint32_t unit) {
    return std::any_of(std::begin(g_seat), std::end(g_seat),
                       [&](const Seat& s) { return s.unit == unit && s.idle < kIdle && !s.lost; });
}
// the controller it is used with just now, -1 none
int GuardSteeredBy(uint32_t unit) {
    for (int port = 0; port < 4; port++)
        if (const Seat& s = g_seat[port]; unit && s.unit == unit && s.idle < kIdle && !s.lost) return port;
    return -1;
}
// its controller read while the battle stands still (a joint Musou's wait for the partner): just pressed one of `buttons`?
bool GuardPresses(X86Context& ctx, uint32_t unit, uint32_t buttons) {
    for (uint32_t port = 0; port < 4; port++) {
        const Seat& s = g_seat[port];
        if (s.unit != unit || s.owner < 0 || !g_control) continue;
        const uint32_t was = R32(unit + 0x1A4), stick = R32(unit + 0x1AC), turn = R32(unit + 0x1CC);
        for (uint32_t i = 0; i < kControlSize; i += 4) W32(g_control + i, 0);
        W32(g_control, uint32_t(s.owner)), W32(g_control + 0x20, unit), W32(g_control + 0x24, unit);
        {
            const GuardPad pad(uint32_t(s.owner), port);
            CallGuest(ctx, kReadPad, {g_control});
        }
        const bool pressed = (R32(unit + 0x1A4) & buttons) != 0;
        W32(unit + 0x1A4, was), W32(unit + 0x1AC, stick), W32(unit + 0x1CC, turn);
        return pressed;
    }
    return false;
}
// player's beaten bodyguard that is to come back, while it lies there; 0 none
uint32_t GuardFallen(uint32_t player) {
    if (player > 1 || !R32(kGroups)) return 0;
    const Fallen& f = g_fallen[player];
    return f.wait && f.unit && Guard(player, f.slot) == f.unit && G<uint8_t>(f.unit + 0x24A) ? f.unit : 0;
}
static bool Lies(uint32_t unit) { return g_guard_players && unit && (unit == GuardFallen(0) || unit == GuardFallen(1)); }
// seconds until the player's bodyguard is back, 0 it isn't gone
static bool Decided() { return (G<uint8_t>(kLocked) & 0x1F) != 0; }   // the battle: nobody comes back any more
int GuardBack(uint32_t player) { return player < 2 && !Decided() ? int((g_fallen[player].wait + 59) / 60) : 0; }
// ... and the player
int PlayerBack(uint32_t player) { return player < 2 && !Decided() ? int((g_out[player].wait + 59) / 60) : 0; }
// [[hook]] at 0x7A243 (xl_bg_drops.cpp), an item reached (its code) by the character of `control`: whose it becomes
void GuardPicks(uint32_t control, uint32_t code) {
    if (!g_control || control != g_control) return;
    const bool box = code == 0x16 || code >= 0x18;   // a weapon or an item kept for after the battle
    W32(control + 0x20, box ? Leader(R32(control)) : R32(control + kUnitAt));
}
// the battle is decided and it poses: it lies there no more
void GuardStands(uint32_t player) { if (player < 2) g_fallen[player] = {}; }
int GuardPort(uint32_t player) {
    for (int port = 0; port < 4; port++)
        if (g_seat[port].unit && Alive(g_seat[port].unit) && Owner(g_seat[port].unit, true) == int(player)) return port;
    return -1;
}
// a steered one first; else the same as before while it lives; else the first
uint32_t GuardOf(uint32_t player) {
    static uint32_t last[2] = {};
    if (player > 1 || !R32(kGroups)) return 0;
    uint32_t& u = last[player];
    if (const int port = GuardPort(player); port >= 0) return u = g_seat[port].unit;
    if (u && Owner(u, true) == int(player) && Alive(u)) return u;
    u = 0;
    for (uint32_t s = 1; s < 9 && !u; s++)
        if (const uint32_t g = Guard(player, s); Alive(g)) u = g;
    return u;
}
}  // namespace dw3

void Dw3GuardPlayers(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players) return;
    const uint32_t flags = R32(kFlags);
    if (R32(kGroups) && (G<uint8_t>(kLocked) & 0x1F))   // decided: no controller moves them, nor does the AI any more
        for (const Seat& s : g_seat)
            if (Alive(s.unit)) W32(s.unit + 0x1A4, 0), W32(s.unit + 0x1AC, 0);
    if ((flags & (kStopped | kDemo)) || (G<uint8_t>(kLocked) & 0x1F) || !R32(kGroups) || !Ready()) {
        NoRevives();
        return;
    }
    const bool two = (flags & kTwoPlayers) != 0, teams = dw3::GuardTeams(), challenge = two && dw3::GuardChallenge();
    static int32_t last = 0;
    const int32_t now = G<int32_t>(kTime);
    if (now < last || now > last + 600) Forget();   // another battle
    last = now;
    if (challenge && dw3::AutoPlayers()) dw3::ChallengeMachine();
    if (two) Players(ctx);
    NoteAims();
    for (uint32_t p = 0; p < 2 && !teams; p++)
        if (Fallen& f = g_fallen[p]; f.wait && (f.wait > 1 ? (f.wait--, false) : Return(ctx, p))) f = {};
    if (two && dw3::g_revive && !teams) Revives(ctx);
    else NoRevives();
    for (uint32_t& h : g_horse)
        if (h && !R32(h + 0x21C)) h = 0;   // it is gone, another may get its place
    uint32_t turn = 0;
    for (uint32_t port = 0; port < 4; port++) {
        Seat& s = g_seat[port];
        if (port == R32(kPorts) || (two && port == R32(kPorts + 4)) || !R32(kPads + port * kPadSize + kPadPlugged)) {
            s = {};
            continue;
        }
        const int seat = challenge ? dw3::ChallengeSeat(port) : two ? dw3::JoinSeat(port) : -1;   // who pressed Start at the select, in that order
        if (challenge && seat < 0) {
            s = {};
            continue;
        }
        const uint32_t mine = seat >= 0 ? uint32_t(seat) : two ? turn++ & 1 : 0;
        int owner = Alive(s.unit) ? Owner(s.unit, two) : -1;
        if (owner < 0) {
            if (s.unit && s.owner >= 0 && !g_fallen[s.owner].wait && !Pick(uint32_t(s.owner))) {
                g_fallen[s.owner] = {kBackAfter, s.slot, s.x, s.z, s.unit};
                LOGI("bodyguard players: controller %u's bodyguard fell at %.0f, %.0f, %s", port + 1, s.x, s.z,
                     teams ? "out" : "back in 30 seconds");
            }
            s = {};
            if (g_fallen[mine].wait) continue;
            owner = int(mine);
            s.unit = Pick(mine);
            if (!s.unit && two && !teams && !challenge) {   // (not the other team's)
                owner = int(mine ^ 1);
                s.unit = Pick(mine ^ 1);
            }
            if (!s.unit) continue;
            LOGI("bodyguard players: controller %u has player %d's bodyguard %08X (officer %u)", port + 1, owner + 1,
                 s.unit, G<uint8_t>(s.unit + 0x252));
        }
        const uint32_t u = s.unit, leader = Leader(uint32_t(owner));
        if (!leader) continue;
        g_seated[port] = true;
        if (const uint32_t horse = R32(u + 0x38)) g_horse[port] = horse;
        s.owner = owner, s.slot = G<uint8_t>(u + 0x243), s.x = F(u + 0x160), s.z = F(u + 0x168);

        // the AI's fields kept, then the pad read into them as the game reads a player's, through the owner's view
        const uint32_t ai_buttons = R32(u + 0x1A4), ai_turn = R32(u + 0x1CC);
        const int16_t ai_x = G<int16_t>(u + 0x1AC), ai_z = G<int16_t>(u + 0x1AE);
        for (uint32_t i = 0; i < kControlSize; i += 4) W32(g_control + i, 0);
        W32(g_control, uint32_t(owner));
        W32(g_control + 0x20, u);
        W32(g_control + 0x24, u);
        const bool own = dw3::GuardScreen(uint32_t(owner)) && dw3::GuardOf(uint32_t(owner)) == u;   // steered by its own camera
        if (own) dw3::GuardViewSwap(uint32_t(owner));
        {
            const dw3::GuardPad pad(uint32_t(owner), port);
            CallGuest(ctx, kReadPad, {g_control});
        }
        if (own) dw3::GuardViewSwap(uint32_t(owner));

        if (own && R32(u + 0x1A4) & kNamesPressed) dw3::GuardNames(uint32_t(owner));   // as 0x87CC0 for a player
        const uint32_t buttons = Stuck(s, port, R32(u + 0x1A4)) & kActions;
        float x = G<int16_t>(u + 0x1AC), z = G<int16_t>(u + 0x1AE);
        // a challenge: nobody plays for who does nothing (X, 27 Dec 2026), but with the autopilot on, for tests
        const bool used = buttons || std::hypot(x, z) > 24 || (s.idle < kIdle && Waits(u)) || (challenge && !dw3::AutoPlayers());
        if (used && s.idle >= kIdle) LOGI("bodyguard players: controller %u takes over", port + 1);
        else if (!used && s.idle == kIdle - 1) LOGI("bodyguard players: controller %u left alone, the AI plays on", port + 1);
        s.idle = used ? 0 : std::min(s.idle + 1, kIdle + kFetch);

        const float dx = F(u + 0x160) - F(leader + 0x160), dz = F(u + 0x168) - F(leader + 0x168);
        const float away = std::hypot(dx, dz);
        const bool roams = own || dw3::GuardFree();   // not bound to its player
        if (!roams && !s.lost && s.idle < kIdle && away > kLost)
            LOGI("bodyguard players: controller %u too far (%.0f), the AI brings it back", port + 1, away);
        s.lost = !roams && away > (s.lost ? kBack : kLost);
        if (s.idle >= kIdle || s.lost) {
            W32(u + 0x1A4, ai_buttons);
            W32(u + 0x1CC, ai_turn);
            G<int16_t>(u + 0x1AC) = ai_x;
            G<int16_t>(u + 0x1AE) = ai_z;
            continue;
        }
        if (!roams && away > kReach) {
            const float out = (x * dx + z * dz) / away;
            if (out > 0) {
                x -= out * dx / away;
                z -= out * dz / away;
            }
        }
        dw3::GuardJoins(uint32_t(owner), u);
        W32(u + 0x1A4, buttons);
        G<int16_t>(u + 0x1AC) = int16_t(x);
        G<int16_t>(u + 0x1AE) = int16_t(z);
        // the bow's stance: where it aims, as 0xB0963 for a player. The AI writes its own aim there
        const uint32_t stance = R32(R32(u + 0x24));
        if (int32_t(stance) < 0 && !(stance & 0x100)) {
            if (s.aiming) G<float>(u + 0x1E0) = s.pitch, G<float>(u + 0x1E4) = s.yaw;
            W32(g_control + 0x1C, s.aiming ? s.target : 0);
            const X86Context saved = ctx;
            ctx.eax = g_control;
            CallGuest(ctx, 0xB07B0, {});
            ctx = saved;
            if (!s.aiming) LogPad(port, "aims the bow");
            s.aiming = true, s.pitch = F(u + 0x1E0), s.yaw = F(u + 0x1E4), s.target = R32(g_control + 0x1C);
        } else {
            s.aiming = false;
        }
        CallGuest(ctx, 0x7A1D0, {g_control});   // the items it stands on
    }
    dw3::GuardMapNote();
}

// [[hook]] at 0xDF3D4, a follower (edi) about to be put back when it is far from its leader ([eax]; on_true 0xDF3D9, past
// it): not one with a controller, until that was left alone for a while
bool Dw3GuardStays(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players) return false;
    if (dw3::GuardFree() && dw3::GuardPartner(ctx.edi)) return true;   // the AI's too
    for (uint32_t port = 0; port < 4; port++) {
        Seat& s = g_seat[port];
        if (!s.unit || s.unit != ctx.edi || s.owner < 0) continue;
        if (s.lost || s.idle >= kIdle + kFetch) return false;
        if (const uint32_t leader = R32(ctx.eax); leader) {
            const auto apart = [&](uint32_t at) { return std::abs(int(G<uint8_t>(leader + at)) - int(G<uint8_t>(s.unit + at))); };
            static bool was[4] = {};
            const bool off = apart(0x228) > 1 || apart(0x229) > 1;
            if (off && !was[port])
                LOGI("bodyguard players: controller %u's bodyguard goes off on its own (%.0f from its player), not put back", port + 1,
                     std::hypot(F(s.unit + 0x160) - F(leader + 0x160), F(s.unit + 0x168) - F(leader + 0x168)));
            was[port] = off;
        }
        return true;
    }
    return false;
}

// [[hook]] at 0xDF2EF, a follower (edi) far from its leader (ebx) was just put near it: its horse too, as 0xC6C46 when a whole
// squad is
void Dw3GuardFetched(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t unit = ctx.edi;
    if (!dw3::g_guard_players) return;
    if (const uint32_t horse = R32(unit + 0x38))
        for (const uint32_t at : {0x60u, 0x180u}) std::memcpy(::kernel::HostPtr(horse + at), ::kernel::HostPtr(unit + at), 0x10);
    for (uint32_t port = 0; port < 4; port++)
        if (g_seat[port].unit == unit)
            LOGI("bodyguard players: controller %u's bodyguard, on its own at %.0f, %.0f, put near its player: %.0f, %.0f (%.0f away%s)",
                 port + 1, F(unit + 0x160), F(unit + 0x168), F(unit + 0x60), F(unit + 0x68),
                 std::hypot(F(unit + 0x60) - F(ctx.ebx + 0x160), F(unit + 0x68) - F(ctx.ebx + 0x168)), R32(unit + 0x38) ? ", with its horse" : "");
}

// [[hook]] at 0x784A1, a horse (esi) without a rider is neither near a player nor one's last: it goes if nobody sees it. The same
// two for who has a controller, a beaten one too (on_true 0x784BD, it stays)
bool Dw3GuardHorseStays(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players || !R32(kGroups)) return false;
    const uint32_t horse = ctx.esi;
    const auto by = [&](uint32_t unit) {
        const float x = F(horse + 0x160) - F(unit + 0x160), z = F(horse + 0x168) - F(unit + 0x168);
        return x * x + z * z <= kHorseStays * kHorseStays;
    };
    for (uint32_t port = 0; port < 4; port++) {
        if (g_horse[port] == horse) {
            static uint32_t said[4] = {};
            if (!R32(horse + 0x34) && said[port] != horse) {
                said[port] = horse;
                LOGI("bodyguard players: controller %u's horse %08X stays at %.0f, %.0f, out of sight", port + 1, horse,
                     F(horse + 0x160), F(horse + 0x168));
            }
            return true;
        }
        if (const Seat& s = g_seat[port]; s.unit && Alive(s.unit) && by(s.unit)) return true;
    }
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t unit = dw3::GuardFallen(p); unit && by(unit)) return true;
    return false;
}

// [[hook]] at 0xDE5A9, a soldier (esi) of a squad after group ebx has looked for one of it to go for: eax 2, none within its
// 600, so it runs to the one with its own number or so, mostly the player, wherever that is. The nearest one a person plays
// instead: they ran past a bodyguard far from its player
void Dw3EnemyPicksGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = ctx.ebx - kSquad;
    if (!dw3::g_guard_players || ctx.eax != 2 || p >= 2) return;
    if (const uint32_t unit = Nearest(p, F(ctx.esi + 0x160), F(ctx.esi + 0x168)))
        G<uint8_t>(ctx.esi + 0x245) = G<uint8_t>(unit + 0x243);
}
// [[hook]] at 0xDDA98, five or more are after ebx already: soldiers only keep about then unless it is a player (on_true
// 0xDDAC5, go on and attack). A bodyguard with a controller is one too
bool Dw3EnemyHitsGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::g_guard_players && dw3::GuardSteered(ctx.ebx);
}

// Pots and boxes ([0x452CD4]'s list, state +0xA: 1 whole, 2 being broken) are only broken by the players (+0x242 is 0). By a
// bodyguard with a controller too: [[hook]]s at 0x16A2E, the hit of a character (eax) that is looked at for them, and 0x745BC,
// someone thrown against one by eax
bool Dw3GuardBreaks(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::g_guard_players && dw3::GuardSteered(ctx.eax);
}
// [[hook]]s at 0x161A6 and 0x745D4, whose hit it was (0x42630: 0 player 1, 1 player 2; a bodyguard's own address) for the
// sound: its player's
void Dw3GuardBreaksWhose(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players) return;
    for (const Seat& s : g_seat)
        if (s.unit && s.owner >= 0 && s.unit == R32(ctx.esp)) ctx.eax = uint32_t(s.owner);
}

// [[hook]]s at the entries of 0x73A80(squad, number, how), 0x72530(squad, side, ...) and 0x73D30(squad, how): whether a
// squad can go for another, the nearest it can, and whether the one it is after is still to be reached
void Dw3EnemySearch(X86Context& ctx, uint8_t* base) {
    (void)base;
    Places(R32(ctx.esp + 4));
}
// [[hook]] at 0x72662, in 0x72530, a player's character (eax, of 0x411808 + p * 0x78 = ebx) as near the squad (esi); not one who
// lies there with its whole squad (on_true 0x726A5, the next player)
bool Dw3EnemyNearest(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players || !ctx.esi) return false;
    if (const uint32_t p = (ctx.ebx - 0x411808) / kPlayerStride; p < 2) {
        if (const uint32_t foe = dw3::GuardFreeFoe(ctx.esi)) ctx.eax = foe;
        else if (AllDown(p)) return true;
        else if (const uint32_t unit = Nearest(p, F(ctx.esi + 4), F(ctx.esi + 8))) ctx.eax = unit;
    }
    return false;
}

// Whether a squad is beaten, its leader (ecx) looked at: [[hook]] at 0x401DD (0x401B0, dl), 0x4021D (0x401F0, bl) and
// 0x4027C (0x40250, bl)
void Dw3PlayerStandsDl(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((ctx.edx & 0xFF) && Held(ctx.ecx)) ctx.edx &= ~0xFFu;
}
void Dw3PlayerStandsBl(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((ctx.ebx & 0xFF) && Held(ctx.ecx)) ctx.ebx &= ~0xFFu;
}
// [[hook]] at 0x11FF0, a group (esi: its 9 units) looked at each frame, broken up when beaten or far away: not while its
// player is to come back (on_true "ret")
bool Dw3PlayerSquadStays(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Held(R32(ctx.esi));
}
// [[hook]] at 0x56C0E and 0x56C1F, the battle's end banner is to be "<player 1's / 2's officer> Defeated": with everyone
// down it is the force's, as when its commander falls (on_true 0x56C3A, edx 1 there as here)
bool Dw3PlayersBanner(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::g_guard_players || !(R32(kFlags) & kTwoPlayers)) return false;
    if (std::none_of(std::begin(g_seated), std::end(g_seated), [](bool u) { return u; })) return false;
    LOGI("bodyguard players: everyone is down, the end banner is the force's");
    return true;
}
// [[hook]] at 0x6A600, a beaten one (esi) out of sight is taken away: not a player to come back (on_true 0x6A634)
bool Dw3PlayerStays(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Held(ctx.esi) || dw3::Lies(ctx.esi);
}
// A beaten one lying there (motion 0x2F, 0x30) fades and is gone in half a second, only the players' stay. A bodyguard that
// is to come back does too: [[hook]] at 0x8ACF5, the fade of a unit (eax; on_true 0x8AD19, wholly seen)
bool Dw3GuardBodyStays(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::Lies(ctx.eax);
}
// ... and [[hook]] at 0x4706F, one that came into view again (edi) gets no models once it lies there (on_true 0x47083)
bool Dw3GuardBodySeen(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::Lies(ctx.edi) || Held(ctx.edi);   // a player too: after the closing scene everybody's are made again
}
// [[hook]] at 0x70F6B, a player (edi its number, its controls in esi) about to pose as the battle is over. A beaten one: the game
// ends the battle with it, so it never gets here with one, who has no models by then (X's crash, 26 Dec: won with player 1
// down). It gets up for it; without models it is left out (on_true 0x710D0, the next one)
bool Dw3PlayerPoses(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = ctx.edi, unit = R32(ctx.esi + 0x20);
    if (p > 1 || !unit) return !unit;
    const bool made = R32(unit + 0x34) && R32(unit + 0x1C0 + (R32(ctx.esi) & 1) * 4);
    if (G<uint8_t>(unit + 0x24A) && Held(unit)) {
        const uint32_t squad = Squad(p);
        G<uint8_t>(squad + 0x36) = g_out[p].mode, G<uint8_t>(squad + 0x38) = g_out[p].killer;
        g_out[p].wait = 0;
        G<uint8_t>(unit + 0x24A) = 0, G<uint8_t>(unit + 0x24B) = 1;
        G<int16_t>(unit + 0x22C) = G<int16_t>(unit + 0x22E) = int16_t(std::max(1, G<int16_t>(unit + 0x230) / 2));
        G<int16_t>(unit + 0x1BA) = 0;
        W32(unit + 0x21C, 0), W32(unit + 0x1A4, 0), W32(unit + 0x1AC, 0);
        LOGI("bodyguard players: the battle is over, player %u gets up for it%s", p + 1, made ? "" : " (no models yet)");
        if (!made) {   // stands there: the game makes them
            const X86Context saved = ctx;
            CallGuest(ctx, 0x69920, {0, 0, unit});
            ctx = saved;
        }
    }
    if (!made) LOGI("bodyguard players: player %u has no models, no pose", p + 1);
    return !made;
}

// "I defeated an Officer!" (message 0x38, line 18 of the speaker's own 25): 0xD6740 sends it for the players only. The line's
// text comes from the files of the 12 officers a battle has loaded (their classes 0x598248, the pointers 0x597D98 + slot * 100;
// 0xD5FC0), and a Warrior bodyguard need not be one of them. They are loaded before the preparation page, where the bodyguard
// is chosen, so [[hook]] at 0x71960, the battle about to begin: the two Warriors' line kept here
namespace {
constexpr uint32_t kOfficers = 0x238778, kOfficerSize = 15;   // +2 the class
constexpr uint32_t kClasses = 0x598248, kLineTexts = 0x597D00, kTextFiles = 0x265B90, kFileTable = 0x22F740;
constexpr uint32_t kBeatOfficer = 0x38, kRealOfficers = 41;
constexpr uint32_t kWarriorIn = 0x41182C, kWarriorOfficer = 0x41182D;
constexpr uint32_t kNobody = ~0u;
uint32_t g_line_officer[2] = {kNobody, kNobody};   // characters, an NPC too (guard_npc.cpp)
// 41 classes have lines of their own, the NPCs' share four sets (0xD6019)
uint32_t LineClass(uint32_t character) {
    const uint32_t cls = G<uint8_t>(kOfficers + character * kOfficerSize + 2);
    return cls < 0x29 ? cls : 0x29 + (cls & 3);
}
// a pointer of our own that 0xD6329's slot * 25 + message reaches: the slot
uint32_t LineSlot(uint32_t p) {
    const uint32_t first = (g_control + 0x300 + p * 0x80 - kLineTexts) / 4 - kBeatOfficer;
    return (first + 24) / 25;
}
uint32_t LineCell(uint32_t p) { return kLineTexts + (LineSlot(p) * 25 + kBeatOfficer) * 4; }
bool LineLoaded(uint32_t officer) {
    const uint32_t cls = LineClass(officer);
    for (uint32_t i = 0; i < 12; i++)
        if (G<uint8_t>(kClasses + i) == cls) return true;
    return false;
}
}  // namespace
void Dw3GuardLines(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_line_officer[0] = g_line_officer[1] = kNobody;
    if (!dw3::g_guard_players || !Ready() || g_control < kLineTexts) return;
    const X86Context saved = ctx;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t picked = G<uint8_t>(kWarriorOfficer + p * kPlayerStride);
        const uint32_t officer = dw3::GuardNpc(p) ? dw3::GuardNpc(p) : picked;
        if (G<uint8_t>(kWarriorIn + p * kPlayerStride) != 1 || picked >= kRealOfficers || LineLoaded(officer)) continue;
        const uint32_t cls = LineClass(officer);
        const uint32_t file = R32(kTextFiles + cls * 4) - (R32(0x2469D0) == 1 ? 0 : 1);   // as 0xD6040
        const uint32_t size = R32(kFileTable + file * 16 + 4) * 2048, text = CallGuest(ctx, 0x32F50, {file});
        if (!text) continue;
        const uint32_t count = R32(text), at = count > 18 ? R32(text + 4 + 18 * 4) : 0;
        if (at && at < size) {
            const uint32_t to = g_control + 0x400 + p * 0x200;
            const char* line = static_cast<const char*>(::kernel::HostPtr(text + at));
            const size_t n = strnlen(line, std::min<uint32_t>(size - at, 0x1FF));
            std::memcpy(::kernel::HostPtr(to), line, n);
            G<uint8_t>(to + uint32_t(n)) = 0;
            W32(LineCell(p), to);
            g_line_officer[p] = officer;
            LOGI("bodyguard players: player %u's Warrior (officer %u): its officer-defeated line from file %u", p + 1, officer, file);
        }
        CallGuest(ctx, 0x8CC50, {text});
    }
    ctx = saved;
}
// [[hook]] at 0xD6323, an officer's (ecx / 15) line (ebx) in the slot eax, 12 for none that has it
void Dw3GuardLineText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 12 || ctx.ebx != kBeatOfficer || !g_control) return;
    for (uint32_t p = 0; p < 2; p++)
        if (g_line_officer[p] == ctx.ecx / kOfficerSize) {
            ctx.eax = LineSlot(p);
            return;
        }
}
// [[hook]] at 0xDA6B9, a unit (edi) beaten by one that is no player (esi), which a person plays: as 0xD6799 for the players
void Dw3GuardBeats(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players || !dw3::GuardSteered(ctx.esi)) return;
    const uint32_t kind = G<uint8_t>(ctx.edi + 0x242), row = dw3::GuardRow(ctx.esi), type = G<uint8_t>(ctx.esi + 0x252);
    const uint32_t officer = row != kNobody ? row : type;
    if (kind > 5 || kind == 1 || (row == kNobody && type >= kRealOfficers)) return;
    const bool text = LineLoaded(officer) || g_line_officer[0] == officer || g_line_officer[1] == officer;
    LOGI("bodyguard players: %08X (officer %u) beats an officer%s", ctx.esi, officer, text ? ": its line" : ", its line isn't loaded");
    if (!text) return;
    const X86Context saved = ctx;
    CallGuest(ctx, 0xC6D40, {0, kBeatOfficer, officer, 0, 0, 1});
    ctx = saved;
}

// [[hook]] at 0xDA770, an enemy squad (ebx) whose leader (edi) was beaten by esi, its points given: whom it is credited to.
// 0xD6740 writes that (+0x45) for the players' own blows only, 2 is nobody (0xC25B4), and an officer's last scene
// (0x8CA1F) and the events for one beaten by a player (0xC31EA) ask for it. A steered bodyguard's counts as its player's.
// Not where 0xDA680 leaves the player's out too (its third argument)
void Dw3GuardCredit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players || R32(ctx.esp + 0x20) || !dw3::GuardSteered(ctx.esi)) return;
    const uint32_t p = G<uint8_t>(ctx.esi + 0x248) - kSquad;
    if (p > 1 || G<uint8_t>(ctx.edi + 0x243) || G<uint8_t>(ctx.ebx + 0x45) != 2) return;
    G<uint8_t>(ctx.ebx + 0x45) = uint8_t(p);
    LOGI("bodyguard players: %08X beat the squad of officer %u, credited to player %u", ctx.esi, G<uint8_t>(ctx.edi + 0x252), p + 1);
}

// [[hook]] at 0x79850, an item's pickup (0x797F0) just applied (esi = its code, edi = the unit). A player's food is for
// its bodyguards too (0x429D0); one a steered bodyguard takes was its alone: here for its player and the others as well,
// and what fills the Musou gauge for its player
void Dw3GuardShares(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kItems = 0x221A28, kItemSize = 0xA0, kFull = 0x12, kWine = 0x11;
    const uint32_t code = ctx.esi, unit = ctx.edi;
    if (!dw3::g_guard_players || (code > 3 && code != kWine && code != kFull) || !unit || !G<uint8_t>(unit + 0x242) ||
        !dw3::GuardSteered(unit) || dw3::GuardFree())
        return;
    const uint32_t p = G<uint8_t>(unit + 0x248) - kSquad;
    if (p > 1) return;
    const uint32_t amount = code == kFull ? 400 : R32(kItems + code * kItemSize + 4);   // (0x795E0's for the others)
    const uint32_t group = R32(kGroups) + (kSquad + p) * kGroupSize, leader = R32(group);
    const X86Context saved = ctx;
    if (code != kWine)
        for (uint32_t i = 0; i < 9; i++) {
            const uint32_t u = R32(group + i * 4);
            if (u && u != unit && !G<uint8_t>(u + 0x24A)) CallGuest(ctx, 0x69820, {u, amount});
        }
    if (code >= kWine && leader && !G<uint8_t>(leader + 0x24A)) CallGuest(ctx, 0x69650, {leader, amount});
    ctx = saved;
    LOGI("bodyguard players: %08X took item %02X (%u), player %u has it too: life %d, Musou %d", unit, code, amount, p + 1,
         leader ? G<int16_t>(leader + 0x22C) : 0, leader ? G<int16_t>(leader + 0x232) : 0);
}

// [[hook]] at 0x150D1, in 0x150B0, a hit on a character (esi): none just after it was revived (on_true 0x150C8, as for those
// nothing hits)
bool Dw3ReviveSafe(X86Context& ctx, uint8_t* base) {
    (void)base;
    return std::any_of(std::begin(g_down), std::end(g_down), [&](const Down& d) { return d.safe && d.saved == ctx.esi; });
}

// [[hook]] at 0x6AD76, the mount button pressed: a player's unit (esi)? The steered bodyguards may too (on_true 0x6AD7E)
bool Dw3GuardRides(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_guard_players || !dw3::GuardSteered(ctx.esi)) return false;
    static int logged = 0;
    if (logged++ < 6) LOGI("bodyguard players: %08X at the mount button (on a horse: %d)", ctx.esi, R32(ctx.esi + 0x38) != 0);
    return true;
}

// [[hook]] at 0x87D26 in the name over a unit (0x87D00; edx the unit, ebx its name's number, 0xDC "Bodyguard"), before
// Dw3CostumeNameLabel: a Warrior bodyguard's own name (X, 26 Dec). Only the label: the unit's number (+0x251) stays
void Dw3GuardNameLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx != 0xDC || !dw3::g_guard_players) return;
    if (const uint32_t row = dw3::GuardRow(ctx.edx); row != ~0u) ctx.ebx = G<uint8_t>(0x238778 + row * 15);
}
// [[hook]] at 0x58058, the same in the target panel (edi the unit, edx its name's number), before Dw3CostumeNameTarget: in
// Versus Mode a Warrior is hit by a player too
void Dw3GuardNameTarget(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edx != 0xDC || !dw3::g_guard_players) return;
    if (const uint32_t row = dw3::GuardRow(ctx.edi); row != ~0u) ctx.edx = G<uint8_t>(0x238778 + row * 15);
}
