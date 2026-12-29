// The Nanman Campaign, Zhang Jiao's side (XL 86, XTREME): the Peasants' escort (side 0 units 21-24).
// The events give each Peasant a destination cell (action 18 writes the unit record's byte +5 = x << 4 | z for it and
// its group; 0xC5180), first one of x2 z4 / x5 z6 / x13 z2, then x8 z1, the escape area (events 17-21: in area x8 z1
// -> it escapes to x10 z1). A unit not yet arrived (+0x37 = 0) is re-planned round-robin (0x42D97 -> 0x6F7D0): with no
// enemy (+0x3B) or unit (+0x3C != 0xFF) to go for, 0x6F884 plans to its destination cell with 0x6F5B0 (start = its
// cell +0x26 / +0x27; the next cell out to +0x28 / +0x29, direction +0x21; 0 = no path, then +0x46 = 1): a Dijkstra
// (0x6F3E0) over the start, the goal and the map's route node cells (centre bit 0x80 of the 33 x 33 passability table
// at 0x3743D0, collected at 0x6EE90), which takes an equal-cost alternative at random (0x6F534: rand; at 0x6F54C
// eax != 0 keeps the one it has). Re-planned again and again, two of the Peasants wander back and forth in the middle
// of the map (XL and the Remaster too: the original's). GUESS: the random tie-break; the plan log will tell.
// - Log (always, XL 86 in XTREME): each Peasant's cell, destination, arrival, state, targets (+0x36, +0x3B, +0x3C) and
//   no-path flag (+0x46) on change; and each plan's result (next cell, direction) for it on change.
// - Fix (Mods screen "Nanman Campaign escort fix (XL change)", off by default), for a Peasant sent to x8 z1: state 3
//   (as XL's escape step, action 16), any sub-cell slot (0x72C51), and the first of equal-cost alternatives in its
//   plans. dw3_178 showed the cause: units hold a reserved cell (+0x26, sub-cell slot +0x2B; 0x72B00 / 0x72D20) and
//   plan from it; Peasant 22's stayed on x10 z4 / z5 while its group's members took the bridge cells, so it walked
//   back and waited. Destinations stay the events' own (a version with intermediate cells stood still: 175 / 176).
// Plain guest memory: back-portable.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp

namespace {
bool g_fix = false;
}
bool& XlEscortFix() { return g_fix; }   // mod_xl_nanman_escort in settings.toml (src/game/mods.cpp)
}  // namespace dw3
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
int XlVariantSlot();                // src/game/xl_variant.cpp

