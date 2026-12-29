// Merged Free Mode (F1, Xtreme Legends: "Free Mode: one stage list", xl_merged_free_mode, off by default; XL content
// on): as the remasters list it, one stage select with the base game's sides and XL's together, no XTREME / ORIGINAL
// question before it. A map's sides list has its ORIGINAL sides first, then its XTREME ones, each with XL's XTREME
// badge; every side shows its DIFFICULTY flags (XL's table has the base slots too). Off: nothing here runs.
//
// The port runs XTREME and ORIGINAL as two states of the game's tables (src/game/xl_mode.cpp: XlSetXtreme), so a side
// is a slot in one of them. The stage select (0xD06C0(7)) builds its rows once (0xD07FA-0xD091E: per row the side
// count 0x594F70, the map 0x594FD0, the sides 0x595030 + row * 12, the row count 0x594F34) and its loop (0xD0360: ebx
// the row, edi the column, ebp 0 the list / 1 the sides) moves the column within the row's count. Here:
// - the screen opens in XTREME (its pictures are XL's: names, DIFFICULTY); after the game's build (XTREME's rows,
//   the fourth sides with them, src/game/xl_fourth_side.cpp) the ORIGINAL rows are built too (0x87AD0 per map, as
//   the game's loop does), and both are laid over one row list, the union of their maps (map order, as the game's);
// - a row's sides open in ORIGINAL when it has any there, else XTREME; stepping right past the last ORIGINAL side
//   switches to XTREME's sides of the row, and left past XTREME's first back (the game's tables switched with the
//   row arrays and the fourth columns; 0xCFD90 copies the new row's forces for drawing);
// - a side picked runs in the mode it is listed in: the game's tables are that mode's already.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
}
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
bool& XlMode();
void XlSetXtreme(bool xtreme);
bool& FreeBattles();   // src/game/free_battles.cpp: More Free Mode battles
}  // namespace dw3
void XlFourthColumnsGet(int* out, int n);         // src/game/xl_fourth_side.cpp
void XlFourthColumnsSet(const int* in, int n);
int XlFourthForceOfMap(uint32_t map);

