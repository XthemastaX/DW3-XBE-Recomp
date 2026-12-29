// Battle themes that follow the battle, as Dynasty Warriors: Origins plays them (X and Lee, 23 Dec). An Origins battle
// theme is five sounding layers that play together: 2 lead, 3 bass, 4 drum kit, 5 percussion, 6 orchestra (its layer 1
// is silent: what the game drives its songs without versions by). Its states and their layers, from Lee:
//   Normal 2-6 | State 1: 2 3 4 | State 2: 2 3 4 5 (how many are around the player) | Out of combat: 2 5, 3 and 4 at 56%
//   Duel: 4 5 | Rage: 3 4 5 | Climax: 2 3 4, 5 and 6 at 200% | Paused: 2 3
// When each plays is Origins' code, which wasn't read; in DW3 (kStates, Look):
//   paused    the pause screen
//   rage      your Musou attack
//   climax    the enemy commander is near you
//   duel      an enemy officer close, hardly anyone else around
//   normal / state 2 / state 1 / out of combat   by the enemies near you
//
// The tracks: tools\music\import_origins_music.py writes music\dworigins\layers\<track>.lay beside the full mix (the
// layout is in its docstring). The full mix is what plays without them. The player can hold one state (MusicLayersHeld).
//
// How: the game reads some 2 s of music ahead, so layers mixed at the read would follow late. The game streams the full
// mix's file as ever (its length, loop, fades and volume are the game's), but each ADPCM block it reads is replaced by a
// mark, its number in the track (MusicLayersRead). When the sound mixer comes to play a block it asks here for the
// samples (audio::SetBlockDecoder), and gets that place of the layers mixed as the battle is at that moment.
// The mix is as loud as the full mix file: its gain, then a limiter like loudness.py's (a gain a block, falling over
// the 4 blocks before a peak, easing back after it).
#include "game/music_layers.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <vector>

#include "audio/audio.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool InBattle();   // src/game/soft_reset.cpp