namespace {
constexpr uint32_t kSlot = 0x4117A4, kNanman = 86, kFirst = 21, kLast = 24, kGoal = 0x81;   // x8 z1
constexpr int kMaxLogs = 400;

struct Escort {
    uint64_t last = ~0ull, plan = ~0ull;   // the logged states
    int logs = 0, plans = 0, samples = 0;
    std::chrono::steady_clock::time_point sampled{};
    float x = 0, z = 0;   // the last sample's position
};
constexpr int kMaxSamples = 300;
Escort g_units[kLast - kFirst + 1];
uint32_t g_planning = 0;   // the Peasant's entry while 0x6F5B0 plans for it (0 for any other unit)
bool g_tie_kept = false;   // its plan met an equal-cost alternative (kept the first)

bool OnNanman() {
    if (!dw3::XlXtreme() || XlVariantSlot() >= 0) return false;
    return XlSlotOf(::kernel::G<uint8_t>(kSlot)) == kNanman;
}

// the Peasant number (21-24) of a battle table entry on XL 86, else 0
uint32_t Peasant(uint32_t entry) {
    if (!entry || ::kernel::G<uint8_t>(entry + 0x34) != 0) return 0;
    uint32_t unit = ::kernel::G<uint8_t>(entry + 0x35);
    if (unit < kFirst || unit > kLast || !::kernel::R32(entry) || !OnNanman()) return 0;
    return unit;
}

uint32_t Cell(uint32_t at) {
    return (uint32_t(::kernel::G<uint8_t>(at)) << 4) | ::kernel::G<uint8_t>(at + 1);
}

// once a second (wall clock) per Peasant, not yet arrived: where it is (entry +4 / +8, cells of 5000), how far it
// moved, its plan (next cell +0x28, direction +0x21, +0x20), its record's kind / rank / type (+0x14 / +0x12 / +0x13),
// its group (+0x3E: the living members' count, cells and the farthest one's distance), and the nearest player's
// distance and cell (0x41180C unit, 0x411814 side, 0x41181C active; 0x78 per player). Capped
void Sample(uint32_t unit, uint32_t entry, uint32_t rec, Escort& e) {
    constexpr uint32_t kTable = 0x3986F8, kEntry = 0x48;
    auto now = std::chrono::steady_clock::now();
    if (e.samples >= kMaxSamples || ::kernel::G<uint8_t>(entry + 0x37)) return;
    if (e.sampled != std::chrono::steady_clock::time_point{} && now - e.sampled < std::chrono::seconds(1)) return;
    e.sampled = now;
    e.samples++;
    float x = ::kernel::G<float>(entry + 4), z = ::kernel::G<float>(entry + 8);
    float moved = e.samples > 1 ? std::sqrt((x - e.x) * (x - e.x) + (z - e.z) * (z - e.z)) : 0.0f;
    e.x = x, e.z = z;
    uint32_t group = ::kernel::G<uint8_t>(entry + 0x3E), members = 0;
    float far = 0;
    char cells[96] = {};
    int k = 0;
    for (uint32_t i = 0; i < 255; i++) {
        uint32_t m = kTable + i * kEntry;
        if (i == unit || ::kernel::G<uint8_t>(m + 0x3D) || ::kernel::G<uint8_t>(m + 0x3E) != group || !::kernel::R32(m))
            continue;
        members++;
        float dx = ::kernel::G<float>(m + 4) - x, dz = ::kernel::G<float>(m + 8) - z;
        far = std::max(far, std::sqrt(dx * dx + dz * dz));
        if (k < int(sizeof(cells)) - 12)
            k += std::snprintf(cells + k, sizeof(cells) - size_t(k), " %u:x%uz%u", i, ::kernel::G<uint8_t>(m + 0x22),
                               ::kernel::G<uint8_t>(m + 0x23));
    }
    float near = -1;
    uint32_t pcell = 0;
    for (uint32_t p = 0; p < 2; p++) {
        if (!::kernel::G<uint8_t>(0x41181C + 0x78 * p)) continue;
        uint32_t pe = kTable + ::kernel::R32(0x411814 + 0x78 * p) * 0x47B8 + ::kernel::R32(0x41180C + 0x78 * p) * kEntry;
        float dx = ::kernel::G<float>(pe + 4) - x, dz = ::kernel::G<float>(pe + 8) - z, d = std::sqrt(dx * dx + dz * dz);
        if (near < 0 || d < near) near = d, pcell = Cell(pe + 0x22);
    }
    // the map objects' blocks (list at [0x452CD4]: +0 next, +4 the object with its cb2 record copy at +0x54: id +0x58,
    // group +0x5D, position +0x60; block +8 group, +0xA state) within 6000 of it, and the opened groups' mask
    // [0x452CD0]: XL's cb2 for map 15 moves a base-group-2 object at (46990, 32017), x9 z6, to group 24 (GUESS: a
    // barricade the Peasants can't pass that no XL 86 event opens)
    char objs[160] = {};
    int ko = 0, no = 0;
    for (uint32_t b = ::kernel::R32(0x452CD4); b && no < 4096; b = ::kernel::R32(b), no++) {
        uint32_t obj = ::kernel::R32(b + 4);
        if (!obj) continue;
        float ox = ::kernel::G<float>(obj + 0x60), oz = ::kernel::G<float>(obj + 0x68);
        if ((ox - x) * (ox - x) + (oz - z) * (oz - z) > 6000.0f * 6000.0f) continue;
        if (ko < int(sizeof(objs)) - 40)
            ko += std::snprintf(objs + ko, sizeof(objs) - size_t(ko), " id %u g %u st %u (%.0f, %.0f);",
                                ::kernel::G<uint16_t>(obj + 0x58), ::kernel::G<uint8_t>(obj + 0x5D),
                                ::kernel::G<uint8_t>(b + 0xA), ox, oz);
    }
    uint32_t next = Cell(entry + 0x28);
    LOGI("nanman escort: unit %u objects near:%s groups open %08X", unit, ko ? objs : " none",
         ::kernel::R32(0x452CD0));
    LOGI("nanman escort: unit %u at (%.0f, %.0f) x%u z%u, moved %.0f, next x%u z%u dir %u/%u, kind %u rank %u type %u; "
         "group %u: %u more%s, farthest %.0f; nearest player %.0f at x%u z%u%s",
         unit, x, z, ::kernel::G<uint8_t>(entry + 0x22), ::kernel::G<uint8_t>(entry + 0x23), moved, next >> 4,
         next & 15, ::kernel::G<uint8_t>(entry + 0x21), ::kernel::G<uint8_t>(entry + 0x20),
         ::kernel::G<uint8_t>(rec + 0x14), ::kernel::G<uint8_t>(rec + 0x12), ::kernel::G<uint8_t>(rec + 0x13), group,
         members, cells, far, near, pcell >> 4, pcell & 15, e.samples == kMaxSamples ? " (no more samples)" : "");
}
}  // namespace