namespace {
using ::kernel::CallGuest64;
constexpr uint32_t kRowCount = 0x594F34, kCounts = 0x594F70, kMaps = 0x594FD0, kSides = 0x595030;
constexpr uint32_t kScreenMode = 0x594F10, kPanelState = 0x595144;
constexpr uint32_t kFree = 7, kRows = 23, kNoMap = 0x17, kMinRows = 6;
constexpr uint32_t kTagId = 0x3D;   // its palette's id (after the DIFFICULTY rows' 0x3C)
constexpr uint32_t kRow = 0x595148, kColumn = 0x594F1C, kTimer = 0x594F6C, kBuffer = 0x5982A0;
constexpr uint32_t kSidePackets = 0x59515C, kPacketSize = 0x160;
constexpr uint32_t kSideForces = 0x265968;

bool g_setting = false;
bool g_active = false;   // this visit of the stage select is merged

struct Image {
    uint32_t counts[kRows] = {}, sides[kRows * 3] = {};
    int fourth[kRows];
    uint8_t forces[kRows][4] = {};   // each column's force, for the one list of both
};
Image g_img[2];          // 0 ORIGINAL, 1 XTREME
uint32_t g_maps[kRows] = {}, g_rows = 0;

// the screen's texture room ends with its own pictures (what went past them landed over its own, 11-09: the years'
// picture showed the tag), so ours go in its file before the game converts it (tools/xl/make_merged_free.py): the base game's stage
// names over XL's in the name picture (9) for maps listed with their base sides, map 0's base card over XL's (12),
// and XL's XTREME tag (save_list_modes.tm2, its second row) in the place of the matchup line's picture (10; the
// merged panel has none)
constexpr uint32_t kNamePicture = 9, kMatchupPicture = 10, kCard0Picture = 12;
std::vector<uint8_t> g_name_rows, g_card0, g_tag_file;
bool g_files = false;
bool g_stock[kRows] = {};       // this visit: the map is listed with its base sides
uint32_t g_tag_buf = 0, g_next = 0, g_matchup_place = 0;
struct Tag {
    uint32_t tex[2] = {};
    bool ok = false;
} g_tag;

std::vector<uint8_t> ReadRunan(const char* name) {
    std::ifstream f(dw3::XlRunanFile(name), std::ios::binary);   // (German active: the pack's copy, German names)
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
uint32_t g_sides_row = 0xFFFFFFFFu;   // the row whose sides are up
uint32_t g_extra[4][2] = {};          // side packets past the game's three, by buffer
uint32_t g_tag_pk[4][2] = {};         // the XTREME badges' packets (a side's row copied), by buffer

void Put(int mode) {
    const Image& m = g_img[mode];
    uint32_t n = std::max(g_rows, kMinRows);
    for (uint32_t r = 0; r < kRows; r++) {
        ::kernel::W32(kCounts + 4 * r, r < g_rows ? m.counts[r] : 0);
        ::kernel::W32(kMaps + 4 * r, r < g_rows ? g_maps[r] : kNoMap);
        for (uint32_t k = 0; k < 3; k++) ::kernel::W32(kSides + 4 * (r * 3 + k), m.sides[r * 3 + k]);
    }
    ::kernel::W32(kRowCount, n);
    XlFourthColumnsSet(m.fourth, int(kRows));
}

// the game in the mode, its arrays with it
void Switch(int mode) {
    if (int(dw3::XlXtreme()) != mode) dw3::XlSetXtreme(mode == 1);
    Put(mode);
}

// the row's forces for drawing again, the cursor on column col (0xCFD90: ecx the row, edi the column)
void Forces(X86Context& ctx, uint32_t row, uint32_t col) {
    uint32_t ecx = ctx.ecx, edi = ctx.edi;
    ctx.ecx = row;
    ctx.edi = col;
    ::kernel::CallGuest(ctx, 0xCFD90, {});
    ctx.ecx = ecx;
    ctx.edi = edi;
}
}  // namespace

namespace dw3 {
bool& XlMergedFree() { return g_setting; }   // xl_merged_free_mode in settings.toml (src/common/game_info.cpp)
// Free Mode goes without the XTREME / ORIGINAL question (src/game/xl_mode.cpp)
bool XlMergedFreeOn() { return g_setting && XlMode(); }
// the stage select now is merged (src/game/xl_musou.cpp: the DIFFICULTY row in ORIGINAL too)
bool XlMergedActive() { return g_active && g_setting && XlMode(); }
}  // namespace dw3

// [[hook]] at 0xD06D1, the stage select opening (its mode at [esp + 0x14], 7 Free Mode) before its pictures load:
// merged, XTREME (XL's pictures), and which maps have base sides (their names and card the base game's)
void Dw3XlMergedOpen(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_active = false;
    std::memset(g_stock, 0, sizeof(g_stock));
    g_matchup_place = 0;
    if (!dw3::XlMergedFreeOn() || ::kernel::R32(ctx.esp + 0x14) != kFree) return;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_files = false;   // (a pack switched)
    if (!g_files) {
        g_files = true;
        g_name_rows = ReadRunan("merged_stock_name_rows.bin");
        g_card0 = ReadRunan("merged_stock_card0.tm2");
        g_tag_file = ReadRunan("save_list_modes.tm2");
        if (g_name_rows.empty() || g_card0.empty() || g_tag_file.empty())
            LOGW("xl merged free mode: xl\runan files missing (tools/xl/make_merged_free.py, make_save_list.py)");
    }
    dw3::XlSetXtreme(false);
    for (uint32_t map = 0; map < kRows; map++) g_stock[map] = ::kernel::CallGuest(ctx, 0x87AD0, {map}) != 0;
    dw3::XlSetXtreme(true);
}

// [[hook]] at 0xD0664, the screen's picture esi converted (0xD8B50(picture [esp], place [esp + 4], ...)): merged, the
// base game's names and card into XL's pictures first; the matchup picture's place kept for the tag
void Dw3XlMergedPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlMergedFreeOn() || !dw3::XlXtreme()) return;
    const uint32_t pic = ::kernel::R32(ctx.esp), i = ctx.esi;
    const uint32_t hdr = ::kernel::G<uint16_t>(pic + 16 + 12), pixels = pic + 16 + hdr;
    if (i == kMatchupPicture) g_matchup_place = ::kernel::R32(ctx.esp + 4);
    if (i == kNamePicture && ::kernel::G<uint16_t>(pic + 16 + 0x14) == 304) {
        constexpr uint32_t kRowBytes = 48 * 152;
        for (size_t o = 0; o + 1 + kRowBytes <= g_name_rows.size(); o += 1 + kRowBytes) {
            uint32_t map = g_name_rows[o];
            if (map < kRows && g_stock[map])
                std::memcpy(::kernel::HostPtr(pixels + map * kRowBytes), &g_name_rows[o + 1], kRowBytes);
        }
    }
    if (i == kCard0Picture && g_stock[0] && g_card0.size() > 32 &&
        ::kernel::R32(pic + 16) == *reinterpret_cast<const uint32_t*>(&g_card0[16]))
        std::memcpy(::kernel::HostPtr(pic), g_card0.data(), g_card0.size());
}

