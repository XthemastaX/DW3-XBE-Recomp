// Arrows (26 Dec 2026) for players 3 and 4 on the 3D map (the pause menu's, and the battle's history on the
// results screen), like the green ones of players 1 and 2.
//
// The 3D map draws a list of markers (0x29150): each a record of 0x30 bytes, + 0 its turn, + 0x10 its place (the battle's / 100;
// the height is looked up), + 0x20 shown, + 0x24 the model, + 0x28 its size, + 0x2C how (0 plain, 1 pulsing, 2 not yet). The
// players' are 0x310460 and 0x310490, model 4 of file 0x29F ([0x310084]: 16 bytes a model, the first word where it is from there).
// The green is in the model, three floats a corner, so a tint can't change it: two copies with other colours. A model is asked for
// by its number, and one far past the file's leads to ours.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>
#include <utility>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool& GuardPlayers();                // guard_players.cpp
uint32_t GuardOf(uint32_t player);   // the bodyguard played, with
int GuardPort(uint32_t player);      // the controller that has it, used or not: -1 none, or it is beaten
}

namespace {
using ::kernel::G;
using ::kernel::HostPtr;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMarks = 0x310460, kMark = 0x30, kModels = 0x310084, kArrow = 4;
constexpr uint32_t kDrawMark = 0x29050;   // (matrix), eax the record
constexpr uint32_t kModelRoom = 0x400;
// in our memory: for each of the two a line of a model table, a record and the model
constexpr uint32_t kLine = 0, kRecord = 0x20, kModel = 0x100;
constexpr float kColours[2][3] = {{0.0f, 1.0f, 0.8f}, {0.72f, 1.0f, 0.0f}};   // teal, yellow-green: of the green's brightness
uint32_t g_mem = 0;
uint32_t g_size = 0;   // of the arrow's model, once it is copied

// the arrow's size in bytes, 0 when it isn't what we know: one mesh, its pieces one after the other
uint32_t ArrowSize(uint32_t at) {
    if (R32(at) != 0xFFFFFFFF || R32(at + 8) == 0 || R32(at + 8) > 8) return 0;
    uint32_t p = at + 0x10;
    for (uint32_t n = R32(at + 8); n--;) {
        const uint32_t size = R32(p + 0x10) * 16;
        if (size < 0x30 || p + size > at + kModelRoom) return 0;
        p += size;
    }
    return p - at;
}

// a copy of it in player p's colour: in each piece, three floats a corner, the places and then as many colours
void Paint(uint32_t at, const float (&colour)[3]) {
    uint32_t p = at + 0x10;
    for (uint32_t n = R32(at + 8); n--;) {
        const uint32_t end = p + R32(p + 0x10) * 16;
        for (uint32_t s = p + 0x24; s < end;) {
            const uint32_t word = R32(s), kind = word >> 24, many = word >> 16 & 0xFF;
            const uint32_t floats = kind == 0x6C ? 4 : kind == 0x68 ? 3 : kind == 0x64 ? 2 : 1;
            s += 4;
            if (s + many * floats * 4 > end) break;
            if (kind == 0x68)
                for (uint32_t i = many / 2; i < many; i++) {
                    const uint32_t c = s + i * 12;
                    // what is white in it stays (the tip's highlight)
                    const float white = std::min({G<float>(c), G<float>(c + 4), G<float>(c + 8)});
                    const float bright = std::max({G<float>(c), G<float>(c + 4), G<float>(c + 8)}) - white;
                    for (uint32_t k = 0; k < 3; k++) G<float>(c + k * 4) = white + bright * colour[k];
                }
            s += many * floats * 4;
        }
        p = end;
    }
}

bool Models(uint32_t file) {
    if (!g_mem) {
        uint32_t at = 0, size = 0x1000;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at) return false;
        g_mem = at;
    }
    if (!g_size) {
        const uint32_t arrow = file + R32(file + kArrow * 16);
        const uint32_t size = ArrowSize(arrow);
        if (!size) {
            static bool said = false;
            if (!said) LOGW("guard map: the players' arrow isn't the one known, none for players 3 and 4");
            said = true;
            return false;
        }
        for (uint32_t p = 0; p < 2; p++) {
            const uint32_t mine = g_mem + kModel + p * kModelRoom;
            std::memcpy(HostPtr(mine), HostPtr(arrow), size);
            Paint(mine, kColours[p]);
        }
        g_size = size;
    }
    for (uint32_t p = 0; p < 2; p++) W32(g_mem + kLine + p * 16, g_mem + kModel + p * kModelRoom - file);
    return true;
}
}  // namespace

