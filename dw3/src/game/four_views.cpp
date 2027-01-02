// Four screens (25 Dec 2026). In a two player battle each player's bodyguard (guard_players.cpp) gets a screen
// and a camera of its own: players 1 and 2 above, their bodyguards below them, the quarters Mystic Heroes uses for four.
// With one controller more than the two players', three screens and the map in the last quarter; with none, the game's own
// two halves.
//
// The game knows two views (0x70CD0 draws them; camera records 0x266720 + v * 0x270, matrices per view, HUD, models in
// view per view). A bodyguard's view borrows its player's: its camera is kept here and put in the player's place while
// it is followed (0xAFE80, the game's own camera controller, with a control struct of ours) and drawn.
//
// Each view is drawn as the console draws one player's whole screen (layout 2, 640 x 480, the split flag 0x400 off), and
// the backend draws that picture into a quarter of the target (State::out_*). The displays (bars, K.O. count, hits,
// timer) are the ones of two players, as the game draws them for a half, which the backend moves to the quarter's edges
// and sizes (State::rhw_zoom_*); a quarter is as tall as a half. The bodyguards have life, Musou and K.O.s: the game's
// two players' objects borrowed for them, each with its own copy. One map for all lies where the four screens meet, with
// an arrow in each player's colour and the morale above it; the displays keep clear of it.
//
// When it can't keep up (that many models four times), a picture is left out now and then instead of the game slowing down.
//
// 2D is not drawn when the game asks for it but put on a list (0xE7390) that is played at the end of the frame
// (0x56700). What a view puts on it is played as soon as the view is done, while the picture is still its quarter's.
//
// All vertices a view draws are either a model's own or copied as they are drawn, so a slot's buffers can be used twice a
// frame.
//
// Which characters a view draws is chosen before by the cameras (0x463B0 and 0x465E0 people, 0x46890 and 0x46740 the
// rest: 0 out of view, else how near): here in view of either camera that shares the slot. Only so many get a place, the
// nearest; the bodyguard whose screen it is always does, as the player does.
//
// The bow's cross is the player's (0x8BB1B) and lies in the middle of a half (0x58B60): in the middle of the quarter here,
// the bodyguard's on its own, and one that aims isn't drawn on its own screen, as a player isn't.
//
// Once a battle is decided the game gives models to the two players only, and only they pose (0x70EF0): the bodyguards
// with a screen as well, each before its own camera. Their victory and defeat are in a bank of motions that only players get
// (OwnPose), and all who pose in one part of a map stand on the same spot (Dw3PosersMeet).
//
// Off, or whenever the game itself draws one view (paused, cutscenes): everything as it was.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <istream>
#include <ostream>

#include "app/app.h"
#include "core/log.h"
#include "game/four_message.h"
#include "gpu/backend.h"
#include "gpu/simple_dirty.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"

namespace dw3 {
bool g_four_views = false;
bool& FourViews() { return g_four_views; }
bool& GuardPlayers();                       // guard_players.cpp
uint32_t GuardRow(uint32_t unit);           // guard_npc.cpp: a Warrior bodyguard's row in the characters' table
uint32_t GuardOf(uint32_t player);          // the bodyguard whose view it is, 0 none
int GuardPort(uint32_t player);             // the controller that steers it, -1 none
bool GuardSteered(uint32_t unit);           // ... which is being used
void GuardMapBattle();                      // guard_map.cpp
void GuardMapStart(bool resumed);
void JoinStart(bool resumed);   // guard_join.cpp
int FreeControllers();                      // those of neither player
int GuardBack(uint32_t player);             // seconds until a beaten bodyguard is back
uint32_t GuardFallen(uint32_t player);      // ... the beaten one, while it lies there
void GuardStands(uint32_t player);          // ... no more
int PlayerBack(uint32_t player);            // ... a beaten player
int ReviveState(uint32_t person, int& seconds, float& part, int& by);   // 0: not beaten, or nobody can get it up
bool MusouOf(uint32_t player, bool guard);  // guard_musou.cpp: whose Musou attack the battle stands still for
uint32_t GuardNpc(uint32_t player);          // guard_npc.cpp: the NPC its bodyguard is, 0 none
uint32_t NpcPoseType(uint32_t npc);         // mods.cpp: the officer it poses as
bool GuardTeams();                          // guard_versus.cpp: Versus Mode two against two
uint32_t GuardTeamPose(uint32_t player);    // ... its team's, 0 none
bool GuardChallenge();                      // guard_challenge.cpp: a challenge for two to four
void XlComboWarriorDraw(X86Context& ctx, uint32_t p);   // xl_combo.cpp: player p's Warrior's combo in Combo Mania
bool ChallengeScores();   // guard_challenge.cpp: Combo Mania for two to four
uint32_t ChallengeMotion(uint32_t p, bool warrior);   // ... the race's closing pose, 0 it is none
void ChallengePose(uint32_t unit, uint32_t at, float yaw);   // ... its place for the closing pose, beside the others
bool GuardRivals(uint32_t a, uint32_t b);    // ... enemies whatever their sides (everyone for themselves)
bool GuardFreeNear(uint32_t x, uint32_t z);  // ... player 3 or 4 near there, the AI's too
void MusouFlashes(uint32_t view, bool guard, bool back);
bool TrueMusouShot(uint32_t player, bool guard, uint32_t actor, uint32_t unit);   // true_musou_camera.cpp
void CameraStickForget(uint32_t cam);       // camera_stick.cpp
float CameraStickTilt(uint32_t cam);
void BattleHud(bool one_player);            // taller_view.cpp
bool BattleWide();                          // the 16:9 picture whose 2D keeps its shape
void XlBeastOnBigMap(X86Context& ctx, uint32_t blk, uint32_t chain, uint32_t p, uint32_t unit);   // xl_items.cpp
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::HostPtr;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kEar = 0x59A070;   // by view, 0x40 each
constexpr uint32_t kFlags = 0x3E4BC4, kTwoPlayers = 0x400, kPaused = 4, kPausedView = 0x20, kEvent = 0x20000;
constexpr uint32_t kCameras = 0x266720, kCameraSize = 0x270;
constexpr uint32_t kPiled = 0x599FE0;                   // how many cameras a player has put by (0xE1430)
constexpr uint32_t kViewCull = 0x599F60;                // the matrix the models in view are chosen with
constexpr uint32_t kView = 0x598A40;                    // the view matrix, which turns the stick
constexpr uint32_t kLayout[6] = {0, 0, 640, 240, 320, 240};   // x, y, width, half height, centre
constexpr uint32_t kControlSize = 0x60;
constexpr uint32_t kMaps = 0x423A80, kMapSize = 0x17650, kMapLayout = 0x1760F;
constexpr uint32_t kTimerSplit = 0x3BF248;
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;   // the 2D lists, 0x20 each: + 0 the end, + 8 an open tag
constexpr uint32_t kControls = 0x5428B8, kUnitAt = 0x20, kMountAt = 0x24;   // a player's, kControlSize each
constexpr uint32_t kLife = 0x542998, kLifeSize = 0x25E0, kKo = 0x406778, kKoSize = 0x1D70;   // the displays' objects
constexpr uint32_t kTarget = 0x3B8EE0, kTargetSize = 0x2230;   // the enemy panels' objects
constexpr uint32_t kKoCount = 0x4117DC, kPlayerStride = 0x78, kPlayerUnit = 0x411808;

// all that is one view's: its camera, then what 0xE3090 and 0xE1FD0 work out from it
struct Part {
    uint32_t at, stride, size;
};
constexpr Part kParts[] = {{kCameras, kCameraSize, kCameraSize}, {0x598940, 0x40, 0x40}, {0x5989C0, 0x40, 0x40},
                           {kView, 0x40, 0x40},                  {0x598AC0, 0x40, 0x40}, {0x599EC0, 0x40, 0x40},
                           {kViewCull, 0x40, 0x40},              {0x599FF0, 0x40, 0x40}, {0x59A070, 0x40, 0x40},
                           {0x599F4C, 4, 4},                     {0x5988C0, 0x40, 0x40}};   // where it poses (0xE2640)
struct Slot {
    uint8_t bytes[kCameraSize + 9 * 0x40 + 4];
    void Save(uint32_t v) {
        uint8_t* p = bytes;
        for (const Part& q : kParts) std::memcpy(p, HostPtr(q.at + v * q.stride), q.size), p += q.size;
    }
    void Load(uint32_t v) const {
        const uint8_t* p = bytes;
        for (const Part& q : kParts) std::memcpy(HostPtr(q.at + v * q.stride), p, q.size), p += q.size;
    }
    // 0x599FF0 and 0x59A070 are written while a view is drawn (0xE1FD0) and stay: how far sounds are is asked of them
    // (0x18110)
    static constexpr size_t kDrawn = kCameraSize + 6 * 0x40;
    void SaveDrawn(uint32_t v) {
        std::memcpy(bytes + kDrawn, HostPtr(0x599FF0 + v * 0x40), 0x40);
        std::memcpy(bytes + kDrawn + 0x40, HostPtr(kEar + v * 0x40), 0x40);
    }
};

struct Seen {   // a drawn view, for the choice of the next frame's models
    uint8_t matrix[0x40];
    uint32_t wide;
};

Slot g_guard[2];           // the bodyguards' views
uint32_t g_unit[2] = {};   // whose camera it is
bool g_ready[2] = {};
uint32_t g_placed[2] = {}; // frames since it was placed behind the character
uint32_t g_slain[2] = {};  // the beaten one it closes in on
bool g_shown[2] = {};      // the bodyguards that have a screen
Seen g_seen[4];            // the players', the bodyguards'
bool g_drawn = false;      // the last frame had four
bool g_drawing = false;
int g_following = -1;
bool g_guard_drawn = false;   // the view being drawn is a bodyguard's
uint32_t g_mem = 0;        // control structs at 0 and 0x80, a viewport at 0x100, a point at 0x140, a map marker at 0x200

struct Bars {   // a bodyguard's life, Musou and K.O.s
    uint32_t unit = 0, kos = 0;
    uint8_t enemy[2] = {9, 0x4A};   // the one hit last, as in a unit's +0x245, +0x246 (none)
    uint8_t life[kLifeSize], ko[kKoSize], target[kTargetSize];
} g_bars[2];
bool g_guard_bars = false;   // being drawn
std::atomic<int> g_who[4];   // ... and whose it is: 0, 1 the players, 2, 3 their bodyguards
std::atomic<int> g_back[4];  // by quarter: the seconds its character is still out
std::atomic<bool> g_auto[4]; // ... its bodyguard has a controller that is left alone: the AI plays it
std::atomic<bool> g_middle{false};   // four screens, the map where they meet
bool g_message = false;      // the notices and dialogue in a box of their own (DrawMessage)
std::atomic<int64_t> g_drawn_at{0};    // when the screens were drawn last (ms): paused they aren't
std::atomic<uint64_t> g_marks[4][4];   // by quarter and player: where that player's marker goes, 0 none (PlayerMark)

float F(uint32_t va) { return G<float>(va); }

// the unit whose screen it is: the bodyguard, or the beaten one that lies there
uint32_t Own(uint32_t p) { return g_unit[p] ? g_unit[p] : dw3::GuardFallen(p); }
bool Decided() { return (G<uint8_t>(0x411927) & 0x1F) != 0; }
constexpr uint32_t kTrackAt = 0x599F40;   // the victory camera of each view
uint32_t g_track[2] = {};                 // a posing bodyguard's own (OwnPose)
bool Poses(uint32_t unit) {   // 0x80 to 0x83 a victory's, 0x84 and 0x85 a defeat's
    const uint32_t motion = unit ? G<uint16_t>(unit + 0x3C) : 0;
    return motion >= 0x80 && motion <= 0x85;
}
// the bow's cross of view v (two buffers of it): its middle on this line, 0 where the game has it
void Cross(uint32_t v, int line) {
    if (!line) line = v ? 0x160 : 0x80;
    for (uint32_t b = 0; b < 2; b++) {
        const uint32_t at = 0x3BD3F0 + v * 0x160 + b * 0xB0;
        G<int16_t>(at + 2) = int16_t((line - 0x18) * 16), G<int16_t>(at + 0x12) = int16_t((line + 0x18) * 16);
    }
}
constexpr int kCrossLine = 234, kNoCross = 1500;   // the displays above the middle go 6 lines down (taller_view.cpp): 240

bool Memory() {
    if (g_mem) return true;
    uint32_t at = 0, size = 0x1000;
    if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at) return false;
    g_mem = at;
    return true;
}

