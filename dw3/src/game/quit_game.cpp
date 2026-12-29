// QUIT GAME: an orb on the main menu that closes the game (PC only), in the place of XL's 7th orb. XL's main menu has
// ORIGINAL ("LOAD ORIGINAL") last in its ring, after OPTIONS: on the PS2 it asked "Data will be loaded from the Dynasty
// Warriors 3 disc. OK?" (SLUS_206.17 0x23F660, the game's yes / no box, NO first) and loaded the DW3 disc. Here the same
// orb, label and banner say QUIT GAME (XL content off: the base game's banner, the Xbox's own lettering and a disc,
// tools\xl\make_quit.py --base); confirmed, it asks with the menu's own yes / no box (NO first) and closes the
// game as closing the window does. It shows whether XL content is on or not.
//
// The Xbox's ring (orb loop 0x97890, its item list built by 0x96B90) has items 0 / 1 Continue (only with mid-game data),
// 2 Musou, 3 Free, 4 VS, 5 Challenge, 6 Data Base, 7 Options; QUIT GAME is item 8, last. With Continue that is 8 orbs,
// one more than the Xbox's per-orb storage holds:
// - the orb places (0x96F50 writes them, 16 bytes each from 0x452FA8: list index, x, y, size; 0x95A70 draws them) would
//   run into the item list at 0x453018: they live in memory of ours, and 0x96F50, whose 7 entry local arrays would
//   overflow too (its return address is past them), is done here;
// - the orb packets (0x453144, an orb's two frame buffers side by side) would run into 0x45317C / 0x453180 (the
//   NEW GAME / LOAD GAME bar's): ours, 8 orbs made (0x95D80), allocated (0x96A80), drawn (0x95A70) and freed (0x96D20);
// - the item list (0x453018), the orbs' pulse (0x453040) and their alpha (0x453128) stay where they are and grow to 8:
//   what lay at their 8th entries moves to memory of ours: the banner's next item (0x453034: 0x956D0, 0x958A0, 0x97140,
//   0x975A0) and the lettering's item (0x45305C: 0x956D0, 0x958A0, 0x975A0); 0x453144, the alpha's 8th, was the packets'.
// The pictures (tools\xl\make_quit.py, in xl\runan): the menu bank (linkdataUS 1258) gets quit_labels.tm2 for its
// picture 27 (the orb labels, rows of 32 lines: one more row) and quit_banners.tm2 for 24 (the banner lettering, rows of
// 112: one more row), so the game's own row arithmetic finds row 8; XL's ORIGINAL picture (the discs, quit_icon.tm2)
// goes past the bank in texture memory (the bank's end is moved past it, so the menu's release covers it) with a
// palette id of its own, and the banner reads it for item 8 (the bank's TEX0 per item, 0x598858 + 8n, has picture 39,
// the bar, at item 8).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& XlMode();   // src/game/xl_mode.cpp
bool GermanActive();   // src/game/lang_german.cpp
uint32_t ActivePackLanguage();   // 1 German, 2 French
uint32_t PackGeneration();   // src/game/lang_german.cpp: pack switches so far
std::filesystem::path GermanDir();
uint32_t ServedPack();   // 3: the Japanese pack's pictures (the LANGUAGE row's 日本語)
std::filesystem::path LangPackDir(uint32_t which);   // lang\<pack>
std::filesystem::path XlJpDir();   // src/game/lang_german.cpp: xl\runan\jp (the Japanese XL disc's menus), or empty
std::filesystem::path XlKrDir();   // src/game/lang_german.cpp: lang\korean\xlm (the Korean menus), or empty
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp: the pack's line for a port line, else en

