// Players 3 and 4 at the character select of Free and Musou Mode (X, 29 Dec 2026). Until now they had whoever players 1
// and 2 set as their Warrior bodyguard in the Preparation menu, which still works for who comes late.
//
// Joining and the second select are a challenge's (JoinOpen, JoinTeam, guard_challenge.cpp): once player 2 is in, Start on another
// controller joins as 3, then 4; after the two have picked, the Team Select. All four are different officers: what one gains in a
// battle goes into its officer's record (guard_level.cpp), and the Preparation (0x2EF80) turns a Warrior away who is a player.
// 3 is player 1's Warrior, 4 player 2's (GuardPartners, guard_versus.cpp), in the players' own slots, so Musou Mode keeps them over its
// stages. The Team Select is Free Mode's list in both: Musou Mode's leaves nine officers out.
//
// A campaign's save has player 1 only: player 2 joins again at the Preparation, by a select of his own (0x6E33C), and so do 3 and 4 there.
//
// - The bodyguards saved with the players' officers stay as they were: neither the battle's end (0xBAC29) nor leaving the bodyguard
//   page (0x22330) writes one who was picked here into their records. Another one chosen on that page is saved as ever.
// - XL's bodyguard system is the Xbox's as long as somebody has joined (JoinParty, asked by xlbg::System): XL's has squads of
//   its own in a Warrior's place. With WARRIOR BODYGUARD picked for a battle nobody can join, not even player 2.
// - An interim save has the slots, xl_items.bin ("GJON") that they were picked here.
#include <atomic>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "core/log.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();   // guard_players.cpp
void JoinOpen(bool on, bool second, bool keep);   // guard_challenge.cpp
bool JoinTeam(X86Context& ctx, uint32_t mode, uint32_t second);
bool JoinTeamOpen();
int JoinedPort(int k);
uint32_t JoinedOfficer(int k);
uint32_t JoinedCostume(int k);
void GuardPartners(const uint32_t officer[2], const uint32_t costume[2]);   // guard_versus.cpp
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMode = 0x411928, kMusou = 4, kFree = 7;
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78;   // +0x58 the officer, +0x64 there is one, +0x74 Warrior, +0x75 his officer
constexpr uint32_t kUnlocked = 0x264B98, kOfficers = 41, kNobody = 0x29;
constexpr uint32_t kListening = 0x40480C;   // the select waits for player 2's Start: 0, player 2 picks as well
constexpr uint32_t kExcluded = 0x372A3C;    // whom the second slot's list leaves out, the first one's saved Warrior
constexpr uint32_t kPads = 0x3A57CC, kPadSize = 0x144, kPadPlugged = 0xC8;
constexpr uint32_t kPageType = 0x2AD180, kPageOfficer = 0x2AD1A4;   // the bodyguard page's choice

std::atomic<bool> g_party{false};   // somebody joined, for this battle or campaign
uint32_t g_officer[2] = {kNobody, kNobody};
int g_port[2] = {-1, -1};           // -1: continued, nobody knows
bool g_again = false;               // the Team Select was left: everyone joins again
uint32_t g_taken[2] = {kNobody, kNobody};   // the players' own picks, while 3 and 4 pick
struct Saved {
    uint8_t on = 0, officer[2] = {kNobody, kNobody};
} g_saved;

uint32_t Slot(uint32_t p) { return kSlots + p * kSlotSize; }

// a select of the two modes about to run
void Open(bool keep, bool second) {
    int unlocked = 0;
    for (uint32_t c = 0; c < kOfficers; c++) unlocked += G<uint8_t>(kUnlocked + c) != 0;
    const bool xl = G<uint16_t>(kMode) == kFree && dw3::xlbg::WarriorMode();
    const bool on = dw3::GuardPlayers() && !xl && unlocked >= 4;   // (an empty list crashes)
    dw3::JoinOpen(on, second, keep && !g_again);
    g_again = false;
    LOGI("guard join: a select in mode %u, %s%s%s", G<uint16_t>(kMode), on ? "players 3 and 4 can join" : "for two", second ? ", player 2 is in" : "",
         on && dw3::JoinedPort(0) >= 0 ? ", still joined" : "");
}
bool Team(X86Context& ctx, uint32_t first, uint32_t second) {
    g_taken[0] = first, g_taken[1] = second;
    return g_again = dw3::JoinTeam(ctx, kFree, second);
}
// the players' slots just filled for their picks
void Apply() {
    const uint32_t officer[2] = {dw3::JoinedOfficer(0), dw3::JoinedOfficer(1)}, costume[2] = {dw3::JoinedCostume(0), dw3::JoinedCostume(1)};
    if (officer[0] >= kOfficers || !G<uint8_t>(Slot(1) + 0x64)) return;
    dw3::GuardPartners(officer, costume);
    for (int k = 0; k < 2; k++) g_officer[k] = officer[k], g_port[k] = officer[k] < kOfficers ? dw3::JoinedPort(k) : -1;
    g_party = true;
    LOGI("guard join: player 3 is officer %u (controller %d), player 4 officer %u (controller %d)", officer[0], g_port[0] + 1, officer[1], g_port[1] + 1);
}
}  // namespace

