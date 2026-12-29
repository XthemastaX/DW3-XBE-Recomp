// XL's seven Xtreme Musou courses (XTREME, Musou Mode): Diao Chan (9), Lu Bu (0xC), Dong Zhuo (0x11), Yuan Shao
// (0x12), Zhang Jiao (0x1B), Meng Huo (0x23) and Zhu Rong (0x24).
// - The course: XL keeps one course table, 41 characters x 10 (map, side) bytes (SLUS 0x2535A0; the Xbox's is
//   0x2382C0, read only by 0x866F0(character, stage, &map, &side)); it is the Xbox's but for these seven rows, whose
//   (map, side) reach XL's sides of a map (XL's map table 0x2534E0, 4 a map). In XTREME those sides are the Xbox
//   slots XL's content lies over, a third side is the map's variant (src/game/xl_variant.cpp) and a fourth side (XL
//   side 3, Chang Ban 71 / Chi Bi 75) is the port's side 4 (src/game/xl_fourth_side.cpp).
//   The unlock loops 0xBA350-0xBA750 write 0x264B60 + slot for a course's stages; in XTREME those writes go to XL's
//   own stage unlocks (below), so a variant's name (57-63) never reaches the character unlocks at 0x264B98.
// - The character select (list builder 0x36CF0, mode 4 = Musou): the Xbox leaves out 9, 0xC, 0x11, 0x12, 0x1B,
//   0x23, 0x24, 0x27, 0x28; XL (0x1E5960) does the same in Original (mode 0xD) and in Xtreme (0xE) lists only the seven
//   (each still needing its unlock, 0xBA300). An empty list divides by zero (0x37534), so with none of the seven
//   unlocked the Xbox's list stays.
// - The ending (0xC1E30: the kingdom's movie, EDMO_GI / GO / SH = movies 21-23, nothing for the others): XL plays
//   EDMO_ETC ("Legends of Heroes", XL movie 0x33, no subtitles) for them (XL 0x2404E0 unlocks it in the gallery) and
//   so does this, through the movie player with the Movie Gallery's path override (src/game/xl_ru_nan.cpp).
// Not ported (see notes\xl_challenge.md): XL's officer-encounter lines (0x2217F0) and per-slot officer flags
// (0x2221A0), which some of these courses' stages use.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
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
bool GermanList(uint32_t va, const char** list, int n);   // src/game/lang_german.cpp: German names at start
}
int XlVariantBase(uint32_t slot);          // src/game/xl_variant.cpp
int XlFourthSlotOfMap(uint32_t map);       // src/game/xl_fourth_side.cpp
void XlGalleryMovie(uint32_t path, int first, int count);   // src/game/xl_ru_nan.cpp
void XlGalleryUnlock(const char* name);    // src/game/xl_options.cpp
std::vector<uint8_t> ReadOverlay(const char* name);   // src/game/xl_ru_nan.cpp

namespace {

constexpr uint32_t kMapSlots = 0x238248;   // (map, side) -> slot, 3 a map
constexpr uint32_t kKingdom = 0x238200, kEndChar = 0x5846F8;
constexpr uint32_t kCharRecords = 0x263D48, kCharRecord = 0x24;
constexpr uint8_t kEnd = 23;               // a course's end (map 23)
constexpr uint32_t kFourthSide = 4;

struct Course {
    uint32_t ch;
    uint8_t stage[7][2];   // (map, XL side)
};
// XL SLUS 0x2535A0's rows for the seven (the stages after the 7th are map 23)
constexpr Course kCourses[] = {
    {0x09, {{1, 0}, {5, 0}, {11, 0}, {13, 0}, {14, 0}, {8, 0}, {6, 1}}},   // Diao Chan: 58 64 78 82 83 72 67
    {0x0C, {{1, 0}, {5, 0}, {3, 0}, {7, 0}, {18, 0}, {6, 0}, {8, 0}}},     // Lu Bu: 58 64 62 68 90 66 72
    {0x11, {{1, 0}, {5, 0}, {21, 0}, {11, 0}, {10, 0}, {19, 0}, {8, 1}}},  // Dong Zhuo: 58 64 96 78 77 93 73
    {0x12, {{1, 1}, {5, 1}, {7, 1}, {12, 0}, {11, 1}, {16, 0}, {19, 1}}},  // Yuan Shao: 59 65 69 81 79 88 94
    {0x1B, {{0, 0}, {20, 0}, {7, 2}, {2, 0}, {8, 2}, {14, 1}, {15, 0}}},   // Zhang Jiao: 56 95 70 61 74 84 86
    {0x23, {{15, 1}, {9, 0}, {7, 3}, {14, 2}, {4, 0}, {18, 1}, {0, 1}}},   // Meng Huo: 87 76 71 85 63 91 57
    {0x24, {{15, 1}, {22, 0}, {8, 3}, {1, 2}, {17, 0}, {11, 2}, {18, 2}}}, // Zhu Rong: 87 97 75 60 89 80 92
};

const Course* Find(uint32_t ch) {
    for (const Course& c : kCourses)
        if (c.ch == ch) return &c;
    return nullptr;
}

uint32_t g_edmo_etc = 0;   // guest path

}  // namespace

