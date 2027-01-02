// Ru Nan's Nanman side (slot 1, XL slot 57) as XL shows it, with XL mode on (data: tools\xl\port_musou_battles.py,
// ru_nan_nanman). A real Xbox would need room for these (later); the PC port does them here.
// - The introduction: paragraphs 4-5 over He Fei, then 6 over Ru Nan's night palace (XL's 2034 picture 24). Slot 1's
//   second scene is the empty scene 127 (picture 24): it starts at the third page here (the scenes' page starts at
//   0x2A4D30, built at 0x1FE48), and picture 24, past the Xbox bank's 24 (file 1264, read by sector at 0x1FFF8:
//   65 sectors a picture), comes from xl\runan\overview_24.tm2.
// - XL's own stage movies (Musou Mode only, the runner at 0x6E4A0): the Xbox picks one movie per slot (0x6E1E0, 25 =
//   none) and opens d:\media\movie\<name>.XMV / <name>U.XMV (0x98B10); the subtitles (0x99C10) take a first line and a
//   count per movie (0x23CAC4) in file 95. In XL mode the slots below play XL's movie instead (the overlay serves the
//   files; tools\xl\port_musou_battles.py converts them and appends their lines to file 95): Ru Nan's Nanman side
//   (slot 1) Meng Huo's M00_01, Hu Lao Gate's two sides (slots 2, 3) Dong Zhuo's M01_00 (the coalition's story plays
//   the same movie in XL), and its Nanman side (slot 2 running as the variant, src/game/xl_variant.cpp) Zhu Rong's
//   M01_02. Slots the Xbox gives no movie are given one here. A movie played unlocks its entry in the Options' Movie
//   Gallery's Xtreme set, as XL's player does (0x1577A0); the gallery (src/game/xl_options.cpp) plays XL's movies
//   through the same two hooks (XlGalleryMovie).
#include <atomic>
#include <cstdio>
#include <iterator>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
}
#include "core/log.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
bool SlotPackActive();   // src/game/lang_korean.cpp: a pack in the Japanese slot now (Korean, 中文)
bool PackServesFile(uint32_t file);   // src/game/xl_mode.cpp: the language pack served now has its own copy
}