namespace dw3 {
// somebody joined at the select of this battle or campaign
bool JoinParty() { return g_party && (G<uint16_t>(kMode) == kFree || G<uint16_t>(kMode) == kMusou); }
// player p's Warrior is who was picked there
bool JoinHolds(uint32_t p) {
    return p < 2 && JoinParty() && g_officer[p] < kOfficers && G<uint8_t>(Slot(p) + 0x74) == 1 && G<uint8_t>(Slot(p) + 0x75) == g_officer[p];
}
// whose Warrior the controller at a port plays: 0 player 1's, 1 player 2's, -1 nobody's in particular (guard_players.cpp)
int JoinSeat(uint32_t port) {
    if (!JoinParty()) return -1;
    const auto there = [](int k) { return g_port[k] >= 0 && R32(kPads + uint32_t(g_port[k]) * kPadSize + kPadPlugged) != 0; };
    for (int k = 0; k < 2; k++)
        if (g_port[k] == int(port)) return k;
    if (there(0)) return 1;   // the other one's: who comes late, or a controller in another place
    return there(1) ? 0 : -1;
}
// the interim save about to be written (xl_warrior.cpp), xl_items.bin's part of it
void JoinSaved() {
    g_saved = {};
    g_saved.on = JoinHolds(0) || JoinHolds(1);
    for (uint32_t p = 0; p < 2; p++) g_saved.officer[p] = JoinHolds(p) ? uint8_t(g_officer[p]) : uint8_t(kNobody);
}
void JoinWrite(std::ostream& f) {
    const uint8_t d[9] = {'G', 'J', 'O', 'N', 1, 3, g_saved.on, g_saved.officer[0], g_saved.officer[1]};
    f.write(reinterpret_cast<const char*>(d), sizeof(d));
}
void JoinRead(std::istream& f) {
    uint8_t h[6], d[255];
    g_saved = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, "GJON", 4) || h[4] < 1 || h[5] < 3 || !f.read(reinterpret_cast<char*>(d), h[5]))
        return;   // a file from before it
    g_saved.on = d[0], g_saved.officer[0] = d[1], g_saved.officer[1] = d[2];
}
// a battle runner starts; a Continue: the slots are as saved
void JoinStart(bool resumed) {
    if (!resumed) return;
    g_party = false;
    if (!g_saved.on || !GuardPlayers() || !G<uint8_t>(Slot(1) + 0x64)) return;
    bool any = false;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t o = g_saved.officer[p];
        const bool same = o < kOfficers && G<uint8_t>(Slot(p) + 0x74) == 1 && G<uint8_t>(Slot(p) + 0x75) == o;
        g_officer[p] = same ? o : kNobody, g_port[p] = -1;
        any |= same;
    }
    g_party = any;
    if (any) LOGI("guard join: continued, player 3 is officer %u, player 4 officer %u", g_officer[0], g_officer[1]);
}
}  // namespace dw3

// [[hook]]s before the select runs: at 0x85BFA (Free Mode, from the stage select) and 0x85A59 (Musou Mode, from the menu)
void Dw3GuardJoinOpen(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    Open(false, !R32(kListening));
}
// ... at 0x85C83 and 0x85AE0: again, the Preparation was left. Who joined is still in, as player 2 is
void Dw3GuardJoinReopen(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    Open(true, !R32(kListening));
}
// ... at 0x6E32F: player 2's own, Start pressed at the Preparation
void Dw3GuardJoinLate(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    Open(false, true);
}

// [[hook]]s after it, eax what it returned. At 0x85C10 and 0x85C99 (Free Mode; on_true 0x85BFA, the select again)
bool Dw3GuardJoinFree(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Team(ctx, R32(ctx.esp + 8), R32(ctx.esp + 4));
}
// ... at 0x85A6E and 0x85AF5 (Musou Mode; on_true 0x85ACF)
bool Dw3GuardJoinMusou(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Team(ctx, R32(ctx.esp + 0x10), R32(ctx.esp + 0xC));
}
// ... at 0x6E341: left there it counts as player 2's select left, back to the Preparation
void Dw3GuardJoinLateTeam(X86Context& ctx, uint8_t* base) {
    (void)base;
    Team(ctx, R32(Slot(0) + 0x58), R32(ctx.esp + 0x24));
}

// [[hook]]s at 0x85C41, 0x85AAF and 0x6E37C, the players' slots filled (the last: player 2's)
void Dw3GuardJoinApply(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    Apply();
}
// [[hook]]s at 0x86C30, the slots about to be filled, and 0xBB620, a battle runner's end
void Dw3GuardJoinForget(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    g_party = false;
}

// [[hook]] at 0x381DE, the select opening a slot (ebx its mode): the Team Select leaves out no saved Warrior of player 3's officer
void Dw3GuardJoinSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::JoinTeamOpen() && ctx.ebx == kFree) W32(kExcluded, kNobody);
}
// [[hook]] at 0x36D0F, its list (eax: officer esi unlocked, edi the mode): ... but players 1 and 2
void Dw3GuardJoinListed(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::JoinTeamOpen() && ctx.edi == kFree && (ctx.esi == g_taken[0] || ctx.esi == g_taken[1])) ctx.eax = 0;
}

// [[hook]] at 0xBAC29, a player's bodyguard (edi its slot + 4) about to go into its officer's record: not one picked here (on_true 0xBAC32)
bool Dw3GuardJoinKeepRecord(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::JoinHolds((ctx.edi - 4 - kSlots) / kSlotSize);
}
// [[hook]] at 0x22330, the bodyguard page left, its choice about to go into both players' records: the same (on_true 0x2238E)
bool Dw3GuardJoinPage(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    const uint32_t officer = R32(kPageOfficer);
    return dw3::JoinParty() && R32(kPageType) == 1 && officer < kOfficers && (officer == g_officer[0] || officer == g_officer[1]);
}