namespace dw3 {
bool XlIsXtremeMusouChar(uint32_t ch) { return Find(ch) != nullptr; }
// the character's Musou course cleared (its record + 0x14 == 10, as the Xbox and XL keep it)
bool XlMusouCleared(uint32_t ch) {
    return ch < 41 && ::kernel::R32(kCharRecords + kCharRecord * ch + 0x14) == 10;
}
}  // namespace dw3

// [[hook]] at 0x866F0, a course's stage: (character [esp + 4], stage [esp + 8]) -> map [esp + 0xC], side [esp + 0x10]
// (on_true "ret"): XTREME, the seven's XL courses
namespace {
uint32_t g_course_char = 0xFFFFFFFF;   // the character of the last course looked up (the unlock loops' writes follow it)
}
bool Dw3XlMusouCourse(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_course_char = ::kernel::R32(ctx.esp + 4);
    if (!dw3::XlXtreme()) return false;
    uint32_t ch = ::kernel::R32(ctx.esp + 4), stage = ::kernel::R32(ctx.esp + 8);
    const Course* c = Find(ch);
    if (!c) return false;
    uint32_t map = kEnd, side = 0;
    if (stage < 7) {
        map = c->stage[stage][0];
        side = c->stage[stage][1] == 3 ? kFourthSide : c->stage[stage][1];
        // Hu Lao Gate: the port laid XL's sides over the Xbox's the other way round (XL 59, Yuan Shao's side 1, over
        // slot 2 = side 0; XL 58, Dong Zhuo's side 0, over slot 3 = side 1; tools\xl\port_musou_battles.py HU_LAO)
        if (map == 1 && side < 2) side ^= 1;
    }
    ::kernel::W32(::kernel::R32(ctx.esp + 0xC), map);
    if (stage < 7) ::kernel::W32(::kernel::R32(ctx.esp + 0x10), side);
    return true;
}

// [[hook]] at 0x36D13, the Musou list's character esi (edi = the mode; on_true 0x36D49: left out): XTREME's Musou
// Mode lists only the seven
namespace dw3 {
bool XlUnifiedMusouOn();   // src/game/xl_unified_musou.cpp: Musou Mode as one list of both modes' characters
}
bool Dw3XlMusouListSkip(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi != 4 || !dw3::XlXtreme() || dw3::XlUnifiedMusouOn()) return false;
    static bool warned = false;
    bool any = false;
    for (const Course& c : kCourses)
        if (::kernel::G<uint8_t>(0x264B98 + c.ch)) any = true;
    if (!any) {
        if (!warned) LOGW("xl musou: none of XL's seven Musou characters is unlocked; the Xbox's list is kept");
        warned = true;
        return false;
    }
    return !Find(ctx.esi);
}

// [[hook]] at 0x36D1C, the Xbox's Musou exclusions (esi = the character; on_true 0x36DAA: listed): XTREME lists the
// seven it leaves out
bool Dw3XlMusouListTake(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlUnifiedMusouOn()) return Find(ctx.esi) != nullptr;   // unified: the seven with the Xbox's own
    if (!dw3::XlXtreme()) return false;
    bool any = false;
    for (const Course& c : kCourses)
        if (::kernel::G<uint8_t>(0x264B98 + c.ch)) any = true;
    return any && Find(ctx.esi);
}