namespace {

using ::kernel::CallGuest;
using ::kernel::CallGuest64;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kQuitItem = 8;
constexpr uint32_t kMaxOrbs = 8;
// the ring's data
constexpr uint32_t kItems = 0x453018, kCount = 0x453188, kIdle = 0x453094;
constexpr uint32_t kGeom = 0x23C660;   // 0x96F50's constants: +0 x centre, +4 y centre, +8 angle offset, +0x14, +0x18
// the menu bank (linkdataUS 1258, 40 pictures, palette ids 0x18 + n; TEX0 of picture n at 0x598760 + 8n)
constexpr uint32_t kTex = 0x598760;
constexpr uint32_t kBanners = 24, kLabels = 27, kOrbA = 26, kOrbB = 28;
constexpr uint32_t kIconId = 0x280;    // a palette id no screen uses (the stock game's go to 0x22F, the port's are 0x28D+)
constexpr uint32_t kFacesPlace = 10944;
// guest functions
constexpr uint32_t kConvert = 0xD8B50, kPacket = 0xC8B60, kSprite = 0xC9460, kMenuFrame = 0x97140;
constexpr uint32_t kFade = 0x66BA0, kFadeDone = 0x66B90;
constexpr uint32_t kMsgBox = 0x6CF10, kMsgText = 0x6CEE0, kMsgString = 0x6CDC0, kMsgChoice = 0x6CE60,
                   kMsgShow = 0x6CD80, kMsgState = 0x6CD70, kMsgAnswer = 0x6CE40, kMsgAnswerClear = 0x6CE50,
                   kMsgClose = 0x6D5B0;
// the floats 0x96F50 multiplies by: 2 pi, 1 / 360, -500
constexpr float kTwoPi = 6.2831854820251465f, kPerDegree = 0.0027777778450399637f, kDepth = -500.0f;

const char kQuestion[] = "Dynasty Warriors 3 will be closed. OK?";
const char kQuestionDe[] = "Dynasty Warriors 3 wird beendet. OK?";   // with German active (src/game/lang_german.cpp)
const char kQuestionFr[] = "Quitter Dynasty Warriors 3. OK ?";   // with French active
// with 日本語: "ゲームを終わります。よろしいですか？" in Shift-JIS (drawn by the kanji routine, src/game/lang_german.cpp;
// every character in the font: 了 is not, so not 終了)
const char kQuestionJa[] = "\x83\x51\x81\x5B\x83\x80\x82\xF0\x8F\x49\x82\xED\x82\xE8\x82\xDC\x82\xB7\x81\x42\x82\xE6\x82\xEB\x82\xB5\x82\xA2\x82\xC5\x82\xB7\x82\xA9\x81\x48";

constexpr uint32_t kTextRoom = 64;

struct State {
    bool tried = false, ok = false;
    uint32_t gen = 0;           // the pack generation the pictures and question are for
    uint32_t labels = 0, banners = 0, icon = 0;   // guest copies of the TIM2 files
    uint32_t banners_base = 0, icon_base = 0;     // the same with QUIT GAME's banner blank (XL content off)
    uint32_t next = 0, text = 0;
    uint32_t places = 0;        // 8 orb places, 16 bytes each (the Xbox's 0x452FA8)
    uint32_t packets = 0;       // 8 orbs x 2 buffers (the Xbox's 0x453144)
    uint32_t banner_next = 0;   // the Xbox's 0x453034
    uint32_t letters_item = 0;  // the Xbox's 0x45305C
    int swapped = 0;            // pictures 24 and 27 replaced in this bank load
    bool bank_ok = false;       // ... and the icon converted: the orb can be shown
    uint32_t icon_lo = 0, icon_hi = 0;
    bool added = false;         // the current ring has QUIT GAME
} g;

// a picture from xl\runan (the XL setup's, tools\xl\make_quit.py) or data (the base game's, make_quit.py --base:
// made from the Xbox disc alone, so QUIT GAME is there without XL too)
uint32_t Copy(const char* name) {
    std::error_code ec;
    // German active (src/game/lang_german.cpp): the pack's (the European release's German labels and banners, BEENDEN)
    std::filesystem::path p = dw3::ServedPack() == 3 ? dw3::LangPackDir(3) / name :
                              dw3::GermanActive()      ? dw3::GermanDir() / name :
                                                         std::filesystem::path();
    // (日本語 with XL's menus: the Japanese XL disc's banners, 再開 ... ゲーム終了: xl\runan\jp, tools\xl\port_japanese_xl.py)
    if (dw3::ServedPack() == 3) {
        const std::filesystem::path jp = dw3::XlJpDir();
        if (!jp.empty() && std::filesystem::exists(jp / name, ec)) p = jp / name;
    }
    // (한국어: the Korean menus' labels and banners, MUSSANG ... 게임 종료: lang\korean\xlm, tools\xl\port_japanese_xl.py)
    if (dw3::ServedPack() == 4) {
        const std::filesystem::path kr = dw3::XlKrDir();
        if (!kr.empty() && std::filesystem::exists(kr / name, ec)) p = kr / name;
    }
    if (p.empty() || !std::filesystem::exists(p, ec)) p = app::ExeDir() / "xl" / "runan" / name;
    if (!std::filesystem::exists(p, ec)) p = app::ExeDir() / "data" / name;
    std::ifstream f(p, std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 64 || std::memcmp(d.data(), "TIM2", 4)) return 0;
    uint32_t a = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 64);
    if (a) std::memcpy(::kernel::HostPtr(a), d.data(), d.size());
    return a;
}