bool Wanted() { return dw3::g_four_views && dw3::GuardPlayers() && (R32(kFlags) & kTwoPlayers); }

// a new camera behind the character, as far away and as high as the follow keeps it
void Behind(X86Context& ctx, uint32_t v, uint32_t unit) {
    const uint32_t cam = kCameras + v * kCameraSize;
    const float yaw = F(unit + 0x54), x = F(unit + 0x160), y = F(unit + 0x164), z = F(unit + 0x168);
    G<float>(cam + 0x20) = -std::atan2(160.0f, 600.0f);
    G<float>(cam + 0x24) = yaw;
    G<float>(cam + 0x28) = 0;
    G<float>(cam + 0x30) = x - std::sin(yaw) * 600;
    G<float>(cam + 0x34) = y - 160;
    G<float>(cam + 0x38) = z - std::cos(yaw) * 600;
    for (uint32_t at : {cam + 0x40, cam + 0x70}) G<float>(at) = x, G<float>(at + 4) = y, G<float>(at + 8) = z;
    for (uint32_t o = 0; o < 0x10; o += 4) W32(cam + 0x50 + o, R32(cam + 0x30 + o)), W32(cam + 0x60 + o, R32(cam + 0x20 + o));
    W32(cam + 0xA4, 0), W32(cam + 0xA8, 0);
    W32(cam + 0xB0, 0);   // no event runs it
    CallGuest(ctx, 0xE36A0, {});
}

// how far away the camera of view p is from the character, on the ground
float Away(uint32_t p, uint32_t unit) {
    const uint32_t cam = kCameras + p * kCameraSize;
    return std::hypot(F(cam + 0x30) - F(unit + 0x160), F(cam + 0x38) - F(unit + 0x168));
}

// player p's bodyguard's camera, in its player's place: the game's follow, a frame of it
void Follow(X86Context& ctx, uint32_t p, uint32_t unit) {
    const uint32_t control = g_mem + p * 0x80;
    W32(control, p), G<uint16_t>(control + 0x12) = 1;
    W32(control + 0x20, unit), W32(control + 0x24, unit);
    // on a mount the controller wants the character's model in this view, which it may not have
    if (!R32(unit + 0x38) || R32(unit + 0x1C0 + p * 4)) {
        // A clash (motion 0x6D) starts a turning camera (0xE1E30) and puts the one before it on player p's pile
        // (0xE1430), which the game takes back when that player falls (0x14FC1): not this one's
        const uint32_t pile = kPiled + p * 4, piled = R32(pile);
        const uint32_t track = kTrackAt + p * 4, track_was = R32(track);
        if (g_track[p] && Poses(unit)) W32(track, g_track[p]);
        g_following = int(p);
        CallGuest(ctx, 0xAFE80, {control});
        g_following = -1;
        W32(track, track_was);
        W32(pile, piled);
    }
}

// What 0xE2EF0 does once a frame for the players' cameras: the last eye and angles kept, three counts down. When the target
// drops by over 20 the follow takes the eye's height from the last eye (0xE45C5), and up against the character the target
// is raised by 100 (0xE55DB), a drop again the next frame: with an old last eye (0 after a loaded battle) the eye was put
// under the ground, pulled up to the character from there, and so every frame
void Kept(uint32_t cam) {
    for (uint32_t o = 0; o < 0x10; o += 4) W32(cam + 0x50 + o, R32(cam + 0x30 + o)), W32(cam + 0x60 + o, R32(cam + 0x20 + o));
    const uint32_t wall = R32(cam + 0xA4), beaten = R32(cam + 0xA8);
    W32(cam + 0xA4, wall && wall <= 11 ? wall - 1 : 0);
    if (beaten) W32(cam + 0xA8, beaten - 1);
    // the frames of a camera move (a clash's turn, 180): without this one it turned for good
    const uint32_t move = R32(cam + 0xB0);
    if (!move || (R32(kFlags) & 7)) return;
    W32(cam + 0xA4, 0);
    W32(cam + 0xB0, move - 1);
    if (move == 1) W32(cam + 0xB4, 0);
}

// What a character poses with, by player (guest memory of ours): its motion table with the victory and defeat rows, their
// clips and its own victory camera. The game loads those for its players only (the model row 0x21B140 + 0x120 * officer:
// +0xC the action table, +0x12 bank B; the camera 0x266C00 + 8 * officer): any other's rows got the first clip of the
// character's bank, it stood idle (0x443B8), and the camera was the player's character's. An NPC (guard_npc.cpp) has neither
// in the game: it gets those of the officer it fights like (NpcPoseType; X, 1 Jan 2027: the camera made for another's pose flew
// about one that stood idle).
constexpr uint32_t kPoseRows = 0x100, kBankMax = 0x3E000, kTrackMax = 0x1000, kPoseSize = kPoseRows * 16 + kTrackMax + kBankMax;
constexpr uint32_t kFileTable = 0x22F740, kModelRows = 0x21B140, kModelRowSize = 0x120, kTracks = 0x266C00;
constexpr uint32_t kInBankB = 0x10000000;
uint32_t g_pose_mem = 0;

// a loaded file moved to our memory (at most `size` bytes of it), its own freed
bool Take(X86Context& ctx, uint32_t file, uint32_t to, uint32_t size) {
    if (!file) return false;
    std::memcpy(HostPtr(to), HostPtr(file), size);
    CallGuest(ctx, 0x8CC50, {file});
    return true;
}

bool OwnPose(X86Context& ctx, uint32_t p, uint32_t unit) {
    g_track[p] = 0;
    uint32_t officer = G<uint8_t>(unit + 0x252);
    const uint32_t set = R32(unit + 0x20), npc = dw3::GuardNpc(p);
    if (officer >= 41 && npc) {
        officer = dw3::NpcPoseType(npc);
        LOGI("four views: NPC 0x%X poses as officer %u does", npc, officer);
    }
    if (officer >= 41 || !set) return false;
    if (!g_pose_mem) {
        uint32_t at = 0, size = 2 * kPoseSize;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at) return false;
        g_pose_mem = at;
    }
    const uint32_t table = g_pose_mem + p * kPoseSize, track = table + kPoseRows * 16, bank = track + kTrackMax;
    const uint32_t row = kModelRows + officer * kModelRowSize, bank_file = G<uint16_t>(row + 0x12), rows_file = G<uint16_t>(row + 0xC);
    const auto sectors = [](uint32_t file) { return R32(kFileTable + file * 16 + 4); };
    const uint32_t sector = R32(kTracks + officer * 8), count = R32(kTracks + officer * 8 + 4);
    if (count && count * 2048 <= kTrackMax && Take(ctx, CallGuest(ctx, 0x32F20, {sector, count}), track, count * 2048)) g_track[p] = track;
    if (set == table) return true;   // it has them
    if (sectors(rows_file) * 2048 != kPoseRows * 16 || sectors(bank_file) * 2048 > kBankMax) return false;
    if (!Take(ctx, CallGuest(ctx, 0x32F50, {rows_file}), table, kPoseRows * 16)) return false;
    uint32_t clip[6];
    for (uint32_t i = 0; i < 6; i++)
        clip[i] = R32(table + (0x80 + i) * 16) & kInBankB ? R32(table + (0x80 + i) * 16 + 4) : ~0u;
    std::memcpy(HostPtr(table), HostPtr(set), kPoseRows * 16);   // the rows it moves with
    if (!Take(ctx, CallGuest(ctx, 0x32F50, {bank_file}), bank, sectors(bank_file) * 2048)) return false;
    // as 0x44330: the number of clips, the size of each, the clips from the next 16 bytes on; a pointer goes to a clip's + 4
    const uint32_t clips = R32(bank), first = bank + (4 + clips * 4 + 15) / 16 * 16;
    if (clips > 0x100) return false;
    bool any = false;
    for (uint32_t i = 0; i < 6; i++) {
        if (clip[i] >= clips) continue;
        uint32_t at = first;
        for (uint32_t c = 0; c < clip[i]; c++) at += R32(bank + 4 + c * 4);
        if (at + 16 > bank + kBankMax || !R32(at + 4)) continue;   // an empty one
        W32(table + (0x80 + i) * 16 + 4, at + 4);
        any = true;
    }
    if (!any) return false;
    W32(unit + 0x20, table);
    return true;
}