// [[hook]] at 0xC1E30, the Musou ending's movie by the kingdom of [0x5846F8] (on_true 0xC1E7C, its ret): XTREME,
// the seven's EDMO_ETC
bool Dw3XlMusouEnding(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t ch = ::kernel::R32(kEndChar);
    if (!dw3::XlXtreme() || !Find(ch) || ::kernel::G<uint8_t>(kKingdom + ch) <= 2) return false;
    std::error_code ec;
    std::filesystem::path mv = app::ExeDir() / "xl" / "runan" / "movie";   // whole, or as an audio patch for EDMO_ETCU
    if (!std::filesystem::exists(mv / "EDMO_ETC.XMV", ec) && !std::filesystem::exists(mv / "EDMO_ETC.xap", ec)) {
        LOGW("xl musou: EDMO_ETC.XMV missing (tools\\xl\\port_gallery_movies.py), no ending movie");
        return true;
    }
    if (!g_edmo_etc) {
        static const char kPath[] = "d:\\media\\movie\\EDMO_ETC.XMV";
        g_edmo_etc = mem::AllocSystem(64, 16);
        if (!g_edmo_etc) return false;
        std::memcpy(::kernel::HostPtr(g_edmo_etc), kPath, sizeof(kPath));
    }
    LOGI("xl musou: character %u's ending, EDMO_ETC", ch);
    // OP2's id carries the path (no subtitles); the Xbox's gallery bits it would set are put back (as the Movie
    // Gallery's Xtreme plays do, src/game/xl_options.cpp)
    uint32_t open = ::kernel::R32(0x264BC4), seen = ::kernel::R32(0x264BC8), all = ::kernel::R32(0x264BCC);
    XlGalleryMovie(g_edmo_etc, 0, 0);
    ::kernel::CallGuest(ctx, 0x98B10, {24, 1, 0xC1D70});
    XlGalleryMovie(0, 0, 0);
    ::kernel::W32(0x264BC4, open), ::kernel::W32(0x264BC8, seen), ::kernel::W32(0x264BCC, all);
    XlGalleryUnlock("EDMO_ETC");
    return true;
}

// [[hook]] at 0x1FC94, Musou Mode's introduction scenes (0x2791A8 / 0x2791AC from the per-character table 0x21A278,
// [character * 10 + stage] * 2; on_true 0x1FDDA: Free Mode's per-slot scenes 0x21A5AC, the second from the porter's
// table): XTREME, the seven play XL's introduction for the slot, as XL picks it by slot (XL 0x28C398 / 0x28C408) and
// as Free Mode shows it (tools/xl/port_musou_battles.py; a variant's swapped in by src/game/xl_variant.cpp)
bool Dw3XlMusouIntro(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::XlXtreme() && Find(::kernel::R32(0x411810));
}

// ---- the ending's text and pictures (tools/xl/make_endings.py) ----
// The ending (0xC2070 -> 0xC0B70) reads text files 7 (character epilogues, entry character + 1), 8 (a recap line per
// course stage, entry 0xBFC80(slot)), 9 (the closing history, entry by kingdom 0xBE610) and 10 (the closing title,
// entry by rank 1-6, + 6 for lords), all 1-based through 0xC0480, and two pictures per character (0xBE520: files
// 0x264DE8[character * 2 + i], 12 + c and 53 + c). For the seven the Xbox has placeholders (the test-pattern picture,
// an empty epilogue) and its kingdom-based entries run past its tables (garbled closing lines). XL's files (LINKDAT2
// 2858-2861) hold the Xbox's entries plus the seven's: recap 112 + 7 k + stage, history 12 + k, closing 12 + 6 k + rank
// - 1, k in XL's order below; pictures 2863 + c / 2906 + c. In XTREME the seven's ending takes XL's.
namespace {
constexpr uint32_t kXlOrder[7] = {0x0C, 0x09, 0x11, 0x12, 0x1B, 0x23, 0x24};

int EndingK() {
    if (!dw3::XlXtreme()) return -1;
    uint32_t ch = ::kernel::R32(kEndChar);
    for (int k = 0; k < 7; k++)
        if (kXlOrder[k] == ch) return k;
    return -1;
}

// the game's loaded buffer (eax) replaced by an overlay file in a buffer of the game's heap (0x8CC30; the ending
// frees it with 0x8CC50 as its own)
bool Swap(X86Context& ctx, const char* name) {
    static std::map<std::string, std::vector<uint8_t>> files;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) files.clear();   // (a pack switched)
    auto it = files.find(name);
    if (it == files.end()) it = files.emplace(name, ReadOverlay(name)).first;
    const std::vector<uint8_t>& d = it->second;
    if (d.empty()) {
        LOGW("xl musou: %s missing (tools/xl/make_endings.py), the Xbox's ending data stays", name);
        return false;
    }
    X86Context saved = ctx;
    uint32_t old = ctx.eax;
    uint32_t nb = ::kernel::CallGuest(ctx, 0x8CC30, {0x10, uint32_t(d.size() + 15) & ~15u});
    if (!nb) {
        ctx = saved;
        return false;
    }
    std::memcpy(::kernel::HostPtr(nb), d.data(), d.size());
    if (old) ::kernel::CallGuest(ctx, 0x8CC50, {old});
    ctx = saved;
    ctx.eax = nb;
    return true;
}
}  // namespace

