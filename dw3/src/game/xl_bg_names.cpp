// Bodyguard member names in battle (PC option xl_bg_member_names, default off). XL's units have 8 named members (unit
// +0x11 + i * 0x11, 17 bytes), but XL itself only shows them in its menus: in battle every guard is the officer name
// 0xDC, "Bodyguard", on XL and on the Xbox (unit +0x251, set at 0x13277). With the option on and XL's bodyguards taking
// the player's battle, each guard's label shows its own member's name instead.
//
// Where a guard's name shows on the Xbox (readers of unit +0x251, the name picture atlases 0x404840 / 0x404850):
// - the Name/Life labels over the units (0x89140 per player -> 0x87D00 per unit): the only place a guard's name is
//   drawn. A guard's label shows with the Name/Life button on (0x89334: name 0xDC is skipped otherwise). 0x87D00 builds
//   its slot (the name picture: a black outline quad at +0x70..+0xAC, alpha +0x8B, and the name in its force colour at
//   +0xC0..+0x134, alphas +0xDB/+0xF3/+0x10B/+0x123) and draws both quads at once through D3D.
// - not for guards: the target panel 0x58000/0x58120 (0x110B0 only takes a unit of the other force), the player's own
//   name (0x8917C, 0xB14B9), and message 16 "Bodyguard has died in battle!" / XL's "Bodyguard has retreated!": a
//   stage event (0xC4890 -> 0xD60E0 sprintf from table 0x265A60) whose text has no name in it and no unit with it.
// Names are pictures (128 x 24 each, by name index), so a member's name is drawn as text instead: the label's two name
// quads are made clear and the name goes out in the menu font (0x80030 / 0x7F3F0) at the picture's place, outline
// first, then in the label's colours, through the frame's draw list as the menus do.
//
// A guard: unit +0x242 = 1 (guard), +0x248 = 0x48 + p (its player: 0x40F5F8 + it * 0x78 = player struct P, as
// 0xDA4B0), +0x243 = its place in the squad, 1..8 (0x13969 passes the loop count to the unit init 0x12B20, which
// stores it there; the leader is 0) = XL's member index (XL +0x233), so member k shows XL's name k - 1.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "app/app.h"
#include "core/log.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t ServedPack();                       // src/game/lang_german.cpp: 3 with 日本語
const char* GermanFormat(const char* en);    // ... the pack's line (with 日本語 XL's default names: 近衛隊, 馬雲緑 ...)
bool g_xl_bg_member_names = false;   // xl_bg_member_names in settings.toml
bool& XlBgMemberNames() { return g_xl_bg_member_names; }
}  // namespace dw3

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kFontSetup = 0x80030, kText = 0x7F3F0, kKanji = 0x7F650, kPacket = 0xC8B60, kSend = 0xE7390;
constexpr uint32_t kBuffer = 0x5982A0, kLists = 0x456BC0;   // the frame's buffer (0 / 1), its draw lists (32 bytes each)
constexpr uint32_t kFontState = 0x404818, kFontStateSize = 0x34, kFontState2 = 0x406668;   // what 0x80030 sets
constexpr uint32_t kLetterSize = 0xD0, kLetterWidths = 0x222CE0;   // a letter's packet; widths (0x20.., 16ths)
constexpr uint8_t kGuardName = 0xDC;   // "Bodyguard"
constexpr int kNameW = 128, kNameH = 24;   // a name picture
// the names' depth: in front of the stage (the soldier's own depth let walls hide them) and short of the battle HUD's
// (depth 1 - z / 0x10000: the HUD at 0.001 or less, which 16:9 squeezes toward the screen's middle)
constexpr uint32_t kNameZ = 0xFF80;

// the draw chain keeps PS2-style 28-bit addresses, so the packets live low (as src/game/xl_bg_page.cpp): two buffers
constexpr uint32_t kBufSize = 0x8000;
struct Guest {
    bool tried = false, ok = false;
    uint32_t low = 0, str = 0;
    uint32_t at = 0;
    int buf = -1;
} g;