// The models of view v (0x8BAF0). Its places hold what either of its two cameras sees: those this one doesn't are left
// out, as they would have no place with one camera. `own`: the unit the camera follows.
// a view's list: people, 14 horses, 5 more; 28 people in the stock default.xbe, 48 with more_units_xbe.py's numbers, as the
// game's own search over them has it (0x46367: cmp eax, 28)
constexpr uint32_t kPlaces = 0x43;   // the most
uint32_t People() { return std::min<uint32_t>(G<uint8_t>(0x46369), 0x30); }
uint32_t g_left_out[kPlaces], g_left = 0;   // by the last DrawModels
void DrawModels(X86Context& ctx, uint32_t v, uint32_t own, bool guard) {
    constexpr uint32_t kPlace = 0x1280;
    const uint32_t kPeople = People(), places = kPeople + 19;
    static uint32_t listed = 0, drawn = 0, views = 0;
    uint32_t* const hidden = g_left_out;
    uint32_t& n = g_left;
    n = 0;
    const uint32_t first = R32(0x3B0770 + v * 4);
    for (uint32_t i = 0; i < places; i++) {
        const uint32_t m = first + i * kPlace;
        if (!G<uint8_t>(m + 0xD0)) continue;
        const uint32_t unit = R32(m + 0xC8);
        listed++;
        // where it is for this camera goes to its place too (+0x1250)
        const uint32_t seen = i < kPeople ? CallGuest(ctx, 0x463B0, {v, unit + 0x160, m + 0x1250})
                                          : CallGuest(ctx, 0x46890, {v, uint32_t(int32_t(G<int8_t>(m + 0xD2))), unit + 0x160, m + 0x1250});
        // one that aims looks past itself (0x8BB64, players only); those that pose on the same spot, each on its own screen
        const bool aims = guard && own && i < kPeople && R32(m + 0xB8) == own && !G<uint8_t>(m + 0xD2) && int32_t(R32(R32(unit + 0x24))) < 0;
        const bool there = i < kPeople && unit != own && Poses(own) && Poses(unit) &&
                           std::hypot(F(unit + 0x160) - F(own + 0x160), F(unit + 0x168) - F(own + 0x168)) < 150;
        if (((seen & 0xFFFF) || unit == own) && !aims && !there) {
            drawn++;
            continue;
        }
        G<uint8_t>(m + 0xD0) = 0;
        hidden[n++] = m;
    }
    // whose cross it is: that of the control's unit
    const uint32_t mount = kControls + v * kControlSize + kMountAt, mount_was = R32(mount);
    Cross(v, guard && !own ? kNoCross : kCrossLine);
    if (guard && own) W32(mount, own);
    g_guard_drawn = guard;
    CallGuest(ctx, 0x8BAF0, {v});
    g_guard_drawn = false;
    W32(mount, mount_was);
    for (uint32_t i = 0; i < n; i++) G<uint8_t>(hidden[i] + 0xD0) = 1;
    if (++views < 2400) return;   // ten seconds
    LOGI("four views: %.1f models a screen drawn, of %.1f listed", double(drawn) / views, double(listed) / views);
    listed = drawn = views = 0;
}

// The names and life bars over the characters in view v (0x89140), of those its camera sees: the players' switch (0x87CC0,
// the Name / Health button) is the view's (after them), so a bodyguard's screen has its own, and its own character is the one
// without a name there
uint32_t g_names[2] = {};
void DrawNames(X86Context& ctx, uint32_t v, bool guard) {
    const uint32_t room = People() * 4 * 0x140;   // a name and a bar each, two frames of them
    const uint32_t on = R32(0x87CDF) + v * (room + 0x10) + room, unit = kControls + v * kControlSize + kUnitAt;
    const uint32_t on_was = R32(on), unit_was = R32(unit);
    if (guard) {
        const uint32_t own = Own(v);
        if (!own) return;
        W32(on, g_names[v]), W32(unit, own);
    }
    for (uint32_t i = 0; i < g_left; i++) G<uint8_t>(g_left_out[i] + 0xD0) = 0;
    CallGuest(ctx, 0x89140, {v});
    for (uint32_t i = 0; i < g_left; i++) G<uint8_t>(g_left_out[i] + 0xD0) = 1;
    W32(on, on_was), W32(unit, unit_was);
}

// one view drawn, as 0x70CD0's loop does it for v
float g_eye[4][4];   // what the shaders of the view's models turned the world into its picture with
void DrawView(X86Context& ctx, uint32_t v, bool hud) {
    const uint32_t flags = R32(kFlags), buffer = R32(0x5982A0), port = g_mem + 0x100, eye = g_mem + 0x140;
    W32(port, 0), W32(port + 4, 0), W32(port + 8, 640), W32(port + 12, 480);
    G<float>(port + 16) = 0, G<float>(port + 20) = 1;
    dw3::MusouFlashes(v, !hud, false);
    CallGuest(ctx, 0x158DE0, {port});
    CallGuest(ctx, 0xE7DE0, {v});
    CallGuest(ctx, 0x917A0, {v, buffer});
    CallGuest(ctx, 0xE1FD0, {v});
    CallGuest(ctx, 0xE0AE0, {v, eye});
    CallGuest(ctx, 0xCAA20, {eye, v});
    DrawModels(ctx, v, hud ? R32(0x5428B8 + v * 0x60 + 0x24) : Own(v), !hud);
    {
        std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
        std::memcpy(g_eye, &d3d::State().vsc[96 + 10], sizeof(g_eye));
    }
    CallGuest(ctx, 0x79F00, {v});
    CallGuest(ctx, 0x31040, {v});
    CallGuest(ctx, 0xC9DE0, {v});
    if ((flags & (v ? 0x5000 : 0x2800)) && dw3::MusouOf(v, !hud)) CallGuest(ctx, 0x669F0, {2, 0x30});   // darker
    CallGuest(ctx, 0x913E0, {v, buffer});
    if (hud) {
        CallGuest(ctx, 0x7E2B0, {v});
        CallGuest(ctx, 0x591D0, {v});
    }
    DrawNames(ctx, v, !hud);
    CallGuest(ctx, 0xC9E30, {v});
    dw3::MusouFlashes(v, !hud, true);
}

void Quarter(int k) {   // -1: the whole target
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    st.out_scale = k < 0 ? 1.0f : 0.5f;
    st.out_x = k < 0 ? 0.0f : 0.5f * float(k & 1);
    st.out_y = k < 0 ? 0.0f : 0.5f * float(k >> 1);
}

// ---- the 2D list ----
uint32_t List() { return kLists + R32(kBuffer) * 0x20; }
uint32_t Mark(X86Context& ctx) {   // where what comes next starts
    const uint32_t list = List();
    if (R32(list + 8)) CallGuest(ctx, 0xE72D0, {list});
    return R32(list);
}
// what was put on the list since `from`, drawn now and taken off
void Play(X86Context& ctx, uint32_t from) {
    const uint32_t list = List(), was = R32(list + 0xC);
    if (R32(list) == from) return;
    CallGuest(ctx, 0xE7300, {list, 0});
    CallGuest(ctx, 0x56700, {R32(0x5982C4), from & 0x0FFFFFFF});
    W32(list, from), W32(list + 8, 0), W32(list + 0xC, was);
}

// the render states the game goes on with after its 2D (the 3D's), here, in its Direct3D's own copies and in its caches
struct RenderStates {
    static constexpr uint32_t kCached = 0x167B60, kCache = 0x5A0CE0;
    decltype(gpu::State::simple) simple;
    decltype(gpu::State::rs) rs;
    decltype(gpu::State::tss) tss;
    uint8_t cached[0x3A8], cache[0x18];
    void Save() {
        std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
        const auto& st = d3d::State();
        simple = st.simple, rs = st.rs, tss = st.tss;
        std::memcpy(cached, HostPtr(kCached), sizeof(cached));
        std::memcpy(cache, HostPtr(kCache), sizeof(cache));
    }
    void Load() const {
        std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
        auto& st = d3d::State();
        st.simple = simple, st.rs = rs, st.tss = tss;
        gpu::MarkAllSimple();
        std::memcpy(HostPtr(kCached), cached, sizeof(cached));
        std::memcpy(HostPtr(kCache), cache, sizeof(cache));
    }
} g_states;

