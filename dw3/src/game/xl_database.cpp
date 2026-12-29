// XL's 4th Database category, BODYGUARD EQUIPMENT (research: side-session-notes xl_database.md, section 3.4 / 4.3).
// With XL content on, the Xbox's Database (state 11, 0x1D830: init 0x1C000, loop 0x1D540) gets XL's top menu (XL dbase
// 0x5A6080: input 0x5A6860, draw 0x5A6D80, sprite table 0x5BD2A0): four labels, OFFICERS / WEAPONS / ITEMS /
// BODYGUARD EQUIPMENT, at XL's places (y 94 + 68 n; the Xbox's three sit at 128 + 68 n), the cursor over four, and
// the 4th opens XL's view-only BG equipment page (src/game/xl_bg_page.cpp, XlBgDatabasePage). Off (or the pictures
// missing), the Database stays the Xbox's with three.
//
// The Xbox's top menu, ported here for four (its own code has room for three: the packets hold 41 sprites, the enable
// array +0x88 runs into the letter count +0x12C at cursor 3, the picture list 0x21A168 runs into the background at
// index 3, and "no previous cursor" is 3):
// - 0x1CA40 (each frame: the sprites' enables and places from the table 0x2199A8) and 0x1CB00 (the animation: 2 the
//   labels sliding in one after another and the pictures fading in, 1 everything fading out before a page, 0 the
//   pictures' cross-fade and the highlight's pulse) as XL's 0x5A6D80 over four, on the Xbox's packet sprites and two
//   of ours (the 4th label, XL's sprite 37, and the 4th picture, XL's 42), sent first in 0x1BC70 (so the highlight
//   draws over the 4th label as over the others);
// - 0x1D3E0 (the input): Up / Down over four with wrap, A opens (the 4th: the BG equipment page), B leaves.
// Pictures (tools\xl\make_database.py, in xl\runan): db_labels.tm2 (XL's LINKDAT2 2035 #3, the four labels, 320 x 268)
// takes the labels' slot (the bank's #3, 1277 #3, 320 x 200) and db_bg_equip.tm2 (2035 #8, 256 x 296) is the 4th
// picture; both are converted past the texture places the Database uses (made again after each page).
#include <filesystem>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/menu_mouse.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
bool& XlMode();
bool GermanActive();   // src/game/lang_german.cpp
std::filesystem::path GermanDir();
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: a pack's copy, if any
}

bool XlBgDatabasePage(X86Context& ctx);   // src/game/xl_bg_page.cpp

namespace {

using ::kernel::CallGuest;
using ::kernel::CallGuest64;
using ::kernel::R16;
using ::kernel::R32;
using ::kernel::W32;

// the Database
constexpr uint32_t kState = 0x276F8C;     // its block: +0 cursor, +4 previous (3 none), +8 help, +0xC animation,
                                          // +0x10 its count, +0x14 the cross-fade's, +0x18 the pulse, +0x1C left,
                                          // +0x28 the pictures' TEX0 (12), +0x88 the 41 sprites' enables
constexpr uint32_t kPackets = 0x276F7C;   // its two packets: sprite i at + i * 0xB0, its words at + 0x60
constexpr uint32_t kTable = 0x2199A8;     // its 41 sprites, 40 bytes each
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;
constexpr uint32_t kConvert = 0xD8B50, kPacket = 0xC8B60, kSprite = 0xC9460, kSend = 0xE7390, kLerp = 0x9AFA0,
                   kSound = 0x19410, kTransition = 0x1D080, kHelpReset = 0x76490;
constexpr uint32_t kPages[3] = {0x1D2A0, 0x1DA10, 0x1DDA0};   // OFFICERS, WEAPONS, ITEMS
constexpr uint32_t kPads = 0x3A57C8, kPress = 0x43A50, kRepeat = 0x439A0;
constexpr int kLabel[4] = {34, 35, 36, 41}, kPicture[4] = {38, 39, 40, 42}, kHighlight = 37;
constexpr int kOurs = 41;   // our sprites: 41 the 4th label, 42 the 4th picture
// texture places past the game's own areas (0xD8340's table: the Database bank from 4032, the weapon pictures' 8192,
// the last area at 14912 + 512) and short of the BG equipment page's (16000+); the converter keeps one record per
// place, and a page may release what it doesn't own, so both are made again after each page. Palette ids: the labels
// the bank's #3 one (0x18 + 3, released with the bank), the picture one past the game's (xl_combo.cpp's 2nd, made
// again at each battle's start)
constexpr uint32_t kPlace = 15456, kLabelsId = 0x1B, kPictureId = 0x291;

struct State {
    bool tried = false, ready = false;
    uint32_t labels = 0, picture = 0, next = 0;   // guest copies of the TIM2 files, the converter's word
    uint32_t blocks = 0;                          // our 2 sprites x 2 buffers (low memory: 28-bit draw chain)
    uint32_t tex[2][2] = {};                      // TEX0: labels, picture
    bool on = false;                              // this Database has XL's top menu
    bool en[2] = {};                              // our sprites' enables
    int prev = -1;                                // the previous cursor while the pictures cross-fade, -1 none
} g;

uint32_t Copy(const char* name) {
    // German active (src/game/lang_german.cpp): the pack's (the German XL disc's LINKDAT2 2035 #3, OFFIZIERE ...);
    // 日本語: the Japanese XL disc's (武将事典 ...)
    std::filesystem::path p = dw3::XlRunanFile(name);
    std::ifstream f(p, std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4)) return 0;
    uint32_t a = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
    if (a) std::memcpy(::kernel::HostPtr(a), d.data(), d.size());
    return a;
}

