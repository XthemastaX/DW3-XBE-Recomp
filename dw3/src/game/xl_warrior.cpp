// XL's Warrior bodyguard (stage 4 of XL's bodyguards; research side-session-notes xl_bg_selector.md,
// xl_warrior_pick.md, xl_warrior_double_musou.md). With XL's bodyguard system, Free Mode asks NORMAL BODYGUARD /
// WARRIOR BODYGUARD after XTREME / ORIGINAL (src/game/xl_mode.cpp); WARRIOR has player 1 pick a second officer on the
// character select, who fights as player 1's only bodyguard. The Xbox builds such a unit already (its own Warrior
// bodyguard, player struct +0x74 = 1, +0x75 the officer: the unit init's branch 0x132A3 / 0x13339, the officer's saved
// stats, no items), so XL's version sets those fields and adds what XL does differently:
// - the pick (side-session-notes xl_warrior_pick.md): XL's second pick in player 2's slot (XL 0x1E4960 / 0x1E6210),
//   driven by player 1's pad, from XL's officers for the battle (XL 0x2CCC20, by XL slot; unlocked, not player 1's
//   own); player 2 stays out (nobody can join while it is on); the pick, its costume button included, goes into player
//   1's Warrior bodyguard fields for the battle and is not saved into the character's record (XL never saves it);
//   an interim save made in such a battle keeps it (side-session-notes xl_warrior_interim.md): the save's player
//   struct holds the fields already, and xl_items.bin records that they are XL's warrior, so Continue turns the mode
//   back on (otherwise XL's normal bodyguards would take the squad over);
//   slot 2's label is XL's WARRIOR BODYGUARD SELECT (XL 2028 picture 1, row 2; tools/xl/make_select_label.py)
// - the officer's own name over the unit (XL 0x1BE1B4: name = the character row's byte 0; the Xbox keeps "Bodyguard")
// - XL's Double Musou with the warrior (side-session-notes xl_warrior_double_musou.md). The Xbox has the two-player
//   Double Musou of PS2 DW3 (flags 0x3E4BC4: 0x400 two players, 0x8000 ready, 0x10000 waiting for the partner,
//   0x20000 the joint cut-in; set / clear at the frame's end through 0x3E4BB8 / 0x3E4BBC): the ready check 0xB0A70,
//   the trigger 0x8B590, the partner's wait 0x70990, the cut-in 0x70B20, player 2's unit read from 0x54293C. XL
//   (1 player, a Warrior bodyguard) makes the warrior player 2's partner: every 100th K.O. gives a token (XL 0x1CB47C,
//   one at most); ready (XL 0x1D4C68) with the token, player 1's gauge full and the warrior alive and near (no side,
//   musou or status check on the warrior); in the wait (XL 0x147BC0) the warrior's gauge is filled, its musou pressed
//   for it and the token used; the cut-in moves the warrior as player 2's unit.
// - with the mod "Joint Musou with your Warrior bodyguard" in a battle of two (X, 25 Dec 2026): each player with an Xbox
//   Warrior bodyguard has it as partner too, beside the other player. The game knows one pair, so which one it is gets
//   decided as a Musou starts (Dw3JointStart, the nearer) and stands in for players 1 and 2 until it is over (g_pair). A
//   bodyguard that a person plays (guard_players.cpp) presses Musou itself, and may be the one who starts. The cut-in is
//   one full picture with player 1's camera: for player 2's pair that one stands where player 2's is, the game takes
//   player 1's back off its pile afterwards.
// - the warrior's defeat as XL (XL 0x1CA490 / 0x1CBBAC / 0x174A60; side-session-notes xl_warrior_death.md): "Bodyguard
//   has retreated!" (src/game/xl_bg_battle.cpp), then every time (the Xbox: 1 in 4) the officer's own last words
//   (XL 0x288F70) with the officer's face and voice (clip officer * 7 + 6, the Xbox's voice_us.bns has XL's lines);
//   Fu Xi and Nu Wa, who have none in XL, say the words of their unused voice clips (added for flavour)
// - XL's gauge cue (XL 0x1CF6F4 / 0x1CED84 / 0x1CEF5C; side-session-notes xl_warrior_gauge.md): while player 1 holds
//   the token with a full gauge and the warrior alive, a counter runs; the full gauge pulses yellow <-> yellow-green
//   (frames 1-19), dims with a blue lightning flash over it (20-39, once), then pulses yellow <-> green as long as it
//   holds. The lightning is XL's (LINKDAT2 2040 with the HUD palette 0x4B: tools/xl/make_gauge_lightning.py).
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
}
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/own_pictures.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t PackGeneration();   // src/game/lang_german.cpp
// Mods window (src/game/mods.cpp): any unlocked officer as Free Mode's Warrior bodyguard
bool g_any_warrior = false;
bool& AnyWarrior() { return g_any_warrior; }
// Mods window: more ways to the warrior's joint Musou than the 100 K.O.s (WarriorCharged below)
bool g_warrior_joint = false;
bool& WarriorJoint() { return g_warrior_joint; }
void GuardGainsSaved();                                                // guard_level.cpp: what bodyguards gained, into the records
void GuardGainsForget();
void FourViewsKosSaved();                                              // four_views.cpp: the bodyguards' K.O.s
void FourViewsKosStart(bool resumed);
void GuardMapSaved();                                                  // guard_map.cpp: where the bodyguards were
void GuardMapStart(bool resumed);
void JoinSaved();                                                      // guard_join.cpp: who joined at the character select
void JoinStart(bool resumed);
bool JoinParty();
uint32_t GuardNpc(uint32_t p);                                         // guard_npc.cpp: the NPC player p's is, 0 none
bool GuardSteered(uint32_t unit);                                      // guard_players.cpp: a person plays it
bool GuardPresses(X86Context& ctx, uint32_t unit, uint32_t buttons);   // ... and has just pressed one of them
bool GuardBarsDrawn();   // four_views.cpp: the bars being drawn in the player's place are a bodyguard's
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;   // +0x74 bodyguard type (1 warrior), +0x75 officer
constexpr uint32_t kCharRows = 0x238778, kCharRowSize = 15;   // byte 0: the character's name index
constexpr uint32_t kFlags = 0x3E4BC4, kFlagsSet = 0x3E4BB8, kFlagsClear = 0x3E4BBC;
constexpr uint32_t kTwoPlayers = 0x400, kReady = 0x8000, kBusy = 0x31800;
constexpr uint32_t kMode = 0x411928;             // game mode (7 Free Mode, 9 versus)
constexpr uint32_t kControls = 0x5428B8, kControlSize = 0x60;   // the battle's players
constexpr uint32_t kP1Unit = 0x5428DC;           // a player's +0x24: its unit
constexpr uint32_t kCameras = 0x266720, kCameraSize = 0x270;
constexpr uint32_t kGroups = 0x3743C8;           // unit groups: group 0 = player 1's squad, +0xD84 its first follower
constexpr uint32_t kResetWord = 0xB0310;         // (unit): a player's word +0x5C back to -1 (the ready change)
constexpr uint32_t kMaxDistance = 0x1D2048, kMaxHeight = 0x1D2DC0;   // floats: 300.0, 100.0
constexpr uint16_t kMusouA9 = 0xA9, kMusouAD = 0xAD;

bool g_token[2] = {};   // XL info+0x28: a Double Musou earned by 100 K.O.s (the mod: or a full-Musou pickup)
bool g_fresh[2] = {};   // the warrior was just set up: the mod empties its gauge at the battle's first ready check