// [[hook]] at 0xC0B80 (file 7 loaded, eax) and 0xC0BA2 (file 8)
void Dw3XlEndingText7(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (EndingK() >= 0) Swap(ctx, "ending_text7.bin");
}
void Dw3XlEndingText8(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (EndingK() >= 0) Swap(ctx, "ending_text8.bin");
}
// [[hook]] at 0xC0BE1, a course stage's recap entry (eax, from 0xBFC80; esi = the stage)
void Dw3XlEndingRecap(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = EndingK();
    if (k >= 0) ctx.eax = 113 + 7 * uint32_t(k) + ctx.esi;
}
// [[hook]] at 0xC0C16, file 9 loaded (eax; edi = the history entry)
void Dw3XlEndingHistory(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = EndingK();
    if (k < 0 || !Swap(ctx, "ending_text9.bin")) return;
    ctx.edi = 13 + uint32_t(k);
}
// [[hook]] at 0xC0C89, file 10 loaded (eax; bl = the closing entry, the rank 1-6 for the seven)
void Dw3XlEndingTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = EndingK();
    if (k < 0 || !Swap(ctx, "ending_text10.bin")) return;
    uint32_t rank = ctx.ebx & 0xFF;
    if (rank < 1 || rank > 6) rank = 1;
    ctx.ebx = (ctx.ebx & ~0xFFu) | (12 + 6 * uint32_t(k) + rank);
    LOGI("xl musou: ending text for character %u (XL's, rank %u)", ::kernel::R32(kEndChar), rank);
}
// [[hook]] at 0xBE555, an ending picture loaded (eax; esi = 0 the portrait, 1 the full-body art)
void Dw3XlEndingPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (EndingK() < 0 || ctx.esi > 1) return;
    char name[48];
    std::snprintf(name, sizeof(name), "ending_pic_%u_%u.tm2", ::kernel::R32(kEndChar), ctx.esi);
    Swap(ctx, name);
}

// ---- XTREME's own Free Mode stage unlocks ----
// XL keeps its stages' Free Mode unlocks apart from the base game's: in XL every base stage is open, and an XL stage
// opens through XL's Musou Mode (the user). The Xbox has one byte per slot (0x264B60 + slot, 0-55), and the port's XL
// stages lie over those slots, so they shared the base game's. Here XTREME has its own: one bit per XL stage (56-97),
// saved in xl_items.bin (XlStagesWrite / Read; a file from before them takes the stages whose slot is open, a new game
// none). In XTREME the check (0xBA320, src/game/free_battles.cpp) and every write of a slot's byte (0xBA340 after a
// battle; the loops 0xBA350-0xBA750, which open a character's first course stage and the like) use these bits, the
// slot taken to its XL stage (XlSlotOf; a variant's name 57-63 to its own; the running battle's slot to the variant
// running). ORIGINAL and XL content off use the base game's own unlocks.
namespace dw3 {
bool XlApplied();   // src/game/xl_mode.cpp
bool& XlMode();    // src/game/xl_mode.cpp: XL content on
}
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
int XlVariantSlot();                // src/game/xl_variant.cpp
void XlItemsChanged();              // src/game/xl_items.cpp

namespace {
uint64_t g_xl_open = 0;   // bit x - 56: XL stage x open in Free Mode XTREME
bool g_xl_open_loaded = false;
constexpr char kStagesTag[4] = {'X', 'L', 'S', 'T'};
constexpr uint8_t kStagesVersion = 1;

// a slot (0-55, a variant's name 57-63) as its XL stage in XTREME, 0 none
uint32_t XlStageOfSlot(uint32_t slot) {
    if (XlVariantSlot() >= 0 && slot == ::kernel::G<uint8_t>(0x4117A4)) slot = uint32_t(XlVariantSlot());
    uint32_t x = XlSlotOf(slot);
    return x >= 56 && x <= 97 ? x : 0;
}

void SetOpen(uint32_t x, bool on, const char* why) {
    uint64_t bit = 1ull << (x - 56);
    if (on == ((g_xl_open & bit) != 0)) return;
    g_xl_open = on ? (g_xl_open | bit) : (g_xl_open & ~bit);
    XlItemsChanged();
    LOGI("xl stages: XL %u %s in Free Mode XTREME (%s)", x, on ? "open" : "locked", why);
}
}  // namespace