bool Ready() {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g.tried = false;   // (a pack switched)
    if (g.tried) return g.ready;
    g.tried = true;
    g.labels = Copy("db_labels.tm2");
    g.picture = Copy("db_bg_equip.tm2");
    if (!g.labels || !g.picture) {
        LOGW("database: db_labels.tm2 / db_bg_equip.tm2 missing in xl\\runan (tools\\xl\\make_database.py), the "
             "Database keeps its three categories");
        return false;
    }
    uint32_t base = 0, size = 4 * 0xB0;
    uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + 4 * 0xB0 > 0x10000000u) {
        LOGW("database: no low memory for the 4th category's sprites (%08X at %08X)", st, base);
        return false;
    }
    g.blocks = base;
    g.next = mem::AllocSystem(16, 16);
    g.ready = g.next != 0;
    return g.ready;
}

uint32_t S() { return R32(kState); }

// a sprite's table entry (the Xbox's, the labels and highlight at XL's places; ours XL's entries 37 and 42)
struct Entry {
    int u, v, w, h, dw, dh, x, y, alpha, z;
};
Entry Of(int i) {
    if (i == 41) return {0, 204, 320, 64, 320, 64, 0, 298, 0x80, 0xFFBF};
    if (i == 42) return {0, 0, 256, 296, 256, 296, 356, 60, 0x80, 0xFFBF};
    uint32_t e = kTable + 40 * uint32_t(i);
    Entry r{R16(e), R16(e + 2), R16(e + 4), R16(e + 6), int(R32(e + 8)), int(R32(e + 0xC)), int(R32(e + 0x10)),
            int(R32(e + 0x14)), int(::kernel::G<uint8_t>(e + 0x18)), int(R32(e + 0x1C))};
    if (i >= 34 && i <= 37) r.y = 94 + 68 * (i == kHighlight ? 0 : i - 34);   // XL 0x5BD2A0 entries 34-38
    return r;
}

// a sprite's words in this frame's packet (0x1CA40's ecx)
uint32_t Words(int i) {
    uint32_t buf = R32(kBuffer) & 1;
    if (i >= kOurs) return g.blocks + (buf * 2 + uint32_t(i - kOurs)) * 0xB0 + 0x60;
    return R32(kPackets + 4 * buf) + uint32_t(i) * 0xB0 + 0x60;
}
void Enable(int i, bool on) {
    if (i >= kOurs) g.en[i - kOurs] = on;
    else W32(S() + 0x88 + 4 * uint32_t(i), on ? 1 : 0);
}
void Place(int i, int x, int y) {   // at (x, y), the entry's size
    Entry e = Of(i);
    uint32_t s = Words(i);
    ::kernel::G<uint16_t>(s + 0x30) = uint16_t(x << 4), ::kernel::G<uint16_t>(s + 0x32) = uint16_t(y << 4);
    ::kernel::G<uint16_t>(s + 0x40) = uint16_t((x + e.dw) << 4), ::kernel::G<uint16_t>(s + 0x42) = uint16_t((y + e.dh) << 4);
    W32(s + 0x34, uint32_t(e.z)), W32(s + 0x44, uint32_t(e.z));
}
void Alpha(int i, int a) {
    if (a != -1) ::kernel::G<uint8_t>(Words(i) + 0x23) = uint8_t(a);
}
int Lerp(X86Context& ctx, int a, int wa, int b, int wb) {
    return int(CallGuest(ctx, kLerp, {uint32_t(a), uint32_t(wa), uint32_t(b), uint32_t(wb)}));
}
void Sound(X86Context& ctx, uint32_t n) { CallGuest(ctx, kSound, {n, 0x7F}); }
bool Pad(X86Context& ctx, uint32_t fn, uint32_t id) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    bool r = CallGuest(ctx, fn, {id, 0}) != 0;
    ctx.ecx = saved;
    return r;
}
int Cursor() { return int(R32(S()) & 3); }

