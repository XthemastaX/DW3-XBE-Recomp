// XL's Options (stage 3 of XL's content; research in the side-session notes xl_options_stage3.md): XL's list, its
// Character Reset and its Create Bodyguard Unit, on the Xbox's Options screens.
//
// The Options engine is the same in both games (XL's opt overlay = the Xbox's 0x9A000-0xAB000): a state at
// [0x454120] (screen +0xD0, cursor +0xD8), per screen an input handler (0x245E08) and a sub-loop (0x245E58), a
// sprite table (0x23DB00, XL opt 0x5C51C0) whose packets are built each frame (0xA2930, the cursor's 0xA3A90) and
// sent by 0x9BA40 for every sprite flagged at +0x174 + id * 4.
//
// - With XL content on: XL's list (XL opt 0x5B3D60): 10 rows in two columns of 5 at XL's places (y 122 + 42n),
//   Settings, Controller, Sound, Brightness, CHARACTER RESET | Ranking, Save/Load, Gallery, Opening, CREATE BODYGUARD
//   UNIT; the Xbox's own bars and screens for the 8 rows they share (the user: the Xbox's BRIGHTNESS and GALLERY in
//   place of XL's SCREEN ADJUST and MOVIE GALLERY), XL's bars for the two new ones, XL's ring (10 orbs, XL's
//   angles). The Xbox's Settings > Character Reset row is hidden (XL has none there).
// - With XL's bodyguards on but XL content off: the Xbox's 8-row list stays, with CREATE BODYGUARD UNIT as a fifth
//   row of the right column (the cheapest addition: the Xbox's column spacing, the ring's ninth orb at the Xbox's
//   next angle).
// - Character Reset (XL opt 0x5C2D50 input, 0x5C43F0 loop, 0x5C3730 / 0x5C3BA0 draw): the strip of officers'
//   faces (the Xbox's face slots, ids 0x1CC+, as its Opening Edit uses them), the selected officer's data against
//   the defaults, A resets him (bytes 0-0x13 of his record, his Musou progress at +0x14 kept), B leaves, asking to
//   save when something changed (the Xbox's save, 0xA54D0).
// - Create Bodyguard Unit (XL opt 0x5BF130 slot list, 0x5BF550 editor, 0x5BFAE0 keyboard, 0x5C00E0 save): 4 slots;
//   a slot in use by the saved mid-game data can't be changed; A rebuilds the slot from XL's new-unit data, then the
//   body (B back to the slot list: the user's change), the unit name and the 8 member names on XL's keyboard (A
//   types, B deletes, Start ends), then save.
// - Settings > Difficulty with XL's NOVICE (5 values at XL's places), and XL's Beginner Mode prompt on the main menu
//   when there is no XL save data (notes/xl_novice.md; the flag itself: src/game/xl_novice.cpp).
//
// Pictures (tools\xl\make_options.py): xl\runan\opt_bars.tm2 (32-bit: XL's two new bars and headings, NOVICE),
// opt_bits.tm2 (4-bit, 10 palettes: selection bars, the prompt, silhouette, arrow, digits, SEX / MEMBERS, the
// editor's 4-bit pictures), opt_body.bin (the editor's 8-bit pictures, LINKDAT2 2032). opt_bars / opt_bits go just
// past the Options bank in texture memory (its end read by a hook in its loader); opt_body takes the place and
// palette ids of Options pictures the editor doesn't show, and the bank is loaded again after the editor.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <istream>
#include <iterator>
#include <ostream>
#include <string>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
const char* GermanFormat(const char* en);               // src/game/lang_german.cpp: the pack's line, else en
bool PackChanged(uint32_t& seen);                       // ... a pack switched since seen (seen updated)
bool KrLayout();                                       // ... 한국어 with its menus (中文: the same pack number)
uint32_t ActivePackLanguage();                          // ... the PAL pack now: 1 German, 2 French
bool LangPackInstalled(uint32_t which);
void SwitchPack(uint32_t which);                        // ... while the game runs
uint32_t ServedPack();                                  // ... the pack whose archive files are served
void LanguageRowChanged(uint32_t v);                    // ... the LANGUAGE value (the Japanese pack's pictures)
uint32_t& LanguageSetting();                            // src/game/lang_korean.cpp: the Japanese slot's pack
bool SlotSwitch(uint32_t p);                            // ... that slot's pack now (0 Japanese, 1 Korean, 2-3 中文)
uint32_t SlotPack();                                    // ... the pack in it now
bool SlotPackInstalled(uint32_t p);
bool VocalsRowWanted();                                 // src/game/voices.cpp: the VOCALS row's voice sets
uint32_t VocalsCount();
bool VocalsAvailable(uint32_t i);
uint32_t VocalsNow();
void VocalsSet(uint32_t i);
void VocalsFollowLanguage(uint32_t dub);
}
#include "common/settings_ui.h"
#include "core/input.h"
#include "core/log.h"
#include "game/xl_bodyguards.h"
#include "game/menu_mouse.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& XlMode();
bool ButtonIconsPs();   // src/game/button_icons.cpp: PlayStation button pictures chosen now
void XlStockMovies(bool on);   // src/game/xl_mode.cpp: movies from the stock folder (the gallery's Heroes' Return)
}

namespace dw3 {
bool XlMusouCleared(uint32_t ch);   // src/game/xl_musou.cpp
bool& XlNoviceProfile();            // src/game/xl_novice.cpp: the profile's Novice flag (kept in xl_items.bin)
bool XlVeryHardOptionsRow();       // ... F1 Very Hard "Pick in Options" with XL content on
bool& XlVeryHardXlProfile();       // ... the profile's VERY HARD (XL)
}
namespace dw3::xlbg {
// XL's Nanman bodies need Meng Huo's / Zhu Rong's Musou course finished (XL [0x2B02D4] / [0x2B02EC] == 10: characters
// 0x23 / 0x24's record + 0x14): Nanman Male (2) Meng Huo's, Nanman Female (3) Zhu Rong's
bool NanmanUnlocked(int body) {
    if (body == 2) return XlMusouCleared(0x23);
    if (body == 3) return XlMusouCleared(0x24);
    return true;
}
}  // namespace dw3::xlbg

void XlTitleStale();   // src/game/xl_challenge.cpp: palette ids 0x28D-0x296 used here cover its title's 0x296
void XlItemsChanged();   // src/game/xl_items.cpp: xl_items.bin to be written (the gallery's bits)
// src/game/xl_ru_nan.cpp: the gallery's XL movie through the player's path / subtitle hooks, and XL's subtitle lines
void XlGalleryMovie(uint32_t path, int first, int count);
bool XlMovieSubtitles(const char* name, int& first, int& count);

namespace dw3 {
bool GermanList(uint32_t va, const char** list, int n);   // src/game/lang_german.cpp: the German XL disc's names
}
const char* JpOfficerReading(uint32_t name);   // src/game/jp_names.cpp: his reading with 日本語, or null

namespace {
namespace xb = dw3::xlbg;
using ::kernel::CallGuest;
using ::kernel::CallGuest64;
using ::kernel::R16;
using ::kernel::R32;
using ::kernel::W32;
template <class T>
T& G(uint32_t a) {
    return ::kernel::G<T>(a);
}

// ---- the Xbox's Options ----
constexpr uint32_t kState = 0x454120, kPackets = 0x454118, kBuffer = 0x5982A0, kLists = 0x456BC0, kQuit = 0x5A0CAC;
constexpr uint32_t kScreen = 0xD0, kPrevScreen = 0xD4, kCursor = 0xD8, kPrevCursor = 0xDC, kSaved = 0xE0,
                   kFlags = 0x174, kFaces = 0xA0C, kTasks = 0x1AC0, kHelpId = 0x170, kMusicLevel = 0x28C4;
constexpr uint32_t kFrame = 0xA7690, kDecide = 0xA8600, kSaveRun = 0xA54D0, kBankLoad = 0x9BBF0, kRaise = 0x17410;
constexpr uint32_t kPads = 0x3A57C8, kRepeat = 0x439A0, kPress = 0x43A50, kSound = 0x19410, kPort = 0x456B90;
constexpr uint32_t kSaveOk = 0xBDB30, kOpeningFlag = 0x264BC2, kOfficerOpen = 0xBA300, kInterim = 0x86760;
// messages (XL's 0x1EA970 / 0x1EA9F0 / 0x1EAAA0 / 0x1EAA50 / 0x1EAA10 / 0x1EAC20 / 0x1EACE0 / 0x1EAA90 / 0x1EAA80 /
// 0x1EAA40 / 0x1EAA30 / 0x1EAC60 are the Xbox's same API)
constexpr uint32_t kMsgBox = 0x6CF10, kMsgText = 0x6CEE0, kMsgString = 0x6CDC0, kMsgChoice = 0x6CE60,
                   kMsgOk = 0x6CEC0, kMsgShow = 0x6CD80, kMsgState = 0x6CD70, kMsgAnswer = 0x6CE40,
                   kMsgAnswerClear = 0x6CE50, kMsgOkState = 0x6CEA0, kMsgOkClear = 0x6CEB0, kMsgClose = 0x6D5B0;
// drawing
constexpr uint32_t kPacket = 0xC8B60, kSprite = 0xC9460, kSend = 0xE7390, kFontSetup = 0x80030, kText = 0x7F3F0,
                   kWidth = 0x7EC90, kWraps = 0x7EBE0, kDigits = 0x8A3A0, kBankA = 0x8A120, kBankB = 0x8A150,
                   kConvert = 0xD8B50, kOfficerName = 0x7FC20, kBarBuild = 0x2A5F0, kBarPlace = 0x2A450;
constexpr uint32_t kHelpShow = 0x76270, kHelpPacket = 0x3E4C20, kHelpCount = 0x3E6C28;
// the game's data (the Xbox's tables at XL's offsets: XL 0x252E20 rank names, 0x253B50 ranks to go, 0x253B80
// officer table of 15 bytes (+2 the face), 0x2B18D0 default records)
constexpr uint32_t kRankNames = 0x237E10, kRankToGo = 0x238748, kOfficerTable = 0x238778,
                   kRecords = 0x263D48, kLiveRecords = 0x565008, kDefaultRecords = 0x2463F0, kRecordSize = 36;
// the Settings screen's data (Character Reset hidden with XL content on)
constexpr uint32_t kSprites = 0x23DB00, kScreenLists = 0x241B90, kDescriptors = 0x242F90, kItems = 0x2454F0;
// sounds (the Xbox's menu set)
constexpr uint32_t kMove = 1, kChange = 3, kBack = 4, kError = 5;
// buttons (virtual ids): directions, A or Start, B or Back, A, B, Start (Brightness's 0xA8CD4: 0x10 alone, not with
// Back's 0x20, is its Start "Default Setting"), the triggers (the Opening Edit grid's page jumps)
constexpr uint32_t kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kOk = 0x110, kCancel = 0x220, kA = 0x100, kB = 0x200,
                   kStart = 0x10, kL = 0x4000, kR = 0x8000;

constexpr int kFaceSlot = 0x1CC;   // the Options' face sprites 0x1CC-0x1E1 (0x9BA40 sends them with 0x894E0)

uint32_t M() { return R32(kState); }
uint32_t PacketOf(uint32_t id) { return R32(kPackets + 4 * (R32(kBuffer) & 1)) + id * 0xB0; }
uint64_t OptionsTex(int pic) {   // an Options picture's TEX0 (the bank loader's 0xD8410 result at +8 + pic * 8)
    return uint64_t(R32(M() + 0xC + 8 * pic)) << 32 | R32(M() + 8 + 8 * pic);
}
void Sound(X86Context& ctx, uint32_t n) { CallGuest(ctx, kSound, {n, 0x7F}); }

// ---- files and textures ----
struct Files {
    bool tried = false, ok = false;
    uint32_t bars = 0, bits = 0, body = 0, next = 0, low = 0, str = 0, port = 0, angle = 0, help[8] = {};
    std::vector<uint32_t> body_at;   // opt_body.bin's TIM2s (guest)
    uint32_t end = 0;                // the Options bank's end in texture memory (0: not seen)
    bool stale = true;               // opt_bars / opt_bits to convert again
    uint64_t bars_tex = 0, bits_tex = 0;
    int bars_h = 0;          // opt_bars' height (624: the Japanese pack's, with Moushouden's Options note at y 568)
    uint32_t words = 0;      // lang_words.tm2 (the LANGUAGE row's words: xl\runan, one for every language)
    uint64_t words_tex = 0;
    uint32_t pc = 0;         // pc_options.tm2 (the PC OPTIONS row and page: tools\xl\make_pc_options.py)
    uint64_t pc_tex = 0;
    uint64_t body_tex[10] = {};
    bool body_ok = false;
    uint32_t free_place = 0;   // texture memory past opt_bars / opt_bits / lang_words / pc_options (the name lists' picture)
    uint32_t tex_gen = 0;      // counts Textures() runs (a picture placed after them is made again)
} g;

constexpr uint32_t kBufSize = 0x20000, kLowSize = 2 * kBufSize;
constexpr uint32_t kSpriteSize = 0xA0, kLetterSize = 0xD0;
constexpr uint32_t kBitsId = 0x28D;   // opt_bits' 10 palettes: ids 0x28D-0x296 (one block each)
constexpr uint32_t kPcPalId = 0x284;  // pc_options' 3 palettes: ids 0x284-0x286 (quit_game.cpp has 0x280, the kana 0x28A)
constexpr uint32_t kBodyIds[10] = {0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x21, 0x22, 0x23, 0x24};   // Options pics 2-7, 9-12

const char* const kHelp[8] = {
    "\x1bM4Select \x1bM0Enter \x1bM1Return",                     // 0 the slot list (the Xbox's help 9)
    "\x1bM6Select \x1bM7\x1bM8Page \x1bM0Enter \x1bM1Return",   // 1 Character Reset (the Xbox's 37)
    "\x1bM5Select \x1bM0Enter \x1bM1Return",                     // 2 the body (the Xbox's 38)
    "\x1bM6Select \x1bM0Enter \x1bM1Delete \x1bM9\x1bM:End",    // 3 the keyboard (XL: X type, Triangle delete, Start)
    "\x1bM4Select \x1bM0Enter \x1bM9\x1bM:End",                 // 4 the member list
    "",
    "\x1bM6Select \x1bM0Change \x1bM3Clear \x1bM1Return",        // 6 the keyboard and mouse page's actions
    "Press a key or a mouse button",                              // 7 ... waiting for one
};
// our help lines (a pack active: its lines, formats.bin)
void HelpLines() {
    for (int i = 0; i < 8; i++) {
        if (!g.help[i]) continue;
        const char* h = dw3::GermanFormat(kHelp[i]);
        size_t n = std::min<size_t>(std::strlen(h), 63);
        std::memcpy(::kernel::HostPtr(g.help[i]), h, n);
        ::kernel::G<char>(g.help[i] + uint32_t(n)) = 0;
    }
}

void Relang();

bool Load() {
    if (g.tried) {
        static uint32_t seen = 0;
        if (g.ok && dw3::PackChanged(seen)) Relang();   // (a pack switched: its pictures and help lines)
        return g.ok;
    }
    g.tried = true;
    auto read = [](const char* name, std::vector<char>& d) {
        std::ifstream f(dw3::XlRunanFile(name), std::ios::binary);   // (German active: the pack's)
        d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    std::vector<char> bars, bits, body;
    read("opt_bars.tm2", bars), read("opt_bits.tm2", bits), read("opt_body.bin", body);
    std::vector<char> words, pc;
    {
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "lang_words.tm2", std::ios::binary);
        words.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        std::ifstream f2(app::ExeDir() / "xl" / "runan" / "pc_options.tm2", std::ios::binary);
        pc.assign(std::istreambuf_iterator<char>(f2), std::istreambuf_iterator<char>());
    }
    if (bars.size() < 64 || bits.size() < 64 || body.size() < 4 || std::memcmp(bars.data(), "TIM2", 4) ||
        std::memcmp(bits.data(), "TIM2", 4)) {
        LOGW("xl options: opt_bars.tm2 / opt_bits.tm2 / opt_body.bin missing (tools\\xl\\make_options.py), the Xbox's "
             "Options stay");
        return false;
    }
    uint32_t n = 0;
    std::memcpy(&n, body.data(), 4);
    if (n != 10 || body.size() < 4 + 8 * n) return false;
    uint32_t base = 0, size = kLowSize;
    uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + kLowSize > 0x10000000u) {
        LOGW("xl options: no low memory for the packets (%08X at %08X), the Xbox's Options stay", st, base);
        return false;
    }
    g.low = base;
    auto copy = [](const std::vector<char>& d) {
        uint32_t a = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
        if (a) std::memcpy(::kernel::HostPtr(a), d.data(), d.size());
        return a;
    };
    g.bars = copy(bars), g.bits = copy(bits), g.body = copy(body);
    g.bars_h = R16(g.bars + 0x26);
    if (words.size() >= 64 && !std::memcmp(words.data(), "TIM2", 4)) g.words = copy(words);
    else LOGW("xl options: lang_words.tm2 missing (tools\\xl\\make_lang_words.py), Settings keeps SUBTITLES");
    if (pc.size() >= 64 && !std::memcmp(pc.data(), "TIM2", 4)) g.pc = copy(pc);
    else LOGW("xl options: pc_options.tm2 missing (tools\\xl\\make_pc_options.py), Settings has no PC OPTIONS");
    g.next = mem::AllocSystem(16, 16), g.str = mem::AllocSystem(128, 16), g.port = mem::AllocSystem(16, 16);
    g.angle = mem::AllocSystem(16, 16);
    if (!g.bars || !g.bits || !g.body || !g.next || !g.str || !g.port || !g.angle) return false;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t off = 0;
        std::memcpy(&off, body.data() + 4 + 8 * i, 4);
        g.body_at.push_back(g.body + off);
    }
    for (int i = 0; i < 8; i++) g.help[i] = mem::AllocSystem(64, 16);
    HelpLines();
    g.ok = true;
    LOGI("xl options: packets at %08X", g.low);
    return true;
}

// a pack switched (src/game/lang_german.cpp): opt_bars / opt_bits / opt_body read again (the pack's when it has
// them), converted again at the next draw; our help lines in its language
void Relang() {
    auto read = [](const char* name, std::vector<char>& d) {
        std::ifstream f(dw3::XlRunanFile(name), std::ios::binary);
        d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    std::vector<char> bars, bits, body;
    read("opt_bars.tm2", bars), read("opt_bits.tm2", bits), read("opt_body.bin", body);
    uint32_t n = 0;
    if (body.size() >= 4) std::memcpy(&n, body.data(), 4);
    if (bars.size() >= 64 && bits.size() >= 64 && !std::memcmp(bars.data(), "TIM2", 4) &&
        !std::memcmp(bits.data(), "TIM2", 4) && n == 10 && body.size() >= 4 + 8 * n) {
        auto copy = [](const std::vector<char>& d) {
            uint32_t a = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
            if (a) std::memcpy(::kernel::HostPtr(a), d.data(), d.size());
            return a;
        };
        uint32_t nb = copy(bars), ni = copy(bits), nd = copy(body);
        if (nb && ni && nd) {
            g.bars = nb, g.bits = ni, g.body = nd;
            g.bars_h = R16(g.bars + 0x26);
            g.body_at.clear();
            for (uint32_t i = 0; i < n; i++) {
                uint32_t off = 0;
                std::memcpy(&off, body.data() + 4 + 8 * i, 4);
                g.body_at.push_back(g.body + off);
            }
            g.stale = true;
            g.body_ok = false;
        }
    }
    HelpLines();
    LOGI("xl options: pictures and help lines for the language now");
}

uint64_t TexOf(uint64_t t) {   // as 0xD8410(lo, hi, 2)
    return (uint64_t((uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29)) << 32) | uint32_t(t);
}

// opt_bars and opt_bits, just past the Options bank (made again whenever another screen may have used the place)
void Textures(X86Context& ctx) {
    if (!g.stale || !g.end) return;
    g.stale = false;
    uint32_t place = g.end;
    W32(g.next, 0);
    g.bars_tex = TexOf(CallGuest64(ctx, kConvert, {g.bars, place, g.next, 0x298, 0}));   // 32-bit: no palette
    place = R16(g.next);
    W32(g.next, 0);
    g.bits_tex = TexOf(CallGuest64(ctx, kConvert, {g.bits, place, g.next, kBitsId, 1}));
    if (g.words) {   // (32-bit, no palette)
        place = R16(g.next);
        W32(g.next, 0);
        g.words_tex = TexOf(CallGuest64(ctx, kConvert, {g.words, place, g.next, 0x297, 0}));
    }
    if (g.pc) {   // (4-bit, its 3 palettes)
        place = R16(g.next);
        W32(g.next, 0);
        g.pc_tex = TexOf(CallGuest64(ctx, kConvert, {g.pc, place, g.next, kPcPalId, 1}));
    }
    uint32_t end = R16(g.next);
    g.free_place = end, g.tex_gen++;
    XlTitleStale();
    static bool logged = false;
    if (!logged || end > 10944) {
        logged = true;
        if (end > 10944) LOGW("xl options: pictures at texture places %u-%u, past the faces at 10944", g.end, end);
        else LOGI("xl options: pictures at texture places %u-%u (past the Options bank)", g.end, end);
    }
}

// opt_body's 8-bit pictures for the editor: the places and palette ids of Options pictures 2-7 and 9-12, which the
// editor doesn't show (the bank is loaded again afterwards)
void BodyTextures(X86Context& ctx) {
    g.body_ok = false;
    if (g.body_at.size() != 10) return;
    uint32_t a = uint32_t(OptionsTex(2)) & 0x3FFF, a_end = uint32_t(OptionsTex(8)) & 0x3FFF;
    uint32_t b = uint32_t(OptionsTex(9)) & 0x3FFF, b_end = g.end ? g.end : b + 1000;
    bool in_b = false;
    for (int i = 0; i < 10; i++) {
        uint32_t tim = g.body_at[size_t(i)];
        uint32_t w = R16(tim + 0x24), h = R16(tim + 0x26);
        uint32_t need = (w * h / 256 + 63) & ~31u;   // 8-bit, with room for the converter's rounding
        if (!in_b && a + need > a_end) in_b = true;
        uint32_t& at = in_b ? b : a;
        W32(g.next, 0);
        g.body_tex[i] = TexOf(CallGuest64(ctx, kConvert, {tim, at, g.next, kBodyIds[i], 1}));
        at = R16(g.next);
        if (in_b && at > b_end) LOGW("xl options: the editor's picture %d ends at %u, past %u", i, at, b_end);
    }
    g.body_ok = true;
}

// ---- the packet of this frame (sent after the Options' own sprites) ----
uint32_t g_pk_used = 0;   // this frame's buffer already sent (XL's list bars, inside the sprite loop)
struct Pk {
    X86Context& ctx;
    uint32_t start, at, end;
    float scale = 1.0f;   // a transition's fade: every piece's alpha times this
    explicit Pk(X86Context& c) : ctx(c) {
        start = g.low + (R32(kBuffer) & 1) * kBufSize + g_pk_used;
        at = start + 0x10;
        end = g.low + (R32(kBuffer) & 1) * kBufSize + kBufSize - 0x1000;   // the last 4 KB: the orbs' copies (Copy)
    }
    uint32_t Take(uint32_t n) {
        if (at + n > end) return 0;
        uint32_t r = at;
        at += n;
        return r;
    }
    void Send() {
        uint32_t len = (at - start - 0x10) / 16;
        if (!len) return;
        CallGuest(ctx, kPacket, {start, len});
        CallGuest(ctx, kSend, {kLists + (R32(kBuffer) & 1) * 32, start, len + 1, 0, 0, 0});
    }
    // sent so far; what follows goes after things sent in between (the faces)
    void Restart() {
        Send();
        start = (at + 15) & ~15u;
        at = start + 0x10;
    }
    uint8_t Fade(int a) const { return uint8_t(std::clamp(int(float(a) * scale + 0.5f), 0, 255)); }
    // a picture's (u, v, w, h) over (x, y, dw x dh); colour a = 0: the sprite's own
    void Sprite(uint64_t tex, int z, int u, int v, int w, int h, int x, int y, int dw, int dh, uint8_t r = 0,
                uint8_t gg = 0, uint8_t b = 0, uint8_t a = 0) {
        if (dw <= 0 || dh <= 0 || !tex) return;
        // with 日本語 the HUD atlas's prep words (階級 / 称号 / 武勲ポイント) where the Japanese atlas has them, at their
        // widths (src/game/jp_names.cpp kPrepWords; at the US places they showed halves, the user 30 Nov)
        if (dw3::ServedPack() >= 3 && h == 16 && (v == 0xB0 || v == 0xC0)) {
            static const int kWords[][4] = {{0x1D8, 0x36, 0x1D8, 0x28}, {0x20E, 0x2A, 0x200, 0x28}, {0x238, 0x40, 0x228, 0x50}};
            for (const auto& p : kWords)
                if (u == p[0] && w == p[1]) {
                    dw = dw * p[3] / p[1];
                    u = p[2], w = p[3];
                    break;
                }
        }
        uint32_t sp = Take(kSpriteSize);
        if (!sp) return;
        CallGuest(ctx, kSprite, {sp, uint32_t(tex), uint32_t(tex >> 32), uint32_t(x), uint32_t(y), uint32_t(z),
                                 uint32_t(u), uint32_t(v), uint32_t(w), uint32_t(h), 2, 0, 1});
        G<uint16_t>(sp + 0x80) = uint16_t(x << 4), G<uint16_t>(sp + 0x82) = uint16_t(y << 4);
        G<uint16_t>(sp + 0x90) = uint16_t((x + dw) << 4), G<uint16_t>(sp + 0x92) = uint16_t((y + dh) << 4);
        bool own = !r && !gg && !b && !a;   // the sprite's own colour (0xC9460's default)
        if (own && scale < 1.0f) r = gg = b = a = 0x80, own = false;
        // an explicit colour with alpha 0 is invisible: written as such, not left at 0xC9460's opaque default (the
        // list's new rows popped in at full alpha on the Xbox fade's last frame out and first frame in, alpha 0)
        if (!own) {
            G<uint8_t>(sp + 0x70) = r, G<uint8_t>(sp + 0x71) = gg, G<uint8_t>(sp + 0x72) = b;
            G<uint8_t>(sp + 0x73) = Fade(a);
            G<float>(sp + 0x74) = 1.0f;
        }
    }
    void Grey(uint64_t tex, int z, int u, int v, int w, int h, int x, int y, int dw, int dh, uint8_t alpha) {
        Sprite(tex, z, u, v, w, h, x, y, dw, dh, 0x80, 0x80, 0x80, alpha);
    }
    // opt_bits piece with its palette k
    void Bits(int k, int z, int u, int v, int w, int h, int x, int y, int dw = 0, int dh = 0, uint8_t alpha = 0x80,
              uint8_t c = 0x80) {
        uint64_t t = g.bits_tex + (uint64_t(k) << 37);
        Sprite(t, z, u, v, w, h, x, y, dw ? dw : w, dh ? dh : h, c, c, c, alpha);
    }
    void Bars(int z, int u, int v, int w, int h, int x, int y, uint8_t alpha = 0x80) {
        Sprite(g.bars_tex, z, u, v, w, h, x, y, w, h, 0x80, 0x80, 0x80, alpha);
    }
    uint64_t BankA(uint32_t pal) { return CallGuest64(ctx, kBankA, {pal}); }
    uint64_t BankB(uint32_t pal) { return CallGuest64(ctx, kBankB, {pal}); }
    int Width(const char* s, int wrap, int scale) {
        std::memcpy(::kernel::HostPtr(g.str), s, std::min<size_t>(std::strlen(s) + 1, 127));
        G<char>(g.str + 127) = 0;
        return int(CallGuest(ctx, kWidth, {g.str, uint32_t(wrap), uint32_t(scale)}));
    }
    bool Wraps(const char* s, int wrap, int scale) {
        std::memcpy(::kernel::HostPtr(g.str), s, std::min<size_t>(std::strlen(s) + 1, 127));
        G<char>(g.str + 127) = 0;
        return CallGuest(ctx, kWraps, {g.str, uint32_t(wrap), uint32_t(scale)}) != 0;
    }
    // XL's text (0x5BE330): the menu font, (scale, line) letters, wrapping at wrap, a box tall; colour an XL font
    // colour (-1 the font's own); centre: in wrap x box
    void Text(const char* s, int x, int y, int scale, int line, int wrap, int box, int colour = -1, bool centre = false,
              uint8_t alpha = 0x80) {
        static constexpr uint8_t kRgb[10][3] = {{0x30, 0x30, 0x30}, {0x80, 0x20, 0x20}, {0x20, 0x80, 0x20},
                                                {0x20, 0x20, 0x80}, {0x60, 0x60, 0x20}, {0x60, 0x20, 0x60},
                                                {0x20, 0x60, 0x60}, {0x60, 0x60, 0x60}, {0x80, 0x40, 0x60},
                                                {0x48, 0x48, 0x48}};
        size_t len = std::min<size_t>(std::strlen(s), 63);
        if (!len) return;
        if (centre) {
            int w = Width(s, wrap, scale);
            x += (wrap - w) / 2;
            y += (box - (Wraps(s, wrap, scale) ? 2 : 1) * line) / 2;
        }
        if (at + uint32_t(len) * kLetterSize > end) return;
        std::memcpy(::kernel::HostPtr(g.str), s, len);
        G<char>(g.str + len) = 0;
        CallGuest(ctx, kFontSetup, {uint32_t(scale), uint32_t(line), uint32_t(wrap), uint32_t(box), uint32_t(x),
                                    uint32_t(y), 0x2A});
        uint32_t n = std::min<uint32_t>(CallGuest(ctx, kText, {at, 1, uint32_t(len), 0, g.str}), uint32_t(len));
        for (uint32_t i = 0; i < n; i++) {
            uint32_t c = at + i * kLetterSize;
            for (uint32_t k = 0; k < 4; k++) G<uint8_t>(c + 0x73 + k * 0x18) = Fade(alpha);
            if (colour >= 0 && colour < 10)
                for (uint32_t k : {0xA0u, 0xB8u})
                    for (uint32_t j = 0; j < 3; j++) G<uint8_t>(c + k + j) = kRgb[colour][j];
        }
        at += n * kLetterSize;
    }
    void Digits(const char* s, int x, int y, int w, int h) {
        int n = int(std::strlen(s));
        if (n <= 0 || at + uint32_t(n) * kSpriteSize > end) return;
        std::memcpy(::kernel::HostPtr(g.str), s, size_t(n) + 1);
        CallGuest(ctx, kDigits, {at, uint32_t(n), uint32_t(x), uint32_t(y), 0x2A, uint32_t(w), uint32_t(h), g.str});
        if (scale < 1.0f)
            for (int i = 0; i < n; i++) G<uint8_t>(at + uint32_t(i) * kSpriteSize + 0x73) = Fade(0x80);
        at += uint32_t(n) * kSpriteSize;
    }
    // a stat bar: bank A palette 0x18's 8 x 16 piece
    void Bar(int z, int x, int y, int w, uint8_t r, uint8_t gg, uint8_t b, uint8_t a) {
        if (w > 0) Sprite(BankA(0x18), z, 0x1A8, 0xB0, 8, 0x10, x, y, w, 8, r, gg, b, a);
    }
    void Cursor(int x, int y, int w, int h, int alpha) {   // the menus' pulsing row bar
        uint32_t sp = Take(4 * 0xB0);
        if (!sp) return;
        CallGuest(ctx, kBarBuild, {sp, uint32_t(x), uint32_t(y), 0x26, uint32_t(w), uint32_t(h), 0xA});
        CallGuest(ctx, kBarPlace, {sp, uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), 0xA, uint32_t(alpha)});
    }
};