enum : uint32_t { kBoth = 1 };                                  // the pairs that are ready: players 1 and 2,
constexpr uint32_t With(uint32_t p) { return 2u << p; }         // player p and its warrior
uint32_t g_pairs = 0;
struct Pair {   // the one whose Double Musou it is, from its start until it is over
    uint32_t starter = 0, partner = 0;
    uint32_t p = 0;          // its player (players 1 and 2: 0)
    bool warrior = false;    // one of them is p's warrior
    bool press = false;      // the warrior as partner: its Musou pressed this frame
} g_pair;
bool g_active[2] = {}, g_two = false;   // as of the last ready check, for the displays

bool Two() { return (R32(kFlags) & kTwoPlayers) != 0; }
uint32_t Player(uint32_t p) { return R32(kP1Unit + p * kControlSize); }
// player p's warrior can be its partner: a one-player battle with XL's Warrior bodyguard, or the Xbox's own when XL's
// bodyguard system is off (with it on, +0x74 can be a leftover of a saved choice), which earns it only with the mod
// (Dw3XlWarriorKo, WarriorCharged); a battle of two with the Xbox's own and the mod
bool Active(uint32_t p) {
    if (p > 1 || G<uint8_t>(kPlayers + p * kPlayerSize + 0x74) != 1) return false;
    if (Two()) return dw3::g_warrior_joint && !dw3::xlbg::System() && G<uint16_t>(kMode) != 9;
    return p == 0 && (dw3::xlbg::WarriorMode() || !dw3::xlbg::System());
}
// the warrior: the player's squad's first follower, alive (0 none)
uint32_t Warrior(uint32_t p) {
    uint32_t groups = R32(kGroups);
    uint32_t w = groups ? R32(groups + 0xD84 + p * 0x30) : 0;
    if (!w || G<uint8_t>(w + 0x242) != 1 || G<uint8_t>(w + 0x24A)) return 0;
    return w;
}
bool InMusou(uint32_t unit) {
    uint16_t st = G<uint16_t>(unit + 0x3C);
    return st == kMusouA9 || st == kMusouAD;
}
float F(uint32_t a) { return G<float>(a); }
bool FullMusou(uint32_t unit) { return G<uint16_t>(unit + 0x232) == G<uint16_t>(unit + 0x262); }

// The mod "Joint Musou with your Warrior bodyguard" (the user, 19 Dec 2026; as the Remaster): the Double Musou is also
// earned by picking up an item that fills the Musou gauge (code 0x11, or 0x12 with the life too; one token, as the 100
// K.O.s'), by the Imperial Seal while it lasts (the unit's state +0x1A8 bit 0x10, 600 frames), and by the warrior's own
// gauge filling up in the fight. The game starts the Warrior bodyguard with a full gauge, so the mod starts it empty,
// as the player's. A warrior in the air, knocked down, rising or mounted does not join, and player 1's own musou starts
// at once (the base game would wait up to 125 frames for a partner in the air).
bool SealOn(uint32_t unit) { return unit && (R32(unit + 0x1A8) & 0x10); }
bool WarriorCharged(uint32_t p, uint32_t w) {
    if (g_token[p]) return true;
    return dw3::g_warrior_joint && (SealOn(Player(p)) || (w && FullMusou(w)));
}
bool WarriorDown(uint32_t w) {
    if (!dw3::g_warrior_joint || InMusou(w)) return false;
    uint16_t st = G<uint16_t>(w + 0x3C);   // +0x24: the state's flags (0x20 in the air, 0x40 lying, 0x08000000 mounted)
    return (R32(R32(w + 0x24)) & 0x08000060) || (st >= 0x6D && st <= 0x6F) || (st >= 0x7A && st <= 0x7D);
}

// ---- the pick ----
constexpr uint32_t kStageSlots = 0x238248;       // slot = [map * 3 + side]
constexpr uint32_t kUnlocked = 0x264B98;         // + character: unlocked for the character select
constexpr uint32_t kSlotPads = 0x3A5CEC;         // the character select's pad per slot (4: none)
constexpr uint32_t kCostume = 0x3ADE98;          // the confirm's costume flag per slot (1: the alt costume button)
constexpr uint32_t kExcluded = 0x372A3C;         // P1's saved officer bodyguard, kept out of slot 2's list
constexpr uint8_t kNone = 0x29;