// [[hook]] at 0xD06AA, the stage select's pictures converted: merged, XL's XTREME tag into the matchup picture's place
void Dw3XlMergedTagTexture(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_tag.ok = false;
    if (!dw3::XlMergedFreeOn() || !g_matchup_place || g_tag_file.size() < 64) return;
    if (!g_tag_buf) g_tag_buf = mem::AllocSystem(uint32_t(g_tag_file.size() + 15) & ~15u, 64);
    if (!g_next) g_next = mem::AllocSystem(16, 16);
    if (!g_tag_buf || !g_next) return;
    std::memcpy(::kernel::HostPtr(g_tag_buf), g_tag_file.data(), g_tag_file.size());
    ::kernel::W32(g_next, g_matchup_place);
    uint64_t t = CallGuest64(ctx, 0xD8B50, {g_tag_buf, g_matchup_place, g_next, kTagId, 1});
    g_tag.tex[0] = uint32_t(t), g_tag.tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as 0xD8410(lo, hi, 2)
    g_tag.ok = true;
}

// [[hook]] at 0xD0926, the stage select's rows built (XTREME's): merged, ORIGINAL's built too and both laid over one
// row list
void Dw3XlMergedRows(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_active = false;
    if (!dw3::XlMergedFreeOn() || ::kernel::R32(kScreenMode) != kFree || !dw3::XlXtreme()) return;
    // XTREME's, as the game built them
    struct Row {
        uint32_t count = 0, sides[3] = {};
        int fourth = -1;
        bool on = false;
        uint8_t forces[4] = {};
    } x[kRows], o[kRows];
    int fourth[kRows];
    XlFourthColumnsGet(fourth, int(kRows));
    uint32_t n = std::min(::kernel::R32(kRowCount), kRows);
    for (uint32_t r = 0; r < n; r++) {
        uint32_t map = ::kernel::R32(kMaps + 4 * r);
        if (map >= kRows) continue;
        Row& w = x[map];
        w.on = true;
        w.count = ::kernel::R32(kCounts + 4 * r);
        for (uint32_t k = 0; k < 3; k++) w.sides[k] = ::kernel::R32(kSides + 4 * (r * 3 + k));
        w.fourth = fourth[r];
        // the columns' forces as 0xCFD90 and the fourth side's drawing take them
        for (uint32_t k = 0, j = 0; k < w.count && k < 4; k++) {
            if (int(k) == w.fourth) {
                int f = XlFourthForceOfMap(map);
                w.forces[k] = uint8_t(f < 0 ? 0 : f);
                continue;
            }
            w.forces[k] = ::kernel::G<uint8_t>(kSideForces + map * 3 + w.sides[j < 3 ? j : 2]);
            j++;
        }
    }
    // ORIGINAL's, as 0xD084E-0xD08CB makes them: 0x87AD0(map)'s bits 1 / 2 / 4 the sides 0 / 1 / 2
    dw3::XlSetXtreme(false);
    for (uint32_t map = 0; map < kRows; map++) {
        uint32_t bits = ::kernel::CallGuest(ctx, 0x87AD0, {map});
        if (!bits) continue;
        Row& w = o[map];
        w.on = true;
        for (uint32_t k = 0; k < 3; k++)
            if (bits & (1u << k)) {
                // the Musou-only battles (maps 20-22) in Free Mode: Allied Forces, as the mod labels them
                // (src/game/free_battles.cpp; the table holds the stock 0, Han, in ORIGINAL)
                bool mod = map >= 20 && dw3::FreeBattles();
                w.forces[w.count] = mod ? 1 : ::kernel::G<uint8_t>(kSideForces + map * 3 + k);
                w.sides[w.count++] = k;
            }
    }
    dw3::XlSetXtreme(true);
    g_rows = 0;
    for (Image& m : g_img) {
        std::memset(m.counts, 0, sizeof(m.counts));
        std::memset(m.sides, 0, sizeof(m.sides));
        std::fill(std::begin(m.fourth), std::end(m.fourth), -1);
    }
    uint32_t both = 0;
    for (uint32_t map = 0; map < kRows; map++) {
        if (!x[map].on && !o[map].on) continue;
        uint32_t r = g_rows++;
        g_maps[r] = map;
        if (x[map].on && o[map].on) both++;
        const Row* src[2] = {&o[map], &x[map]};
        for (int m = 0; m < 2; m++) {
            g_img[m].counts[r] = src[m]->count;
            for (uint32_t k = 0; k < 3; k++) g_img[m].sides[r * 3 + k] = src[m]->sides[k];
            g_img[m].fourth[r] = src[m]->fourth;
            std::memcpy(g_img[m].forces[r], src[m]->forces, 4);
        }
    }
    Put(1);
    g_active = true;
    g_sides_row = 0xFFFFFFFFu;
    for (uint32_t r = 0; r < g_rows; r++)
        if (g_img[1].counts[r]) LOGI("xl merged free mode: map %u: %u ORIGINAL + %u XTREME sides", g_maps[r], g_img[0].counts[r], g_img[1].counts[r]);
    LOGI("xl merged free mode: %u rows (%u with both modes' sides)", g_rows, both);
}