// a copy of one of the Options' own sprite packets (11 qwords), sent as 0x9BA40 sends them; the last 4 KB of the
// frame's buffer, 16 at most
uint32_t Copy(X86Context& ctx, int n, uint32_t id) {
    if (n >= 16) return 0;
    uint32_t dst = g.low + (R32(kBuffer) & 1) * kBufSize + kBufSize - 0x1000 + uint32_t(n) * 0xB0;
    std::memcpy(::kernel::HostPtr(dst), ::kernel::HostPtr(PacketOf(id)), 0xB0);
    (void)ctx;
    return dst;
}
void SendCopy(X86Context& ctx, uint32_t pk) {
    CallGuest(ctx, kSend, {kLists + (R32(kBuffer) & 1) * 32, pk, 0xB, 0, 0, 0});
}
// a packet's corners (its sprite at +0x60), depth and alpha
void Place(uint32_t pk, int x0, int y0, int x1, int y1, int z, int alpha) {
    uint32_t s = pk + 0x60;
    G<uint16_t>(s + 0x30) = uint16_t(x0 << 4), G<uint16_t>(s + 0x32) = uint16_t(y0 << 4);
    G<uint16_t>(s + 0x40) = uint16_t(x1 << 4), G<uint16_t>(s + 0x42) = uint16_t(y1 << 4);
    G<uint32_t>(s + 0x34) = uint32_t(z), G<uint32_t>(s + 0x44) = uint32_t(z);
    if (alpha >= 0) G<uint8_t>(s + 0x23) = uint8_t(alpha);
}
// 0x9B080: a w x h (scaled by pct) sprite centred on (x, y)
void PlaceCentred(uint32_t pk, int x, int y, int size, int pct, int z, int alpha) {
    int half = (size * pct / 100) >> 1;
    Place(pk, x - half, y - half, x + half, y + half, z, alpha);
}
uint32_t Flagged(uint32_t id) { return R32(M() + kFlags + 4 * id); }

// ---- the list ----
enum Layout { kStock, kXl, kXboxPlus };   // the Xbox's 8 rows, XL's 10, the Xbox's 8 + Create Bodyguard Unit
Layout Mode() {
    if (dw3::XlMode()) return Load() ? kXl : kStock;
    if (xb::System()) return Load() ? kXboxPlus : kStock;
    return kStock;
}
int Rows(Layout l) { return l == kXl ? 10 : l == kXboxPlus ? 9 : 8; }

// XL's places as they are: the Xbox's menus draw in the same 448 lines as the PS2's (the frame's last 32 lines are
// black), so XL's rows y 122 + 42n and its ring fit the Xbox's background unchanged (a 480/448 stretch, tried on
// 12 Nov, put the list too low)
constexpr int kXlRowY = 122, kXlRowStep = 42;
// XL's ring (opt 0x5CDA50 / 0x5CDA80): each row's angle; the orbs at radius 90 around (0x146, 0xE6)
constexpr int kXlRingY = 0xE6;
constexpr float kXlRingRx = 90.0f, kXlRingRy = 90.0f;
constexpr int kXlAngleOf[10] = {0, 1, 2, 3, 4, 9, 8, 7, 6, 5};
constexpr float kXlAngle[10] = {10.47546673f, 9.95535851f, 9.43525028f, 8.91514206f, 8.39503384f,
                                7.31293011f, 6.79282141f, 6.27271318f, 5.75260544f, 5.23249722f};
// the Xbox's (0x244E80 / 0x244EA0, radius 86), with the ninth row's at the next step past Opening
constexpr int kXbAngleOf[9] = {0, 1, 2, 3, 7, 6, 5, 4, 8};
constexpr float kXbAngle[9] = {10.36725616f, 9.73893738f, 9.11061859f, 8.48230076f, 7.22566319f,
                               6.59734488f, 5.96902609f, 5.34070778f, 7.85398163f};

struct List {
    Layout drawn = kStock;
    int cursor = 0;           // the row drawn (0..9)
    uint32_t screen = 0;      // the screen the cursor draw ran for
    bool settings_xl = false; // the Settings patch applied
    bool saved = false;
    uint8_t descriptor[32] = {}, item_row4[16] = {}, list[256] = {};
    int32_t y1d = 0, y23 = 0;
} g_list;

// merged row -> the Xbox's row (-1: a new one)
int XboxRow(Layout l, int r) {
    if (l == kXl) return r < 4 ? r : r == 4 || r == 9 ? -1 : r - 1;
    return r < 8 ? r : -1;
}
// the Xbox's Settings > Character Reset row, hidden with XL content on (descriptor 0x2432A8: 6 rows -> 5, the item
// table's row 4 = Default, Default's bar and label up to row 4's place, the CR bar / label out of the list)
void SettingsPatch(bool xl) {
    if (xl == g_list.settings_xl) return;
    uint32_t desc = kDescriptors + 2 * 0x18C, row4 = kItems + (2 * 7 + 4) * 16, list = kScreenLists + 2 * 256;
    uint32_t s1d = kSprites + 0x1D * 36 + 0x14, s23 = kSprites + 0x23 * 36 + 0x14;
    if (!g_list.saved) {
        std::memcpy(g_list.descriptor, ::kernel::HostPtr(desc), 32);
        std::memcpy(g_list.item_row4, ::kernel::HostPtr(row4), 16);
        std::memcpy(g_list.list, ::kernel::HostPtr(list), 256);
        g_list.y1d = int32_t(R32(s1d)), g_list.y23 = int32_t(R32(s23));
        g_list.saved = true;
        if (R32(desc) != 6 || R32(desc + 4 * 5) != 0x1C || R32(desc + 4 * 6) != 0x1D || R32(row4 + 4) != 0xA7A40) {
            LOGW("xl options: the Settings screen isn't the expected one, its Character Reset row stays");
            g_list.settings_xl = xl;
            return;
        }
    }
    g_list.settings_xl = xl;
    if (xl) {
        W32(desc, 5);
        W32(desc + 4 * 5, 0x1D), W32(desc + 4 * 6, 0);
        std::memcpy(::kernel::HostPtr(row4), ::kernel::HostPtr(row4 + 16), 16);
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t id = R32(list + 4 * i);
            if (id == 0xFFFF) break;
            if (id == 0x1C || id == 0x22) W32(list + 4 * i, 0);   // background (listed again, harmless)
        }
        W32(s1d, uint32_t(g_list.y1d - 40)), W32(s23, uint32_t(g_list.y23 - 40));   // 340 -> 300
        if (R32(M() + kSaved + 4 * 2) > 4) W32(M() + kSaved + 4 * 2, 4);
    } else {
        std::memcpy(::kernel::HostPtr(desc), g_list.descriptor, 32);
        std::memcpy(::kernel::HostPtr(row4), g_list.item_row4, 16);
        std::memcpy(::kernel::HostPtr(list), g_list.list, 256);
        W32(s1d, uint32_t(g_list.y1d)), W32(s23, uint32_t(g_list.y23));
    }
}

// the list's Xbox rows at XL's places: their sprites' y in the sprite table (bars 5-0xE with the grey 0xB / 0xE,
// selections 0xF-0x16), so the bank's packet build, the frame's rewrite (0xA2930) and the list's tasks all use XL's
// rows (moving the packets after the fact added up on the sprites the frame doesn't rewrite: the selections and the
// grey bars drifted off, dw3 video 2)
void TablePatch(bool xl) {
    static bool saved = false, applied = false;
    static int32_t y[0x17] = {};
    if (xl == applied) return;
    static const uint8_t kRowOf[0x17] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 1, 2, 3, 4, 5, 5, 6, 7, 7,
                                         0, 1, 2, 3, 4, 5, 6, 7};
    if (!saved) {
        for (uint32_t id = 5; id < 0x17; id++) y[id] = int32_t(R32(kSprites + id * 36 + 0x14));
        saved = true;
        for (uint32_t id = 5; id < 0x17; id++)
            if (y[id] != 122 + 56 * (kRowOf[id] % 4)) {
                LOGW("xl options: the Options list's sprites aren't the expected ones, the Xbox's places stay");
                applied = xl;
                return;
            }
    }
    applied = xl;
    for (uint32_t id = 5; id < 0x17; id++) {
        int x = kRowOf[id], merged = x < 4 ? x : x + 1;
        W32(kSprites + id * 36 + 0x14, uint32_t(xl ? kXlRowY + kXlRowStep * (merged % 5) : y[id]));
    }
}

void Goto(uint32_t screen) {   // the Xbox's screen change (0xA88D4..)
    uint32_t m = M();
    W32(m + kPrevScreen, R32(m + kScreen));
    W32(m + kScreen, screen);
    W32(m + kPrevCursor, R32(m + kCursor));
    W32(m + kCursor, R32(m + kSaved + 4 * screen));
    W32(m + kSaved + 4 * R32(m + kPrevScreen), R32(m + kPrevCursor));
}

void ClearTasks() { std::memset(::kernel::HostPtr(M() + kTasks), 0, 0x100); }

bool Repeat(X86Context& ctx, uint32_t id, uint32_t port = 0) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    bool r = CallGuest(ctx, kRepeat, {id, port}) != 0;
    ctx.ecx = saved;
    return r;
}
bool Press(X86Context& ctx, uint32_t id, uint32_t port = 0) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    bool r = CallGuest(ctx, kPress, {id, port}) != 0;
    ctx.ecx = saved;
    return r;
}

bool Quit() {   // the game's leave flag (a reset), as the Options' loops test it
    if (R32(kQuit)) W32(M(), 1);
    return R32(M()) != 0;
}

void Frame(X86Context& ctx) { CallGuest(ctx, kFrame, {}); }

// the mouse on a page of ours (src/game/menu_mouse.cpp), asked once a frame
struct Mouse {
    float x = 0, y = 0;
    bool on = false, moved = false, clicked = false;   // over the picture, moved since the last frame, clicked since
    explicit Mouse(dw3::MenuHover& hover) {
        moved = hover.Moved(dw3::kMenuCentred, x, y);
        on = hover.At(dw3::kMenuCentred, x, y, clicked);
    }
    bool In(int x0, int y0, int w, int h) const {
        return on && x >= float(x0) && x < float(x0 + w) && y >= float(y0) && y < float(y0 + h);
    }
    // a cell of a grid, left to right and down, else -1
    int Cell(int x0, int y0, int w, int h, int columns, int rows) const {
        return In(x0, y0, w * columns, h * rows) ? (int(y) - y0) / h * columns + (int(x) - x0) / w : -1;
    }
};

// the help line (0x76290's work, with any string)
void Help(X86Context& ctx, uint32_t str) {
    uint32_t w = CallGuest(ctx, kWidth, {str, 0x280, 0xE});
    CallGuest(ctx, kFontSetup, {0xE, 0x15, 0x280, 0x15, 0x268 - w, 0x198, 0xFFE0});
    W32(kHelpCount, CallGuest(ctx, kText, {kHelpPacket, 0, 0x40, 0, str}));
    CallGuest(ctx, kHelpShow, {});
}
void HelpBack() { W32(M() + kHelpId, 0x30); }   // the list's own help is set again (0x9B020)

// ---- messages (XL opt 0x5C1490 / 0x5C3370 on the Xbox's message API, XL's arguments) ----
// kind: 0 OK, else a yes / no with XL's two arguments; returns 1 yes / OK, 0 no, -1 left (a reset)
int Message(X86Context& ctx, const char* text, bool ok, uint32_t a1 = 0, uint32_t a2 = 1) {
    std::string s(dw3::GermanFormat(text));   // (German active: the German XL disc's line, formats.bin)
    for (char& c : s)
        if (c == '\n') c = ' ';   // XL's line break: the box wraps by itself (the Xbox's text has none)
    std::memcpy(::kernel::HostPtr(g.str), s.c_str(), std::min<size_t>(s.size() + 1, 127));
    G<char>(g.str + 127) = 0;
    CallGuest(ctx, kMsgBox, {0x18, 0x38, 0x94, 0x32, 0x210, 0x98});
    CallGuest(ctx, kMsgText, {0x18, 0x18, 0x14, 3});
    CallGuest(ctx, kMsgString, {g.str});
    if (ok) CallGuest(ctx, kMsgOk, {0});
    else CallGuest(ctx, kMsgChoice, {0, a1, a2});
    CallGuest(ctx, kMsgShow, {0});
    int answer = 0;
    for (;;) {
        if (Quit()) return -1;
        uint32_t st = CallGuest(ctx, kMsgState, {});
        if (st == 2) {
            if (ok) {
                if (CallGuest(ctx, kMsgOkState, {}) == 2) {
                    CallGuest(ctx, kMsgOkClear, {});
                    answer = 2;
                    CallGuest(ctx, kMsgClose, {0});
                }
            } else {
                uint32_t r = CallGuest(ctx, kMsgAnswer, {});
                if (r == 2 || r == 3) {
                    CallGuest(ctx, kMsgAnswerClear, {});
                    answer = int(r);
                    CallGuest(ctx, kMsgClose, {0});
                }
            }
        } else if (st == 0) {
            break;
        }
        Frame(ctx);
    }
    return answer == 2 ? 1 : 0;
}

// the Xbox's save (Options > Save/Load > Save: 0xA54D0 with ebx 2); xl_items.bin follows the save block
void Save(X86Context& ctx) {
    uint32_t saved = ctx.ebx;
    ctx.ebx = 2;
    CallGuest(ctx, kSaveRun, {});
    ctx.ebx = saved;
}

// ---- the modal screens ----
enum Modal { kNone, kReset, kSlots, kEditor, kPc, kKeyPage };
Modal g_modal = kNone;
// Settings > PC OPTIONS (below)
struct Pk;
void DrawPc(X86Context& ctx, Pk& k);
void DrawKeys(Pk& k);
void DrawPcRow(X86Context& ctx, Pk& k);
void PcPatch(bool xl);
int PcShift();

// XL's screen changes (XL opt 0x5B45C0 / 0x5B46C0 / 0x5B47C0 start task 7, 0x5B5A40: 32 frames fading the old screen's
// sprites out and the new one's in, both drawn meanwhile; the editor's body / names change is task 13, 0x5B5590, also
// 32 frames): the screens drawn, the frame of the fade
enum Scr { kScrNone, kScrList, kScrReset, kScrSlots, kScrBody, kScrNames, kScrPc, kScrKeys };
struct Transition {
    int t = -1, n = 32;
    Scr from = kScrNone, to = kScrNone;
    bool Has(Scr x) const { return t >= 0 && (from == x || to == x); }
    float To() const { return float(t + 1) / float(n); }
    float From() const { return 1.0f - To(); }
} g_tr;

// Character Reset
constexpr int kStrip[42] = {3, 4, 5, 11, 21, 6, 7, 8, 13, 15, 16, 0, 1, 2, 10, 14, 9, 12, 17, 18, 27,
                            22, 23, 28, 29, 30, 24, 25, 31, 32, 37, 38, 19, 20, 26, 33, 34, 35, 36, 39, 40, 0x195};
constexpr int kSections[4] = {0, 4, 10, 13};   // L / R jumps (XL opt 0x5CEBB0)
constexpr int kCellX[8] = {104, 166, 228, 290, 352, 414, 476, 538}, kCellY[2] = {246, 320};
struct Reset {
    int page = 0, cell = 0;
    bool changed = false;
} g_reset;

int OfficerAt(int cell) {   // the strip's officer in a cell (0x195: none)
    int i = g_reset.page + cell % 8 + (cell / 8) * 21;
    return i < 42 ? kStrip[i] : 0x195;
}
bool OfficerOpen(X86Context& ctx, int id) { return id < 0x195 && CallGuest(ctx, kOfficerOpen, {uint32_t(id)}) != 0; }

// XL opt 0x5C35A0: the strip scrolled one column, or to the previous / next section
void Scroll(int how) {
    int& p = g_reset.page;
    if (how == -1) p = std::max(0, p - 1);
    else if (how == 1) p = std::min(13, p + 1);
    else if (how == -2) {
        for (int k = 3; k >= 0; k--)
            if (kSections[k] < p) { p = kSections[k]; return; }
    } else {
        for (int k = 0; k < 4; k++)
            if (kSections[k] > p) { p = kSections[k]; return; }
    }
}

// the officer's record reset (XL opt 0x5C3240: 24 bytes from the defaults, the Musou progress at +0x14 kept; the
// Xbox's records are 36 bytes with XL's first 0x14)
void ResetOfficer(int id) {
    for (uint32_t base : {kRecords, kLiveRecords})
        std::memcpy(::kernel::HostPtr(base + uint32_t(id) * kRecordSize),
                    ::kernel::HostPtr(kDefaultRecords + uint32_t(id) * kRecordSize), 0x14);
}

// one of XL's 32-frame fades (n frames), both screens drawn; the list's own sprites are faded in the pre-draw
void Fade(X86Context& ctx, Scr from, Scr to, int n = 32) {
    for (int t = 0; t < n; t++) {
        if (Quit()) break;
        g_tr.from = from, g_tr.to = to, g_tr.n = n, g_tr.t = t;
        Frame(ctx);
    }
    g_tr.t = -1;
    if (from == kScrList || to == kScrList) {   // the list's sprites the frame doesn't rebuild: their alpha back
        for (uint32_t b = 0; b < 2; b++) {
            uint32_t base = R32(kPackets + 4 * b);
            for (uint32_t id : {0xBu, 0xEu, 0xFu, 0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x15u, 0x16u, 0x224u, 0x225u})
                G<uint8_t>(base + id * 0xB0 + 0x83) = 0x80;
        }
    }
}

void RunReset(X86Context& ctx) {
    g_reset = Reset{};
    g_modal = kReset;
    Help(ctx, g.help[1]);
    LOGI("xl options: Character Reset");
    Fade(ctx, kScrList, kScrReset);
    dw3::MenuHover hover;
    for (;;) {
        if (Quit()) break;
        // the mouse: pointing at a face, a click on the arrows beside them (a section on, as L / R)
        const Mouse mouse(hover);
        int turn = 0;
        if (int at = mouse.Cell(kCellX[0], kCellY[0], 62, 74, 8, 2); mouse.moved && at >= 0 && at != g_reset.cell) {
            g_reset.cell = at;
            Sound(ctx, kMove);
        }
        if (g_reset.page && mouse.In(56, 242, 42, 44)) turn = -2;
        if (g_reset.page < 13 && mouse.In(602, 242, 42, 44)) turn = 2;
        if (turn) input::MenuClickTaken();
        if (!mouse.clicked) turn = 0;
        int before = g_reset.page + g_reset.cell % 8 + (g_reset.cell / 8) * 21, page = g_reset.page;
        int col = g_reset.cell % 8, row = g_reset.cell / 8;
        bool moved = false;
        if (Repeat(ctx, kUp)) {
            if (row) g_reset.cell = col, moved = true;
        } else if (Repeat(ctx, kDown)) {
            if (!row) g_reset.cell = col + 8, moved = true;
        } else if (Repeat(ctx, kLeft)) {
            if (col) g_reset.cell--;
            else Scroll(-1);
            moved = true;
        } else if (Repeat(ctx, kRight)) {
            if (col < 7) g_reset.cell++;
            else Scroll(1);
            moved = true;
        } else if (turn == -2 || Repeat(ctx, kL)) {
            Scroll(-2), moved = true;
        } else if (turn == 2 || Repeat(ctx, kR)) {
            Scroll(2), moved = true;
        } else if (Press(ctx, kOk)) {
            int id = OfficerAt(g_reset.cell);
            if (OfficerOpen(ctx, id)) {
                Sound(ctx, kChange);
                int r = Message(ctx, "Reset this officer's abilities back to their default settings?", false);
                if (r < 0) break;
                if (r > 0) {
                    ResetOfficer(id);
                    g_reset.changed = true;
                    LOGI("xl options: officer %d reset", id);
                }
                Help(ctx, g.help[1]);
            } else {
                Sound(ctx, kError);
            }
        } else if (Press(ctx, kCancel)) {
            if (!g_reset.changed) {
                Sound(ctx, kBack);
                break;
            }
            Sound(ctx, kChange);
            int r = Message(ctx, "Officer Data has been changed. Do you wish to save?", false);
            if (r < 0) break;
            if (r > 0) Save(ctx);
            else if (Message(ctx, "Without saving, this Officer Data will not be updated the next time you play.",
                             true) < 0)
                break;
            break;
        }
        if (moved) {
            int now = g_reset.page + g_reset.cell % 8 + (g_reset.cell / 8) * 21;
            if (now != before || page != g_reset.page) Sound(ctx, kMove);
        }
        Frame(ctx);
    }
    if (!Quit()) Fade(ctx, kScrReset, kScrList);
    g_modal = kNone;
    HelpBack();
}

// the face slots: k (0-16) at (x, y), 64 x 72, black when locked (XL: colour 0)
void Face(int k, int officer, int x, int y, bool open) {
    uint32_t id = uint32_t(kFaceSlot + k);
    int face = officer < 0x29 ? G<uint8_t>(kOfficerTable + uint32_t(officer) * 15 + 2) : 0;
    W32(M() + kFaces + 8 * uint32_t(k), uint32_t(face));
    W32(M() + kFaces + 8 * uint32_t(k) + 4, 0);
    uint32_t pk = PacketOf(id);
    Place(pk, x, y, x + 64, y + 72, 0x24, 0x80);
    uint8_t c = open ? 0x80 : 0;
    G<uint8_t>(pk + 0x80) = c, G<uint8_t>(pk + 0x81) = c, G<uint8_t>(pk + 0x82) = c;
}

void ResetFaces(X86Context& ctx) {   // (the pre-draw: after the frame's flags are rebuilt)
    for (int cell = 0; cell < 16; cell++) {
        int id = OfficerAt(cell);
        int i = g_reset.page + cell % 8 + (cell / 8) * 21;
        if (i >= 42 || id == 0x195) continue;
        Face(cell, id, kCellX[cell % 8], kCellY[cell / 8], OfficerOpen(ctx, id));
    }
}

// the faces (17 slots: the strip's 16 and the big one), sent by us between the strip's box and the cursor's frame: the
// game's loop sends flagged sprites before our packet, which put the box (0x21A, a pale piece at alpha 0x40) over them
void SendFaces(X86Context& ctx, float scale) {
    uint32_t list = kLists + (R32(kBuffer) & 1) * 32;
    auto send = [&](int k) {
        uint32_t pk = PacketOf(uint32_t(kFaceSlot + k));
        G<uint8_t>(pk + 0x83) = uint8_t(std::clamp(int(128.0f * scale + 0.5f), 0, 128));
        CallGuest(ctx, 0x894E0, {R32(M() + kFaces + 8 * uint32_t(k)), 0});   // its picture and palette (0x9BA40's way)
        CallGuest(ctx, kSend, {list, pk, 0xB, 0, 0, 0});
    };
    for (int cell = 0; cell < 16; cell++) {
        int i = g_reset.page + cell % 8 + (cell / 8) * 21;
        if (i < 42 && OfficerAt(cell) != 0x195) send(cell);
    }
    int idx = g_reset.page + g_reset.cell % 8 + (g_reset.cell / 8) * 21;
    if (idx != 0x29 && OfficerAt(g_reset.cell) != 0x195 && OfficerOpen(ctx, OfficerAt(g_reset.cell))) send(16);
}

void DrawResetCursor(Pk& k) {   // 0x219, the cursor's frame
    int cx = kCellX[g_reset.cell % 8], cy = kCellY[g_reset.cell / 8];
    k.Grey(OptionsTex(8), 38, 432, 88, 72, 50, cx, cy, 64, 72, 0x80);
}

void DrawReset(X86Context& ctx, Pk& k) {
    uint64_t p8 = OptionsTex(8);
    k.Bars(38, 272, 0, 224, 32, 56, 22);                                  // 0x1F7 CHARACTER RESET
    k.Bits(1, 38, 0, 110, 256, 48, 284, 16);                              // 0x1F8 Select officer to reset (256: German)
    k.Grey(p8, 36, 168, 0, 8, 8, 284, 16, 304, 48, 0x80);                 // 0x164
    k.Grey(p8, 36, 304, 96, 8, 8, 101, 244, 498, 149, 0x40);              // 0x21A
    static const int kWin[8][6] = {{40, 56, 98, 241, 8, 8},    {48, 56, 106, 241, 490, 8}, {56, 56, 596, 241, 8, 8},
                                   {40, 64, 98, 249, 8, 142},  {56, 64, 596, 249, 8, 142}, {40, 72, 98, 388, 8, 8},
                                   {48, 72, 106, 388, 490, 8}, {56, 72, 596, 388, 8, 8}};
    for (auto& w : kWin) k.Grey(p8, 38, w[0], w[1], 8, 8, w[2], w[3], w[4], w[5], 0x80);   // 0x209-0x210
    if (g_reset.page) k.Grey(p8, 38, 180, 88, 32, 32, 62, 248, 32, 32, 0x80);              // 0x21B
    if (g_reset.page < 13) k.Grey(p8, 38, 212, 88, 32, 32, 606, 248, 32, 32, 0x80);       // 0x21C
    // the selected officer (XL 0x5C3BA0): his big face, name, his data against the defaults
    int id = OfficerAt(g_reset.cell);
    int idx = g_reset.page + g_reset.cell % 8 + (g_reset.cell / 8) * 21;
    if (idx == 0x29 || !OfficerOpen(ctx, id)) return;
    k.Sprite(p8, 36, 368, 232, 8, 8, 415, 92, 184, 136, 16, 16, 32, 0x20);   // 0x223
    static const int kWin2[8][6] = {{40, 56, 402, 88, 8, 8},    {48, 56, 410, 88, 186, 8}, {56, 56, 596, 88, 8, 8},
                                    {40, 64, 402, 96, 8, 129},  {56, 64, 596, 96, 8, 129}, {40, 72, 402, 225, 8, 8},
                                    {48, 72, 410, 225, 186, 8}, {56, 72, 596, 225, 8, 8}};
    for (auto& w : kWin2) k.Grey(p8, 38, w[0], w[1], 8, 8, w[2], w[3], w[4], w[5], 0x80);   // 0x211-0x218
    uint64_t a22 = k.BankA(0x22), a23 = k.BankA(0x23);
    static const uint8_t kRgb[4][3] = {{0x23, 0x5F, 0x5F}, {0x5F, 0x32, 0x4B}, {0x5F, 0x41, 0x32}, {0x23, 0x5F, 0x37}};
    char s[16];
    for (int c = 0; c < 2; c++) {   // 0: his record, 1: the defaults
        int dx = c ? 245 : 0;
        uint32_t rec = (c ? kDefaultRecords : kRecords) + uint32_t(id) * kRecordSize;
        k.Grey(a22, 36, 320, 192, 56, 64, 165 + dx, 116, 56, 64, 0x80);   // 0x21D / 0x220 LIFE..DEFENSE
        k.Grey(a23, 36, 526, 176, 42, 16, 173 + dx, 185, 42, 16, 0x80);   // 0x21E / 0x221 CLASS
        k.Grey(a23, 36, 568, 192, 64, 16, 165 + dx, 96, 64, 16, 0x80);    // 0x21F / 0x222 POINTS
        int v[4] = {int16_t(R16(rec)), int16_t(R16(rec + 2)), G<uint8_t>(rec + 4), G<uint8_t>(rec + 5)};
        for (int i = 0; i < 4; i++) {
            int y = 120 + 16 * i;
            k.Bar(36, 221 + dx, y, 124, 0x20, 0x20, 0x20, 0x40);                       // 0x1F9.. backing
            int w = v[i] * 120 / (i < 2 ? 250 : 150);
            k.Bar(36, 221 + dx, y, w, kRgb[i][0], kRgb[i][1], kRgb[i][2], 0x60);         // 0x1FD.. fill
        }
        std::snprintf(s, sizeof s, "%5d", int(R32(rec + 0xC)));
        k.Digits(s, 165 + dx + 0x5C, 96, 0x10, 0x10);
        uint32_t rank = R32(rec + 0x10);
        if (rank != 0x2E && rank < 0x2E) {
            uint32_t name = R32(kRankNames + 4 * rank);
            if (name) {
                char t[40] = {};
                std::strncpy(t, static_cast<const char*>(::kernel::HostPtr(name)), 39);
                k.Text(t, 173 + dx, 185 + 0x10, 9, 0xE, 0x60, 0x1C, 7, true);
            }
        }
        int togo = rank < 0x30 ? G<uint8_t>(kRankToGo + rank) : 0;
        if (togo == 0x10) std::snprintf(s, sizeof s, "MAX");
        else std::snprintf(s, sizeof s, "%2d", 0x10 - togo);
        k.Digits(s, 173 + dx + 0x30, 185, 0x10, 0x10);
    }
    k.Bits(3, 34, 200, 70, 32, 32, 359, 128);                                // 0x224 the arrow
    // the officer's name (XL 0x153180 = the Xbox's 0x7FC20: its name picture, font 7, at (0x3D, 0xC2)). 日本語: as
    // Moushouden, centred under the face (0x5C + 64 / 2 = 124) with its reading in katakana above it (the user 30
    // Nov): the name picture's kanji from the cell's left + 1, 24 a kanji
    int name_x = 0x3D;
    if (const char* reading = JpOfficerReading(uint32_t(id))) {
        const uint32_t p = R32(0x237568 + 4 * (uint32_t(id) + 256));
        const int n = p ? int(std::strlen(static_cast<const char*>(::kernel::HostPtr(p))) / 2) : 0;
        if (n > 0 && n <= 5) name_x = 124 - n * 12 - 1;
        const int m = int(std::strlen(reading) / 2);
        k.Text(reading, 124 - m * 6, 0xC2 - 15, 12, 12, 0x100, 12);
    } else if (dw3::ServedPack() == 4) {   // (한국어: centred the same, no reading: the Korean disc has none)
        const uint32_t p = R32(0x237568 + 4 * (uint32_t(id) + 256));
        const int n = p ? int(std::strlen(static_cast<const char*>(::kernel::HostPtr(p))) / 2) : 0;
        if (n > 0 && n <= 5) name_x = 124 - n * 12 - 1;
    }
    uint32_t sp = k.Take(0x200);
    if (sp) {
        std::memset(::kernel::HostPtr(sp), 0, 0x200);
        CallGuest(ctx, kOfficerName, {0, uint32_t(id), 7, uint32_t(name_x), 0xC2, 0x2A, 0x80, 0x18, sp, 1});
        uint32_t used = 0;
        for (uint32_t q = 0; q < 0x200; q += 16)
            for (uint32_t j = 0; j < 16; j++)
                if (G<uint8_t>(sp + q + j)) used = q + 16;
        k.at = sp + used;
    }
}

// Create Bodyguard Unit
const char kKeys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789,.!?$&/+-=_()<> ";   // opt 0x5CEB50
const char* kBodies[4] = {"Male", "Female", "Nanman Male", "Nanman Female"};                   // 0x2533F0
[[maybe_unused]] const bool kBodiesDe = dw3::GermanList(0x2533F0, kBodies, 4);
const char* kRanks[4] = {"Private", "Sergeant", "Major", "Guard"};
[[maybe_unused]] const bool kRanksDe = dw3::GermanList(0x2533A0, kRanks, 4);
const char* kClasses[4] = {"Infantry", "Fighter", "Warrior", "Elite"};
[[maybe_unused]] const bool kClassesDe = dw3::GermanList(0x2533B0, kClasses, 4);
const char* kBgWeapons[15] = {"Iron Sword", "Long Sword", "Elder Sword", "Spear", "Dragon Spear",
                                    "Crescent Blade", "Long Pike", "Heavenly Spear", "Tiger's Chin", "Iron Bow",
                                    "Steel Bow", "Gale Bow", "Iron Crossbow", "Steel Crossbow", "Wind Crossbow"};
[[maybe_unused]] const bool kBgWeaponsDe = dw3::GermanList(0x253330, kBgWeapons, 15);
const char* kBgItems[10] = {"BG Peacock Urn", "BG Dragon Amulet", "BG Tiger Amulet", "BG Tortoise Amulet",
                                  "Huang's Bow (BG)", "BG Shell Armor", "BG Speed Scroll", "BG Wind Scroll",
                                  "BG Elixir", "BG Healing Scroll"};
[[maybe_unused]] const bool kBgItemsDe = dw3::GermanList(0x253020, kBgItems, 10);
constexpr int16_t kLifeLv[12] = {150, 160, 170, 180, 190, 200, 210, 220, 230, 240, 250, 260};
constexpr int16_t kAtkLv[12] = {40, 50, 60, 70, 80, 90, 100, 110, 115, 120, 125, 130};
constexpr uint8_t kRankLife[4] = {0, 10, 20, 30};
constexpr uint8_t kBgWeaponAttack[15] = {8, 15, 20, 7, 15, 20, 7, 15, 20, 7, 15, 20, 8, 15, 20};

