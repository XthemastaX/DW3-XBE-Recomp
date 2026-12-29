// XL's -CIRCUIT- celebrations, cut 5 (class B, setup 0x1107D0, play 0x110010): XL-only shots 38 and 40
// (notes/xl_celeb_cut5.md). The script keeps XL's 38 / 40 as key 5: no Xbox code knows them (the factory 0x108443
// makes class B, every class-B switch and shot test takes its default, the engine's 0xF486C tests 0x1E only).
// - 38 (Lu Bu v3, Yuan Shao v3): character group4[0] and weapon 0x19 (extra loader, slot 1, animated on its own, not
//   held); one camera, 300 frames; XL 0x5FA6A8 / 0x5FB0C4.
// - 40 (Zhu Rong v2): group4[0..2], XL props 176 / 175 / 177 (borrowed numbers), weapon 8 twice in slot 0's hands
//   (joints 0x15 / 0x14); four camera parts (96 + 45 + 44 + 115 frames); XL 0x5FA7C4 / 0x5FB194. Slots 6 / 7 keep
//   item 0xA0 (XL gives them 8, which builds a head on the weapon: not copied).
// The Xbox's face gate (arr[k] > 0, 0x1110F7) stays: XL does not lip-sync these in game, and arr is all 0.
#include <cstdint>
#include <cstring>

#include "core/log.h"
#include "game/xl_celebration.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using ::kernel::R32;
using namespace dw3::xlc;

constexpr uint32_t kGroups = 0x5A45A8;   // 10 cast groups x 10 items
constexpr uint32_t kExtraAdd = 0xF7EE0, kExtraReady = 0xF7F40, kAttach = 0x10B390;

// this class-B instance plays XL's shot `n` (the [esi+0x18] test keeps class B out when it runs for cut 2)
bool Is(uint32_t self, uint32_t n) { return Shot(5) == n && R32(self + 0x18) == n; }

void Put(uint32_t a, uint32_t v) { ::kernel::G<uint32_t>(a) = v; }

// shot 40's parts 1..3 (part 0 sits in the object): camera, motions of slots 0..5
uint32_t g_c5_cam[4] = {}, g_c5_mot[4][6] = {};

// XL 0x659210: per part, entry 0 the camera, entry e >= 1 slot e - 1's motion; -1 none (chunk indexes run over it)
constexpr int kC5Dist[4][7] = {
    {0, -1, 2, 3, 4, 5, 6}, {0, 1, -1, -1, -1, -1, -1}, {0, 1, 2, 3, 4, 5, 6}, {0, 1, 2, 3, -1, 5, 6}};

// the extra (weapon) loader [owner + 0x2504]: weapon `w`'s model, 0 if it failed to load
uint32_t Weapon(X86Context& ctx, uint32_t self, uint32_t w) {
    uint32_t owner = R32(self + 4), extra = owner + 0x2504;
    This(ctx, R32(R32(extra)), extra, {R32(ctx.esp + 0x10), R32(ctx.esp + 0x18), owner + 0x444});
    This(ctx, kExtraAdd, extra, {w});
    if (!This(ctx, kExtraReady, extra, {})) {
        LOGW("xl celebration: cut 5 shot %u, weapon %u did not load", R32(self + 0x18), w);
        return 0;
    }
    return This(ctx, kItemModel, extra, {w});
}

}  // namespace

// [[hook]] at 0x110943 (setup's item switch; esi = this, items preset 0xA0, flags 0; ctx [esp+0x10], ctx2
// [esp+0x18], group index [esp+0x20]), on_true 0x110ACF: shots 38 / 40's slots. The weapon loads before the main
// loader's reset (0x110AEE), as XL; the instancing loop runs on fewer slots, hook 0x110BF9 adds the rest
bool Dw3XlC5Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    std::memset(g_c5_cam, 0, sizeof g_c5_cam);
    std::memset(g_c5_mot, 0, sizeof g_c5_mot);
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x10);
    uint32_t group = kGroups + 0x28 * R32(ctx.esp + 0x20);
    if (Is(self, 38)) {
        Put(self + 0x1C, R32(group));
        Put(self + 0x570, 1);
        if (uint32_t m = Weapon(ctx, self, 0x19)) Put(self + 0x48, ::kernel::CallGuest(ctx, kInstance, {scene, m}));
        Put(self + 0x14, 1);
        return true;
    }
    if (!Is(self, 40)) return false;
    uint32_t loader = R32(self + 4) + 0x46C, g0 = R32(group), g1 = R32(group + 4), g2 = R32(group + 8);
    uint32_t a = BorrowItem(loader, 176, {g0, g1, g2});
    uint32_t b = BorrowItem(loader, 175, {g0, g1, g2, a});
    uint32_t c = BorrowItem(loader, 177, {g0, g1, g2, a, b});
    uint32_t items[6] = {g0, g1, g2, a, b, c};
    for (uint32_t k = 0; k < 6; k++) {
        Put(self + 0x1C + 4 * k, items[k]);
        Put(self + 0x570 + 4 * k, k < 3 ? 1 : 0);
    }
    if (uint32_t m = Weapon(ctx, self, 8)) {   // slots 6 / 7 (items stay 0xA0: no head)
        Put(self + 0x5C, ::kernel::CallGuest(ctx, kInstance, {scene, m}));
        Put(self + 0x60, ::kernel::CallGuest(ctx, kInstance, {scene, m}));
    }
    Put(self + 0x14, 6);
    return true;
}