namespace {

constexpr uint32_t kSlot = 0x4117A4, kNanman = 1, kNoMovie = 0x19, kAnyMovie = 3;
constexpr uint32_t kSecondScene = 0x2791AC, kPalaceScene = 127, kSceneStarts = 0x2A4D30;
constexpr uint32_t kPalacePicture = 24, kPictureBytes = 65 * 2048;
struct Movie {
    uint8_t slot;
    uint8_t variant;     // a side past the Xbox's slots, by its own slot (57: Hu Lao Gate's Nanman side, slot 2 as the
                         // variant, src/game/xl_variant.cpp); 0 for the slot itself
    const char* name;    // d:\media\movie\<name>.XMV and <name>U.XMV
    int16_t subs_first, subs_count;  // file 95's lines (tools\xl\port_musou_battles.py)
};
constexpr Movie kMovies[] = {
    {1, 0, "M00_01", 73, 4},    // Meng Huo (Ru Nan)
    {2, 57, "M01_02", 82, 7},   // Zhu Rong (Hu Lao Gate)
    {2, 0, "M01_00", 77, 5},    // Dong Zhuo (Hu Lao Gate, the coalition)
    {3, 0, "M01_00", 77, 5},    // Dong Zhuo (Hu Lao Gate)
    {41, 0, "M19_00", 93, 3},   // Dong Zhuo (Wu Zhang Plains, XL 93)
    {42, 0, "M19_01", 96, 3},   // Yuan Shao (Wu Zhang Plains, XL 94)
    {32, 0, "M15_00", 99, 5},   // Zhang Jiao (the Nanman Campaign, XL 86)
    {33, 0, "M15_01", 104, 5},  // Meng Huo (the Nanman Campaign, XL 87)
    {10, 0, "M05_00", 109, 3},  // Dong Zhuo (Guan Du, XL 64)
    {11, 0, "M05_01", 112, 3},  // Yuan Shao (Guan Du, XL 65)
    {39, 58, "M18_02", 124, 2}, // Zhu Rong (He Fei Castle, XL 92: the variant 58 as slot 39)
    {39, 0, "M18_00", 115, 4},  // Lu Bu (He Fei Castle, XL 90)
    {40, 0, "M18_01", 119, 5},  // Meng Huo (He Fei Castle, XL 91)
    {23, 59, "M11_02", 131, 4}, // Zhu Rong (He Fei, XL 80: the variant 59 as slot 23)
    {23, 0, "M11_00", 126, 2},  // Dong Zhuo (He Fei, XL 78)
    {24, 0, "M11_01", 128, 3},  // Yuan Shao (He Fei, XL 79)
    {30, 60, "M14_02", 145, 3}, // Meng Huo (Yi Ling, XL 85: the variant 60 as slot 30)
    {30, 0, "M14_00", 135, 4},  // Lu Bu / Diao Chan (Yi Ling, XL 83)
    {31, 0, "M14_01", 139, 6},  // Zhang Jiao (Yi Ling, XL 84)
    {14, 61, "M07_02", 154, 6}, // Zhang Jiao (Chang Ban, XL 70: the variant 61 as slot 14)
    {14, 0, "M07_00", 148, 3},  // Dong Zhuo (Chang Ban, XL 68)
    {15, 0, "M07_01", 151, 3},  // Yuan Shao (Chang Ban, XL 69)
    {14, 62, "M07_03", 160, 4}, // Meng Huo (Chang Ban, XL 71: the variant 62 as slot 14)
    {16, 0, "M08_00", 164, 1},  // Lu Bu (Chi Bi, XL 72)
    {17, 0, "M08_00", 165, 1},  // Dong Zhuo (Chi Bi, XL 73; XL plays the same movie)
    {18, 63, "M08_02", 169, 3}, // Zhu Rong (Chi Bi, XL 75: the variant 63 as slot 18)
    {18, 0, "M08_01", 166, 3},  // Zhang Jiao (Chi Bi, XL 74)
};

std::atomic<const Movie*> g_movie{nullptr};
// the Movie Gallery's XL movie (src/game/xl_options.cpp): its guest path and subtitle lines (count 0: none)
std::atomic<uint32_t> g_gallery_path{0};
int16_t g_gallery_first = 0, g_gallery_count = 0;

uint32_t g_picture = 0;
uint32_t g_paths[std::size(kMovies)][2];  // guest strings: each movie's two names (the game's two languages)

std::vector<uint8_t>& Palace() {
    static std::vector<uint8_t> data = [] {
        std::ifstream f(dw3::XlRunanFile("overview_24.tm2"), std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }();
    return data;
}

uint32_t Path(const Movie& m, int u) {
    uint32_t& p = g_paths[&m - kMovies][u];
    if (!p) {
        char nm[64];
        std::snprintf(nm, sizeof(nm), "d:\\media\\movie\\%s%s.XMV", m.name, u ? "U" : "");
        p = mem::AllocSystem(64, 16);
        std::memcpy(::kernel::HostPtr(p), nm, std::strlen(nm) + 1);
    }
    return p;
}

// the gallery's movie in the game's language: English (esi >= 25) plays <name>U.XMV when the overlay has one (the
// Japanese audio is then in <name>.XMV, tools/xl/port_japanese.py); otherwise the one file
uint32_t GalleryPath(uint32_t p, bool english) {
    if (!english) return p;
    static std::map<uint32_t, uint32_t> u_paths;
    auto it = u_paths.find(p);
    if (it == u_paths.end()) {
        std::string nm = static_cast<const char*>(::kernel::HostPtr(p));
        uint32_t u = 0;
        if (nm.size() > 4) {
            std::string un = nm.substr(0, nm.size() - 4) + "U.XMV";
            std::string file = un.substr(un.find_last_of('\\') + 1);
            if (std::filesystem::exists(app::ExeDir() / "xl" / "runan" / "movie" / file)) {
                u = mem::AllocSystem(64, 16);
                std::memcpy(::kernel::HostPtr(u), un.c_str(), std::min<size_t>(un.size() + 1, 64));
            }
        }
        it = u_paths.emplace(p, u).first;
    }
    return it->second ? it->second : p;
}

}  // namespace

std::vector<uint8_t> ReadOverlay(const char* name) {
    // (German active: the pack's copy when it has one, the German XL disc's splashes ...: dw3::XlRunanFile)
    std::ifstream f(dw3::XlRunanFile(name), std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

std::vector<uint8_t>& NanmanSplash() {
    static std::vector<uint8_t> data = ReadOverlay("splash_slot1.bin");
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) data = ReadOverlay("splash_slot1.bin");   // (a pack switched)
    return data;
}

int XlVariantSlot();              // src/game/xl_variant.cpp
const char* XlVariantSplash();
namespace dw3 {
bool XlStockMoviesOn();   // src/game/xl_mode.cpp: the gallery playing the Xbox's own movies
}
void XlGalleryUnlock(const char* name);   // src/game/xl_options.cpp: the Movie Gallery's Xtreme entry played

// the Movie Gallery's XL movie (guest path, 0: none) and its subtitles
void XlGalleryMovie(uint32_t path, int first, int count) {
    g_gallery_first = int16_t(first), g_gallery_count = int16_t(count);
    g_gallery_path = path;
}
// XL's S00, Zhang Jiao's M00_00 (the overlay serves it for the Xbox's S00, movie 3): its lines are file 95's 89-92
// (tools\xl\port_musou_battles.py s00_subtitles), group 0 being the Xbox's own S00 lines
constexpr int16_t kS00First = 89, kS00Count = 4;
constexpr uint32_t kS00Entry = 0x23CAC4 + 4 * 3;   // movie 3 (S00): s16 first line, s16 count

// the subtitle lines file 95 has for one of XL's movies (tools\xl\port_musou_battles.py)
bool XlMovieSubtitles(const char* name, int& first, int& count) {
    if (!std::strcmp(name, "M00_00")) {
        first = kS00First, count = kS00Count;
        return true;
    }
    for (const Movie& m : kMovies)
        if (!std::strcmp(m.name, name)) {
            first = m.subs_first, count = m.subs_count;
            return true;
        }
    return false;
}

// [[hook]] at 0xD335D, the loading splash read (eax, 246 sectors: a picture and its two overlays, the stage's name
// and year): the sides of a battle can be years apart (Ru Nan: the Yellow Turbans in 184, the Nanman in 237; Hu Lao
// Gate: 191, its Nanman side 230), and the Xbox has one splash per map, so those sides get XL's own from the overlay:
// a slot's splash_slot<slot>.bin (Ru Nan's Nanman, slot 1: 2025 entry 1; tools\xl\port_musou_battles.py writes one
// for each further side of an XL stage whose splash differs from the map's), a variant's its own
// (src/game/xl_variant.cpp; Hu Lao Gate's Nanman side: entry 4, splash_variant.bin)
void Dw3XlSplash(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme()) return;
    static std::map<std::string, std::vector<uint8_t>> files;   // read once each (empty: none)
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) files.clear();   // (a pack switched)
    auto file = [](const std::string& name) -> const std::vector<uint8_t>& {
        auto it = files.find(name);
        if (it == files.end()) it = files.emplace(name, ReadOverlay(name.c_str())).first;
        return it->second;
    };
    const std::vector<uint8_t>* d = nullptr;
    uint32_t slot = ::kernel::G<uint8_t>(kSlot);
    if (const char* v = XlVariantSplash()) d = &file(v);
    else if (slot == kNanman) d = &NanmanSplash();
    else d = &file("splash_slot" + std::to_string(slot) + ".bin");
    if (d && d->size() == 246 * 2048) std::memcpy(::kernel::HostPtr(ctx.eax), d->data(), d->size());
}

