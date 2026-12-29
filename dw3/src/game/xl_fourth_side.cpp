// A fourth side on the Free Mode stage select (XL content on, XTREME): XL has four sides on two maps, Chang Ban (68-71)
// and Chi Bi (72-75; XL's 4-a-map table SLUS 0x2534E8), while every Xbox table holds three a map (slots 0x238248,
// forces 0x265968, counts 0x23822C) and so does the stage select's row list (0xD07F0 builds it: per row the side count
// 0x594F70, the map 0x594FD0, the sides 0x595030 + row * 12). The fourth sides are variants (src/game/xl_variant.cpp:
// 62 = XL 71 running as 14, 63 = XL 75 running as 18) listed in xl\runan\fourth_sides.bin ({map, slot, force}, from
// tools/xl/port_musou_battles.py). Here they get a fourth column of their own, kept beside the game's arrays:
// - the row list: a map's row gets the column (count + 1) when its variant is open (open as its base slot is);
// - the row's force list for drawing (0xCFD90 copies three into 0x594F20, which 0x594F2C follows): the fourth's force
//   is served where the drawing reads it (0xCFBC8);
// - its picture packets: two a side by frame buffer at 0x59515C + (buffer + side * 2) * 4; the fourth side's would be
//   0x595174 / 0x595178, which are other data, so it has its own pair (made once, a copy of the third side's each frame
//   before the drawing fills it in, 0xCF949);
// - picking it (0xD05E8: side = 0x595030[row * 3 + column]) gives side 4 (3 is the screen's "none", 0xD07EA), and
//   setting the slot (0x869CC, map and side) gives the variant's slot for side 4; the lookups slot -> map and side
//   (0x86930) and map and side -> slot (0x86150) know it too.
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
int XlFreeSlotOpen(uint32_t slot);   // src/game/xl_musou.cpp
}
std::vector<uint8_t> ReadOverlay(const char* name);   // src/game/xl_ru_nan.cpp
int XlVariantBase(uint32_t slot);                      // src/game/xl_variant.cpp

namespace {

constexpr uint32_t kCounts = 0x594F70, kMaps = 0x594FD0, kSides = 0x595030, kForces = 0x265968;
constexpr uint32_t kDrawForces = 0x594F20, kDrawCount = 0x594F18, kCursor = 0x594F1C;
constexpr uint32_t kPackets = 0x59515C, kBuffer = 0x5982A0, kPacketSize = 0x160, kUnlocked = 0x264B60;
constexpr uint32_t kRows = 23, kFourthSide = 4;

struct Fourth {
    uint8_t map, slot, force;
};

const std::vector<Fourth>& Fourths() {
    static std::vector<Fourth> list = [] {
        std::vector<Fourth> v;
        std::vector<uint8_t> d = ReadOverlay("fourth_sides.bin");
        if (d.size() < 4) return v;
        uint32_t n;
        std::memcpy(&n, d.data(), 4);
        for (uint32_t i = 0; i < n && 4 + 4 * i + 3 <= d.size(); i++)
            v.push_back({d[4 + 4 * i], d[5 + 4 * i], d[6 + 4 * i]});
        return v;
    }();
    return list;
}

const Fourth* ForMap(uint32_t map) {
    if (!dw3::XlXtreme()) return nullptr;
    for (const Fourth& f : Fourths())
        if (f.map == map) return &f;
    return nullptr;
}

// per row of the current list: the fourth side's column, -1 none
int g_column[kRows];
// the row being drawn: its fourth side's force and column (-1 none)
uint32_t g_draw_force = 0;
int g_draw_column = -1;
uint32_t g_packet[2] = {};

}  // namespace

// the list's fourth columns, per row (src/game/xl_merged_free.cpp: its rows laid out again, per mode)
void XlFourthColumnsGet(int* out, int n) {
    for (int r = 0; r < n; r++) out[r] = r < int(kRows) ? g_column[r] : -1;
}
void XlFourthColumnsSet(const int* in, int n) {
    for (int r = 0; r < int(kRows); r++) g_column[r] = r < n ? in[r] : -1;
}

// the map's fourth side's force (XTREME), -1 none (src/game/xl_merged_free.cpp)
int XlFourthForceOfMap(uint32_t map) {
    const Fourth* f = ForMap(map);
    return f ? int(f->force) : -1;
}

// the map's fourth side's slot (XTREME), -1 none (src/game/xl_musou.cpp)
int XlFourthSlotOfMap(uint32_t map) {
    const Fourth* f = ForMap(map);
    return f ? int(f->slot) : -1;
}

// [[hook]] at 0xD0801, the row list's loop over the maps (esi = the map): the columns cleared at its start
void Dw3XlFourthRowsStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi == 0)
        for (int& c : g_column) c = -1;
}