// [[hook]] at 0x110BF9 (setup, slots instanced, before the lip array's clear; esi = this): 38's weapon is slot 1;
// 40's weapon pair goes into slot 0's hands (XL 0x5FA9D0: identity, attach at joints 0x15 / 0x14)
void Dw3XlC5Attach(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t self = ctx.esi;
    if (Is(self, 38)) {
        if (R32(self + 0x48)) Put(self + 0x14, 2);
        return;
    }
    if (!Is(self, 40) || !R32(self + 0x5C) || !R32(self + 0x60)) return;
    static constexpr uint32_t kJoint[2] = {0x15, 0x14};
    for (uint32_t s = 0; s < 2; s++) {
        uint32_t inst = R32(self + 0x5C + 4 * s);
        for (uint32_t i = 0; i < 16; i++) Put(inst + 4 * i, (i % 5 == 0) ? 0x3F800000 : 0);
        ::kernel::CallGuest(ctx, kAttach, {inst, R32(self + 0x44), kJoint[s]});
    }
    Put(self + 0x14, 8);
}

// [[hook]] at 0x110C12 (setup's chunk loads; chunk loader reset, lip array [esp+0x24..] 0), on_true 0x110FDD:
// XL-only chunks (38: XL 0x152A-0x153D, 40: XL 0x1711-0x1749), in XL's order; the lip array stays 0
bool Dw3XlC5Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t self = ctx.esi;
    if (Is(self, 38)) {
        static constexpr uint32_t kChunks[3][2] = {{0x1531, 10}, {0x152A, 7}, {0x153B, 3}};
        for (auto& c : kChunks) LoadChunk(ctx, c[0], c[1]);
        return true;
    }
    if (!Is(self, 40)) return false;
    static constexpr uint32_t kChunks[21][2] = {
        {0x1711, 4}, {0x1718, 4}, {0x171C, 4}, {0x1715, 1}, {0x1716, 1}, {0x1717, 1}, {0x1727, 2},
        {0x1720, 7}, {0x172B, 2}, {0x1729, 2}, {0x1730, 2}, {0x1732, 3}, {0x172D, 1}, {0x172E, 1},
        {0x172F, 1}, {0x173B, 4}, {0x1735, 6}, {0x1742, 4}, {0x1746, 4}, {0x173F, 2}, {0x1741, 1}};
    for (auto& c : kChunks) LoadChunk(ctx, c[0], c[1]);
    return true;
}

// [[hook]] at 0x111020 (setup: chunks to slots; ebp = chunk count, ctx [esp+0x10], esi = this, motions cleared),
// on_true 0x111080: shot 40's four parts (XL 0x5FB4B0); part 0 into the object, parts 1..3 kept for the play loop.
// (38 takes the Xbox path: chunk 0 camera, 1 slot 0, 2 slot 1.)
bool Dw3XlC5Slots(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t self = ctx.esi;
    if (!Is(self, 40)) return false;
    uint32_t scene = R32(ctx.esp + 0x10), chunks = ctx.ebp, i = 0;
    for (uint32_t p = 0; p < 4; p++)
        for (uint32_t e = 0; e < 7; e++) {
            if (kC5Dist[p][e] < 0) continue;
            if (i >= chunks) break;
            uint32_t v = ConvertChunk(ctx, scene, i++);
            if (e == 0) g_c5_cam[p] = v;
            else g_c5_mot[p][e - 1] = v;
        }
    Put(self + 0x94, g_c5_cam[0]);
    for (uint32_t k = 0; k < 6; k++) Put(self + 0x6C + 4 * k, g_c5_mot[0][k]);
    LOGI("xl celebration: cut 5 shot 40, %u chunks (cameras %08X %08X %08X %08X)", chunks, g_c5_cam[0], g_c5_cam[1],
         g_c5_cam[2], g_c5_cam[3]);
    return true;
}

// [[hook]] at 0x110497 (play: the frame passed the camera's end; frame [esp+0xC], part [esp+0x10], esi = this),
// on_true 0x1104A8: shot 40's next part plays its camera and motions, the faces' lip tracks restarted on its length
bool Dw3XlC5NextPart(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t self = ctx.esi;
    if (!Is(self, 40)) return false;
    uint32_t part = R32(ctx.esp + 0x10) + 1;
    Put(ctx.esp + 0x10, part);
    Put(ctx.esp + 0xC, 0);
    if (part >= 4 || !g_c5_cam[part]) return true;
    Put(self + 0x94, g_c5_cam[part]);
    for (uint32_t k = 0; k < 6; k++) Put(self + 0x6C + 4 * k, g_c5_mot[part][k]);
    uint32_t frames = ::kernel::G<uint16_t>(g_c5_cam[part] + 0xE);
    for (uint32_t k = 0; k < R32(self + 0x14) && k < 10; k++) {
        if (!R32(self + 0xC0 + 4 * k)) continue;   // a face (characters past the gate only)
        uint32_t lip = self + 0x3B8 + 0x2C * k;
        ::kernel::CallGuest(ctx, kLipStart, {lip, ::kernel::CallGuest(ctx, kLipTrack, {0})});
        ::kernel::CallGuest(ctx, kFaceStart, {self + 0xE8 + 0x48 * k, lip, frames});
    }
    LOGI("xl celebration: cut 5 shot 40, part %u (%u frames)", part + 1, frames);
    return true;
}

// [[hook]] at 0x110780 (play loop's end `cmp eax, 1`; eax = part), on_true 0x1100E6: shot 40 plays four parts
bool Dw3XlC5Loop(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Is(ctx.esi, 40) && ctx.eax < 4 && g_c5_cam[ctx.eax];
}