constexpr uint64_t kWarriorMask[98] = {   // XL SLUS_206.17 0x2CCC20, by XL slot; bit c = character c may be picked
    0x0008820C80EULL,   //  0 map 0 side 0 (orig)
    0x0008020C80EULL,   //  1 map 0 side 1 (orig)
    0x0008042120EULL,   //  2 map 1 side 0 (orig)
    0x0008004C80EULL,   //  3 map 1 side 1 (orig)
    0x1DE7FFF7FFFULL,   //  4 map 2 side 0 (orig)
    0x1FFFFFFFFFFULL,   //  5 map 2 side 1 (orig)
    0x1FFAFBFF7CFULL,   //  6 map 3 side 0 (orig)
    0x1FFFFFFFFFFULL,   //  7 map 3 side 1 (orig)
    0x19E7FFFFEBFULL,   //  8 map 4 side 0 (orig)
    0x1FFFFFFFEFFULL,   //  9 map 4 side 1 (orig)
    0x0003064402CULL,   // 10 map 5 side 0 (orig)
    0x0001060082EULL,   // 11 map 5 side 1 (orig)
    0x1FFFFFFFFFDULL,   // 12 map 6 side 0 (orig)
    0x1FFFFFFFFF7ULL,   // 13 map 6 side 1 (orig)
    0x00030600C2FULL,   // 14 map 7 side 0 (orig)
    0x0003060442FULL,   // 15 map 7 side 1 (orig)
    0x00012600928ULL,   // 16 map 8 side 0 (orig)
    0x00093210149ULL,   // 17 map 8 side 1 (orig)
    0x00012600909ULL,   // 18 map 8 side 2 (orig)
    0x1FBFFFFBFFEULL,   // 19 map 9 side 0 (orig)
    0x1FFFFFFFFFFULL,   // 20 map 9 side 1 (orig)
    0x1FFFFF7FFFFULL,   // 21 map 10 side 0 (orig)
    0x1FFEFDFF7DFULL,   // 22 map 10 side 1 (orig)
    0x000130101A8ULL,   // 23 map 11 side 0 (orig)
    0x000514008A8ULL,   // 24 map 11 side 1 (orig)
    0x1FFFFFFFFFDULL,   // 25 map 12 side 0 (orig)
    0x1FFEC7FFF7FULL,   // 26 map 12 side 1 (orig)
    0x1FFEC7FFF7FULL,   // 27 map 12 side 2 (orig)
    0x1FFFFEFBFFAULL,   // 28 map 13 side 0 (orig)
    0x1FFDFDFF7FFULL,   // 29 map 13 side 1 (orig)
    0x00203192081ULL,   // 30 map 14 side 0 (orig)
    0x00203186401ULL,   // 31 map 14 side 1 (orig)
    0x01800080005ULL,   // 32 map 15 side 0 (orig)
    0x05803002000ULL,   // 33 map 15 side 1 (orig)
    0x00000080405ULL,   // 34 map 15 side 2 (orig)
    0x1FDFBF7FDFEULL,   // 35 map 16 side 0 (orig)
    0x1FF9F7FFFFFULL,   // 36 map 16 side 1 (orig)
    0x1FF8F7FFFDFULL,   // 37 map 17 side 0 (orig)
    0x19FFFFEDF7FULL,   // 38 map 17 side 1 (orig)
    0x000434120A0ULL,   // 39 map 18 side 0 (orig)
    0x00070C02020ULL,   // 40 map 18 side 1 (orig)
    0x00050D00024ULL,   // 41 map 19 side 0 (orig)
    0x00254400424ULL,   // 42 map 19 side 1 (orig)
    0x00000000000ULL,   // 43 map 20 side 0 (orig)
    0x00000000000ULL,   // 44 map 21 side 0 (orig)
    0x00000000000ULL,   // 45 map 22 side 0 (orig)
    0x00000000000ULL,   // 46 -
    0x00000000000ULL,   // 47 -
    0x00000000000ULL,   // 48 -
    0x00000000000ULL,   // 49 -
    0x00000000000ULL,   // 50 -
    0x00000000000ULL,   // 51 -
    0x00000000000ULL,   // 52 -
    0x00000000000ULL,   // 53 -
    0x00000000000ULL,   // 54 -
    0x00000000000ULL,   // 55 -
    0x1FFF7FFFFFFULL,   // 56 map 0 xside 0 (Xtreme)
    0x1E7FFFFFFFFULL,   // 57 map 0 xside 1 (Xtreme)
    0x1FFFFBDEDFFULL,   // 58 map 1 xside 0 (Xtreme)
    0x1FFFFFB37F1ULL,   // 59 map 1 xside 1 (Xtreme)
    0x1E7FFFFFFFFULL,   // 60 map 1 xside 2 (Xtreme)
    0x1FFF7FFFFFFULL,   // 61 map 2 xside 0 (Xtreme)
    0x1FFFFBDEDFFULL,   // 62 map 3 xside 0 (Xtreme)
    0x1E7FFFFFFFFULL,   // 63 map 4 xside 0 (Xtreme)
    0x1FFFFBDEDFFULL,   // 64 map 5 xside 0 (Xtreme)
    0x1FFDFFBBFFBULL,   // 65 map 5 xside 1 (Xtreme)
    0x1FFFFFFEFFFULL,   // 66 map 6 xside 0 (Xtreme)
    0x1FFFFFFFDFFULL,   // 67 map 6 xside 1 (Xtreme)
    0x1FFFFBDEDFFULL,   // 68 map 7 xside 0 (Xtreme)
    0x1FFDFFBFFFFULL,   // 69 map 7 xside 1 (Xtreme)
    0x1FFF7FFFFFFULL,   // 70 map 7 xside 2 (Xtreme)
    0x1E7FFFFFFFFULL,   // 71 map 7 xside 3 (Xtreme)
    0x1FFFFBFEDFFULL,   // 72 map 8 xside 0 (Xtreme)
    0x1FFFFFDFFFFULL,   // 73 map 8 xside 1 (Xtreme)
    0x1FFF7FFFFFFULL,   // 74 map 8 xside 2 (Xtreme)
    0x1E7FFFFFFFFULL,   // 75 map 8 xside 3 (Xtreme)
    0x1E7FFFFFFFFULL,   // 76 map 9 xside 0 (Xtreme)
    0x1FFFFBDFFFFULL,   // 77 map 10 xside 0 (Xtreme)
    0x1FFFFBDEDFFULL,   // 78 map 11 xside 0 (Xtreme)
    0x1FFDFFBFFFFULL,   // 79 map 11 xside 1 (Xtreme)
    0x1E7FFFFFFFFULL,   // 80 map 11 xside 2 (Xtreme)
    0x1FFDFFBFFFFULL,   // 81 map 12 xside 0 (Xtreme)
    0x1FFFFBDEDFFULL,   // 82 map 13 xside 0 (Xtreme)
    0x1FFFFBFEDFFULL,   // 83 map 14 xside 0 (Xtreme)
    0x1FFF7FFFFFFULL,   // 84 map 14 xside 1 (Xtreme)
    0x1E7FFFFFFFFULL,   // 85 map 14 xside 2 (Xtreme)
    0x1FFF7FFFFFFULL,   // 86 map 15 xside 0 (Xtreme)
    0x1E7FFFFFFFFULL,   // 87 map 15 xside 1 (Xtreme)
    0x1FF9FFBFFFFULL,   // 88 map 16 xside 0 (Xtreme)
    0x1E7FFFFFFFFULL,   // 89 map 17 xside 0 (Xtreme)
    0x1FFFFBFEDFFULL,   // 90 map 18 xside 0 (Xtreme)
    0x1E7FFFFFFFFULL,   // 91 map 18 xside 1 (Xtreme)
    0x1E7FFFFFFFFULL,   // 92 map 18 xside 2 (Xtreme)
    0x1FFFFFDFFFFULL,   // 93 map 19 xside 0 (Xtreme)
    0x1FFDFFBFFFFULL,   // 94 map 19 xside 1 (Xtreme)
    0x1FFF7FFFFFFULL,   // 95 map 20 xside 0 (Xtreme)
    0x1FFFFFDFFFFULL,   // 96 map 21 xside 0 (Xtreme)
    0x1EFFFFFFFFFULL,   // 97 map 22 xside 0 (Xtreme)
};

struct Pick {
    uint32_t map = 0, side = 0;   // the Free Mode stage (the loop's locals)
    bool on = false;              // slot 2's list is the warrior's
    uint64_t mask = 0;
    uint32_t saved_pad = 0;
    bool pad_saved = false;
    uint8_t officer = kNone, alt = 0;
} g_pick;

bool PickMode() { return dw3::xlbg::WarriorMode() && G<uint16_t>(kMode) == 7; }

bool g_battle = false;   // this Free Mode battle's player 1 has XL's warrior (picked, or continued from an interim save)
// the last interim save's warrior (xl_items.bin, "XLWR"): player 1's character, officer and costume flag then
struct Saved {
    bool on = false;
    uint8_t character = 0, officer = kNone, alt = 0;
} g_saved;
}  // namespace

uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp

// [[hook]] at 0x13346, the unit init's Warrior bodyguard branch (esi the unit, edi = player * 0x78, +0x251 set to
// "Bodyguard" at 0x13277): XL's Warrior bodyguard shows the officer's own name
void Dw3XlWarriorName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (const uint32_t p = ctx.edi / kPlayerSize; p < 2) g_token[p] = false, g_fresh[p] = true;   // a new battle: none earned yet
    if (!dw3::xlbg::WarriorMode() || ctx.edi != 0) return;   // player 1 only, as XL
    uint8_t officer = G<uint8_t>(kPlayers + 0x75);
    if (officer >= 0x29) return;
    G<uint8_t>(ctx.esi + 0x251) = G<uint8_t>(kCharRows + kCharRowSize * officer);
}

// [[hook]] at 0x89312 in a player's Name/Life labels (0x89140; edi the player, edx a unit with the player's name; on_true
// 0x89325 goes on to its label): the game leaves out the player by name and side, which is his own officer as bodyguard
// too. His label is drawn like any other (the player's own unit: 0x5428D8 + 0x60 * player)
bool Dw3XlWarriorOwnLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.edi < 2 && ctx.edx != R32(0x5428D8 + 0x60 * ctx.edi) && G<uint8_t>(ctx.edx + 0x242) == 1;
}

// [[hook]] at 0xD6793, a player's K.O. count stored (edx = player * 0x78, eax the count, 9999 at most): every 100th
// gives the warrior Double Musou's token (XL 0x1CB47C)
void Dw3XlWarriorKo(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t p = ctx.edx / kPlayerSize;
    if (p < 2 && ctx.eax % 100 == 0 && Active(p) && (dw3::xlbg::WarriorMode() || dw3::g_warrior_joint)) {
        g_token[p] = true;
        LOGI("xl warrior: %u K.O.s, a Double Musou earned (player %u)", ctx.eax, p + 1);
    }
}