struct Unit {
    int slot = 0;            // the slot list's cursor
    int in_use[2] = {4, 4};  // the slots the saved mid-game data uses (4: none)
    int screen = 0;          // the editor: 0x14 body, 0x15 names
    uint8_t w[xb::kUnitSize] = {};   // the working copy (XL 0x5D3654)
    bool open[4] = {};       // bodies open (XL 0x5D3560)
    int state = 0;           // names: 0 keyboard, 2 the member list, 3 save (XL 0x5D35F0)
    int member = -1;         // -1 the unit's name, else the member (XL 0x5D35FC)
    bool again = false;      // the names given once, editing from the list (XL 0x5D3618)
    int col = 0, row = 0;    // the keyboard (XL 0x5D3600 / 0x5D3604)
    char buf[17] = {};       // the name being typed (XL 0x5D3640)
    int len = 0;
} g_unit;

int KeyIndex() { return g_unit.col < 13 ? g_unit.col + g_unit.row * 13 : 0x4E + g_unit.row; }

// XL 0x5C2B90: a new unit
void NewUnit() {
    uint8_t* w = g_unit.w;
    std::memset(w, 0, sizeof g_unit.w);
    w[xb::kColour] = 2;
    w[xb::kBgWeapon + 0] = 0, w[xb::kBgWeapon + 1] = 3, w[xb::kBgWeapon + 2] = 6, w[xb::kBgWeapon + 3] = 9,
    w[xb::kBgWeapon + 4] = 12;
    w[xb::kBgItem] = xb::kItemEmpty;
    g_unit.open[0] = g_unit.open[1] = true;
    g_unit.open[2] = xb::NanmanUnlocked(2), g_unit.open[3] = xb::NanmanUnlocked(3);
    g_unit.state = 0, g_unit.member = -1, g_unit.again = false;
    g_unit.col = g_unit.row = 0, g_unit.len = 0;
    std::memset(g_unit.buf, 0, sizeof g_unit.buf);
}

// XL 0x5BF130's "in use": the units of the saved mid-game data (XL: its snapshot's players with XL's units); the
// Xbox's mid-game data (0x86760: Musou 4 / Free 7) keeps no unit, so the players' chosen units are taken (both: the
// data doesn't say whether player 2 played)
void InUse(X86Context& ctx) {
    g_unit.in_use[0] = g_unit.in_use[1] = 4;
    if (CallGuest(ctx, kInterim, {4}) || CallGuest(ctx, kInterim, {7})) {
        g_unit.in_use[0] = xb::D().unit_of[0] & 3;
        g_unit.in_use[1] = xb::D().unit_of[1] & 3;
    }
}

// XL 0x5C0240: a name finished
void NameDone(X86Context& ctx) {
    uint8_t* w = g_unit.w;
    auto put = [&](uint8_t* dst) {
        std::memset(dst, 0, 0x11);
        std::memcpy(dst, g_unit.buf, size_t(g_unit.len));
    };
    if (g_unit.member == -1) {
        int r = Message(ctx, "Is this Bodyguard Unit name OK?", false);
        if (r <= 0) return;   // no: typing on
        put(w + xb::kName);
        g_unit.member = 0;
    } else if (!g_unit.again) {
        put(w + 0x11 + 0x11 * g_unit.member);
        if (g_unit.member == 7) {
            int r = Message(ctx, "Are these names OK?", false);
            if (r < 0) return;
            if (r > 0) {
                g_unit.state = 3;
            } else {
                g_unit.member = 0, g_unit.again = true, g_unit.state = 2;
            }
        } else {
            g_unit.member++;
        }
    } else {
        put(w + 0x11 + 0x11 * g_unit.member);
        g_unit.state = 2;
    }
    g_unit.row = g_unit.col = 0, g_unit.len = 0;
    std::memset(g_unit.buf, 0, sizeof g_unit.buf);
}

void Type(char c) {   // XL 0x5BFAE0's X: at 12 letters the last is replaced; after the 12th the cursor goes to END
    if (g_unit.len == 12) g_unit.len--;
    g_unit.buf[g_unit.len++] = c;
    g_unit.buf[g_unit.len] = 0;
    if (g_unit.len == 12) g_unit.col = 13, g_unit.row = 5;
}

// ---- the name editor's kana page with 日本語 (the Japanese XL disc's, LINKOVL 0x5BFAC0 / 0x5BFF90 there) ----
// An 11 x 5 grid (its keyboard picture, 2032 #0: the kana in 24-wide cells from x 0 and 144, 22 rows; the last column
// 特殊漢字 英数文字 記号 空白 決定 from x 292): a kana or one of the first three opens its list (the kana's forms, then
// the kanji read so: tools/xl/port_japanese_xl.py name_lists, only those the game's font has, 16 a row). As on the PS2
// (Moushouden LINKOVL 0x5C1FB0-0x5C218C) the list of the key under the cursor always shows in a box under the
// keyboard, 6 rows; A on the key moves a pulsing cursor into it, A types the one picked, B leaves it. A name is 4 characters at most (the 4th replaced after), B deletes one,
// Start goes to 決定.
struct Kana {
    bool tried = false;
    std::vector<std::vector<uint16_t>> lists;   // 53: あ .. の 0-24, は .. ん 25-49, 特殊漢字 英数文字 記号
    std::vector<uint32_t> pics;                 // Moushouden's lists drawn (jp\name_pics.bin, guest TIM2s)
    std::vector<uint8_t> random;                // □ ランダム's names (jp\random_names.bin)
    int pic_shown = -1;                         // the list whose picture is converted
    uint32_t pic_gen = 0;
    uint64_t pic_tex = 0;
    bool open = false;
    int list = 0, col = 0, row = 0, top = 0;    // the open list, its cursor, its first row shown
} g_kana;

// 한국어: the Korean disc's Hangul page (its 2032 #0: the initials ㄱ .. ㅅ and ㅇ .. ㅎ in two rows of 7, 34 wide from
// x 34 at the picture's rows 0 and 52; 영수문자 (92 wide) 기호 공백 결정 (52) down the last column, 26 a row; its draw:
// the Korean LINKOVL's twin of Moushouden's 0x5C1CCC) and its 16 lists (the initials' syllables 0-13, 영수문자 14,
// 기호 15): (col 0-6, row 0-1) an initial, col 7 rows 0-3 the last column
bool KanaKr() { return g_kana.lists.size() == 16; }
bool KanaMode() {
    const uint32_t served = dw3::ServedPack();
    if (served != 3 && served != 4) return false;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) {   // (another pack: its own lists, names and pictures)
        g_kana.tried = g_kana.open = false;
        g_kana.lists.clear(), g_kana.pics.clear(), g_kana.random.clear();
        g_kana.pic_shown = -1;
    }
    if (!g_kana.tried) {
        g_kana.tried = true;
        std::ifstream f(dw3::XlRunanFile("name_lists.bin"), std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        uint32_t n = 0;
        if (d.size() >= 8 && !std::memcmp(d.data(), "XLNL", 4)) std::memcpy(&n, d.data() + 4, 4);
        size_t o = 8;
        for (uint32_t i = 0; i < n && (n == 53 || n == 16) && o + 4 <= d.size(); i++) {
            uint16_t rows = 0;
            std::memcpy(&rows, d.data() + o, 2);
            if (o + 4 + rows * 32u > d.size()) break;
            std::vector<uint16_t> l(rows * 16u);
            std::memcpy(l.data(), d.data() + o + 4, rows * 32u);
            g_kana.lists.push_back(std::move(l));
            o += 4 + rows * 32u;
        }
        // (the slot pack's: the Korean disc's 16, or 53 in Moushouden's layout: 中文's 注音 keys, tools/xl/zh_names.py)
        if (g_kana.lists.size() != 53u && !(served == 4 && g_kana.lists.size() == 16u)) {
            g_kana.lists.clear();
            LOGW("xl options: name_lists.bin missing or not the disc's lists: the Latin keyboard");
        }
        std::ifstream rf(dw3::XlRunanFile("random_names.bin"), std::ios::binary);
        g_kana.random.assign(std::istreambuf_iterator<char>(rf), std::istreambuf_iterator<char>());
        if (g_kana.random.size() < 40 || std::memcmp(g_kana.random.data(), "XLRN", 4)) g_kana.random.clear();
        std::ifstream pf(dw3::XlRunanFile("name_pics.bin"), std::ios::binary);
        std::vector<uint8_t> pd((std::istreambuf_iterator<char>(pf)), std::istreambuf_iterator<char>());
        uint32_t np = 0;
        if (pd.size() >= 4) std::memcpy(&np, pd.data(), 4);
        const uint32_t gp = np && np == g_kana.lists.size() && pd.size() >= 4 + 8 * np
                                ? mem::AllocSystem(uint32_t(pd.size() + 15) & ~15u, 64) : 0;
        if (gp) {
            std::memcpy(::kernel::HostPtr(gp), pd.data(), pd.size());
            for (uint32_t i = 0; i < np; i++) {
                uint32_t off = 0;
                std::memcpy(&off, pd.data() + 4 + 8 * i, 4);
                g_kana.pics.push_back(gp + off);
            }
        } else {
            LOGW("xl options: name_pics.bin missing: the name lists drawn as text");
        }
    }
    return !g_kana.lists.empty();
}
int KanaList(int c, int r) {   // the list of the key at (c, r): -1 空白, 決定 and the gaps
    if (KanaKr()) return c < 7 ? r * 7 + c : r < 2 ? 14 + r : -1;
    if (c == 10) return r < 3 ? 50 + r : -1;
    if ((c == 6 || c == 8) && (r == 2 || r == 4)) return -1;
    return 25 * (c / 5) + 5 * r + c % 5;
}
// the keyboard's 決定 and 空白 (공백) keys
void KanaToDone() {
    if (KanaKr()) g_unit.col = 7, g_unit.row = 3;
    else g_unit.col = 10, g_unit.row = 4;
}
bool KanaIsDone(int c, int r) { return KanaKr() ? c == 7 && r == 3 : c == 10 && r == 4; }
bool KanaIsSpace(int c, int r) { return KanaKr() ? c == 7 && r == 2 : c == 10 && r == 3; }
int KanaChars() {   // the name's characters (a Shift-JIS pair one)
    int n = 0;
    for (int i = 0; i < g_unit.len; i++, n++)
        if ((uint8_t(g_unit.buf[i]) >= 0x81 && uint8_t(g_unit.buf[i]) <= 0x9F) || uint8_t(g_unit.buf[i]) >= 0xE0) i++;
    return n;
}
void KanaUndo() {   // the last character off
    int last = 0;
    for (int i = 0; i < g_unit.len; i++) {
        last = i;
        if ((uint8_t(g_unit.buf[i]) >= 0x81 && uint8_t(g_unit.buf[i]) <= 0x9F) || uint8_t(g_unit.buf[i]) >= 0xE0) i++;
    }
    g_unit.len = last;
    g_unit.buf[g_unit.len] = 0;
}
void KanaType(uint16_t code) {   // XL JP 0x5C0140: at 4 characters the last is replaced; after the 4th, to 決定
    if (KanaChars() >= 4) KanaUndo();
    if (g_unit.len + 2 > 16) return;
    g_unit.buf[g_unit.len++] = char(code >> 8);
    g_unit.buf[g_unit.len++] = char(code & 0xFF);
    g_unit.buf[g_unit.len] = 0;
    if (KanaChars() == 4) KanaToDone();
}
// □ ランダム (Moushouden 0x57D210 / 0x57D410): a unit's name from the first 145 of its table, a member's from its
// body's range, not one another member has; the cursor to 決定
bool KanaRandom(X86Context& ctx) {
    if (!Press(ctx, 0x400) || g_kana.random.empty()) return false;   // (X: the PS2's square)
    const uint8_t* d = g_kana.random.data();
    auto u32 = [&](size_t at) {
        uint32_t v = 0;
        std::memcpy(&v, d + at, 4);
        return v;
    };
    const uint32_t n = u32(4);
    if (g_kana.random.size() < 40 + 4ull * n) return true;
    uint32_t first = 0, count = 145;
    if (g_unit.member >= 0) {
        const uint32_t body = g_unit.w[xb::kBody] & 3;
        first = u32(8 + 4 * body), count = u32(24 + 4 * body);
    }
    if (!count || first + count > n) return true;
    static uint32_t seed = 0x2545F491u;
    for (int tries = 0; tries < 32; tries++) {
        seed = seed * 1664525u + 1013904223u;
        const uint32_t off = u32(40 + 4 * size_t(first + (seed >> 8) % count));
        if (off >= g_kana.random.size()) return true;
        const char* name = reinterpret_cast<const char*>(d + off);
        bool taken = false;   // (another member's name)
        for (int i = 0; g_unit.member >= 0 && i < 8; i++)
            if (i != g_unit.member && !std::strncmp(reinterpret_cast<const char*>(g_unit.w + 0x11 + 0x11 * i), name, 16))
                taken = true;
        if (taken && tries < 31) continue;
        g_unit.len = int(std::min<size_t>(std::strlen(name), 16));
        std::memcpy(g_unit.buf, name, size_t(g_unit.len));
        g_unit.buf[g_unit.len] = 0;
        break;
    }
    Sound(ctx, kChange);
    g_kana.open = false;
    KanaToDone();
    return true;
}

void KanaKeyboard(X86Context& ctx) {
    int& c = g_unit.col;
    int& r = g_unit.row;
    // the mouse: pointing at a key, or at a character of the open list; a click beside them types nothing
    static dw3::MenuHover hover;
    const Mouse mouse(hover);
    if (g_kana.open) {
        const int at = mouse.Cell(214, 240, 24, 24, 16, 6), rows = int(g_kana.lists[size_t(g_kana.list)].size() / 16);
        const bool there = at >= 0 && g_kana.top + at / 16 < rows;
        if (mouse.on && !there) input::MenuClickTaken();
        if (mouse.moved && there && at != g_kana.row * 16 + g_kana.col) {
            Sound(ctx, kMove);
            g_kana.row = at / 16, g_kana.col = at % 16;
        }
    } else {
        int kc = -1, kr = -1;
        if (KanaKr()) {   // (한국어: DrawEditor's places)
            if (int at = mouse.Cell(246, 114, 34, 52, 7, 2); at >= 0) kc = at % 7, kr = at / 7;
            if (int at = mouse.Cell(500, 121, 108, 26, 1, 4); at >= 0) kc = 7, kr = at;
        } else {
            if (int at = mouse.Cell(212, 120, 24, 22, 5, 5); at >= 0) kc = at % 5, kr = at / 5;
            if (int at = mouse.Cell(356, 120, 24, 22, 5, 5); at >= 0) kc = 5 + at % 5, kr = at / 5;
            if (int at = mouse.Cell(500, 120, 100, 22, 1, 5); at >= 0) kc = 10, kr = at;
        }
        if (mouse.on && kc < 0) input::MenuClickTaken();
        if (mouse.moved && kc >= 0 && (kc != c || kr != r)) {
            Sound(ctx, kMove);
            c = kc, r = kr;
        }
    }
    if (KanaRandom(ctx)) return;
    if (g_kana.open) {   // the list
        const std::vector<uint16_t>& l = g_kana.lists[size_t(g_kana.list)];
        const int rows = int(l.size() / 16);
        if (Repeat(ctx, kUp)) {
            Sound(ctx, kMove);
            if (g_kana.row > 0) g_kana.row--;
            else if (g_kana.top > 0) g_kana.top--;
        } else if (Repeat(ctx, kDown)) {
            Sound(ctx, kMove);
            if (g_kana.row < 5 && g_kana.top + g_kana.row + 1 < rows) g_kana.row++;
            else if (g_kana.top + g_kana.row + 1 < rows) g_kana.top++;
        } else if (Repeat(ctx, kRight)) {
            Sound(ctx, kMove);
            g_kana.col = (g_kana.col + 1) % 16;
        } else if (Repeat(ctx, kLeft)) {
            Sound(ctx, kMove);
            g_kana.col = (g_kana.col + 15) % 16;
        } else if (Press(ctx, kA)) {
            uint16_t code = l[size_t((g_kana.top + g_kana.row) * 16 + g_kana.col)];
            if (code != 0x8140) {
                Sound(ctx, kChange);
                KanaType(code);
                g_kana.open = false;
            }
        } else if (Press(ctx, kB)) {
            Sound(ctx, kBack);
            g_kana.open = false;
        }
        return;
    }
    const bool kr = KanaKr();
    const int cols = kr ? 8 : 11;
    auto rows_of = [&](int col) { return kr ? (col < 7 ? 2 : 4) : 5; };
    if (c >= cols || r >= rows_of(c)) c = r = 0;   // (from the Latin keyboard's places)
    bool right = false, left = false;   // (each direction tested once a frame, as the Latin keyboard)
    const bool up = Repeat(ctx, kUp), down = !up && Repeat(ctx, kDown);
    if (!up && !down) right = Repeat(ctx, kRight), left = !right && Repeat(ctx, kLeft);
    if (up) {
        Sound(ctx, kMove);
        r = (r + rows_of(c) - 1) % rows_of(c);
    } else if (down) {
        Sound(ctx, kMove);
        r = (r + 1) % rows_of(c);
    } else if (right || left) {
        Sound(ctx, kMove);
        const int was = rows_of(c);
        c = right ? (c + 1) % cols : (c + cols - 1) % cols;
        // (한국어: the initials' two rows are the last column's rows 0 and 2)
        if (kr && was != rows_of(c)) r = was == 2 ? r * 2 : r / 2;
    } else if (Press(ctx, kA)) {
        if (KanaIsDone(c, r)) {   // 決定 / 결정
            if (g_unit.len > 0) {
                Sound(ctx, kChange);
                NameDone(ctx);
            }
        } else if (KanaIsSpace(c, r)) {   // 空白 / 공백
            Sound(ctx, kChange);
            KanaType(0x8140);
        } else if ((!kr && (c == 6 || c == 8) && (r == 2 || r == 4)) ||   // (やゆよ / わをん's gaps; a key with
                   KanaList(c, r) < 0 || g_kana.lists[size_t(KanaList(c, r))].empty()) {   // no characters: 中文's)
            Sound(ctx, kError);
        } else {
            Sound(ctx, kChange);
            g_kana.list = KanaList(c, r);
            g_kana.open = true, g_kana.col = g_kana.row = g_kana.top = 0;
        }
    } else if (Press(ctx, kB)) {
        if (g_unit.len > 0) {
            Sound(ctx, kBack);
            KanaUndo();
        }
    } else if (Press(ctx, kStart)) {
        if (g_unit.len > 0) {
            Sound(ctx, kChange);
            KanaToDone();
            NameDone(ctx);
        }
    }
}

void Keyboard(X86Context& ctx) {   // XL 0x5BFAE0
    if (KanaMode()) {   // (日本語: the Japanese XL disc's kana page)
        KanaKeyboard(ctx);
        return;
    }
    int& c = g_unit.col;
    int& r = g_unit.row;
    {   // the mouse: pointing at a key; a click beside them types nothing
        static dw3::MenuHover hover;
        const Mouse mouse(hover);
        int key = mouse.Cell(224, 120, 24, 24, 13, 6), kc = key % 13, kr = key / 13;
        if (int at = mouse.Cell(536, 216, 76, 24, 1, 2); at >= 0) key = kc = 13, kr = 4 + at;   // SPACE, END
        if (mouse.on && key < 0) input::MenuClickTaken();
        if (mouse.moved && key >= 0 && (kc != c || kr != r)) {
            Sound(ctx, kMove);
            c = kc, r = kr;
        }
    }
    if (Repeat(ctx, kUp)) {
        Sound(ctx, kMove);
        r = (c == 13 && r == 4) ? 5 : (r + 5) % 6;
    } else if (Repeat(ctx, kDown)) {
        Sound(ctx, kMove);
        r = (c == 13 && r == 5) ? 4 : (r + 1) % 6;
    } else if (Repeat(ctx, kRight)) {
        Sound(ctx, kMove);
        c = r < 4 ? (c + 1) % 13 : (c + 1) % 14;
    } else if (Repeat(ctx, kLeft)) {
        Sound(ctx, kMove);
        c = r < 4 ? (c + 12) % 13 : (c + 13) % 14;
    } else if (Press(ctx, kA)) {
        if (c == 13 && r == 5) {   // END
            if (g_unit.len > 0) {
                Sound(ctx, kChange);
                NameDone(ctx);
            }
        } else if (c == 13 && r == 4) {   // SPACE
            Sound(ctx, kChange);
            Type(' ');
        } else if (c + r * 13 < 0x4E) {
            Sound(ctx, kChange);
            Type(kKeys[c + r * 13]);
        }
    } else if (Press(ctx, kB)) {
        if (g_unit.len > 0) {
            Sound(ctx, kBack);
            g_unit.buf[--g_unit.len] = 0;
        }
    } else if (Press(ctx, kStart)) {
        if (g_unit.len > 0) {
            Sound(ctx, kChange);
            c = 13, r = 5;
            NameDone(ctx);
        }
    }
}

void MemberList(X86Context& ctx) {   // XL 0x5BFFE0
    static dw3::MenuHover hover;   // the mouse pointing at a member; a click beside them opens none
    const Mouse mouse(hover);
    const int at = mouse.Cell(0, 146, 210, 28, 1, 8);
    if (mouse.on && at < 0) input::MenuClickTaken();
    if (mouse.moved && at >= 0 && at != g_unit.member) {
        Sound(ctx, kMove);
        g_unit.member = at;
    }
    if (Repeat(ctx, kUp)) {
        Sound(ctx, kMove);
        g_unit.member = (g_unit.member + 7) % 8;
    } else if (Repeat(ctx, kDown)) {
        Sound(ctx, kMove);
        g_unit.member = (g_unit.member + 1) % 8;
    } else if (Press(ctx, kA)) {
        Sound(ctx, kChange);
        g_unit.state = 0;
    } else if (Press(ctx, kStart)) {
        Sound(ctx, kChange);
        if (Message(ctx, "Are these names OK?", false) > 0) g_unit.state = 3;
    }
}

// XL 0x5C00E0: the unit stored in its slot whatever the answer (XL copies before it saves), then saved or not
void SaveUnit(X86Context& ctx) {
    int r = Message(ctx, "Continue and save the current Bodyguard Data?", false, 0, 0);
    std::memcpy(xb::Unit(g_unit.slot), g_unit.w, xb::kUnitSize);
    for (int p = 0; p < 2; p++)
        if ((xb::D().unit_of[p] & 3) == g_unit.slot) xb::Load(p);   // the players' copies follow the new unit
    LOGI("xl options: bodyguard unit %d made (\"%s\", body %u)", g_unit.slot, reinterpret_cast<char*>(g_unit.w),
         g_unit.w[xb::kBody]);
    if (r > 0) Save(ctx);
    else if (r == 0)
        Message(ctx, "Without saving, you will be unable\nto use this Bodyguard Data the next time you play.", true);
}

void RunEditor(X86Context& ctx) {   // XL 0x5BF550
    // the slot list out, the editor's pictures in (they take the place of Options pictures the slot list shows, so
    // the two halves of XL's 32-frame fade run one after the other)
    Fade(ctx, kScrSlots, kScrNone, 16);
    NewUnit();
    BodyTextures(ctx);
    g_modal = kEditor;
    g_unit.screen = 0x14;
    Help(ctx, g.help[2]);
    Fade(ctx, kScrNone, kScrBody, 16);
    int shown_help = 2;
    dw3::MenuHover hover;
    for (;;) {
        if (Quit()) break;
        if (g_unit.screen == 0x14) {   // the body (XL 0x5BF9C0)
            uint8_t& body = g_unit.w[xb::kBody];
            // the mouse pointing at a body
            if (const Mouse mouse(hover); mouse.moved && mouse.In(73, 91, 509, 270)) {
                const int at = mouse.x < 218 ? 0 : mouse.x < 318 ? 1 : mouse.x < 460 ? 2 : 3;
                if (at != body) {
                    Sound(ctx, kMove);
                    body = uint8_t(at);
                }
            }
            if (Repeat(ctx, kLeft)) {
                Sound(ctx, kMove);
                body = uint8_t((body + 3) % 4);
            } else if (Repeat(ctx, kRight)) {
                Sound(ctx, kMove);
                body = uint8_t((body + 1) % 4);
            } else if (Press(ctx, kOk)) {
                if (g_unit.open[body & 3]) {
                    Sound(ctx, kChange);
                    Fade(ctx, kScrBody, kScrNames);   // XL task 13: the body screen out, the names in
                    g_unit.screen = 0x15;
                } else {
                    Sound(ctx, kError);
                }
            } else if (Press(ctx, kCancel)) {   // the user's addition: back to the slot list, nothing kept
                Sound(ctx, kBack);
                break;
            }
        } else {
            if (g_unit.state == 0) Keyboard(ctx);
            else if (g_unit.state == 2) MemberList(ctx);
            if (g_unit.state == 3) {
                SaveUnit(ctx);
                break;
            }
        }
        int want = g_unit.screen == 0x14 ? 2 : g_unit.state == 2 ? 4 : 3;
        if (want != shown_help) Help(ctx, g.help[want]), shown_help = want;
        Frame(ctx);
    }
    if (!Quit()) Fade(ctx, g_unit.screen == 0x14 ? kScrBody : kScrNames, kScrNone, 16);
    g_modal = kSlots;
    CallGuest(ctx, kBankLoad, {});   // the Options pictures back where the editor's were
    g.stale = true;
    Help(ctx, g.help[0]);
    if (!Quit()) Fade(ctx, kScrNone, kScrSlots, 16);
}

void RunSlots(X86Context& ctx) {   // XL 0x5BF130
    g_unit.slot = 0;
    InUse(ctx);
    g_modal = kSlots;
    Help(ctx, g.help[0]);
    LOGI("xl options: Create Bodyguard Unit (in use: %d %d)", g_unit.in_use[0], g_unit.in_use[1]);
    Fade(ctx, kScrList, kScrSlots);
    dw3::MenuHover hover;
    for (;;) {
        if (Quit()) break;
        const Mouse mouse(hover);   // the mouse pointing at a unit
        if (int at = mouse.Cell(0, 84, 192, 40, 1, 4); mouse.moved && at >= 0 && at != g_unit.slot) {
            Sound(ctx, kMove);
            g_unit.slot = at;
        }
        if (Repeat(ctx, kUp)) {
            Sound(ctx, kMove);
            g_unit.slot = (g_unit.slot + 3) & 3;
        } else if (Repeat(ctx, kDown)) {
            Sound(ctx, kMove);
            g_unit.slot = (g_unit.slot + 1) & 3;
        } else if (Press(ctx, kCancel)) {
            Sound(ctx, kBack);
            break;
        } else if (Press(ctx, kOk)) {
            Sound(ctx, kChange);
            if (g_unit.slot == g_unit.in_use[0] || g_unit.slot == g_unit.in_use[1]) {
                if (Message(ctx, "This Bodyguard Data is currently in use and cannot be changed.", true) < 0) break;
            } else {
                int r = Message(ctx, "Clears the current Bodyguard Data and makes a new file. Do you wish to continue?",
                                false);
                if (r < 0) break;
                if (r > 0) RunEditor(ctx);
                if (Quit()) break;
            }
        }
        Frame(ctx);
    }
    if (!Quit()) Fade(ctx, kScrSlots, kScrList);
    g_modal = kNone;
    HelpBack();
}

// the slot list's unit as XL's 0x1BC750 + 0x201280 (with equipment) shows it
void UnitStats(const uint8_t* u, int out[4]) {
    int bonus[4] = {};
    int type = u[xb::kWeaponType] % 5, w = u[xb::kBgWeapon + type], it = u[xb::kBgItem];
    if (w < xb::kWeapons) {
        const uint8_t* r = xb::D().weapons[w];
        if (r[0x0B] < xb::kWeapons) bonus[2] += kBgWeaponAttack[r[0x0B]];
        for (int s = 0; s < 3; s++)
            if (r[2 * s] != xb::kNoItem && r[2 * s] < 4) bonus[r[2 * s]] += r[2 * s + 1];
    }
    if (it < xb::kItems && xb::D().items[it][0] < 4) bonus[xb::D().items[it][0]] += xb::D().items[it][1];
    bonus[0] = std::min(bonus[0], 150), bonus[1] = std::min(bonus[1], 150);
    bonus[2] = std::min(bonus[2], 100), bonus[3] = std::min(bonus[3], 100);
    int life = std::min(kLifeLv[std::min<int>(u[xb::kLife], 11)] + kRankLife[u[xb::kRank] & 3], 400);
    int def = kAtkLv[std::min<int>(u[xb::kDefense], 11)];
    if (u[xb::kOrder] == 3) def = int(float(def) * 1.5f);
    int v[4] = {life, life, std::min<int>(kAtkLv[std::min<int>(u[xb::kAttack], 11)], 250), std::min(def, 250)};
    for (int i = 0; i < 4; i++) out[i] = std::min(v[i] + bonus[i], i < 2 ? 400 : 250);
}

// with 日本語 a saved bodyguard name that is still XL's default shown as the Japanese XL disc's default (formats.bin:
// Royal Guard -> 近衛隊, Ma Yun Yuan -> 馬雲緑 ...; the save keeps it, names typed by the player stay as typed)
void ShownName(char (&n)[18]) {
    if (dw3::ServedPack() < 3) return;
    const char* t = dw3::GermanFormat(n);
    if (t != n) std::strncpy(n, t, 17), n[17] = 0;
}
int KanjiCount(const char* s) {   // a name's Shift-JIS characters (0: it has none)
    int n = 0;
    bool sjis = false;
    for (const uint8_t* c = reinterpret_cast<const uint8_t*>(s); *c; c++, n++)
        if ((*c >= 0x81 && *c <= 0x9F) || (*c >= 0xE0 && *c <= 0xFC)) {
            sjis = true;
            if (!c[1]) break;
            c++;
        }
    return sjis ? n : 0;
}

