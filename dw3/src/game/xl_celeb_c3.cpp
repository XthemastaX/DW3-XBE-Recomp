// cut 3, XL shots 18 / 19 / 20 (notes/xl_celeb_cut3_4b.md part A): XL's cut-3 module plays up to four camera
// parts (18, 19: two; 20: four), each with its own camera and per-slot motions; the Xbox's plays one. XL 0x5F58E0 /
// 0x5F5170, Xbox 0x112910 / 0x113860. The script keeps XL's 18 / 19 / 20 as key 3 (the Xbox's cut 3 knows only
// 0xC-0x11: every switch takes its default). Characters get no face (the Xbox's `arr > 0` gate at 0x113738 stays).
// - 18 (Lu Bu, Dong Zhuo): group 2's three, item 0x97 (XL 0x99) attached to slot 0 at bone 0x14.
// - 19 (Yuan Shao): group 2's lead and XL 178 / 179 / 181 / 180 (1-bone FCVQ props).
// - 20 (Meng Huo): group 2's three and six of XL 182 (TOD2 props); part 2 draws only slots 0, 1, 3.
#include <cstdint>
#include <cstring>
#include <iterator>

#include "game/xl_celebration.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

using namespace dw3::xlc;

namespace {

using ::kernel::R32;

constexpr uint32_t kGroup2 = 0x5A45F8;
constexpr uint32_t kSlots = 12, kParts = 4;

struct Chunk {
    uint16_t sector, count;   // XL OPED.BNS
    int8_t part, slot;        // slot -1: the part's camera
};
// load order = chunk index (XL 0x5F6A8C / 0x5F6B3C / 0x5F6C64; mapping XL 0x5F705C, table 0x659140 for 20)
constexpr Chunk kShot18[] = {{0x1543, 4, 0, -1},  {0x1547, 4, 0, 0},    {0x153E, 5, 0, 1},   {0x1562, 0x10, 1, -1},
                             {0x1572, 0xA, 1, 0}, {0x154B, 0x17, 1, 1}, {0x157C, 0x15, 1, 2}};
constexpr Chunk kShot19[] = {{0x17EC, 7, 0, -1}, {0x17F5, 7, 0, 0},   {0x17F3, 1, 0, 1}, {0x17F4, 1, 0, 2},
                             {0x17FC, 1, 0, 3},  {0x17FD, 1, 0, 4},   {0x17FE, 0xE, 1, -1}, {0x180E, 0xC, 1, 0},
                             {0x180C, 1, 1, 1},  {0x180D, 1, 1, 2},   {0x181A, 1, 1, 3}, {0x181B, 5, 1, 4}};
constexpr Chunk kShot20[] = {
    {0x1759, 4, 0, -1},   {0x175D, 7, 0, 2},    {0x174A, 3, 0, 3},    {0x174D, 3, 0, 4},  {0x1750, 3, 0, 5},
    {0x1753, 3, 0, 6},    {0x1756, 3, 0, 7},                                                                     // part 0
    {0x177C, 6, 1, -1},   {0x1782, 7, 1, 0},    {0x1789, 8, 1, 2},    {0x1764, 4, 1, 3},  {0x1768, 4, 1, 4},
    {0x176C, 4, 1, 5},    {0x1770, 4, 1, 6},    {0x1774, 4, 1, 7},    {0x1778, 4, 1, 8},                         // part 1
    {0x1797, 8, 2, -1},   {0x17AD, 0x15, 2, 0}, {0x179F, 0xE, 2, 1},  {0x1791, 6, 2, 3},                         // part 2
    {0x17D4, 4, 3, -1},   {0x17DB, 3, 3, 0},    {0x17D8, 3, 3, 1},    {0x17DE, 0xE, 3, 2}, {0x17C2, 3, 3, 3},
    {0x17C5, 3, 3, 4},    {0x17C8, 3, 3, 5},    {0x17CB, 3, 3, 6},    {0x17CE, 3, 3, 7},  {0x17D1, 3, 3, 8}};   // part 3

struct ShotDef {
    const Chunk* chunks;
    uint32_t count, parts;
};

bool C3() {
    uint32_t s = Shot(3);
    return s == 18 || s == 19 || s == 20;
}

ShotDef Def() {
    switch (Shot(3)) {
        case 18: return {kShot18, uint32_t(std::size(kShot18)), 2};
        case 19: return {kShot19, uint32_t(std::size(kShot19)), 2};
        case 20: return {kShot20, uint32_t(std::size(kShot20)), 4};
    }
    return {nullptr, 0, 1};
}

// per part: camera, slot motions (one cut-3 instance at a time)
uint32_t g_cam[kParts] = {}, g_mot[kParts][kSlots] = {};

void Set(uint32_t a, uint32_t v) { ::kernel::G<uint32_t>(a) = v; }

}  // namespace