// ---- the battle's history on the results screen ----
// It is the same map (0xB3620 draws it) with the players' places as the game noted them, a map square a minute
// (0x40F982 + side * 0x1B00 + player * 0x240, by 0x87200). There is no such note of the bodyguards: here where each of the two
// was every ten seconds, from when a controller had it, and that it was beaten. [0x547568] is the moment shown (30 a second).
// An interim save keeps the two players' in the game's own block, these in xl_items.bin ("GMAP").
namespace {
constexpr uint32_t kTime = 0x411798, kStage = 0x4117A4, kHistoryAt = 0x547568;
constexpr uint32_t kStep = 300, kMost = 108000 * 3 / kStep + 1;   // three hours, as the history
constexpr uint16_t kNowhere = 0xFFFF;
struct Spot {
    uint16_t x = kNowhere, z = kNowhere;   // / 4: a map is up to 160000 long
};
struct Pair {
    Spot of[2];
};
static_assert(sizeof(Pair) == 8);
struct Track {
    uint32_t time = 0, stage = 0;   // of the interim save it belongs to
    std::vector<Pair> spots;
};
std::vector<Pair> g_track;   // this battle's, or the last one's: its history comes after it
Track g_track_saved;
std::vector<Pair> g_track_next;   // what the battle about to load starts with
bool g_history = false;           // the map being drawn is the history's

uint32_t Played(uint32_t p) { return dw3::GuardPort(p) >= 0 ? dw3::GuardOf(p) : 0; }

// where bodyguard p was at this moment, and which way it went
bool Then(uint32_t p, uint32_t time, float& x, float& z, float& yaw) {
    const uint32_t i = std::min(time / kStep, uint32_t(g_track.size()) - 1);
    const auto there = [&](uint32_t k) { return k < g_track.size() && g_track[k].of[p].x != kNowhere; };
    if (g_track.empty() || !there(i)) return false;
    const auto way = [&](uint32_t k, float& dx, float& dz) {   // to its next place, none when it stays about where it is
        if (!there(k) || !there(k + 1)) return false;
        const Spot a = g_track[k].of[p], b = g_track[k + 1].of[p];
        dx = (float(b.x) - float(a.x)) * 4, dz = (float(b.z) - float(a.z)) * 4;
        const float far = std::hypot(dx, dz);
        return far >= 300 && far < 15000;   // further: put there, not gone there
    };
    float dx = 0, dz = 0;
    x = g_track[i].of[p].x * 4.0f, z = g_track[i].of[p].z * 4.0f;
    if (way(i, dx, dz)) {
        const float part = std::min(float(time - i * kStep) / kStep, 1.0f);
        x += dx * part, z += dz * part;
    } else {   // as it last went, else as it will
        bool found = false;
        for (uint32_t k = i; k-- > 0 && !found;) found = way(k, dx, dz);
        for (uint32_t k = i + 1; k < g_track.size() && !found; k++) found = way(k, dx, dz);
        if (!found) dx = 0, dz = 1;
    }
    yaw = std::atan2(dx, dz);
    return true;
}

// player p + 3's arrow, as big as `like`'s
void Arrow(X86Context& ctx, uint32_t p, uint32_t like, float x, float z, float yaw) {
    const uint32_t file = R32(kModels), mine = g_mem + kRecord + p * kMark;
    std::memset(HostPtr(mine), 0, kMark);
    G<float>(mine + 4) = yaw;
    G<float>(mine + 0xC) = 1;
    G<float>(mine + 0x10) = x * 0.01f;
    G<float>(mine + 0x18) = z * 0.01f;
    G<float>(mine + 0x1C) = 1;
    W32(mine + 0x20, 1);
    W32(mine + 0x24, (g_mem + kLine + p * 16 - file) >> 4);
    W32(mine + 0x28, R32(like + 0x28));
    const X86Context saved = ctx;
    ctx.eax = mine;
    ::kernel::CallGuest(ctx, kDrawMark, {saved.esp + 0x20});
    ctx = saved;
}
}  // namespace