void XlStagesWrite(std::ostream& f) {
    uint8_t h[6] = {uint8_t(kStagesTag[0]), uint8_t(kStagesTag[1]), uint8_t(kStagesTag[2]), uint8_t(kStagesTag[3]),
                    kStagesVersion, 8};
    f.write(reinterpret_cast<const char*>(h), sizeof(h));
    f.write(reinterpret_cast<const char*>(&g_xl_open), 8);
}
void XlStagesRead(std::istream& f, bool had_file) {
    uint8_t h[6], d[255] = {};
    g_xl_open_loaded = true;
    if (!had_file) {
        // no xl_items.bin at all: a base-game save meeting XL for the first time (the GameFAQs 100% save, 2026-11-14:
        // its base stages are all open, and taking those opened every XL stage). XL's stages open through XL's Musou
        g_xl_open = 0;
        LOGI("xl stages: no XL data beside the save; XTREME's stages start locked");
        return;
    }
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, kStagesTag, 4) || h[4] < 1 || h[5] < 8 ||
        !f.read(reinterpret_cast<char*>(d), h[5])) {
        // an XL file from before them: the XL stages whose slot is open in the save stay open
        g_xl_open = 0;
        for (uint32_t s = 0; s < 64; s++)
            if (uint32_t x = XlSlotOf(s); x >= 56 && x <= 97) {
                int b = s >= 56 ? XlVariantBase(s) : int(s);
                if (b >= 0 && ::kernel::G<uint8_t>(0x264B60 + uint32_t(b))) g_xl_open |= 1ull << (x - 56);
            }
        LOGI("xl stages: no XTREME stage unlocks in the save; taken from its open slots (%016llX)",
             static_cast<unsigned long long>(g_xl_open));
        return;
    }
    std::memcpy(&g_xl_open, d, 8);
    LOGI("xl stages: XTREME stage unlocks from the save (%016llX)", static_cast<unsigned long long>(g_xl_open));
}
void XlStagesNewGame() {
    g_xl_open = 0;
    g_xl_open_loaded = true;
}

namespace dw3 {
// Free Mode's check of a slot (src/game/free_battles.cpp's 0xBA320 hook): -1 the Xbox's own, else 0 / 1
int XlFreeSlotOpen(uint32_t slot) {
    if (dw3::XlXtreme()) {
        uint32_t x = XlSlotOf(slot);
        if (x < 56 || x > 97) return -1;
        // the seven's starting stages are always open (Ru Nan 56, Hu Lao Gate 58 / 59, the Nanman Campaign 87): the
        // stage list may never be empty (with every stage locked the select's carousel ran wild, 11-09), and the loop
        // that reopens a course's first stage does not run each time the list is built
        if (x == 56 || x == 58 || x == 59 || x == 87) return 1;
        return (g_xl_open >> (x - 56)) & 1 ? 1 : 0;
    }
    // ORIGINAL (and XL content off): the base game's own unlocks, as it has always played (the user, 2026-11-14:
    // opening every base stage was wrong)
    return -1;
}
}  // namespace dw3

// [[hook]] at 0xBA340, a slot opened after a battle ([esp + 4]; on_true "ret"): XTREME, its XL stage's bit
bool Dw3XlStageOpened(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return false;
    uint32_t x = XlStageOfSlot(::kernel::R32(ctx.esp + 4));
    if (!x) return false;
    SetOpen(x, true, "battle");
    return true;
}

// [[hook]]s at the unlock loops' writes of 0x264B60 + slot (eax = the slot; the value 1, or bl): XTREME, the XL
// stage's bit instead (on_true: the next instruction). 0xBA39F / 0xBA409 / 0xBA73A write 1 (7-byte instructions),
// 0xBA495 / 0xBA515 / 0xBA593 / 0xBA614 write bl (6 bytes)
namespace {
bool LoopWrite(X86Context& ctx, bool value) {
    if (!dw3::XlXtreme()) return false;
    // only XL's seven open XL stages (their Xtreme courses): the loops also open every unlocked character's first
    // course stage, and a kingdom officer's (Zhao Yun's Chang Ban, Guan Du) opened the XL stage on that slot. For the
    // others the base game's own byte is written as stock: XTREME reads its own bits (XlFreeSlotOpen), so it opens no
    // XL stage, and the base game keeps its unlocks. (Dropping the write lost a fresh save's starting stages: the
    // profile is made at boot, in XTREME, 2026-11-14)
    if (!Find(g_course_char)) return false;
    uint32_t x = XlStageOfSlot(ctx.eax);
    if (!x) return false;
    SetOpen(x, value, "course unlock");
    return true;
}
}  // namespace
bool Dw3XlStageLoopOne(X86Context& ctx, uint8_t* base) {
    (void)base;
    return LoopWrite(ctx, true);
}
bool Dw3XlStageLoopBl(X86Context& ctx, uint8_t* base) {
    (void)base;
    return LoopWrite(ctx, (ctx.ebx & 0xFF) != 0);
}

