// An officer's own scenes (met, retreats, dies) in a battle that was not made for it: Free Mode's retreats
// (free_retreat.cpp).
// Which motion and camera: by class, 0x615F0 (motion: 0x220098 met, 0x220100 retreat, 0x220134 death) and 0x61F10 (camera
// track: 0x2202B0, 0x2202E4). The motions are rows of the stage's event bank ([0x3C5858]: 16 bytes, +4 the clip; the bank
// [0x3C5854]; the rows' number [0x3C5850]). A bank has the clips of its own officers' scenes only: another's row is empty, which
// plays the bank's first clip (0x63840), or is past the bank's rows. All 24 clips are on the disc, each the same in every bank
// that has it, and are lent here from their places in the stock archive (XL's data lies over a copy, never over these).
// Fu Xi, Nu Wa and the troops have no scenes at all (0xFF): they get what most men or women have.
// Met on a horse (0x3C08F7 = 1, by 0xC603B) the motion is 0x2200CC's; on an elephant (2) the same for all, left alone.
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
size_t LinkRaw(uint64_t at, uint8_t* out, uint32_t bytes);   // xl_mode.cpp: the stock archive
bool& FreeRetreat();         // free_retreat.cpp
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kBank = 0x3C5854, kRows = 0x3C5858, kRowCount = 0x3C5850;
constexpr uint32_t kKind = 0x3C08F0, kClass = 0x3C08F4, kRides = 0x3C08F7, kTracks = 0x3C0908, kNuWa = 0x28;

struct Clip { uint8_t row; uint32_t at, bytes, hash; };
constexpr Clip kClips[] = {
    {0x50, 0x0E457000, 16928, 0x8C40A538}, {0x51, 0x0E45B220, 10576, 0x991B75E7}, {0x52, 0x0E838A30, 8032, 0x3A2FE30F},
    {0x53, 0x0E7AB670, 8816, 0xED650743},  {0x54, 0x0F348880, 10048, 0x27EF8957}, {0x55, 0x0E50FA70, 20752, 0x36D50ACC},
    {0x56, 0x0E83FAC0, 25504, 0x0F7FEDAA}, {0x57, 0x0E9606D0, 32432, 0x8F976014}, {0x58, 0x0E404890, 8352, 0xC3333F8C},
    {0x59, 0x0E516C40, 16288, 0xCB93CA07}, {0x5A, 0x0E45FC80, 21072, 0x6ACD9F47}, {0x5C, 0x0E464EE0, 21312, 0xA75930BF},
    {0x5E, 0x0E46A230, 17040, 0xDAA7F325}, {0x60, 0x0E46E4D0, 18048, 0x1B876201}, {0x62, 0x0E6E2900, 17888, 0x68B864BC},
    {0x64, 0x0E472B80, 14656, 0xB624E6E5}, {0x66, 0x0E75B1C0, 10528, 0xA0691F6F}, {0x68, 0x0E635B50, 16080, 0x734B0803},
    {0x6A, 0x0E406A40, 10176, 0xD0B21195}, {0x6C, 0x0E6ED050, 12720, 0xCE6A839D}, {0x6E, 0x0E639A70, 15840, 0x88213526},
    {0x70, 0x0F351190, 12464, 0x6592BA98}, {0x72, 0x0F354250, 18448, 0x29B20BB0}, {0x74, 0x0E5239E0, 17296, 0x97093F42}};
constexpr uint32_t kCount = sizeof(kClips) / sizeof(kClips[0]);

uint32_t g_lent[kCount] = {};   // the clips in the game's memory, each read once

uint32_t Lent(uint32_t row) {   // 0 without
    static bool tried[kCount] = {};
    for (uint32_t i = 0; i < kCount; i++) {
        const Clip& c = kClips[i];
        if (c.row != row) continue;
        if (tried[i]) return g_lent[i];
        tried[i] = true;
        std::vector<uint8_t> d(c.bytes);
        uint32_t h = 0x811C9DC5;
        if (dw3::LinkRaw(c.at, d.data(), c.bytes) == c.bytes)
            for (uint8_t b : d) h = (h ^ b) * 0x01000193;
        const uint32_t at = h == c.hash ? ::mem::AllocSystem(c.bytes, 16) : 0;
        if (!at) {
            LOGW("scene motions: %02X could not be read", row);
            return 0;
        }
        std::memcpy(::kernel::HostPtr(at), d.data(), c.bytes);
        return g_lent[i] = at + 4;   // (rows point past a clip's first word)
    }
    return 0;
}

bool Active() {
    return dw3::FreeRetreat() && G<uint16_t>(0x411928) == 7;
}

// the row of the stage's bank that plays a motion: its own, or an empty one it is lent to; ~0 none
uint32_t Playable(uint32_t row) {
    const uint32_t bank = R32(kBank), rows = R32(kRows), count = G<uint16_t>(kRowCount);
    if (!bank || !rows) return ~0u;
    const uint32_t first = bank + ((R32(bank) + 4) >> 2 << 4) + 4;
    const auto open = [&](uint32_t r) {   // empty, or ours: whose clip it holds may be another's by now
        const uint32_t p = R32(rows + 16 * r + 4);
        if (p == first) return true;
        for (uint32_t l : g_lent)
            if (l && l == p) return true;
        return false;
    };
    if (row < count && !open(row)) return row;
    const uint32_t clip = Lent(row);
    if (!clip) return ~0u;
    uint32_t at = row;
    if (row >= count)
        for (at = 0x5A; at >= 0x50 && !(at < count && open(at));) at--;
    if (at < 0x50) return ~0u;
    W32(rows + 16 * at + 4, clip);   // (until the battle's bank goes)
    return at;
}

}  // namespace

namespace dw3 {
bool SceneMotionReady(uint32_t row) { return Playable(row) != ~0u; }
}

// [[hook]] at 0x61697, an officer's scene has his motion's row (edi)
void Dw3SceneMotion(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t kind = G<uint8_t>(kKind), cls = G<uint8_t>(kClass);
    const bool horse = kind == 0 && G<uint8_t>(kRides) == 1;
    if (kind > 2 || (kind == 0 && G<uint8_t>(kRides) > 1) || !Active()) return;
    constexpr uint8_t kMen[] = {0x64, 0x55, 0x58}, kWomen[] = {0x68, 0x57, 0x59};
    const uint32_t want = ctx.edi != 0xFF ? ctx.edi : horse ? 0x51 : cls == kNuWa ? kWomen[kind] : kMen[kind];
    const uint32_t row = Playable(want);
    if (row == ~0u) LOGW("scene motions: class %u, scene %u: no motion %02X", cls, kind, want);
    ctx.edi = row != ~0u ? row : want < G<uint16_t>(kRowCount) ? want : 0;
    if (row != ctx.edi || row != want || want == 0xFF || kind == 0)
        LOGI("scene motions: class %u, scene %u%s: motion %02X in row %02X", cls, kind, horse ? " on a horse" : "", want, ctx.edi);
}

// [[hook]] at 0x61F51, ... and his camera's track (eax)
void Dw3SceneCamera(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t tracks = R32(kTracks);
    if (!tracks || ctx.eax < R32(tracks) || !Active()) return;
    const bool woman = G<uint8_t>(kClass) == kNuWa;
    ctx.eax = G<uint8_t>(kKind) == 1 ? (woman ? 0x12 : 0x11) : (woman ? 5 : 9);
}