// the labels' and the 4th picture's textures, the labels into the bank's slot 3 (the label sprites are built from it)
// and our sprites built for both buffers
void Textures(X86Context& ctx) {
    auto tex = [&](uint32_t file, uint32_t place, uint32_t id, uint32_t* out) {
        W32(g.next, 0);
        uint64_t t = CallGuest64(ctx, kConvert, {file, place, g.next, id, 1});
        out[0] = uint32_t(t), out[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as 0xD8410(lo, hi, 2)
        uint32_t n = R16(g.next);
        return n > place ? n : place + 0x200;
    };
    uint32_t at = tex(g.labels, kPlace, kLabelsId, g.tex[0]);
    uint32_t end = tex(g.picture, at, kPictureId, g.tex[1]);
    W32(S() + 0x28 + 3 * 8, g.tex[0][0]), W32(S() + 0x2C + 3 * 8, g.tex[0][1]);
    for (uint32_t buf = 0; buf < 2; buf++)
        for (int k = 0; k < 2; k++) {
            uint32_t b = g.blocks + (buf * 2 + uint32_t(k)) * 0xB0;
            Entry e = Of(kOurs + k);
            CallGuest(ctx, kPacket, {b, 0xA});
            CallGuest(ctx, kSprite, {b + 0x10, g.tex[k][0], g.tex[k][1], uint32_t(e.x), uint32_t(e.y), uint32_t(e.z),
                                     uint32_t(e.u), uint32_t(e.v), uint32_t(e.w), uint32_t(e.h), 2, 0, 1});
        }
    static uint32_t logged = 0;
    if (logged != end) {
        logged = end;
        LOGI("database: BODYGUARD EQUIPMENT's pictures at texture places %u-%u", kPlace, end);
    }
}

// 0x1CA40 for four: the background, the labels, the highlight and the cursor's picture on, each at its place
void Enables() {
    int c = Cursor();
    Enable(0, true);
    for (int i : kLabel) Enable(i, true);
    Enable(kHighlight, true);
    g.en[1] = false;
    Enable(kPicture[c], true);
    for (int i : {0, 34, 35, 36, 37, 38, 39, 40, 41, 42}) {
        Entry e = Of(i);
        Place(i, e.x, e.y);
        Alpha(i, e.alpha);
    }
}

void HighlightOn(int c) {   // the highlight on label c
    Entry e = Of(kLabel[c]);
    Place(kHighlight, e.x, e.y);
}

// 0x1CB00 / XL 0x5A6D80 for four
void Animate(X86Context& ctx) {
    uint32_t s = S();
    int c = Cursor();
    switch (R32(s + 0xC)) {
    case 2: {   // in: the labels slide in from the left 8 frames apart (32 each), the pictures fade in (48)
        int n = int(R32(s + 0x10));
        for (int k = 0; k < 4; k++) {
            int d = 8 * k, t = n > d ? std::min(n - d, 32) : 0;
            Entry e = Of(kLabel[k]);
            Place(kLabel[k], Lerp(ctx, e.x - e.dw, 32 - t, e.x + 12 * (32 - t), t), e.y);
        }
        int a = Lerp(ctx, 0, 0x30 - n, 0x80, n);
        for (int i : kPicture) Alpha(i, a);
        Enable(kHighlight, false);
        W32(s + 0x10, uint32_t(n + 1));
        if (n + 1 > 0x30) W32(s + 0xC, 0);
        break;
    }
    case 1: {   // out: everything fades (16)
        int n = int(R32(s + 0x10));
        int a = Lerp(ctx, 0x80, 0x10 - n, 0, n);
        for (int i : kLabel) Alpha(i, a);
        Alpha(kHighlight, a);
        for (int i : kPicture) Alpha(i, a);
        HighlightOn(c);
        W32(s + 0x10, uint32_t(n + 1));
        if (n + 1 > 0x10) W32(s + 0xC, 0);
        break;
    }
    case 0: {   // the pictures' cross-fade after a move (16), the highlight's pulse (128)
        if (g.prev >= 0) {
            int n = int(R32(s + 0x14));
            int a = Lerp(ctx, 0x80, 0x10 - n, 0, n);
            Enable(kPicture[g.prev], true);
            Alpha(kPicture[g.prev], a);
            Alpha(kPicture[c], 0x80 - a);
            W32(s + 0x14, uint32_t(n + 1));
            if (n + 1 > 0x10) g.prev = -1;
        }
        int p = int(R32(s + 0x18)), q = p > 0x40 ? 0x80 - p : p;
        HighlightOn(c);
        Alpha(kHighlight, Lerp(ctx, 0x80, 0x40 - q, 0xF0, q));
        W32(s + 0x18, uint32_t((p + 1) & 0x7F));
        break;
    }
    default:
        break;
    }
}

// 0x1D3E0 / XL 0x5A6860 for four: 1 when the Database is left
uint32_t Input(X86Context& ctx) {
    uint32_t s = S();
    static dw3::MenuHover hover;   // the mouse pointing at a label (src/game/menu_mouse.cpp)
    if (int at = hover.Row(dw3::kMenuCentred, 0, 320, 94, 68, 64, 4); at >= 0 && at != Cursor()) {
        g.prev = Cursor();
        W32(s + 4, uint32_t(g.prev)), W32(s + 0x14, 0);
        W32(s, uint32_t(at));
        Sound(ctx, 1);
    }
    if (Pad(ctx, kPress, 0x220)) {
        Sound(ctx, 4);
        g.prev = -1;
        W32(s + 4, 3), W32(s + 0x18, 0);
        return 1;
    }
    if (Pad(ctx, kPress, 0x110)) {
        Sound(ctx, 3);
        g.prev = -1;
        W32(s + 4, 3), W32(s + 0x18, 0);
        ctx.eax = 1;   // 0x1D080(eax): the menu fades out
        if (CallGuest(ctx, kTransition, {})) return 0;   // left at once (+0x1C set)
        s = S();
        W32(s + 8, 0x30);
        CallGuest(ctx, kHelpReset, {});
        int c = Cursor();
        uint32_t left = c < 3 ? CallGuest(ctx, kPages[c], {}) : (XlBgDatabasePage(ctx) ? 1 : 0);
        Textures(ctx);   // the page's pictures may have taken their places
        if (left) {
            W32(S() + 0x1C, 1);
            return 0;
        }
        ctx.eax = 2;   // the menu comes back in
        CallGuest(ctx, kTransition, {});
        return 0;
    }
    for (uint32_t id : {1u, 2u}) {   // up, down (the Xbox's direction list 0x21A0C8 acts on these two)
        if (!Pad(ctx, kRepeat, id)) continue;
        int c = Cursor();
        g.prev = c;
        W32(s + 4, uint32_t(c)), W32(s + 0x14, 0);
        W32(s, uint32_t(id == 1 ? (c == 0 ? 3 : c - 1) : (c + 1) % 4));
        Sound(ctx, 1);
    }
    return 0;
}

}  // namespace