// [[hook]] at 0xBA71E, 0xBA6F0's course loop (opens a character's course stages 0..esi after a Musou battle) about to
// skip maps 20-22 (eax = the map; the Xbox's Musou-only battles never open in Free Mode). XL opens them in Free Mode
// once its course reaches them (the user, 11-09): XTREME, one of the seven, its XL stage (map 20 / 21 / 22 = the
// Mountain Bandit Campaign 95, Raid on the Rogue Fortress 96, Wu Navy Skirmish 97); on_true 0xBA741 (the next stage)
bool Dw3XlStageLoopMusouOnly(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme() || ctx.eax < 20 || ctx.eax > 22 || !Find(g_course_char)) return false;
    SetOpen(95 + (ctx.eax - 20), true, "course unlock, Musou-only battle");
    return true;
}

// ---- a text list's stage names (XTREME) ----
// A text list of the maps 0x87AD0 passes (0x9C450 fills it; 0x9D198 on draws it: per row its map at [list + 0x28FC +
// row * 4]; not the Musou save slots, whose names are 1269's picture, tools/xl/port_musou_battles.py) names a map from the
// Xbox's short names (0x237508, by map). XL's own list (SLUS 0x2528D0) differs on three maps: 0 "Ru Nan (Yellow
// Turbans)", 6 "Diao Chan's Escape", 22 "Naval Assault on Wu". XTREME shows XL's; ORIGINAL keeps the Xbox's.
// (XL's map 17 reads "Dan Ting"; You Ting is kept.)
namespace {
// (German active: the German XL disc's names, lists.txt; src/game/lang_german.cpp GermanList)
const char* kShortText[3] = {"Ru Nan (Yellow Turbans)", "Diao Chan's Escape", "Naval Assault on Wu"};
[[maybe_unused]] const bool kShortDe = dw3::GermanList(0x2528D0, &kShortText[0], 1) &&
                                       dw3::GermanList(0x2528D0 + 4 * 6, &kShortText[1], 1) &&
                                       dw3::GermanList(0x2528D0 + 4 * 22, &kShortText[2], 1);
uint32_t XlShortName(uint32_t map) {
    static uint32_t names[3] = {};
    const char* const* kText = kShortText;
    int k = map == 0 ? 0 : map == 6 ? 1 : map == 22 ? 2 : -1;
    if (k < 0 || !dw3::XlXtreme()) return 0;
    if (!names[k]) {
        std::string t = kText[k];
        names[k] = mem::AllocSystem(uint32_t(t.size() + 16) & ~15u, 16);
        if (names[k]) std::memcpy(::kernel::HostPtr(names[k]), t.c_str(), t.size() + 1);
    }
    return names[k];
}
}  // namespace

// [[hook]] at 0x9D1B3, mov edx, [ecx * 4 + 0x237508] (ecx = the row's map); on_true 0x9D1BA
bool Dw3XlSaveListName1(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t s = XlShortName(ctx.ecx);
    if (!s) return false;
    ctx.edx = s;
    return true;
}
// [[hook]] at 0x9D212, mov eax, [edx * 4 + 0x237508] (edx = the row's map); on_true 0x9D219
bool Dw3XlSaveListName2(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t s = XlShortName(ctx.edx);
    if (!s) return false;
    ctx.eax = s;
    return true;
}