// ---- the displays ----
// two players' are 224 lines apart. Of theirs on the screen: the longest life bar (to x 490) ends before the K.O. count
// (from x 508)
struct Look {
    float side = 0;    // the edge all of it keeps to: 1 left, 2 right, 0 each piece its own
    float top = -1;    // the K.O. count at the top, from this line of the quarter
    float right = 0;   // moved so much of the quarter's width
};
// player v's displays on quarter k
void SetLook(uint32_t v, uint32_t k, const Look& look) {
    const bool wide = dw3::BattleWide();
    const float size = wide ? 0.68f : 0.51f;
    Quarter(int(k));
    dw3::BattleHud(false);
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    st.rhw_zoom_x = size * (wide ? 1.5f : 2.0f), st.rhw_zoom_y = size * 2;
    st.rhw_zoom_from = 224.0f * float(v);
    st.out_x += look.right * 0.5f;
    if (look.side) {
        st.rhw_sides[0] = {-1e5f, -1e5f, 1e5f, 1e5f, look.side, 0, 0, 0};
        st.rhw_side_count = 1;
    }
    if (look.top >= 0) {
        constexpr float kKoLine = 161;   // the count's first line for the first of two players
        st.rhw_pivot_y = 1e30f;          // counted from the top
        st.rhw_zoom_from += kKoLine + st.rhw_shift_above - look.top / st.rhw_zoom_y;
    }
}
void PlainLook() {
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    st.rhw_zoom_x = st.rhw_zoom_y = 1, st.rhw_zoom_from = 0;
}
void Display(X86Context& ctx, uint32_t v, uint32_t k, uint32_t fn, std::initializer_list<uint32_t> args, const Look& look) {
    SetLook(v, k, look);
    const uint32_t from = Mark(ctx);
    CallGuest(ctx, fn, args);
    Play(ctx, from);
}

// how much of a quarter's width the map in the middle takes, with a little room
float MapWidth() { return dw3::BattleWide() ? 0.10f : 0.144f; }

// player v's displays (0x8A280's and the timer; the map and the morale are in the middle)
void DrawDisplays(X86Context& ctx, uint32_t v, uint32_t timer, bool middle) {
    const Look left{1, -1, v && middle ? MapWidth() : 0};   // the map in the middle is over player 2's lower left corner
    const bool timed = R32(0x3BD624) != 3;        // the timer has the upper right corner
    W32(kTimerSplit, timer);
    Display(ctx, v, v, 0xB17B0, {v, kTwoPlayers}, left);
    Display(ctx, v, v, 0x58120, {v, kTwoPlayers}, {});
    Display(ctx, v, v, 0x80D90, {v, kTwoPlayers}, {2, timed ? 84.0f : middle ? 24.0f : -1.0f, 0});
    Display(ctx, v, v, 0x433C0, {v, kTwoPlayers}, left);
    Display(ctx, v, v, 0x58DB0, {v}, {2, -1, 0});
}

// the bodyguard p's on quarter k: its player's life, enemy and K.O. objects, controlled by it for as long
void DrawGuardDisplays(X86Context& ctx, uint32_t p, uint32_t k) {
    constexpr uint32_t kPortraits = 57;   // officers and troops there is a picture packet for (0x4236C8)
    const uint32_t unit = g_unit[p], control = kControls + p * kControlSize, count = kKoCount + p * kPlayerStride;
    if (!unit || G<uint8_t>(unit + 0x252) >= kPortraits) return;
    static uint8_t life[kLifeSize], ko[kKoSize], target[kTargetSize];
    const uint32_t life_at = kLife + p * kLifeSize, ko_at = kKo + p * kKoSize, target_at = kTarget + p * kTargetSize;
    std::memcpy(life, HostPtr(life_at), kLifeSize), std::memcpy(ko, HostPtr(ko_at), kKoSize);
    std::memcpy(target, HostPtr(target_at), kTargetSize);
    const uint32_t unit_was = R32(control + kUnitAt), mount_was = R32(control + kMountAt), count_was = R32(count);
    Bars& b = g_bars[p];
    g_guard_bars = true;
    // its officer's name on the bars, by its kind as the unit's own are (0x238778), for "Bodyguard"
    const uint8_t name_was = G<uint8_t>(unit + 0x251), kind = G<uint8_t>(unit + 0x252);
    const uint32_t row = dw3::GuardRow(unit), who = row != ~0u ? row : kind;   // an NPC's kind is many characters'
    if (name_was == 0xDC && (row != ~0u || kind < 0x29)) G<uint8_t>(unit + 0x251) = G<uint8_t>(0x238778 + who * 15);
    W32(control + kUnitAt, unit), W32(control + kMountAt, unit), W32(count, b.kos);
    if (b.unit != unit) {
        b.unit = unit;
        CallGuest(ctx, 0xB0C70, {life_at, p, 1});
        const uint32_t eax = ctx.eax;
        ctx.eax = ko_at;
        CallGuest(ctx, 0x80230, {p, 1});
        ctx.eax = target_at;
        CallGuest(ctx, 0x57680, {p, 1});
        ctx.eax = eax;
    } else {
        std::memcpy(HostPtr(life_at), b.life, kLifeSize), std::memcpy(HostPtr(ko_at), b.ko, kKoSize);
        std::memcpy(HostPtr(target_at), b.target, kTargetSize);
    }
    CallGuest(ctx, 0xB1610, {p});
    CallGuest(ctx, 0x80320, {p});
    // its enemy: 0x110B0 asks the player's unit for the one hit last, and forgets it there when it is dead or far
    const uint32_t player_at = kPlayerUnit + p * kPlayerStride, player = R32(player_at);
    auto* last = static_cast<uint8_t*>(HostPtr(unit + 0x245));
    const uint8_t last_was[2] = {last[0], last[1]};   // the AI's
    W32(player_at, unit), last[0] = b.enemy[0], last[1] = b.enemy[1];
    CallGuest(ctx, 0x58000, {p});
    b.enemy[0] = last[0], b.enemy[1] = last[1];
    W32(player_at, player), last[0] = last_was[0], last[1] = last_was[1];
    Display(ctx, p, k, 0xB17B0, {p, kTwoPlayers}, {1, -1, 0});
    Display(ctx, p, k, 0x58120, {p, kTwoPlayers}, {0, -1, k == 3 ? MapWidth() : 0});   // the map is over that corner
    Display(ctx, p, k, 0x80D90, {p, kTwoPlayers}, {2, -1, 0});
    if (dw3::ChallengeScores()) {   // Combo Mania: its combo's grade
        SetLook(p, k, {1, -1, 0});
        const uint32_t from = Mark(ctx);
        dw3::XlComboWarriorDraw(ctx, p);
        Play(ctx, from);
    }
    std::memcpy(b.life, HostPtr(life_at), kLifeSize), std::memcpy(b.ko, HostPtr(ko_at), kKoSize);
    std::memcpy(b.target, HostPtr(target_at), kTargetSize);
    std::memcpy(HostPtr(life_at), life, kLifeSize), std::memcpy(HostPtr(ko_at), ko, kKoSize);
    std::memcpy(HostPtr(target_at), target, kTargetSize);
    W32(control + kUnitAt, unit_was), W32(control + kMountAt, mount_was), W32(count, count_was);
    G<uint8_t>(unit + 0x251) = name_was;
    g_guard_bars = false;
}

// ---- the players' markers ----
// "1P" to "4P" over the other players' heads, held at the edge for those out of view, pointing there (settings_ui.cpp draws
// them over the picture)
uint32_t PlayerUnit(uint32_t i) {   // 0, 1 the players, 2, 3 their bodyguards that have a screen
    int seconds, by;
    float part;
    const bool lies = dw3::ReviveState(i, seconds, part, by) != 0;   // beaten, and can be got up
    if (i < 2) return dw3::PlayerBack(i) && !lies ? 0 : R32(kControls + i * kControlSize + kUnitAt);
    return !g_shown[i - 2] ? 0 : lies ? dw3::GuardFallen(i - 2) : g_unit[i - 2];
}
// quarter k's, whose character is player `own`; with the camera its models were drawn with
void PlaceMarks(uint32_t k, uint32_t own) {
    constexpr float kHead = 215, kLying = 110, kRider = 90, kEdgeX = 0.90f, kTop = 0.74f, kBottom = -0.86f;
    const auto& m = g_eye;
    static uint32_t frames = 0;   // for the log, now and then: where the screen's own character is in its picture
    if (k == 0) frames++;
    if (const uint32_t self = PlayerUnit(own); self && frames % 600 == 30) {
        float c[4] = {};
        for (int r = 0; r < 4; r++)
            c[r] = m[r][0] * F(self + 0x160) + m[r][1] * (F(self + 0x164) - kHead) + m[r][2] * F(self + 0x168) + m[r][3];
        LOGI("four views: screen %u's own head at %.2f %.2f of its picture, %.0f away", k + 1, c[0] / c[3], c[1] / c[3], c[3]);
    }
    for (uint32_t i = 0; i < 4; i++) {
        uint64_t mark = 0;
        const uint32_t unit = i == own ? 0 : PlayerUnit(i);
        if (unit) {
            const uint32_t state = R32(unit + 0x24);
            const bool rides = state && (R32(state) & 0x08000000);
            const auto place = [&](float up, float c[4]) {
                for (int r = 0; r < 4; r++)
                    c[r] = m[r][0] * F(unit + 0x160) + m[r][1] * (F(unit + 0x164) - up) + m[r][2] * F(unit + 0x168) + m[r][3];
            };
            float body[4], head[4];   // its middle says whether it is in view
            place(0, body), place(G<uint8_t>(unit + 0x24A) ? kLying : kHead + (rides ? kRider : 0), head);
            float x, y;
            uint32_t way = 0;   // down (over the head, or behind the camera), left, right, up
            if (body[3] > 1 && head[3] > 1) {
                const float bx = body[0] / body[3], by = body[1] / body[3];
                x = head[0] / head[3], y = head[1] / head[3];
                if (std::fabs(bx) > 1 && std::fabs(bx) >= std::fabs(by)) way = bx < 0 ? 1 : 2, y = by;
                else if (by > 1) way = 3;
            } else {
                x = body[0] / (std::fabs(body[0]) + std::fabs(body[3]) + 1), y = -1;   // below, on its side
            }
            x = std::clamp(x, -kEdgeX, kEdgeX), y = std::clamp(y, kBottom, kTop);
            if (std::isfinite(x) && std::isfinite(y))
                mark = uint64_t(uint32_t((x + 1) * 10000)) | uint64_t(uint32_t((1 - y) * 10000)) << 20 | uint64_t(way) << 40 | 1ull << 63;
        }
        g_marks[k][i] = mark;
    }
}
int64_t Ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
// what settings_ui.cpp writes over the screens belongs there: not over the pause menu, the game draws no battle under it
bool ScreensUp() { return Ms() - g_drawn_at < 150; }
void NoMarks(uint32_t from) {
    for (uint32_t k = from; k < 4; k++)
        for (auto& m : g_marks[k]) m = 0;
}