void DrawSlots(X86Context& ctx, Pk& k) {   // XL opt 0x5C03E0 and screen 11's sprites
    (void)ctx;
    uint64_t p9 = OptionsTex(9);
    k.Bars(38, 272, 40, 224, 32, 56, 22);                     // 0x1BF CREATE BODYGUARD UNIT
    k.Bits(2, 36, 0, 158, 168, 200, 400, 96);                 // 0x1F3 the silhouette
    for (int i = 0; i < 4; i++) k.Grey(p9, 32, 272, 288, 192, 40, 0, 84 + 40 * i, 192, 40, 0x80);   // 0x1C1-0x1C4
    for (int i = 0; i < 8; i++) k.Bits(4, 32, 16 * i, 358, 16, 16, 272, 112 + 24 * i);              // 0x1C5-0x1CC
    // the members' red lines (both PS2 discs draw one under each member, x 260-602, fading out to the right; the
    // user's PCSX2 captures, 30 Nov: not in XL's sprite table, measured from them)
    for (int i = 0; i < 8; i++) {
        const int y = 130 + 24 * i;
        auto seg = [&](int x0, int x1, uint8_t a) {
            k.Sprite(k.BankA(0x18), 33, 0x1A8, 0xB0, 8, 0x10, x0, y, x1 - x0, 2, 0x48, 0x0E, 0x0E, a);   // (#901C1C)
        };
        seg(260, 470, 0x80);
        for (int j = 0; j < 6; j++) seg(470 + 22 * j, 492 + 22 * j, uint8_t(0x70 - 0x12 * j));
    }
    const bool ja = dw3::ServedPack() >= 3;   // (日本語: Moushouden's places, its sprite table LINKOVL 0x5866B0)
    uint64_t b8 = k.BankB(8), a22 = k.BankA(0x22), a23 = k.BankA(0x23);
    k.Bits(6, 36, 168, 174, 88, 16, 262, 88);                 // 0x1CD MEMBERS
    k.Grey(b8, 36, 128, 360, ja ? 88 : 112, 16, 424, 306, ja ? 88 : 112, 16, 0x80);   // 0x1CE WEAPON
    k.Grey(b8, 36, 128, 376, ja ? 88 : 112, 16, 424, 352, ja ? 88 : 112, 16, 0x80);   // 0x1CF ITEM
    k.Bits(5, 36, 168, 158, 40, 16, ja ? 102 : 90, 326);      // 0x1D0 SEX
    k.Grey(a23, 36, 526, 176, 42, 16, ja ? 102 : 94, 352, 42, 16, 0x80);   // 0x1D1 CLASS
    k.Grey(a23, 36, 526, 192, 42, 16, ja ? 102 : 94, 378, 42, 16, 0x80);   // 0x1D2 TITLE
    k.Grey(a23, 36, 568, 192, 64, 16, 234, 310, 64, 16, 0x80);    // 0x1D3 POINTS
    k.Grey(a22, 36, 320, 192, 56, 64, 234, 332, 56, 64, 0x80);    // 0x1D4 LIFE..DEFENSE
    // the 4 units' names (in use: XL font colour 8, else 9)
    for (int i = 0; i < 4; i++) {
        char name[18] = {};
        std::memcpy(name, xb::Unit(i) + xb::kName, 16);
        ShownName(name);
        bool used = i == g_unit.in_use[0] || i == g_unit.in_use[1];
        k.Text(name, 0x3E, 84 + 40 * i + 5, 8, 0x18, 0xC0, 0x18, used ? 8 : 9);
    }
    k.Bits(0, 32, 0, 70, 192, 40, 0, 84 + 40 * g_unit.slot);  // 0x1F4 the cursor
    // the selected unit
    const uint8_t* u = xb::Unit(g_unit.slot);
    for (int i = 0; i < 8; i++) {
        char name[18] = {};
        std::memcpy(name, u + 0x11 + 0x11 * i, 16);
        ShownName(name);
        const int n = KanjiCount(name);
        // (both discs: the name standing on its line; Moushouden: centred, 22-pixel)
        if (n) k.Text(name, 352 - n * 11, 112 + 24 * i - 4, 0x16, 0x18, 0xC0, 0x18);
        else k.Text(name, 272 + 0x20, 112 + 24 * i - 1, 0xC, 0x18, 0xC0, 0x18);
    }
    auto right = [&](const char* s, int x, int y, int lx) {   // right-aligned in 0x60 from x + lx
        if (const int n = ja ? KanjiCount(s) : 0) {   // (Moushouden: 22-pixel kanji ending at x 204; 한국어: centred
                                                      // on 182, as the user asked, 1 Dec)
            k.Text(s, dw3::ServedPack() == 4 ? 182 - 11 * n : 204 - 22 * n, y - 5, 0x16, 0x18, 0x1E0, 0x18);
            return;
        }
        bool two = k.Wraps(s, 0x60, 0xE);
        if (!two) {   // one word wider than the room right of its 42-wide label (German "Fußsoldat"): smaller
            int sc = 0xE;
            while (sc > 0xA && k.Width(s, 0x1E0, sc) > lx - 46) sc--;
            k.Text(s, x + lx - k.Width(s, 0x1E0, sc), y - 2 + (0xE - sc), sc, 0x15, 0x1E0, 0x18);
            return;
        }
        k.Text(s, x + lx - k.Width(s, 0x60, 0xE), y - 2 - (two ? 2 : 0), 0xE, two ? 0xC : 0x15, 0x60, 0x18);
    };
    right(kBodies[u[xb::kBody] & 3], 90, 326, 0x88);
    right(kRanks[u[xb::kRank] & 3], 94, 352, 0x84);
    right(kClasses[u[xb::kClass] & 3], 94, 378, 0x84);
    // the weapon and item names in 0x78: a word wider than that (German "Schildkrötenamulett") would be cut mid-word,
    // so the name is drawn smaller until its longest word fits
    auto named = [&](const char* s, int y) {
        // (日本語: a Japanese name measured at the 16-pixel kanji it is drawn in; the wrap test counts in the last
        // box's 24-pixel cells: 護衛玄武甲's five filled 0x78 exactly, a "second line", drawn half high: the user 30 Nov)
        if (dw3::ServedPack() >= 3) {
            int n = 0;
            bool sjis = false;
            for (const uint8_t* c = reinterpret_cast<const uint8_t*>(s); *c; c++, n++)
                if ((*c >= 0x81 && *c <= 0x9F) || (*c >= 0xE0 && *c <= 0xFC)) {
                    sjis = true;
                    if (!c[1]) break;
                    c++;
                }
            if (sjis) {   // (Moushouden: 22-pixel kanji, 16 when 5 don't fit)
                const int sc = n * 0x16 > 0x78 ? 0x10 : 0x16;
                k.Text(s, 424, y + (sc == 0x16 ? -3 : 0), sc, 0x18, 0x90, 0x18);   // (wrap: 24-pixel cells)
                return;
            }
        }
        int sc = 0x10;
        for (;; sc--) {
            int longest = 0;
            for (const char* p = s; *p;) {
                const char* e = std::strchr(p, ' ');
                std::string w(p, e ? size_t(e - p) : std::strlen(p));
                longest = std::max(longest, k.Width(w.c_str(), 0x1E0, sc));
                p = e ? e + 1 : p + w.size();
            }
            if (longest <= 0x78 || sc <= 0x9) break;
        }
        k.Text(s, 424, y, sc, k.Wraps(s, 0x78, sc) ? 0xC : 0x18, 0x78, 0x18);
    };
    int wid = u[xb::kBgWeapon + u[xb::kWeaponType] % 5];
    named(wid < 15 ? kBgWeapons[wid] : "", 306 + 0x12);
    int it = u[xb::kBgItem];
    named(it < 10 ? kBgItems[it] : dw3::GermanFormat("Empty"), 352 + 0x12);
    char s[16];
    uint32_t exp = 0;
    std::memcpy(&exp, u + xb::kExp, 4);
    std::snprintf(s, sizeof s, "%5d", int(std::min<uint32_t>(exp, 99999)));
    k.Digits(s, 234 + 0x5C, 310, 0x10, 0x10);
    int v[4];
    UnitStats(u, v);
    static const uint8_t kRgb[4][3] = {{0x23, 0x5F, 0x5F}, {0x5F, 0x32, 0x4B}, {0x5F, 0x41, 0x32}, {0x23, 0x5F, 0x37}};
    for (int i = 0; i < 4; i++) {
        int y = 336 + 16 * i;
        k.Bar(36, 290, y, 120, 0x20, 0x20, 0x20, 0x40);                                    // 0x1D5-0x1D8
        k.Bar(36, 290, y, v[i] * 120 / (i < 2 ? 400 : 250), kRgb[i][0], kRgb[i][1], kRgb[i][2], 0x60);   // 0x1D9-
    }
}

void DrawEditor(X86Context& ctx, Pk& k, int screen) {   // XL screens 0x13-0x15, 0x5C0EE0 / 0x5C0FE0
    uint64_t p8 = OptionsTex(8);
    k.Bars(38, 272, 40, 224, 32, 56, 22);                     // 0x1C0 CREATE BODYGUARD UNIT
    k.Grey(p8, 36, 168, 0, 8, 8, 284, 16, 304, 48, 0x80);     // 0x1BE
    if (!g.body_ok) return;
    auto pic = [&](int n, int z, int u, int v, int w, int h, int x, int y, uint8_t c = 0x80, uint8_t a = 0x80) {
        k.Sprite(g.body_tex[n], z, u, v, w, h, x, y, w, h, c, c, c, a);
    };
    auto prompt = [&](int v, int y) { k.Bits(9, 36, 0, 374 + v, 256, 24, 284, y); };   // 2032 #3 rows
    static const int kBody[4][4] = {{73, 113, 176, 192}, {218, 159, 96, 208}, {322, 91, 160, 208}, {454, 126, 128, 232}};
    if (screen == 0x14) {
        prompt(0, 16);                                        // 0x28A Select gender of new bodyguard unit.
        int body = g_unit.w[xb::kBody] & 3;
        for (int i = 0; i < 4; i++) {
            const int* b = kBody[i];
            if (i == body && g_unit.open[i]) pic(2 + i, 32, 0, 0, b[2], b[3], b[0], b[1]);            // 0x282+ (2032 #5-#8)
            else if (i == body) pic(6 + i, 32, 0, 0, b[2], b[3], b[0], b[1]);                         // 0x286+ (#9-#12)
            // the others dark (XL 0x5BE7B0(alpha 0x10, 0x10, 0x10, 0x40): on the PS2 their alpha has no effect, they
            // show solid and dark; here alpha 0x10 made them vanish)
            else k.Sprite(g.body_tex[6 + i], 32, 0, 0, b[2], b[3], b[0], b[1], b[2], b[3], 0x10, 0x10, 0x40, 0x80);
        }
        return;
    }
    // names (日本語: Moushouden's places, its sprite table LINKOVL 0x5866B0 and the editor's code 0x5C1C80-0x5C218C)
    const bool ja = KanaMode();
    const int ww = ja ? 186 : 206;   // (Moushouden's window is 20 narrower)
    const int kWin[6][6] = {{72, 56, 0, 116, ww, 4}, {72, 56, 0, 146, ww, 4}, {72, 56, 0, 374, ww, 4},
                            {80, 56, ww, 116, 4, 4}, {80, 64, ww, 120, 4, 252}, {80, 72, ww, 372, 4, 4}};
    for (auto& w : kWin) k.Grey(p8, 32, w[0], w[1], 8, 8, w[2], w[3], w[4], w[5], 0x80);   // 0x1E5-0x1EA
    char name[18] = {};
    std::memcpy(name, g_unit.w + xb::kName, 16);
    k.Text(name, 0x44, 116 + 4, 8, 0x18, 0x7D, 0x18);
    for (int i = 0; i < 8; i++) {
        std::memcpy(name, g_unit.w + 0x11 + 0x11 * i, 16);
        k.Text(name, 0x54, 146 + 0x1C * i + 3, 8, 0x18, 0xC0, 0x18);
        // 0x1EB-0x1F2 (XL 0x5BE7B0: a named member bright, the one being named yellow)
        uint64_t t = g.bits_tex + (uint64_t(4) << 37);
        if (i == g_unit.member && g_unit.member >= 0)
            k.Sprite(t, 32, 16 * i, 358, 16, 16, 64, 152 + 28 * i, 16, 16, 0xA0, 0xA0, 0x20, 0x80);
        else
            k.Bits(4, 32, 16 * i, 358, 16, 16, 64, 152 + 28 * i, 0, 0, 0x80, g_unit.w[0x11 + 0x11 * i] ? 0x80 : 0x20);
    }
    // the prompt (XL's sprites 0x28B-0x297 by the state). 日本語: Moushouden's picture has a row a line (24 high):
    // 0 新規作成する護衛部隊の 24 性別を決定してください。 48 部隊名を入力してください。 72 1人目は隊長になります。
    // 96 護衛兵名を入力してください。 120 人目の 144 修正したい護衛兵名を 168 一覧から選択してください。 192 入力して
    // ください。 216 the digits 2-8; two rows a prompt, as the user's PCSX2 captures show them
    if (ja) {
        if (g_unit.again) prompt(144, 16), prompt(g_unit.state < 2 ? 192 : 168, 40);
        else if (g_unit.member == -1) prompt(0, 16), prompt(48, 40);
        else if (g_unit.member == 0) prompt(72, 16), prompt(96, 40);
        else {
            prompt(120, 16), prompt(96, 40);
            k.Bits(9, 36, 24 * (g_unit.member - 1), 374 + 216, 24, 24, 284, 16);   // its number before 人目の
        }
    } else if (!g_unit.again) {
        if (g_unit.member == -1) prompt(48, 16);              // Select unit name.
        else if (g_unit.member == 0) prompt(72, 16), prompt(96, 40);   // Input name of 1st bodyguard (leader...)
        else {
            prompt(120, 16);                                  // Input name of bodyguard #
            k.Bits(9, 36, 24 * (g_unit.member - 1), 374 + 216, 18, 24, 472, 14);   // 0x291+ its number
        }
    } else {
        prompt(g_unit.state < 2 ? 168 : 144, 16);             // Input new bodyguard name. / Select ... to edit.
    }
    if (g_unit.member >= 0 && (g_unit.again || g_unit.member >= 0)) {   // the member being named: an underline
        int y = 0xAC + g_unit.member * 28;
        k.Sprite(k.BankA(0x18), 0x26, 0x1A8, 0xB0, 8, 0x10, 0x40, y, ja ? 0x78 : 0x8C, 2, 0x80, 0xA0, 0xA0, 0x20);
    }
    // 日本語: Moushouden's kana page: the keyboard (its picture 384 x 220: the keys, then the same lit) at (212, 120),
    // the list of the key under the cursor in a box under it, the name in its own box
    if (ja) {
        pic(0, 32, 0, 0, 384, 110, 212, 120);
        const int kc = std::min(g_unit.col, 10), kr = std::min(g_unit.row, 4);
        if (g_unit.state < 2) {
            // the key lit (kept lit while its list is open): the kana 24 wide (the second block from 144), the last
            // column 特殊漢字 / 英数文字 96 wide from 288, 記号 and 決定 48 from 336, 空白 48 from 288 (0x5C1CCC)
            int u = kc < 5 ? 24 * kc : 144 + 24 * (kc - 5), w = 24;
            if (kc == 10) u = (kr == 2 || kr == 4) ? 336 : 288, w = kr < 2 ? 96 : 48;
            if (KanaKr()) {   // (한국어: an initial 34 x 26 at row 0 / 52; the last column 26 a row, from 2)
                const int c7 = std::min(g_unit.col, 7), r7 = std::min(g_unit.row, c7 < 7 ? 1 : 3);
                const int v = c7 < 7 ? 52 * r7 : 26 * r7 + 2;
                u = c7 < 7 ? 34 + 34 * c7 : (r7 == 1 || r7 == 3) ? 330 : 294;
                w = c7 < 7 ? 34 : r7 == 0 ? 92 : 52;
                pic(0, 0x24, u, 110 + v, w, 26, 212 + u, 120 + v);
            } else
            pic(0, 0x24, u, 110 + 22 * kr, w, 22, 212 + u, 120 + 22 * kr);
            // the list's box: sprites 0x1DD-0x1E4, Options picture 8's frame pieces, (204, 232)-(630, 390)
            static const int kBox[8][6] = {{40, 56, 204, 232, 8, 8}, {48, 56, 212, 232, 410, 8}, {56, 56, 622, 232, 8, 8},
                                           {40, 64, 204, 240, 8, 142}, {56, 64, 622, 240, 8, 142},
                                           {40, 72, 204, 382, 8, 8}, {48, 72, 212, 382, 410, 8}, {56, 72, 622, 382, 8, 8}};
            for (auto& b : kBox) k.Grey(p8, 0x27, b[0], b[1], 8, 8, b[2], b[3], b[4], b[5], 0x80);
            const int list = g_kana.open ? g_kana.list : KanaList(kc, kr);
            if (list >= 0) {
                const std::vector<uint16_t>& l = g_kana.lists[size_t(list)];
                const int rows = int(l.size() / 16), top = g_kana.open ? g_kana.top : 0;
                // Moushouden's picture of the list (0x5C1FB0: 384 wide, its rows from top, 6 shown at (214, 240)),
                // converted past the Options' own pictures when another list shows or they were made again
                if (!g_kana.pics.empty() && g.free_place) {
                    if (g_kana.pic_shown != list || g_kana.pic_gen != g.tex_gen) {
                        W32(g.next, 0);
                        g_kana.pic_tex = TexOf(CallGuest64(ctx, kConvert, {g_kana.pics[size_t(list)], g.free_place, g.next,
                                                                           0x28A, 1}));   // (a palette id no screen uses)
                        g_kana.pic_shown = list, g_kana.pic_gen = g.tex_gen;
                    }
                    const int h = std::min(rows - top, 6) * 24;
                    k.Sprite(g_kana.pic_tex, 0x26, 0, top * 24, 384, h, 214, 240, 384, h, 0x80, 0x80, 0x80, 0x80);
                } else
                for (int r = 0; r < 6; r++)   // 6 rows of 16 in 24-pixel cells from (214, 240) (0x5C1FB0)
                    for (int c = 0; c < 16; c++) {
                        size_t i = size_t((top + r) * 16 + c);
                        if (i >= l.size() || l[i] == 0x8140) continue;
                        const char ch[3] = {char(l[i] >> 8), char(l[i] & 0xFF), 0};
                        k.Text(ch, 214 + 24 * c + 1, 240 + 24 * r, 0x16, 0x18, 0x18, 0x18);
                    }
                // the arrows when there are more rows above / below (sprites 0x1F5 / 0x1F6: Options picture 8)
                if (top > 0) k.Grey(p8, 0x26, 90, 56, 20, 14, 600, 238, 20, 14, 0x80);
                if (top + 6 < rows) k.Grey(p8, 0x26, 90, 72, 20, 14, 600, 372, 20, 14, 0x80);
            }
            if (g_kana.open) {   // the cursor: 2032 #1 (40 x 40) round the cell at (206 + 24c, 232 + 24r), pulsing
                static int pulse = 0;
                pulse = (pulse + 2) & 0xFF;
                const uint8_t a = uint8_t(0x40 + (pulse < 0x80 ? pulse : 0x100 - pulse) / 2);
                k.Bits(7, 0x25, 168, 190, 40, 40, 206 + 24 * g_kana.col, 232 + 24 * g_kana.row, 0, 0, a);
            }
            // the name box (2032 #4, 98 x 29 of it) at (356, 78), the name in 22-pixel kanji, the text cursor under
            // the next character
            pic(1, 32, 0, 0, 98, 29, 356, 78);
            k.Text(g_unit.buf, 358, 0x50, 0x16, 0x18, 0xA0, 0x18);
            k.Bits(8, 0x26, 208, 190, 12, 3, 358 + std::min(KanaChars(), 3) * 22, 0x68, 22, 3);
        }
        return;
    }
    // the keyboard (0x27C), its cursor (0x27D: the key from the picture's lower half), the name box and text
    pic(0, 32, 0, 0, 384, 144, 224, 120);
    if (g_unit.state < 2) {
        int t = g_unit.col * 24 + (KeyIndex() < 0x4E ? 0 : 4), w = KeyIndex() < 0x4E ? 0x18 : 0x44;
        pic(0, 0x24, t, g_unit.row * 24 + 0x90, w, 0x18, t + 0xE0, g_unit.row * 24 + 0x78);
        pic(1, 32, 0, 0, 148, 26, 344, 80);                   // 0x280 the name box (2032 #4)
        k.Text(g_unit.buf, 0x159, 0x51, 0xC, 0x18, 0xA8, 0x18);
        int at = std::min(g_unit.len, 11);
        k.Bits(8, 0x26, 208, 190, 12, 3, 0x159 + at * 12, 0x68);   // 0x281 the text cursor (2032 #2)
    }
}

int g_hl = -1;   // the list's new row under the cursor (its selection bar drawn here)

// the Xbox's list sprites (bars 5-0xE, selections 0xF-0x16) as this frame shows them (its slide, fade and pulse),
// taken just before its sprite loop: with XL content on they are kept out of the loop and XL's bars drawn in their
// place (DrawXlList), at the same point of the loop, so the ring's orbs still go over them
struct ListSprite {
    uint32_t flag = 0;
    int x = 0, y = 0;
    uint8_t c = 0x80, a = 0;
};
ListSprite g_ls[0x17];
bool g_ls_hidden = false;
const ListSprite& Ls(uint32_t id) {
    static ListSprite s;
    if (g_ls_hidden) return g_ls[id];
    s.flag = Flagged(id);
    uint32_t p = PacketOf(id) + 0x60;
    s.x = int16_t(G<uint16_t>(p + 0x30)) >> 4, s.y = int16_t(G<uint16_t>(p + 0x32)) >> 4;
    s.c = G<uint8_t>(p + 0x20), s.a = G<uint8_t>(p + 0x23);
    return s;
}

// the list's two new rows (and their selection bar), placed by their neighbours' packets (the Xbox's bars as the
// list shows them this frame: its slide and fade)
void DrawListRows(X86Context& ctx, Pk& k, Layout l) {
    struct Row {
        int row, neighbour_a, neighbour_b, dy, u, v, hl_v, hl_dx;
    };
    Row rows[2];
    int n = 0;
    if (l == kXl) {
        rows[n++] = {4, 8, 8, kXlRowStep, 0, 0, 0, 0};          // under BRIGHTNESS (sprite 8)
        rows[n++] = {9, 0xD, 0xE, kXlRowStep, 0, 40, 35, 8};    // under OPENING (0xD, grey 0xE)
    } else {
        rows[n++] = {8, 0xD, 0xE, 56, 0, 40, 35, 8};
    }
    for (int i = 0; i < n; i++) {
        const Row& r = rows[i];
        uint32_t id = Ls(uint32_t(r.neighbour_a)).flag ? uint32_t(r.neighbour_a) : uint32_t(r.neighbour_b);
        const ListSprite& n = Ls(id);
        if (!n.flag) continue;
        int x = n.x, y = n.y + r.dy;
        uint8_t alpha = n.a;
        if (!alpha) continue;   // the fade's first frame in / last frame out (0xA4E10: base * t / 32)
        k.Bars(32, r.u, r.v, 272, 40, x, y, alpha);
        if (g_hl == r.row) {
            // pulsing as the Xbox's rows' selections do: the pulse task (0x9DF10) runs on sprite 0x17 for a new row
            // (Dw3XlOptPulseRow: XboxCursor 8), a sprite the list doesn't draw; its colour and alpha, faded with the
            // list
            const uint32_t p = PacketOf(0x17) + 0x60;
            const uint8_t pc = G<uint8_t>(p + 0x20), pa = G<uint8_t>(p + 0x23);
            const uint8_t a = pa ? uint8_t(pa * alpha / 0x80) : alpha;
            k.Bits(0, 32, 0, r.hl_v, 256, 35, x + (r.row == 4 ? 0 : 8), y, 0, 0, a, pc ? pc : 0x80);
        }
    }
    (void)ctx;
}

// a row's place on the ring (XL's or the Xbox's)
void RingAt(bool xl, float a, int& ox, int& oy) {
    if (xl) {
        ox = 0x146 + int(kXlRingRx * std::cos(a));
        oy = kXlRingY + int(kXlRingRy * std::sin(a));
    } else {
        ox = 0x146 + int(86.0f * std::cos(a));
        oy = 0xE6 + int(86.0f * std::sin(a));
    }
}

// XL's bars for the Xbox's 8 rows (opt_bars (0, 128 + 40k), tools/xl/make_options.py: XL's pictures with the Xbox's
// Controller S and SAVE icons) and XL's selection bars (opt_bits (0, 614 + 35n)), where the Xbox's would be
void DrawXlList(X86Context& ctx, Pk& k) {
    static constexpr uint8_t kBar[8] = {5, 6, 7, 8, 9, 0xA, 0xC, 0xD};     // the Xbox's bar per row
    static constexpr uint8_t kGrey[8] = {0, 0, 0, 0, 0, 0xB, 0, 0xE};      // ... greyed (Save/Load, Opening)
    static constexpr uint8_t kPic[8] = {0, 1, 2, 3, 4, 5, 6, 7};          // XL's bar (1: 10 with PlayStation icons)
    static constexpr uint8_t kPicGrey[8] = {0, 0, 0, 0, 0, 9, 0, 8};
    for (int x = 0; x < 8; x++) {
        bool grey = !Ls(kBar[x]).flag && kGrey[x] && Ls(kGrey[x]).flag;
        const ListSprite& b = Ls(grey ? kGrey[x] : kBar[x]);
        if (!b.flag || !b.a) continue;
        int pic = grey ? kPicGrey[x] : x == 1 && dw3::ButtonIconsPs() ? 10 : kPic[x];
        k.Bars(32, 0, 128 + 40 * pic, 272, 40, b.x, b.y, b.a);
        const ListSprite& h = Ls(uint32_t(0xF + x));
        if (h.flag && h.a) k.Bits(0, 32, 0, 614 + 35 * x, 256, 35, b.x + (x < 4 ? 0 : 8), b.y, 0, 0, h.a, h.c);
    }
    DrawListRows(ctx, k, kXl);
}

int g_orbs = 0;   // the ring's extra orbs to send (their packets copied at 0x9BB67)
int g_orb_x[2], g_orb_y[2];
}  // namespace

// ---- the Movie Gallery (Options > Gallery > Movies, the Xbox's screen 17: input 0xAA290, draw 0x9D6F0, play
// 0xA9490) with XL's Xtreme / Original switch (XL opt 0x5B1CA0 input, 0x5B8F30 draw, 0x5AB360 play; research in the
// side-session notes options_fade_gallery.md). XL content on only: XL's movies come with it.
// - Original: the Xbox's own 23 entries, its code untouched (XL's Original set is the same 22 DW3 movies; the Xbox
//   adds "Extra movie", OP2). Heroes' Return plays the stock OPENING.XMV (the overlay serves XL's opening under that
//   name), as XL's Original entry 1 plays DW3's MOVIE\OPENING.
// - Xtreme: XL's 28 entries (XL opt 0x5C5090[22..49] titles, ELF 0x256290 ids 24-51), drawn and run here: the same
//   strip, cursor, arrows, title box, NEW and preview as the Xbox's (whose pieces are XL's own: the two games share
//   this screen), XL's previews (LINKDAT2 2031 entries 22-49, xl\runan\gallery_prev.bin), the numbers 24-25 from the
//   Xbox's picture 7 and 26-28 from XL's (opt_bars.tm2). Unlocked / watched bits as XL's 0x2B1898 / 0x2B189C (entry 1
//   unlocked and watched from the start), kept in xl_items.bin; a movie played anywhere unlocks its entry (XL
//   0x1577A0; src/game/xl_ru_nan.cpp's stage movies).
// - LT / RT (XL: L1 / R1, both the same) flip the set, each set keeping its own place (XL swaps +0x2B6C / +0x2B70
//   with +0x2B7C / +0x2B80), sound 3. Each visit to the Options starts on Xtreme, entry 1 (XL opt 0x5BC9DC).
// - The help line (the Xbox's help 35, only this screen's) gets XL's "Xtreme/Original" item.
namespace {
constexpr uint32_t kGalTop = 0x2964, kGalCur = 0x2968, kGalIdx = 0x296C, kGalScreen = 0x11;
constexpr uint32_t kMovieOpen = 0x264BC4, kMovieSeen = 0x264BC8, kMovieAll = 0x264BCC, kLockedTitle = 0x23DA94;
constexpr uint32_t kGalPlay = 0xA9490, kArrowAnim = 0x9E6C0, kTitleText = 0x9B550, kHelpStrings = 0x221610,
                   kUpload = 0x5A0D00, kUploadPixels = 0xEBFC0, kUploadClut = 0xEC0C0, kPlaceOf = 0xD8340,
                   kClutOf = 0xD8380;
constexpr uint32_t kGalHelp = 35;               // "Select Play Return", screen 17 only (0x2450A0)
constexpr uint32_t kSlot0 = 0x184, kNumber0 = 0x18D, kArrowL = 0x18B, kArrowR = 0x18C, kTitleBox = 0x9D,
                   kNew = 0x9F, kGalCursor = 0x1BF, kPreview = 0x1CB;
constexpr int kXtremeCount = 28, kXtremeTop = 21, kStockNumbers = 23;
// the Xbox entries whose movies carry XL's through the player (0x98B10; the path and subtitles replaced by
// src/game/xl_ru_nan.cpp): S00 (id 3: subtitles loaded) and OP2 (id 24: none)
constexpr uint32_t kSubsCarrier = 1, kPlainCarrier = 22;

struct XtremeMovie {
    const char* file;    // XL MOVIE4 (MOVIE2 for the opening and EDMO_ETC); xl\runan\movie\<file>.XMV
    const char* title;   // XL opt 0x5CF8F0
};
constexpr XtremeMovie kXtreme[kXtremeCount] = {
    {"OPENING", " 1  Xtreme Legends"},      {"M00_00", " 2  The Revolution Begins"},
    {"M00_01", " 3  End of the Journey"},   {"M01_00", " 4  Lu Bu Heads to Battle"},
    {"M01_02", " 5  Uninvited Guests"},     {"M05_00", " 6  Cao Cao Must Die"},
    {"M05_01", " 7  Old Friends"},          {"M07_00", " 8  War and Humanity"},
    {"M07_01", " 9  The Great Clash"},      {"M07_02", "10  Desperate Retreat"},
    {"M07_03", "11  Battle of Justice"},    {"M08_00", "12  The Final Battle"},
    {"M08_01", "13  Moonlit Retreat"},      {"M08_02", "14  A New Enemy"},
    {"M11_00", "15  Enter Sun Ce"},         {"M11_01", "16  A Battle Among Men"},
    {"M11_02", "17  The Way Home"},         {"M14_00", "18  Intent & Ambition"},
    {"M14_01", "19  Escape to Freedom"},    {"M14_02", "20  A Hunch"},
    {"M15_00", "21  The Final Trial"},      {"M15_01", "22  A Cure for Boredom"},
    {"M18_00", "23  Lu Bu Bids Farewell"},  {"M18_01", "24  The Happy Couple"},
    {"M18_02", "25  A Challenge"},          {"M19_00", "26  Impatience"},
    {"M19_01", "27  Call to Arms"},         {"EDMO_ETC", "28  Legends of Heroes"},
};

struct Gallery {
    bool tried = false, ok = false;
    uint32_t tim[kXtremeCount] = {};   // XL's previews (gallery_prev.bin, guest)
    // the Xbox's upload packets of entry 22 (OP2) carry the Xtreme preview shown: built: the Xtreme entry they hold
    // (-1 the Xbox's own, as 0x9B8A0 made them); op2: a copy of OP2's TIM2 to put them back
    int built = -1;
    uint32_t op2 = 0;
    uint32_t title[kXtremeCount] = {}, path[kXtremeCount] = {};     // guest strings
    uint32_t help = 0, help_stock = 0;
    int set = 0;                       // 0 Original (the Xbox's), 1 Xtreme
    uint32_t other_top = 0, other_cur = 0;   // the other set's place
    bool drawn = false, preview = false, back = false;
    uint32_t top = 0;
    uint32_t open = 1, seen = 1;       // XL 0x2B1898 / 0x2B189C
} g_gal;

uint32_t GuestString(const std::string& s) {
    uint32_t a = mem::AllocSystem(uint32_t(s.size() + 16) & ~15u, 16);
    if (a) std::memcpy(::kernel::HostPtr(a), s.c_str(), s.size() + 1);
    return a;
}

// gallery_prev.bin and the strings (the upload packets are built at the first draw)
bool GalReady() {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) g_gal.tried = false, g_gal.built = -1;   // (a pack switched: titles, help)
    if (g_gal.tried) return g_gal.ok;
    g_gal.tried = true;
    if (!Load()) return false;
    std::ifstream f(dw3::XlRunanFile("gallery_prev.bin"), std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t n = 0;
    if (d.size() >= 4) std::memcpy(&n, d.data(), 4);
    if (n != kXtremeCount || d.size() < 4 + 8 * n) {
        LOGW("xl options: gallery_prev.bin missing (tools\\xl\\make_options.py), the Movie Gallery stays the Xbox's");
        return false;
    }
    uint32_t data = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
    if (!data) return false;
    std::memcpy(::kernel::HostPtr(data), d.data(), d.size());
    for (uint32_t i = 0; i < n; i++) {
        uint32_t off = 0, size = 0;
        std::memcpy(&off, d.data() + 4 + 8 * i, 4);
        std::memcpy(&size, d.data() + 8 + 8 * i, 4);
        if (size != 58688 || off + size > d.size()) return false;
        g_gal.tim[i] = data + off;
        g_gal.title[i] = GuestString(dw3::GermanFormat(kXtreme[i].title));   // (German active: the German XL disc's)
        g_gal.path[i] = GuestString(std::string("d:\\media\\movie\\") + kXtreme[i].file + ".XMV");
    }
    g_gal.help = GuestString(dw3::GermanFormat("\x1bM5Select \x1bM7\x1bM8Xtreme/Original \x1bM0Play \x1bM1Return"));
    g_gal.ok = g_gal.help != 0;
    return g_gal.ok;
}

// the previews' upload packets. 0x9B8A0 builds the Xbox's 23 pairs at the Options' start (0x9C57F) and after its
// reloads, through the texture manager at 0x5A0D00 (0xEBFC0 the 288 x 200 8-bit pixels to texture place 0xD8340(0),
// 0xEC0C0 the 16 x 16 CLUT to 0xD8380(0)), which copies the data into slots of its own: there is no room for XL's 28
// more (the first build made 56 more and the next gallery frame crashed in the packet send, dw3_073.log). So the
// Xtreme preview shown is built into OP2's pair (entry 22), freed (0xEC1D0) and built again when the entry changes,
// and OP2's own put back for the Original set; 0x9B9B0 frees the pair with the others as usual
constexpr uint32_t kBorrowed = 22, kFreeUpload = 0xEC1D0, kPrevPixels = 0x2970, kPrevClut = 0x29CC;
void GalBuild(X86Context& ctx, int entry) {   // entry: XL's Xtreme entry, -1 OP2's own
    if (g_gal.built == entry) return;
    uint32_t m = M(), pp = R32(m + kPrevPixels + 4 * kBorrowed), cp = R32(m + kPrevClut + 4 * kBorrowed);
    uint32_t tim = entry < 0 ? g_gal.op2 : g_gal.tim[entry];
    if (!pp || !cp || !tim) return;
    uint32_t place = CallGuest(ctx, kPlaceOf, {0}) & 0xFFFF, clut = CallGuest(ctx, kClutOf, {0});
    uint32_t saved = ctx.ecx;
    for (uint32_t pk : {pp, cp}) {
        ctx.ecx = kUpload;
        CallGuest(ctx, kFreeUpload, {pk});
    }
    ctx.ecx = kUpload;
    CallGuest(ctx, kUploadPixels, {pp, place, 0x13, 0x120, 0xC8, tim + 0x40});
    ctx.ecx = kUpload;
    CallGuest(ctx, kUploadClut, {cp, clut, 0, 0x10, 0x10, tim + 0x40 + 0xE100});
    ctx.ecx = saved;
    g_gal.built = entry;
}

bool Xtreme() { return Mode() == kXl && GalReady(); }

// help 35 (this screen's only) with XL's switch while XL content is on
void GalHelp(bool xl) {
    uint32_t at = kHelpStrings + 4 * kGalHelp;
    if (!g_gal.help_stock) g_gal.help_stock = R32(at);
    uint32_t want = xl && GalReady() ? g_gal.help : g_gal.help_stock;
    if (R32(at) != want) W32(at, want);
}

// the other set (XL: +0x2B78 ^= 1, the place swapped with the saved one)
void GalFlip() {
    uint32_t m = M(), top = R32(m + kGalTop), cur = R32(m + kGalCur);
    W32(m + kGalTop, g_gal.other_top), W32(m + kGalCur, g_gal.other_cur);
    W32(m + kGalIdx, g_gal.other_top + g_gal.other_cur);
    g_gal.other_top = top, g_gal.other_cur = cur;
    g_gal.set ^= 1;
}
void GalStock() {   // XL content gone while Xtreme was shown: the Xbox's set back
    if (g_gal.set == 1) GalFlip();
}

bool Bit(uint32_t bits, uint32_t i) { return i < 32 && ((bits >> i) & 1); }

bool GalOpen(uint32_t i) { return i < kXtremeCount && Bit(g_gal.open, i); }

// XL opt 0x5AB360 through the Xbox's player (0xA9490): an Xbox entry whose id carries XL's movie (path and subtitles
// replaced), the Xbox's unlock bits it sets put back
bool GalPlayXtreme(X86Context& ctx, uint32_t i) {
    std::error_code ec;
    // the movie whole, or (port_japanese.py) its English <name>U.XMV with the Japanese sound as <name>.xap
    std::filesystem::path mv = app::ExeDir() / "xl" / "runan" / "movie";
    std::string f = kXtreme[i].file;
    if (!std::filesystem::exists(mv / (f + ".XMV"), ec) && !std::filesystem::exists(mv / (f + ".xap"), ec)) {
        LOGW("xl options: the Movie Gallery's %s isn't converted (xl\\runan\\movie)", kXtreme[i].file);
        return false;
    }
    int first = 0, count = 0;
    bool subs = XlMovieSubtitles(kXtreme[i].file, first, count);
    uint32_t m = M(), idx = R32(m + kGalIdx), open = R32(kMovieOpen), all = R32(kMovieAll);
    W32(m + kGalIdx, subs ? kSubsCarrier : kPlainCarrier);
    XlGalleryMovie(g_gal.path[i], subs ? first : 0, subs ? count : 0);
    CallGuest(ctx, kGalPlay, {});
    XlGalleryMovie(0, 0, 0);
    W32(kMovieOpen, open), W32(kMovieAll, all);
    W32(M() + kGalIdx, idx);
    return true;
}

// one frame of the Xtreme set's input (XL opt 0x5B1CA0 on the Xbox's buttons and sounds, 0xAA290's order)
void GalInputXtreme(X86Context& ctx) {
    static const uint32_t kIds[16] = {0x20, 0x40, 0x80, 0x10, 0x1, 0x8, 0x2, 0x4,
                                      0x2000, 0x1000, 0x4000, 0x8000, 0x800, 0x200, 0x100, 0x400};   // 0x23D4C0
    uint32_t m = M();
    for (uint32_t id : kIds) {
        if (!Repeat(ctx, id)) continue;
        uint32_t top = R32(m + kGalTop), cur = R32(m + kGalCur);
        if (id == 0x20 || id == 0x200) {   // the Xbox's own way out (0xAA45F)
            g_gal.back = true;
            return;
        }
        if (id == 8) {   // right: the cursor, then the strip (XL's last top 21)
            if (cur < 6) {
                Sound(ctx, kMove);
                W32(m + kGalCur, cur + 1);
            } else if (top < uint32_t(kXtremeTop)) {
                uint32_t saved = ctx.ecx;
                ctx.ecx = 8;
                CallGuest(ctx, kArrowAnim, {kArrowR, 2});
                ctx.ecx = saved;
                Sound(ctx, kMove);
                W32(m + kGalTop, top + 1);
            } else {
                W32(m + kGalTop, kXtremeTop);
            }
        } else if (id == 4) {
            if (cur != 0) {
                Sound(ctx, kMove);
                W32(m + kGalCur, cur - 1);
            } else if (top != 0) {
                uint32_t saved = ctx.ecx;
                ctx.ecx = 8;
                CallGuest(ctx, kArrowAnim, {kArrowL, 2});
                ctx.ecx = saved;
                Sound(ctx, kMove);
                W32(m + kGalTop, top - 1);
            }
        } else if (id == 0x10 || id == 0x100) {
            if (!Press(ctx, id)) continue;
            uint32_t i = std::min<uint32_t>(top + cur, kXtremeCount - 1);
            if (GalOpen(i)) {
                Sound(ctx, kChange);
                if (GalPlayXtreme(ctx, i)) {
                    g_gal.seen |= 1u << i;
                    XlItemsChanged();
                }
            } else {
                Sound(ctx, kBack);
            }
            return;
        } else if (id == kL || id == kR) {
            Sound(ctx, kChange);
            GalFlip();
            return;
        }
        W32(m + kGalIdx, R32(m + kGalTop) + R32(m + kGalCur));
    }
}
}  // namespace

