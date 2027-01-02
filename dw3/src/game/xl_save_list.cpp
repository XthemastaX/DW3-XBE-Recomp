// The Musou save list as XL has it (XL content on): each play data slot says XTREME or ORIGINAL, and an XTREME slot
// shows its stage by XL's name and picture (the user's PS2 capture, 11-09: "XTREME" over the character's name, "Battle
// of Ru Nan" and Ru Nan's night palace). LOAD GAME takes the slot's mode: no XTREME / ORIGINAL selector before it.
//
// The Xbox's list (entry 0xD5F80(0 load / 1 save, &slot); 0xD4E60 converts file 1269's 30 pictures, ids 0x18-0x35):
// - records of 0x28 bytes at 0x596C30, one per slot (+0 data present, +0x20 the last stage's map, +0x24 the slot
//   number, 0-98), drawn through the sorted pointers at 0x597C00 by 0xD3B50, a row's packets at [ebp - 0x30]:
//   the slot number "%02d" (0x8A3A0: three 0xA0 sprite packets at +0x14E0), the thumbnail (+0xF40, texture
//   0x596B78 + map * 8 at +0xFA0) and the stage name (+0xFE0: 1269 picture 6, 152 x 24 by map, at +0x1040)
// - saving writes slot n with 0xBD6E0(n + 3) (0xD5D46; n at 0x597BB4); loading returns n to 0x85B10's caller
// XL's pictures (2023: picture 7 its versions' names, 152 x 120, rows Ru Nan / Diao Chan's Escape / You Ting / Wu
// Navy Skirmish / the Nanman Campaign; 8 ORIGINAL / XTREME, 96 x 48; 32 Ru Nan's night palace, 128 x 64) are
// xl\runan\save_list_*.tm2 (tools/xl/make_save_list.py). The label takes the slot number's place (the user, 11-09).
// The modes live in xl_items.bin ("XLSM"); slots saved before it count as ORIGINAL (the user, 11-09).
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <istream>
#include <ostream>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: the German pack's copy, if any
bool XlXtreme();          // src/game/xl_mode.cpp
bool& XlMode();
void XlSetXtreme(bool xtreme);
}  // namespace dw3
void XlItemsChanged();    // src/game/xl_items.cpp
void XlItemsWriteNow();

namespace {
using ::kernel::CallGuest64;
constexpr uint32_t kSlots = 99;
constexpr char kTag[4] = {'X', 'L', 'S', 'M'};
constexpr uint8_t kVersion = 1;
uint8_t g_mode[kSlots] = {};   // 0 saved before the modes (ORIGINAL), 1 ORIGINAL, 2 XTREME

constexpr uint32_t kSlotChosen = 0x597BB4;
constexpr uint32_t kStockNames = 0x596B70;   // the Xbox's names' picture, its TEX0
constexpr uint32_t kFirstId = 0x36;   // after the screen's 30 pictures (ids 0x18-0x35)
enum { kNames, kModes, kPalace, kPics };
const char* const kFiles[kPics] = {"save_list_names.tm2", "save_list_modes.tm2", "save_list_ru_nan.tm2"};

struct Pictures {
    bool tried = false;
    uint32_t file[kPics] = {}, next = 0;
    uint32_t tex[kPics][2] = {};
    bool ok = false;   // converted for this visit of the screen
} g_pics;

// XL's own names (2023 picture 7's row) by map, -1 the Xbox's; You Ting (17) is not XL's version in the port yet
int NameRow(uint32_t map) {
    switch (map) {
        case 0: return 0;
        case 6: return 1;
        case 22: return 3;
        case 15: return 4;
        default: return -1;
    }
}

void Sprite(uint32_t p, const uint32_t tex[2], int x, int y, int w, int h, int v) {
    ::kernel::W32(p + 0x60, tex[0]);
    ::kernel::W32(p + 0x64, tex[1]);
    ::kernel::G<uint16_t>(p + 0x80) = uint16_t(x << 4);
    ::kernel::G<uint16_t>(p + 0x82) = uint16_t(y << 4);
    ::kernel::G<uint16_t>(p + 0x90) = uint16_t((x + w) << 4);
    ::kernel::G<uint16_t>(p + 0x92) = uint16_t((y + h) << 4);
    ::kernel::G<uint16_t>(p + 0x78) = 8;
    ::kernel::G<uint16_t>(p + 0x7A) = uint16_t((v << 4) + 8);
    ::kernel::G<uint16_t>(p + 0x88) = uint16_t((w << 4) + 8);
    ::kernel::G<uint16_t>(p + 0x8A) = uint16_t(((v + h) << 4) + 8);
    // CLAMP: region clamp, u 0..w - 1, v the row's h lines (as 0xD4622 builds the name's)
    uint64_t clamp = (uint64_t(v + h - 1) << 34) | (uint64_t(v) << 24) | (uint64_t(w - 1) << 14) | 0xA;
    ::kernel::W32(p + 0x40, uint32_t(clamp));
    ::kernel::W32(p + 0x44, uint32_t(clamp >> 32));
}

void Hide(uint32_t p) {   // a zero-size sprite
    ::kernel::G<uint16_t>(p + 0x90) = ::kernel::G<uint16_t>(p + 0x80);
    ::kernel::G<uint16_t>(p + 0x92) = ::kernel::G<uint16_t>(p + 0x82);
}
}  // namespace