// [[hook]] at 0xD0418, the row's sides opening (ebx = the row; its forces copied next, 0xCFD90): ORIGINAL's sides
// first when it has any
void Dw3XlMergedSidesOpen(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlMergedActive() || ctx.ebx >= g_rows) return;
    uint32_t r = ctx.ebx;
    g_sides_row = r;
    LOGI("xl merged free mode: map %u's sides: %u ORIGINAL, %u XTREME", g_maps[r], g_img[0].counts[r], g_img[1].counts[r]);
    Switch(g_img[0].counts[r] ? 0 : 1);
}

// for the mouse (src/game/menu_mouse.cpp): the merged list's sides, the one the cursor is on, the cursor to another
namespace dw3 {
int XlMergedSides(uint32_t stage) {
    if (!XlMergedActive() || stage >= g_rows || stage != g_sides_row) return 0;
    return int(g_img[0].counts[stage] + std::min<uint32_t>(g_img[1].counts[stage], 4));
}
int XlMergedSide(uint32_t column) { return int((XlXtreme() ? g_img[0].counts[g_sides_row] : 0) + column); }
uint32_t XlMergedSideTo(X86Context& ctx, uint32_t stage, int side) {
    const int original = int(g_img[0].counts[stage]), mode = side < original ? 0 : 1;
    const uint32_t column = uint32_t(mode ? side - original : side);
    if (int(XlXtreme()) != mode) {
        Switch(mode);
        Forces(ctx, stage, column);
    }
    return column;
}
}  // namespace dw3

// [[hook]] at 0xD05A5, right on the sides (ebx = the row, edi = the column): past ORIGINAL's last side, XTREME's
// first (on_true 0xD05B1: the sound, edi + 1 stored)
bool Dw3XlMergedRight(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t row = ctx.ebx;
    if (!dw3::XlMergedActive() || row >= g_rows || dw3::XlXtreme()) return false;
    if (ctx.edi + 1 != g_img[0].counts[row] || !g_img[1].counts[row]) return false;
    LOGI("xl merged free mode: map %u, into XTREME's sides", g_maps[row]);
    Switch(1);
    Forces(ctx, row, 0);
    ctx.edi = 0xFFFFFFFFu;
    return true;
}

// [[hook]] at 0xD0574, left on the sides (ebx = the row, edi = the column, esi = 0): before XTREME's first side,
// ORIGINAL's last (on_true 0xD0578: the sound, edi - 1 stored)
bool Dw3XlMergedLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t row = ctx.ebx;
    if (!dw3::XlMergedActive() || row >= g_rows || !dw3::XlXtreme()) return false;
    if (ctx.edi != 0 || !g_img[0].counts[row]) return false;
    uint32_t last = g_img[0].counts[row] - 1;
    LOGI("xl merged free mode: map %u, back to ORIGINAL's sides", g_maps[row]);
    Switch(0);
    Forces(ctx, row, last);
    ctx.edi = last + 1;
    return true;
}