// the log's: how fast it goes, every ten seconds or so
void NoteSpeed(bool left_out) {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point since{}, last{};
    static uint32_t frames = 0, slow = 0, out = 0;
    static double worst = 0;
    const auto now = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - last).count();
    last = now;
    if (ms > 500 || !frames) {   // a pause or a cutscene between
        since = now, frames = 1, slow = out = 0, worst = 0;
        return;
    }
    worst = std::max(worst, ms);
    slow += ms > 18.5, out += left_out;
    if (++frames <= 600) return;
    LOGI("four views: %.1f fps, %u of 600 frames late, the longest %.0f ms, %u pictures left out",
         600000.0 / std::chrono::duration<double, std::milli>(now - since).count(), slow, worst, out);
    frames = 0;
}

// how far the game fell behind within the last second (ms): in step with a screen that isn't quite a multiple of 60 Hz it
// also drifts away from its clock, slowly
double Late() {
    static double last[60] = {};
    static uint32_t n = 0;
    const double now = app::Behind(), least = *std::min_element(std::begin(last), std::end(last));
    last[n++ % 60] = now;
    return now - least;
}

// this frame without a picture? Never two in a row, and not for one late frame: only while it doesn't catch up by itself
bool LeaveOut() {
    static double before = 0;
    static uint32_t since = 99;
    static bool left_out = false;
    const double now = Late();
    since++;
    const bool behind = now > 12 || (now > 4 && (since <= 8 || (before > 4 && now >= before)));
    before = now;
    left_out = !left_out && g_drawn && behind;
    if (left_out) since = 0;
    return left_out;
}

// nothing in quarter k
void Blank(X86Context& ctx, uint32_t k) {
    const uint32_t port = g_mem + 0x100;
    Quarter(int(k));
    W32(port, 0), W32(port + 4, 0), W32(port + 8, 640), W32(port + 12, 480);
    G<float>(port + 16) = 0, G<float>(port + 20) = 1;
    CallGuest(ctx, 0x158DE0, {port});
    CallGuest(ctx, 0x15C560, {0, 0, 0xF0 /* the colour */, 0xFF101216, 0x3F800000, 0});
}

// One map for all, where the four screens meet or in the quarter three leave free: player 1's, the whole field standing
// still (+ 0x1760D). The game's own arrow is left out and drawn once for each of them in a colour of its own.
void DrawMap(X86Context& ctx, bool middle) {
    constexpr uint32_t kWhole = 0x1760D, kArrows = 0x14C58, kArrow = 0x14C80;
    constexpr float kX = 564, kY = 99, kAllY = 88;   // its middle in the first of two players' layout; with the morale
    const float size = middle ? 0.95f : 1.4f, at = middle ? 0.5f : 0.75f;
    constexpr uint8_t kColours[4][3] = {{0x40, 0xFF, 0x40}, {0xFF, 0x90, 0x20}, {0x30, 0xD0, 0xFF}, {0xFF, 0x60, 0xD0}};
    dw3::BattleHud(false);
    {
        std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
        auto& st = d3d::State();
        st.rhw_side_count = 0;   // all of it centred and nothing moved, so its pieces stay together
        st.rhw_shift = st.rhw_shift2 = st.rhw_shift_above = st.rhw_shift2_above = 0;
        const float x = dw3::BattleWide() ? 320 + (kX - 320) * 0.75f : kX;
        st.out_scale = size;
        st.out_x = at - size * x / 640, st.out_y = at - size * (middle ? kY : kAllY) / 480;
    }
    const uint32_t block = kMaps, entry = block + kArrows, packet = block + kArrow + R32(kBuffer) * 0xA0;
    const uint8_t whole = G<uint8_t>(block + kWhole), layout = G<uint8_t>(block + kMapLayout);
    const uint8_t shown[2] = {G<uint8_t>(entry + 5), G<uint8_t>(entry + 13)};
    const uint32_t marker = R32(entry), mine = g_mem + 0x200;
    G<uint8_t>(block + kWhole) = 1, G<uint8_t>(block + kMapLayout) = 0;
    G<uint8_t>(entry + 5) = G<uint8_t>(entry + 13) = 0;
    uint32_t from = Mark(ctx);
    if (G<uint16_t>(0x411928) != 0xA) CallGuest(ctx, 0x97F60, {0, kTwoPlayers});
    CallGuest(ctx, 0x90780, {0});
    Play(ctx, from);

    // XL's Beast Harness: the players' last horses, under the arrows
    from = Mark(ctx);
    for (uint32_t p = 0; p < 2; p++) dw3::XlBeastOnBigMap(ctx, block, List(), p, R32(kControls + p * kControlSize + kUnitAt));
    Play(ctx, from);

    uint8_t colours[2][3][3];
    const auto corner = [&](uint32_t j, uint32_t c) { return static_cast<uint8_t*>(HostPtr(packet + 0x28 + j * 0x40 + c * 0x10)); };
    for (uint32_t j = 0; j < 2; j++)
        for (uint32_t c = 0; c < 3; c++) std::memcpy(colours[j][c], corner(j, c), 3);
    W32(entry, mine), G<uint8_t>(entry + 5) = 1;
    for (uint32_t i = 4; i-- > 0;) {   // the players' over their bodyguards'
        const uint32_t unit = i < 2 ? R32(kControls + i * kControlSize + kMountAt) : g_shown[i - 2] ? g_unit[i - 2] : 0;
        if (!unit) continue;
        if (marker) std::memcpy(HostPtr(mine), HostPtr(marker), 0x40);
        G<float>(mine + 4) = F(unit + 0x160), G<float>(mine + 8) = F(unit + 0x168);
        G<float>(mine + 0x1C) = std::remainder(F(unit + 0x54), 6.2831853f);
        const uint32_t ebx = ctx.ebx;
        ctx.ebx = block;
        CallGuest(ctx, 0x8E780, {});
        ctx.ebx = ebx;
        for (uint32_t j = 0; j < 2; j++)   // each triangle as bright as it is
            for (uint32_t c = 0; c < 3; c++) {
                const uint32_t bright = std::max({colours[j][c][0], colours[j][c][1], colours[j][c][2]});
                for (uint32_t n = 0; n < 3; n++) corner(j, c)[n] = uint8_t(kColours[i][n] * bright / 255);
            }
        from = Mark(ctx);
        CallGuest(ctx, 0xE7390, {List(), packet, 0xA, 0, 0, 0});
        Play(ctx, from);
    }
    for (uint32_t j = 0; j < 2; j++)
        for (uint32_t c = 0; c < 3; c++) std::memcpy(corner(j, c), colours[j][c], 3);
    W32(entry, marker), G<uint8_t>(entry + 5) = shown[0], G<uint8_t>(entry + 13) = shown[1];
    G<uint8_t>(block + kWhole) = whole, G<uint8_t>(block + kMapLayout) = layout;
}

// The notices and dialogue (four_message.cpp), where they are over nobody's character: right under the map in the middle, or
// left of it in the quarter that is free. The game's window would be drawn a little later, over the map and both lower screens
void DrawMessage(X86Context& ctx, bool middle) {
    constexpr float kSize = 0.5f;
    g_message = false;
    const uint32_t flags = R32(kFlags);
    if (((flags & kPaused) && !(flags & kPausedView)) || (flags & kEvent)) return;   // as at 0x70EA3
    const bool wide = dw3::BattleWide(), beside = !middle && wide;   // (4:3 has no room beside the map: over its foot)
    int height = 0;
    const uint32_t from = Mark(ctx);
    if (!dw3::FourMessage(ctx, beside ? 234 : 374, height)) return;
    g_message = true;
    if (R32(List()) == from && !R32(List() + 8)) return;
    dw3::BattleHud(false);
    {
        std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
        auto& st = d3d::State();
        st.rhw_side_count = 0;   // all of it centred and nothing moved, as the map
        st.rhw_shift = st.rhw_shift2 = st.rhw_shift_above = st.rhw_shift2_above = 0;
        const float x = middle ? 0.5f : beside ? 0.575f : 0.75f, y = middle ? 0.6333f : beside ? 0.6111f : 0.985f - kSize * float(height) / 480;
        st.out_scale = kSize;
        st.out_x = x - kSize * float(dw3::kMessageMiddle) / 640, st.out_y = y - kSize * float(dw3::kMessageTop) / 480;
    }
    Play(ctx, from);
}