// [[hook]] at 0x79850, an item's pickup (0x797F0) just applied (esi = its code, edi = the unit): the mod's token for a
// full-Musou item taken by a player
void Dw3WarriorJointPickup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_warrior_joint || ctx.esi < 0x11 || ctx.esi > 0x15 || ctx.esi == 0x13 || ctx.esi == 0x14) return;
    if (!ctx.edi) return;
    uint32_t p = ctx.edi == Player(1) && Two() ? 1 : 0;
    if (G<uint8_t>(ctx.edi + 0x242) != 0) {   // or by a warrior somebody plays
        if (!dw3::GuardSteered(ctx.edi)) return;
        for (p = 0; p < 2 && (!Active(p) || Warrior(p) != ctx.edi); p++) {}
        if (p == 2) return;
        if (const uint32_t u = Player(p); u && !G<uint8_t>(u + 0x24A)) G<uint16_t>(u + 0x232) = G<uint16_t>(u + 0x262);
    }
    if (!Active(p)) return;
    if (ctx.esi != 0x15) g_token[p] = true;
    if (uint32_t w = Warrior(p)) G<uint16_t>(w + 0x232) = G<uint16_t>(w + 0x262);   // the warrior's gauge fills with it
    LOGI("xl warrior: pickup %X, %s", ctx.esi, ctx.esi == 0x15 ? "the Imperial Seal: Double Musou while it lasts"
                                                             : "Musou filled: a Double Musou earned");
}

namespace {
// a player who can do a Double Musou: standing, not mounted, the gauge full
bool PlayerFull(uint32_t u) {
    return u && !G<uint8_t>(u + 0x24A) && !(R32(R32(u + 0x24)) & 0x08000000) && FullMusou(u);
}
float Apart(uint32_t a, uint32_t b) {
    float dx = F(a + 0x160) - F(b + 0x160), dz = F(a + 0x168) - F(b + 0x168);
    return std::sqrt(dx * dx + dz * dz);
}
bool Near(uint32_t a, uint32_t b) {
    return Apart(a, b) < F(kMaxDistance) && std::fabs(F(a + 0x190) - F(b + 0x190)) < F(kMaxHeight);
}
// the pairs `p` can start one in now; the flag follows them at the frame's end
uint32_t PairsOf(uint32_t p) { return R32(kFlags) & kReady ? g_pairs & (kBoth | With(p)) : 0; }
}  // namespace

// [[hook]] at 0xB0A9B in the Double Musou ready check (0xB0A70; ecx = the flags, ZF: not two players; on_true 0xB0BC7,
// its end): in a battle with a warrior who can be a partner, XL's check (XL 0x1D4C68) for each, and the game's for
// players 1 and 2
bool Dw3XlWarriorReady(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t flags = R32(kFlags);
    if (!(flags & 0x30000)) g_pair = {};
    g_two = Two();
    for (uint32_t p = 0; p < 2; p++) g_active[p] = Active(p) && Player(p);
    if (!g_active[0] && !g_active[1]) {
        g_pairs = 0;
        return false;
    }
    if (!Player(0)) return true;
    uint32_t pairs = g_pairs;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t p1 = Player(p), w = g_active[p] ? Warrior(p) : 0;
        if (g_fresh[p] && w) {   // K.O.s already: an interim save's battle continued, its gauge as it was
            g_fresh[p] = false;
            if (dw3::g_warrior_joint && R32(kPlayers + p * kPlayerSize + 0x24) == 0) G<uint16_t>(w + 0x232) = 0;
        }
        // either unit in its musou or a cut-in under way: it stays as it is (the game's own check leaves it so, and the
        // trigger 0x8B590 reads it as the musou starts)
        if (!g_active[p]) pairs &= ~With(p);
        if (!g_active[p] || (w && InMusou(w)) || InMusou(p1) || (flags & kBusy)) continue;
        // the Seal keeps the warrior's gauge full as the player's (0x6A381), but for its own musou under way (above)
        if (dw3::g_warrior_joint && w && SealOn(p1)) G<uint16_t>(w + 0x232) = G<uint16_t>(w + 0x262);
        pairs &= ~With(p);
        if (w && WarriorCharged(p, w) && !WarriorDown(w) && PlayerFull(p1) && Near(p1, w)) {
            pairs |= With(p);
        } else if (WarriorCharged(p, w)) {   // why not ready, now and then (the test log)
            static uint32_t n = 0;
            if (n++ % 300 == 0) {
                uint32_t groups = R32(kGroups), raw = groups ? R32(groups + 0xD84 + p * 0x30) : 0;
                LOGI("xl warrior: player %u not ready: follower %08X (class %u dead %u state %X) state %X musou %u/%u flags %08X",
                     p + 1, raw, raw ? G<uint8_t>(raw + 0x242) : 0, raw ? G<uint8_t>(raw + 0x24A) : 0,
                     raw ? G<uint16_t>(raw + 0x3C) : 0, G<uint16_t>(p1 + 0x3C), G<uint16_t>(p1 + 0x232),
                     G<uint16_t>(p1 + 0x262), flags);
            }
        }
    }
    if (flags & kBusy) return true;
    const uint32_t a = Player(0), b = g_two ? Player(1) : 0;
    if (!b) pairs &= ~kBoth;
    else if (!InMusou(a) && !InMusou(b))
        pairs = (pairs & ~kBoth) |
                (G<uint8_t>(a + 0x244) == G<uint8_t>(b + 0x244) && PlayerFull(a) && PlayerFull(b) && Near(a, b) ? kBoth : 0);
    const uint32_t changed = pairs ^ g_pairs;
    g_pairs = pairs;
    for (uint32_t p = 0; p < 2; p++) {
        if (changed & (kBoth | With(p)) && Player(p)) CallGuest(ctx, kResetWord, {Player(p)});
        if (changed & With(p))
            LOGI("xl warrior: player %u's Double Musou %s%s", p + 1, pairs & With(p) ? "ready" : "no longer ready",
                 !(pairs & With(p)) ? "" : SealOn(Player(p)) && dw3::g_warrior_joint ? " (Imperial Seal)" : g_token[p] ? " (earned)" : " (its gauge full)");
    }
    if (((flags & kReady) != 0) != (pairs != 0)) {
        const uint32_t to = pairs ? kFlagsSet : kFlagsClear;
        W32(to, R32(to) | kReady);
    }
    return true;
}

namespace dw3 {
// a player's unit whose Musou starts is about to wait for a partner (mods.cpp, true_musou_camera.cpp)
bool JointWaits(uint32_t unit) {
    if (!g_active[0] && !g_active[1]) return (R32(kFlags) & kReady) != 0;
    return PairsOf(g_two && unit == Player(1) ? 1 : 0) != 0;
}
}  // namespace dw3

// [[hook]] at 0x8B646, player edi's musou (unit ebx) at its start frame, before the ready flag makes the battle wait for
// the partner (0x10000): with whom, the nearer one. on_true 0x8B803: with nobody, the flag is another pair's
bool Dw3JointStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((!g_active[0] && !g_active[1]) || ctx.edi > 1) return false;
    const uint32_t p = ctx.edi, pairs = PairsOf(p), w = pairs & With(p) ? Warrior(p) : 0;
    const uint32_t other = pairs & kBoth ? Player(p ^ 1) : 0;
    g_pairs &= ~(kBoth | With(p));   // the player is busy now
    if (!w && !other) return true;
    if (w && (!other || Apart(ctx.ebx, w) <= Apart(ctx.ebx, other))) {
        g_pair = {ctx.ebx, w, p, true};
    } else {
        g_pair = {ctx.ebx, other, 0, false};
        g_pairs = 0;
    }
    LOGI("xl warrior: player %u starts a Double Musou with %s %08X%s", p + 1, g_pair.warrior ? "the warrior" : "the other player",
         g_pair.partner, g_pair.warrior && dw3::GuardSteered(w) ? " (played, has to press Musou)" : "");
    return false;
}