// a 4-bit TIM2's transparent palette index (alpha 0), -1 none
int Clear4(uint32_t tim) {
    uint8_t* d = static_cast<uint8_t*>(::kernel::HostPtr(tim));
    uint32_t img, hdr;
    std::memcpy(&img, d + 16 + 8, 4);
    uint16_t h16;
    std::memcpy(&h16, d + 16 + 12, 2);
    hdr = h16;
    if (d[16 + 19] != 4 || (d[16 + 18] & 0x1F) != 3) return -1;   // 4-bit, 32-bit palette
    const uint8_t* pal = d + 16 + hdr + img;
    for (int i = 0; i < 16; i++)
        if (pal[4 * i + 3] == 0) return i;
    return -1;
}
// a copy of a 4-bit TIM2 with lines [y0, y1) set to its transparent index (0 if it has none)
uint32_t Blank(uint32_t tim, uint32_t size, int y0, int y1) {
    int t = Clear4(tim);
    if (t < 0) return 0;
    uint32_t a = mem::AllocSystem((size + 15) & ~15u, 64);
    if (!a) return 0;
    std::memcpy(::kernel::HostPtr(a), ::kernel::HostPtr(tim), size);
    uint8_t* d = static_cast<uint8_t*>(::kernel::HostPtr(a));
    uint16_t hdr, w, h;
    std::memcpy(&hdr, d + 16 + 12, 2);
    std::memcpy(&w, d + 16 + 20, 2);
    std::memcpy(&h, d + 16 + 22, 2);
    y1 = std::min<int>(y1, h);
    uint32_t line = w / 2u;
    for (int y = std::max(y0, 0); y < y1; y++) std::memset(d + 16 + hdr + uint32_t(y) * line, t | (t << 4), line);
    return a;
}
uint32_t SizeOf(uint32_t tim) {
    uint32_t tot;
    std::memcpy(&tot, ::kernel::HostPtr(tim + 16), 4);
    return 16 + tot;
}

// the pack's pictures and question (src/game/lang_german.cpp: a pack switched while the game runs)
const char* Question() {
    if (dw3::ServedPack() == 3) return kQuestionJa;
    if (dw3::ServedPack() == 4) return dw3::GermanFormat(kQuestion);   // (한국어: the Korean menus' formats.bin)
    const uint32_t pack = dw3::ActivePackLanguage();
    return pack == 2 ? kQuestionFr : pack == 1 ? kQuestionDe : kQuestion;
}
void Relang() {
    g.gen = dw3::PackGeneration();
    uint32_t labels = Copy("quit_labels.tm2"), banners = Copy("quit_banners.tm2");
    if (labels) g.labels = labels;
    if (banners) g.banners = banners;
    uint32_t base = Copy("quit_banners_base.tm2");   // (the base game's: a pack's own, else data's)
    if (base) g.banners_base = base;
    const char* q = Question();
    std::memcpy(::kernel::HostPtr(g.text), q, std::min<size_t>(std::strlen(q) + 1, kTextRoom));
    LOGI("quit game: QUIT GAME's pictures and question for the language now");
}