// one of the view tests (n arguments, the first the view) with the four cameras of the last frame: the nearest that sees it
bool InView(X86Context& ctx, uint32_t fn, uint32_t n) {
    static bool asking = false;
    if (asking || g_drawing || !g_drawn || !Wanted()) return false;   // drawing: the one camera
    uint32_t a[4] = {};
    for (uint32_t i = 0; i < n; i++) a[i] = R32(ctx.esp + 4 + i * 4);
    if (a[0] > 1) return false;
    const uint32_t matrix = kViewCull + a[0] * 0x40, wide = kCameras + a[0] * kCameraSize + 0xC4;
    Seen was;
    std::memcpy(was.matrix, HostPtr(matrix), sizeof(was.matrix));
    was.wide = R32(wide);
    const auto ask = [&](const Seen& s) {
        std::memcpy(HostPtr(matrix), s.matrix, sizeof(s.matrix));
        W32(wide, s.wide);
        return CallGuest(ctx, fn, a, n);
    };
    asking = true;
    const uint32_t guard = g_shown[a[0]] ? ask(g_seen[a[0] + 2]) : 0;
    uint32_t best = ask(g_seen[a[0]]);   // last, so the place it leaves is the player's view's
    if ((guard & 0xFFFF) && (!(best & 0xFFFF) || (guard & 0xFFFF) < (best & 0xFFFF))) best = guard;
    const uint32_t unit = g_shown[a[0]] ? Own(a[0]) : 0;
    const uint32_t place = a[fn == 0x46890 ? 2 : 1];
    if (!(best & 0xFFFF) && unit && (place == unit + 0x60 || place == unit + 0x160)) best = 1;   // never out of its own
    asking = false;
    std::memcpy(HostPtr(matrix), was.matrix, sizeof(was.matrix));
    W32(wide, was.wide);
    ctx.eax = best;
    return true;
}

// which bodyguards get a screen: as many as there are controllers more than the players', one gone for 3 seconds not
// counted any more; the one alone is the one that is steered
void Choose() {
    static int people = 0, gone = 0;
    const int n = std::min(dw3::FreeControllers(), 2);
    if (n >= people) gone = 0;
    if (n > people || (n < people && ++gone > 180)) {
        LOGI("four views: %d controllers besides the players'", n);
        people = n, gone = 0;
    }
    static uint32_t alone = 0;
    if (dw3::GuardPort(alone) < 0 && dw3::GuardPort(alone ^ 1) >= 0) alone ^= 1;
    for (uint32_t p = 0; p < 2; p++) g_shown[p] = g_ready[p] && (people == 2 || (people == 1 && p == alone));
}
}  // namespace

namespace dw3 {
void SoftResetInBattle();   // soft_reset.cpp
// a battle is over: nothing of it is left for the next, which may have the same units (an interim save continued)
void FourViewsForget() {
    for (uint32_t p = 0; p < 2; p++) g_unit[p] = 0, g_ready[p] = g_shown[p] = false, g_bars[p].unit = 0;
    for (auto& b : g_back) b = 0;
    for (auto& a : g_auto) a = false;
    g_drawn = false;
}
// where the characters are in the picture of view v (its place's +0x1250), which the bow's own aim goes by (0xB05F0): the last
// that was worked out may be the other camera's that shares the view
void AimPlaces(X86Context& ctx, uint32_t v, bool guard) {
    if (!g_drawn || !Wanted() || v > 1) return;
    const X86Context saved = ctx;
    const Seen& s = g_seen[guard ? v + 2 : v];
    const uint32_t matrix = kViewCull + v * 0x40, wide = kCameras + v * kCameraSize + 0xC4, wide_was = R32(wide), first = R32(0x3B0770 + v * 4);
    uint8_t was[0x40];
    std::memcpy(was, HostPtr(matrix), sizeof(was));
    std::memcpy(HostPtr(matrix), s.matrix, sizeof(s.matrix));
    W32(wide, s.wide);
    g_drawing = true;   // the one camera
    for (uint32_t i = 0; i < People(); i++) {
        const uint32_t m = first + i * 0x1280;
        if (!G<uint8_t>(m + 0xD0)) continue;
        // out of its picture: nothing to aim at
        if (!(CallGuest(ctx, 0x463B0, {v, R32(m + 0xC8) + 0x160, m + 0x1250}) & 0xFFFF))
            G<float>(m + 0x1250) = G<float>(m + 0x1254) = 1e6f, G<float>(m + 0x1258) = 1;
    }
    g_drawing = false;
    std::memcpy(HostPtr(matrix), was, sizeof(was));
    W32(wide, wide_was);
    ctx = saved;
}
bool GuardScreen(uint32_t player) { return g_drawn && player < 2 && g_shown[player]; }
// a bodyguard's screen: where its camera stands and looks, and whose it is (battle_sound.cpp)
bool GuardEye(uint32_t p, float eye[3], float target[3], uint32_t& unit) {
    if (!Wanted() || !GuardScreen(p)) return false;
    std::memcpy(eye, g_guard[p].bytes + 0x30, 12);   // (the camera is the first of what a Slot keeps)
    std::memcpy(target, g_guard[p].bytes + 0x40, 12);
    unit = Own(p);
    return true;
}
bool GuardBarsDrawn() { return g_guard_bars; }   // a bodyguard's bars are, in its player's place (xl_warrior.cpp)
void PlayerCamera(X86Context& ctx, uint32_t player, uint32_t unit) {
    CameraStickForget(player);
    Behind(ctx, player, unit);
}
int ScreenPlayer(uint32_t quarter) { return g_who[quarter & 3]; }
int ScreenBack(uint32_t quarter) { return ScreensUp() ? int(g_back[quarter & 3]) : 0; }   // (settings_ui.cpp writes it)
bool FourScreens() { return ScreensUp(); }
bool FourMessageDrawn() { return g_drawn && g_message; }   // (soft_reset.cpp leaves the game's window out)
bool MapMiddle() { return ScreensUp() && g_middle; }
bool ScreenAuto(uint32_t quarter) { return ScreensUp() && g_auto[quarter & 3]; }
// player's marker on a quarter: x and y in it (0 to 1, down), way: 0 it points down, 1 left, 2 right, 3 up
bool PlayerMark(uint32_t quarter, uint32_t player, float& x, float& y, int& way) {
    const uint64_t m = g_marks[quarter & 3][player & 3];
    if (!m || !ScreensUp()) return false;
    x = float(m & 0xFFFFF) / 20000, y = float(m >> 20 & 0xFFFFF) / 20000, way = int(m >> 40 & 3);
    return true;
}
// the player whose bodyguard's camera is being followed now (camera_stick.cpp), -1 none
int GuardFollowed() { return g_following; }
bool GuardDrawn() { return g_guard_drawn; }
// player p's bodyguard `unit` starts a True Musou: its camera's move, as 0x8B5F0 the player's. The one before it goes on the
// player's pile (0xE1430), which stays as it was, as in Follow
void GuardMusouCamera(X86Context& ctx, uint32_t p, uint32_t actor, uint32_t unit) {
    if (!GuardScreen(p) || !g_ready[p] || g_unit[p] != unit) return;
    if (const uint32_t mine = R32(unit + 0x1C0 + p * 4); mine && (G<uint8_t>(unit + 0x1B2) >> p & 1)) actor = mine;   // this view's
    const uint32_t pile = kPiled + p * 4, piled = R32(pile);
    Slot was;
    was.Save(p);
    g_guard[p].Load(p);
    if (!TrueMusouShot(p, true, actor, unit)) CallGuest(ctx, 0xE1EA0, {p});
    g_guard[p].Save(p);
    was.Load(p);
    W32(pile, piled);
}
bool GuardRecentring() { return g_following >= 0 && R32(g_mem + uint32_t(g_following) * 0x80 + 4); }
// a bodyguard's own view matrix in its player's place while its controller is read
void GuardViewSwap(uint32_t player) {
    if (!GuardScreen(player)) return;
    uint8_t* mine = g_guard[player].bytes + kCameraSize + 2 * 0x40;   // kView's place in Slot
    auto* view = static_cast<uint8_t*>(HostPtr(kView + player * 0x40));
    std::swap_ranges(view, view + 0x40, mine);
}
// its controller's Name / Health button
void GuardNames(uint32_t player) {
    if (!GuardScreen(player)) return;
    g_names[player] ^= 1;
    LOGI("four views: names and life bars %s on player %u's bodyguard's screen", g_names[player] ? "on" : "off", player + 1);
}
}  // namespace dw3

