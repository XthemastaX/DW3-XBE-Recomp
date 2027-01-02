// Battle sounds as loud as they should be (X, 22 Dec: "some sounds are incredibly loud for no reason"), and the player's
// defeat cry heard to its end. Both are the Xbox version's own; the PS2 version (SLUS_202.77) does neither.
//
// Range: every positioned battle sound goes through 0x19D40 (sound, kind, position). The PS2's (0x163A60) first asks
// 0x1633D0 how far the sound is from the camera and past 4000 doesn't play it. The Xbox leaves the distance to DirectSound
// (0x17C08: min 4, max 50, rolloff 0.5, world units / 100), which stops fading at 5000, 17 dB down, and never mutes:
// a fight across the map sounds as loud as one 5000 away. (In 2 player battles the Xbox has the PS2's check, 0x18110.)
//   kinds, as the PS2's: 1 / 13 the player's (2nd player's) weapon, 2 others' weapons, 3 / 14 the player's steps, 4
//   others', 5 effects, 6 scenery (its own bank not positioned on the Xbox), 7 ambience, 8 / 15 the player's voice, 9
//   officers', 10 troops'
//
// Cry: when a battle ends, 0x71511 starts the jingle and 0x7151E then stops every sound there is (0x18900, no such call
// on the PS2, 0x142718), the player's cry among them. The voices' buffers are left out of that: in split screen too, player
// 2's (kind 15) as well, and the lines of whoever else a person plays (X, 27 Dec 2026).
//
// Split screen: every sound with a place is 20 dB down at best there, right beside it, and 36 at 2000 (0x18110), where a battle
// for one has it 3 to 17 down. So they go by a battle for one's rule, from the camera that hears them best (X, 27 Dec 2026: the
// CPU's voices, then all of them).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <set>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kSound = 0x274840, kSoundMode = kSound + 0x2560;   // mode 0: a 1 player battle
constexpr uint32_t kSlots = kSound + 0x2498;                          // by bank: its buffers, 0x18 bytes each
constexpr uint32_t kBuffers = 0x16D80, kStop = 0x17790;               // how many a kind has; one stopped
constexpr uint32_t kStopAll = 0x19280;
constexpr uint32_t kCamera = 0x266720, kEye = 0x30, kTarget = 0x40, kPlayer = 0x5428DC;
constexpr uint32_t kCameraSize = 0x270, kControlSize = 0x60;          // player 2's after player 1's
constexpr uint32_t kFlags = 0x3E4BC4, kPausedOrDemo = 0x24, kAllQuieter = 0x274810;
constexpr float kPs2Range = 4000.0f;
constexpr float kNear = 700.0f;       // round the player: always as it is (the PS2's full volume distance)
constexpr float kOffRange = 2000.0f;  // out of the picture and past this from the camera: not played
constexpr float kPicture = 0.6f;      // cosine of the half angle taken as in the picture, 53 degrees (wide screens)
constexpr uint32_t kOffQuieter = 800; // hundredths of a dB

bool g_range = true, g_offscreen = false, g_cry = true;
uint32_t g_quieter = 0;   // for the sound being started
uint32_t g_played = 0, g_far = 0, g_off_cut = 0, g_off_quiet = 0;
std::set<uint32_t> g_seen;

float F(uint32_t va) {
    float f;
    uint32_t v = ::kernel::R32(va);
    std::memcpy(&f, &v, 4);
    return f;
}

bool Own(uint32_t kind) { return kind == 1 || kind == 3 || kind == 8 || kind >= 13; }

void Note(const char* what, uint32_t kind, uint32_t sound, float dist) {
    if (g_seen.size() < 60 && g_seen.insert(uint32_t(what[0]) << 16 | kind << 8 | (sound & 0xFF)).second)
        LOGI("battle sound: kind %u sound %u, %.0f away: %s", kind, sound, dist, what);
}

}  // namespace

namespace dw3 {
bool PlayedVoice();   // played_voice.cpp: the shout of a character a person plays
bool PlayedLine(uint32_t slot);   // ... a buffer of the CPU's voices has such a one's
bool GuardEye(uint32_t p, float eye[3], float target[3], uint32_t& unit);   // four_views.cpp: a bodyguard's screen, its camera
bool& Ps2SoundRange() { return g_range; }        // mod_ps2_sound_range in settings.toml (src/game/mods.cpp)
bool& OffscreenSounds() { return g_offscreen; }  // mod_offscreen_sounds
bool& DefeatCry() { return g_cry; }              // mod_defeat_cry
}  // namespace dw3

