// Mod (F2, off by default): Free Mode's officers retreat instead of dying (X, 29 Dec 2026).
// A listed officer beaten: 0x8C400 queues the stage's own scene for him (action 4, 0x8C290; not touched here) or the generic
// one (action 5 -> 0xC5EE0) with its kind: 1 he retreats, if 0x8C200 says so (Musou Mode alone, by whose story it is), else 2
// he dies. In Free Mode 0xC5EF2 makes a 1 a 2 as well. Only the scene differs: he is beaten either way.
// What the retreat scene needs (0x3C0904's script 1, else as the death's script 2):
// - his motion (0x220100 by class): most stages lack at least one of the three (0x55, 0x56, 0x57), scene_motions.cpp lends it;
// - his camera track (0x2202E4), in the scenes' own file: the game's tables have neither for seven officers, XL's do
//   (XlRetreatTable, xl_musou.cpp), nor for Fu Xi, Nu Wa and the unnamed officers' classes 49-51, who get most others';
// - his line, one of his quotes 3-5: every class of every map's list has the text and the voice.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool SceneMotionReady(uint32_t row);   // scene_motions.cpp

bool& FreeRetreat() {
    static bool on = false;
    return on;
}
}  // namespace dw3

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMode = 0x411928, kFree = 7, kRetreat = 1, kDeath = 2;
constexpr uint32_t kMotions = 0x220100, kCameras = 0x2202E4, kClasses = 52, kTracks = 0x3C0908;

struct Own { uint8_t cls, motion, camera; };
constexpr Own kOwn[] = {{9, 0x57, 0x12}, {12, 0x56, 0x11}, {17, 0x56, 0x11}, {18, 0x56, 0x11}, {27, 0x55, 0x11},   // XL's
                        {35, 0x56, 0x11}, {36, 0x56, 0x11},
                        {39, 0x55, 0x11}, {40, 0x57, 0x12}, {49, 0x55, 0x11}, {50, 0x55, 0x11}, {51, 0x55, 0x11}};
}  // namespace

// [[hook]] at 0xC605D, an officer's scene about to be queued: [esp + 0x34] its kind, [esp + 0x3C] his class
void Dw3FreeRetreat(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::FreeRetreat() || G<uint16_t>(kMode) != kFree || R32(ctx.esp + 0x34) != kDeath) return;
    const uint32_t cls = R32(ctx.esp + 0x3C);
    if (cls >= kClasses) return;
    uint8_t &motion = G<uint8_t>(kMotions + cls), &camera = G<uint8_t>(kCameras + cls);
    for (const Own& o : kOwn)
        if (o.cls == cls && (motion == 0xFF || camera == 0xFF)) motion = o.motion, camera = o.camera;
    const uint32_t tracks = R32(kTracks);
    if (motion == 0xFF || !tracks || camera >= R32(tracks) || !dw3::SceneMotionReady(motion)) {
        LOGW("free retreat: class %u keeps the death scene (motion %02X, camera %02X)", cls, motion, camera);
        return;
    }
    W32(ctx.esp + 0x34, kRetreat);
    LOGI("free retreat: class %u retreats (motion %02X, camera %02X)", cls, motion, camera);
}