bool Ready() {
    if (g.tried) {
        if (g.ok && g.gen != dw3::PackGeneration()) Relang();
        return g.ok;
    }
    g.tried = true;
    g.gen = dw3::PackGeneration();
    g.labels = Copy("quit_labels.tm2");
    g.banners = Copy("quit_banners.tm2");
    g.icon = Copy("quit_icon.tm2");
    // the base game (XL content off): the Xbox's own lettering over MUSOU's kanji and a disc (data\, make_quit.py
    // --base); without those, XL's with QUIT GAME's banner row (lines 896-1007) and the whole icon blank
    g.banners_base = Copy("quit_banners_base.tm2");
    g.icon_base = Copy("quit_icon_base.tm2");
    if ((!g.banners_base || !g.icon_base) && g.banners && g.icon) {
        g.banners_base = Blank(g.banners, SizeOf(g.banners), 8 * 112, 9 * 112);
        g.icon_base = Blank(g.icon, SizeOf(g.icon), 0, 4096);
    }
    // the Xbox disc alone: no XL art, the base game's in both places (XL content can't be on)
    if (!g.banners) g.banners = g.banners_base;
    if (!g.icon) g.icon = g.icon_base;
    if (!g.labels || !g.banners || !g.icon) {
        LOGW("quit game: quit_labels.tm2 and the banners / icon missing in data and xl\\runan (tools\\xl\\make_quit.py), "
             "no QUIT GAME orb");
        return false;
    }
    g.next = mem::AllocSystem(16, 16);
    // German active: the question in German (no accented letter: the US text routine's ASCII is enough)
    const char* question = Question();
    size_t question_size = std::strlen(question) + 1;
    g.text = mem::AllocSystem(kTextRoom, 16);   // (room for every language's)
    g.places = mem::AllocSystem(16 * kMaxOrbs, 16);
    g.packets = mem::AllocSystem(8 * kMaxOrbs, 16);
    g.banner_next = mem::AllocSystem(16, 16);
    g.letters_item = g.banner_next + 4;
    if (!g.next || !g.text || !g.places || !g.packets || !g.banner_next) return false;
    std::memcpy(::kernel::HostPtr(g.text), question, question_size);
    g.ok = true;
    LOGI("quit game: ring storage at %08X (places) / %08X (packets)", g.places, g.packets);
    return true;
}

}  // namespace
// the ring's places as 0x96F50 (Dw3QuitPlace) last put them, for the mouse (src/game/menu_mouse.cpp)
uint32_t MainMenuPlaces() { return g.tried && g.ok ? g.places : 0x452FA8; }
namespace {

uint32_t Item(uint32_t index) { return R32(kItems + 4 * index); }
void Frame(X86Context& ctx) { CallGuest(ctx, kMenuFrame, {}); }

// the yes / no box, as the menu's own questions run it (0x969E0 / 0x972A0): NO first, as XL's disc question has it
bool Ask(X86Context& ctx) {
    CallGuest(ctx, kMsgBox, {0x18, 0x38, 0xE8, 0x32, 0x210, 0x80});
    CallGuest(ctx, kMsgText, {0x18, 0x18, 0x14, 2});
    CallGuest(ctx, kMsgString, {g.text});
    CallGuest(ctx, kMsgChoice, {0, 0, 1});   // arg 2 = 0: the cursor on NO
    CallGuest(ctx, kMsgShow, {0});
    uint32_t answer = 0;
    for (int frames = 0;; frames++) {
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
        Frame(ctx);
    }
    W32(kIdle, 0);   // the menu's idle count (the demo after 900 frames), as the game's questions leave it
    return answer == 2;
}

// the game's fade to black (as the menu's exit, 0x97B16), then the window closes: the host's clean way out (the same
// as closing the window, or the settings screen's Quit game)
[[noreturn]] void Close(X86Context& ctx) {
    LOGI("quit game: closing the game");
    CallGuest(ctx, kFade, {0x10, 0, 1});
    for (int i = 0; i < 40 && !CallGuest(ctx, kFadeDone, {}); i++) Frame(ctx);
    PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
    for (;;) Frame(ctx);   // until the host ends the process
}

}  // namespace

}  // namespace dw3