// [[hook]] at 0xD08CB, a map's row made from its open sides (edx = the row, esi = the map): its fourth side added
void Dw3XlFourthRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    const Fourth* f = ForMap(ctx.esi);
    uint32_t row = ctx.edx;
    if (!f || row >= kRows) return;
    int open = dw3::XlFreeSlotOpen(f->slot);   // XTREME's own stage unlocks (src/game/xl_musou.cpp)
    if (open < 0) {
        int b = XlVariantBase(f->slot);
        open = b >= 0 && ::kernel::G<uint8_t>(kUnlocked + uint32_t(b)) ? 1 : 0;
    }
    if (!open) return;
    uint32_t n = ::kernel::R32(kCounts + 4 * row);
    g_column[row] = int(n);
    ::kernel::W32(kCounts + 4 * row, n + 1);
}

// [[hook]] at 0xCFD90, a row's forces copied for drawing (ecx = the row, edi = the cursor's column): with a fourth side
// the copy is done here, its force kept apart (on_true "ret")
bool Dw3XlFourthForces(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t row = ctx.ecx;
    g_draw_column = row < kRows ? g_column[row] : -1;
    if (g_draw_column < 0) return false;
    uint32_t n = ::kernel::R32(kCounts + 4 * row), map = ::kernel::R32(kMaps + 4 * row);
    for (uint32_t k = 0; k < n && k < 3; k++) {
        if (int(k) == g_draw_column) continue;
        uint32_t side = ::kernel::R32(kSides + 4 * (row * 3 + k));
        ::kernel::W32(kDrawForces + 4 * k, ::kernel::G<uint8_t>(kForces + map * 3 + side));
    }
    const Fourth* f = ForMap(map);
    g_draw_force = f ? f->force : 0;
    ::kernel::W32(kDrawCount, n);
    ::kernel::W32(kCursor, ctx.edi);
    return true;
}

// [[hook]] at 0xCF949, a side's picture packet picked (esi = the side's column): the fourth side's own (on_true 0xCF950)
bool Dw3XlFourthPacket(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_draw_column < 0 || int(ctx.esi) != g_draw_column || ctx.esi < 3) return false;
    uint32_t buf = ::kernel::R32(kBuffer) & 1;
    if (!g_packet[buf]) g_packet[buf] = ::kernel::CallGuest(ctx, 0x8CC30, {0x10, kPacketSize});
    if (!g_packet[buf]) return false;
    uint32_t third = ::kernel::R32(kPackets + 4 * (buf + 2 * 2));
    if (third) std::memcpy(::kernel::HostPtr(g_packet[buf]), ::kernel::HostPtr(third), kPacketSize);
    ctx.ecx = g_packet[buf];
    return true;
}

// [[hook]] at 0xCFBC8, a side's force read for its picture (column at [esp + 0x10]): the fourth's (on_true 0xCFBCF)
bool Dw3XlFourthForce(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_draw_column < 0 || int(::kernel::R32(ctx.esp + 0x10)) != g_draw_column) return false;
    ctx.esi = g_draw_force;
    return true;
}

// [[hook]] at 0xD05E8, a side picked (ebx = the row, edi = the column): the fourth column is side 4 (on_true 0xD05FB:
// ecx = the map, eax = the side)
bool Dw3XlFourthPick(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t row = ctx.ebx;
    if (row >= kRows || g_column[row] < 0 || int(ctx.edi) != g_column[row]) return false;
    ctx.ecx = ::kernel::R32(kMaps + 4 * row);
    ctx.eax = kFourthSide;
    LOGI("xl fourth side: map %u's fourth side picked", ctx.ecx);
    return true;
}

// [[hook]] at 0x869DA, the slot set from map (eax) and side (cl): side 4 is the map's fourth side
void Dw3XlFourthSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((ctx.ecx & 0xFF) != kFourthSide) return;
    if (const Fourth* f = ForMap(ctx.eax)) ctx.edx = (ctx.edx & ~0xFFu) | f->slot;
}

// [[hook]] at 0x86930, slot -> map and side (slot [esp + 4], map out [esp + 8], side out [esp + 0xC]): a fourth side's
// (on_true "ret")
bool Dw3XlFourthWhere(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return false;
    uint32_t slot = ::kernel::R32(ctx.esp + 4);
    for (const Fourth& f : Fourths()) {
        if (f.slot != slot) continue;
        ::kernel::W32(::kernel::R32(ctx.esp + 8), f.map);
        ::kernel::W32(::kernel::R32(ctx.esp + 12), kFourthSide);
        return true;
    }
    return false;
}

// [[hook]] at 0x86150, map [esp + 4] and side [esp + 8] -> slot: side 4 is the map's fourth side (on_true "ret")
bool Dw3XlFourthSlotOf(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.esp + 8) != kFourthSide) return false;
    const Fourth* f = ForMap(::kernel::R32(ctx.esp + 4));
    if (!f) return false;
    ctx.eax = f->slot;
    return true;
}