bool Ready() {
    if (g.tried) return g.ok;
    g.tried = true;
    uint32_t base = 0, size = 2 * kBufSize;
    uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + 2 * kBufSize > 0x10000000u) {
        LOGW("bodyguard names: no low memory for the labels (%08X at %08X), guards keep \"Bodyguard\"", st, base);
        return false;
    }
    g.low = base;
    g.str = mem::AllocSystem(32, 16);
    g.ok = true;
    return true;
}

// the unit is a guard of XL's unit in player p's battle: its member k (1..8)
bool Member(uint32_t unit, int& p, int& k) {
    if (!unit || G<uint8_t>(unit + 0x242) != 1 || G<uint8_t>(unit + 0x251) != kGuardName) return false;
    p = int(G<uint8_t>(unit + 0x248)) - 0x48;
    k = G<uint8_t>(unit + 0x243);
    return (p == 0 || p == 1) && k >= 1 && k <= 8 && dw3::xlbg::Fighting(p);
}

// the member's name: up to 16 bytes, the trailing spaces off (empty: none); a name typed in kana (日本語's name
// editor: Shift-JIS pairs, Moushouden's characters) as it is (it fell back to "Bodyguard": the user 30 Nov)
int NameOf(int p, int k, char (&s)[17]) {
    const uint8_t* n = dw3::xlbg::Unit(dw3::xlbg::Player(p)[0x70] & 3) + 0x11 + uint32_t(k - 1) * 0x11;
    int len = 0;
    while (len < 16) {
        const uint8_t c = n[len];
        if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) {   // a Shift-JIS pair, whole
            if (len + 1 >= 16 || n[len + 1] < 0x40 || n[len + 1] == 0x7F || n[len + 1] > 0xFC) break;
            s[len] = char(c), s[len + 1] = char(n[len + 1]);
            len += 2;
            continue;
        }
        if (c < 0x20 || c >= 0x7F) break;
        s[len] = char(c);
        len++;
    }
    while (len > 0 && s[len - 1] == ' ') len--;
    s[len] = 0;
    // (日本語: a name still XL's default as the Japanese XL disc's, as the menus show it: src/game/xl_bg_page.cpp)
    if (len && dw3::ServedPack() >= 3) {
        const char* t = dw3::GermanFormat(s);
        if (t != s) {
            std::strncpy(s, t, 16);
            s[16] = 0;
            len = int(std::strlen(s));
        }
    }
    return len;
}
}  // namespace