// [[hook]] at 0x19D52 in 0x19D40, its bank found (eax): [esp + 0x28] the sound, + 0x2C its kind, + 0x30 its position.
// true: not played (on_true 0x19D59, the function's own way out)
bool Dw3SoundRange(X86Context& ctx, uint8_t* base) {
    g_quieter = 0;
    if ((!g_range && !g_offscreen) || ::kernel::R32(kSoundMode) != 0) return false;
    const uint32_t sound = ::kernel::R32(ctx.esp + 0x28), kind = ::kernel::R32(ctx.esp + 0x2C),
                   pos = ::kernel::R32(ctx.esp + 0x30);
    if (Own(kind) || !pos || dw3::PlayedVoice()) return false;
    if (++g_played % 2000 == 0)
        LOGI("battle sound: %u others' sounds, %u too far, %u out of the picture (%u more quieter)", g_played, g_far,
             g_off_cut, g_off_quiet);
    const float x = F(pos), z = F(pos + 8);
    const float dx = x - F(kCamera + kEye), dz = z - F(kCamera + kEye + 8);
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (!std::isfinite(dist)) return false;
    if (g_range && dist > kPs2Range) {
        g_far++;
        Note("too far, not played", kind, sound, dist);
        return true;
    }
    if (!g_offscreen) return false;
    if (const uint32_t player = ::kernel::R32(kPlayer)) {
        const float px = x - F(player + 0x160), pz = z - F(player + 0x168);
        if (px * px + pz * pz < kNear * kNear) return false;
    }
    const float fx = F(kCamera + kTarget) - F(kCamera + kEye), fz = F(kCamera + kTarget + 8) - F(kCamera + kEye + 8);
    const float ahead = std::sqrt(fx * fx + fz * fz);
    if (!(ahead > 1.0f) || dist < 1.0f || (dx * fx + dz * fz) / (ahead * dist) >= kPicture) return false;
    if (dist > kOffRange) {
        g_off_cut++;
        Note("out of the picture, not played", kind, sound, dist);
        return true;
    }
    g_off_quiet++;
    g_quieter = kOffQuieter;
    return false;
}

// [[hook]] at 0x19FF7 in 0x19D40: eax how much quieter the kind plays, before the master's is added and it is set
void Dw3SoundQuieter(X86Context& ctx, uint8_t* base) {
    ctx.eax += g_quieter;
    g_quieter = 0;
}

// How much quieter 0x19D40 plays a kind (0x19F83), a battle for one's rule less split screen's, which has none by the kind but
// while paused: weapons 500, steps 900
static int32_t KindQuieter(uint32_t kind, uint32_t sound) {
    if (::kernel::R32(kFlags) & kPausedOrDemo) return 0;
    const int32_t all = ::kernel::R32(kAllQuieter) ? 700 : 0;
    if ((kind == 1 || kind == 2 || kind == 13) && sound < 14) return 500 - all;
    if ((kind == 3 || kind == 4 || kind == 14) && (sound < 14 || sound > 17)) return 900 - all;
    return 0;
}