// a slot's mode for xl_items.bin, after XTREME's stage unlocks ("XLSM", version, count, a byte per slot)
void XlSlotModesWrite(std::ostream& f) {
    uint8_t h[6] = {uint8_t(kTag[0]), uint8_t(kTag[1]), uint8_t(kTag[2]), uint8_t(kTag[3]), kVersion, kSlots};
    f.write(reinterpret_cast<const char*>(h), sizeof(h));
    f.write(reinterpret_cast<const char*>(g_mode), kSlots);
}
void XlSlotModesRead(std::istream& f) {
    uint8_t h[6], d[255] = {};
    std::memset(g_mode, 0, sizeof(g_mode));
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, kTag, 4) || h[4] < 1 ||
        !f.read(reinterpret_cast<char*>(d), h[5]))
        return;   // a file from before them: every slot ORIGINAL
    std::memcpy(g_mode, d, h[5] < kSlots ? h[5] : kSlots);
}

// [[hook]] at 0xD4ED4, file 1269's pictures converted (0xD4E60; edi = the next texture place): XL content on, XL's
// three after them
void Dw3XlSaveListPictures(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_pics.ok = false;
    if (!dw3::XlMode()) return;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_pics.tried = false;   // (a pack switched)
    if (!g_pics.tried) {
        g_pics.tried = true;
        g_pics.next = mem::AllocSystem(16, 16);
        for (int i = 0; i < kPics; i++) {
            std::ifstream f(dw3::XlRunanFile(kFiles[i]), std::ios::binary);
            std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4) != 0) {
                LOGW("xl save list: %s missing (tools/xl/make_save_list.py), the stock list", kFiles[i]);
                g_pics.file[0] = 0;
                return;
            }
            g_pics.file[i] = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
            if (!g_pics.file[i]) return;
            std::memcpy(::kernel::HostPtr(g_pics.file[i]), d.data(), d.size());
        }
    }
    if (!g_pics.next || !g_pics.file[0] || !g_pics.file[kPics - 1]) return;
    uint32_t place = ctx.edi;
    for (int i = 0; i < kPics; i++) {
        ::kernel::W32(g_pics.next, place);
        uint64_t t = CallGuest64(ctx, 0xD8B50, {g_pics.file[i], place, g_pics.next, kFirstId + uint32_t(i), 1});
        g_pics.tex[i][0] = uint32_t(t);
        g_pics.tex[i][1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as 0xD8410(lo, hi, 2)
        place = ::kernel::R32(g_pics.next);
    }
    g_pics.ok = true;
}