// [[hook]] at 0x74150, a unit's move update (edi = its battle table entry: record pointer, +0x22 / +0x23 its cell,
// +0x34 side, +0x35 unit, +0x37 arrived): XL 86's Peasants' state, logged on change
void Dw3XlEscort(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t entry = ctx.edi, unit = Peasant(entry);
    if (!unit) return;
    Escort& e = g_units[unit - kFirst];
    uint32_t rec = ::kernel::R32(entry);
    uint32_t cell = Cell(entry + 0x22), dest = ::kernel::G<uint8_t>(rec + 5);
    uint32_t arrived = ::kernel::G<uint8_t>(entry + 0x37), state = ::kernel::G<uint8_t>(rec + 0x15);
    uint32_t mode = ::kernel::G<uint8_t>(entry + 0x36), enemy = ::kernel::G<uint8_t>(entry + 0x3B);
    uint32_t follow = ::kernel::G<uint8_t>(entry + 0x3C), stuck = ::kernel::G<uint8_t>(entry + 0x46);
    Sample(unit, entry, rec, e);
    // the fix: a Peasant sent to x8 z1 and not there yet moves in state 3, as XL's own escape step gives it after x8 z1
    // (action 16, 0xC4F90: record +0x15 = 3, arrival +0x37 = 0): 0x40940 then lets it into a cell whatever the cell's
    // other units (it reads state 3 as mode 3); the arrival at x8 z1 (0x74177) puts it back to 0 and the escape events
    // take over. dw3_178: unit 22's reserved cell (+0x26, the cell occupancy at 0x72B00 / 0x72D20) stayed behind on
    // x10 z4 / x10 z5 while its group's members filled the bridge cells x9 z3 / x8 z2, so it planned from there and
    // walked back (and waited at sub-cell points for minutes)
    if (dw3::XlEscortFix() && ::kernel::G<uint8_t>(rec + 5) == kGoal && !::kernel::G<uint8_t>(entry + 0x37) &&
        ::kernel::G<uint8_t>(rec + 0x15) == 0) {
        ::kernel::G<uint8_t>(rec + 0x15) = 3;
        LOGI("nanman escort: unit %u heads for x8 z1 in state 3 (the escape step's way)", unit);
    }
    uint64_t s = (uint64_t(cell) << 56) | (uint64_t(dest) << 48) | (uint64_t(arrived) << 40) | (uint64_t(state) << 32) |
                 (mode << 24) | (enemy << 16) | (follow << 8) | stuck;
    if (s == e.last || e.logs >= kMaxLogs) return;
    e.last = s;
    e.logs++;
    LOGI("nanman escort: unit %u cell x%u z%u, destination x%u z%u%s, state %u, mode %u, enemy %u, follow %u%s%s", unit,
         cell >> 4, cell & 15, dest >> 4, dest & 15, arrived ? " (arrived)" : "", state, mode, enemy, follow,
         stuck ? ", no path" : "", e.logs == kMaxLogs ? " (no more lines for this unit)" : "");
}

// [[hook]] at 0x6FB62, 0x6F884's plan about to run (esi = the unit's entry): a Peasant's is marked
void Dw3XlEscortPlan(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_planning = Peasant(ctx.esi) ? ctx.esi : 0;
    g_tie_kept = false;
}

// [[hook]] at 0x72C51, a unit's sub-cell slot search in its next cell (0x72B00, esi = the entry; ecx = the cell's
// taken-slot mask, eax = this slot's bit): with the mod a Peasant on its way to x8 z1 takes any slot (as a unit in
// mode 3 / 4 does), so its group's members can't keep it out of the bridge cells
void Dw3XlEscortSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlEscortFix() || !Peasant(ctx.esi)) return;
    if (::kernel::G<uint8_t>(::kernel::R32(ctx.esi) + 5) != kGoal) return;
    ctx.ecx = 0;
}

// [[hook]] at 0x6F54C, the Dijkstra's equal-cost pick (eax = the random draw; nonzero keeps the alternative it has):
// with the mod a Peasant's plan always keeps it
void Dw3XlEscortTie(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_planning || !dw3::XlEscortFix()) return;
    ctx.eax = 1;
    g_tie_kept = true;
}

// [[hook]] at 0x6FB71, the plan done (eax = 0: no path; esi = the entry): a Peasant's result, logged on change
void Dw3XlEscortPlanned(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t entry = g_planning;
    g_planning = 0;
    if (!entry || entry != ctx.esi) return;
    uint32_t unit = ::kernel::G<uint8_t>(entry + 0x35);
    Escort& e = g_units[unit - kFirst];
    uint32_t start = Cell(entry + 0x26), next = Cell(entry + 0x28), dir = ::kernel::G<uint8_t>(entry + 0x21);
    uint32_t dest = ::kernel::G<uint8_t>(::kernel::R32(entry) + 5);
    uint64_t s = (uint64_t(start) << 40) | (uint64_t(next) << 32) | (dir << 24) | (dest << 16) |
                 ((ctx.eax ? 1u : 0u) << 8) | (g_tie_kept ? 1u : 0u);
    if (s == e.plan || e.plans >= kMaxLogs) return;
    e.plan = s;
    e.plans++;
    LOGI("nanman escort: unit %u plan from x%u z%u to x%u z%u: %s x%u z%u, direction %u%s%s", unit, start >> 4,
         start & 15, dest >> 4, dest & 15, ctx.eax ? "next" : "NO PATH, next", next >> 4, next & 15, dir,
         g_tie_kept ? " (a tie, the first kept)" : "", e.plans == kMaxLogs ? " (no more lines for this unit)" : "");
}