// How loud a sound at `pos` is in split screen, in hundredths of a dB (-10000 not heard): what DirectSound makes of it in a
// battle for one (0x17C08: full to 400, then 4 / (4 + (distance / 100 - 4) / 2), from 5000 on no less; scenery, kind 6, doesn't
// fade there), and quieter or left out where the option above does that; by the camera that hears it best
namespace dw3 {
int32_t SplitSoundLevel(uint32_t kind, uint32_t sound, uint32_t pos) {
    float best = -10000.0f;
    const float at[3] = {F(pos), F(pos + 4), F(pos + 8)};
    for (uint32_t v = 0; v < 4; v++) {
        float eye[3], target[3];
        uint32_t unit = 0;
        if (v < 2) {
            const uint32_t camera = kCamera + v * kCameraSize;
            for (uint32_t i = 0; i < 3; i++) eye[i] = F(camera + kEye + i * 4), target[i] = F(camera + kTarget + i * 4);
            unit = ::kernel::R32(kPlayer + v * kControlSize);
        } else if (!GuardEye(v - 2, eye, target, unit)) {
            continue;
        }
        const float dx = at[0] - eye[0], dy = at[1] - eye[1], dz = at[2] - eye[2];
        const float away = std::sqrt(dx * dx + dy * dy + dz * dz), flat = std::sqrt(dx * dx + dz * dz);
        if (!std::isfinite(away)) continue;
        float level = kind == 6 ? 0.0f : 2000.0f * std::log10(4.0f / (4.0f + (std::clamp(away / 100, 4.0f, 50.0f) - 4.0f) / 2));
        if (g_offscreen && !Own(kind) && !(unit && std::hypot(at[0] - F(unit + 0x160), at[2] - F(unit + 0x168)) < kNear)) {
            const float fx = target[0] - eye[0], fz = target[2] - eye[2], ahead = std::sqrt(fx * fx + fz * fz);
            if (ahead > 1.0f && flat >= 1.0f && (dx * fx + dz * fz) / (ahead * flat) < kPicture) {
                if (flat > kOffRange) continue;
                level -= float(kOffQuieter);
            }
        }
        best = std::max(best, level);
    }
    return best <= -10000.0f ? -10000 : std::min(int32_t(best) - KindQuieter(kind, sound), 0);
}

// The shout of a revive (guard_players.cpp), the messages' own of "I defeated an Officer!". Those play 15 dB down whatever the
// battle (0x187AE), which was above split screen's quiet sounds and is below them now (X, 27 Dec 2026: "really quiet now"). This
// one is as far above a weapon close by as it was then; the messages stay as in a battle for one
void ReviveShout(X86Context& ctx) {
    constexpr uint32_t kShout = 10, kNote = 0x3C, kVolume = 0x16FD41;
    constexpr int32_t kLevel = -300;
    ::kernel::CallGuest(ctx, 0x1A100, {0, kShout, 0x7F, 0x40, kNote});
    const uint32_t sound = ::kernel::CallGuest(ctx, 0x16EF0, {0, kShout, kNote}), slots = ::kernel::R32(kSlots);
    if (!slots) return;
    ctx.ecx = kSound;
    const uint32_t n = std::min(::kernel::CallGuest(ctx, kBuffers, {0}), 16u);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = slots + i * 0x18;
        if (::kernel::R32(s + 0x10) && ::kernel::R32(s + 4) == sound) ::kernel::CallGuest(ctx, kVolume, {::kernel::R32(s), uint32_t(kLevel)});
    }
}
}  // namespace dw3

// [[hook]] at 0x7151E, the jingle started: every sound stopped. true: done here, but for the voices (on_true 0x71523)
bool Dw3DefeatCry(X86Context& ctx, uint8_t* base) {
    const uint32_t mode = ::kernel::R32(kSoundMode);
    if (!g_cry || mode > 1) return false;
    uint32_t kept[16] = {};
    for (const uint32_t kind : {8u, 15u, 5u, 9u, 10u}) {   // the players' own, then the CPU's
        const uint32_t slots = kind == 15 && !mode ? 0 : ::kernel::R32(kSlots + kind * 4);
        if (!slots) continue;
        const uint32_t saved = ctx.ecx;
        ctx.ecx = kSound;
        const uint32_t n = std::min(::kernel::CallGuest(ctx, kBuffers, {kind}), 16u);
        ctx.ecx = saved;
        bool mine[16] = {}, any = false;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t s = slots + i * 0x18;
            mine[i] = ::kernel::R32(s + 0x10) && (kind == 8 || kind == 15 || dw3::PlayedLine(s));
            any |= mine[i];
            if (mine[i])
                LOGI("battle sound: the jingle starts, the player's voice %u (kind %u, state %u) plays on", ::kernel::R32(s + 4), kind,
                     ::kernel::R32(s + 0x10));
        }
        if (!any) continue;
        for (uint32_t i = 0; i < n; i++) {   // the CPU's beside it, as 0x18B4C stops one
            const uint32_t s = slots + i * 0x18;
            if (mine[i] || !::kernel::R32(s + 0x10)) continue;
            ::kernel::CallGuest(ctx, kStop, {::kernel::R32(s), 0, 0, 0});
            ::kernel::W32(s + 0xC, 0xFFFFFFFFu), ::kernel::W32(s + 0x10, 0);
        }
        kept[kind] = slots;
        ::kernel::W32(kSlots + kind * 4, 0);   // 0x18900 passes over a kind without buffers
    }
    ::kernel::CallGuest(ctx, kStopAll, {});
    for (uint32_t kind = 0; kind < 16; kind++)
        if (kept[kind]) ::kernel::W32(kSlots + kind * 4, kept[kind]);
    return true;
}