using dw3::g;
using ::kernel::CallGuest;
using ::kernel::CallGuest64;

// [[hook]] at 0xD9ED9, the menu bank loader's call converting picture esi (file first on the stack): pictures 24 and
// 27 with one row more each, QUIT GAME's
void Dw3QuitBankPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi == 0) g.swapped = 0, g.bank_ok = false;
    if (!dw3::Ready()) return;
    bool base_game = !dw3::XlMode() && g.banners_base && g.icon_base;
    if (ctx.esi == dw3::kBanners) ::kernel::W32(ctx.esp, base_game ? g.banners_base : g.banners), g.swapped++;
    if (ctx.esi == dw3::kLabels) ::kernel::W32(ctx.esp, g.labels), g.swapped++;
}

// [[hook]] at 0xD9F19, the menu bank loader past its 40 pictures (edi: the next texture place, which it keeps as the
// bank's end for the release, 0xDA370): XL's ORIGINAL picture there, the end moved past it
void Dw3QuitBankEnd(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready() || g.swapped != 2) return;
    uint32_t place = ctx.edi & 0xFFFF;
    ::kernel::W32(g.next, 0);
    uint32_t icon = !dw3::XlMode() && g.banners_base && g.icon_base ? g.icon_base : g.icon;
    uint64_t t = CallGuest64(ctx, dw3::kConvert, {icon, place, g.next, dw3::kIconId, 1});
    uint32_t end = ::kernel::R32(g.next) & 0xFFFF;
    if (!end || end <= place) return;
    g.icon_lo = uint32_t(t);
    g.icon_hi = (uint32_t(t >> 32) & 0x1FFFFFFF) | (2u << 29);   // as the loader's 0xD8410(lo, hi, 2)
    ctx.edi = (ctx.edi & 0xFFFF0000u) | end;
    g.bank_ok = true;
    static uint32_t logged = 0;
    if (logged != end) {
        logged = end;
        if (end > dw3::kFacesPlace) LOGW("quit game: the menu bank ends at texture place %u, past %u", end, dw3::kFacesPlace);
        else LOGI("quit game: the discs at texture places %u-%u (past the menu bank)", place, end);
    }
}

// [[hook]] at 0x96C92, the item list built (eax items at 0x453018): QUIT GAME last
void Dw3QuitAddItem(X86Context& ctx, uint8_t* base) {
    (void)base;
    g.added = false;
    if (!dw3::Ready() || !g.bank_ok || ctx.eax >= dw3::kMaxOrbs) return;
    ::kernel::W32(dw3::kItems + 4 * ctx.eax, dw3::kQuitItem);
    ctx.eax++;
    g.added = true;
}

// the banner's next item (the Xbox's 0x453034), moved: the item list's 8th entry
// [[hook]] at 0x95742 (mov edx, [0x453034]), on_true 0x95748
bool Dw3QuitBannerRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.edx = ::kernel::R32(g.banner_next);
    return true;
}
// [[hook]] at 0x958D0 (mov [0x453034], eax), on_true 0x958D5
bool Dw3QuitBannerSet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ::kernel::W32(g.banner_next, ctx.eax);
    return true;
}
// [[hook]] at 0x971DB (mov eax, [0x453034]), on_true 0x971E0
bool Dw3QuitBannerNext(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.eax = ::kernel::R32(g.banner_next);
    return true;
}
// [[hook]] at 0x975BB (mov [0x453034], ecx), on_true 0x975C1
bool Dw3QuitBannerTo(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ::kernel::W32(g.banner_next, ctx.ecx);
    return true;
}

// the lettering's item (the Xbox's 0x45305C), moved: the pulse array's 8th entry
// [[hook]] at 0x957E9 (mov ecx, [0x45305C]), on_true 0x957EF
bool Dw3QuitLettersRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.ecx = ::kernel::R32(g.letters_item);
    return true;
}
// [[hook]] at 0x958BB (mov [0x45305C], eax), on_true 0x958C0
bool Dw3QuitLettersSet(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ::kernel::W32(g.letters_item, ctx.eax);
    return true;
}
// [[hook]] at 0x97652 (mov [0x45305C], eax), on_true 0x97657
bool Dw3QuitLettersTo(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ::kernel::W32(g.letters_item, ctx.eax);
    return true;
}