// [[hook]] at 0x1FE9D, the introduction's pages listed: slot 1's palace scene starts at the third page
void Dw3XlRuNanPages(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (::kernel::R32(kSecondScene) == kPalaceScene) ::kernel::W32(kSceneStarts + 4, 2);
}

bool XlScenePicture(uint32_t list_offset, uint32_t& picture);   // src/game/xl_extend.cpp

// [[hook]] at 0x1FFF8, eax = the overview picture a scene shows (ebx: 4 * the scene's place in the list); scenes past
// the stock 128 take theirs from src/game/xl_extend.cpp
void Dw3XlOverviewPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p;
    if (XlScenePicture(ctx.ebx, p)) ctx.eax = p;
    g_picture = ctx.eax;
}

// [[hook]] at 0x2000E, eax = the picture read: picture 24, past the bank, from the overlay
void Dw3XlOverviewRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_picture != kPalacePicture || !dw3::XlXtreme()) return;
    const auto& d = Palace();
    if (d.size() == kPictureBytes) std::memcpy(::kernel::HostPtr(ctx.eax), d.data(), d.size());
}

// [[hook]] at 0x6E53E, eax = the stage movie for the slot (25: none): XL's own for the slots in kMovies
void Dw3XlStageMovie(X86Context& ctx, uint8_t* base) {
    (void)base;
    const Movie* pick = nullptr;
    if (dw3::XlXtreme()) {
        uint8_t slot = ::kernel::G<uint8_t>(kSlot);
        int variant = XlVariantSlot();
        for (const Movie& m : kMovies)
            // a slot's own entry only while no variant runs on it (Chang Ban's Meng Huo side, the variant 62, got
            // Dong Zhuo's M07_00 from the slot 14 entry listed above its own)
            if (m.slot == slot && (m.variant ? m.variant == variant : variant < 0)) {
                pick = &m;
                break;
            }
    }
    g_movie = pick;
    if (pick) XlGalleryUnlock(pick->name);
    // Ru Nan's Zhang Jiao side (slot 0) plays the Xbox's own S00, movie 3, which the overlay serves as XL's M00_00:
    // no kMovies entry, so its gallery entry (2, The Revolution Begins) was never unlocked (user 2026-11-13)
    else if (dw3::XlXtreme() && ctx.eax == kAnyMovie) XlGalleryUnlock("M00_00");
    if (pick && ctx.eax == kNoMovie) ctx.eax = kAnyMovie;  // any movie: its path and subtitles are replaced below
    LOGI("stage movie %u for slot %u%s%s", ctx.eax, ::kernel::G<uint8_t>(kSlot), pick ? ": XL's " : "",
         pick ? pick->name : "");
}