// [[hook]] at 0x8B67B, anyone else's musou (unit ebx) at its start frame: a warrior's that a person plays has the battle
// wait for its player, as the player's own does (0x8B63F, 0x8B646)
void Dw3JointStartGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_active[0] && !g_active[1]) return;
    for (uint32_t p = 0; p < 2; p++) {
        if (!g_active[p] || Warrior(p) != ctx.ebx || !(PairsOf(p) & With(p)) || !dw3::GuardSteered(ctx.ebx)) continue;
        g_pairs &= ~(kBoth | With(p));
        g_pair = {ctx.ebx, Player(p), p, true};
        W32(kFlagsSet, R32(kFlagsSet) | 0x10000 | (0x2000u << p));
        W32(kFlagsClear, R32(kFlagsClear) | kReady);
        LOGI("xl warrior: player %u's warrior %08X starts a Double Musou, the player has to press Musou", p + 1, ctx.ebx);
    }
}

// [[hook]] at 0x709C1 in the partner's wait (0x70990; edi = the partner, 1 = player 2; on_true 0x709DC, past its pad
// read): a warrior as the partner, its gauge filled and its musou pressed (XL 0x147BC0) or its own controller read
bool Dw3XlWarriorPartner(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_pair.partner) return false;
    const uint32_t w = g_pair.partner;
    if (!g_pair.warrior || w == Player(g_pair.p)) {   // a player: the game reads its pad
        ctx.edi = g_two && w == Player(1) ? 1 : 0;
        return false;
    }
    ctx.edi = g_two ? g_pair.p : 1;
    ctx.esi = w;
    g_pair.press = false;
    if (Warrior(g_pair.p) != w || WarriorDown(w)) {   // no Double Musou (the wait ends this frame), the player's own goes on
        W32(kFlagsClear, R32(kFlagsClear) | 0x10000);
        ctx.esi = g_pair.starter;
        return true;
    }
    g_pair.press = !dw3::GuardSteered(w) || dw3::GuardPresses(ctx, w, 4);
    if (g_pair.press) G<uint16_t>(w + 0x232) = G<uint16_t>(w + 0x262);
    return true;
}

// [[hook]] at 0x709FA in the partner's wait, its test of the partner's musou press (esi; the units' frame 0xDFC30..
// 0xB02E0 ran since 0x709C1 and clears the press): the warrior's musou pressed for it, as XL right before its test
void Dw3XlWarriorPress(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_pair.warrior || ctx.esi != g_pair.partner || ctx.esi == Player(g_pair.p)) return;
    uint8_t& buttons = G<uint8_t>(ctx.esi + 0x1A4);
    buttons = uint8_t(g_pair.press ? buttons | 4 : buttons & ~4);
}

// [[hook]] at 0x70A55 in the partner's wait, player 2's unit ecx and player 1's edx (the midpoint): the pair
void Dw3XlWarriorMid(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pair.partner) ctx.ecx = g_pair.partner, ctx.edx = g_pair.starter;
}

namespace {
uint8_t g_cut_camera[kCameraSize];   // player 1's camera with the cut-in's move, until the cut-in's first frame
bool g_cut_waits = false;
}  // namespace

// [[hook]] at 0x70AED, the wait's last frame: player 1's camera just put on its pile and given the cut-in's move (0xE1F00:
// +0xB0 its frames, +0x34 its height). For player 2's pair it stays player 1's while its screen is still drawn
void Dw3JointCamera(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    constexpr uint32_t kPile = 0x598B40, kPiled = 0x599FE0;   // 4 a camera; how many
    const uint32_t n = R32(kPiled);
    g_cut_waits = g_pair.partner && g_pair.p != 0 && n >= 1 && n <= 4;
    if (!g_cut_waits) return;
    std::memcpy(g_cut_camera, ::kernel::HostPtr(kCameras), kCameraSize);
    std::memcpy(::kernel::HostPtr(kCameras), ::kernel::HostPtr(kPile + (n - 1) * kCameraSize), kCameraSize);
}

// [[hook]] at 0x70B4F in the cut-in (0x70B20), player 1's control struct [esp] for its camera's follow (0xAFE80): the
// pair's player's, on player 1's camera, which starts where that player's is. The move ends with the cut-in's last frame,
// after its picture's matrices are made, and the game takes player 1's own back (0xE3039)
void Dw3JointFollow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_pair.partner || g_pair.p == 0) return;
    if (g_cut_waits) {
        g_cut_waits = false;
        std::memcpy(::kernel::HostPtr(kCameras), g_cut_camera, kCameraSize);
        const uint32_t from = kCameras + g_pair.p * kCameraSize, height = R32(kCameras + 0x34);
        for (uint32_t o = 0x20; o < 0x70; o += 4)   // angles, eye, and the last frame's
            if (o < 0x40 || o >= 0x50) W32(kCameras + o, R32(from + o));
        W32(kCameras + 0x34, height);
    }
    static uint32_t control = 0;
    if (!control && !(control = mem::AllocSystem(kControlSize, 16))) return;
    std::memcpy(::kernel::HostPtr(control), ::kernel::HostPtr(kControls + g_pair.p * kControlSize), kControlSize);
    W32(control, 0);
    W32(ctx.esp, control);
}

// [[hook]] at 0x70B9A in the cut-in, player 2's unit eax and player 1's ecx (the midpoint): the pair
void Dw3XlWarriorCutMid(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pair.partner) ctx.eax = g_pair.partner, ctx.ecx = g_pair.starter;
}

// [[hook]] at 0x70C06, player 1's unit edx, whose the blast is, and 0x70C9C, where the sound comes from: the pair's player
void Dw3JointPlayer(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pair.partner) ctx.edx = Player(g_pair.p);
}

// [[hook]] at 0x70C43 in the cut-in, player 1's unit edx given the joint musou (+0x3E = 0xB6): the one who started
void Dw3JointStarter(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pair.partner) ctx.edx = g_pair.starter;
}

// [[hook]] at 0x70C54 in the cut-in, ecx = player 2's unit given it too: the partner; a warrior's musou held (XL
// 0x147980), the token used (the Seal's do not use it up)
void Dw3XlWarriorCut(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_pair.partner) return;
    ctx.ecx = g_pair.partner;
    if (!g_pair.warrior) return;
    const uint32_t w = g_pair.starter == Player(g_pair.p) ? g_pair.partner : g_pair.starter;
    G<uint8_t>(w + 0x1A4) = 4;
    if (!dw3::g_warrior_joint || !SealOn(Player(g_pair.p))) g_token[g_pair.p] = false;
    LOGI("xl warrior: Double Musou of player %u and the warrior %08X", g_pair.p + 1, w);
}

// ---- the pick ----

// [[hook]] at 0x7EAA0, the drop-in listen's switch (arg: 1 listen for player 2's START): off with a Warrior bodyguard,
// so nobody joins and the character select goes on to the second slot after player 1's (0x382B9)
void Dw3XlWarriorNoJoin(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (PickMode()) W32(ctx.esp + 4, 0);
}

// [[hook]] at 0x85BFA, Free Mode's character select about to run: the stage (map [esp + 0x10], side [esp + 0xC])
void Dw3XlWarriorStage(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_pick.map = R32(ctx.esp + 0x10);
    g_pick.side = R32(ctx.esp + 0xC);
}