// ---- the Free Mode stage select's info panel (XTREME) ----
// XL's panel shows the year and the name, and while the sides are picked the name moves up 20 lines, the year goes and
// a DIFFICULTY row of seven flags takes the bottom line, lit up to the side's level (XL 0x1E32B0: the flags from
// 0x2554C0 + slot, 0-6; the user's PS2 capture, 11-09). The Xbox's panel (0xC9460 packets at the screen's buffer:
// year + 0x2C0, name + 0x360, matchup + 0x400, filled each frame by the code ending at 0xCF14B) has a matchup line
// ("Allies VS Dong Zhuo") XL does not: in XTREME that packet draws the DIFFICULTY row instead, from
// difficulty.tm2 in xl/runan (tools/xl/make_difficulty.py: a 32-line row per level), and is hidden on the stage list.
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
namespace dw3 {
bool XlMergedActive();   // src/game/xl_merged_free.cpp: the merged Free Mode stage select (ORIGINAL's sides too)
}
using ::kernel::CallGuest64;
namespace {
constexpr uint8_t kXlDifficulty[98] = {   // XL 0x2554C0, by XL slot
    0, 0, 0, 1, 2, 1, 2, 1, 2, 2, 1, 2, 2, 2, 1, 1, 1, 3, 2, 3, 3, 3, 4, 4, 3, 4, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 4, 5,
    5, 5, 6, 6, 6, 0, 6, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0, 3, 3, 2, 4, 1, 1, 5, 6, 3, 2, 2, 2, 5, 6, 4, 2,
    1, 4, 2, 4, 5, 3, 3, 4, 5, 3, 6, 0, 5, 4, 4, 5, 6, 5, 6, 1, 2, 1};
constexpr uint32_t kPanelState = 0x595144;   // 4: the stage list; 0-3: the sides opening, up, picked, closing
constexpr uint32_t kRow = 0x595148, kColumn = 0x594F1C, kMaps = 0x594FD0, kSides = 0x595030;
constexpr uint32_t kDiffId = 0x3C;           // after the screen's 36 pictures (ids 0x18-0x3B, 0xD0630)
constexpr int kDiffW = 291, kDiffX = 324, kDiffY = 363, kNameX = 0x138, kNameY = 0x138, kNameUp = 20;

struct Difficulty {
    bool tried = false;
    uint32_t file = 0, next = 0;   // guest copies of difficulty.tm2 and the converter's word
    uint32_t tex[2] = {};
    bool ok = false;               // converted for this visit of the screen
} g_diff;

// the side under the cursor's level 0-6, -1 none
int CursorLevel(X86Context& ctx) {
    uint32_t row = ::kernel::R32(kRow), col = ::kernel::R32(kColumn);
    if (row >= 23 || col > 3) return -1;
    uint32_t map = ::kernel::R32(kMaps + 4 * row);
    uint32_t side = col == 3 ? 4 : ::kernel::R32(kSides + 4 * (row * 3 + col));   // the fourth column: side 4
    if (map > 22 || side == 3 || side > 4) return -1;
    uint32_t slot = ::kernel::CallGuest(ctx, 0x86150, {map, side});
    uint32_t x = XlSlotOf(slot);
    return x < 98 ? kXlDifficulty[x] : -1;
}
}  // namespace

// [[hook]] at 0xD06A4, the stage select's pictures converted (0xD0630; edi = the next texture place): XTREME, the
// DIFFICULTY rows after them
void Dw3XlDifficultyTexture(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_diff.ok = false;
    if (!dw3::XlXtreme()) return;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_diff.tried = false;   // (a pack switched)
    if (!g_diff.tried) {
        g_diff.tried = true;
        std::ifstream f(dw3::XlRunanFile("difficulty.tm2"), std::ios::binary);
        std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4) != 0) {
            LOGW("xl stage select: difficulty.tm2 missing (tools/xl/make_difficulty.py), no DIFFICULTY row");
            return;
        }
        g_diff.file = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
        g_diff.next = mem::AllocSystem(16, 16);
        if (!g_diff.file || !g_diff.next) return;
        std::memcpy(::kernel::HostPtr(g_diff.file), d.data(), d.size());
    }
    if (!g_diff.file) return;
    ::kernel::W32(g_diff.next, 0);
    uint64_t t = CallGuest64(ctx, 0xD8B50, {g_diff.file, ctx.edi, g_diff.next, kDiffId, 1});
    g_diff.tex[0] = uint32_t(t), g_diff.tex[1] = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as 0xD8410(lo, hi, 2)
    g_diff.ok = true;
}