// [[hook]] at 0x1129CE (setup's item switch; esi = this, items 0xA0 / flags 0 already), on_true 0x112BF1: the slots
bool Dw3XlC3Setup(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C3()) return false;
    uint32_t self = ctx.esi, loader = R32(self + 4) + 0x46C;
    uint32_t g0 = R32(kGroup2), g1 = R32(kGroup2 + 4), g2 = R32(kGroup2 + 8);
    uint32_t items[kSlots] = {}, count = 0, flagged = 0;
    switch (Shot(3)) {
        case 18:   // slot 3, the prop, flag 0
            items[0] = g0, items[1] = g1, items[2] = g2, items[3] = 0x97;
            count = 4, flagged = 3;
            break;
        case 19: {
            uint32_t a = BorrowItem(loader, 178, {g0});
            uint32_t b = BorrowItem(loader, 179, {g0, a});
            uint32_t c = BorrowItem(loader, 181, {g0, a, b});
            uint32_t d = BorrowItem(loader, 180, {g0, a, b, c});
            items[0] = g0, items[1] = a, items[2] = b, items[3] = c, items[4] = d;
            count = flagged = 5;
            break;
        }
        case 20: {
            uint32_t b = BorrowItem(loader, 182, {g0, g1, g2});
            items[0] = g0, items[1] = g1, items[2] = g2;
            for (uint32_t k = 3; k < 9; k++) items[k] = b;
            count = flagged = 9;
            break;
        }
    }
    for (uint32_t k = 0; k < count; k++) {
        Set(self + 0x18 + 4 * k, items[k]);
        if (k < flagged) Set(self + 0x67C + 4 * k, 1);
    }
    Set(self + 0x14, count);
    std::memset(g_cam, 0, sizeof g_cam);
    std::memset(g_mot, 0, sizeof g_mot);
    LOGI("xl celebration: cut 3 shot %u, %u slots, %u parts", Shot(3), count, Def().parts);
    return true;
}

// [[hook]] at 0x112CCE (setup's attach switch; esi = this, slots instanced), on_true 0x1130A7: 18's prop on slot 0
bool Dw3XlC3Attach(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C3()) return false;
    if (Shot(3) != 18) return true;
    uint32_t m = R32(ctx.esi + 0x54);
    if (m) {
        for (uint32_t i = 0; i < 16; i++) Set(m + 4 * i, (i % 5 == 0) ? 0x3F800000 : 0);
        ::kernel::CallGuest(ctx, 0x10B390, {m, R32(ctx.esi + 0x48), 0x14});
    }
    return true;
}

// [[hook]] at 0x1130C0 (setup's chunk loads, 0x10E350 done; lip array [esp+0x20..] zero), on_true 0x1135E5
bool Dw3XlC3Load(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C3()) return false;
    ShotDef d = Def();
    for (uint32_t i = 0; i < d.count; i++) LoadChunk(ctx, d.chunks[i].sector, d.chunks[i].count);
    if (Shot(3) == 20) {   // XL 0x5F6F34 (no face either way: the gate stays)
        Set(ctx.esp + 0x20, 0xFFFFFFFF);
        Set(ctx.esp + 0x24, 0xFFFFFFFF);
    }
    return true;
}