// a movie played (src/game/xl_ru_nan.cpp): its Xtreme entry unlocked (XL 0x1577A0)
void XlGalleryUnlock(const char* name) {
    for (int i = 0; i < kXtremeCount; i++)
        if (!std::strcmp(kXtreme[i].file, name) && !Bit(g_gal.open, uint32_t(i))) {
            g_gal.open |= 1u << i;
            XlItemsChanged();
            LOGI("xl options: Movie Gallery entry %s unlocked", kXtreme[i].title);
        }
}
// the bits in xl_items.bin (src/game/xl_items.cpp), after the bodyguards; XL's start values when missing
void XlGalleryDefault() { g_gal.open = 1, g_gal.seen = 1; }
void XlGalleryWrite(std::ostream& f) {
    f.write(reinterpret_cast<const char*>(&g_gal.open), 4);
    f.write(reinterpret_cast<const char*>(&g_gal.seen), 4);
}
void XlGalleryRead(std::istream& f) {
    uint32_t v[2];
    if (f.read(reinterpret_cast<char*>(v), sizeof(v))) g_gal.open = v[0] | 1, g_gal.seen = v[1];
    else XlGalleryDefault();
}

// [[hook]] at 0x9B98E, the Movie Gallery's previews built (0x9B8A0, its bank of 23 at [esp + 0x10] before it is
// freed): entry 22's pair is OP2's again; OP2's TIM2 kept to put it back after the Xtreme set borrowed the pair
void Dw3XlGalleryPreviews(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_gal.built = -1;
    if (g_gal.op2) return;
    uint32_t tim = CallGuest(ctx, 0xD88A0, {R32(ctx.esp + 0x10), kBorrowed});
    uint32_t a = mem::AllocSystem(58688, 64);
    if (!a || !tim) return;
    std::memcpy(::kernel::HostPtr(a), ::kernel::HostPtr(tim), 58688);
    g_gal.op2 = a;
}

// [[hook]] at 0xA9AE5, the Options entered (0x9C4B0 has cleared its state): XL's gallery starts on Xtreme (XL opt
// 0x5BC9DC), both sets at entry 1
void Dw3XlGalleryInit(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_gal.other_top = g_gal.other_cur = 0;
    g_gal.set = Xtreme() ? 1 : 0;
    GalHelp(g_gal.set == 1);
}

// [[hook]] at 0xAA293, the gallery's input (0xAA290, screen 17) past its pushes (on_true 0xAA4EA: pops, eax 0):
// LT / RT flip the set; the Xtreme set's input is XL's; the Original set's is the Xbox's, but for Heroes' Return
bool Dw3XlGalleryInput(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_gal.back = false;
    dw3::XlStockMovies(false);   // an Original play of the last frame is over
    bool xl = Xtreme();
    GalHelp(xl);
    if (!xl) {
        GalStock();
        GalBuild(ctx, -1);
        return false;
    }
    if (g_gal.set == 1) {
        GalInputXtreme(ctx);
        if (g_gal.set == 0) GalBuild(ctx, -1);
        return !g_gal.back;
    }
    GalBuild(ctx, -1);
    if (Repeat(ctx, kL) || Repeat(ctx, kR)) {
        Sound(ctx, kChange);
        GalFlip();
        return true;
    }
    // Heroes' Return: the stock opening (XL's Original entry 1 plays DW3's MOVIE\OPENING), as 0xAA2DD plays it
    uint32_t m = M();
    if (R32(m + kGalIdx) == 0 && Bit(R32(kMovieOpen), 0) &&
        ((Repeat(ctx, 0x10) && Press(ctx, 0x10)) || (Repeat(ctx, kA) && Press(ctx, kA)))) {
        Sound(ctx, kChange);
        dw3::XlStockMovies(true);
        CallGuest(ctx, kGalPlay, {});
        dw3::XlStockMovies(false);
        W32(kMovieSeen, R32(kMovieSeen) | 1);
        return true;
    }
    // any other Original entry: DW3's own movie, not the overlay's XL one served under the same name (S00 is XL's Ru
    // Nan movie in XL mode): the stock folder for the play the game's input starts now, until the next frame
    if ((Repeat(ctx, 0x10) && Press(ctx, 0x10)) || (Repeat(ctx, kA) && Press(ctx, kA))) dw3::XlStockMovies(true);
    return false;
}

// [[hook]] at 0xAA298, the same function's next instruction (on_true 0xAA45F, its B / Back: sound 4, back to the
// gallery's menu, screen 8): B or Back on the Xtreme set
bool Dw3XlGalleryBack(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    bool b = g_gal.back;
    g_gal.back = false;
    return b;
}

// [[hook]] at 0x9D6F0, the gallery's draw (from 0xA3A90's case 17; on_true 0x9D9B6, its ret): the Xtreme set's, as
// 0x9D6F0 draws the Xbox's (the cursor, the selected frame and number at 0x80, 7 numbers from the top, the arrows,
// the title or "????", NEW while unlocked and unwatched); its numbers past the Xbox's 23, the preview are sent at
// 0x9BB67 (Dw3XlOptDrawPost)
bool Dw3XlGalleryDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_gal.drawn = false;
    if (g_gal.set != 1) return false;
    if (!Xtreme()) {
        GalStock();
        GalBuild(ctx, -1);
        return false;
    }
    Textures(ctx);   // opt_bars (the numbers 26-28), again after a movie (the bank reloaded)
    uint32_t m = M();
    uint32_t top = std::min<uint32_t>(R32(m + kGalTop), kXtremeTop), cur = std::min<uint32_t>(R32(m + kGalCur), 6);
    uint32_t idx = top + cur;
    if (GalOpen(idx)) GalBuild(ctx, int(idx));
    auto sx = [](uint32_t id) { return int(R32(kSprites + id * 36 + 0x10)); };
    auto sy = [](uint32_t id) { return int(R32(kSprites + id * 36 + 0x14)); };
    auto flag = [&](uint32_t id, uint32_t v) { W32(m + kFlags + 4 * id, v); };
    // the cursor at the selected frame (0x9B1E0 at 100%), the frame bright
    flag(kGalCursor, kGalScreen);
    uint32_t c = PacketOf(kGalCursor);
    Place(c, sx(kSlot0 + cur), sy(kSlot0 + cur), sx(kSlot0 + cur) + R16(kSprites + kGalCursor * 36 + 4),
          sy(kSlot0 + cur) + R16(kSprites + kGalCursor * 36 + 6), int(R32(kSprites + kGalCursor * 36 + 0x1C)),
          int(R32(kSprites + kGalCursor * 36 + 0x18)));
    G<uint8_t>(c + 0x60 + 0x20) = G<uint8_t>(c + 0x60 + 0x21) = G<uint8_t>(c + 0x60 + 0x22) = 0x80;
    G<uint8_t>(PacketOf(kSlot0 + cur) + 0x60 + 0x23) = 0x80;
    // the numbers: the Xbox's sprites for 1-23, 20 px into each frame
    for (uint32_t i = 0; i < 7; i++) {
        uint32_t n = top + i;
        if (n >= uint32_t(kStockNumbers)) continue;
        uint32_t id = kNumber0 + n, e = kSprites + id * 36;
        flag(id, kGalScreen);
        int x = sx(kSlot0 + i) + 0x14, y = sy(kSlot0 + i);
        Place(PacketOf(id), x, y, x + R16(e + 4), y + R16(e + 6), int(R32(e + 0x1C)), int(R32(e + 0x18)));
    }
    if (idx < uint32_t(kStockNumbers)) G<uint8_t>(PacketOf(kNumber0 + idx) + 0x60 + 0x23) = 0x80;
    if (top == 0) flag(kArrowL, 0);
    if (top == uint32_t(kXtremeTop)) flag(kArrowR, 0);
    // the title (0x9B550 as 0x9D914 calls it): white, or "????" in colour 8
    bool open = GalOpen(idx), seen = Bit(g_gal.seen, idx);
    uint32_t box = kSprites + kTitleBox * 36;
    CallGuest(ctx, kTitleText,
              {open ? g_gal.title[idx] : R32(kLockedTitle), 0, R32(box + 0x10) + 4, R32(box + 0x14) + 6, 0x20, 0x10,
               0x18, 0x2A, 0, open ? 0xFFFFFFFFu : 8u, kGalScreen, 1, R32(box + 8) - 8, 0x18});
    // NEW while unlocked and not watched, blinking as the Xbox's task 0x9EA30 does it (alpha 0x80..0xF0)
    if (!(open && !seen)) {
        flag(kNew, 0);
    } else {
        int t = int32_t(R32(m + 4)) % 128;
        if (t > 0x40) t = 0x80 - t;
        G<uint8_t>(PacketOf(kNew) + 0x60 + 0x23) = uint8_t(((0x40 - t) * 0x80 + t * 0xF0) / 0x40);
    }
    g_gal.preview = open;
    g_gal.top = top;
    g_gal.drawn = true;
    return true;
}

namespace {
// the Xtreme set's pieces the Xbox's sprites don't have, at the frame's alpha (its fades scale the strip's frames and
// the title box: these follow them): the numbers 24-28 and XL's preview (sent as 0x9BA40 sends sprite 0x1CB: CLUT,
// pixels, the sprite)
void DrawGallery(X86Context& ctx, Pk& k) {
    if (!Flagged(kTitleBox)) return;
    for (uint32_t i = 0; i < 7; i++) {
        uint32_t n = g_gal.top + i;
        if (n < uint32_t(kStockNumbers) || n >= uint32_t(kXtremeCount) || !Flagged(kSlot0 + i)) continue;
        uint8_t a = G<uint8_t>(PacketOf(kSlot0 + i) + 0x60 + 0x23);
        if (!a) continue;
        int x = int(R32(kSprites + (kSlot0 + i) * 36 + 0x10)) + 0x14, y = int(R32(kSprites + (kSlot0 + i) * 36 + 0x14));
        if (n < 25) k.Grey(OptionsTex(7), 36, 344 + 32 * int(n - 23), 360, 32, 48, x, y, 32, 48, a);   // 24, 25
        else k.Sprite(g.bars_tex, 36, 32 * int(n - 25), 80, 32, 48, x, y, 32, 48, 0x80, 0x80, 0x80, a);   // 26-28
    }
    uint32_t idx = std::min<uint32_t>(g_gal.top + std::min<uint32_t>(R32(M() + kGalCur), 6), kXtremeCount - 1);
    uint8_t a = G<uint8_t>(PacketOf(kTitleBox) + 0x60 + 0x23);
    uint32_t m = M(), pp = R32(m + kPrevPixels + 4 * kBorrowed), cp = R32(m + kPrevClut + 4 * kBorrowed);
    if (!g_gal.preview || !a || g_gal.built != int(idx) || !pp || !cp) return;
    uint32_t lists = kLists + (R32(kBuffer) & 1) * 32;
    CallGuest(ctx, kSend, {lists, cp, 8, 0, 0, 0});
    CallGuest(ctx, kSend, {lists, pp, 8, 0, 0, 0});
    uint32_t pk = Copy(ctx, 8, kPreview);
    if (!pk) return;
    G<uint8_t>(pk + 0x60 + 0x23) = a;
    SendCopy(ctx, pk);
}
}  // namespace

// ---- Settings > Difficulty with XL's NOVICE (XL opt: getter 0x5BBF00, cycle 0x5BAD20, sprites 0x25-0x29 / 0x2A-0x2E,
// the row's layout 0x5CBA34; research notes/xl_novice.md). XL content on: 5 values NOVICE EASY NORMAL HARD VERY HARD,
// shown = flag && difficulty 0 ? 0 : difficulty + 1; 0 sets Easy and the flag, v > 0 difficulty v - 1 and no flag.
// With F1's Very Hard on "Pick in Options" (dw3::XlVeryHardOptionsRow) a 6th value, the port's VERY HARD (XL):
// difficulty 3 with the profile's XL choice (4 = VERY HARD without it); any other pick clears it.
// The Xbox's row (Settings descriptor 0x2432A8 + 0x20: count, 4 sprite ids, 4 ring places, then row 1) has room for 4:
// its slots hold EASY..VERY HARD, NOVICE's and VERY HARD (XL)'s ring places sit in the descriptor's unused 7th row
// (+0x16C / +0x174: row 0's slots 39 / 40), their words and empty rings are drawn here (opt_bars.tm2). XL content
// off: the Xbox's row (3 values, 4 with Very Hard unlocked) untouched.
namespace {
constexpr uint32_t kProfileDifficulty = 0x2469C4, kSettings = kDescriptors + 2 * 0x18C, kNoviceSlot = 39,
                   kVhXlSlot = 40;
constexpr uint32_t kWordIds[8] = {0x24, 0x25, 0x26, 0x27, 0x2D, 0x2E, 0x2F, 0x30};   // EASY..VERY HARD, highlighted
constexpr uint32_t kRing = 0x1C7, kEmptyRing0 = 0x1FD;   // the empty ring's sprite, row 0's first empty ring
// The row's places as XL lays it out (its screen, PCSX2): each word centred over its ring, the words alternately
// high and low, the ring 28 below its word's box. XL's ring centres (layout 0x5CBA48 + 20: its 40-pixel ring) are
// x 240 + 72n, y 140 / 164; here 4 higher (the Xbox's DIFFICULTY label is at y 110, XL's at 134; higher than that
// puts VERY HARD under the frame's rim, which cut its D) and the Xbox's 32-pixel ring around the same centre. A word's
// box x = centre - the middle of its letters (alpha > 0x40): NOVICE x 2-61, EASY 12-57, NORMAL 1-71, HARD 10-57,
// VERY HARD 1-108 of 110 drawn 96 wide, VERY HARD (XL) 1-134.
// Six values: XL's zigzag at 48 a step from 236; VERY HARD (XL) is wide, so its ring goes 88 past VERY HARD's (its
// letters clear VERY HARD's ring, its end the frame's rim at y 120-136).
struct RowLayout {
    int word_x[6], word_y[6], ring_x[6], ring_y[6];
};
constexpr RowLayout kRow5 = {{208, 277, 348, 422, 480, 0}, {92, 116, 92, 116, 92, 0},
                             {224, 296, 368, 440, 512, 0}, {120, 144, 120, 144, 120, 0}};
constexpr RowLayout kRow6 = {{204, 249, 296, 346, 380, 448}, {92, 116, 92, 116, 92, 116},
                             {220, 268, 316, 364, 412, 500}, {120, 144, 120, 144, 120, 144}};
// 日本語: Moushouden's words (初心者 易しい 普通 難しい 最強: its sprites 0x28-0x2C at x 210 282 366 426 510, 4 higher
// here as above, the rings XL's); with VERY HARD (XL) (the port's 最強(猛将伝): Moushouden's name for XL, the user 30
// Nov) each word centred on kRow6's ring by its letters (初心者 x 2-71, 易しい 3-67, 普通 2-44, 難しい 2-67, 最強 2-48,
// 最強(猛将伝) 2-120)
constexpr RowLayout kRow5Ja = {{210, 282, 366, 426, 510, 0}, {92, 116, 92, 116, 92, 0},
                               {224, 296, 368, 440, 512, 0}, {120, 144, 120, 144, 120, 0}};
constexpr RowLayout kRow6Ja = {{200, 249, 309, 345, 403, 455}, {92, 116, 92, 116, 92, 116},
                               {220, 268, 316, 364, 412, 500}, {120, 144, 120, 144, 120, 144}};
struct Novice {
    bool checked = false, ok = false;
    int applied = 0;                            // the layout in the tables: 0 the Xbox's, 5, 6
    int32_t word[8][2] = {}, ring[4][2] = {};   // the Xbox's places
    bool drawn = false;                         // the row drawn this frame: our pieces at 0x9BB67
    int n = 0;                                  // ... with this many values
    uint32_t value = 0;
} g_nov;

// the Xbox's row as expected (words at x 200 / 290 / 380 / 460, y 100; rings at x 220 + 90n, y 130; the 7th row free)
bool NoviceData() {
    if (g_nov.checked) return g_nov.ok;
    g_nov.checked = true;
    bool ok = true;
    for (int i = 0; i < 8; i++) {
        uint32_t e = kSprites + kWordIds[i] * 36;
        g_nov.word[i][0] = int32_t(R32(e + 0x10)), g_nov.word[i][1] = int32_t(R32(e + 0x14));
        static const int kX[4] = {200, 290, 380, 460};   // (the Japanese Xbox's VERY HARD at 470: the 日本語 pack)
        ok = ok && (g_nov.word[i][0] == kX[i % 4] || (i % 4 == 3 && g_nov.word[i][0] == 470)) && g_nov.word[i][1] == 100;
    }
    for (int i = 0; i < 4; i++) {
        g_nov.ring[i][0] = int32_t(R32(kSettings + 0x34 + 8 * i)), g_nov.ring[i][1] = int32_t(R32(kSettings + 0x38 + 8 * i));
        ok = ok && g_nov.ring[i][0] == 220 + 90 * i && g_nov.ring[i][1] == 130;
    }
    for (uint32_t o = 0x158; o < 0x18C; o += 4) ok = ok && R32(kSettings + o) == 0;
    if (!ok) LOGW("xl options: the Settings difficulty row isn't the expected one, no NOVICE");
    g_nov.ok = ok;
    return ok;
}
bool NoviceOn() { return Mode() == kXl && NoviceData(); }
// the row's values: 0 the Xbox's row, 5 with NOVICE, 6 with VERY HARD (XL) too
int RowValues() {
    if (!NoviceOn()) return 0;
    return dw3::XlVeryHardOptionsRow() ? 6 : 5;
}
const RowLayout& Lay(int n) {
    if (dw3::ServedPack() >= 3) return n == 6 ? kRow6Ja : kRow5Ja;
    return n == 6 ? kRow6 : kRow5;
}

// the row's words and rings at the layout's places (n 0: the Xbox's). The highlighted words' packets are built only
// with the bank (0x9BD00): packets true (the Options' packets are up) moves them too, for a change of F1's setting
// while the Options are open
void NovicePatch(int n, bool packets) {
    if (n && !NoviceData()) n = 0;
    const int key = n && dw3::ServedPack() >= 3 ? n + 10 : n;   // (the layout is the language's too)
    if (key == g_nov.applied) return;
    g_nov.applied = key;
    const RowLayout& l = Lay(n);
    for (int i = 0; i < 8; i++) {
        uint32_t e = kSprites + kWordIds[i] * 36;
        int x = n ? l.word_x[i % 4 + 1] : g_nov.word[i][0], y = n ? l.word_y[i % 4 + 1] : g_nov.word[i][1];
        if (!n && i % 4 == 3) x = dw3::ServedPack() >= 3 ? 470 : 460;   // (the Xbox's VERY HARD: the language's place)
        W32(e + 0x10, uint32_t(x)), W32(e + 0x14, uint32_t(y));
        if (!packets) continue;
        int dw = int32_t(R32(e + 8)), dh = int32_t(R32(e + 0xC));
        for (uint32_t buf = 0; buf < 2; buf++) {
            uint32_t pk = R32(kPackets + 4 * buf);
            if (!pk) continue;
            uint32_t s = pk + kWordIds[i] * 0xB0 + 0x60;
            G<uint16_t>(s + 0x30) = uint16_t(x << 4), G<uint16_t>(s + 0x32) = uint16_t(y << 4);
            G<uint16_t>(s + 0x40) = uint16_t((x + dw) << 4), G<uint16_t>(s + 0x42) = uint16_t((y + dh) << 4);
        }
    }
    for (int i = 0; i < 4; i++) {
        W32(kSettings + 0x34 + 8 * i, uint32_t(n ? l.ring_x[i + 1] : g_nov.ring[i][0]));
        W32(kSettings + 0x38 + 8 * i, uint32_t(n ? l.ring_y[i + 1] : g_nov.ring[i][1]));
    }
    W32(kSettings + 0x34 + 8 * kNoviceSlot, uint32_t(n ? l.ring_x[0] : 0));
    W32(kSettings + 0x38 + 8 * kNoviceSlot, uint32_t(n ? l.ring_y[0] : 0));
    W32(kSettings + 0x34 + 8 * kVhXlSlot, uint32_t(n == 6 ? l.ring_x[5] : 0));
    W32(kSettings + 0x38 + 8 * kVhXlSlot, uint32_t(n == 6 ? l.ring_y[5] : 0));
}

// the value shown (XL 0x5BBFC8, and the port's 6th) and its slot in the Xbox's row
uint32_t NoviceShown(int n) {
    uint32_t d = std::min<uint32_t>(R32(kProfileDifficulty), 3);
    if (dw3::XlNoviceProfile() && d == 0) return 0;
    if (n == 6 && d == 3 && dw3::XlVeryHardXlProfile()) return 5;
    return d + 1;
}
uint32_t NoviceSlot(uint32_t v) { return v == 0 ? kNoviceSlot : v >= 5 ? kVhXlSlot : v - 1; }

// our words (highlighted when chosen) and empty rings, at the row's alpha (EASY's word, faded with the screen). The
// empty rings go one step behind (z - 1) the chosen ring, which the Xbox draws at the same place before this (sent
// after it at the same depth, NOVICE's empty ring covered its gold orb, capture 060403)
void DrawNovice(X86Context& ctx, Pk& k) {
    if (!g_nov.drawn || !Flagged(0x24)) return;
    uint8_t a = G<uint8_t>(PacketOf(0x24) + 0x60 + 0x23);
    if (!a) return;
    const RowLayout& l = Lay(g_nov.n);
    k.Bars(32, 96, g_nov.value == 0 ? 104 : 80, 96, 24, l.word_x[0], l.word_y[0], a);              // NOVICE
    if (g_nov.n == 6) k.Bars(32, 192, g_nov.value == 5 ? 104 : 80, 160, 24, l.word_x[5], l.word_y[5], a);   // (XL)
    if (!Flagged(kEmptyRing0)) return;
    int w = R16(kSprites + kRing * 36 + 4), h = R16(kSprites + kRing * 36 + 6);
    for (int i : {0, 5}) {
        if (i == 5 && g_nov.n != 6) break;
        uint32_t pk = Copy(ctx, i ? 13 : 12, kEmptyRing0);
        if (!pk) return;
        int z = int(G<uint32_t>(pk + 0x60 + 0x34)) - 1;
        Place(pk, l.ring_x[i], l.ring_y[i], l.ring_x[i] + w, l.ring_y[i] + h, z, -1);
        SendCopy(ctx, pk);
    }
}
}  // namespace

// XL content on with the Options' pictures: the row has NOVICE
bool XlNoviceRow() { return NoviceOn(); }
// the difficulty row's values (src/game/xl_weapon_unlocks.cpp's count): 6, 5, or 0 for the Xbox's own count
int XlDifficultyValues() { return RowValues(); }

// [[hook]] at 0x9C6DA, the Options' getter (0x9C6B0) for the difficulty (item 14: mov eax, [0x2469C4]); on_true
// 0x9C776 (pop ebp, ret: past the clamp to the count table's 4): XL's value 0..4, 5 VERY HARD (XL)
bool Dw3XlNoviceGet(X86Context& ctx, uint8_t* base) {
    (void)base;
    int n = RowValues();
    if (!n) return false;
    ctx.eax = NoviceShown(n);
    return true;
}

// [[hook]] at 0xA266F, the cycle's setter for the difficulty (mov [0x2469C4], esi); on_true 0xA2675: XL's value (XL
// 0x5BBDF4): 0 Easy + the flag, else difficulty v - 1; with 6 values, 5 Very Hard with XL's choice (4 without)
bool Dw3XlNoviceSet(X86Context& ctx, uint8_t* base) {
    (void)base;
    int n = RowValues();
    if (!n) {
        // the stock row (XL content off): a difficulty picked here isn't Novice, so turning XL back on doesn't show
        // this Easy as NOVICE
        if (dw3::XlNoviceProfile()) dw3::XlNoviceProfile() = false, XlItemsChanged();
        return false;
    }
    uint32_t v = std::min<uint32_t>(ctx.esi, uint32_t(n - 1));
    bool novice = v == 0;
    W32(kProfileDifficulty, novice ? 0 : v == 5 ? 3 : v - 1);
    if (dw3::XlNoviceProfile() != novice) {
        dw3::XlNoviceProfile() = novice;
        XlItemsChanged();   // the flag goes into xl_items.bin at the next save
        LOGI("novice: Options: %s", novice ? "NOVICE" : "not Novice");
    }
    if (n == 6 && dw3::XlVeryHardXlProfile() != (v == 5)) {   // 5 rows only: the choice stays as it is
        dw3::XlVeryHardXlProfile() = v == 5;
        XlItemsChanged();
        LOGI("novice: Options: %s", v == 5 ? "VERY HARD (XL)" : "not VERY HARD (XL)");
    }
    return true;
}

// [[hook]] at 0x9EFA0 (entry), a value's ring animation (eax value, ecx row, edx screen): the Xbox row's slot
bool LangRowTakesRing(uint32_t screen, uint32_t row);
bool Dw3XlNoviceRingTask(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (LangRowTakesRing(ctx.edx, ctx.ecx)) return true;   // (LANGUAGE: no rings, on_true "ret")
    if (ctx.edx == 2 && ctx.ecx == 0 && NoviceOn()) ctx.eax = NoviceSlot(ctx.eax);
    return false;
}

// [[hook]] at 0xA3D93, the Settings draw (0xA3A90 case 2, ebx its descriptor) setting the difficulty row's count (3, 4
// with Very Hard unlocked); on_true 0xA3DAD with eax = ebx + 0x20: with XL content on, 4 (XL has no Very Hard unlock),
// the row at XL's places
namespace {
void LangRowPrepare();
bool LangRowOn();
void VocRowPrepare();
bool VocRowOn();
bool VocSkip(X86Context& ctx);
void PcRowPrepare();
bool PcOn();
}  // namespace
bool Dw3XlNoviceRowDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_nov.drawn = false;
    if (ctx.esi == 2) {   // (Settings > LANGUAGE, the SUBTITLES row, and VOCALS: ours)
        LangRowPrepare();
        VocRowPrepare();
        PcRowPrepare();
        if (LangRowOn() || PcOn()) Textures(ctx);   // (its words past the bank: with XL content off nothing else puts them there)
    }
    if (ctx.esi != 2 || !dw3::XlMode()) return false;
    if (int n = RowValues()) {
        NovicePatch(n, true);
        Textures(ctx);
        g_nov.drawn = true;
        g_nov.n = n;
        g_nov.value = NoviceShown(n);
    }
    W32(ctx.ebx + 0x20, 4);
    ctx.eax = ctx.ebx + 0x20;
    return true;
}