// [[hook]] at 0x381DE, the character select opening a slot (esi: 0 player 1, 1 player 2; ebx the mode; 0x371BEC
// player 1's pick): slot 2 as XL's warrior pick, with player 1's pad and XL's officers for the battle
void Dw3XlWarriorSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_pick.on = false;
    if (ctx.esi != 1 || ctx.ebx != 7 || !PickMode()) return;
    W32(kExcluded, kNone);   // XL leaves out player 1's own character only
    uint32_t slot = G<uint8_t>(kStageSlots + 3 * g_pick.map + g_pick.side);
    uint32_t xl = XlSlotOf(slot);
    uint64_t mask = xl < std::size(kWarriorMask) ? kWarriorMask[xl] : 0;
    uint32_t own = R32(0x371BEC);
    int count = 0;
    for (uint32_t c = 0; c < kNone; c++)
        if (G<uint8_t>(kUnlocked + c) && c != own && (mask >> c & 1)) count++;
    if (!count) mask = (1ull << kNone) - 1;   // none of XL's officers unlocked (or a battle XL has none for): any
    if (dw3::g_any_warrior) mask = (1ull << kNone) - 1;   // the mod: player 1's own too (Dw3AnyWarriorOwn)
    g_pick.mask = mask;
    g_pick.on = true;
    if (!g_pick.pad_saved) {
        g_pick.saved_pad = R32(kSlotPads + 4);
        g_pick.pad_saved = true;
    }
    W32(kSlotPads + 4, R32(kSlotPads));
    LOGI("xl warrior: pick for slot %u (XL slot %u), %d of XL's officers unlocked%s", slot, xl, count,
         dw3::g_any_warrior ? " (mod: any officer)" : "");
}

// The mod "Any officer as Warrior bodyguard" (the user, 19 Dec 2026). XL's masks leave out the officers on the player's
// side of the battle; in the base game's big battles they allow only officers already in it (the PS2's memory: each
// one's an officer model less). Neither is needed here: the stage rosters (all of them counted) need at most 22 of the
// model list's 26 entries and 18 of the motion list's 22 before the player and the warrior, and a guard is not found
// by the events or the defeat conditions, which go by roster record.
// [[hook]] at 0x36DAA, the list's test for player 1's own officer (esi the officer; on_true 0x36DB3 past it): the
// warrior pick takes him too. The unit set-up gives such a guard the colour the player does not wear (0x1371A)
bool Dw3AnyWarriorOwn(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_pick.on && ctx.edi == 7 && dw3::g_any_warrior;
}

// [[hook]] at 0x21B74, may officer esi be a player's bodyguard ([esp + 8] the player; unlocked: eax != 0; on_true
// 0x21B72 returns it), before the test that no player plays him (nor has him as bodyguard): the Preparation (0x2EFA2)
// turns a refused Warrior into normal guards, the Xbox's bodyguard page leaves him out. Free Mode only, so one saved
// with the character this way is turned back to normal guards in the other modes, or with the mod off. XL's warrior
// once picked stays, whatever the switch says since
bool Dw3AnyWarriorAllowed(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (G<uint16_t>(kMode) != 7) return false;
    return dw3::g_any_warrior || (g_battle && PickMode() && R32(ctx.esp + 8) == 0 && ctx.esi == g_pick.officer);
}

// [[hook]] at 0x36D0F, the slot's list built (eax: character esi unlocked, edi the mode): the warrior pick takes XL's
// officers only
void Dw3XlWarriorListed(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_pick.on && ctx.edi == 7 && ctx.esi < 64 && !(g_pick.mask >> ctx.esi & 1)) ctx.eax = 0;
}

// [[hook]] at 0x382E7, the character select over: slot 2's pad back
void Dw3XlWarriorSelectDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (g_pick.pad_saved) W32(kSlotPads + 4, g_pick.saved_pad);
    g_pick.pad_saved = false;
    g_pick.on = false;
}

// [[hook]] at 0x85C30, Free Mode's picks before the players are set up (0x86C30; player 1 [esp + 0xC], player 2
// [esp + 8]): the second pick is the warrior, no player 2
void Dw3XlWarriorPicked(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_pick.officer = kNone;
    g_battle = false;
    if (!PickMode()) return;
    uint32_t c1 = R32(ctx.esp + 8);
    if (c1 >= kNone) return;
    g_pick.officer = uint8_t(c1);
    g_pick.alt = uint8_t(R32(kCostume + 4) & 7);   // 0, 1 alternate colour, 2 to 4 special (src/game/xl_costume_select.cpp)
    W32(ctx.esp + 8, kNone);
    W32(kCostume + 4, 0);
}

// [[hook]] at 0x85C41, the players set up (0x86C30 returned): player 1's Warrior bodyguard fields
void Dw3XlWarriorSetup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!PickMode() || g_pick.officer >= kNone) return;
    G<uint8_t>(kPlayers + 0x74) = 1;
    G<uint8_t>(kPlayers + 0x75) = g_pick.officer;
    G<uint8_t>(kPlayers + 0x77) = g_pick.alt;
    G<uint8_t>(kPlayers + 0x72) = 2;   // the player and the warrior (as 0x86A90 for a saved Warrior bodyguard)
    g_battle = true;
    LOGI("xl warrior: officer %u%s", g_pick.officer, g_pick.alt ? " (alt costume)" : "");
}

// [[hook]] at 0xBAC29, the battle's end writing a player's fields into the character record (edi = P + 4, esi the
// record; on_true 0xBAC32 skips its bodyguard type, officer and costume): the Warrior bodyguard is for the battle only
bool Dw3XlWarriorKeepRecord(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_battle && ctx.edi == kPlayers + 4 && G<uint8_t>(kPlayers + 0x74) == 1;
}

// [[hook]] at 0x36C94, the character select's bank converting picture esi (0xD8B50(file, place, &next, id, 1) on the
// stack; ebp the select's mode): with the warrior pick, XL's slot labels for picture 1 (same size and format; every
// select converts the bank again)
void Dw3XlWarriorLabelPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi != 1 || ctx.ebp != 7 || !PickMode()) return;
    static uint32_t file = 0, seen = ~0u;
    if (seen != dw3::PackGeneration()) seen = dw3::PackGeneration(), file = [] {
        std::ifstream f(dw3::XlRunanFile("select_label.tm2"), std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4) != 0) {
            LOGW("xl warrior: select_label.tm2 missing, slot 2 keeps the Xbox's label");
            return uint32_t(0);
        }
        uint32_t g = mem::AllocSystem(uint32_t(d.size() + 16), 64);
        if (g) std::memcpy(::kernel::HostPtr(g), d.data(), d.size());
        return g;
    }();
    if (file) W32(ctx.esp, file);
}

// [[hook]] at 0x35CA7 in the slot label's draw (0x35C40; esi = its row * 56, from the slot 0x372A34; the mode
// 0x372A4C): the warrior pick's slot 2 shows XL's third row, WARRIOR BODYGUARD SELECT
void Dw3XlWarriorLabelRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (PickMode() && R32(0x372A34) == 1 && R32(0x372A4C) == 7) ctx.esi = 0x70;
}

// ---- interim saves ----

namespace dw3 {
void XlInterimSaved();   // src/game/xl_mode.cpp
}
// xl_items.bin's chunk (src/game/xl_items.cpp): "XLWR", on, character, officer, alt costume
void XlWarriorWrite(std::ostream& f) {
    uint8_t d[8] = {'X', 'L', 'W', 'R', uint8_t(g_saved.on), g_saved.character, g_saved.officer, g_saved.alt};
    f.write(reinterpret_cast<const char*>(d), sizeof(d));
}
void XlWarriorRead(std::istream& f) {
    uint8_t d[8];
    g_saved = Saved{};
    if (f.read(reinterpret_cast<char*>(d), sizeof(d)) && d[0] == 'X' && d[1] == 'L' && d[2] == 'W' && d[3] == 'R') {
        g_saved.on = d[4] != 0;
        g_saved.character = d[5], g_saved.officer = d[6], g_saved.alt = d[7];
    }
}