// [[hook]] at 0x113617 (setup, loads done; esi = this, ebp = chunks, ctx [esp+0x14]), on_true 0x113671: chunks to
// the parts' cameras / motions, part 0 in the module
bool Dw3XlC3Slots(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C3()) return false;
    uint32_t self = ctx.esi, scene = R32(ctx.esp + 0x14);
    ShotDef d = Def();
    uint32_t n = ctx.ebp < d.count ? ctx.ebp : d.count;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t v = ConvertChunk(ctx, scene, i);
        const Chunk& c = d.chunks[i];
        if (c.slot < 0) g_cam[c.part] = v;
        else g_mot[c.part][c.slot] = v;
    }
    Set(self + 0xA8, g_cam[0]);
    for (uint32_t k = 0; k < kSlots; k++) Set(self + 0x78 + 4 * k, g_mot[0][k]);
    LOGI("xl celebration: cut 3 shot %u, %u of %u chunks", Shot(3), n, d.count);
    return true;
}

// [[hook]] at 0x113CBB (the camera's last frame: part [esp+0x28]++, frame [esp+0x18] = 0; ebx = this), on_true
// 0x113CCC: the next part's camera and motions, faces restarted on its length
bool Dw3XlC3NextPart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!C3()) return false;
    uint32_t part = R32(ctx.esp + 0x28) + 1;
    Set(ctx.esp + 0x28, part);
    Set(ctx.esp + 0x18, 0);
    if (part >= Def().parts || !g_cam[part]) return true;
    uint32_t self = ctx.ebx;
    Set(self + 0xA8, g_cam[part]);
    for (uint32_t k = 0; k < kSlots; k++) Set(self + 0x78 + 4 * k, g_mot[part][k]);
    uint32_t frames = ::kernel::G<uint16_t>(g_cam[part] + 0xE);
    for (uint32_t k = 0; k < R32(self + 0x14) && k < kSlots; k++) {
        if (!R32(self + 0xDC + 4 * k)) continue;   // a face
        uint32_t lip = self + 0x46C + 0x2C * k;
        ::kernel::CallGuest(ctx, kLipStart, {lip, ::kernel::CallGuest(ctx, kLipTrack, {0})});
        ::kernel::CallGuest(ctx, kFaceStart, {self + 0x10C + 0x48 * k, lip, frames});
    }
    LOGI("xl celebration: cut 3 shot %u, part %u (%u frames)", Shot(3), part + 1, frames);
    return true;
}

// [[hook]] at 0x113EB9 (eax = part, after the frame), on_true 0x1138F0: XL's shots play every part
bool Dw3XlC3Loop(X86Context& ctx, uint8_t* base) {
    (void)base;
    return C3() && ctx.eax < Def().parts;
}

// [[hook]] at 0x113D5C (the draws; ebx = this, part [esp+0x28]), on_true 0x113DF3: in part 2 (the third) 20 draws
// only slots 0, 1, 3 (XL 0x5F567C / 0x5F56E4 / 0x5F5754)
bool Dw3XlC3Draw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Shot(3) != 20 || R32(ctx.esp + 0x28) != 2) return false;
    uint32_t self = ctx.ebx, count = R32(self + 0x14), c = R32(self + 4) + 0x448;
    auto shown = [](uint32_t k) { return k != 2 && k < 4; };
    for (uint32_t k = 0; k < count; k++)
        if (shown(k) && R32(self + 0x67C + 4 * k)) ::kernel::CallGuest(ctx, 0x106BD0, {R32(self + 0x48 + 4 * k)});
    ::kernel::CallGuest(ctx, 0x106A70, {});
    ::kernel::CallGuest(ctx, 0x106C10, {});
    for (uint32_t k = 0; k < count; k++)
        if (shown(k) && R32(self + 0xAC + 4 * k)) ::kernel::CallGuest(ctx, 0x1094D0, {R32(self + 0xAC + 4 * k), c, 0});
    for (uint32_t k = 0; k < count; k++)
        if (shown(k)) ::kernel::CallGuest(ctx, 0x1094D0, {R32(self + 0x48 + 4 * k), c, 0});
    return true;
}