// [[hook]] at 0xD467E, a row's packets filled (ebp: 0xD3B50's frame; [ebp - 0x34] the record, [ebp - 0x30] the
// packets, [ebp - 0x20] / [ebp - 4] the row's x / y): XL content on, the slot's mode for its number, and an XTREME
// slot's stage by XL's name and picture
void Dw3XlSaveListRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlMode() || !g_pics.ok) return;
    const uint32_t rec = ::kernel::R32(ctx.ebp - 0x34), pk = ::kernel::R32(ctx.ebp - 0x30);
    if (!pk) return;
    // the game gives a row its names' picture once, as the screen opens, and a row's packets then go from slot to slot:
    // its own back first, or the next slot there reads its name's place from XL's (the user's captures, 1 Jan 2027)
    const uint32_t name = pk + 0xFE0;
    ::kernel::W32(name + 0x60, ::kernel::R32(kStockNames));
    ::kernel::W32(name + 0x64, ::kernel::R32(kStockNames + 4));
    if (!rec || !::kernel::R32(rec)) return;   // NO DATA: the number stays
    const uint32_t id = ::kernel::R32(rec + 0x24), map = ::kernel::R32(rec + 0x20);
    const bool xtreme = id < kSlots && g_mode[id] == 2;
    // the label over the number's place ("%02d" at x + 0x56, y + 0x10, 24 x 24 glyphs): from 14 left of it, clear of
    // the frame on the lower rows (the rows follow a curve; the user's capture 213339)
    const int x = int(::kernel::R32(ctx.ebp - 0x20)) + 0x56 - 14, y = int(::kernel::R32(ctx.ebp - 4)) + 0x10;
    Sprite(pk + 0x14E0, g_pics.tex[kModes], x, y, 96, 24, xtreme ? 24 : 0);
    Hide(pk + 0x1580);
    Hide(pk + 0x1620);
    if (!xtreme || map > 22) return;
    if (int r = NameRow(map); r >= 0) {   // the name: x + 0x1A0, y + 0x18 (0xD4537)
        Sprite(name, g_pics.tex[kNames], ::kernel::G<uint16_t>(name + 0x80) >> 4, ::kernel::G<uint16_t>(name + 0x82) >> 4,
               152, 24, r * 24);
    }
    if (map == 0) {   // Ru Nan's night palace for the Yellow Turbans' camp
        ::kernel::W32(pk + 0xFA0, g_pics.tex[kPalace][0]);
        ::kernel::W32(pk + 0xFA4, g_pics.tex[kPalace][1]);
    }
}

// [[hook]] at 0xD5D4B, mov esi, eax: the save list's 0xBD6E0(n + 3) for slot n ([0x597BB4]) back. It runs each frame
// while the save goes on (its question and messages, a cancel included): eax > 0 once the slot is written; then the
// slot's mode (11-09: before, a slot only looked at and cancelled was marked)
void Dw3XlSaveListSave(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = ::kernel::R32(kSlotChosen);
    if (int32_t(ctx.eax) <= 0 || id >= kSlots) return;
    uint8_t m = dw3::XlMode() && dw3::XlXtreme() ? 2 : 1;
    if (g_mode[id] == m) return;
    g_mode[id] = m;
    LOGI("xl save list: slot %u saved as %s", id + 1, m == 2 ? "XTREME" : "ORIGINAL");
    XlItemsChanged();
    XlItemsWriteNow();
}

// [[hook]] at 0x85B41, LOAD GAME's list closed with a slot ([esp + 0x10], 0x63 none): XL content on, the slot's mode
void Dw3XlSaveListLoad(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = ::kernel::R32(ctx.esp + 0x10);
    if (!dw3::XlMode() || id >= kSlots) return;
    bool xtreme = g_mode[id] == 2;
    LOGI("xl save list: slot %u loaded, %s", id + 1, xtreme ? "XTREME" : "ORIGINAL");
    if (xtreme != dw3::XlXtreme()) dw3::XlSetXtreme(xtreme);
}