// [[hook]] at 0xBB994, the interim save's own case (0xBB8B0, type 0x68), before the block is copied out and
// xl_items.bin written: whether player 1's Warrior bodyguard is XL's
void Dw3XlWarriorInterimSave(X86Context& ctx, uint8_t* base) {
    dw3::XlInterimSaved();   // src/game/xl_mode.cpp: Continue resumes in this XTREME / ORIGINAL
    (void)ctx;
    (void)base;
    g_saved = Saved{};
    if (g_battle && G<uint8_t>(kPlayers + 0x74) == 1) {
        g_saved.on = true;
        g_saved.character = G<uint8_t>(kPlayers + 0x58);
        g_saved.officer = G<uint8_t>(kPlayers + 0x75);
        g_saved.alt = G<uint8_t>(kPlayers + 0x77);
    }
    if (dw3::XlInstalled()) LOGI("xl warrior: interim save%s", g_saved.on ? " with XL's warrior" : "");
    dw3::GuardGainsSaved();
    dw3::FourViewsKosSaved();
    dw3::GuardMapSaved();
    dw3::JoinSaved();
    if (!dw3::XlInstalled()) return;
    dw3::xlbg::InterimSave();   // XL's units' deployed counts and experience to come (src/game/xl_bg_battle.cpp)
}

namespace {
void WarriorContinue() {
    g_battle = false;
    if (dw3::JoinParty() || G<uint16_t>(kMode) != 7 || G<uint8_t>(kPlayers + 0x74) != 1) return;   // (player 3, who joined)
    uint8_t character = G<uint8_t>(kPlayers + 0x58), officer = G<uint8_t>(kPlayers + 0x75);
    bool ours = g_saved.on && officer == g_saved.officer && character == g_saved.character;
    // a save from before the record: a Warrior bodyguard the character's own record does not hold is XL's pick (the
    // Xbox's comes from the record, +0x20 type, +0x21 officer)
    uint32_t rec = 0x263D48 + 0x24 * character;
    if (!g_saved.on && character < kNone && (G<uint8_t>(rec + 0x20) != 1 || G<uint8_t>(rec + 0x21) != officer))
        ours = true;
    if (!ours) return;
    dw3::xlbg::SetWarriorMode(true);
    g_pick.officer = officer;
    g_pick.alt = G<uint8_t>(kPlayers + 0x77);
    g_battle = dw3::xlbg::WarriorMode();
    LOGI("xl warrior: continued with officer %u%s", officer, g_battle ? "" : " (XL's bodyguards off)");
}
}  // namespace

// [[hook]] at 0x6E6AE in the battle runner (0x6E690, edi its arg: -1 a Continue, the players just restored from the
// interim save by 0xBB0A0, before the battle loads): a Free Mode save made with XL's warrior turns warrior mode back on
void Dw3XlWarriorContinue(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::FourViewsKosStart(ctx.edi == 0xFFFFFFFFu);
    dw3::GuardMapStart(ctx.edi == 0xFFFFFFFFu);
    dw3::JoinStart(ctx.edi == 0xFFFFFFFFu);
    if (ctx.edi != 0xFFFFFFFFu) return;
    dw3::GuardGainsForget();   // they are in the interim save's records
    if (!dw3::XlInstalled()) return;   // (the hook is there for the lines above)
    WarriorContinue();
    dw3::xlbg::InterimContinue();   // then XL's units' battle state (src/game/xl_bg_battle.cpp), the mode now known
}

// ---- the gauge cue ----
namespace {
constexpr uint32_t kHud = 0x542998, kHudSize = 0x25E0, kHudState = 0x25A0;   // per player; state +0x10 max, +0x14 cur
constexpr uint32_t kLists = 0x456BC0, kBuffer = 0x5982A0;
uint32_t g_cue[4] = {};   // the players', their warriors' (four_views.cpp draws those in the player's place)
struct Light {
    bool tried = false;
    std::vector<uint8_t> file;
    uint32_t low = 0, tex[2] = {};   // tex: the kept picture's register (src/game/own_pictures.cpp)
} g_light;

// the lightning's picture and its packets' low memory
bool LightReady() {
    if (!g_light.tried) {
        g_light.tried = true;
        std::ifstream f(dw3::XlRunanFile("gauge_lightning.tm2"), std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        uint32_t base = 0, size = 0x1000;
        if (d.size() < 64 || mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4) != 0 || !base ||
            base + size > 0x10000000u) {
            LOGW("xl warrior: no gauge lightning (gauge_lightning.tm2 or low memory missing)");
            return false;
        }
        g_light.low = base;
        g_light.file = std::move(d);
    }
    return g_light.low && dw3::KeepPicture(dw3::OwnPicture::GaugeLightning, 0, g_light.file, g_light.tex);
}
}  // namespace

// [[hook]] at 0xB16DB in the HUD's update (0xB1610; ecx = player p's state 0x544F38 + p * 0x25E0, its frames-full
// counter just counted): XL's cue counter (XL 0x1CF6F4), a player with the warrior; the warrior's own while the player's
// gauge is full too
void Dw3XlWarriorCue(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t st = ctx.ecx, p = (st - kHud - kHudState) / kHudSize;
    if (p > 1) return;
    const bool guard = dw3::GuardBarsDrawn();
    const uint32_t w = g_active[p] ? Warrior(p) : 0;
    bool on = w && WarriorCharged(p, w) && R32(st + 0x10) == R32(st + 0x14) && (!guard || FullMusou(Player(p)));
    uint32_t& cue = g_cue[guard ? p + 2 : p];
    cue = on ? cue + 1 : 0;
}

// [[hook]] at 0xB1D7E in the HUD's draw (0xB17B0; esi = the packet, ebp = player p's block 0x542998 + p * 0x25E0), the
// full gauge's pulse just coloured: XL's cue colours (XL 0x1CED84)
void Dw3XlWarriorCueColour(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = (ctx.ebp - kHud) / kHudSize;
    if (p > 1) return;
    const uint32_t cue = g_cue[dw3::GuardBarsDrawn() ? p + 2 : p];
    if (!cue) return;
    int m = int(R32(ctx.ebp + 0x25B8) % 12), t = m <= 6 ? m : 12 - m, c = int(cue);
    int pulse = -95 * t / 6, r, g = 0x78, b = 0x20;
    if (c < 0x14) r = 0x7F + pulse / 2;
    else if (c < 0x28) r = (0x7F + pulse) / 2, g = 0x3C, b = 0x10;
    else r = 0x7F + pulse;
    for (uint32_t v : {0x3C0u, 0x3D8u, 0x3F0u, 0x408u}) {
        G<uint8_t>(ctx.esi + v) = uint8_t(r);
        G<uint8_t>(ctx.esi + v + 1) = uint8_t(g);
        G<uint8_t>(ctx.esi + v + 2) = uint8_t(b);
    }
}

// [[hook]] at 0xB20B0, the HUD's packet sent (block [esp + 0x28], its args still pushed): XL's lightning over player 1's gauge, frames 20-39 of
// the cue (XL 0x1CEF5C): one of three frames at random, added, (0xC0, 0x20, 0xA0, 0x60), from the gauge's middle out to
// (cue - 14) x its length
void Dw3XlWarriorCueLight(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t block = R32(ctx.esp + 0x28), p = (block - kHud) / kHudSize;   // [esp + 0x10] under the send's 6 args
    if (p != 0 || g_two || g_cue[0] < 0x14 || g_cue[0] > 0x27 || !LightReady()) return;
    int max = int(R32(block + kHudState + 0x10));
    int w = (int(g_cue[0]) - 14) * max;   // 1/16 pixels
    int x0 = (0x54 << 4) + max * 8 - w / 2, x1 = x0 + w;
    uint32_t pk = g_light.low + (R32(kBuffer) & 1) * 0x100, sp = pk + 0x10;
    CallGuest(ctx, 0xC8B60, {pk, 0xA0 / 16});
    uint32_t k = uint32_t(std::rand() % 3);
    CallGuest(ctx, 0xC9460, {sp, g_light.tex[0], g_light.tex[1], 0, 0, 0xFFE0, 0, 8 * k, 96, 8, 1, 0, 1});
    G<uint16_t>(sp + 0x80) = uint16_t(x0), G<uint16_t>(sp + 0x82) = uint16_t(397 << 4);
    G<uint16_t>(sp + 0x90) = uint16_t(x1), G<uint16_t>(sp + 0x92) = uint16_t(406 << 4);
    G<uint8_t>(sp + 0x70) = 0xC0, G<uint8_t>(sp + 0x71) = 0x20, G<uint8_t>(sp + 0x72) = 0xA0, G<uint8_t>(sp + 0x73) = 0x60;
    CallGuest(ctx, 0xE7390, {kLists + 32 * (R32(kBuffer) & 1), pk, 0xA0 / 16 + 1, 0, 0, 0});
}