// [[hook]] at 0xA3DE8, the Settings draw's highlighted word per row (eax the row's value, edi the row); on_true 0xA3DF5
// (next row): NOVICE's and VERY HARD (XL)'s are drawn at 0x9BB67, EASY..VERY HARD are the Xbox's slots 0-3
bool Dw3XlNoviceWord(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi != 2 || ctx.edi != 0 || !NoviceOn()) return false;
    if (ctx.eax == 0 || ctx.eax >= 5) return true;
    ctx.eax = NoviceSlot(ctx.eax);
    return false;
}

// [[hook]] at 0xA3FAA, the Settings draw's chosen ring per row (eax the row's value, ebx the row): the Xbox row's slot
// (NOVICE's / VERY HARD (XL)'s gold orb at its place in the 7th row)
void Dw3XlNoviceChosenRing(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi == 2 && ctx.ebx == 0 && NoviceOn()) ctx.eax = NoviceSlot(ctx.eax);
}

// [[hook]] at 0xA2A34, the Settings build hiding VERY HARD's words (0x27 / 0x30) until Very Hard is unlocked; on_true
// 0xA2A4E (kept): XL content on shows them always
bool Dw3XlNoviceVeryHardWord(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::XlMode();
}

// [[hook]] at 0xA833B, Settings' "Default Setting" writing the difficulty (Normal): XL's default has no Novice flag
// (XL opt 0x5BC17C), nor the port's VERY HARD (XL)
void Dw3XlNoviceDefault(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::XlMode()) return;
    if (dw3::XlNoviceProfile()) {
        dw3::XlNoviceProfile() = false;
        XlItemsChanged();
        LOGI("novice: Options: Default Setting, not Novice");
    }
    if (dw3::XlVeryHardXlProfile()) {
        dw3::XlVeryHardXlProfile() = false;
        XlItemsChanged();
        LOGI("novice: Options: Default Setting, not VERY HARD (XL)");
    }
}

// ---- XL's Beginner Mode prompt (XL 0x2017C0 at boot: 0x202610(state, 0x17, 0x23), text 0x2CDBE0, its yes / no with
// the cursor on NO, 0x1EAA50(0, 0, 0)): XL asks when the memory card has no XL save folder; here when there is no
// xl_items.bin beside the executable, once per boot, with XL content on, at the main menu's first frame (the boot's
// save load is over by then: it sets the difficulty and xl_items.bin's flag). Yes: Easy and the Novice flag (XL
// 0x201A34 / 0x201A3C), kept in memory until the next save writes xl_items.bin; No: nothing changes ----
namespace {
constexpr uint32_t kMenuFrame = 0x97140, kMenuIdle = 0x453094, kFadeDone = 0x66B90;
constexpr char kBeginner[] =
    "Will you start the game in Beginner Mode? (You can change the difficulty level in the Options menu.)";
struct Beginner {
    bool done = false;
    int waited = 0;
    uint32_t text = 0;
} g_beg;

bool AskBeginner(X86Context& ctx) {
    if (!g_beg.text) g_beg.text = mem::AllocSystem(sizeof(kBeginner) + 15, 16);
    if (!g_beg.text) return false;
    std::memcpy(::kernel::HostPtr(g_beg.text), kBeginner, sizeof(kBeginner));
    CallGuest(ctx, kMsgBox, {0x18, 0x38, 0x94, 0x32, 0x210, 0x98});   // as the Options' messages (Message above)
    CallGuest(ctx, kMsgText, {0x18, 0x18, 0x14, 3});
    CallGuest(ctx, kMsgString, {g_beg.text});
    CallGuest(ctx, kMsgChoice, {0, 0, 0});   // XL's 0x1EAA50(0, 0, 0): the cursor on NO
    CallGuest(ctx, kMsgShow, {0});
    uint32_t answer = 0;
    for (;;) {
        uint32_t st = CallGuest(ctx, kMsgState, {});
        if (st == 2 && !answer) {
            uint32_t r = CallGuest(ctx, kMsgAnswer, {});
            if (r == 2 || r == 3) {   // 2 YES, 3 NO
                CallGuest(ctx, kMsgAnswerClear, {});
                answer = r;
                CallGuest(ctx, kMsgClose, {0});
            }
        } else if (st == 0 && answer) {
            break;
        }
        CallGuest(ctx, kMenuFrame, {});
    }
    W32(kMenuIdle, 0);   // the menu's idle count (the demo after 900 frames), as the game's questions leave it
    return answer == 2;
}
}  // namespace

// [[hook]] at 0x978C0, the main menu's orb loop (0x97890) at the top of each frame, before its buttons
void Dw3XlBeginnerPrompt(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_beg.done || !dw3::XlMode()) return;
    if (!CallGuest(ctx, kFadeDone, {}) && ++g_beg.waited < 120) return;   // the menu faded in
    g_beg.done = true;
    std::error_code ec;
    if (std::filesystem::exists(app::ExeDir() / "xl_items.bin", ec) || ec) return;
    LOGI("novice: no XL save data, Beginner Mode asked");
    if (!AskBeginner(ctx)) {
        LOGI("novice: Beginner Mode: no");
        return;
    }
    W32(kProfileDifficulty, 0);
    dw3::XlNoviceProfile() = true;
    XlItemsChanged();   // xl_items.bin (and the flag) at the next save
    LOGI("novice: Beginner Mode: yes, NOVICE");
}

// ---- hooks ----

// taller_view.cpp may lay these out (0 none, 1 the list, 2 Character Reset, 3 the slot list, 4 the editor)
int XlOptionsScreen() {
    if (g_modal == kReset) return 2;
    if (g_modal == kSlots) return 3;
    if (g_modal == kEditor) return 4;
    return g_list.drawn != kStock ? 1 : 0;
}

// [[hook]] at 0x9BC4D, the Options bank's loader (0x9BBF0) past its 13 pictures: the texture place after them (the
// converter's next place, edi) for XL's pictures
void Dw3XlOptBankEnd(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.end = ctx.edi & 0xFFFF;
    g.stale = true;
    TablePatch(Mode() == kXl);   // before the bank's packets are built (0x9BD00)
    NovicePatch(Mode() == kXl ? RowValues() : 0, false);
    GalHelp(Mode() == kXl);
}

namespace {
// returns true when the screen changed
bool ListInput(X86Context& ctx, Layout l) {
    uint32_t m = M();
    int rows = Rows(l);
    int c = std::min<int>(int(R32(m + kCursor)), rows - 1);
    static const uint32_t kIds[16] = {0x20, 0x40, 0x80, 0x10, 0x1, 0x8, 0x2, 0x4,
                                      0x2000, 0x1000, 0x4000, 0x8000, 0x800, 0x200, 0x100, 0x400};   // 0x23D4C0
    for (uint32_t id : kIds) {
        W32(g.port, 0);
        if (!Repeat(ctx, id, g.port)) continue;
        if (id == 1 || id == 2) {
            bool up = id == 1;
            if (l == kXl) {
                if (c < 5) c = up ? (c == 0 ? 4 : c - 1) : (c == 4 ? 0 : c + 1);
                else c = up ? (c == 5 ? 9 : c - 1) : (c == 9 ? 5 : c + 1);
            } else {
                if (c < 4) c = up ? (c == 0 ? 3 : c - 1) : (c + 1) % 4;
                else c = up ? (c == 4 ? 8 : c - 1) : (c == 8 ? 4 : c + 1);
            }
            W32(m + kCursor, uint32_t(c));
            Sound(ctx, kMove);
            return false;
        }
        if (id == 4 || id == 8) {
            if (l == kXl) c = (c + 5) % 10;
            else c = c < 4 ? c + 4 : c == 8 ? 3 : c - 4;
            W32(m + kCursor, uint32_t(c));
            Sound(ctx, kMove);
            return false;
        }
        if (id == 0x10 || id == 0x100) {
            if (!Press(ctx, kOk)) continue;
            int x = XboxRow(l, c);
            if (x >= 0) {
                uint32_t screen = uint32_t(x + 2);
                if ((screen == 9 && !(G<uint8_t>(kOpeningFlag) & 1)) || (screen == 7 && !CallGuest(ctx, kSaveOk, {}))) {
                    Sound(ctx, kError);
                    return false;
                }
                Sound(ctx, kChange);
                CallGuest(ctx, kDecide, {});
                if (screen == 3) W32(kPort, R32(g.port));
                W32(m + kCursor, uint32_t(c));
                Goto(screen);
                if (screen == 2 && l == kXl && R32(m + kCursor) > 4) W32(m + kCursor, 4);
                return true;
            }
            Sound(ctx, kChange);
            CallGuest(ctx, kDecide, {});
            if (l == kXl && c == 4) RunReset(ctx);
            else RunSlots(ctx);
            g.stale = true;
            return false;   // the list stays
        }
        if (id == 0x20 || id == 0x200) {   // 0xA8726: back out of the Options
            Sound(ctx, kBack);
            ClearTasks();
            W32(m + kCursor, uint32_t(c));
            Goto(0);
            if (int32_t(R32(m + kMusicLevel)) < 0x26) {
                W32(m + kMusicLevel, 0x26);
                CallGuest(ctx, kRaise, {});
            }
            return true;
        }
    }
    return false;
}
}  // namespace

namespace {
bool g_list_quiet = false;   // the list's input done, nothing changed: Dw3XlOptListOut returns 0
}

// [[hook]] at 0xA86CC, the list's input (screen 1, 0x245E08[1]: 0xA86A0) past its pushes (on_true 0xA87A9: pops, eax
// 1, the screen changed): XL's 10 rows (XL opt 0x5B3D60), or the Xbox's 8 + Create Bodyguard Unit; with nothing
// changed, Dw3XlOptListOut leaves with 0
bool Dw3XlOptList(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_list_quiet = false;
    Layout l = Mode();
    SettingsPatch(l == kXl);
    PcPatch(l == kXl);
    TablePatch(l == kXl);
    NovicePatch(l == kXl ? RowValues() : 0, true);
    GalHelp(l == kXl);
    if (l == kStock) {
        if (R32(M() + kCursor) > 7) W32(M() + kCursor, 7);
        return false;
    }
    bool changed = ListInput(ctx, l);
    g_list_quiet = !changed;
    return changed;
}

// [[hook]] at 0xA86D3, the list input's button loop (on_true 0xA87DB: pops, eax 0): out at once when XL's list ran
bool Dw3XlOptListOut(X86Context& ctx, uint8_t* base) {
    (void)base;
    (void)ctx;
    if (!g_list_quiet) return false;
    g_list_quiet = false;
    return true;
}

// [[hook]] at 0xA3AB0, the cursor's draw (0xA3A90) for screen 1 (esi the screen, edx the cursor; on_true 0xA4379, its
// epilogue): XL's selection and ring (XL opt 0x5B6C88), or nothing while a screen of XL's is up
bool Dw3XlOptCursor(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    g_list.drawn = l;
    if (l == kStock) {
        if (ctx.edx > 7) ctx.edx = 7;   // a cursor left from XL's rows
        return false;
    }
    Textures(ctx);
    if (g_modal != kNone && !g_tr.Has(kScrList)) return true;
    uint32_t m = M(), screen = ctx.esi;
    int c = std::min<int>(int(ctx.edx), Rows(l) - 1);
    g_list.cursor = c;
    g_list.screen = screen;
    int x = XboxRow(l, c);
    g_hl = x < 0 ? c : -1;
    if (x >= 0) {   // the Xbox's own selection bar
        W32(m + kFlags + 4 * uint32_t(0xF + x), screen);
        uint32_t s = PacketOf(uint32_t(0xF + x)) + 0x60;
        G<uint8_t>(s + 0x20) = G<uint8_t>(s + 0x21) = G<uint8_t>(s + 0x22) = G<uint8_t>(s + 0x23) = 0x80;
    }
    // the ring: an orb per row, then four at the cursor's (fading) and the two markers (0x224 / 0x225)
    bool xl = l == kXl;
    int nrows = Rows(l);
    auto at = [&](float a, int& ox, int& oy) { RingAt(xl, a, ox, oy); };
    g_orbs = 0;
    for (int i = 0; i < nrows; i++) {
        int ox, oy;
        at(xl ? kXlAngle[i] : kXbAngle[i], ox, oy);
        if (i < 8) {
            W32(m + kFlags + 4 * uint32_t(0x218 + i), screen);
            PlaceCentred(PacketOf(uint32_t(0x218 + i)), ox, oy, 0x38, 0x46, 0x27, 0x80);
        } else {
            g_orb_x[g_orbs] = ox, g_orb_y[g_orbs] = oy, g_orbs++;
        }
    }
    float a = xl ? kXlAngle[kXlAngleOf[c]] : kXbAngle[kXbAngleOf[c]];
    int ox, oy;
    at(a, ox, oy);
    for (int j = 0; j < 4; j++) {
        W32(m + kFlags + 4 * uint32_t(0x220 + j), screen);
        PlaceCentred(PacketOf(uint32_t(0x220 + j)), ox, oy, 0x38, j ? 0x5A : 0x64, j ? 0x27 : 0x28, 0x80 >> j);
    }
    for (uint32_t id : {0x224u, 0x225u}) Place(PacketOf(id), ox - 0x1C, oy - 0x1C, ox + 0x1C, oy + 0x1C, 0x29, 0x80);
    return true;
}

// ---- the Xbox's list tasks (0xA5310's, run after the cursor's draw) read the cursor as one of its 8 rows: the ring's
// glow (0x9E020, task 5) and decide (0x9E230) take the angle 0x244EA0[0x244E80[cursor]] (8 entries: a cursor of 8 or
// 9 read past them, the crash of dw3_064.log at 0x9E061), the selection's pulse (0x9DF10) sprite 0xF + cursor, the
// lock tests (0x9DD23, 0x9E175) rows 5 and 7 ----
namespace {
// the cursor as the Xbox's row (a new row: 8, neither of its locked rows, its selection id 0x17 a sprite the list
// doesn't show)
uint32_t XboxCursor(Layout l, uint32_t c) {
    int x = XboxRow(l, std::min<int>(int(c), Rows(l) - 1));
    return x < 0 ? 8u : uint32_t(x);
}
// an index i with 0x244EA0 + i * 4 = our float holding the row's angle (the address wraps as the guest's does)
uint32_t AngleIndex(Layout l, uint32_t c) {
    int r = std::min<int>(int(c), Rows(l) - 1);
    float a = l == kXl ? kXlAngle[kXlAngleOf[r]] : kXbAngle[kXbAngleOf[r]];
    G<float>(g.angle) = a;
    return (g.angle - 0x244EA0u) / 4;
}
}  // namespace

// [[hook]] at 0x9E038, the ring's glow task past its angle index (esi): the row's angle, XL's or the ninth row's
void Dw3XlOptGlowAngle(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    if (l == kStock) return;
    uint32_t c = R32(M() + kCursor);
    if (R32(M() + kScreen) == 1) ctx.esi = AngleIndex(l, c);
    else if (c > 7) ctx.esi = R32(0x244E80 + 4 * 7);   // another screen's cursor: kept inside the table
}

// [[hook]] at 0x9E245, the ring's decide task past its angle index (ebx)
void Dw3XlOptDecideAngle(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    if (l == kStock) return;
    uint32_t c = R32(M() + kCursor);
    if (R32(M() + kScreen) == 1) ctx.ebx = AngleIndex(l, c);
    else if (c > 7) ctx.ebx = R32(0x244E80 + 4 * 7);
}

// the glow and decide tasks place the cursor's orbs themselves (0x146 - r cos, 0xE6 - r sin, r = [0x1D6C48] = the
// Xbox's 86): on XL's list, at XL's ring (radius 90)
namespace {
bool XlRingPlace(int& ox, int& oy) {
    if (Mode() != kXl || R32(M() + kScreen) != 1) return false;
    int r = std::min<int>(int(R32(M() + kCursor)), Rows(kXl) - 1);
    RingAt(true, kXlAngle[kXlAngleOf[r]], ox, oy);
    return true;
}
}  // namespace

// [[hook]] at 0x9E070, the glow task with its target (ebx = [esp + 0x18] x, eax the y's offset: y = 0xE6 - eax)
void Dw3XlOptGlowPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    int ox, oy;
    if (!XlRingPlace(ox, oy)) return;
    ctx.ebx = uint32_t(ox);
    W32(ctx.esp + 0x18, uint32_t(ox));
    ctx.eax = uint32_t(0xE6 - oy);
}

// [[hook]] at 0x9E284, the decide task with its target (esi x, eax the y's offset)
void Dw3XlOptDecidePlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    int ox, oy;
    if (!XlRingPlace(ox, oy)) return;
    ctx.esi = uint32_t(ox);
    ctx.eax = uint32_t(0xE6 - oy);
}

// [[hook]] at 0x9DF20, the selection's pulse task past its sprite (esi = 0xF + cursor): the Xbox row's
void Dw3XlOptPulseRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    if (l == kStock || R32(M() + kScreen) != 1) return;
    ctx.esi = 0xF + XboxCursor(l, R32(M() + kCursor));
}

// [[hook]] at 0x9DD29, a list task's lock test past its cursor (eax): the Xbox row
void Dw3XlOptLockRowA(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    if (l == kStock || R32(M() + kScreen) != 1) return;
    ctx.eax = XboxCursor(l, ctx.eax);
}

// [[hook]] at 0x9E17B, the glow task's lock test past its cursor (ecx): the Xbox row
void Dw3XlOptLockRowB(X86Context& ctx, uint8_t* base) {
    (void)base;
    Layout l = Mode();
    if (l == kStock || R32(M() + kScreen) != 1) return;
    ctx.ecx = XboxCursor(l, ctx.ecx);
}

// [[hook]] at 0x9BA76, the Options' picture draw (0x9BA40) before its sprite loop: XL's list moves the Xbox's bars
// to XL's places; XL's screens keep only the background and their faces
namespace {
void DrawPreScreens(X86Context& ctx);
// the Xbox's list sprites out of this frame's loop, as they are (put back after it: Dw3XlOptDrawPost)
void HideXboxList() {
    g_ls_hidden = false;
    if (!g.ok || !g.end || Mode() != kXl) return;
    for (uint32_t id = 5; id < 0x17; id++) g_ls[id] = Ls(id);
    g_ls_hidden = true;
    for (uint32_t id = 5; id < 0x17; id++) W32(M() + kFlags + 4 * id, 0);
}
}  // namespace

void Dw3XlOptDrawPre(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_pk_used = 0;
    DrawPreScreens(ctx);
    HideXboxList();
}

// [[hook]] at 0x9BB49, the same loop's step past a sprite (ebp its id): past the list's (0x16), XL's bars
void Dw3XlOptListBars(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_ls_hidden || ctx.ebp != 0x16) return;
    uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    uint32_t from = g.low + (R32(kBuffer) & 1) * kBufSize;
    Pk k(ctx);
    DrawXlList(ctx, k);
    k.Send();
    g_pk_used = ((k.at + 15) & ~15u) - from;
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
}

namespace {
void DrawPreScreens(X86Context& ctx) {
    if (!g.ok) return;
    uint32_t m = M();
    if (g_modal == kNone) return;
    bool list = g_tr.Has(kScrList), slots = g_modal == kSlots || g_tr.Has(kScrSlots);
    slots = slots || g_modal == kPc || g_modal == kKeyPage;   // (PC OPTIONS, its CONTROLS: the Settings page's frame too)
    if (!list) {   // XL's screens: only the background (0, 2; 3 on the slot list and PC OPTIONS)
        for (uint32_t id = 0; id < 0x226; id++) {
            bool keep = id == 0 || id == 2 || (id == 3 && slots);
            if (!keep) W32(m + kFlags + 4 * id, 0);
        }
    } else {   // fading from or to the list: its own sprites (the background stays) at the fade's alpha
        float sc = g_tr.from == kScrList ? g_tr.From() : g_tr.To();
        uint8_t a = uint8_t(std::clamp(int(128.0f * sc + 0.5f), 0, 128));
        for (uint32_t id = 1; id < 0x226; id++)
            if (id != 2 && id != 3 && Flagged(id)) G<uint8_t>(PacketOf(id) + 0x83) = a;
    }
    if (g_modal == kReset || g_tr.Has(kScrReset)) {   // the faces' packets (sent in the post-draw)
        ResetFaces(ctx);
        int idx = g_reset.page + g_reset.cell % 8 + (g_reset.cell / 8) * 21;
        int id = OfficerAt(g_reset.cell);
        if (idx != 0x29 && id != 0x195) Face(16, id, 0x5C, 0x64, true);   // the big one (XL 0x226)
    }
}
}  // namespace

// [[hook]] at 0x9BB67, the Options' picture draw past its sprites, before its letters: XL's pieces
namespace {
// one screen of ours (or the list's two rows and extra orbs) at the fade's alpha
void DrawScr(X86Context& ctx, Pk& k, Scr scr, float scale) {
    k.scale = scale;
    switch (scr) {
    case kScrReset:
        DrawReset(ctx, k);
        k.Restart();
        SendFaces(ctx, scale);
        DrawResetCursor(k);
        break;
    case kScrSlots: DrawSlots(ctx, k); break;
    case kScrBody: DrawEditor(ctx, k, 0x14); break;
    case kScrNames: DrawEditor(ctx, k, 0x15); break;
    case kScrPc: DrawPc(ctx, k); break;
    case kScrKeys: DrawKeys(k); break;
    case kScrList:
        // 日本語: Moushouden's note under the ring (its Options bank's picture 14, "ムービー鑑賞で『信長の野望 Online』の
        // 特典映像をご覧いただけます。", placed as the user's PCSX2 capture shows it; for flavour, the user 30 Nov):
        // only on the ring (screen 1), not the menus under it
        if (dw3::ServedPack() == 3 && g.bars_h >= 624 && R32(M() + kScreen) == 1) k.Bars(32, 0, 568, 352, 56, 144, 350);   // (sprite 0x1BD)
        if (g_list.drawn == kStock || !Ls(5).flag) break;
        k.scale = 1.0f;   // (the neighbours' alpha is faded already)
        if (g_list.drawn != kXl) DrawListRows(ctx, k, g_list.drawn);   // XL's: with its bars (Dw3XlOptListBars)
        for (int i = 0; i < g_orbs && Flagged(0x218); i++) {   // the ring's ninth / tenth orb
            uint32_t pk = Copy(ctx, i, 0x218);
            PlaceCentred(pk, g_orb_x[i], g_orb_y[i], 0x38, 0x46, 0x27, -1);
            SendCopy(ctx, pk);
        }
        break;
    default: break;
    }
    k.scale = 1.0f;
}
}  // namespace


// ---- Settings > LANGUAGE (the Xbox's SUBTITLES row, [0x2469D0]: 0 English, 1 Japanese, 2 off; the user 2026-11-17) ----
// Eight values, cycled as the European Xbox's LANGUAGE row cycles its languages: ENGLISH, FRANÇAIS, DEUTSCH, 日本語,
// 한국어, 中文 PS2, 中文 RE, OFF. English and the PAL packs (src/game/lang_german.cpp) set the game's English and
// switch the pack while the game runs; 日本語 / 한국어 / 中文 PS2 / 中文 RE the game's Japanese (the slot's pack, also
// while the game runs: src/game/lang_korean.cpp SlotSwitch; its font opened again by the reload below); OFF the
// game's off (English menus, no movie subtitles). A value with no pack installed is passed over. The row is drawn
// here, ◀ word ▶: the Xbox's three words and rings for it hidden
// (the descriptor's row 3 count 0, the words' sprites unflagged), the words lang_words.tm2 (tools\xl\make_lang_words.py,
// row k the value k's word), OFF the Options' own highlighted word (a pack translates it).
// The row's index (its place in the cycle) is not the value settings.toml keeps (language_row): 中文 RE came after
// OFF was saved as 6, so it is kept as 7 (kRowValue).
namespace {
constexpr uint32_t kFontPictures = 0x7FE50, kAtlases = 0x8A180, kSubtitles = 0x2469D0, kCountTable = 0x2452B8 + 4 * (2 * 7 + 3), kLangItem = 0x11, kHelpTable = 0x2450A0;
constexpr uint32_t kLangRow = 3, kLangWords[6] = {0x2A, 0x2B, 0x2C, 0x33, 0x34, 0x35}, kOffWord = 0x35;
// (the Settings' value words: DIFFICULTY's, the 2nd row's, VOCALS' (ours when the VOCALS row is), each plain and highlighted)
constexpr uint32_t kAlphaFrom[] = {0x24, 0x25, 0x26, 0x27, 0x2D, 0x2E, 0x2F, 0x30, 0x36, 0x37, 0x28, 0x29, 0x31, 0x32};
constexpr uint32_t kValues = 8, kOff = 7, kVocRow = 2;
constexpr uint32_t kRowValue[kValues] = {0, 1, 2, 3, 4, 5, 7, 6};   // index -> language_row (6 OFF, 7 中文 RE)
struct LangRow {
    bool drawn = false;   // the Settings page drawn this frame (its row ours)
} g_lang;

bool LangRowOn() { return Load() && g.words != 0; }

// the value shown now (its index): the Japanese slot's pack is the setting's index from 日本語 on
uint32_t LangNow() {
    uint32_t s = R32(kSubtitles);
    if (s == 2) return kOff;
    if (s == 1) return 3 + std::min<uint32_t>(dw3::SlotPack(), 3);
    uint32_t p = dw3::ActivePackLanguage();
    return p == 2 ? 1 : p == 1 ? 2 : 0;
}
bool LangAvailable(uint32_t v) {
    switch (v) {
    case 1: return dw3::LangPackInstalled(2);
    case 2: return dw3::LangPackInstalled(1);
    case 4: case 5: case 6: return dw3::SlotPackInstalled(v - 3);   // 한국어, 中文 PS2, 中文 RE
    default: return v < kValues;
    }
}

// a value chosen: the game's slot, the pack, the settings file; with the pack changed the Options' pictures and help
// line are loaded again (the Settings page shows the language at once)
void LangSet(X86Context& ctx, uint32_t v) {
    uint32_t before = dw3::ServedPack();
    W32(kSubtitles, v == kOff ? 2 : v >= 3 ? 1 : 0);
    bool korean_changed = false;
    if (v >= 3 && v <= 6) korean_changed = dw3::SlotSwitch(v - 3);
    dw3::SwitchPack(v == 1 ? 2 : v == 2 ? 1 : 0);
    dw3::LanguageRowChanged(kRowValue[v < kValues ? v : 0]);
    // VOCALS follows to the language's own voice set (the user, 4 Dec: English-English ... 中文 RE-中文 RE), a voice
    // mod's TYPE B / C kept where the language has one; VOCALS can still be set apart afterwards
    static constexpr uint32_t kLangDub[kValues] = {0, 3, 2, 1, 4, 5, 6, 0xFFFFFFFF};
    if (v < kOff && VocRowOn()) dw3::VocalsFollowLanguage(kLangDub[v]);
    app::Save();
    if (dw3::ServedPack() != before || korean_changed) {
        // the two atlases the boot converts once (0x8A180: linkdataUS 1 bank A, 2 bank B, the HUD's and every
        // menu's words: MORALE, VICTORY, the pause menu's buttons ...) read and converted again, into their places
        CallGuest(ctx, kAtlases, {0});
        // and the boot's font pictures (0x7FE50: the Latin font, kanji.tm2, name_us.tm2 with the troops' and
        // bodyguards' names, which a pack draws in its language), converted again into their places
        CallGuest(ctx, kFontPictures, {});
        CallGuest(ctx, kBankLoad, {});   // the Options bank in the language now (its files read again)
        g.stale = true;
        uint32_t id = R32(M() + kHelpId);
        if (id < 0x30) Help(ctx, R32(kHelpStrings + 4 * id));
    }
}

// the Settings draw, each frame: our row takes the Xbox's place
void LangRowPrepare() {
    g_lang.drawn = false;
    // the row's help id (0x2450A0, by item): the Xbox's SUBTITLES row says Enter (9); LANGUAGE is changed, as VOCALS
    // (0xD: Select Change Return; the user, 4 Dec)
    W32(kHelpTable + 4 * kLangItem, LangRowOn() ? 0xD : 9);
    if (!LangRowOn()) return;
    W32(kCountTable, kValues);
    W32(kSettings + 0x20 + 0x34 * kLangRow, 0);
    for (uint32_t id : kLangWords) W32(M() + kFlags + 4 * id, 0);
    g_lang.drawn = true;
}

// The green box right of the heading (PC OPTIONS', the user 24 Dec 2026) with the cursor on LANGUAGE or VOCALS: what the
// row is; what the value is for LANGUAGE's OFF, 中文 PS2 / 中文 RE (the pack's words: tools\xl\tw_program.py FORMATS) and
// VOCALS' TYPE B / C. The lines are the keys of each language's formats.bin (tools\xl\vocals_help.py; English without
// them). The help line keeps the page's buttons (the words were in it before: with the buttons past its 64 letters)
constexpr const char* kLangWhat = "Language of menus, text and subtitles";
constexpr const char* kLangOff = "English menus, no movie subtitles";
constexpr const char* kVocWhat = "Voice language. It can differ from the text";
constexpr const char* kLangDesc[2] = {"LANGUAGE: Chinese (PS2)", "LANGUAGE: Chinese (RE)"};
constexpr const char* kVocDesc[2] = {"DW2 voices, DW4 voices for new officers", "DW4 voices for all officers"};
void GreenBox(Pk& k, const std::string& want, uint8_t a);   // (below, with PC OPTIONS)
const char* RowWords() {   // the words for the row the cursor is on (nullptr: no box)
    const uint32_t row = R32(M() + kCursor);
    if (row == kLangRow) {
        const uint32_t v = LangNow();
        if (v == kOff) return dw3::GermanFormat(kLangOff);
        if (v == 5 || v == 6) {
            const char* d = dw3::GermanFormat(kLangDesc[v - 5]);
            if (d != kLangDesc[v - 5]) return d;   // (else the pack has no words for it)
        }
        return dw3::GermanFormat(kLangWhat);
    }
    if (row != kVocRow) return nullptr;
    if (VocRowOn()) {
        const uint32_t s = dw3::VocalsNow();   // (voices.cpp kSets: 1, 4, 7 TYPE B; 2, 5, 8 TYPE C)
        if (s == 1 || s == 4 || s == 7) return dw3::GermanFormat(kVocDesc[0]);
        if (s == 2 || s == 5 || s == 8) return dw3::GermanFormat(kVocDesc[1]);
    }
    return dw3::GermanFormat(kVocWhat);
}
void DrawRowBox(Pk& k, uint8_t a) {
    static std::string words;   // (kept while the page fades out, the screen the next one's already)
    if (R32(M() + kScreen) == 2) {
        const char* w = RowWords();
        words = w ? w : "";
    }
    if (!words.empty()) GreenBox(k, words, a);
}

// the alpha the Settings page fades at (its value words', whatever the cursor; a row's label is another sprite while
// highlighted)
uint8_t RowAlpha() {
    uint8_t a = 0;
    for (uint32_t id : kAlphaFrom)
        if (Flagged(id)) a = std::max(a, G<uint8_t>(PacketOf(id) + 0x60 + 0x23));
    return a;
}

// ◀ word ▶ in the Variation box, at the row's alpha (its label's)
void DrawLanguage(X86Context& ctx, Pk& k) {
    if (!g_lang.drawn) return;
    g_lang.drawn = false;
    // (the alpha the page fades at: the VOCALS row's words', shown whatever the cursor; the row's label is another
    // sprite while highlighted)
    const uint8_t a = RowAlpha();
    if (!a) return;
    if (g_modal == kNone) DrawRowBox(k, a);
    const int kCx = 340, kY = 266 + PcShift();   // (centred on the row's label, y 278; under the VOCALS row's values)
    for (int i = 0; i < 2; i++) {
        uint32_t pk = Copy(ctx, 15 - i, i ? kArrowR : kArrowL);
        if (!pk) continue;
        int x = i ? kCx + 80 : kCx - 96;
        Place(pk, x, kY, x + 16, kY + 24, int(G<uint32_t>(pk + 0x60 + 0x34)), a);
        SendCopy(ctx, pk);
    }
    uint32_t v = LangNow();
    if (v == kOff) {
        if (uint32_t pk = Copy(ctx, 11, kOffWord)) {
            Place(pk, kCx - 48, kY, kCx + 48, kY + 24, int(G<uint32_t>(pk + 0x60 + 0x34)), a);
            SendCopy(ctx, pk);
        }
        return;
    }
    k.Sprite(g.words_tex, 32, 0, 24 * int(v), 128, 24, kCx - 64, kY, 128, 24, 0x80, 0x80, 0x80, a);
}
}  // namespace