// [[hook]] at 0x8807B in a unit's Name/Life label (0x87D00: esi = its slot with the name quads set, [ebp + 0x10] the
// unit), before it draws them (call 0xEC490 ... 0x15A500): an XL guard's own member name instead of "Bodyguard"
void Dw3XlBgMemberLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_xl_bg_member_names) return;
    int p, k;
    if (!Member(R32(ctx.ebp + 0x10), p, k)) return;
    char s[17];
    int len = NameOf(p, k, s);
    if (!len || !Ready()) return;
    uint32_t slot = ctx.esi;

    // this frame's packet space (the list keeps it until the frame is drawn)
    int buf = int(R32(kBuffer) & 1);
    if (buf != g.buf) g.buf = buf, g.at = 0;
    uint32_t need = 0x10 + 2 * uint32_t(len) * kLetterSize;   // both passes, a letter each
    if (g.at + need > kBufSize) return;   // full: this label keeps "Bodyguard"
    uint32_t start = g.low + uint32_t(buf) * kBufSize + g.at;

    // the name picture's place: the coloured quad (x, y - 24) .. (x + 128, y), 12.4 fixed; its depth, alpha, colours
    int x0 = G<int16_t>(slot + 0xE8) / 16, y0 = G<int16_t>(slot + 0xEA) / 16;
    uint8_t alpha = G<uint8_t>(slot + 0xDB);
    uint8_t rgb[3] = {G<uint8_t>(slot + 0x108), G<uint8_t>(slot + 0x109), G<uint8_t>(slot + 0x10A)};

    uint8_t font[kFontStateSize];   // the font state other text may count on
    std::memcpy(font, ::kernel::HostPtr(kFontState), kFontStateSize);
    uint32_t font2 = R32(kFontState2);

    // 16:9 squeezes the game's own label toward its left edge to keep its shape (src/common/widescreen.cpp, a name over
    // a character), but not this text: its letters go out 3/4 as wide instead (the setup's first value is the letters'
    // width and step, the second their height)
    bool wide = app::Get().aspect == 3;
    int box = wide ? kNameW * 3 / 4 : kNameW;
    // each letter placed here, one step after the last: the font's own step (its width + 1) leaves the menu font's
    // thin letters far apart at this size, so the step is 3/4 of the width plus one (the font's letters sit in the left
    // of their cells). The name starts where the life bar does, as the game's name pictures.
    int scale = wide ? 0xC : 0x10, line = kNameH;
    const bool kanji = uint8_t(s[0]) >= 0x81;   // (a Japanese name: drawn whole by the kanji routine below)
    int steps[17], w = 0;
    for (int tries = 0; tries < 2 && !kanji; tries++) {
        w = 0;
        for (int i = 0; i < len; i++) {
            int cw = int(R32(kLetterWidths + 4 * uint32_t(uint8_t(s[i]) - 0x20))) * scale / 16;
            steps[i] = cw * 3 / 4 + 1;
            w += steps[i];
        }
        if (w <= box + box / 4) break;
        scale = scale * 3 / 4;   // a long name: smaller letters
    }
    int y = y0 + (kNameH - line) / 2;
    uint32_t at = start + 0x10;
    for (int pass = 0; pass < 2 && kanji; pass++) {   // a Japanese name: kanji by kanji (as the letters below)
        int dx = pass ? 0 : 1;
        // a kanji's cell as wide as the officers' names' kanji show beside them (24 in 4:3, 20 in 16:9: the letters'
        // 12 left them narrow), placed 3/4 of a cell apart: the font's kanji don't fill their cells, and the routine's
        // own step (a cell) spread them out (the user 30 Nov)
        const int cell = wide ? 20 : 24, step = cell * 3 / 4;
        int x = x0;
        for (int i = 0; i + 1 < len; i += 2, x += step) {
            char one[3] = {s[i], s[i + 1], 0};
            std::memcpy(::kernel::HostPtr(g.str), one, 3);
            CallGuest(ctx, kFontSetup, {uint32_t(cell), uint32_t(line), 0x200, uint32_t(line), uint32_t(x + dx),
                                        uint32_t(y + dx), kNameZ});
            // (the kanji routine itself, as src/game/jp_names.cpp's rows: the Latin call steps a byte a cell)
            if (std::min<uint32_t>(CallGuest(ctx, kKanji, {at, 1, 1, 1, g.str}), 1) == 0) continue;
            for (uint32_t v = 0; v < 4; v++) {   // vertex v's colour, as below
                uint32_t col = at + 0x70 + v * 0x18;
                if (!pass) G<uint8_t>(col) = G<uint8_t>(col + 1) = G<uint8_t>(col + 2) = 0;
                else if (v >= 2)
                    for (uint32_t j = 0; j < 3; j++) G<uint8_t>(col + j) = rgb[j];
                G<uint8_t>(col + 3) = alpha;
            }
            at += kLetterSize;
        }
    }
    for (int pass = 0; pass < 2 && !kanji; pass++) {   // the outline (black, 1 pixel down-right), then the name
        int dx = pass ? 0 : 1, x = x0;
        for (int i = 0; i < len; x += steps[i], i++) {
            if (s[i] == ' ') continue;
            char one[2] = {s[i], 0};
            std::memcpy(::kernel::HostPtr(g.str), one, 2);
            CallGuest(ctx, kFontSetup, {uint32_t(scale), uint32_t(line), 0x200, uint32_t(line), uint32_t(x + dx),
                                        uint32_t(y + dx), kNameZ});
            if (std::min<uint32_t>(CallGuest(ctx, kText, {at, 1, 1, 0, g.str}), 1) == 0) continue;
            uint32_t c = at;
            for (uint32_t v = 0; v < 4; v++) {   // vertex v's colour at +0x70 + v * 0x18
                uint32_t col = c + 0x70 + v * 0x18;
                if (!pass) G<uint8_t>(col) = G<uint8_t>(col + 1) = G<uint8_t>(col + 2) = 0;
                else if (v >= 2)   // the bottom corners in the label's force colour, as its name picture
                    for (uint32_t j = 0; j < 3; j++) G<uint8_t>(col + j) = rgb[j];
                G<uint8_t>(col + 3) = alpha;
            }
            at += kLetterSize;
        }
    }

    std::memcpy(::kernel::HostPtr(kFontState), font, kFontStateSize);
    ::kernel::W32(kFontState2, font2);

    uint32_t qw = (at - start - 0x10) / 16;
    if (!qw) return;
    g.at += at - start;
    CallGuest(ctx, kPacket, {start, qw});
    CallGuest(ctx, kSend, {kLists + uint32_t(buf) * 32, start, qw + 1, 0, 0, 0});
    // the name picture clear: its outline and its coloured quad
    G<uint8_t>(slot + 0x8B) = 0;
    for (uint32_t off : {0xDBu, 0xF3u, 0x10Bu, 0x123u}) G<uint8_t>(slot + off) = 0;
}