// [[hook]] at 0x1BDB3, the Database bank's loader (0x1BD50) past its 8 pictures, before the file is freed: with XL
// content on, XL's labels and BODYGUARD EQUIPMENT's picture, and this Database gets XL's top menu
void Dw3XlDbBank(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.on = false;
    g.prev = -1;
    g.en[0] = g.en[1] = false;
    if (!dw3::XlMode() || !Ready()) return;
    Textures(ctx);
    g.on = true;
    LOGI("database: XL's four categories");
}

// [[hook]] at 0x1CA40 (entry), the top menu's sprite enables and places; on_true "ret"
bool Dw3XlDbEnables(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!g.on) return false;
    Enables();
    return true;
}

// [[hook]] at 0x1CB00 (entry), the top menu's animation; on_true "ret"
bool Dw3XlDbAnimate(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g.on) return false;
    Animate(ctx);
    return true;
}

// [[hook]] at 0x1BC70 (entry), the Database's sprites sent: ours first. The OFFICERS page sends its own through it
// too, so ours go only in a frame the top menu's enables (Dw3XlDbEnables) ran in.
void Dw3XlDbSend(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g.on) return;
    uint32_t buf = R32(kBuffer) & 1;
    for (int k = 0; k < 2; k++)
        if (g.en[k])
            CallGuest(ctx, kSend, {kLists + buf * 32, g.blocks + (buf * 2 + uint32_t(k)) * 0xB0, 0xB, 0, 0, 0});
    g.en[0] = g.en[1] = false;
}

// [[hook]] at 0x1D3E0 (entry), the top menu's input (eax: 1 the Database left); on_true "ret"
bool Dw3XlDbInput(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g.on) return false;
    ctx.eax = Input(ctx);
    return true;
}