// [[hook]] at 0xCF8F0, the sides' list drawn (a bar and a force name a side, from 0x594F18 / 0x594F20; 0x595144 the
// list's state, 0x594F6C its timer): merged, both modes' sides in one list, ORIGINAL's first, the cursor's lit across
// them; done here as 0xCF8F0 does it, with packets of our own past the game's three (on_true "ret")
bool Dw3XlMergedSidesDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t state = ::kernel::R32(kPanelState), row = g_sides_row;
    if (!dw3::XlMergedActive() || state == 4 || row >= g_rows) return false;
    const uint32_t no = g_img[0].counts[row], nx = std::min<uint32_t>(g_img[1].counts[row], 4), n = no + nx;
    if (!n || n > 7) return false;
    const uint32_t buf = ::kernel::R32(kBuffer) & 1, list = 0x456BC0 + buf * 32;
    const int t = int(::kernel::R32(kTimer));
    const uint32_t cursor = (dw3::XlXtreme() ? no : 0) + ::kernel::R32(kColumn);
    const uint32_t first = ::kernel::R32(kSidePackets + 4 * buf);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t pk;
        if (i < 3) {
            pk = ::kernel::R32(kSidePackets + 4 * (buf + 2 * i));
        } else {
            uint32_t& e = g_extra[i - 3][buf];
            if (!e) e = ::kernel::CallGuest(ctx, 0x8CC30, {0x10, kPacketSize});
            if (!e || !first) continue;
            std::memcpy(::kernel::HostPtr(e), ::kernel::HostPtr(first), kPacketSize);
            pk = e;
        }
        if (!pk) continue;
        const uint8_t force = i < no ? g_img[0].forces[row][i] : g_img[1].forces[row][i - no];
        const bool lit = i == cursor;
        // the bar
        const int y = (int(i) - int(n)) * 32 + 0x110;
        int ax = state == 0 ? ((0x10 - t) * 0x1C0) / 16 : state == 3 ? (t * 0x1C0) / 8 : 0;
        ax += 0xC0;
        const uint16_t y0 = uint16_t(y << 4), y1 = uint16_t((y + 0x20) << 4);
        ::kernel::G<uint16_t>(pk + 0x80) = uint16_t(ax << 4);
        ::kernel::G<uint16_t>(pk + 0x82) = y0;
        ::kernel::W32(pk + 0x84, 0x384);
        ::kernel::G<uint16_t>(pk + 0x90) = 0x2800;
        ::kernel::G<uint16_t>(pk + 0x92) = y0;
        ::kernel::W32(pk + 0x94, 0x384);
        ::kernel::G<uint16_t>(pk + 0xA0) = uint16_t(ax << 4);
        ::kernel::G<uint16_t>(pk + 0xA2) = y1;
        ::kernel::W32(pk + 0xA4, 0x384);
        ::kernel::G<uint16_t>(pk + 0xB0) = 0x2800;
        ::kernel::G<uint16_t>(pk + 0xB2) = y1;
        ::kernel::W32(pk + 0xB4, 0x384);
        uint8_t c0 = 0, c1 = 0, c2 = 0;
        if (lit && state == 1) {   // the cursor's bar pulsing
            int e = t % 32, v = e < 16 ? e : 32 - e;
            c0 = uint8_t((v * 64) / 16 + 0x40);
            c1 = c2 = uint8_t((v * 8) / 16 + 8);
        } else if (lit && state == 2) {   // picked
            int e = t % 16, v = e < 8 ? e : 16 - e;
            c0 = uint8_t((v * 0x7F) / 8 + 0x80);
            c1 = uint8_t((v * 0xE0) / 8 + 0x10);
            c2 = uint8_t((v * 64) / 8 + 0x10);
        }
        ::kernel::G<uint8_t>(pk + 0xA8) = c0, ::kernel::G<uint8_t>(pk + 0x88) = c0;
        ::kernel::G<uint8_t>(pk + 0xA9) = c1, ::kernel::G<uint8_t>(pk + 0x89) = c1;
        ::kernel::G<uint8_t>(pk + 0xAA) = c2, ::kernel::G<uint8_t>(pk + 0x8A) = c2;
        // the force's name: its 32-line row of the force names
        const int f = int(force) * 32;
        ::kernel::G<uint16_t>(pk + 0x14A) = uint16_t((f << 4) + 0x208);
        ::kernel::G<uint16_t>(pk + 0x13A) = uint16_t((f << 4) + 8);
        uint64_t clamp = ((((uint64_t(f + 0x1F)) << 10) | uint64_t(f)) << 24) | 0x2DC00A;
        ::kernel::W32(pk + 0x100, uint32_t(clamp));
        ::kernel::W32(pk + 0x104, uint32_t(clamp >> 32));
        ::kernel::G<uint16_t>(pk + 0x138) = 8;
        ::kernel::G<uint16_t>(pk + 0x148) = 0xB88;
        const int d = state == 0 ? 0x2D0 - (t * 0x268) / 16 : 0;
        const int nx0 = 0x1B0 - d;
        ::kernel::G<uint16_t>(pk + 0x140) = uint16_t(nx0 << 4);
        ::kernel::G<uint16_t>(pk + 0x142) = y0;
        ::kernel::W32(pk + 0x144, 0x384);
        ::kernel::G<uint16_t>(pk + 0x150) = uint16_t((nx0 + 0xB8) << 4);
        ::kernel::G<uint16_t>(pk + 0x152) = y1;
        ::kernel::W32(pk + 0x154, 0x384);
        uint8_t rgb = 0x30, a = 0x80;
        if (state == 0) a = uint8_t((t << 7) / 16);
        else if (state == 3) a = uint8_t(0x80 - (t << 7) / 8);
        else if (lit) rgb = 0x80;
        ::kernel::G<uint8_t>(pk + 0x130) = rgb, ::kernel::G<uint8_t>(pk + 0x131) = rgb, ::kernel::G<uint8_t>(pk + 0x132) = rgb;
        ::kernel::G<uint8_t>(pk + 0x133) = a;
        ::kernel::W32(pk + 0x134, 0x3F800000);
        ::kernel::CallGuest(ctx, 0xE7390, {list, pk, 0x16, 0, 0, 0});
        // an XTREME side: XL's XTREME badge left of its name, as the remasters tag them; the row's packet copied, its
        // bar folded to nothing and its name sprite (at 0xC0) showing the badge
        if (i < no || !g_tag.ok) continue;
        uint32_t& b = g_tag_pk[i - no][buf];
        if (!b) b = ::kernel::CallGuest(ctx, 0x8CC30, {0x10, kPacketSize});
        if (!b) continue;
        std::memcpy(::kernel::HostPtr(b), ::kernel::HostPtr(pk), kPacketSize);
        for (uint32_t o : {0x90u, 0xA0u, 0xB0u}) ::kernel::W32(b + o, ::kernel::R32(b + 0x80));
        constexpr int bw = 96, bh = 24, bv = 24;   // save_list_modes.tm2's XTREME row
        const int bx = nx0 - bw - 8, by = y + 4;
        const uint32_t s0 = b + 0xC0;
        ::kernel::W32(s0 + 0x60, g_tag.tex[0]);
        ::kernel::W32(s0 + 0x64, g_tag.tex[1]);
        ::kernel::G<uint16_t>(s0 + 0x80) = uint16_t(bx << 4);
        ::kernel::G<uint16_t>(s0 + 0x82) = uint16_t(by << 4);
        ::kernel::G<uint16_t>(s0 + 0x90) = uint16_t((bx + bw) << 4);
        ::kernel::G<uint16_t>(s0 + 0x92) = uint16_t((by + bh) << 4);
        ::kernel::G<uint16_t>(s0 + 0x78) = 8;
        ::kernel::G<uint16_t>(s0 + 0x7A) = uint16_t((bv << 4) + 8);
        ::kernel::G<uint16_t>(s0 + 0x88) = uint16_t((bw << 4) + 8);
        ::kernel::G<uint16_t>(s0 + 0x8A) = uint16_t(((bv + bh) << 4) + 8);
        uint64_t bclamp = (uint64_t(bv + bh - 1) << 34) | (uint64_t(bv) << 24) | (uint64_t(bw - 1) << 14) | 0xA;
        ::kernel::W32(s0 + 0x40, uint32_t(bclamp));
        ::kernel::W32(s0 + 0x44, uint32_t(bclamp >> 32));
        ::kernel::G<uint8_t>(s0 + 0x70) = 0x80, ::kernel::G<uint8_t>(s0 + 0x71) = 0x80, ::kernel::G<uint8_t>(s0 + 0x72) = 0x80;
        ::kernel::CallGuest(ctx, 0xE7390, {list, b, 0x16, 0, 0, 0});
    }
    return true;
}