namespace dw3 {
// each frame of a battle that runs (guard_players.cpp)
void GuardMapNote() {
    const uint32_t i = R32(kTime) / kStep;
    if (i < g_track.size() || i >= kMost) return;
    // a scene in between: as before it; at the start of it all: not known, a save from before this
    while (g_track.size() < i) g_track.push_back(g_track.empty() ? Pair{} : Pair(g_track.back()));
    Pair now;
    for (uint32_t p = 0; p < 2; p++)
        if (const uint32_t unit = Played(p)) {
            const auto part = [](float v) { return uint16_t(std::clamp(v / 4, 0.0f, 65534.0f)); };
            now.of[p].x = part(G<float>(unit + 0x160)), now.of[p].z = part(G<float>(unit + 0x168));
        }
    g_track.push_back(now);
}
void GuardMapSaved() {
    g_track_saved = {R32(kTime), G<uint8_t>(kStage), g_track};
    LOGI("guard map: interim save: %u places of the bodyguards", uint32_t(g_track.size()));
}
// the battle runner starts; a Continue: the clock is as saved
void GuardMapStart(bool resumed) {
    const bool same = resumed && g_track_saved.time == R32(kTime) && g_track_saved.stage == G<uint8_t>(kStage);
    g_track_next = same ? g_track_saved.spots : std::vector<Pair>{};
    if (resumed) LOGI("guard map: continued with %u places%s", uint32_t(g_track_next.size()), same ? "" : " (another save's)");
}
void GuardMapBattle() { g_track = std::move(g_track_next), g_track_next.clear(); }   // the battle loads
void GuardMapWrite(std::ostream& f) {
    const uint32_t head[5] = {0x50414D47 /* GMAP */, 1, g_track_saved.time, g_track_saved.stage, uint32_t(g_track_saved.spots.size())};
    f.write(reinterpret_cast<const char*>(head), sizeof(head));
    if (head[4]) f.write(reinterpret_cast<const char*>(g_track_saved.spots.data()), std::streamsize(head[4] * sizeof(Pair)));
}
void GuardMapRead(std::istream& f) {
    uint32_t head[5];
    g_track_saved = {};
    if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != 0x50414D47 || head[1] != 1 || head[4] > kMost) return;
    std::vector<Pair> spots(head[4]);
    if (head[4] && !f.read(reinterpret_cast<char*>(spots.data()), std::streamsize(head[4] * sizeof(Pair)))) return;
    g_track_saved = {head[2], head[3], std::move(spots)};
}
}  // namespace dw3

// [[hook]] at 0xB3643, the history's map about to be drawn (0x29150)
void Dw3GuardMapHistory(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    g_history = true;
}

// [[hook]] at 0x291FA in the 3D map's draw, the players' arrows just drawn (the map's matrix at esp + 0x20)
void Dw3GuardMapMarks(X86Context& ctx, uint8_t* base) {
    (void)base;
    const bool history = std::exchange(g_history, false);
    const uint32_t file = R32(kModels);
    if (!dw3::GuardPlayers() || !file || (file & 15)) return;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t own = kMarks + p * kMark, like = R32(own + 0x20) ? own : kMarks + (p ^ 1) * kMark;
        if (!R32(like + 0x20)) continue;
        if (history) {
            float x, z, yaw;
            if (Then(p, R32(kHistoryAt), x, z, yaw) && Models(file)) Arrow(ctx, p, like, x, z, yaw);
            continue;
        }
        // as the players' own: not on the map before a battle, where they aren't shown yet
        const uint32_t unit = Played(p);
        if (!unit || R32(like + 0x2C) == 2 || !Models(file)) continue;
        const float x = G<float>(unit + 0x160), z = G<float>(unit + 0x168);
        static uint32_t said[2] = {};
        if (said[p] != unit) LOGI("guard map: player %u's arrow on the 3D map, bodyguard %08X at %.0f, %.0f", p + 3, unit, x, z);
        said[p] = unit;
        Arrow(ctx, p, like, x, z, G<float>(unit + 0x54));
    }
}