// [[hook]] at 0x6E577, the stage movie over
void Dw3XlStageMovieDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_movie = nullptr;
}

// [[hook]] at 0x98C16, eax = the movie's path (esi: language * 25 + movie)
void Dw3XlMoviePath(X86Context& ctx, uint8_t* base) {
    (void)base;
    const Movie* m = g_movie;
    if (!m) {
        if (uint32_t p = g_gallery_path) {
            ctx.eax = GalleryPath(p, ctx.esi >= 25);
            LOGI("movie (gallery): %s", static_cast<const char*>(::kernel::HostPtr(p)));
        }
        return;
    }
    ctx.eax = Path(*m, ctx.esi >= 25 ? 1 : 0);
    LOGI("movie: %s", static_cast<const char*>(::kernel::HostPtr(ctx.eax)));
}

// XL's movies have English subtitle lines only (file 95; the Japanese XL disc has no subtitle file). The subtitle
// setup (0x9A330) loads file 0x5E + its argument: 94 (Japanese) with Subtitles: Japanese ([0x2469D0] = 1, 0x9A37E),
// 95 otherwise, and reads the movie's lines from it; XL's lines (73 on) are past file 94's end, so with Japanese
// subtitles an XL movie read garbage offsets and crashed in 0x999C0 (setuptest dw3_013.log, M01_00, 14 Nov). For an
// XL movie the setup now loads file 95, and the subtitle module parses and draws those lines as English (its three
// language checks, 0x99B2F / 0x99BA4 / 0x98EBA, take Japanese as English while g_english_subs is set): its Japanese
// path draws through the kanji text code, which skips Latin letters, so English text would not show there. Set at
// each movie's subtitle setup; the module draws only movie subtitles (0x98EB0's callers are its own).
static bool g_english_subs = false;
// the movie's lines are drawn with the Latin letters (subtitle_outline.cpp)
namespace dw3 {
bool MovieSubtitlesLatin() { return ::kernel::R32(0x2469D0) != 1 || g_english_subs; }
}