// the orb places, moved
// [[hook]] at 0x95AA9 in the orb draw (mov esi, 0x452FAC: the first place's x), on_true 0x95AAE
bool Dw3QuitPlacesDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.esi = g.places + 4;
    return true;
}
// [[hook]] at 0x95DCF in the ring's setup (0x95D80): its loop setting the 7 places, for 8; on_true 0x95DFE
bool Dw3QuitPlacesInit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    for (uint32_t i = 0; i < dw3::kMaxOrbs; i++) {
        uint32_t p = g.places + 16 * i;
        ::kernel::W32(p, i), ::kernel::W32(p + 4, 0x280), ::kernel::W32(p + 8, 0x1C0), ::kernel::W32(p + 12, 0x64);
    }
    ctx.ecx = 7, ctx.edx = 0x64;
    return true;
}

// [[hook]] at 0x95E09 and 0x95E15 in the ring's setup, before its rep stosd clearing 7 pulses (0x453040) and 7 alphas
// (0x453128): 8
void Dw3QuitClear8(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::Ready()) ctx.ecx = dw3::kMaxOrbs;
}

// [[hook]] at 0x95E1C in the ring's setup: its loop making each orb's packet (the orb, its glow, its label: pictures
// 26, 28, 27 at z 0x1E + orb) for the two buffers, for 8 orbs in our table; on_true 0x95F13
bool Dw3QuitPackets(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    auto tex = [](uint32_t pic, uint32_t half) { return ::kernel::R32(dw3::kTex + 8 * pic + 4 * half); };
    for (uint32_t buf = 0; buf < 2; buf++)
        for (uint32_t orb = 0; orb < dw3::kMaxOrbs; orb++) {
            uint32_t p = ::kernel::R32(g.packets + 8 * orb + 4 * buf), z = 0x1E + orb;
            if (!p) continue;
            CallGuest(ctx, dw3::kPacket, {p, 0x1E});
            CallGuest(ctx, dw3::kSprite, {p + 0x10, tex(dw3::kOrbA, 0), tex(dw3::kOrbA, 1), 0x280, 0x1C0, z, 0, 0,
                                          0xA0, 0xA0, 2, 1, 1});
            CallGuest(ctx, dw3::kSprite, {p + 0xB0, tex(dw3::kOrbB, 0), tex(dw3::kOrbB, 1), 0x280, 0x1C0, z, 0, 0,
                                          0xA0, 0xA0, 1, 1, 1});
            CallGuest(ctx, dw3::kSprite, {p + 0x150, tex(dw3::kLabels, 0), tex(dw3::kLabels, 1), 0x280, 0x1C0, z, 0,
                                          0, 0xA0, 0x20, 2, 1, 1});
        }
    return true;
}

// [[hook]] at 0x95ABC in the orb draw (mov ecx, [edx*4 + 0x453144]: the packet of buffer + 2 * slot), on_true 0x95AC3
bool Dw3QuitPacketRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.ecx = ::kernel::R32(g.packets + 4 * ctx.edx);
    return true;
}
// [[hook]] at 0x96AE2 in the menu's allocation (0x96A80; edi 0 or 4, the buffer): its loop over the 7 orb packets
// (lea esi, [edi + 0x453144]; mov ebx, 7), for 8 in our table; on_true 0x96AED
bool Dw3QuitPacketAlloc(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.esi = g.packets + ctx.edi;
    ctx.ebx = dw3::kMaxOrbs;
    return true;
}
// [[hook]] at 0x96D7B in the menu's release (0x96D20), the same loop freeing them; on_true 0x96D86
bool Dw3QuitPacketFree(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    ctx.esi = g.packets + ctx.edi;
    ctx.ebx = dw3::kMaxOrbs;
    return true;
}