namespace {
using ::kernel::G;
using ::kernel::R32;

int g_held = -1;   // the State the player picked, or -1: as the battle is

constexpr uint32_t kLayers = 5, kBlock = 72, kFrames = 64, kLook = 4, kKept = 16;
constexpr float kCeiling = 0.966f * 32767.0f;   // -0.3 dB
constexpr float kBlockSeconds = 64.0f / 44100.0f;
constexpr char kMark[8] = {'\x7F', 'D', 'W', '3', 'L', 'A', 'Y', '\x7F'};

enum State : int { kNormal, kOne, kTwo, kOut, kDuel, kRage, kClimax, kPaused, kStateCount };
struct StateInfo {
    const char* name;
    float level[kLayers];   // layers 2..6
    float all;              // the whole mix (climax: its doubled layers would only drive the limiter)
    float fade;             // seconds to come in
};
constexpr StateInfo kStates[kStateCount] = {
    {"Normal", {1, 1, 1, 1, 1}, 1, 1.2f},
    {"State 1 (a few enemies)", {1, 1, 1, 0, 0}, 1, 1.5f},
    {"State 2 (more enemies)", {1, 1, 1, 1, 0}, 1, 1.5f},
    {"Out of combat", {1, 0.56f, 0.56f, 1, 0}, 1, 2.0f},
    {"Duel", {0, 0, 1, 1, 0}, 1, 0.6f},
    {"Rage", {0, 1, 1, 1, 0}, 1, 0.25f},
    {"Climax", {1, 1, 1, 2, 2}, 0.8f, 0.8f},
    {"Paused", {1, 1, 0, 0, 0}, 1, 0.3f},
};
const MusicLayersState kMenu[] = {   // as kStates
    {"normal", "Normal", "all instruments"},
    {"state1", "State 1", "lead, bass and drums"},
    {"state2", "State 2", "lead, bass, drums and percussion"},
    {"out", "Out of combat", "lead and percussion, soft bass and drums"},
    {"duel", "Duel", "drums and percussion"},
    {"rage", "Rage", "bass, drums and percussion"},
    {"climax", "Climax", "all, percussion and orchestra up"},
    {"paused", "Paused", "lead and bass"},
};
static_assert(std::size(kMenu) == kStateCount);
std::atomic<int> g_state{kOut};

// ---- the mix (on the sound thread) ----

struct Set {
    std::string name;
    uint32_t id = 0, blocks = 0, loop = 0;
    float gain = 1;
    std::vector<uint8_t> data;   // blocks x layers x 72
};
std::mutex g_mutex;                    // the two below
std::shared_ptr<const Set> g_set;      // the track being read
std::shared_ptr<const Set> g_before;   // the one before it: the game's buffers may still hold its marks
uint32_t g_next_id = 1;
std::atomic<bool> g_playing{false};    // a layered track is the battle's music

const int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
const int kStep[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
                       31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
                       130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
                       544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
                       2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
                       9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

// a stereo ADPCM block's 64 samples a channel, interleaved
void Decode(const uint8_t* b, float* out) {
    for (int c = 0; c < 2; c++) {
        int pred = int16_t(b[c * 4] | b[c * 4 + 1] << 8), idx = std::min<int>(b[c * 4 + 2], 88);
        out[c] = float(pred);
        const uint8_t* d = b + 8 + c * 4;
        for (int j = 0; j < 63; j++) {
            int n = (d[(j >> 3) * 8 + ((j & 7) >> 1)] >> ((j & 1) * 4)) & 15, step = kStep[idx], diff = step >> 3;
            if (n & 1) diff += step >> 2;
            if (n & 2) diff += step >> 1;
            if (n & 4) diff += step;
            pred = std::clamp(n & 8 ? pred - diff : pred + diff, -32768, 32767);
            idx = std::clamp(idx + kIndex[n & 7], 0, 88);
            out[(j + 1) * 2 + c] = float(pred);
        }
    }
}

struct Decoded {   // a block's layers
    uint32_t block = ~0u;
    float x[kLayers][kFrames * 2];
};
struct Mixed {   // a block played: the mixer asks for some of them again
    uint32_t block = ~0u;
    int16_t x[kFrames * 2];
};
struct Mixer {   // the sound thread's alone
    uint32_t id = 0;
    Decoded ahead[kLook + 2];
    uint32_t ahead_at = 0;
    Mixed kept[kKept];
    uint32_t kept_at = 0;
    float level[kLayers] = {};
    float limit = 1;
    bool fresh = true;
} g_mix;

const Decoded& Ahead(const Set& s, uint32_t block) {
    for (const Decoded& d : g_mix.ahead)
        if (d.block == block) return d;
    Decoded& d = g_mix.ahead[g_mix.ahead_at++ % std::size(g_mix.ahead)];
    d.block = block;
    for (uint32_t l = 0; l < kLayers; l++) Decode(&s.data[(size_t(block) * kLayers + l) * kBlock], d.x[l]);
    return d;
}

// what the limiter allows a block at these levels
float Need(const Set& s, uint32_t block, const float* level) {
    const Decoded& d = Ahead(s, block);
    float peak = 1;
    for (uint32_t i = 0; i < kFrames * 2; i++) {
        float x = 0;
        for (uint32_t l = 0; l < kLayers; l++) x += d.x[l][i] * level[l];
        peak = std::max(peak, std::fabs(x));
    }
    return std::min(1.0f, kCeiling / (peak * s.gain));
}

void Mix(const Set& s, uint32_t block, int16_t* out) {
    const StateInfo& st = kStates[g_state.load(std::memory_order_relaxed)];
    float from[kLayers], to[kLayers];
    for (uint32_t l = 0; l < kLayers; l++) {
        const float want = st.level[l] * st.all, step = kBlockSeconds / st.fade;
        if (g_mix.fresh) g_mix.level[l] = want;
        from[l] = g_mix.level[l];
        to[l] = from[l] + std::clamp(want - from[l], -step, step);
    }
    // the levels only step by a thousandth a block: the higher of the two is good for the blocks ahead too
    float high[kLayers];
    for (uint32_t l = 0; l < kLayers; l++) high[l] = std::max(from[l], to[l]);
    const float now = Need(s, block, high);
    float g = g_mix.fresh ? now : std::min(g_mix.limit, now);
    float end = std::min(now, g + (1 - g) * 0.1f);
    uint32_t b = block;
    for (uint32_t k = 1; k <= kLook; k++) {
        b = b + 1 < s.blocks ? b + 1 : s.loop;
        const float need = Need(s, b, high);
        if (need < g) end = std::min(end, g + (need - g) / float(k));
        else end = std::min(end, need);
    }
    const Decoded& d = Ahead(s, block);
    for (uint32_t i = 0; i < kFrames; i++) {
        const float t = float(i) / kFrames, lim = (g + (end - g) * t) * s.gain;
        for (uint32_t c = 0; c < 2; c++) {
            float x = 0;
            for (uint32_t l = 0; l < kLayers; l++) x += d.x[l][i * 2 + c] * (from[l] + (to[l] - from[l]) * t);
            out[i * 2 + c] = int16_t(std::lround(std::clamp(x * lim, -32768.0f, 32767.0f)));
        }
    }
    std::memcpy(g_mix.level, to, sizeof(to));
    g_mix.limit = end;
    g_mix.fresh = false;
}

// audio::SetBlockDecoder: a marked block's samples; false for every other sound's
bool BlockDecoder(const uint8_t* b, int channels, int16_t* out) {
    if (channels != 2 || std::memcmp(b, kMark, sizeof(kMark))) return false;
    uint32_t id, block;
    std::memcpy(&id, b + 8, 4), std::memcpy(&block, b + 12, 4);
    std::shared_ptr<const Set> s;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        s = g_set && g_set->id == id ? g_set : g_before && g_before->id == id ? g_before : nullptr;
    }
    // (the voice plays 64 of the 65 samples a block has room for)
    if (!s || block >= s->blocks) {
        std::memset(out, 0, kFrames * 2 * sizeof(int16_t));
        return true;
    }
    if (g_mix.id != id) g_mix = Mixer(), g_mix.id = id;
    for (const Mixed& m : g_mix.kept)
        if (m.block == block) {
            std::memcpy(out, m.x, sizeof(m.x));
            return true;
        }
    Mixed& m = g_mix.kept[g_mix.kept_at++ % kKept];
    m.block = block;
    Mix(*s, block, m.x);
    std::memcpy(out, m.x, sizeof(m.x));
    return true;
}

// ---- the file ----

uint32_t g_data_at = 0, g_data_size = 0;   // the wav's data chunk (g_mutex)

bool FindData(const std::filesystem::path& wav, uint32_t& at, uint32_t& size) {
    std::ifstream f(wav, std::ios::binary);
    uint8_t c[12];
    if (!f.read(reinterpret_cast<char*>(c), 12)) return false;
    at = 12;
    while (f.read(reinterpret_cast<char*>(c), 8)) {
        std::memcpy(&size, c + 4, 4);
        at += 8;
        if (!std::memcmp(c, "data", 4)) return true;
        at += size + (size & 1);
        f.seekg(at);
    }
    return false;
}

std::shared_ptr<Set> Load(const std::filesystem::path& lay, uint32_t blocks) {
    std::ifstream f(lay, std::ios::binary);
    char magic[8];
    uint32_t layers = 0;
    auto s = std::make_shared<Set>();
    if (!f.read(magic, 8) || std::memcmp(magic, "DW3LAY1", 8) || !f.read(reinterpret_cast<char*>(&layers), 4) ||
        !f.read(reinterpret_cast<char*>(&s->blocks), 4) || !f.read(reinterpret_cast<char*>(&s->loop), 4) ||
        !f.read(reinterpret_cast<char*>(&s->gain), 4) || layers != kLayers || s->blocks != blocks || s->loop >= blocks ||
        !(s->gain > 0 && s->gain < 100)) {
        LOGW("music layers: %s doesn't fit its track (%u blocks, the track %u): the full mix plays", lay.string().c_str(),
             s->blocks, blocks);
        return nullptr;
    }
    s->data.resize(size_t(blocks) * kLayers * kBlock);
    if (!f.read(reinterpret_cast<char*>(s->data.data()), std::streamsize(s->data.size()))) {
        LOGW("music layers: %s is cut short: the full mix plays", lay.string().c_str());
        return nullptr;
    }
    s->name = lay.stem().string();
    return s;
}

// ---- the battle ----

constexpr uint32_t kBattleState = 0x3E4BC4, kPausedBits = 0x3;
constexpr uint32_t kPlayerUnit = 0x5428B8 + 0x24;
constexpr uint32_t kActorLists = 0x3B0770, kActorSize = 0x1280;   // the units near a player (0xB0643)
constexpr uint32_t kActorUnit = 0xB8, kActorUsed = 0xD0;
constexpr uint32_t kDownBits = 0x2440;       // a unit's motion flags: out of the fight (0xB0688)
constexpr uint32_t kSquads = 0x3986F8, kSideSize = 0x47B8, kLeaders = 0x3743C8, kLeaderCount = 0x4A;   // 0x40250
constexpr uint32_t kNamedOfficers = 0xCA;    // a unit's name number (+0x251): Commander, Captain, ... from here on
constexpr float kAround = 1500, kClose = 900, kCommanderNear = 2500, kFar = 3000;
constexpr int kManyEnemies = 9, kSomeEnemies = 5;   // Normal and State 2 from here on, State 1 below

using Clock = std::chrono::steady_clock;
Clock::time_point g_want_since{}, g_fight{}, g_log_at{};
int g_want = kOut;
struct Around {
    int near = 0, far = 0, officers = 0;   // enemies within kAround, within kFar; named officers within kClose
    bool commander = false;
} g_around;

bool Fighting(uint32_t unit) {
    const uint32_t flags = R32(unit + 0x24);
    return G<int16_t>(unit + 0x22C) > 0 && !(flags && (R32(flags) & kDownBits));
}

float Distance(uint32_t a, uint32_t b) {
    const float dx = G<float>(a + 0x160) - G<float>(b + 0x160), dz = G<float>(a + 0x168) - G<float>(b + 0x168);
    const float d = std::sqrt(dx * dx + dz * dz);
    return std::isfinite(d) ? d : 1e9f;
}

// the enemy side's commander as a unit (squad 0's leader, as 0x40250 finds it), or 0
uint32_t EnemyCommander(uint32_t side) {
    const uint32_t entry = kSquads + kSideSize * (side ? 0 : 1), list = R32(kLeaders);
    const uint8_t i = G<uint8_t>(entry + 0x39);
    return R32(entry) && list && i < kLeaderCount ? R32(list + i * 0x30u) : 0;
}

int Look() {
    if (R32(kBattleState) & kPausedBits) return kPaused;
    const uint32_t me = R32(kPlayerUnit), actors = R32(kActorLists);
    g_around = Around();
    if (!me || !actors) return kOut;
    const uint8_t side = G<uint8_t>(me + 0x244);
    const uint32_t commander = EnemyCommander(side);
    const uint32_t people = G<uint8_t>(0x46369);   // 28 slots, 48 with more_units_xbe.py's numbers
    for (uint32_t i = 0; i < people; i++) {
        const uint32_t a = actors + i * kActorSize, u = R32(a + kActorUnit);
        if (!G<uint8_t>(a + kActorUsed) || !u || G<uint8_t>(u + 0x244) == side || !Fighting(u)) continue;
        const float d = Distance(me, u);
        g_around.far += d < kFar;
        g_around.near += d < kAround;
        g_around.officers += d < kClose && G<uint8_t>(u + 0x251) < kNamedOfficers;
        g_around.commander |= u == commander && d < kCommanderNear;
    }
    const uint16_t motion = G<uint16_t>(me + 0x3C);
    if ((motion >= 0xA9 && motion <= 0xBF) || motion == 0xCC) return kRage;   // plain, True and joint Musou; mounted
    if (g_around.commander) return kClimax;
    if (g_around.officers == 1 && g_around.near <= 3) return kDuel;
    if (g_around.near >= kManyEnemies) return kNormal;
    if (g_around.near >= kSomeEnemies) return kTwo;
    if (g_around.near) return kOne;
    // nobody near: out of combat, a while after the last fight
    return Clock::now() - g_fight < std::chrono::seconds(4) ? kOne : kOut;
}

// how long the battle must look so before the music follows
std::chrono::milliseconds Wait(int from, int to) {
    using ms = std::chrono::milliseconds;
    if (to == kPaused || to == kRage || from == kPaused) return ms(0);
    if (from == kRage) return ms(300);
    if (from == kClimax) return ms(4000);
    if (from == kDuel) return ms(1500);
    if (to == kClimax || to == kDuel) return ms(700);
    return ms(1200);
}
}  // namespace