// [[hook]] at 0xB0301, both players' cameras moved: the bodyguards' the same way
void Dw3FourViewsCameras(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Wanted() || !Memory()) {
        g_ready[0] = g_ready[1] = false;
        g_slain[0] = g_slain[1] = 0;
        g_unit[0] = g_unit[1] = 0;
        g_shown[0] = g_shown[1] = false;
        return;
    }
    Slot was[2];
    was[0].Save(0), was[1].Save(1);
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t unit = dw3::GuardOf(p);
        const uint32_t cam = kCameras + p * kCameraSize;
        if (!unit) {
            g_unit[p] = g_bars[p].unit = 0;
            // beaten: the game's own camera for that (0xE5AD0, from 0xAFE80) closes in on the body. No body, or no camera
            // yet: it stays where it was
            const uint32_t body = g_ready[p] ? dw3::GuardFallen(p) : 0;
            if (body) {
                g_guard[p].Load(p);
                Kept(cam);
                if (body != g_slain[p]) {   // a camera move ends when a player falls (0x14FC1)
                    W32(cam + 0xB0, 0), W32(cam + 0xB4, 0), W32(cam + 0xA8, 0);
                    LOGI("four views: screen %u's camera closes in on its beaten bodyguard %08X, %.0f away", p + 3, body, Away(p, body));
                }
                Follow(ctx, p, body);
                CallGuest(ctx, 0xE36A0, {});
                g_guard[p].Save(p);
                was[p].Load(p);
            } else if (g_slain[p]) {
                LOGI("four views: screen %u's camera stays, the body is gone", p + 3);
            }
            g_slain[p] = body;
            continue;
        }
        g_slain[p] = 0;
        if (g_ready[p]) g_guard[p].Load(p);
        const bool fresh = !g_ready[p] || unit != g_unit[p] || Away(p, unit) > 2500;
        if (fresh) {
            if (unit != g_unit[p]) LOGI("four views: screen %u follows player %u's bodyguard %08X", p + 3, p + 1, unit);
            for (uint32_t i = 0; i < kControlSize; i += 4) W32(g_mem + p * 0x80 + i, 0);
            dw3::CameraStickForget(p + 2);
            Behind(ctx, p, unit);
            g_placed[p] = 0;
        } else {
            Kept(cam);
        }
        Follow(ctx, p, unit);
        CallGuest(ctx, 0xE36A0, {});
        if (const uint32_t n = g_placed[p]++; n == 0 || n == 60 || n == 300 || (n && n % 1800 == 0))
            LOGI("four views: screen %u's camera %.0f away, %.0f over the character, looking %.0f degrees down, tilt %.0f, "
                 "zoom %.0f, move %u, on a horse %d", p + 3, Away(p, unit),
                 F(unit + 0x164) - F(cam + 0x34), -F(cam + 0x20) * 57.29578f, dw3::CameraStickTilt(p + 2), F(cam + 0x98), R32(cam + 0xB0),
                 R32(unit + 0x38) != 0);
        g_guard[p].Save(p);
        was[p].Load(p);
        g_unit[p] = unit;
        g_ready[p] = true;
    }
    was[0].Load(0), was[1].Load(1);
    Choose();
    // decided: the game sees to the two players' models only (0xB0A20), and after the closing scene all are gone
    const uint32_t flags = R32(kFlags);
    if (!Decided() || (flags & 0x37800) || ((flags & 0xC) && !(flags & kPausedView))) return;
    const X86Context saved = ctx;
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t unit = g_shown[p] ? Own(p) : 0; unit && !(G<uint8_t>(unit + 0x1B2) >> p & 1)) CallGuest(ctx, 0x45080, {p, unit, 1});
    ctx = saved;
}

// [[hook]] at 0x7157C, the players just made to pose (0x70EF0): their bodyguards with a screen the same way, each at the place
// for it nearest to where it is. In Versus Mode two against two by the match's result: a player without models doesn't pose,
// its partner does
void Dw3FourViewsPose(X86Context& ctx, uint8_t* base) {
    (void)base;
    const bool teams = dw3::GuardTeams();
    if (!Wanted() || !Memory() || (G<uint16_t>(0x411928) == 9 && !teams) || (G<uint16_t>(0x411928) == 10 && !dw3::GuardChallenge())) return;
    const X86Context saved = ctx;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t unit = g_shown[p] ? Own(p) : 0;
        if (!unit) continue;
        const uint32_t player = R32(kControls + p * kControlSize + kMountAt);
        uint32_t motion = teams ? dw3::GuardTeamPose(p) : G<uint16_t>(player + 0x3C);
        if (dw3::GuardChallenge() && motion != 0x80 && motion != 0x84)   // its player lies there without models: as the other one
            motion = G<uint16_t>(R32(kControls + (p ^ 1) * kControlSize + kMountAt) + 0x3C);
        if (const uint32_t race = dw3::ChallengeMotion(p, true)) motion = race;
        const bool wins = motion == 0x80 || motion == 0x84, own = wins && OwnPose(ctx, p, unit);
        const uint32_t set = R32(unit + 0x20);
        const bool can = wins && set && R32(set + motion * 16 + 4);
        LOGI("four views: the battle is over, player %u's side motion %02X; bodyguard %08X (officer %u, beaten %u) %s", p + 1, motion, unit,
             G<uint8_t>(unit + 0x252), G<uint8_t>(unit + 0x24A), !can ? "stays as it is" : own ? "poses too, its own way" : "poses too, without a pose of its own");
        if (!can) continue;
        if (G<uint8_t>(unit + 0x24A)) {   // a beaten player gets up for it as well
            G<uint8_t>(unit + 0x24A) = 0, G<uint8_t>(unit + 0x24B) = 1;
            G<int16_t>(unit + 0x22C) = G<int16_t>(unit + 0x230);
            dw3::GuardStands(p);
        }
        g_unit[p] = unit;
        CallGuest(ctx, 0xDEFC0, {unit});   // off its horse
        const uint32_t at = g_mem + 0x300, yaw = g_mem + 0x310;
        CallGuest(ctx, 0x5EDB0, {unit + 0x60, at, yaw});
        G<float>(at + 12) = 1;
        dw3::ChallengePose(unit, at, F(yaw));
        for (uint32_t to : {0x60u, 0x160u, 0x170u}) std::memcpy(HostPtr(unit + to), HostPtr(at), 0x10);
        if (const uint32_t body = R32(unit + 0x34); body && R32(body + 8)) W32(R32(body + 8) + 0x20, 0), W32(R32(body + 8) + 0x28, 0);
        W32(unit + 0x1A8, 0), W32(unit + 0x54, R32(yaw)), W32(unit + 0x18, 0);
        Slot was;
        was.Save(p);
        if (g_ready[p]) g_guard[p].Load(p);
        CallGuest(ctx, 0xE2640, {p, at, R32(yaw)});
        g_guard[p].Save(p);
        was.Load(p);
        if (const uint32_t model = R32(unit + 0x1C0 + p * 4); model && (G<uint8_t>(unit + 0x1B2) >> p & 1)) G<uint16_t>(model + 0xD4) = 0xFFFF;
        CallGuest(ctx, 0x69920, {0, motion, unit});
    }
    ctx = saved;
}

// [[hook]] at 0x70CFF in the battle's draw, the number of views in ebx: with two all the screens are drawn here, and it goes
// on after its loop
bool Dw3FourViews(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::SoftResetInBattle();   // the game's own loop says so at its viewport, which these views don't come to: without it
                                // the keyboard keeps its menu keys
    const uint32_t flags = R32(kFlags);
    if (ctx.ebx != 2 || !Wanted() || !(g_shown[0] || g_shown[1]) || !Memory()) {
        g_drawn = false;   // one view: the game's own choice of models again
        for (auto& b : g_back) b = 0;
        for (auto& a : g_auto) a = false;
        NoMarks(0);
        return false;
    }
    static bool said = false;
    if (!said) LOGI("four views: drawn (state %08X)", flags);
    said = true;

    const bool left_out = LeaveOut();
    NoteSpeed(left_out);
    if (left_out) {
        d3d::SkipPicture();
        dw3::BattleHud(false);
        return true;
    }

    // screen by screen: whose view, the quarter it is on
    struct Screen {
        uint32_t v;
        bool guard;
        uint32_t k;
    } screens[4] = {{0, false, 0}, {1, false, 1}};
    uint32_t n = 2;
    for (uint32_t p = 0; p < 2; p++)
        if (g_shown[p]) screens[n] = {p, true, n}, n++;
    const bool middle = n == 4;   // the map's place
    g_middle = middle;
    for (uint32_t i = 0; i < n; i++) g_who[i] = int(screens[i].v + (screens[i].guard ? 2 : 0));
    for (uint32_t i = 0; i < 4; i++)
        g_back[i] = i >= n ? 0 : !screens[i].guard ? dw3::PlayerBack(screens[i].v) : g_unit[screens[i].v] ? 0 : dw3::GuardBack(screens[i].v);
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t unit = i < n && screens[i].guard && !Decided() ? g_unit[screens[i].v] : 0;
        g_auto[i] = unit && dw3::GuardPort(screens[i].v) >= 0 && !dw3::GuardSteered(unit);
    }

    Slot was[2];
    was[0].Save(0), was[1].Save(1);
    const uint32_t timer = R32(kTimerSplit);
    uint8_t maps[2];
    for (uint32_t p = 0; p < 2; p++) maps[p] = G<uint8_t>(kMaps + p * kMapSize + kMapLayout);
    g_drawing = true;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t v = screens[i].v, k = screens[i].k, cam = kCameras + v * kCameraSize;
        const bool guard = screens[i].guard;
        Seen& seen = g_seen[guard ? v + 2 : v];
        if (guard) g_guard[v].Load(v);
        for (uint32_t j = 0; j < 6; j++) W32(cam + 0xCC + j * 4, kLayout[j]);
        G<float>(cam + 0x98) -= F(0x1D2D08);   // a half's view is this much wider (degrees)
        CallGuest(ctx, 0xE36A0, {});
        std::memcpy(seen.matrix, HostPtr(kViewCull + v * 0x40), sizeof(seen.matrix));
        seen.wide = R32(cam + 0xC4);

        W32(kFlags, R32(kFlags) & ~kTwoPlayers);
        W32(kTimerSplit, 0);
        G<uint8_t>(kMaps + v * kMapSize + kMapLayout) = 2;
        Quarter(int(k));
        dw3::BattleHud(true);
        const uint32_t from = Mark(ctx);
        DrawView(ctx, v, !guard);
        PlaceMarks(k, guard ? v + 2 : v);
        (guard ? g_guard[v] : was[v]).SaveDrawn(v);
        g_states.Save();
        Play(ctx, from);
        W32(kFlags, R32(kFlags) | kTwoPlayers);
        if (guard) DrawGuardDisplays(ctx, v, k);
        else DrawDisplays(ctx, v, timer, middle);
        PlainLook();
        W32(kTimerSplit, timer);
        G<uint8_t>(kMaps + v * kMapSize + kMapLayout) = maps[v];
        Cross(v, 0);
        g_states.Load();
        was[v].Load(v);
    }
    g_states.Save();
    if (!middle) Blank(ctx, 3);
    NoMarks(n);
    g_drawn_at = R32(kFlags) & kPaused ? 0 : Ms();
    DrawMap(ctx, middle);
    DrawMessage(ctx, middle);
    g_states.Load();
    g_drawing = false;
    Quarter(-1);
    dw3::BattleHud(false);   // what comes after spans both players' halves
    g_drawn = true;
    return true;
}