// [[hook]] at 0x96F50 (entry), the ring's placement: eax a turn in degrees, ecx the selected orb, then (radius x,
// radius y, 0 / 1 / 2 the turn's direction) on the stack. The game's own arithmetic for any count of orbs, the places
// sorted far to near (0x367A0's bubble sort) into our places. on_true "ret"
bool Dw3QuitPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::Ready()) return false;
    int n = int(::kernel::R32(dw3::kCount));
    if (n <= 0) return true;
    if (n > int(dw3::kMaxOrbs)) n = dw3::kMaxOrbs;
    int turn = int(ctx.eax), sel = int(ctx.ecx);
    int ax = int(::kernel::R32(ctx.esp + 4)), ay = int(::kernel::R32(ctx.esp + 8)), dir = int(::kernel::R32(ctx.esp + 12));
    auto geom = [](int i) { return int(::kernel::R32(dw3::kGeom + 4 * i)); };
    int cx = geom(0), cy = geom(1), offset = geom(2), tilt = geom(5), lift = geom(6);
    int e = (n - sel) * 360 / n;
    int a = offset + e, b = e + 0x5A;
    if (dir == 1) a += turn, b += turn;
    else if (dir == 2) a += 360 - turn, b += 360 - turn;
    a %= 360, b %= 360;
    auto rad = [](int deg) { return double(deg) * double(dw3::kTwoPi) * double(dw3::kPerDegree); };
    int depth[dw3::kMaxOrbs], x[dw3::kMaxOrbs], y[dw3::kMaxOrbs], order[dw3::kMaxOrbs];
    for (int i = 0; i < n; i++) {
        int k = i * 360 / n;
        depth[i] = 500 - int(std::sin(rad((k + b) % 360)) * double(dw3::kDepth));
        double th = rad((a + k) % 360), s = std::sin(th), c = std::cos(th);
        x[i] = int(c * ax - double(int(tilt * s)) + cx);
        y[i] = int(double(int(lift * s)) + ay * s + cy);
        order[i] = i;
    }
    for (int p = 0; p < n - 1; p++)
        for (int j = n - 1; j > p; j--)
            if (depth[j - 1] > depth[j]) std::swap(depth[j - 1], depth[j]), std::swap(order[j - 1], order[j]);
    for (int k = 0; k < n; k++) {
        uint32_t p = g.places + 16 * k;
        ::kernel::W32(p, uint32_t(order[k]));
        ::kernel::W32(p + 4, uint32_t(x[order[k]]));
        ::kernel::W32(p + 8, uint32_t(y[order[k]]));
        ::kernel::W32(p + 12, uint32_t(depth[k] / 10));
    }
    return true;
}

// the banner's picture for an item (0x598858 + 8 * item: the bank's TEX0 of picture 31 + item; item 8's would be
// picture 39, the bar): ours for QUIT GAME
namespace {
bool IconFor(uint32_t item, uint32_t dst) {
    if (item != dw3::kQuitItem || !g.icon_lo) return false;
    ::kernel::W32(dst, g.icon_lo);
    ::kernel::W32(dst + 4, g.icon_hi);
    return true;
}
}  // namespace
// [[hook]] at 0x95726 (the current item in eax, the strip's TEX0 at ecx), on_true 0x95739
bool Dw3QuitIconA(X86Context& ctx, uint8_t* base) {
    (void)base;
    return IconFor(ctx.eax, ctx.ecx);
}
// [[hook]] at 0x9574F (the next item in edx), on_true 0x95762
bool Dw3QuitIconB(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!IconFor(ctx.edx, ctx.ecx)) return false;
    ctx.esi = g.icon_lo;
    return true;
}
// [[hook]] at 0x95773 (the previous item in edx), on_true 0x95786
bool Dw3QuitIconC(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!IconFor(ctx.edx, ctx.ecx)) return false;
    ctx.esi = g.icon_lo;
    return true;
}

// [[hook]] at 0x97919 in the orb loop, an orb confirmed (its glow done; ebx the orb): QUIT GAME asks, and closes the
// game on YES. true: NO, the loop goes on (on_true 0x97AEB, as the game's own cancels do)
bool Dw3QuitChosen(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g.added || dw3::Item(ctx.ebx) != dw3::kQuitItem) return false;
    LOGI("quit game: asked");
    if (dw3::Ask(ctx)) dw3::Close(ctx);
    LOGI("quit game: not now");
    return true;
}