// [[hook]] at 0x99C2B, the movie's subtitles: ebp = first line, eax = count; [esp + 0x18] = the file's language
// argument (0: file 94, Japanese; 1: file 95)
void Dw3XlMovieSubtitles(X86Context& ctx, uint8_t* base) {
    (void)base;
    const Movie* m = g_movie;
    bool xl = true;
    if (m) {
        ctx.ebp = uint32_t(m->subs_first);
        ctx.eax = uint32_t(m->subs_count);
    } else if (g_gallery_path && g_gallery_count > 0) {
        ctx.ebp = uint32_t(g_gallery_first);
        ctx.eax = uint32_t(g_gallery_count);
    } else if (dw3::XlXtreme() && !dw3::XlStockMoviesOn() && int16_t(ctx.ebp) == ::kernel::G<int16_t>(kS00Entry) &&
               int16_t(ctx.eax) == ::kernel::G<int16_t>(kS00Entry + 2)) {
        ctx.ebp = uint32_t(kS00First);   // S00 (movie 3) is XL's in XL mode: its own lines
        ctx.eax = uint32_t(kS00Count);
    } else {
        xl = false;
    }
    // with a pack in the Japanese slot every movie: the Korean and Taiwanese discs have no movie subtitles, file 94
    // keeps the Japanese lines; unless the language's pack serves its own file 94 with every movie's lines (the
    // Remaster's Japanese for XL's, its Korean / Chinese for all: tools\xl\movie_subs.py), drawn in the Japanese form
    // as the Xbox's own lines are
    const bool own = dw3::PackServesFile(94);
    g_english_subs = (xl || dw3::SlotPackActive()) && !own && ::kernel::R32(ctx.esp + 0x18) == 0;
    if (g_english_subs) {
        ::kernel::W32(ctx.esp + 0x18, 1);   // file 95
        LOGI("movie subtitles: Japanese subtitles: the movie's English lines %d-%d (none in Japanese / Korean)",
             int(int16_t(ctx.ebp)), int(int16_t(ctx.ebp)) + int(ctx.eax) - 1);
    }
}

// [[hook]] at 0x99B34, a subtitle line parsed, eax = [0x2469D0] (1: the Japanese form): XL's English lines' form
void Dw3XlSubsParseLanguage(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_english_subs && ctx.eax == 1) ctx.eax = 0;
}

// [[hook]] at 0x99BAA, the same line's text copied, ecx = [0x2469D0] (1: the Japanese form)
void Dw3XlSubsCopyLanguage(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_english_subs && ctx.ecx == 1) ctx.ecx = 0;
}

// [[hook]] at 0x98EC2, a subtitle drawn: the jump to the Japanese drawing (0x9944E) when [0x2469D0] == 1; true: the
// English drawing (on_true 0x98EC8) for XL's English lines
bool Dw3XlSubsDrawLanguage(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return g_english_subs;
}