// [[hook]] at 0x47269, a view's list of who is in it (esi: unit, how near; +0x200 their number; ebx the view), the farthest
// about to lose their places: the bodyguard with this screen as near as can be
void Dw3FourViewsFirst(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_drawn || !Wanted() || ctx.ebx > 1 || !g_shown[ctx.ebx]) return;
    const uint32_t unit = Own(ctx.ebx);
    if (!unit) return;
    const uint32_t n = std::min(R32(ctx.esi + 0x200), 0x40u);
    for (uint32_t i = 0; i < n; i++)
        if (R32(ctx.esi + i * 8) == unit) G<uint16_t>(ctx.esi + i * 8 + 4) = 1;
}

// [[hook]]s at the entries of 0x465E0(view, place) and 0x46740(view, place), before one gets a place
bool Dw3FourViewsNewPeople(X86Context& ctx, uint8_t* base) {
    (void)base;
    return InView(ctx, 0x465E0, 2);
}
bool Dw3FourViewsNewOthers(X86Context& ctx, uint8_t* base) {
    (void)base;
    return InView(ctx, 0x46740, 2);
}

// [[hook]]s at the entries of 0x463B0(view, place, out) and 0x46890(view, kind, place, out)
bool Dw3FourViewsPeople(X86Context& ctx, uint8_t* base) {
    (void)base;
    return InView(ctx, 0x463B0, 3);
}
bool Dw3FourViewsOthers(X86Context& ctx, uint8_t* base) {
    (void)base;
    return InView(ctx, 0x46890, 4);
}

// [[hook]] at 0x68285, the full screen effects that copy the picture, the state in eax: left out as in split screen
void Dw3FourViewsCopies(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_drawing) ctx.eax |= kTwoPlayers;
}

// [[hook]] at 0x18110(position, kind), how much quieter a sound is for how far it is from the two views (hundredths of a
// dB, -10000 not heard): the bodyguards' views hear too
bool Dw3FourViewsHear(X86Context& ctx, uint8_t* base) {
    (void)base;
    static bool asking = false;
    const uint32_t kind = R32(ctx.esp + 8);
    if (asking || !g_drawn || !Wanted() || kind == 1 || kind == 3 || kind == 8 || kind > 0xC) return false;   // a player's own
    const uint32_t place = R32(ctx.esp + 4);
    asking = true;
    const int32_t players = int32_t(CallGuest(ctx, 0x18110, {place, kind}));
    uint8_t ears[0x80];
    std::memcpy(ears, HostPtr(kEar), sizeof(ears));
    for (uint32_t p = 0; p < 2; p++)
        if (g_shown[p]) std::memcpy(HostPtr(kEar + p * 0x40), g_guard[p].bytes + Slot::kDrawn + 0x40, 0x40);
    const int32_t guards = int32_t(CallGuest(ctx, 0x18110, {place, kind}));
    std::memcpy(HostPtr(kEar), ears, sizeof(ears));
    asking = false;
    ctx.eax = uint32_t(std::max(players, guards));
    return true;
}

// [[hook]] at 0xDA6B9, a unit (edi) beaten by one that is no player (esi): the steered bodyguards' K.O.s
void Dw3FourViewsKo(X86Context& ctx, uint8_t* base) {
    (void)base;
    for (uint32_t p = 0; p < 2; p++)
        if (g_unit[p] && ctx.esi == g_unit[p]) g_bars[p].kos++;
}

// [[hook]] at 0x157A6, a unit (ebx) has hit another (esi; the game notes a player's enemy here, 0xDA7C0)
void Dw3FourViewsHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    for (uint32_t p = 0; p < 2; p++)
        if (g_unit[p] && ctx.ebx == g_unit[p] &&
            (G<uint8_t>(ctx.ebx + 0x244) != G<uint8_t>(ctx.esi + 0x244) || dw3::GuardRivals(ctx.ebx, ctx.esi))) {
            g_bars[p].enemy[0] = G<uint8_t>(ctx.esi + 0x243);
            g_bars[p].enemy[1] = G<uint8_t>(ctx.esi + 0x248);
        }
}

// Squads far from both players are only numbers (0x112D0, 0x11210: 3 cells of 1000): those near a bodyguard with a screen
// are there as well.
bool NearGuard(uint32_t x, uint32_t z) {
    for (uint32_t p = 0; p < 2; p++)
        if (dw3::GuardScreen(p) && g_unit[p] && std::abs(int(G<uint8_t>(g_unit[p] + 0x22A)) - int(x)) <= 3 &&
            std::abs(int(G<uint8_t>(g_unit[p] + 0x22B)) - int(z)) <= 3)
            return true;
    return dw3::GuardFreeNear(x, z);
}
// [[hook]] at 0x113CE, a squad whose cell (bl, [esp + 0x11]) is near no player (on_true 0x113D6: near)
bool Dw3FourViewsSquad(X86Context& ctx, uint8_t* base) {
    (void)base;
    return NearGuard(ctx.ebx & 0xFF, G<uint8_t>(ctx.esp + 0x11));
}
// [[hook]] at 0x112B1, a unit (edi) near none about to be told so (eax 0; 1 near)
void Dw3FourViewsUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (NearGuard(G<uint8_t>(ctx.edi + 0x22A), G<uint8_t>(ctx.edi + 0x22B))) ctx.eax = 1;
}

// The bodyguards' K.O.s in an interim save (X, 26 Dec: "KOs for P3/P4 reset when reloading"): the game's save has its two
// players' only. xl_items.bin, "FVKO": theirs, and the players' then, by which a Continue knows it is that save
namespace {
struct Kos {
    uint32_t guards[2] = {}, players[2] = {};
} g_kos_saved;
uint32_t g_kos_next[2] = {};   // what the battle about to load starts with
}  // namespace
namespace dw3 {
uint32_t FourViewsKos(uint32_t p) { return g_bars[p].kos; }   // guard_pause.cpp
int FourViewsGuard(uint32_t unit) { return !unit ? -1 : unit == g_unit[0] ? 0 : unit == g_unit[1] ? 1 : -1; }   // guard_tally.cpp
void FourViewsKosSaved() {
    for (uint32_t p = 0; p < 2; p++) g_kos_saved.guards[p] = g_bars[p].kos, g_kos_saved.players[p] = R32(kKoCount + p * kPlayerStride);
    LOGI("four views: interim save: the bodyguards' K.O.s %u, %u", g_kos_saved.guards[0], g_kos_saved.guards[1]);
}
void FourViewsKosWrite(std::ostream& f) {
    const uint8_t h[6] = {'F', 'V', 'K', 'O', 1, sizeof(Kos)};
    f.write(reinterpret_cast<const char*>(h), sizeof(h));
    f.write(reinterpret_cast<const char*>(&g_kos_saved), sizeof(g_kos_saved));
}
void FourViewsKosRead(std::istream& f) {
    uint8_t h[6], d[255];
    g_kos_saved = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, "FVKO", 4) || h[4] < 1 || h[5] < sizeof(Kos) ||
        !f.read(reinterpret_cast<char*>(d), h[5]))
        return;   // a file from before it
    std::memcpy(&g_kos_saved, d, sizeof(g_kos_saved));
}
// the battle runner starts; a Continue: the players are as saved
void FourViewsKosStart(bool resumed) {
    const bool same = resumed && R32(kKoCount) == g_kos_saved.players[0] && R32(kKoCount + kPlayerStride) == g_kos_saved.players[1];
    for (uint32_t p = 0; p < 2; p++) g_kos_next[p] = same ? g_kos_saved.guards[p] : 0;
    if (resumed) LOGI("four views: continued, the bodyguards' K.O.s %u, %u%s", g_kos_next[0], g_kos_next[1], same ? "" : " (another save's)");
}
}  // namespace dw3

// [[hook]] at 0x6E4C2 in Musou Mode's battle runner (0x6E4A0, esi its arg: -1 a Continue, the players just restored by 0xBB0A0);
// the other modes' is Dw3XlWarriorContinue's
void Dw3FourViewsMusouStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::FourViewsKosStart(ctx.esi == 0xFFFFFFFFu);
    dw3::GuardMapStart(ctx.esi == 0xFFFFFFFFu);
    dw3::JoinStart(ctx.esi == 0xFFFFFFFFu);
}

// [[hook]] at 0x8A200, a battle's displays made
void Dw3FourViewsBattle(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::GuardMapBattle();
    for (uint32_t p = 0; p < 2; p++) {
        Bars& b = g_bars[p];
        b.unit = 0, b.kos = g_kos_next[p], b.enemy[0] = 9, b.enemy[1] = 0x4A;
        g_kos_next[p] = 0;
    }
    g_names[0] = g_names[1] = 0;
}

// [[hook]] at 0x8AF08, a player's attack with the third element about to draw its trail, copies of the character in 13 meshes of
// their own (0x42381C). 0x8A670 makes those for one player only, and with two nothing is drawn there; but each of our screens
// is drawn as one player's: it wrote through a null pointer (X's crash, 25 Dec). None made: no trail (on_true 0x8B1E2)
bool Dw3NoTrail(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return R32(0x42381C) == 0;
}

// [[hook]] at 0x75230, two characters of a view about to be pushed apart (0x75080; esi, edi their models): not those that pose.
// The place for it is one for a whole part of the map (0x5EDB0), and the game leaves only its two players alone there: a
// bodyguard was pushed up against its own camera, the players away from theirs (X's battle, 25 Dec)
bool Dw3PosersMeet(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Decided() && Wanted() && (Poses(R32(ctx.esi + 0xC8)) || Poses(R32(ctx.edi + 0xC8)));
}