// ---- the warrior's defeat ----
namespace {
// XL's last words by officer (SLUS_206.17 0x288F70), with Fu Xi's and Nu Wa's added
const char* const kLastWords[0x29] = {
    "I have no regrets to die upon the battlefield.",   // Zhao Yun
    "Shall our oath at the Peach Garden go unfulfilled.",   // Guan Yu
    "My Brother, forgive me.",   // Zhang Fei
    "I'm sorry, Cao Cao.",   // Xiahou Dun
    "My life, to pass away.",   // Dian Wei
    "Is, is this the end?",   // Xu Zhu
    "For me, to die in a place like this.",   // Zhou Yu
    "I had so much to do.",   // Lu Xun
    "It looks like my luck has run out.",   // Taishi Ci
    "Father, please forgive me.",   // Diao Chan
    "To die at a time like this.",   // Zhuge Liang
    "My ambition, unrealized.",   // Cao Cao
    "How, how could I.",   // Lu Bu
    "For me to fall in a place like this.",   // Sun Shang Xiang
    "Guan Yu, Zhang Fei, I have failed our oath.",   // Liu Bei
    "My sons, I leave the rest to you.",   // Sun Jian
    "Father, brother, may the Sun Clan live forever!",   // Sun Quan
    "Grr... My dreams of sumptuous banquets.",   // Dong Zhuo
    "The pride of the Yuan Family.",   // Yuan Shao
    "Ergh! No regrets!",   // Ma Chao
    "I have, lived a full life.",   // Huang Zhong
    "Is this the end, for me.",   // Xiahou Yuan
    "I finally meet with death, farewell.",   // Zhang Liao
    "To be so close, I.",   // Sima Yi
    "My Lord, I take my leave before you. May Wu prosper forever!",   // Lu Meng
    "How could I be so careless.",   // Gan Ning
    "My Lord, please forgive me.",   // Jiang Wei
    "Even though my body may die, my spirit shall live forever.",   // Zhang Jiao
    "This is the end of my path.",   // Xu Huang
    "At least I will die, a beautiful death.",   // Zhang He
    "My dear, good luck to you.",   // Zhen Ji
    "So this battlefield is to be my grave.",   // Huang Gai
    "So this is it, I have no regrets.",   // Sun Ce
    "Death... Me... die...",   // Wei Yan
    "To die in a place such as this.",   // Pang Tong
    "Must I die now, with so many battles left unfought?",   // Meng Huo
    "I, is this all I've got left.",   // Zhu Rong
    "No, I'm sorry.",   // Da Qiao
    "Zhou Yu, Aarghh...",   // Xiao Qiao
    "Is this the end...?",   // Fu Xi: none in XL; the words of his unused clip 6 (user, 2026-11-07)
    "No... I can't die...",  // Nu Wa: likewise
};
constexpr uint32_t kVoiceBase = 0x1F37D0;   // s16 per character: its first voice clip (0x174C0 adds the kind)

bool WarriorBattle() { return dw3::xlbg::WarriorMode() && G<uint8_t>(kPlayers + 0x74) == 1; }
// a message posted with the warrior's quote: ids 0x17-0x19 (the Xbox's bodyguard quotes), a3 the officer
bool Quote(uint32_t id, uint32_t a3) { return WarriorBattle() && id >= 0x17 && id <= 0x19 && a3 < 0x29; }
}  // namespace

// [[hook]] at 0xD723D, a bodyguard's death (0xD7210, the unit [esp + 8]; "Bodyguard ..." posted, eax = 0 for the 1 in 4
// that posts a quote): XL's warrior always quotes
void Dw3XlWarriorDeath(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t unit = R32(ctx.esp + 8);
    if (!WarriorBattle() || !unit || G<uint8_t>(unit + 0x248) != 0x48) return;   // player 1's only guard: the warrior
    if (dw3::GuardNpc(0)) return;   // an NPC has no last words
    ctx.eax = 0;   // XL has none for Fu Xi and Nu Wa: the port gives them their unused lines
    LOGI("xl warrior: the warrior retreats");
}

// [[hook]] at 0xC70D8 in the messages' ready check (0xC7020; eax = the message id, esi = it: [esi + 8] a3; on_true
// 0xC717A loads clip eax): the warrior's quote with the officer's own line
bool Dw3XlWarriorQuoteClip(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t a3 = R32(ctx.esi + 8);
    if (!Quote(ctx.eax, a3)) return false;
    ctx.eax = uint32_t(int32_t(G<int16_t>(kVoiceBase + 2 * a3)) + 6);
    return true;
}

namespace dw3 { uint32_t DongBaiLastWords(uint32_t c); }
namespace dw3 { uint32_t GuinaifenLastWords(uint32_t c); }
// [[hook]] at 0xC48C4 in the message shown (0xC4890; esi = it): the warrior's quote plays its clip (on_true 0xC48CA),
// where the Xbox plays none for an officer's
bool Dw3XlWarriorQuotePlay(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Quote(R32(ctx.esi), R32(ctx.esi + 8));
}

namespace dw3 { uint32_t LingQiLastWords(uint32_t c); }
// [[hook]] at 0xD6137 in the message text (0xD60E0; ebx = the id, eax = its format, [ebp + 0x14] = a3): the warrior's
// quote is XL's last words (no name in them: the name argument goes unused, as XL)
void Dw3XlWarriorQuoteText(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t a3 = R32(ctx.ebp + 0x14);
    if (!Quote(ctx.ebx, a3)) return;
    const char* q = kLastWords[a3];
    static uint32_t buf = mem::AllocSystem(96, 16);
    if (!buf) return;
    std::memcpy(::kernel::HostPtr(buf), q, std::strlen(q) + 1);
    ctx.eax = buf;
    if (const uint32_t hers = dw3::LingQiLastWords(a3)) ctx.eax = hers;   // (src/game/lingqi.cpp: with her clip)
    if (const uint32_t hers = dw3::DongBaiLastWords(a3)) ctx.eax = hers;   // (src/game/dongbai.cpp: with her clip)
    if (const uint32_t hers = dw3::GuinaifenLastWords(a3)) ctx.eax = hers;   // (src/game/guinaifen.cpp: with her clip)
}

// [[hook]] at 0xD61D7 in the message text (ids below 0x26; ebx = the id, edx = its format): in a warrior battle message
// 16 is XL's "Bodyguard has retreated!" (XL 0x2CBAE0)
void Dw3XlWarriorRetreatText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx != 0x10 || !WarriorBattle()) return;
    static uint32_t buf = [] {
        static const char kText[] = "Bodyguard has retreated!";
        uint32_t b = mem::AllocSystem(sizeof(kText) + 16, 16);
        if (b) std::memcpy(::kernel::HostPtr(b), kText, sizeof(kText));
        return b;
    }();
    if (buf) ctx.edx = buf;
}