// ---- the bodyguards' own lines ("Good Luck!", "Forgive me.", "Please, be careful!", "Aren't we too far ahead?",
// "Let us join our allies!": the notice table's rows 0x17-0x20, "[name] ...") ----
// 0xD74D3 queues a guard's line (0xC6D40 type 0: the row, the speaker's name number (unit +0x251), its model) and the
// line is formatted later (0xD60E0: the name from table 0x237568, Japanese 0x237968, by that number). Every guard's
// name number is 0xDC, "Bodyguard"; XL's units have a name per member, so an XL guard's line names its member. The
// message keeps the name number in 16 bits (record +0xC) and the game only uses 0-0xFF: an XL guard's line gets
// 0x100 + player * 8 + member - 1, and the formatter takes that member's name.
namespace {
constexpr uint32_t kMemberCode = 0x100;
uint32_t g_member_str[16] = {};   // guest copies of the names, by code - 0x100
uint32_t MemberString(uint32_t code) {
    if (code < kMemberCode || code >= kMemberCode + 16) return 0;
    return g_member_str[code - kMemberCode];
}
}  // namespace

// an XL guard's member code as its line's speaker (0: not one, the unit's own name number stays)
namespace {
uint32_t SpeakerCode(uint32_t unit) {
    int p, k;
    if (!Member(unit, p, k)) return 0;
    char s[17];
    int len = NameOf(p, k, s);
    if (!len) return 0;
    uint32_t i = uint32_t(p * 8 + k - 1);
    if (!g_member_str[i] && !(g_member_str[i] = mem::AllocSystem(32, 16))) return 0;
    std::memcpy(::kernel::HostPtr(g_member_str[i]), s, size_t(len) + 1);
    static int logged = 0;
    if (logged++ < 4) LOGI("bodyguard names: P%d member %d's line as \"%s\"", p + 1, k, s);
    return kMemberCode + i;
}
}  // namespace

// [[hook]]s where a guard's line takes the unit's name number (movzx reg, byte [unit + 0x251]): 0xD74EC (esi the unit,
// into eax; on_true 0xD74F3, rows 0x19-0x20 by distance), 0xD7257 and 0xD7293 (ecx the unit, into ecx; on_true
// 0xD725E / 0xD729A, rows 0x17-0x18 and 0x1B-0x1C: "Good Luck!", "Forgive me." ...)
bool Dw3XlBgLineSpeaker(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = SpeakerCode(ctx.esi);
    if (!c) return false;
    ctx.eax = c;
    return true;
}
bool Dw3XlBgLineSpeakerEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = SpeakerCode(ctx.ecx);
    if (!c) return false;
    ctx.ecx = c;
    return true;
}

// [[hook]]s in the notice formatter 0xD60E0, the name just read for the row's "[name]": Japanese at 0xD610A (eax = the
// name number, ecx = the name), English at 0xD6130 (ecx = the number, edx = the name): a member's line its name
void Dw3XlBgLineNameJp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t s = MemberString(ctx.eax)) ctx.ecx = s;
}
void Dw3XlBgLineNameEn(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t s = MemberString(ctx.ecx)) ctx.edx = s;
}