// [[hook]] at 0x9C6EF, the Options' getter (0x9C6B0) for the Settings' SUBTITLES row (item 0x11: mov eax,
// [0x2469D0]); on_true 0x9C776 (pop ebp, ret): the LANGUAGE value 0-6
bool Dw3LangRowGet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!LangRowOn()) return false;
    ctx.eax = LangNow();
    return true;
}

// [[hook]] at 0xA255F, the Options' cycle (0xA2470) with the new value (esi; [ebp + 8] the item, [ebp + 0x10] 0 left,
// 1 right): for LANGUAGE a value with no pack passed over
void Dw3LangRowSkip(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::OptionsValue(ctx.esi)) return;   // (an orb clicked: src/game/menu_mouse.cpp)
    if (VocSkip(ctx)) return;
    if (R32(ctx.ebp + 8) != kLangItem || !LangRowOn()) return;
    bool right = R32(ctx.ebp + 0x10) == 1;
    uint32_t v = ctx.esi % kValues;
    for (uint32_t n = 0; n < kValues && !LangAvailable(v); n++) v = right ? (v + 1) % kValues : (v + kValues - 1) % kValues;
    ctx.esi = v;
}

// [[hook]] at 0xA269C, the cycle's setter for SUBTITLES (mov [0x2469D0], esi); on_true 0xA26A2: the LANGUAGE value
bool Dw3LangRowSet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!LangRowOn()) return false;
    LangSet(ctx, ctx.esi);
    return true;
}

// ---- Settings > VOCALS (the Xbox's VOCALS row, [0x2469CC]: 0 English, 1 Japanese; the user 4 Dec 2026) ----
// With a voice add-on (voices\typeB ...) or a language pack with a dub installed, the row cycles the voice sets of
// src/game/voices.cpp (VocalsSet: the dub and the combat voices, apart from LANGUAGE): ENGLISH, ENGLISH TYPE B / C,
// FRANÇAIS (+ TYPE B / C), DEUTSCH (+ TYPE B / C), 日本語, 한국어, 中文 PS2, 中文 RE, a value not installed passed over;
// drawn as LANGUAGE's, ◀ word ▶ (the Xbox's two words and rings hidden), the words from lang_words.tm2 (the languages'
// column, the TYPE B / C words in a second one: tools\xl\make_lang_words.py). Without one the Xbox's own row.
namespace {
constexpr uint32_t kVocItem = 2 * 7 + 2, kVocCount = 0x2452B8 + 4 * kVocItem;
constexpr uint32_t kVocWords[4] = {0x28, 0x29, 0x31, 0x32};
// each value's word (column, row of 24 pixels), in voices.cpp kSets' order; the language word when the sheet has no
// second column (an older lang_words.tm2)
constexpr int kVocalWord[][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 1}, {1, 2, 1}, {1, 3, 1}, {0, 2, 2},
                                 {1, 4, 2}, {1, 5, 2}, {0, 3, 3}, {0, 4, 4}, {0, 5, 5}, {0, 6, 6}};
constexpr uint32_t kVocalWords = sizeof(kVocalWord) / sizeof(kVocalWord[0]);
bool g_voc_drawn = false;

bool VocRowOn() { return LangRowOn() && dw3::VocalsCount() == kVocalWords && dw3::VocalsRowWanted(); }

void VocRowPrepare() {
    g_voc_drawn = false;
    if (!VocRowOn()) return;
    W32(kVocCount, kVocalWords);
    W32(kSettings + 0x20 + 0x34 * kVocRow, 0);
    for (uint32_t id : kVocWords) W32(M() + kFlags + 4 * id, 0);
    g_voc_drawn = true;
}

// the Options' cycle for VOCALS: a value not installed passed over (true: it was VOCALS)
bool VocSkip(X86Context& ctx) {
    if (R32(ctx.ebp + 8) != kVocItem || !VocRowOn()) return false;
    const bool right = R32(ctx.ebp + 0x10) == 1;
    uint32_t v = ctx.esi % kVocalWords;
    for (uint32_t n = 0; n < kVocalWords && !dw3::VocalsAvailable(v); n++)
        v = right ? (v + 1) % kVocalWords : (v + kVocalWords - 1) % kVocalWords;
    ctx.esi = v;
    return true;
}

void DrawVocals(X86Context& ctx, Pk& k) {
    if (!g_voc_drawn) return;
    g_voc_drawn = false;
    const uint8_t a = RowAlpha();
    if (!a) return;
    const int kCx = 340, kY = 226 + PcShift();   // (as LANGUAGE's, on the Xbox's VOCALS words' line, y 225)
    // (copies 10 / 9, sent by address, so one copy each: LANGUAGE's arrows are 15 / 14, its OFF 11, DIFFICULTY's rings 12 / 13)
    for (int i = 0; i < 2; i++) {
        uint32_t pk = Copy(ctx, 10 - i, i ? kArrowR : kArrowL);
        if (!pk) continue;
        int x = i ? kCx + 80 : kCx - 96;
        Place(pk, x, kY, x + 16, kY + 24, int(G<uint32_t>(pk + 0x60 + 0x34)), a);
        SendCopy(ctx, pk);
    }
    const uint32_t v = std::min<uint32_t>(dw3::VocalsNow(), kVocalWords - 1);
    const bool wide = R16(g.words + 16 + 20) >= 256;   // (the TYPE B / C column)
    const int col = wide ? kVocalWord[v][0] : 0, row = wide ? kVocalWord[v][1] : kVocalWord[v][2];
    k.Sprite(g.words_tex, 32, 128 * col, 24 * row, 128, 24, kCx - 64, kY, 128, 24, 0x80, 0x80, 0x80, a);
}
}  // namespace

// [[hook]] at 0x9C6E8, the Options' getter (0x9C6B0) for VOCALS (item 0x10: mov eax, [0x2469CC]); on_true 0x9C776
// (pop ebp, ret): the VOCALS value
bool Dw3VocRowGet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!VocRowOn()) return false;
    ctx.eax = dw3::VocalsNow();
    return true;
}

// [[hook]] at 0xA268D, the cycle's setter for VOCALS (mov [0x2469CC], esi); on_true 0xA2693: the voice set
bool Dw3VocRowSet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!VocRowOn()) return false;
    dw3::VocalsSet(ctx.esi);
    app::Save();
    return true;
}

// the ring task's row is LANGUAGE's or VOCALS' (drawn by us)
// ---- Settings > PC OPTIONS (the user, 4 Dec 2026): the PC port's settings on a page of the Options' own look ----
// A seventh Settings row (the sixth with XL content on, where Character Reset is hidden) under DEFAULT. A opens a page
// drawn as Settings is: its heading, the rows' bars and labels, ◀ value ▶ as LANGUAGE's, the Options' highlight; up /
// down choose (the list scrolls, 9 rows shown), left / right change (at once, saved to settings.toml as the F1 window
// does), B returns. A green box right of the heading tells what the row does (each pack's formats.bin may translate
// it), the help line has the buttons (the user, 24 Dec 2026: cleaner, as the game's own pages: whole letters on wider
// bars, two choices with the Options' orbs, the values in the game's font). Pictures:
// xl\runan\pc_options.tm2 (tools\xl\make_pc_options.py: the heading in the headings' letters, the labels in the
// Settings labels' letters, the values as LANGUAGE's words; English). With XL content off Settings has 6 rows already:
// rows 1-5 go up 10 for the seventh to sit above the help line (their bars, labels, words, rings).
namespace {
// the sheet's places (tools\xl\make_pc_options.py LABELS / VALUES)
constexpr int kPcHeadW = 224, kPcLabelY = 32, kPcLabelH = 20, kPcLabels = 33, kPcWordH = 24;
constexpr int kPcWordY = kPcLabelY + kPcLabelH * kPcLabels;
constexpr int kKeysHeadY = kPcWordY + kPcWordH * 12;   // the CONTROLS page's heading, the sheet's last 32 rows
// each label's own columns in its strip (its pixels: PcExtents, as the sheet loads)
struct PcSpan { int x = 0, w = 192; } g_pc_span[kPcLabels + 1];
constexpr int kPcRowLabel = 20;   // PC OPTIONS
constexpr int kPcHighLabel = 22;      // HIGH REFRESH
constexpr int kPcShadowLabel = 23;    // SHADOWS
constexpr int kPcQualityLabel = 24;   // SHADOW QUALITY
// CONTROLS (its row), its page's rows, the columns' titles, DEFAULT
constexpr int kPcKeysLabel = 25, kKeysForLabel = 26, kKeysSpeedLabel = 27, kKeysInvertLabel = 28, kKeysActionLabel = 29,
              kKeysDefaultLabel = 32;
// MENU HEIGHT: over the first of the value words, which nothing draws any more; a sheet with it has 4 clear rows more at its
// end (an older one: the words in the game's font)
constexpr int kPcMenusLabel = 33, kPcLabelsAll = 34;
constexpr int kPcWarriorLabel = 21;   // WARRIOR ITEMS (the labels after PC OPTIONS: the rows' ids past kPLady)
enum PcId { kPAspect, kPGauge, kPVsync, kPStick, kPBowAim, kPSoftReset, kPIcons, kPCpuVoices, kPBodyguards, kPTopDiff,
            kPCredits, kPDesc, kPGrid, kPNotices, kPGrowth, kPMembers, kPFree, kPMusou, kPShiHuan, kPLady, kPWarrior, kPHigh,
            kPShadows, kPQuality, kPKeys, kPMenus, kPCount };
struct PcItem {
    int n;            // values
    const char* words[4];   // their words (On / Off: the Options' own ON / OFF pictures)
    const char* help; // the help line (English: the key of a pack's formats.bin line)
};
constexpr PcItem kPcItems[kPCount] = {
    {4, {"Auto", "4:3", "16:9", "16:9 wide"}, "The picture's shape"},
    {2, {"Screen edges", "Centred"}, "16:9 WIDE: gauges at the edges"},
    {2, {"On", "Off"}, "Frames in step with the screen"},
    {2, {"On", "Off"}, "The right stick turns the camera"},
    {2, {"On", "Off"}, "The mouse aims the bow"},
    {2, {"On", "Off"}, "Back + Start restarts the game"},
    {4, {"Auto", "Xbox", "PlayStation", "Keyboard"}, "The buttons shown in prompts"},
    {2, {"On", "Off"}, "CPU officers say all 10 voice lines"},
    {3, {"Follow XL", "XL", "Xbox"}, "Bodyguards: XL's or the Xbox's"},
    {4, {"Follow XL", "XL", "Xbox", "Pick"}, "Which VERY HARD a battle plays"},
    {2, {"XL", "Xbox"}, "The staff roll after Musou endings"},
    {2, {"Small", "Normal"}, "Item descriptions' letter size"},
    {2, {"8 x 5", "Scrolling"}, "The Item page's grid"},
    {2, {"XL", "Xbox"}, "The battle notices' wording"},
    {2, {"Results", "Panel"}, "Where Custom guards' points go"},
    {2, {"On", "Off"}, "Guards show their member names"},
    {2, {"Remaster (Unified)", "Classic (Ask)"}, "Remaster: every stage in one list. Classic: asks Xtreme or Original"},
    {2, {"Remaster (Unified)", "Classic (Ask)"}, "Remaster: everyone in one list. Classic: asks Xtreme or Original"},
    {2, {"Hero", "Private"}, "Shi Huan's model and stats"},
    {2, {"XL", "Xbox"}, "The Lady Guards' colours"},
    {2, {"On", "Off"}, "Warrior bodyguard: own weapon and items"},
    {2, {"On", "Off"}, "Smoother motion on fast screens"},
    {4, {"None", "Characters", "Objects", "All"}, "Real shadows in battles. Objects: trees and buildings"},
    {3, {"Low", "Normal", "High"}, "How fine the shadows are. Low: for slower PCs"},
    {1, {"Change keys"}, "Keyboard and mouse: choose the key for each action"},   // (opens a page: RunKeys)
    {3, {"Original", "Fill", "Fill, keep shape"}, "Fill: menus without the black bar. Keep shape: wider too, in 16:9 WIDE"},
};
// a row's label on the sheet: the ids up to kPLady in LABELS' order, then the ones added after PC OPTIONS
int PcLabel(int id) { return id == kPWarrior ? kPcWarriorLabel : id == kPHigh ? kPcHighLabel : id == kPShadows ? kPcShadowLabel : id == kPQuality ? kPcQualityLabel : id == kPKeys ? kPcKeysLabel : id == kPMenus ? kPcMenusLabel : id; }

int PcGet(int id) {
    switch (id) {
    case kPAspect: return int(std::min<uint32_t>(app::Get().aspect, 3));
    case kPGauge: return dw3::HudEdges() ? 0 : 1;
    case kPVsync: return app::Get().vsync ? 0 : 1;
    case kPStick: return dw3::CameraStick() ? 0 : 1;
    case kPBowAim: return dw3::MouseBowAim() ? 0 : 1;
    case kPSoftReset: return dw3::SoftReset() ? 0 : 1;
    case kPIcons: return int(std::min<uint32_t>(dw3::ButtonIcons(), 3));
    case kPCpuVoices: return dw3::CpuVoiceLines() ? 0 : 1;
    case kPBodyguards: return int(std::min<uint32_t>(dw3::XlBgSystem(), 2));
    case kPTopDiff: return int(std::min<uint32_t>(dw3::XlVeryHardMode(), 3));
    case kPCredits: return dw3::XlCreditsSetting() ? 0 : 1;
    case kPDesc: return dw3::XlSmallDescriptions() ? 0 : 1;
    case kPGrid: return dw3::XlItemGridXl() ? 0 : 1;
    case kPNotices: return dw3::XlNoticesSetting() ? 0 : 1;
    case kPGrowth: return dw3::XlBgCustomPanel() ? 1 : 0;
    case kPMembers: return dw3::XlBgMemberNames() ? 0 : 1;
    case kPFree: return dw3::XlMergedFree() ? 0 : 1;
    case kPMusou: return dw3::XlUnifiedMusou() ? 0 : 1;
    case kPShiHuan: return dw3::ShiHuanHero() ? 0 : 1;
    case kPLady: return dw3::XlBgLadyXl() ? 0 : 1;
    case kPWarrior: return dw3::WarriorItems() ? 0 : 1;
    case kPHigh: return dw3::HighRefresh() ? 0 : 1;
    case kPShadows: return int(std::min<uint32_t>(dw3::DynamicShadows(), dw3::kShadowsAll));
    case kPQuality: return int(std::min<uint32_t>(dw3::ShadowQuality(), dw3::kShadowsHigh));
    case kPMenus: return int(std::min<uint32_t>(dw3::MenuHeight(), dw3::kMenusKeepShape));
    default: return 0;
    }
}
void PcSet(int id, int v) {
    const bool on = v == 0;
    switch (id) {
    case kPAspect: app::Get().aspect = uint32_t(v); break;
    case kPGauge: dw3::HudEdges() = on; break;
    case kPVsync: app::Get().vsync = on; break;
    case kPStick: dw3::CameraStick() = on, input::MouseLookWanted(on); break;
    case kPBowAim: dw3::MouseBowAim() = on, input::MouseAimWanted(on); break;
    case kPSoftReset: dw3::SoftReset() = on; break;
    case kPIcons: dw3::ButtonIcons() = uint32_t(v); break;
    case kPCpuVoices: dw3::CpuVoiceLines() = on; break;
    case kPBodyguards: dw3::XlBgSystem() = uint32_t(v); break;
    case kPTopDiff: dw3::XlVeryHardMode() = uint32_t(v); break;
    case kPCredits: dw3::XlCreditsSetting() = on; break;
    case kPDesc: dw3::XlSmallDescriptions() = on; break;
    case kPGrid: dw3::XlItemGridXl() = on; break;
    case kPNotices: dw3::XlNoticesSetting() = on; break;
    case kPGrowth: dw3::XlBgCustomPanel() = v == 1; break;
    case kPMembers: dw3::XlBgMemberNames() = on; break;
    case kPFree: dw3::XlMergedFree() = on; break;
    case kPMusou: dw3::XlUnifiedMusou() = on; break;
    case kPShiHuan: dw3::ShiHuanHero() = on; break;
    case kPLady: dw3::XlBgLadyXl() = on; break;
    case kPWarrior: dw3::WarriorItems() = on; break;
    case kPHigh: dw3::HighRefresh() = on, dw3::HighRefreshApply(); break;
    case kPShadows: dw3::DynamicShadows() = uint32_t(v); break;
    case kPQuality: dw3::ShadowQuality() = uint32_t(v); break;
    case kPMenus: dw3::MenuHeight() = uint32_t(v); break;
    default: break;
    }
}
// a row that can't change now: the gauges without 16:9 WIDE, the shadows' quality without shadows
bool PcEnabled(int id) {
    if (id == kPGauge) return app::Get().aspect == 3;
    if (id == kPQuality) return dw3::DynamicShadows() != dw3::kShadowsNone;
    return true;
}

bool KeysOn();
bool MenusLabelOn();
void PcExtents() {   // (a 256-wide 4-bit TIM2, its pixels at 64; a strip's first pixel is a clear one)
    const uint8_t* px = static_cast<const uint8_t*>(::kernel::HostPtr(g.pc)) + 64;
    for (int k = 0; k < (MenusLabelOn() ? kPcLabelsAll : KeysOn() ? kPcLabels : kPcKeysLabel); k++) {
        int x0 = 192, x1 = -1;
        const uint8_t* rows = px + size_t(kPcLabelY + kPcLabelH * k) * 128;
        const int clear = rows[0] & 15;
        for (int y = 0; y < kPcLabelH; y++)
            for (int x = 0; x < 192; x++) {
                const uint8_t two = rows[size_t(y) * 128 + size_t(x / 2)];
                if (((x & 1) ? two >> 4 : two & 15) != clear) x0 = std::min(x0, x), x1 = std::max(x1, x);
            }
        if (x1 >= x0) g_pc_span[k] = {x0, x1 - x0 + 1};
    }
}
bool PcOn() { return Load() && g.pc != 0; }
bool KeysOn() { return PcOn() && R16(g.pc + 0x26) >= kKeysHeadY + 32; }   // (an older sheet has no CONTROLS)
bool MenusLabelOn() { return PcOn() && R16(g.pc + 0x26) >= kKeysHeadY + 36; }
uint64_t PcTex(int pal) { return g.pc_tex + (uint64_t(pal) << 37); }

// ---- the Settings row ----
// the sprites that go up 10 with XL content off (rows 1-5: bars, labels, value words)
constexpr uint32_t kPcShifted[] = {0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x28, 0x29, 0x2A,
                                   0x2B, 0x2C, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37};
constexpr int kPcShift = -10;
struct PcRowState {
    bool saved = false, ok = false;
    int32_t y[sizeof(kPcShifted) / sizeof(kPcShifted[0])] = {};
    int32_t ring_y[3][4] = {};   // rows 1-3's value places' y (the descriptor)
    uint32_t help[2] = {};       // the help ids of items 2*7+5 / 2*7+6
    bool on = false;             // the row is there now
    int row = 0, y_row = 0, shift = 0;
    bool drawn = false;          // the Settings page drawn this frame
} g_pcrow;

int PcShift() { return g_pcrow.shift; }

// the Settings screen with the row or without (with xl: XL's 5 rows, as SettingsPatch left them)
void PcPatch(bool xl) {
    uint32_t desc = kSettings;
    if (!g_pcrow.saved) {
        g_pcrow.saved = true;
        g_pcrow.ok = true;
        for (size_t i = 0; i < sizeof(kPcShifted) / sizeof(kPcShifted[0]); i++)
            g_pcrow.y[i] = int32_t(R32(kSprites + kPcShifted[i] * 36 + 0x14));
        for (int r = 1; r <= 3; r++)
            for (int k = 0; k < 4; k++) g_pcrow.ring_y[r - 1][k] = int32_t(R32(desc + 0x20 + 0x34 * r + 4 * (5 + 2 * k + 1)));
        g_pcrow.help[0] = R32(kHelpTable + 4 * (2 * 7 + 5)), g_pcrow.help[1] = R32(kHelpTable + 4 * (2 * 7 + 6));
        // (0x1D / 0x23 as SettingsPatch saved them, before XL's move; with XL content off from the start it never
        // ran, and they are as the game has them)
        for (size_t i = 0; i < sizeof(kPcShifted) / sizeof(kPcShifted[0]) && g_list.saved; i++) {
            if (kPcShifted[i] == 0x1D) g_pcrow.y[i] = g_list.y1d;
            if (kPcShifted[i] == 0x23) g_pcrow.y[i] = g_list.y23;
        }
    }
    const uint32_t base = xl ? 5 : 6;
    const uint32_t count = R32(desc);
    if (!g_pcrow.ok || (count != base && count != base + 1)) return;   // (not the expected screen: left alone)
    const bool on = PcOn();
    W32(desc, on ? base + 1 : base);
    W32(desc + 4 + 4 * base, on ? 0x1D : 0);   // (the highlight's y: Dw3PcRowHighlight)
    g_pcrow.on = on, g_pcrow.row = int(base);
    g_pcrow.shift = on && !xl ? kPcShift : 0;
    g_pcrow.y_row = xl ? 340 : 370;
    for (size_t i = 0; i < sizeof(kPcShifted) / sizeof(kPcShifted[0]); i++) {
        const uint32_t id = kPcShifted[i];
        int32_t y = g_pcrow.y[i];
        if (xl && (id == 0x1D || id == 0x23)) y -= 40;   // (DEFAULT up to Character Reset's place: SettingsPatch)
        W32(kSprites + id * 36 + 0x14, uint32_t(y + g_pcrow.shift));
    }
    for (int r = 1; r <= 3; r++)
        for (int k = 0; k < 4; k++) {
            const int32_t y = g_pcrow.ring_y[r - 1][k];
            if (y) W32(desc + 0x20 + 0x34 * r + 4 * (5 + 2 * k + 1), uint32_t(y + g_pcrow.shift));
        }
    W32(kHelpTable + 4 * (2 * 7 + 5), on && xl ? 9 : g_pcrow.help[0]);   // ("Select Enter Return")
    W32(kHelpTable + 4 * (2 * 7 + 6), on && !xl ? 9 : g_pcrow.help[1]);
    if (!on && R32(M() + kSaved + 4 * 2) >= base) W32(M() + kSaved + 4 * 2, base - 1);
}

void PcRowPrepare() { g_pcrow.drawn = g_pcrow.on && PcOn(); }

void DrawPcRow(X86Context& ctx, Pk& k) {
    (void)ctx;
    if (!g_pcrow.drawn) return;
    g_pcrow.drawn = false;
    const uint8_t a = RowAlpha();
    if (!a) return;
    const int y = g_pcrow.y_row;
    // (highlighted: the bar and label over the highlight, which then frames the bar, as the stock rows show it)
    const bool hl = int(R32(M() + kCursor)) == g_pcrow.row;
    k.Grey(OptionsTex(9), hl ? 37 : 32, 272, 288, 192, 40, 0, y, 192, 40, a);   // the rows' bar (sprite 0x18's)
    k.Sprite(PcTex(0), hl ? 38 : 32, 0, kPcLabelY + kPcLabelH * kPcRowLabel, 192, kPcLabelH, 0, y + 10, 192, kPcLabelH,
             0x80, 0x80, 0x80, a);
}

// ---- the page ----
struct PcPage {
    std::vector<int> rows;   // the items shown (XL's with XL installed)
    int cur = 0, top = 0;
    int help_shown = -1;     // the game's help line shown
} g_pc;
constexpr int kPcShown = 9, kPcRowY = 70, kPcRowStep = 34, kPcRowH = 36;
constexpr int kPcRight = 214;                         // the bars' right ends' middle
constexpr int kPcOrbX[2] = {248, 424};                // two choices' orbs, their words at + 36
constexpr int kPcArrowL = 256, kPcArrowR = 438;       // three or more: ◀ value ▶
constexpr int kPcBoxX = 292, kPcBoxY = 9, kPcBoxW = 214, kPcBoxH = 57, kPcBoxScale = 13, kPcBoxCell = 17, kPcBoxLines = 3;
constexpr int kPcMoreX = 222, kPcMoreUp = kPcRowY + 4, kPcMoreDown = kPcRowY + kPcRowStep * kPcShown - 14, kPcMoreStep = 3;   // ▲ ▼
// the ring's inner edge at each shown row (the Options bank's picture 1): a label's room is from there to the bar's end
constexpr int kPcArc[kPcShown] = {70, 51, 38, 30, 27, 31, 39, 51, 70};

void PcHelp(X86Context& ctx) {   // the help line: the buttons (the row's words are in the box)
    const int want = g_pc.rows[size_t(g_pc.cur)] == kPKeys ? 9 : 0xD;   // (Enter on CONTROLS, else Change)
    if (g_pc.help_shown == want) return;
    g_pc.help_shown = want;
    Help(ctx, R32(kHelpStrings + 4 * uint32_t(want)));
}

// two-byte letters: each a square cell of the text's size (0x7F650), not the Latin widths
bool Cells(const std::string& s) {
    return dw3::ServedPack() >= 3 && std::any_of(s.begin(), s.end(), [](char c) { return uint8_t(c) >= 0x80; });
}
size_t Letters(const char* t) {
    size_t n = 0;
    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(t); *p; n++)
        p += ((*p >= 0x81 && *p <= 0x9F) || (*p >= 0xE0 && *p <= 0xFC)) && p[1] ? 2 : 1;
    return n;
}

// a text in the box's width, three lines at most: broken at spaces, or between two-byte letters in Japanese and Chinese; the
// letters' scale back: smaller where it needs more lines
int PcLines(Pk& k, const std::string& s, std::vector<std::string>& lines) {
    const uint32_t pack = dw3::ServedPack();   // (3 日本語, 4 한국어 or 中文)
    const bool korean = pack == 4 && dw3::KrLayout();
    const bool cells = Cells(s);
    for (int scale = cells ? kPcBoxCell : kPcBoxScale;; scale--) {
        auto fits = [&](const std::string& t) {
            return (cells ? int(Letters(t.c_str())) * scale : k.Width(t.c_str(), 0x280, scale)) <= kPcBoxW - 14;
        };
        lines.clear();
        bool ok = true;
        for (std::string rest = s; !rest.empty();) {
            size_t cut = fits(rest) ? rest.size() : 0, skip = 0;
            for (size_t i = 0; cut != rest.size() && i < rest.size();) {
                const uint8_t c = uint8_t(rest[i]);
                const size_t n = pack >= 3 && ((c >= 0x81 && c <= 0x9F) || c >= 0xE0) ? 2 : 1;
                const int two = n == 2 && i + 1 < rest.size() ? c << 8 | uint8_t(rest[i + 1]) : 0;
                const bool space = c == ' ' || (korean && two == 0x8840);
                // (Korean between words; Japanese and Chinese between any letters, but no line starts with 、 。 ，)
                const bool may = two && !korean && (pack == 3 ? two != 0x8141 && two != 0x8142 : two != 0x8840);
                if ((space || may) && i) {
                    if (!fits(rest.substr(0, i))) break;
                    cut = i, skip = space ? n : 0;
                }
                i += n;
            }
            if (!cut) cut = rest.size(), ok = false;   // (a word wider than the box)
            lines.push_back(rest.substr(0, cut));
            rest = rest.substr(std::min(rest.size(), cut + skip));
        }
        if ((ok && lines.size() <= size_t(kPcBoxLines)) || scale <= 9) return scale;
    }
}

// words in a text colour of ours (rgb a letter's colour), in the game's font
void PcText(Pk& k, const char* s, int x, int y, int scale, int line, const uint8_t (&rgb)[3], uint8_t a) {
    const uint32_t from = k.at;
    k.Text(s, x, y, scale, line, 0x280, 0x18, -1, false, a);
    for (uint32_t c = from; c + kLetterSize <= k.at; c += kLetterSize)
        for (uint32_t v = 0; v < 4; v++)
            for (uint32_t j = 0; j < 3; j++) G<uint8_t>(c + 0x70 + v * 0x18 + j) = rgb[j];
}

// the green box right of the heading with a row's words (the white of the Options' picture 8, tinted): PC OPTIONS' rows,
// Settings' LANGUAGE and VOCALS
void GreenBox(Pk& k, const std::string& want, uint8_t a) {
    const uint64_t p8 = OptionsTex(8);
    auto fill = [&](int x, int y, int w, int h, uint8_t r, uint8_t gg, uint8_t b, int alpha) {
        k.Sprite(p8, 38, 371, 235, 2, 2, x, y, w, h, r, gg, b, uint8_t(alpha * a / 0x80));
    };
    fill(kPcBoxX, kPcBoxY, kPcBoxW, kPcBoxH, 4, 26, 10, 0x58);
    fill(kPcBoxX, kPcBoxY, kPcBoxW, 1, 30, 55, 30, 0x60), fill(kPcBoxX, kPcBoxY + kPcBoxH - 1, kPcBoxW, 1, 30, 55, 30, 0x60);
    fill(kPcBoxX, kPcBoxY + 1, 1, kPcBoxH - 2, 30, 55, 30, 0x60), fill(kPcBoxX + kPcBoxW - 1, kPcBoxY + 1, 1, kPcBoxH - 2, 30, 55, 30, 0x60);
    static std::string shown;   // (worked out once a text, in the language's font)
    static uint32_t font = ~0u;
    const uint32_t now = dw3::ServedPack() * 2 + (dw3::KrLayout() ? 1 : 0);
    static std::vector<std::string> lines;
    static int scale = kPcBoxScale;
    if (want != shown || now != font) scale = PcLines(k, want, lines), shown = want, font = now;
    static constexpr uint8_t kWhite[3] = {0x74, 0x74, 0x74};
    const int lh = lines.size() > 2 ? 17 : 20;
    for (size_t i = 0; i < lines.size(); i++)
        PcText(k, lines[i].c_str(), kPcBoxX + 7, kPcBoxY + (kPcBoxH - lh * int(lines.size())) / 2 + lh * int(i), scale,
               Cells(want) ? scale : lh, kWhite, a);
}