int& MusicLayersHeld() { return g_held; }

const MusicLayersState* MusicLayersStates(int& count) {
    count = kStateCount;
    return kMenu;
}

std::filesystem::path MusicLayersOf(const std::filesystem::path& wav) {
    std::filesystem::path p = wav.parent_path() / "layers" / (wav.stem().string() + ".lay");
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
}

void MusicLayersPlay(const std::filesystem::path& wav, bool battle) {
    std::shared_ptr<Set> s;
    uint32_t at = 0, size = 0;
    if (battle && !wav.empty())
        if (std::filesystem::path lay = MusicLayersOf(wav); !lay.empty() && FindData(wav, at, size)) s = Load(lay, size / kBlock);
    if (s) {
        audio::SetBlockDecoder(BlockDecoder);
        g_state = g_want = g_held >= 0 ? g_held : kOut;
        g_fight = {};
        LOGI("music layers: %s %s%s (%u blocks, %.1f dB)", s->name.c_str(),
             g_held >= 0 ? "held at " : "follows the battle", g_held >= 0 ? kMenu[g_held].name : "", s->blocks,
             20 * std::log10(s->gain));
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (s) s->id = g_next_id++;
    if (g_set) g_before = std::move(g_set);
    g_set = std::move(s);
    g_data_at = at, g_data_size = size;
    g_playing = g_set != nullptr;
}

void MusicLayersRead(uint64_t pos, uint8_t* buf, size_t got) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_set) return;
    const uint64_t lo = std::max<uint64_t>(pos, g_data_at);
    const uint64_t hi = std::min<uint64_t>(pos + got, uint64_t(g_data_at) + uint64_t(g_set->blocks) * kBlock);
    for (uint64_t p = lo; p < hi;) {
        const uint32_t block = uint32_t((p - g_data_at) / kBlock), in = uint32_t((p - g_data_at) % kBlock);
        uint8_t mark[kBlock] = {};
        std::memcpy(mark, kMark, sizeof(kMark));
        std::memcpy(mark + 8, &g_set->id, 4), std::memcpy(mark + 12, &block, 4);
        const size_t n = size_t(std::min<uint64_t>(kBlock - in, hi - p));
        std::memcpy(buf + (p - pos), mark + in, n);
        p += n;
    }
}

void MusicLayersFrame() {
    if (!g_playing) return;
    if (g_held >= 0) {
        if (g_state != g_held) LOGI("music layers: held at %s", kMenu[g_held].name);
        g_state = g_want = g_held;
        return;
    }
    const auto now = Clock::now();
    const int want = InBattle() ? Look() : g_state.load();
    if (g_around.near) g_fight = now;
    if (want != g_want) g_want = want, g_want_since = now;
    const int state = g_state;
    if (want == state || now - g_want_since < Wait(state, want)) return;
    g_state = want;
    LOGI("music layers: %s (enemies near %d, in sight %d, officers %d%s; motion %02X)", kStates[want].name, g_around.near,
         g_around.far, g_around.officers, g_around.commander ? ", their commander" : "",
         R32(kPlayerUnit) ? G<uint16_t>(R32(kPlayerUnit) + 0x3C) : 0);
}

std::string MusicLayersStatus() {
    return g_playing && InBattle() ? std::string("Now playing: ") + kMenu[g_state].name : std::string();
}

}  // namespace dw3