// [[hook]] at 0xCF14B, the panel's packets filled for this frame (ecx = the buffer's packets): XTREME, XL's panel
void Dw3XlDifficultyRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme() && !dw3::XlMergedActive()) return;
    const uint32_t pk = ctx.ecx, year = pk + 0x2C0, name = pk + 0x360, row = pk + 0x400;
    bool sides = ::kernel::R32(kPanelState) != 4;
    int lvl = sides && g_diff.ok ? CursorLevel(ctx) : -1;
    // the name: up while the sides are picked; the year: gone then
    int ny = sides ? kNameY - kNameUp : kNameY;
    ::kernel::G<uint16_t>(name + 0x82) = uint16_t(ny << 4);
    ::kernel::G<uint16_t>(name + 0x92) = uint16_t((ny + 0x30) << 4);
    (void)kNameX;
    if (sides) ::kernel::G<uint8_t>(year + 0x73) = 0;
    if (lvl < 0) {   // no matchup line in XTREME; no row on the stage list
        ::kernel::G<uint8_t>(row + 0x73) = 0;
        return;
    }
    const uint32_t v = uint32_t(lvl) * 32;
    ::kernel::W32(row + 0x60, g_diff.tex[0]);
    ::kernel::W32(row + 0x64, g_diff.tex[1]);
    ::kernel::G<uint16_t>(row + 0x80) = uint16_t(kDiffX << 4);
    ::kernel::G<uint16_t>(row + 0x82) = uint16_t(kDiffY << 4);
    ::kernel::G<uint16_t>(row + 0x90) = uint16_t((kDiffX + kDiffW) << 4);
    ::kernel::G<uint16_t>(row + 0x92) = uint16_t((kDiffY + 32) << 4);
    ::kernel::G<uint16_t>(row + 0x78) = 8;
    ::kernel::G<uint16_t>(row + 0x7A) = uint16_t((v << 4) + 8);
    ::kernel::G<uint16_t>(row + 0x88) = uint16_t((kDiffW << 4) + 8);
    ::kernel::G<uint16_t>(row + 0x8A) = uint16_t(((v + 32) << 4) + 8);
    // CLAMP: region clamp, u 0..kDiffW - 1, v the level's 32 lines (as 0xCF0AA builds the matchup's)
    uint64_t clamp = ((uint64_t(v + 31) << 34) | (uint64_t(v) << 24)) | (uint64_t(kDiffW - 1) << 14) | 0xA;
    ::kernel::W32(row + 0x40, uint32_t(clamp));
    ::kernel::W32(row + 0x44, uint32_t(clamp >> 32));
}

// [[hook]] at 0x6C740, a scene actor's motion (esi) at or past 0x96, an event motion, about to be read from its event
// motion bank ([edi + 0x28]; on_true 0x6C76E: as a normal motion): no bank, no event motion. A Musou scene of XL's
// can give an actor an event motion the port has no bank for (11-10: Zhang Jiao's Chang Ban, XL 70, Yuan Shao's
// defeat scene: motion 0xFF with [edi + 0x28] = 0 read guest 0xD24 and crashed); the scene plays on with the actor
// keeping its motion
bool Dw3XlSceneNoEventBank(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.edi + 0x28)) return false;
    // the motion it plays now (word [edi + 0x3C]) set again, 0 if that too is an event motion: 0x69920 (motion esi,
    // eax its entry of the motion table [edi + 0x20]) is given a motion the actor has (11-10: given 0xFF it read past
    // the table and crashed)
    uint32_t now = ::kernel::G<uint16_t>(ctx.edi + 0x3C);
    uint32_t keep = now < 0x96 ? now : 0;
    static int logged = 0;
    if (logged++ < 8)
        LOGW("xl scene: actor %08X wants event motion %u with no event motion bank: motion %u kept", ctx.edi, ctx.esi, keep);
    ctx.esi = keep;
    ctx.eax = (keep << 4) + ::kernel::R32(ctx.edi + 0x20);
    return true;
}

// The generic retreat scene (0x615F0: the defeated officer's actor becomes the event actor and plays a retreat motion
// from the stage's event bank, picked by character from one of four tables by kind: 0x220098, 0x2200CC, 0x220100,
// 0x220134; its camera track likewise, 0x61F10: 0x2202B0 / 0x2202E4 ...). The Xbox's kind-1 motion (0x220100) and
// camera (0x2202E4) tables have none (0xFF) for XL's seven; XL's have theirs (11-10: Zhang Jiao's Chang Ban, Yuan
// Shao's retreat: motion 255, then camera track 255, a shot of an empty spot). With XL content on, XL's
namespace dw3 {
void XlRetreatTable(bool xl) {
    static constexpr uint8_t kChars[7] = {9, 12, 17, 18, 27, 35, 36};
    static constexpr uint8_t kMotion[7] = {0x57, 0x56, 0x56, 0x56, 0x55, 0x56, 0x56};   // XL SLUS 0x24FDB0
    static constexpr uint8_t kCamera[7] = {0x12, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11};   // XL SLUS 0x250040
    for (int i = 0; i < 7; i++) {
        ::kernel::G<uint8_t>(0x220100 + kChars[i]) = xl ? kMotion[i] : 0xFF;
        ::kernel::G<uint8_t>(0x2202E4 + kChars[i]) = xl ? kCamera[i] : 0xFF;
    }
}
}  // namespace dw3