void RunKeys(X86Context& ctx);
void RunPc(X86Context& ctx) {
    dw3::MenuHover hover;
    PcExtents();
    g_pc.rows.clear();
    // (XL's rows only with XL installed; WARRIOR ITEMS, the Xbox's Warrior bodyguard's too, with the bodyguard rows:
    // under BODYGUARDS, the user 4 Dec 2026)
    g_pc.rows.push_back(kPHigh);   // (first: the user, 23 Dec 2026)
    g_pc.rows.push_back(kPShadows);
    g_pc.rows.push_back(kPQuality);
    if (KeysOn()) g_pc.rows.push_back(kPKeys);
    for (int id = 0; id < kPWarrior; id++) {
        if (id < kPBodyguards || dw3::XlInstalled()) g_pc.rows.push_back(id);
        if (id == kPGauge) g_pc.rows.push_back(kPMenus);
        if (id == (dw3::XlInstalled() ? kPBodyguards : kPBodyguards - 1)) g_pc.rows.push_back(kPWarrior);
    }
    g_pc.cur = g_pc.top = 0, g_pc.help_shown = -1;
    g_modal = kPc;
    LOGI("xl options: PC OPTIONS");
    PcHelp(ctx);
    Fade(ctx, kScrList, kScrPc, 16);
    const int n = int(g_pc.rows.size());
    for (;;) {
        if (Quit()) break;
        // the mouse pointing at a row (src/game/menu_mouse.cpp)
        const int at = hover.Row(dw3::kMenuCentred, 0, 560, kPcRowY, kPcRowStep, kPcRowStep, std::min(kPcShown, n - g_pc.top));
        if (at >= 0 && g_pc.top + at != g_pc.cur) {
            g_pc.cur = g_pc.top + at;
            Sound(ctx, kMove);
        }
        // ... a click on ▲ / ▼: the list three rows on, the cursor kept on a row shown; ... and a click on a row's value: a choice's orb or word that one, the arrow before a value back, the value or the
        // arrow after it on
        float mx, my;
        bool clicked = false, back = false, on = false;
        const bool over = hover.At(dw3::kMenuCentred, mx, my, clicked);
        const bool more = over && mx >= kPcMoreX - 6 && mx < kPcMoreX + 24;
        const bool more_up = more && g_pc.top > 0 && my >= kPcMoreUp - 8 && my < kPcMoreUp + 20;
        const bool more_down = more && g_pc.top + kPcShown < n && my >= kPcMoreDown - 8 && my < kPcMoreDown + 20;
        if (more_up || more_down) {
            input::MenuClickTaken();
            if (clicked) {
                g_pc.top = std::clamp(g_pc.top + (more_up ? -kPcMoreStep : kPcMoreStep), 0, n - kPcShown);
                g_pc.cur = std::clamp(g_pc.cur, g_pc.top, g_pc.top + kPcShown - 1);
                Sound(ctx, kMove);
            }
        } else if (over && mx >= kPcOrbX[0] - 2 && mx < 580 && my >= kPcRowY) {
            const int r = int(my - kPcRowY) / kPcRowStep;
            if (r < std::min(kPcShown, n - g_pc.top)) {
                input::MenuClickTaken();
                if (clicked) {
                    g_pc.cur = g_pc.top + r;
                    const int pid = g_pc.rows[size_t(g_pc.cur)];
                    if (pid == kPKeys) on = mx < float(kPcArrowR + 24);
                    else if (kPcItems[pid].n == 2) on = PcGet(pid) != (mx < float(kPcOrbX[1]) ? 0 : 1);
                    else if (mx < float(kPcArrowR + 24)) back = mx < float(kPcArrowL + 24), on = !back;
                }
            }
        }
        const int id = g_pc.rows[size_t(g_pc.cur)];
        const bool left = back || Repeat(ctx, kLeft), right = !left && (on || Repeat(ctx, kRight));
        if (Repeat(ctx, kUp)) {
            g_pc.cur = (g_pc.cur + n - 1) % n;
            Sound(ctx, kMove);
        } else if (Repeat(ctx, kDown)) {
            g_pc.cur = (g_pc.cur + 1) % n;
            Sound(ctx, kMove);
        } else if (id == kPKeys && (on || Press(ctx, kOk))) {
            Sound(ctx, kChange);
            RunKeys(ctx);
            if (Quit()) break;
        } else if ((left || right) && id != kPKeys) {
            if (PcEnabled(id)) {
                const int m = kPcItems[id].n, v = PcGet(id);
                int to = right ? (v + 1) % m : (v + m - 1) % m;
                if (id == kPIcons && to == 2 && !dw3::ButtonIconsReady()) to = right ? 3 : 1;   // (no PLAYSTATION pictures)
                PcSet(id, to);
                app::Save();
                LOGI("xl options: PC OPTIONS item %d = %d", id, to);
                Sound(ctx, kMove);
            } else {
                Sound(ctx, kError);
            }
        } else if (Press(ctx, kCancel)) {
            Sound(ctx, kBack);
            break;
        }
        if (g_pc.cur < g_pc.top) g_pc.top = g_pc.cur;
        if (g_pc.cur >= g_pc.top + kPcShown) g_pc.top = g_pc.cur - kPcShown + 1;
        PcHelp(ctx);
        Frame(ctx);
    }
    if (!Quit()) Fade(ctx, kScrPc, kScrList, 16);
    g_modal = kNone;
    const uint32_t hid = R32(M() + kHelpId);
    if (hid < 0x30) Help(ctx, R32(kHelpStrings + 4 * hid));
}

// a picture 192 wide with its right end moved to the bars' (its left part, a column of it widened, its end)
void PcWide(Pk& k, uint64_t tex, int z, int u, int v, int y, int right) {
    const int mid = 24 + kPcRight - right;
    k.Grey(tex, z, u, v, 96, 40, 0, y, 96, kPcRowH, 0x80);
    k.Grey(tex, z, u + 96, v, 24, 40, 96, y, mid, kPcRowH, 0x80);
    k.Grey(tex, z, u + 120, v, 72, 40, 96 + mid, y, 72, kPcRowH, 0x80);
}
constexpr uint8_t kChosen[3] = {0x72, 0x6C, 0x10}, kOther[3] = {0x60, 0x60, 0x60};
// a row's bar, its highlight, and its label between the ring (its inner edge there) and the bar's end, narrowed where
// it is longer
void PcBar(Pk& k, int label, int y, int arc, bool hl) {
    PcWide(k, OptionsTex(9), 32, 272, 288, y, 188);
    if (hl) PcWide(k, OptionsTex(5), 34, 0, 320, y, 185);   // (0x1B9's)
    if (label == kPcMenusLabel && !MenusLabelOn()) {
        static constexpr uint8_t kLabel[3] = {0x74, 0x74, 0x74};
        PcText(k, "Menu Height", (arc + kPcRight - k.Width("Menu Height", 0x280, 13)) / 2, y + 8, 13, 20, kLabel, 0x80);
        return;
    }
    const PcSpan& sp = g_pc_span[label];
    const int room = kPcRight - arc - 16, w = std::min(sp.w, room);
    k.Sprite(PcTex(0), 38, sp.x, kPcLabelY + kPcLabelH * label, sp.w, kPcLabelH, (arc + kPcRight - w) / 2, y + 8, w,
             kPcLabelH, 0x80, 0x80, 0x80, 0x80);
}
// two choices with the Options' orbs, v the chosen one
void PcOrbs(Pk& k, const char* const* words, int v, int y, int arc, uint8_t a) {
    const uint64_t p8 = OptionsTex(8);
    const bool onoff = !std::strcmp(words[0], "On");
    int sc = 14;   // (both words at one size: smaller where one would reach the next orb or the ring)
    while (!onoff && sc > 9 && (k.Width(words[0], 0x280, sc) > kPcOrbX[1] - kPcOrbX[0] - 40 ||
                                k.Width(words[1], 0x280, sc) > 640 - arc - 8 - kPcOrbX[1] - 38)) sc--;
    for (int c = 0; c < 2; c++) {
        const int x = kPcOrbX[c];
        const bool chosen = c == v;
        k.Grey(p8, 36, 112, 64, 32, 32, x, y + 2, 32, 32, a);
        if (chosen) k.Grey(p8, 37, 112, 32, 32, 32, x, y + 2, 32, 32, a);
        if (onoff) k.Grey(OptionsTex(chosen ? 6 : 4), 36, 0, c ? 96 : 72, 96, 24, x + (c ? 36 : dw3::ServedPack() ? 35 : 31), y + 6, 96, 24, a);
        else PcText(k, words[c], x + 38, y + 7 + (14 - sc) / 2, sc, 21 - (14 - sc), chosen ? kChosen : kOther, a);
    }
}
// ◀ value ▶
void PcArrows(Pk& k, const char* s, int y, uint8_t a) {
    const uint64_t p8 = OptionsTex(8);
    k.Grey(p8, 36, 128, 0, 16, 24, kPcArrowL, y + 6, 16, 24, a);
    k.Grey(p8, 36, 144, 0, 16, 24, kPcArrowR, y + 6, 16, 24, a);
    PcText(k, s, (kPcArrowL + 16 + kPcArrowR - k.Width(s, 0x280, 14)) / 2, y + 7, 14, 21, kChosen, a);
}

void DrawPc(X86Context& ctx, Pk& k) {
    (void)ctx;
    if (!g.pc_tex || g_pc.rows.empty()) return;
    k.Sprite(PcTex(2), 38, 0, 0, kPcHeadW, 32, 56, 22, kPcHeadW, 32, 0x80, 0x80, 0x80, 0x80);   // the heading (0x17's place)
    const uint64_t p8 = OptionsTex(8);
    const int n = int(g_pc.rows.size());
    for (int i = 0; i < kPcShown && g_pc.top + i < n; i++) {
        const int id = g_pc.rows[size_t(g_pc.top + i)];
        const int y = kPcRowY + kPcRowStep * i;
        PcBar(k, PcLabel(id), y, kPcArc[i], g_pc.top + i == g_pc.cur);
        const uint8_t a = PcEnabled(id) ? 0x80 : 0x38;
        const PcItem& it = kPcItems[id];
        const int v = std::clamp(PcGet(id), 0, it.n - 1);
        if (id == kPKeys) PcText(k, it.words[0], (kPcArrowL + 16 + kPcArrowR - k.Width(it.words[0], 0x280, 14)) / 2, y + 7, 14, 21, kChosen, a);
        else if (it.n == 2) PcOrbs(k, it.words, v, y, kPcArc[i], a);
        else PcArrows(k, it.words[v], y, a);
    }
    // more rows above / below: ▲ ▼ at the bars' ends
    if (g_pc.top > 0) k.Grey(p8, 36, 90, 57, 20, 12, kPcMoreX, kPcMoreUp, 20, 12, 0x80);
    if (g_pc.top + kPcShown < n) k.Grey(p8, 36, 90, 73, 20, 12, kPcMoreX, kPcMoreDown, 20, 12, 0x80);
    GreenBox(k, dw3::GermanFormat(kPcItems[g_pc.rows[size_t(g_pc.cur)]].help), 0x80);   // the row's words
}
}  // namespace

// ---- PC OPTIONS > CONTROLS: the keyboard and mouse (the user, 24 Dec 2026: a page as Dynasty Warriors 4 Hyper's) ----
// KEYS FOR battle or menus (the port keeps two layouts), the mouse's speed and direction, then each action with its
// two keys, a list that scrolls, and DEFAULT. A on a key waits for the new one (5 seconds, then the old one stays; a
// controller's B too), X takes it away; the mouse does it all by clicks. A key in use elsewhere changes places
// (input::SetKey). Saved in settings.toml's [keyboard], as F1's Keyboard and mouse window, which has every button.
// The battle's eight functions are on the buttons the game's own CONTROLLER page puts them on for port 1: [0x246A08],
// 16 function codes a port, by the slot 0x43830 gives a button (its bit, input::Control's number: A 8 ... right
// trigger 15); the codes in that page's order at 0x245DA8 (its words: ATTACK, CHARGE, MUSOU, JUMP, GUARD/SHIFT,
// NAME/HEALTH, BOW, MAP).
namespace {
constexpr uint32_t kFunctions = 0x246A08, kFunctionCodes = 0x245DA8;
constexpr int kFunction = 0x100;   // KeyAction::control: a function, + its number
constexpr uint8_t kButtonSlot[8] = {14, 13, 15, 12, 9, 8, 10, 11};   // (0x43830 for bits 8-15)
struct KeyAction {
    const char* name;
    int control;
};
constexpr KeyAction kBattleActions[] = {
    {"Left", input::kLeftStickLeft}, {"Right", input::kLeftStickRight}, {"Forward", input::kLeftStickUp},
    {"Backward", input::kLeftStickDown}, {"Attack", kFunction + 0}, {"Charge", kFunction + 1}, {"Musou", kFunction + 2},
    {"Jump", kFunction + 3}, {"Guard / Shift", kFunction + 4}, {"Bow", kFunction + 6}, {"Name / Health", kFunction + 5},
    {"Map", kFunction + 7}, {"Pause", input::kStart},
    // (the camera's: with the right stick turning it only)
    {"Camera Left", input::kRightStickLeft}, {"Camera Right", input::kRightStickRight},
    {"Camera Up", input::kRightStickUp}, {"Camera Down", input::kRightStickDown}};
constexpr KeyAction kMenuActions[] = {
    {"Left", input::kDpadLeft}, {"Right", input::kDpadRight}, {"Up", input::kDpadUp}, {"Down", input::kDpadDown},
    {"Confirm", input::kA}, {"Cancel", input::kB}, {"Previous Page", input::kLeftTrigger},
    {"Next Page", input::kRightTrigger}, {"X Button", input::kX}, {"Y Button", input::kY}, {"Start", input::kStart},
    {"Back", input::kBack}};
constexpr int kKeysTop = 3;   // the rows over the actions: KEYS FOR, MOUSE SPEED, INVERT MOUSE
constexpr int kKeysShown = 8, kKeysHeadRowY = 175, kKeysRowY = 198, kKeysRowStep = 20, kKeysDefaultY = 370;
constexpr int kKeysX[3] = {92, 280, 430}, kKeysCellW = 142, kKeysRight = 576;
constexpr int kKeysUpX = 178, kKeysUpY = kKeysHeadRowY + 4;   // ▲ beside ACTION, ▼ under the list
constexpr int kKeysDownX = 104, kKeysDownY = kKeysRowY + kKeysRowStep * kKeysShown + 1;
constexpr uint32_t kX = 0x400;
constexpr uint64_t kKeysWaitMs = 5000;
struct KeysPage {
    bool menu = false;        // the menus' keys shown
    int row = 0, col = 0, top = 0;
    bool waiting = false;     // for a key, for the cell the cursor is on
    uint64_t since = 0;       // ... from then (ms)
    bool needed = false;      // the last change was one the menus can't do without: said in the box
    int help = -1;
} g_keys;

int KeysActions() {
    if (g_keys.menu) return int(std::size(kMenuActions));
    return int(std::size(kBattleActions)) - (dw3::CameraStick() ? 0 : 4);
}
const KeyAction& KeysAction(int i) { return g_keys.menu ? kMenuActions[i] : kBattleActions[i]; }
int KeysControl(int i) {   // the button an action is on now (-1: the CONTROLLER page has it nowhere)
    const int c = KeysAction(i).control;
    if (c < kFunction) return c;
    const uint32_t code = R32(kFunctionCodes + 4 * uint32_t(c - kFunction));
    for (int b = 0; b < 8; b++)
        if (R32(kFunctions + 4 * uint32_t(kButtonSlot[b])) == code) return 8 + b;
    return -1;
}
uint64_t KeysNow() {
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
void KeysHelp(X86Context& ctx) {
    const int at = g_keys.row - kKeysTop, n = KeysActions();
    const int want = g_keys.waiting ? 107 : at >= 0 && at < n ? 106 : at == n ? 9 : 0xD;
    if (want == g_keys.help) return;
    g_keys.help = want;
    Help(ctx, want >= 100 ? g.help[want - 100] : R32(kHelpStrings + 4 * uint32_t(want)));
}
void KeysWait(bool on) {
    input::CaptureKeys(on);
    g_keys.waiting = on, g_keys.since = KeysNow();
}
// a key put on the cell the cursor is on (0: taken away)
bool KeysPut(uint8_t vk) {
    const int at = g_keys.row - kKeysTop, c = KeysControl(at);
    if (c < 0 || !input::SetKey(g_keys.menu, input::Control(c), g_keys.col, vk)) {
        g_keys.needed = c >= 0;
        return false;
    }
    app::Save();
    LOGI("xl options: CONTROLS %s %s, key %d = %s", g_keys.menu ? "menus" : "battle", KeysAction(at).name, g_keys.col + 1,
         input::KeyText(vk));
    return true;
}

void RunKeys(X86Context& ctx) {
    dw3::MenuHover hover;
    g_keys = KeysPage{};
    g_modal = kKeyPage;
    LOGI("xl options: CONTROLS");
    KeysHelp(ctx);
    Fade(ctx, kScrPc, kScrKeys, 16);
    for (;;) {
        if (Quit()) break;
        const Mouse mouse(hover);   // (also while waiting: the click that is the new key is none of the page's)
        if (g_keys.waiting) {
            const uint8_t vk = input::CapturedKey();
            if (vk && vk != 0x73) {   // (F4 is the frame counter's)
                const bool ok = KeysPut(vk);
                KeysWait(false);
                Sound(ctx, ok ? kChange : kError);
            } else if (KeysNow() - g_keys.since >= kKeysWaitMs || Press(ctx, kCancel)) {
                KeysWait(false);
                Sound(ctx, kBack);
            }
            KeysHelp(ctx);
            Frame(ctx);
            continue;
        }
        const int n = KeysActions(), last = kKeysTop + n, shown = std::min(n, kKeysShown);
        // the mouse: what it points at, a row and a key's column
        int row = -1, col = g_keys.col;
        if (mouse.In(0, kPcRowY, 580, kPcRowStep * kKeysTop)) row = (int(mouse.y) - kPcRowY) / kPcRowStep;
        else if (mouse.In(kKeysX[0], kKeysRowY, kKeysRight - kKeysX[0], kKeysRowStep * shown)) {
            row = kKeysTop + g_keys.top + (int(mouse.y) - kKeysRowY) / kKeysRowStep;
            col = mouse.x >= float(kKeysX[2] - 6) ? 1 : mouse.x >= float(kKeysX[1] - 6) ? 0 : col;
        } else if (mouse.In(0, kKeysDefaultY, 288, kPcRowH)) row = last;
        if (mouse.moved && row >= 0 && (row != g_keys.row || col != g_keys.col)) {
            if (row != g_keys.row) Sound(ctx, kMove);
            g_keys.row = row, g_keys.col = col, g_keys.needed = false;
        }
        bool enter = false, left = false, right = false;
        const bool up_on = g_keys.top > 0 && mouse.In(kKeysUpX - 8, kKeysUpY - 6, 36, 24);
        const bool down_on = g_keys.top + kKeysShown < n && mouse.In(kKeysDownX - 8, kKeysDownY - 1, 36, 14);
        const bool value = row >= 0 && row < kKeysTop && mouse.x >= float(kPcOrbX[0] - 2);
        const bool key = row >= kKeysTop && row < last && mouse.x >= float(kKeysX[1] - 6);
        if (up_on || down_on || value || key || row == last) {
            input::MenuClickTaken();
            if (mouse.clicked) {
                if (up_on || down_on) {
                    g_keys.top = std::clamp(g_keys.top + (up_on ? -kPcMoreStep : kPcMoreStep), 0, n - kKeysShown);
                    if (g_keys.row >= kKeysTop && g_keys.row < last)
                        g_keys.row = std::clamp(g_keys.row, kKeysTop + g_keys.top, kKeysTop + g_keys.top + kKeysShown - 1);
                    Sound(ctx, kMove);
                } else {
                    g_keys.row = row, g_keys.col = col;
                    if (row == 1) {
                        left = mouse.x < float(kPcArrowL + 24), right = !left && mouse.x < float(kPcArrowR + 24);
                    } else if (row < kKeysTop) {   // an orb, or its word: that one
                        right = (mouse.x >= float(kPcOrbX[1])) != (row == 0 ? g_keys.menu : !input::MouseInvert());
                    } else {
                        enter = true;
                    }
                }
            }
        }
        enter = enter || Press(ctx, kOk);
        left = left || Repeat(ctx, kLeft), right = !left && (right || Repeat(ctx, kRight));
        const int was = g_keys.row, at = g_keys.row - kKeysTop;
        if (Repeat(ctx, kUp)) {
            g_keys.row = (g_keys.row + last) % (last + 1);
        } else if (Repeat(ctx, kDown)) {
            g_keys.row = (g_keys.row + 1) % (last + 1);
        } else if (left || right) {
            if (g_keys.row == 0) {
                g_keys.menu = !g_keys.menu, g_keys.top = 0;
            } else if (g_keys.row == 1) {   // tens of a percent
                uint32_t& speed = input::MouseSensitivity();
                const int to = std::clamp((int(speed) / 10 + (right ? 1 : -1)) * 10, 10, 400);
                if (to != int(speed)) speed = uint32_t(to), app::Save();
            } else if (g_keys.row == 2) {
                input::MouseInvert() = !input::MouseInvert(), app::Save();
            } else if (at < n) {
                g_keys.col = 1 - g_keys.col;
            }
            if (at < n) Sound(ctx, kMove);
            g_keys.needed = false;
        } else if (enter && at >= 0 && at < n) {
            g_keys.needed = false;
            if (KeysControl(at) >= 0) KeysWait(true), Sound(ctx, kChange);
            else Sound(ctx, kError);
        } else if (enter && at == n) {
            input::ResetKeys(g_keys.menu);
            app::Save();
            LOGI("xl options: CONTROLS %s keys back to the default", g_keys.menu ? "menus'" : "battle's");
            Sound(ctx, kChange);
        } else if (at >= 0 && at < n && Press(ctx, kX)) {
            Sound(ctx, KeysPut(0) ? kChange : kError);
        } else if (Press(ctx, kCancel)) {
            Sound(ctx, kBack);
            break;
        }
        if (g_keys.row != was) {
            Sound(ctx, kMove);
            g_keys.needed = false;
        }
        if (const int now = g_keys.row - kKeysTop; now >= 0 && now < KeysActions())
            g_keys.top = std::clamp(g_keys.top, std::max(0, now - kKeysShown + 1), now);
        KeysHelp(ctx);
        Frame(ctx);
    }
    if (g_keys.waiting) KeysWait(false);
    if (!Quit()) Fade(ctx, kScrKeys, kScrPc, 16);
    g_modal = kPc, g_pc.help_shown = -1;
}

void DrawKeys(Pk& k) {
    if (!g.pc_tex) return;
    const uint64_t p8 = OptionsTex(8);
    static constexpr uint8_t kLit[3] = {0x74, 0x74, 0x74};
    const int n = KeysActions(), last = kKeysTop + n;
    k.Sprite(PcTex(2), 38, 0, kKeysHeadY, kPcHeadW, 32, 56, 22, kPcHeadW, 32, 0x80, 0x80, 0x80, 0x80);
    static constexpr const char* kFor[2] = {"Battle", "Menus"};
    static constexpr const char* kOnOff[2] = {"On", "Off"};
    auto y = [](int i) { return kPcRowY + kPcRowStep * i; };
    PcBar(k, kKeysForLabel, y(0), kPcArc[0], g_keys.row == 0);
    PcOrbs(k, kFor, g_keys.menu ? 1 : 0, y(0), kPcArc[0], 0x80);
    PcBar(k, kKeysSpeedLabel, y(1), kPcArc[1], g_keys.row == 1);
    char speed[16];
    std::snprintf(speed, sizeof(speed), "%u%%", unsigned(input::MouseSensitivity()));
    PcArrows(k, speed, y(1), 0x80);
    PcBar(k, kKeysInvertLabel, y(2), kPcArc[2], g_keys.row == 2);
    PcOrbs(k, kOnOff, input::MouseInvert() ? 0 : 1, y(2), kPcArc[2], 0x80);
    // the columns' titles, a line under them, the actions
    for (int c = 0; c < 3; c++) {
        const PcSpan& sp = g_pc_span[kKeysActionLabel + c];
        k.Sprite(PcTex(0), 38, sp.x, kPcLabelY + kPcLabelH * (kKeysActionLabel + c), sp.w, kPcLabelH, kKeysX[c], kKeysHeadRowY,
                 sp.w, kPcLabelH, 0x80, 0x80, 0x80, 0x80);
    }
    k.Sprite(p8, 34, 371, 235, 2, 2, kKeysX[0], kKeysRowY - 4, kKeysRight - kKeysX[0], 1, 0x50, 0x50, 0x50, 0x60);
    const input::KeyLayout& keys = input::CurrentKeys(g_keys.menu);
    for (int i = 0; i < kKeysShown && g_keys.top + i < n; i++) {
        const int at = g_keys.top + i, ry = kKeysRowY + kKeysRowStep * i, control = KeysControl(at);
        const bool hl = g_keys.row == kKeysTop + at;
        if (hl) {
            k.Sprite(p8, 34, 371, 235, 2, 2, kKeysX[0] - 6, ry, kKeysRight - kKeysX[0] + 6, kKeysRowStep, 0x18, 0x2A, 0x60, 0x40);
            k.Sprite(p8, 35, 371, 235, 2, 2, kKeysX[1 + g_keys.col] - 6, ry, kKeysCellW, kKeysRowStep, 0x20, 0x40, 0x80, 0x60);
        }
        PcText(k, KeysAction(at).name, kKeysX[0], ry, 14, 20, hl ? kLit : kOther, 0x80);
        for (int c = 0; c < 2; c++) {
            const bool cell = hl && c == g_keys.col, wait = cell && g_keys.waiting;
            const uint8_t vk = control < 0 ? 0 : keys.keys[control][c];
            // (waiting: the words blink)
            const uint8_t a = wait && (KeysNow() - g_keys.since) % 600 >= 400 ? 0x30 : 0x80;
            PcText(k, wait ? "Press a key" : input::KeyText(vk), kKeysX[1 + c], ry, 14, 20, cell ? kChosen : vk ? kLit : kOther, a);
        }
    }
    if (g_keys.top > 0) k.Grey(p8, 36, 90, 57, 20, 12, kKeysUpX, kKeysUpY, 20, 12, 0x80);
    if (g_keys.top + kKeysShown < n) k.Grey(p8, 36, 90, 73, 20, 12, kKeysDownX, kKeysDownY, 20, 12, 0x80);
    PcBar(k, kKeysDefaultLabel, kKeysDefaultY, 88, g_keys.row == last);
    // the green box
    std::string words;
    const int at = g_keys.row - kKeysTop;
    if (g_keys.waiting) {
        const uint64_t gone = std::min(KeysNow() - g_keys.since, kKeysWaitMs - 1);
        words = std::string(KeysAction(at).name) + ": press the new key or button (" +
                std::to_string((kKeysWaitMs - gone + 999) / 1000) + ")";
    } else if (g_keys.needed) {
        words = dw3::GermanFormat("The menus need a key for this. Choose another one first");
    } else {
        words = dw3::GermanFormat(g_keys.row == 0   ? "Battles and menus have keys of their own"
                                  : g_keys.row == 1 ? "How fast the mouse turns the camera and aims the bow"
                                  : g_keys.row == 2 ? "Turns the mouse's up and down around"
                                  : at < n && KeysControl(at) < 0 ? "No button does this. See the Controller page"
                                  : at < n          ? "A key used by another action changes places with it"
                                  : g_keys.menu     ? "Puts the menu keys back as they came"
                                                    : "Puts the battle keys back as they came");
    }
    GreenBox(k, words, 0x80);
}
}  // namespace

// [[hook]] at 0xA3D7D, the Settings draw's highlight (0xA3A90 case 2: edx the highlighted row's bar y, pushed for
// 0x9B1E0): on PC OPTIONS, its row's y (its descriptor id is DEFAULT's bar)
void Dw3PcRowHighlight(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi == 2 && g_pcrow.on && int(R32(M() + kCursor)) == g_pcrow.row) ctx.edx = uint32_t(g_pcrow.y_row);
}

// for the mouse (src/game/menu_mouse.cpp): the list's rows now, and PC OPTIONS' row on the Settings page
int dw3::OptionsListRows() { return Rows(Mode()); }
uint32_t dw3::GalleryLast() { return g_gal.set == 1 && Xtreme() ? uint32_t(kXtremeTop) : 16u; }
bool dw3::OptionsPcRow(int row, int& y) {
    if (!g_pcrow.on || row != g_pcrow.row) return false;
    y = g_pcrow.y_row;
    return true;
}

// ... DIFFICULTY's orbs (their middles) in their values' order, and whether a row is LANGUAGE's or VOCALS' (arrows)
int dw3::OptionsDifficulty(int* x, int* y) {
    const int n = RowValues();
    for (int i = 0; i < n; i++) x[i] = Lay(n).ring_x[i] + 16, y[i] = Lay(n).ring_y[i] + 16;
    return n;
}
bool dw3::OptionsArrows(uint32_t screen, uint32_t row) { return LangRowTakesRing(screen, row); }

// [[hook]] at 0xA8A8E, the Settings input (0xA8950) with A pressed, before the row's item runs: on PC OPTIONS, its
// page; on_true 0xA8AD4 (pop edi / esi / ebx, ret) with eax 0 (the screen stays)
bool Dw3PcRowEnter(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(M() + kScreen) != 2 || !g_pcrow.on || int(R32(M() + kCursor)) != g_pcrow.row || !PcOn()) return false;
    Sound(ctx, kChange);
    RunPc(ctx);
    ctx.eax = 0;
    return true;
}

bool LangRowTakesRing(uint32_t screen, uint32_t row) {
    return screen == 2 && ((row == kLangRow && LangRowOn()) || (row == 2 && VocRowOn()));
}


// [[hook]] at 0x9BC0C, the Options bank's loader (0x9BBF0) with the bank read (ebx), before its pictures are
// converted: in English, LANGUAGE over picture 4's SUBTITLES label (xl\runan\lang_labels.bin,
// tools\xl\make_lang_labels.py: "LBLS", u32 n, n x {u32 w, h, box u, v, w, h, crc32 of the box's packed rows, the new
// rows}), laid only where the box holds the stock picture's bytes; a PAL pack's bank has its own (port_german.py)
namespace {
uint32_t Crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
}  // namespace
void Dw3XlOptBankLoaded(X86Context& ctx, uint8_t* base) {
    (void)base;
    static std::vector<uint8_t> lbl;
    static bool tried = false;
    if (!tried) {
        tried = true;
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "lang_labels.bin", std::ios::binary);
        lbl.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (lbl.size() < 8 || std::memcmp(lbl.data(), "LBLS", 4)) lbl.clear();
    }
    if (lbl.empty() || dw3::ServedPack() || !LangRowOn()) return;
    uint32_t pic = CallGuest(ctx, 0xD88A0, {ctx.ebx, 4});
    if (!pic) return;
    const uint8_t* t = static_cast<const uint8_t*>(::kernel::HostPtr(pic));
    if (std::memcmp(t, "TIM2", 4) || t[16 + 19] != 4) return;   // (a 4-bit picture)
    uint16_t hdr, w, h;
    std::memcpy(&hdr, t + 16 + 12, 2), std::memcpy(&w, t + 16 + 20, 2), std::memcpy(&h, t + 16 + 22, 2);
    uint32_t n = 0;
    std::memcpy(&n, lbl.data() + 4, 4);
    size_t at = 8;
    for (uint32_t i = 0; i < n && at + 28 <= lbl.size(); i++) {
        uint32_t e[7];
        std::memcpy(e, lbl.data() + at, 28);
        size_t row = e[4] / 2, len = row * e[5];
        if (at + 28 + len > lbl.size()) break;
        const uint8_t* rep = lbl.data() + at + 28;
        at += 28 + len;
        if (e[0] != w || e[1] != h || e[2] + e[4] > w || e[3] + e[5] > h) continue;
        uint8_t* img = static_cast<uint8_t*>(::kernel::HostPtr(pic + 16 + hdr));
        std::vector<uint8_t> old(len);
        for (uint32_t y = 0; y < e[5]; y++) std::memcpy(&old[y * row], img + (e[3] + y) * (w / 2) + e[2] / 2, row);
        if (Crc32(old.data(), len) != e[6]) continue;
        for (uint32_t y = 0; y < e[5]; y++) std::memcpy(img + (e[3] + y) * (w / 2) + e[2] / 2, rep + y * row, row);
    }
}

void Dw3XlOptDrawPost(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_ls_hidden)   // the Xbox's list sprites back as they were
        for (uint32_t id = 5; id < 0x17; id++) W32(M() + kFlags + 4 * id, g_ls[id].flag);
    struct Done {
        ~Done() { g_ls_hidden = false, g_pk_used = 0; }
    } done;
    if (!g.ok || !g.end) return;
    Pk k(ctx);
    if (g_tr.t >= 0) {
        DrawScr(ctx, k, g_tr.from, g_tr.From());
        DrawScr(ctx, k, g_tr.to, g_tr.To());
    } else {
        Scr cur = g_modal == kReset   ? kScrReset
                  : g_modal == kPc    ? kScrPc
                  : g_modal == kKeyPage  ? kScrKeys
                  : g_modal == kSlots ? kScrSlots
                  : g_modal == kEditor ? (g_unit.screen == 0x14 ? kScrBody : kScrNames)
                                       : kScrList;
        DrawScr(ctx, k, cur, 1.0f);
    }
    if (g_gal.drawn) DrawGallery(ctx, k);   // the Movie Gallery's Xtreme set
    g_gal.drawn = false;
    DrawNovice(ctx, k);   // Settings > Difficulty's NOVICE
    g_nov.drawn = false;
    DrawLanguage(ctx, k);   // Settings > LANGUAGE
    DrawVocals(ctx, k);     // Settings > VOCALS
    DrawPcRow(ctx, k);      // Settings > PC OPTIONS
    k.Send();
}

namespace dw3 {
}  // namespace dw3
