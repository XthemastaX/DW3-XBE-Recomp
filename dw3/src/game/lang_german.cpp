// The German language pack (lang\german beside the exe, tools\xl\port_german.py from the player's own German PAL disc,
// "Dynasty Warriors 3 - Xtreme Legends Complete Edition"): F1 > Language > English slot: German puts German in the
// game's English slot, as the Korean pack puts Korean in the Japanese one (src/game/lang_korean.cpp); the two can be
// on together. Chosen at start; without the pack, or with English, nothing here runs.
//
// What the pack changes, all only while German is active:
// - Text files: the base game's English text files in German (base.ovl / base_tab.bin over the stock archive, the
//   Korean pack's formats), served by src/game/xl_mode.cpp's read filter with their file table rows. The PAL text
//   uses accent codes 0xA0 and up, which the Xbox's Latin text routines skip (they take 0x20-0x7F): the pack's text has
//   the German letters at codes no text of the game uses ([ ] ^ ` { | ~), the pack's Latin font (linkdataUS file 0, in
//   base.ovl) their pictures in those cells, and xbe.bin their widths in the width table (VA 0x222C60, a dword a byte).
// - Program strings (strings.bin): the data pointers to the Xbox's English strings (stage, force, item and weapon
//   names, the battle notices' English rows, menu labels) point at the German ones.
// - Voices (voice.bin / voice.dat, Vocals: English): the event and dialogue clips with a German recording read from the
//   pack (served inside voice_us.bns past its end) by src/game/xl_extend.cpp's clip hooks.
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
void JpGuardCountShown();   // jp_names.cpp: the results' bodyguard count drawn (its 人 after it)
uint32_t DubPal();          // voices.cpp: the PAL pack whose dub plays (1 German, 2 French, 0 none)

namespace {
uint32_t g_setting = 0;   // settings.toml "language_en": 0 English, 1 German, 2 French
int g_active = -1;        // decided at boot: -1 not yet
uint32_t g_pack = 0;      // the pack in use this session (decided with g_active): 1 German, 2 French

std::filesystem::path PackDir(uint32_t which) {
    return app::ExeDir() / "lang" / (which == 3 ? "japanese" : which == 2 ? "french" : "german");
}
uint32_t g_row = 0xFFFFFFFF;   // settings.toml "language_row": the LANGUAGE row's value (0 English .. 3 日本語, 4 한국어,
                               // 5 中文 PS2, 6 OFF, 7 中文 RE; unset: never chosen)
uint32_t g_served = 0;   // the pack whose archive files are served now (1 German, 2 French, 3 Japanese, 0 none)
// the pack this session's (the setting's until the boot decided: the F1 list can change the setting meanwhile)
std::filesystem::path Dir() { return PackDir(g_active < 0 ? g_setting : g_pack); }

// the PAL letters' widths (letters.bin, "DELW" + 24 u32: bytes 0xA0-0xB7, the font's cells 96-119), for the letter
// hooks below; empty: the hooks do nothing (German writes its letters in spare ASCII cells instead)
int g_letter_w[24] = {};
bool g_letters = false;

constexpr uint64_t kVoiceBase = 0x40000000;   // voice.dat's place inside voice_us.bns (tools/xl/port_german.py)
constexpr uint32_t kXtremeClip = 0x80000000, kXtremePara = 0xC0000000;   // voice.bin keys: XTREME's clips, XL's narration
struct Voice {
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> clips;   // clip -> sector, size
    std::ifstream file;
    uint64_t size = 0;
    std::mutex lock;
} g_voice;
// the dubs' voices (voice.bin for voice.dat), each PAL pack's read at boot (GermanLoad), played as the dub
// (src/game/voices.cpp DubPal: the VOCALS row's choice, else the English slot's pack) whatever the text
struct Dub {
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> clips;   // clip -> sector, size
    uint64_t size = 0;
} g_dubs[3];
uint32_t g_dub_file = 0;   // the pack whose voice.dat g_voice.file has open
const Dub* DubNow() {
    const uint32_t p = DubPal();
    return p == 1 || p == 2 ? (g_dubs[p].size ? &g_dubs[p] : nullptr) : nullptr;
}
std::unordered_map<uint32_t, uint32_t> g_texts;   // a US string's address -> its German copy (texts.bin)
std::unordered_map<std::string, std::string> g_formats;   // the port's XL English lines -> XL's German (formats.bin)
}  // namespace

uint32_t& EnglishSlotSetting() { return g_setting; }

// XL's menus in Japanese (xl\runan\jp, tools\xl\port_japanese_xl.py from the Japanese XL disc): its folder, or empty
std::filesystem::path XlJpDir() {
    std::error_code ec;
    std::filesystem::path d = app::ExeDir() / "xl" / "runan" / "jp";
    return std::filesystem::exists(d / "lists.txt", ec) ? d : std::filesystem::path();
}
// ... and the Japanese slot pack's menus: in Korean (lang\korean\xlm, the same tool from the Korean XL disc), in
// Chinese (lang\chinese_ps2\xlm: tools\xl\tw_base.py, the base game's), or empty. The slot's pack (src/game/
// lang_korean.cpp), the Korean one with none in the slot; each pack's answer kept (hooks ask it for every glyph)
uint32_t SlotPack();
std::filesystem::path SlotPackDir();
std::filesystem::path XlKrDir() {
    static std::mutex lock;
    static int known[4] = {-1, -1, -1, -1};
    static std::filesystem::path dir[4];
    const uint32_t p = SlotPack() < 4 ? SlotPack() : 0;
    std::lock_guard<std::mutex> hold(lock);
    if (known[p] < 0) {
        std::error_code ec;
        std::filesystem::path d = SlotPackDir() / "xlm";
        known[p] = std::filesystem::exists(d / "lists.txt", ec) || std::filesystem::exists(d / "menus.txt", ec);
        if (known[p]) dir[p] = d;
    }
    return dir[p];
}
// Korean's own screen layout (the Korean PS2 program's places, its half-width spaces): only with 한국어's menus
bool KoreanActive();
bool KrLayout();
bool Ps2Layout();

// a pack is there (pack.json and its archive data): 1 German, 2 French, 3 Japanese (the Japanese Xbox release's
// pictures, tools/xl/port_japanese_pack.py)
// The answer is kept for a second: ServedPack asks it in hooks that run for every glyph drawn (the Musou ending, 1400
// glyphs a frame: three file checks each slowed its movie to 13 fps, the user 29 Nov)
bool LangPackInstalled(uint32_t which) {
    if (which < 1 || which > 3) return false;
    using Clock = std::chrono::steady_clock;
    static std::mutex lock;
    static bool known[4] = {}, answer[4] = {};
    static Clock::time_point checked[4];
    std::lock_guard<std::mutex> hold(lock);
    const auto now = Clock::now();
    if (known[which] && now - checked[which] < std::chrono::seconds(1)) return answer[which];
    std::error_code ec;
    std::filesystem::path d = PackDir(which);
    answer[which] = std::filesystem::exists(d / "pack.json", ec) && std::filesystem::exists(d / "base.ovl", ec) &&
                    std::filesystem::exists(d / "base_tab.bin", ec);
    known[which] = true, checked[which] = now;
    return answer[which];
}
bool GermanInstalled() { return LangPackInstalled(1); }

// a PAL pack (German or French) in the English slot this session (chosen at boot). The code calls it German: German
// came first; French runs the same way from lang\french
bool GermanActive() {
    if (g_active < 0) {
        g_pack = g_setting == 1 || g_setting == 2 ? g_setting : 0;
        g_active = g_pack && LangPackInstalled(g_pack);
        if (g_pack && !g_active)
            LOGW("german: English slot is %s but lang\\%s (its pack) is missing or incomplete: English",
                 g_pack == 2 ? "French" : "German", g_pack == 2 ? "french" : "german");
        if (!g_active) g_pack = 0;
    }
    return g_active == 1;
}
uint32_t ActivePackLanguage() { return GermanActive() ? g_pack : 0; }
uint32_t& LanguageRowSetting() { return g_row; }
bool KoreanActive();     // src/game/lang_korean.cpp: Korean in the Japanese slot
bool SlotPackActive();   // ... any pack there (Korean, 中文 PS2, 中文 RE)
// the pack whose archive files the game reads now: the Japanese one with 日本語 (no pack in that slot), else the
// English slot's
std::filesystem::path XlKrDir();
uint32_t ServedPack() {
    if (g_row == 3 && !SlotPackActive() && LangPackInstalled(3)) return 3;
    // 한국어 / 中文 PS2 / 中文 RE with the slot pack's menus (lang\korean\xlm: tools\xl\port_japanese_xl.py from the
    // Korean XL disc, Moushouden translated; lang\chinese_ps2\xlm: tools\xl\tw_base.py): 4, laid out as 日本語's
    // screens (the checks for the XL tool's files take >= 3)
    if ((g_row == 4 || g_row == 5 || g_row == 7) && SlotPackActive() && !XlKrDir().empty()) return 4;
    return ActivePackLanguage();
}
bool KrLayout() { return ServedPack() == 4 && KoreanActive(); }
// a slot pack's menus (pack 4): the PS2 discs' pages (the Korean and Taiwanese discs, Moushouden's layout): the
// Database's biography and years where the PS2 program puts them
bool Ps2Layout() { return ServedPack() == 4; }

std::filesystem::path GermanDir() { return Dir(); }
std::filesystem::path LangPackDir(uint32_t which) { return PackDir(which); }
std::filesystem::path GermanPackDir(uint32_t which) { return PackDir(which); }
// an XL picture file of xl\runan: with German active the pack's copy when it has one (the German XL disc's picture:
// tools\xl\port_german.py), else the overlay's
std::filesystem::path XlRunanFile(const char* name) {
    std::error_code ec;
    if (GermanActive() && std::filesystem::exists(Dir() / name, ec)) return Dir() / name;
    // (日本語: the Japanese XL disc's copy, xl\runan\jp: tools\xl\port_japanese_xl.py)
    if (const uint32_t served = ServedPack(); served >= 3) {   // (and the slot pack's menus, lang\<pack>\xlm)
        static const std::filesystem::path jp = XlJpDir();
        const std::filesystem::path d = served == 4 ? XlKrDir() : jp;
        if (!d.empty() && std::filesystem::exists(d / name, ec)) return d / name;
    }
    return app::ExeDir() / "xl" / "runan" / name;
}
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME

// at boot, before the game runs: the letters' widths (xbe.bin: "DEXB", u32 n, n x {u32 va, u32 value})
// ---- XL's names the port draws itself (the bodyguard pages' weapons, items, types, orders ...) ----
// The files keep XL's English lists (XL SLUS_206.17's tables) and register them here; with German active, lists.txt
// (tools/xl/port_german.py: the German XL disc's same tables, a line "entry va, space, text") puts the German names
// in their place at start.
namespace {
struct ListRef {
    uint32_t va;
    const char** list;
    int n;
    std::vector<const char*> en;   // the English names, put back when the pack goes
};
std::vector<ListRef>& Lists() {
    static std::vector<ListRef> l;
    return l;
}

// ---- a pack's data, read once and applied or taken back while the game runs (the Options' LANGUAGE row) ----
struct PackData {
    bool read = false;
    std::vector<std::pair<uint32_t, uint32_t>> words;   // dword va -> value (xbe.bin, strings.bin's pointers)
    std::unordered_map<uint32_t, uint32_t> texts;
    std::unordered_map<std::string, std::string> formats;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> clips;
    uint64_t voice_size = 0;
    int letter_w[24] = {};
    bool letters = false;
    std::unordered_map<uint32_t, std::string> lists;   // XL's names (lists.txt): entry va -> name
    // the Japanese pack's words for XL's stages, applied with XTREME only (xl/runan/jp/xtreme.bin, strings.bin's format:
    // the stage titles' slots at the Japanese XL disc's names, 貂蝉千里行 ... where the base game's are 関羽千里行 ...)
    std::vector<std::pair<uint32_t, uint32_t>> xtreme;
};
PackData g_data[5];   // (3: the Japanese pack, its program strings only; 4: the Korean pack's XL menus)
std::unordered_map<uint32_t, uint32_t> g_stock;   // a dword a pack wrote: its value before any pack
std::vector<uint32_t> g_written;                  // the dwords the applied pack wrote
uint32_t g_generation = 0;                        // counts pack switches (cached pack files reload)

std::vector<uint8_t> ReadAll(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// "KRST", u32 n, n x {u32 va, u32 length, bytes}: each string copied into guest memory, (va, copy) out
void ReadStrings(const std::filesystem::path& p, std::vector<std::pair<uint32_t, uint32_t>>& out) {
    std::vector<uint8_t> s = ReadAll(p);
    uint32_t ns = 0;
    if (s.size() >= 8 && !std::memcmp(s.data(), "KRST", 4)) std::memcpy(&ns, s.data() + 4, 4);
    size_t total = 0;
    for (uint32_t i = 0, o = 8; i < ns && o + 8 <= s.size(); i++) {
        uint32_t len;
        std::memcpy(&len, s.data() + o + 4, 4);
        total += len + 1;
        o += 8 + len;
    }
    uint32_t pool = total ? mem::AllocSystem(uint32_t(total + 15) & ~15u, 16) : 0;
    for (size_t i = 0, at = 8; pool && i < ns && at + 8 <= s.size(); i++) {
        uint32_t va, len;
        std::memcpy(&va, s.data() + at, 4);
        std::memcpy(&len, s.data() + at + 4, 4);
        if (at + 8 + len > s.size()) break;
        std::memcpy(::kernel::HostPtr(pool), s.data() + at + 8, len);
        ::kernel::G<uint8_t>(pool + len) = 0;
        out.push_back({va, pool});
        pool += len + 1;
        at += 8 + len;
    }
}

void ReadPack(uint32_t which) {
    PackData& d = g_data[which];
    static uint32_t menus_for = 0;   // (4: the slot pack whose menus are read: another one's read anew)
    if (which == 4 && d.read && menus_for != SlotPack()) d = PackData{};
    if (d.read) return;
    d.read = true;
    if (which == 4) {   // (the slot pack's menus only: its own strings, font and voices are lang_korean.cpp's)
        menus_for = SlotPack();
        const std::filesystem::path kr = XlKrDir();
        if (kr.empty()) return;
        // the base program's own words (the Japanese pack's, in Korean: tools\xl\kr_program.py), XL's after them
        ReadStrings(kr / "base_strings.bin", d.words);
        std::vector<std::pair<uint32_t, uint32_t>> texts;
        ReadStrings(kr / "base_texts.bin", texts);
        for (const auto& [va, a] : texts) d.texts[va] = a;
        ReadStrings(kr / "strings.bin", d.words);
        ReadStrings(kr / "xtreme.bin", d.xtreme);
        std::vector<uint8_t> m = ReadAll(kr / "formats.bin");
        uint32_t nm = 0;
        if (m.size() >= 8 && !std::memcmp(m.data(), "KRFM", 4)) std::memcpy(&nm, m.data() + 4, 4);
        for (size_t i = 0, at = 8; i < nm && at + 4 <= m.size(); i++) {
            uint32_t le, lg;
            std::memcpy(&le, m.data() + at, 4);
            if (at + 8 + le > m.size()) break;
            std::string e(reinterpret_cast<const char*>(m.data() + at + 4), le);
            std::memcpy(&lg, m.data() + at + 4 + le, 4);
            if (at + 8 + le + lg > m.size()) break;
            d.formats[e] = std::string(reinterpret_cast<const char*>(m.data() + at + 8 + le), lg);
            at += 8 + le + lg;
        }
        std::ifstream fl(kr / "lists.txt");
        std::string line;
        while (std::getline(fl, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t sp = line.find(' ');
            if (sp == std::string::npos) continue;
            d.lists[uint32_t(std::stoul(line.substr(0, sp), nullptr, 16))] = line.substr(sp + 1);
        }
        LOGI("lang: %s menus read: %zu strings, %zu lines, %zu names", kr.parent_path().filename().string().c_str(),
             d.words.size(), d.formats.size(), d.lists.size());
        return;
    }
    std::filesystem::path dir = PackDir(which);
    // xbe.bin ("DEXB", u32 n, n x {u32 va, u32 value}): the HUD's words, the widths ...
    std::vector<uint8_t> x = ReadAll(dir / "xbe.bin");
    uint32_t n = 0;
    if (x.size() >= 8 && !std::memcmp(x.data(), "DEXB", 4)) std::memcpy(&n, x.data() + 4, 4);
    for (uint32_t i = 0; i < n && 8 + 8 * (i + 1) <= x.size(); i++) {
        uint32_t e[2];
        std::memcpy(e, x.data() + 8 + 8 * i, 8);
        d.words.push_back({e[0], e[1]});
    }
    size_t values = d.words.size();
    // the program's strings (strings.bin, the Korean pack's format): each pointer at a copy of its string
    ReadStrings(dir / "strings.bin", d.words);
    // the Japanese pack: XL's names too, from the Japanese XL disc (tools\xl\port_japanese_xl.py, xl\runan\jp: XL's
    // items 27-41 and 5th weapons), when XL's content is installed with them
    const std::filesystem::path xl_jp = which == 3 ? XlJpDir() : std::filesystem::path();
    if (!xl_jp.empty()) ReadStrings(xl_jp / "strings.bin", d.words);
    if (!xl_jp.empty()) ReadStrings(xl_jp / "xtreme.bin", d.xtreme);
    // texts.bin (strings.bin's format): the strings the code uses directly (no data pointer to repoint), each one's
    // copy, which the text routines' hooks below draw and measure in its place
    std::vector<std::pair<uint32_t, uint32_t>> texts;
    ReadStrings(dir / "texts.bin", texts);
    for (const auto& [va, a] : texts) d.texts[va] = a;
    // the voices: voice.bin ("KRVO", u32 n, {clip, sector, size}) for voice.dat
    std::vector<uint8_t> v = ReadAll(dir / "voice.bin");
    uint32_t nv = 0;
    if (v.size() >= 8 && !std::memcmp(v.data(), "KRVO", 4)) std::memcpy(&nv, v.data() + 4, 4);
    for (uint32_t i = 0; i < nv && 8 + 12 * (i + 1) <= v.size(); i++) {
        uint32_t e[3];
        std::memcpy(e, v.data() + 8 + 12 * i, 12);
        d.clips[e[0]] = {e[1], e[2]};
    }
    std::error_code ec;
    d.voice_size = std::filesystem::file_size(dir / "voice.dat", ec);
    if (ec) d.voice_size = 0, d.clips.clear();
    // formats.bin ("KRFM", u32 n, n x {u32 length, English, u32 length, the pack's}): the lines the port writes itself
    // in XL's words (src/game/xl_conditions.cpp's Conditions page ...), XL's in the pack's language
    // (the Japanese pack's: xl\runan\jp's, the Japanese XL disc's wording of the port's lines: tools/xl/port_japanese_xl.py)
    std::vector<uint8_t> m = ReadAll(which != 3       ? dir / "formats.bin"
                                     : xl_jp.empty() ? std::filesystem::path()
                                                     : xl_jp / "formats.bin");
    uint32_t nm = 0;
    if (m.size() >= 8 && !std::memcmp(m.data(), "KRFM", 4)) std::memcpy(&nm, m.data() + 4, 4);
    for (size_t i = 0, at = 8; i < nm && at + 4 <= m.size(); i++) {
        uint32_t le, lg;
        std::memcpy(&le, m.data() + at, 4);
        if (at + 8 + le > m.size()) break;
        std::string e(reinterpret_cast<const char*>(m.data() + at + 4), le);
        std::memcpy(&lg, m.data() + at + 4 + le, 4);
        if (at + 8 + le + lg > m.size()) break;
        d.formats[e] = std::string(reinterpret_cast<const char*>(m.data() + at + 8 + le), lg);
        at += 8 + le + lg;
    }
    // letters.bin: the PAL letters' widths for the letter hooks
    std::vector<uint8_t> lw = ReadAll(dir / "letters.bin");
    if (lw.size() >= 4 + sizeof(d.letter_w) && !std::memcmp(lw.data(), "DELW", 4)) {
        std::memcpy(d.letter_w, lw.data() + 4, sizeof(d.letter_w));
        d.letters = true;
    }
    // lists.txt: XL's names, a line "entry va, space, text" (the Japanese pack's: xl\runan\jp's, the Japanese XL
    // disc's lists by their US addresses)
    std::ifstream fl(which != 3 ? dir / "lists.txt" : xl_jp.empty() ? std::filesystem::path() : xl_jp / "lists.txt");
    std::string line;
    while (std::getline(fl, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t sp = line.find(' ');
        if (sp == std::string::npos) continue;
        d.lists[uint32_t(std::stoul(line.substr(0, sp), nullptr, 16))] = line.substr(sp + 1);
    }
    LOGI("lang: %s pack read: %zu program values, %zu program strings, %zu texts, %zu voice clips, %zu names",
         which == 3 ? "Japanese" : which == 2 ? "French" : "German", values, d.words.size() - values, d.texts.size(), d.clips.size(),
         d.lists.size());
}

// the pack's data into the game (0: none, every dword and name back as it was)
void ApplyPack(uint32_t which) {
    for (uint32_t va : g_written) ::kernel::W32(va, g_stock[va]);
    g_written.clear();
    for (ListRef& r : Lists())
        for (int i = 0; i < r.n && i < int(r.en.size()); i++) r.list[i] = r.en[size_t(i)];
    g_texts.clear();
    g_formats.clear();
    g_letters = false;
    {
        std::lock_guard<std::mutex> l(g_voice.lock);
        g_voice.clips.clear();
        g_voice.size = 0;
        if (g_voice.file.is_open()) g_voice.file.close();
    }
    if (which < 1 || which > 4) return;
    ReadPack(which);
    PackData& d = g_data[which];
    for (const auto& [va, v] : d.words) {
        if (!g_stock.count(va)) g_stock[va] = ::kernel::R32(va);
        ::kernel::W32(va, v);
        g_written.push_back(va);
    }
    if (which >= 3 && XlXtreme())   // (XL's stages: their Japanese titles; ORIGINAL keeps the base game's)
        for (const auto& [va, v] : d.xtreme) {
            if (!g_stock.count(va)) g_stock[va] = ::kernel::R32(va);
            ::kernel::W32(va, v);
            g_written.push_back(va);
        }
    int names = 0;
    for (ListRef& r : Lists())
        for (int i = 0; i < r.n; i++) {
            auto it = d.lists.find(r.va + 4 * uint32_t(i));
            if (it == d.lists.end()) continue;
            r.list[i] = it->second.c_str();
            names++;
        }
    g_texts = d.texts;
    g_formats = d.formats;
    if (d.letters) {
        std::memcpy(g_letter_w, d.letter_w, sizeof(g_letter_w));
        g_letters = true;
    }
    {
        std::lock_guard<std::mutex> l(g_voice.lock);
        g_voice.clips = d.clips;
        g_voice.size = d.voice_size;
    }
    LOGI("lang: %s pack applied (%zu program values and strings, %d of XL's names)",
         which == 4 ? "the slot pack's menus" : which == 3 ? "Japanese" : which == 2 ? "French" : "German",
         g_written.size(), names);
}
}  // namespace

// a line the port writes in XL's English words: XL's one in the pack's language with a pack active (formats.bin)
const char* GermanFormat(const char* en) {
    if ((g_active != 1 && ServedPack() < 3) || !en || !*en) return en;   // (日本語 / 한국어: their XL lines)
    auto it = g_formats.find(en);
    return it == g_formats.end() ? en : it->second.c_str();
}

bool GermanList(uint32_t va, const char** list, int n) {
    Lists().push_back({va, list, n, std::vector<const char*>(list, list + n)});
    return true;
}

// the Japanese pack's sprite places (lang\japanese\sprites.bin, tools/xl/port_japanese_pack.py: "SPRT", u32 n, n x
// {u32 va, u32 the US program's word, u32 the Japanese program's}): the Japanese program cuts its pictures at other
// rectangles and draws some at other places than the US one (the Options' labels: the US gallery's at x -20, cut by
// the ring), laid over the program's sprite tables while the Japanese pictures are served, each word only where it
// still holds the value it is replacing
struct SpriteWord { uint32_t va, us, jp; };
std::vector<SpriteWord>& SpriteWords() {
    static std::vector<SpriteWord> v;
    static bool read = false;
    if (read) return v;
    read = true;
    // (the Japanese pack's; without it the Korean menus' copy, lang\korean\xlm: the same words)
    std::error_code ec;
    std::filesystem::path sp = PackDir(3) / "sprites.bin";
    if (!std::filesystem::exists(sp, ec) && !XlKrDir().empty()) sp = XlKrDir() / "sprites.bin";
    std::ifstream f(sp, std::ios::binary);
    char tag[4] = {};
    uint32_t n = 0;
    if (!f.read(tag, 4) || std::memcmp(tag, "SPRT", 4) != 0 || !f.read(reinterpret_cast<char*>(&n), 4) || n > 65536)
        return v;
    v.resize(n);
    if (!f.read(reinterpret_cast<char*>(v.data()), std::streamsize(n * sizeof(SpriteWord)))) v.clear();
    return v;
}
void ServeSprites(uint32_t served) {
    static bool on = false;
    // (with 한국어 too when its menu pictures are there: they are laid out as the Japanese program's)
    static const bool kr_pictures = [] {
        std::error_code ec;
        return !XlKrDir().empty() && std::filesystem::exists(XlKrDir() / "base.ovl", ec);
    }();
    bool want = served == 3 || (served == 4 && kr_pictures);
    if (want == on) return;
    on = want;
    int n = 0;
    for (const SpriteWord& w : SpriteWords()) {
        uint32_t from = want ? w.us : w.jp, to = want ? w.jp : w.us;
        if (::kernel::R32(w.va) != from) continue;
        ::kernel::W32(w.va, to);
        n++;
    }
    LOGI("lang: %d sprite words %s", n, want ? "at the Japanese program's places" : "back at the US program's");
}

// the LANGUAGE row's value set (src/game/xl_options.cpp, after SwitchPack): the Japanese pack's pictures served or
// taken back when that changes what is served
void XlPackSwitched();   // src/game/xl_mode.cpp
void XlBiosSync();       // src/game/xl_bios.cpp
void LanguageRowChanged(uint32_t v) {
    g_row = v;
    uint32_t want = ServedPack();
    static uint32_t served_slot = 0;   // (4: whose menus: 한국어 <-> 中文 changes them with 4 kept)
    if (want == g_served && (want != 4 || served_slot == SlotPack())) return;
    g_served = want;
    served_slot = SlotPack();
    ServeSprites(want);
    // the program's strings: the Japanese pack's while it is served, else the English slot's pack's (or none)
    ApplyPack(want >= 3 ? want : GermanActive() ? g_pack : 0);
    XlPackSwitched();
    XlBiosSync();
    g_generation++;
    LOGI("lang: archive pictures now %s", want == 3 ? "Japanese" : want == 2 ? "French" : want == 1 ? "German" : "the game's");
}

// each frame (src/game/taller_view.cpp's Swap hook): the game's Subtitles ([0x2469D0], from its saved options, which
// load after the boot) kept to the LANGUAGE row the settings file has (the user, 17 Nov: 日本語 at launch showed the
// Japanese pictures with English subtitles, the row reading ENGLISH)
void LanguageRowFrame() {
    if (g_row > 7) return;
    uint32_t want = g_row == 6 ? 2 : g_row == 3 || g_row == 4 || g_row == 5 || g_row == 7 ? 1 : 0,
             now = ::kernel::R32(0x2469D0);
    if (now == want || now > 2) return;
    ::kernel::W32(0x2469D0, want);
    LOGI("lang: Subtitles %u -> %u (the LANGUAGE row's %u)", now, want, g_row);
}

// XL's XTREME / ORIGINAL switched (src/game/xl_mode.cpp Apply): with 日本語 the stage titles for the mode now
void LangXtremeChanged() {
    if (g_served >= 3) ApplyPack(g_served);
}

// pack switches so far: a file of the pack cached by a screen is read again when this changed
uint32_t PackGeneration() { return g_generation; }
bool PackChanged(uint32_t& seen) {
    if (seen == g_generation) return false;
    seen = g_generation;
    return true;
}

void XlPackSwitched();   // src/game/xl_mode.cpp: the archive's file table and cache for the pack now
void XlBiosSync();       // src/game/xl_bios.cpp: XL's biography fixes' row (English only)

// at boot (src/game/xl_mode.cpp's Load, after the packs' archive data): the boot's pack applied
void GermanLoad() {
    for (uint32_t p = 1; p <= 2; p++) {   // the PAL packs' dubs (the VOCALS row plays either with any text)
        if (!LangPackInstalled(p)) continue;
        const std::filesystem::path dir = PackDir(p);
        std::vector<uint8_t> v = ReadAll(dir / "voice.bin");
        uint32_t nv = 0;
        if (v.size() >= 8 && !std::memcmp(v.data(), "KRVO", 4)) std::memcpy(&nv, v.data() + 4, 4);
        for (uint32_t i = 0; i < nv && 8 + 12 * (i + 1) <= v.size(); i++) {
            uint32_t e[3];
            std::memcpy(e, v.data() + 8 + 12 * i, 12);
            g_dubs[p].clips[e[0]] = {e[1], e[2]};
        }
        std::error_code ec;
        g_dubs[p].size = std::filesystem::file_size(dir / "voice.dat", ec);
        if (ec) g_dubs[p].size = 0, g_dubs[p].clips.clear();
        LOGI("lang: %s dub: %zu voice clips", p == 2 ? "French" : "German", g_dubs[p].clips.size());
    }
    if (GermanActive()) ApplyPack(g_pack);
    g_served = ServedPack();
    ServeSprites(g_served);
    if (g_served >= 3) ApplyPack(g_served);
}

// the Options' LANGUAGE row (src/game/xl_options.cpp): the pack in the English slot now (0 none, 1 German, 2 French),
// while the game runs. The setting follows (settings.toml at the next save of the settings)
void SwitchPack(uint32_t which) {
    if (which != 1 && which != 2) which = 0;
    if (which && !LangPackInstalled(which)) which = 0;
    GermanActive();   // (the boot's decision made first)
    g_setting = which;
    if (which == g_pack) return;
    g_pack = which;
    g_active = which ? 1 : 0;
    ApplyPack(which);
    g_served = ServedPack();
    ServeSprites(g_served);
    XlPackSwitched();
    XlBiosSync();
    g_generation++;
    LOGI("lang: English slot now %s", which == 2 ? "French" : which == 1 ? "German" : "English");
}

// a movie's German audio patch (src/game/movie_audio.cpp: the German dub's sound for the English movie <name>U.XMV the
// game opens with Vocals: English, [0x2469CC] = 0): the base game's (base_movie, from the European Xbox release) or
// XL's (movie, for the overlay's); name the movie opened
std::filesystem::path GermanMovie(const std::string& name, bool base) {
    const uint32_t dub = DubPal();
    if (!dub || ::kernel::R32(0x2469CC) != 0) return {};
    std::string stem = std::filesystem::path(name).stem().string();
    if (stem.empty() || (stem.back() != 'u' && stem.back() != 'U')) return {};
    stem.pop_back();
    for (char& c : stem) c = char(std::tolower(uint8_t(c)));
    std::filesystem::path p = PackDir(dub) / (base ? "base_movie" : "movie") / (stem + ".xap");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return {};
    LOGI("german: %s movie %s with the %s audio", base ? "base" : "XL", name.c_str(), dub == 2 ? "French" : "German");
    return p;
}

// a clip's German recording with Vocals: English ([0x2469CC] = 0): word 0 its sector, 1 its size
bool GermanClip(uint32_t clip, uint32_t word, uint32_t& out) {
    const Dub* v = DubNow();
    if (!v || ::kernel::R32(0x2469CC) != 0) return false;
    // with XTREME, a stock clip the XL install repointed: XL's line (tools/xl/port_german.py xl_voices)
    auto it = XlXtreme() ? v->clips.find(clip | kXtremeClip) : v->clips.end();
    if (it == v->clips.end()) it = v->clips.find(clip);
    if (it == v->clips.end()) return false;
    out = word ? it->second.second : it->second.first;
    return true;
}

// an intro paragraph's German narration with Vocals: English: the English narration table (VA 0x217440, 0x17EDD) is the
// clip table's entries 4421 on (0x205FF0 + 16 * 4421), so paragraph p is clip 4421 + p of the pack's (the European
// release's German table keeps the same layout); the base game's 205 paragraphs
bool GermanNarration(uint32_t para, bool xl, uint32_t& sector, uint32_t& size) {
    constexpr uint32_t kFirst = 4421, kParas = 205;
    const Dub* v = DubNow();
    if (!v || ::kernel::R32(0x2469CC) == 1) return false;
    // xl: XL's narration of the paragraph (XTREME: XL's paragraphs and the ones XL repoints)
    auto it = xl ? v->clips.find(para | kXtremePara) : v->clips.end();
    if (!xl && para < kParas) it = v->clips.find(kFirst + para);
    if (it == v->clips.end()) return false;
    sector = it->second.first;
    size = it->second.second;
    return true;
}

}  // namespace dw3

// Voices: the German dub's lines run longer than the English ones, and the stage's events ask for the next line on the
// English timing. A clip's play request (0x17E20, from 0x5FF5B / 0x60F74 / 0xC717B) stops the one voice channel
// (0x276DB8) at once when it still plays (0x82970) and loads the new clip, so a German line is cut (the European release
// cuts them the same way). With German active and Vocals: English a request made while the last German clip still
// plays waits for it to end: a short queue, played by the sound update 0x1A6C0 (each frame) when it has. A clip's
// length is the pack's (its Xbox ADPCM: 36 bytes a 64 samples, 22050 Hz, after the 0x30-byte header; the channel's own
// status bit stays set between clips, no use here); a request that has waited longer than kStale is dropped.
namespace {
using Clock = std::chrono::steady_clock;
struct Pending {
    uint32_t clip;
    Clock::time_point asked;
};
std::vector<Pending> g_lines;
bool g_draining = false;
uint32_t g_drained = 0xFFFFFFFF;   // the clip the queue played last
Clock::time_point g_busy_until{};
constexpr auto kStale = std::chrono::seconds(5);
constexpr size_t kQueue = 2;

bool Queueing() { return dw3::DubPal() && ::kernel::R32(0x2469CC) == 0; }

// the clip's German length, or zero for a clip the pack has none of
Clock::duration Length(uint32_t clip) {
    const dw3::Dub* v = dw3::DubNow();
    if (!v) return {};
    auto it = v->clips.find(clip);
    if (it == v->clips.end() || it->second.second <= 0x30) return {};
    double s = double(it->second.second - 0x30) / 36.0 * 64.0 / 22050.0;
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(s + 0.15));
}

void Started(uint32_t clip) { g_busy_until = Clock::now() + Length(clip); }
}  // namespace

// The clip asked for last with German active and when: while it still loads (the voice state [0x274818] 1) the stops
// that would cancel it pass it by (Dw3GermanStopLoading, Dw3GermanKeepLoading). A German line runs longer than the
// English timing, so the next one is asked for as it ends: its load then waits for the old stream to stop, and the
// scene's next step or a music change cancels it while it waits (Hu Lao Gate XL: Lu Bu's "Aus dem Weg!" right after
// the soldier's 4.4 s line, and his theme)
namespace {
uint32_t g_asked = 0xFFFFFFFF;
Clock::time_point g_asked_at{};
constexpr auto kProtect = std::chrono::seconds(3);
bool g_start_pending = false;   // the clip asked for last starts once loaded (a paragraph found it loading)

bool Protected() {
    return dw3::DubPal() && ::kernel::R32(0x274818) == 1 && ::kernel::R32(0x2184F4) == g_asked &&
           Clock::now() - g_asked_at < kProtect;
}

// a few lines on the voice loader around a request, to see what becomes of it (capped)
int g_trace = 0;
void Trace(const char* what, uint32_t caller) {
    if (g_trace <= 0) return;
    g_trace--;
    LOGI("german voice: %s (caller %08X): clip %u, state %u, step %u, stop pending %u", what, caller,
         ::kernel::R32(0x2184F4), ::kernel::R32(0x274818), ::kernel::R32(0x276D50), ::kernel::R32(0x2184F8) ^ 1);
}
}  // namespace

// [[hook]] at 0x17E20, a voice clip's play request ([esp + 4] the clip): true: it waits (the function returns 1)
bool Dw3GermanPlayVoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::DubPal() && !g_draining) {
        uint32_t c = ::kernel::R32(ctx.esp + 4);
        if (c != ::kernel::R32(0x2184F4)) {
            g_asked = c;
            g_asked_at = Clock::now();
            g_trace = 0;   // (24: the loader's steps around each request, in the log)
            Trace("asked", ::kernel::R32(ctx.esp));
        }
    }
    if (g_draining || !Queueing()) return false;
    uint32_t clip = ::kernel::R32(ctx.esp + 4);
    if (clip == ::kernel::R32(0x2184F4)) return false;   // the clip playing: the game's own answer
    // a scene script's line (0x5FF5B, 0x60F74) plays at once: the scene paces its own paragraphs
    uint32_t caller = ::kernel::R32(ctx.esp);
    if (caller == 0x5FF60 || caller == 0x60F79) {
        g_lines.clear();
        Started(clip);
        return false;
    }
    if (g_lines.empty() && Clock::now() >= g_busy_until) {
        Started(clip);
        return false;
    }
    if (g_lines.size() >= kQueue) g_lines.erase(g_lines.begin());
    g_lines.push_back({clip, Clock::now()});
    ctx.eax = 1;
    return true;
}

// [[hook]] at 0x1A6C0, the sound update (each frame): the next waiting clip once the last one has played
void Dw3GermanVoiceQueue(X86Context& ctx, uint8_t* base) {
    (void)base;
    static uint32_t last = 0xFFFFFFFF;
    uint32_t now_state = ::kernel::R32(0x274818) << 8 | ::kernel::R32(0x276D50);
    if (now_state != last) {
        last = now_state;
        Trace("state", 0);
    }
    // a line a paragraph found still loading starts once it has loaded (Dw3GermanParagraphLoading)
    if (g_start_pending) {
        if (Clock::now() - g_asked_at > kProtect || ::kernel::R32(0x2184F4) != g_asked) {
            g_start_pending = false;
        } else if (::kernel::R32(0x274818) == 0 && ::kernel::R32(0x274840 + 0x252C)) {
            g_start_pending = false;
            ::kernel::W32(0x3C08C8, ::kernel::R32(0x3C08C8) | 0x1000);
            ::kernel::CallGuest(ctx, 0x19290, {0xB, 0, 0x7F, 0x40, 0x3C, 0});
            static int logged = 0;
            if (logged++ < 8) LOGI("german: voice clip %u loaded after its paragraph: started", g_asked);
        }
    }
    if (g_lines.empty()) return;
    auto now = Clock::now();
    while (!g_lines.empty() && now - g_lines.front().asked > kStale) g_lines.erase(g_lines.begin());
    if (g_lines.empty() || now < g_busy_until) return;
    Pending p = g_lines.front();
    g_lines.erase(g_lines.begin());
    Started(p.clip);
    g_draining = true;
    g_drained = p.clip;
    ::kernel::CallGuest(ctx, 0x17E20, {p.clip});
    g_draining = false;
}

namespace dw3 {
// src/game/scene_voice.cpp: on XL's stages a paragraph that finds its line still loading keeps it (no stop) but would
// never start it (0x601BB skips the start at 0x601D3): it starts once loaded, as German's (Dw3GermanVoiceQueue)
void SceneStartWhenLoaded() {
    g_asked = ::kernel::R32(0x2184F4);
    g_asked_at = Clock::now();
    g_start_pending = true;
}
}  // namespace dw3

// [[hook]] at 0x601B2, a scene's next paragraph asking whether its line still loads (0x17360). The paragraph starts
// a loaded line (0x601D3: 0x19290 type 0xB, the voice object's 0x188A0: volume, then Play); a line still loading it
// stops and never starts (0x601BB). A German line can still load then (Hu Lao Gate XL: Lu Bu's "Aus dem Weg!" read
// during his entrance's loading); with German active it loads on (Dw3GermanStopLoading) and the sound update starts
// it once it has loaded, as the paragraph would have
void Dw3GermanParagraphLoading(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    if (!Protected()) return;
    g_start_pending = true;
    static int logged = 0;
    if (logged++ < 8) LOGI("german: next paragraph while clip %u loads: it starts once loaded", g_asked);
}

// [[hook]] at 0x17370, a stop of the voice (state to 2: the scene's next step 0x5FF44 / 0x601BB, its cleanup
// 0x5EA1D ...): with German active the clip asked for last passes it by while it loads (on_true "ret")
bool Dw3GermanStopLoading(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t caller = ::kernel::R32(ctx.esp);
    Trace("stop", caller);
    if (!Protected()) return false;
    static int logged = 0;
    if (logged++ < 8) LOGI("german: stop (caller %08X) while clip %u loads: it plays", caller, g_asked);
    return true;
}

// [[hook]] at 0x1765B, a music change (0x17620, an event's action) cancelling the voice clip still loading (state 1 ->
// 2): with German active the clip asked for last loads on (on_true 0x17665)
bool Dw3GermanKeepLoading(X86Context& ctx, uint8_t* base) {
    (void)base;
    Trace("music change", ::kernel::R32(ctx.esp));
    if (!Protected()) return false;
    static int logged = 0;
    if (logged++ < 8) LOGI("german: music change while clip %u loads: it plays", g_asked);
    return true;
}

namespace dw3 {

// voice_us.bns reads past kVoiceBase: the pack's voice.dat (returns the bytes now valid)
size_t GermanVoiceRead(uint64_t pos, uint8_t* buf, size_t want, size_t valid) {
    const Dub* v = DubNow();
    const uint32_t pack = DubPal();
    if (!v || pos + want <= kVoiceBase || pos >= kVoiceBase + v->size) return valid;
    uint64_t lo = std::max<uint64_t>(pos, kVoiceBase), hi = std::min<uint64_t>(pos + want, kVoiceBase + v->size);
    std::lock_guard<std::mutex> l(g_voice.lock);
    if (g_voice.file.is_open() && g_dub_file != pack) g_voice.file.close();
    if (!g_voice.file.is_open()) g_voice.file.open(PackDir(pack) / "voice.dat", std::ios::binary), g_dub_file = pack;
    g_voice.file.clear();
    g_voice.file.seekg(std::streamoff(lo - kVoiceBase));
    g_voice.file.read(reinterpret_cast<char*>(buf + (lo - pos)), std::streamsize(hi - lo));
    if (lo - pos <= valid) valid = std::max<size_t>(valid, size_t(hi - pos));
    return valid;
}

}  // namespace dw3

// the title's PRESS START (0xDA2A2 draws its two pictures at x 192, y 332, the pushes at 0xDA2FA / 0xDA330): the
// Japanese program draws it at y 356, under the Japanese logo's SHIN-SANGOKUMUSOU line; with the Japanese pictures the
// y argument of each draw call (at its call, [esp + 0x10]) moves there
void Dw3JpPressStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() == 3 && ::kernel::R32(ctx.esp + 0x10) == 332) ::kernel::W32(ctx.esp + 0x10, 356);
}

// [[hook]] at 0x19CC8, the voice loader's last step (0x19B90 step 5: the clip read into [esi + 0x250C] goes to its sound
// buffer, from + 0x30, [0x276F78] bytes). Its read (0x19BE1, ReadFileEx, done by 0x171D0) can leave the buffer
// holding the clip before when the stage loads at the same time (Hu Lao Gate XL: Lu Bu's "Aus dem Weg!" as his
// entrance loads: silent, or "Es ist Lu Bu!" again). With German active a clip with a German recording is copied into
// the buffer here from the pack's voice.dat, whatever the read did
void Dw3GermanVoiceFill(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::DubPal()) return;
    uint32_t clip = ::kernel::R32(0x2184F4), sector = 0, size = 0;
    if (!dw3::GermanClip(clip, 0, sector) || !dw3::GermanClip(clip, 1, size) || size <= 0x30) return;
    uint32_t buf = ::kernel::R32(ctx.esi + 0x250C);
    if (!buf) return;
    uint64_t pos = uint64_t(sector) * 2048;
    size_t got = dw3::GermanVoiceRead(pos, static_cast<uint8_t*>(::kernel::HostPtr(buf)), size, 0);
    static int logged = 0;
    if (logged++ < 4 || got < size)
        LOGI("german: voice clip %u filled from voice.dat (%zu of %u bytes)", clip, got, size);
}

// ---- Long German words in narrow text boxes (user 2026-11-15: "B / o / g / enabwehr" in the Database) ----
// The Latin text routines (draw 0x7F3F0, line count 0x7EBE0) measure the rest of the word from each letter (0x7EB30)
// and start a new line when it does not fit: a word wider than its whole box comes out a letter a line until its tail
// fits. German names ("Schildkroetenamulett", "Kavalleriepanzer") are wider than the item and weapon boxes (120 wide at
// glyph size 14). With German active, a text whose longest word is wider than its box is drawn (and counted) at the
// largest glyph size it fits at, down to half size.
namespace {
uint32_t Byte(uint32_t va) { return ::kernel::R32(va) & 0xFF; }

// the longest word's width at a glyph size, as 0x7EB30 measures it
int LongestWord(uint32_t s, int size) {
    int best = 0, cur = 0;
    bool in = false;
    for (int n = 0; n < 4096; n++) {
        uint32_t c = Byte(s + n);
        if (c == 0 || c == 0xA || c == 0x20) {
            best = std::max(best, cur), cur = 0, in = false;
            if (c == 0) break;
            continue;
        }
        if (c == 0x1B) {
            uint32_t k = Byte(s + n + 1);
            if (k == 0) break;
            n++;
            if (k == 'M') cur += 0x18;
            else if (k == 'G') n++;
            continue;
        }
        bool pal = dw3::g_letters && c >= 0xA0 && c <= 0xB7 && ::kernel::R32(0x2469D0) == 0;   // (a PAL letter)
        if (!pal && (c < 0x20 || c >= 0x80)) continue;
        int w = (pal ? dw3::g_letter_w[c - 0xA0] : int(::kernel::R32(0x222C60 + c * 4))) * size;
        w = (w + ((w >> 31) & 0xF)) >> 4;
        cur += w + (in ? 2 : 1);
        in = true;
    }
    return std::max(best, cur);
}

// the glyph size the text fits a box of this width at (size itself when it already fits)
int FitSize(uint32_t s, int width, int size) {
    if (size <= 4 || width <= 0 || LongestWord(s, size) + 1 < width) return size;
    int fit = size;
    while (fit > size / 2 && LongestWord(s, fit) + 1 >= width) fit--;
    return fit;
}

bool g_fit_drawing = false;

// a text argument: a string the code uses directly put to its German copy (texts.bin); the text's address after
uint32_t SwapText(X86Context& ctx, uint32_t arg) {
    uint32_t s = ::kernel::R32(ctx.esp + arg);
    auto it = dw3::g_texts.find(s);
    if (it == dw3::g_texts.end()) return s;
    ::kernel::W32(ctx.esp + arg, it->second);
    return it->second;
}
}  // namespace

namespace {
bool HasSjis(uint32_t s);                                          // (below: Japanese text with 日本語)
void KanjiLayout(uint32_t s, int width, int& lines, int& widest, int cell);
constexpr uint32_t kHelpMeasured = 0x762A9;   // (0x76290: the help bar's width call, its return address)
constexpr int kHelpCell = 20;                 // (the Japanese program's help bar: 20 x 20 kanji)
// a kanji cell for a text measured at a US glyph size: the US boxes are Latin glyphs 1.5 times as high as wide
// (14 x 21, 16 x 24 ...), and kanji are drawn square at the line height (Dw3GermanTextFit), so a Latin size measures
// at half again; the Japanese boxes' sizes (19 and up) as they are
int KanjiCell(int size) { return size > 0 && size <= 16 ? size * 3 / 2 : size; }
// the battle preparation's header's title, measured at its 32 x 32 (the header: Dw3JpPrepVsBuild below)
constexpr uint32_t kPrepTitleMeasured = 0x2ACE6;   // (0x7EC90's return address)
constexpr int kPrepTitleCell = 32;
constexpr uint32_t kGuardsFormat = 0x1D2BDC;   // "%d %ss" (the bodyguards' count and type: Dw3GermanSprintf)
}  // namespace

// [[hook]] at 0x7EC90, a text's width ([esp + 4] text): with German, a direct string's German copy measured
bool Dw3GermanTextWidth(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t from = ::kernel::R32(ctx.esp);
    uint32_t t = dw3::ServedPack() >= 3 ? SwapText(ctx, 4) : ::kernel::R32(ctx.esp + 4);
    if (HasSjis(t)) {   // (the widest line, 0x7EC90's result)
        // (the help bar measures its line at the US glyph size, 14, to right-align it; the Japanese box is 20; the
        // battle preparation's header its title at its 32)
        // (the results' stats page right-aligns the officer's title and the bodyguards' rank and title by their
        // widths, measured at size 8: drawn 24 x 24, as the Japanese program's, 0xB72BC there)
        const bool stats = from == 0xB635E || from == 0xB673F || from == 0xB6856;
        int cell = from == kHelpMeasured        ? kHelpCell
                   : from == kPrepTitleMeasured ? kPrepTitleCell
                   : stats                      ? 24
                                                : KanjiCell(int(::kernel::R32(ctx.esp + 0xC)));
        int lines = 0, widest = 0;
        KanjiLayout(t, int(::kernel::R32(ctx.esp + 8)), lines, widest, cell);
        ctx.eax = uint32_t(widest);
        return true;
    }
    if (dw3::g_active == 1 || dw3::ServedPack() >= 3) SwapText(ctx, 4);
    return false;
}

// ---- the PAL letters (French: é è à ç ... as their PAL bytes 0xA0-0xB7) ----
// The Latin text routines take bytes 0x20-0x7F (cell = byte - 0x20, width = the dword table 0x222C60 by byte, which
// ends at 0x7F: a Shift-JIS table follows). The font holds the PAL letters in cells 96-119 (byte - 0x40), as the
// European program draws them. These hooks, where each routine would skip such a byte, measure it with letters.bin's
// width and draw its cell; only with a pack that has them, and English subtitles (Japanese text's Shift-JIS second
// bytes can fall in 0xA0-0xB7). A width is (width * glyph size) / 16 rounded toward zero, as the routines'
// cdq / and edx, 0xF / add / sar 4.
namespace {
int LetterWidth(uint32_t byte) {
    if (!dw3::g_letters || byte < 0xA0 || byte > 0xB7 || ::kernel::R32(0x2469D0) != 0) return -1;
    return dw3::g_letter_w[byte - 0xA0];
}
int Scaled(int w, int size) { return int(int32_t(w * size) / 16); }
}  // namespace

// [[hook]] at 0x7EB6C, a word's width (0x7EB30), its first letter (al; glyph size edi): on_true 0x7EB89
bool Dw3LetterWordFirst(X86Context& ctx, uint8_t* base) {
    (void)base;
    int w = LetterWidth(ctx.eax & 0xFF);
    if (w < 0) return false;
    ctx.ecx = uint32_t(Scaled(w, int(ctx.edi)) + 1);
    return true;
}

// [[hook]] at 0x7EBA0, a word's next letters: on_true 0x7EB89
bool Dw3LetterWordNext(X86Context& ctx, uint8_t* base) {
    (void)base;
    int w = LetterWidth(ctx.eax & 0xFF);
    if (w < 0) return false;
    ctx.ecx += uint32_t(Scaled(w, int(ctx.edi)) + 2);
    return true;
}

// [[hook]] at 0x7ED02, a text's width (0x7EC90; glyph size ebp, the line so far edi): on_true 0x7ED2C
bool Dw3LetterTextWidth(X86Context& ctx, uint8_t* base) {
    (void)base;
    int w = LetterWidth(ctx.eax & 0xFF);
    if (w < 0) return false;
    if (ctx.edi) ctx.edi++;
    ctx.edi += uint32_t(Scaled(w, int(ctx.ebp)) + 1);
    return true;
}

// [[hook]] at 0x7EC4C, a text's line count (0x7EBE0; glyph size [esp + 0x1C]): on_true 0x7EC78
bool Dw3LetterLines(X86Context& ctx, uint8_t* base) {
    (void)base;
    int w = LetterWidth(ctx.eax & 0xFF);
    if (w < 0) return false;
    if (ctx.edi) ctx.edi++;
    ctx.edi += uint32_t(Scaled(w, int(::kernel::R32(ctx.esp + 0x1C))) + 1);
    return true;
}

// [[hook]] at 0x7F553, a letter drawn (0x7F3F0): its cell, byte - 0x40 (on_true 0x7F561, after the routine's
// cell = byte - 0x20)
bool Dw3LetterDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (LetterWidth(ctx.eax & 0xFF) < 0) return false;
    ctx.ebx = (ctx.eax & 0xFF) - 0x40;
    return true;
}

// [[hook]] at 0x7F595, the drawn letter's advance (cell ebx; glyph size [0x404820]): a PAL letter's (cells 96 on)
// from letters.bin, not the table past its end (on_true 0x7F5AC)
bool Dw3LetterAdvance(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_letters || ctx.ebx < 0x60 || ctx.ebx >= 0x78) return false;
    ctx.eax = uint32_t(Scaled(dw3::g_letter_w[ctx.ebx - 0x60], int(::kernel::R32(0x404820))));
    return true;
}

// [[hook]] at 0x14F517, sprintf ([esp + 8] the format): with German, a format the code pushes directly put to its
// German copy (the Conditions page's stock lines, "<name> is defeated": tools/xl/port_german.py cond_formats)
namespace dw3 { void ZiluanSprintf(uint32_t esp); }   // src/game/ziluan.cpp: his officer-defeated line
namespace dw3 { void HuTaoSprintf(uint32_t esp); }    // src/game/hutao.cpp: hers
namespace dw3 { void KafkaSprintf(uint32_t esp); }    // src/game/kafka.cpp: hers
namespace dw3 { void RaidenSprintf(uint32_t esp); }   // src/game/raiden.cpp: hers
namespace dw3 { void LingQiSprintf(uint32_t esp); }   // src/game/lingqi.cpp: hers
namespace dw3 { void DongBaiSprintf(uint32_t esp); }   // src/game/dongbai.cpp: hers
namespace dw3 { void GuinaifenSprintf(uint32_t esp); }   // src/game/guinaifen.cpp: hers
void Dw3GermanSprintf(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ZiluanSprintf(ctx.esp);
    dw3::HuTaoSprintf(ctx.esp);
    dw3::KafkaSprintf(ctx.esp);
    dw3::RaidenSprintf(ctx.esp);
    dw3::LingQiSprintf(ctx.esp);
    dw3::DongBaiSprintf(ctx.esp);
    dw3::GuinaifenSprintf(ctx.esp);
    // the bodyguards' line of the battle preparation's equipment panel (0x2C49B: "%d %ss", the count and type, "8
    // Soldiers"): the Japanese program writes the type and the count, "兵士" and "%d人" (0x2CFE9 / 0x2D04D); with
    // 日本語 the line is "兵士　8人", the format's two arguments swapped
    if (dw3::ServedPack() == 3 && ::kernel::R32(ctx.esp + 8) == kGuardsFormat) {
        static uint32_t jp = 0;
        static const char kJp[] = "%s\x81\x40%d\x90\x6c";   // %s　%d人
        if (!jp && (jp = mem::AllocSystem(16, 16))) std::memcpy(::kernel::HostPtr(jp), kJp, sizeof(kJp));
        if (jp) {
            const uint32_t count = ::kernel::R32(ctx.esp + 0xC), type = ::kernel::R32(ctx.esp + 0x10);
            ::kernel::W32(ctx.esp + 8, jp);
            ::kernel::W32(ctx.esp + 0xC, type);
            ::kernel::W32(ctx.esp + 0x10, count);
        }
    }
    if (dw3::g_active == 1 || dw3::ServedPack() >= 3) SwapText(ctx, 8);
    if (dw3::ServedPack() < 3) return;
    // with 日本語 the names it fills in too (an officer's or a force's, kept English in the program's tables:
    // the Database's index sorts by them): each %s argument that is a paired string, its Japanese copy
    uint32_t f = ::kernel::R32(ctx.esp + 8), arg = 0xC;
    for (int n = 0; n < 1024 && arg < 0x4C; n++) {
        uint32_t c = Byte(f + uint32_t(n));
        if (c == 0) break;
        if (c != '%') continue;
        uint32_t k = Byte(f + uint32_t(++n));
        if (k == '%') continue;
        while (k && std::strchr("-+ #0123456789.lh", int(k))) k = Byte(f + uint32_t(++n));
        if (k == 0) break;
        if (k == 's') SwapText(ctx, arg);
        arg += (k == 'f' || k == 'e' || k == 'g') ? 8 : 4;
    }
}

// [[hook]] at 0x80030, a text box set up (size, line height, width, height, x, y, word: [esp + 4] on): with 日本語,
// the Japanese program's box for this call (lang\japanese\boxes.bin, tools/xl/jp_text_boxes.py: its glyph size and
// lines for kanji, where the US one sizes the box for its Latin letters), by the call's return address
namespace {
struct JpBox { int32_t a[7]; };
// (한국어: the Korean menus' copy, lang\korean\xlm: the same boxes, tools\xl\kr_base.py)
const std::unordered_map<uint32_t, JpBox>& JpBoxes(bool kr) {
    static std::unordered_map<uint32_t, JpBox> boxes[2];
    static bool done[2] = {};
    std::unordered_map<uint32_t, JpBox>& m = boxes[kr];
    if (done[kr]) return m;
    done[kr] = true;
    std::ifstream f((kr ? dw3::XlKrDir() : dw3::LangPackDir(3)) / "boxes.bin", std::ios::binary);
    char tag[4] = {};
    uint32_t n = 0;
    if (!f.read(tag, 4) || std::memcmp(tag, "JTBX", 4) || !f.read(reinterpret_cast<char*>(&n), 4) || n > 4096) return m;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t ret = 0;
        JpBox b{};
        if (!f.read(reinterpret_cast<char*>(&ret), 4) || !f.read(reinterpret_cast<char*>(b.a), sizeof(b.a))) break;
        m[ret] = b;
    }
    LOGI("lang: %zu Japanese text boxes", m.size());
    return m;
}
}  // namespace
namespace dw3 { bool JpGuardScreenBox(X86Context& ctx, uint32_t from); }   // (jp_names.cpp)
void Dw3JpTextBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    if (dw3::JpGuardScreenBox(ctx, ::kernel::R32(ctx.esp))) return;   // (the bodyguard screen's values: jp_names.cpp)
    // the Musou ending's scroll (0xBE150: each entry drawn twice, at x 0x28 and over it at 0x2B, 16 x 24 letters in
    // one 720-wide line; each frame its rows 24 apart, 24 high): the Japanese program's (0xBF2C0 there) kanji 26 x 26
    // at the same x (0x28 its object's x, 0xBF5FC; + 3 the second drawing), 21 to a line (here 22: the files' lines,
    // $player put in, fit, not broken again); its rows 26 apart: Dw3JpEndingRow / Dw3JpEndingNext below
    if (::kernel::R32(ctx.esp) == 0xBE1AB || ::kernel::R32(ctx.esp) == 0xBE27F) {
        ::kernel::W32(ctx.esp + 4, 26), ::kernel::W32(ctx.esp + 8, 26);
        ::kernel::W32(ctx.esp + 0xC, 22 * 26);
        return;
    }
    const auto& boxes = JpBoxes(dw3::ServedPack() == 4);
    auto it = boxes.find(::kernel::R32(ctx.esp));
    if (it == boxes.end()) return;
    for (int i = 0; i < 7; i++)
        if (it->second.a[i] != INT32_MIN) ::kernel::W32(ctx.esp + 4 + 4 * uint32_t(i), uint32_t(it->second.a[i]));
    // the battle preparation header's title (0x2AB24 in 0x2A9C0): 4 below the panel's top, as the Japanese program's
    // (the US one puts a one-line title 6 lower, into the forces' line under its 32 x 32 kanji)
    const uint32_t from = ::kernel::R32(ctx.esp);
    if (from == 0x2AB29) ::kernel::W32(ctx.esp + 0x18, ::kernel::R32(ctx.ebp - 4) + 4);
    // the results' bodyguard count (0xB6670, its digit right of x0 + 0x130): the Japanese program's "%d人" box is from
    // x0 + 0x110 (0xB75BC there): the digit there, its 人 after it (src/game/jp_names.cpp Dw3JpStatsReading)
    // (the digit itself a Latin one: at the US program's 16 wide, centered in the Japanese 24 cell, not stretched)
    if (from == 0xB6675) {
        ::kernel::W32(ctx.esp + 4, 0x10);
        ::kernel::W32(ctx.esp + 0x14, ::kernel::R32(ctx.esp + 0x14) - 0x20 + 4);
        dw3::JpGuardCountShown();
    }
    // the weapon page's name (0x7CE5A, at y0 + 0x96): the Japanese program's at y0 + 0x9C, its reading 12 above
    // (0x7DF27 / 0x7DFAF there)
    if (from == 0x7CE5F) ::kernel::W32(ctx.esp + 0x18, ::kernel::R32(ctx.esp + 0x18) + 6);
}

// [[hook]] at 0x1AD30, the Database's text routine (its texts laid out in a box and drawn into its page: [esp + 4]
// the text, [esp + 0x18] glyph size, [esp + 0x1C] line height, [esp + 0x30] width): with 日本語 a Japanese text at the
// Japanese program's sizes (its routine 0x1AB90, called at 0x1B365 / 0x1B44D / 0x1B60E): the officer's name 24 x 24,
// the line under it 22 x 22, the biography 22 x 22 (13 kanji to its 286 pixels, as its lines are broken)
void Dw3JpDatabaseText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    // (한국어: the years centered 25 further right, as the Korean program's page: measured on the PS2, the user's 2 Dec
    // shots)
    if (dw3::Ps2Layout() && ::kernel::R32(ctx.esp) == 0x1B4B5)
        ::kernel::W32(ctx.esp + 0xC, ::kernel::R32(ctx.esp + 0xC) + 25);
    uint32_t size = 0;
    switch (::kernel::R32(ctx.esp)) {
        case 0x1B3E4: size = 24; break;   // the name
        case 0x1B463: size = 22; break;   // the line under it
        case 0x1B7F1: size = 22; break;   // the biography
        default: return;
    }
    uint32_t s = ::kernel::R32(ctx.esp + 4);
    auto t = dw3::g_texts.find(s);
    if (!HasSjis(t == dw3::g_texts.end() ? s : t->second)) return;
    ::kernel::W32(ctx.esp + 0x18, size);
    ::kernel::W32(ctx.esp + 0x1C, size);
    // the Japanese list's name in 4 kanji (its reading beside it), the header's name 8 lower (its reading above):
    // jp_names.cpp Dw3JpDatabaseListReading / Dw3JpDatabaseHeadReading
    // (+ 1: 4 kanji fill 96 exactly, which KanjiLayout counts as a second line, lifting the name 12)
    if (::kernel::R32(ctx.esp) == 0x1B3E4) ::kernel::W32(ctx.esp + 0x30, 4 * 24 + 1);
    if (::kernel::R32(ctx.esp) == 0x1B463) ::kernel::W32(ctx.esp + 0x10, ::kernel::R32(ctx.esp + 0x10) + 8);
    // 한국어: the Korean program's page (measured on the PS2, the user's 2 Dec shots): the biography 15 lower, its
    // lines broken as its drawer breaks them: 22-wide syllables, a space half of one (Dw3KrKanjiSpace), a syllable
    // that would start 264 or more into the line on the next (가규's six lines all as the PS2's)
    if (dw3::Ps2Layout()) {
        if (::kernel::R32(ctx.esp) == 0x1B7F1) {
            ::kernel::W32(ctx.esp + 0x10, ::kernel::R32(ctx.esp + 0x10) + 15);
            // (中文: its lines of 12 at 22 fill the 264 exactly, which KanjiLayout counts as two: one wider)
            ::kernel::W32(ctx.esp + 0x30, dw3::KrLayout() ? 264 : 265);
        }
    }
}

// [[hook]] at 0x7EBE0, a text's line count ([esp + 4] text, [esp + 8] width, [esp + 0xC] glyph size)
// ---- Japanese text with the Japanese pack's pictures (the LANGUAGE row's 日本語) ----
// The US program draws its menus' text with the Latin routines (draw 0x7F3F0, width 0x7EC90, line count 0x7EBE0: bytes
// 0x20-0x7F only); the Japanese program, at the same places, the kanji routine 0x7F650 (the same five arguments: the
// font's glyphs found by Shift-JIS code, 0x7ED50; Shift-JIS pairs and digits drawn a cell [0x404820] apart, a new line
// at the box's right [0x404824] or a line feed; other ASCII skipped). With 日本語 a text holding Shift-JIS is drawn by
// it and measured as it lays text out; English text keeps the Latin routines.
namespace {
constexpr uint32_t kKanjiDraw = 0x7F650, kCellWidth = 0x404820;
bool HasSjis(uint32_t s) {
    if (!s || dw3::ServedPack() < 3) return false;
    for (int n = 0; n < 4096; n++) {
        uint32_t c = Byte(s + n);
        if (c == 0) return false;
        if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) return true;
    }
    return false;
}
// lines and the widest line's width of a Shift-JIS text in a box this wide, as 0x7F650 lays it out
void KanjiLayout(uint32_t s, int width, int& lines, int& widest, int cell) {
    if (cell <= 0 || cell > 64) cell = int(::kernel::R32(kCellWidth));
    if (cell <= 0 || cell > 64) cell = 0x18;
    int x = 0;
    lines = 0, widest = 0;
    for (int n = 0; n < 4096; n++) {
        uint32_t c = Byte(s + n);
        if (c == 0) break;
        if (c == 0xA) { widest = std::max(widest, x), x = 0, lines++; continue; }
        if (c == 0x1B) {
            uint32_t k = Byte(s + n + 1);
            if (k == 0) break;
            n++;
            if (k == 'G') n++;
            else if (k == 'M') n++, x += 0x18;
            continue;
        }
        bool pair = (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC);
        if (pair) {
            if (Byte(s + n + 1) == 0) break;
            n++;
        } else if (c == ' ' && dw3::KrLayout()) {   // (한국어: half a cell, none opening a line)
            if (x == 0) continue;
            x += cell / 2;
            if (width > 0 && x >= width) widest = std::max(widest, x), x = 0, lines++;
            continue;
        } else if (c < '0' || c > '9') {
            continue;
        }
        x += cell;
        if (width > 0 && x >= width) widest = std::max(widest, x), x = 0, lines++;
    }
    widest = std::max(widest, x);
}
}  // namespace

// [[hook]] at 0x7F76B (on_true 0x7F7FD), the kanji drawer at a single byte that isn't a line feed or ESC (al: it
// draws digits, skips the rest): with 한국어 a space (the Database's biographies keep theirs: tools\xl\kr_base.py)
// moves the pen half a cell, as the Korean program's drawer, onto the next line at the box's right as a syllable
// does; none opens a line
bool Dw3KrKanjiSpace(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((ctx.eax & 0xFF) != ' ' || !dw3::KrLayout()) return false;
    const uint32_t left = ::kernel::R32(0x406668), x = ::kernel::R32(0x40481C);
    if (x == left) return true;
    const uint32_t nx = x + ::kernel::R32(0x404820) / 2;
    if (int32_t(nx) >= int32_t(::kernel::R32(0x404824))) {
        ::kernel::W32(0x40481C, left);
        ::kernel::W32(0x404834, ::kernel::R32(0x404834) + ::kernel::R32(0x404848));
    } else {
        ::kernel::W32(0x40481C, nx);
    }
    return true;
}

// [[hook]] at 0x7ED50, the kanji font's glyph search ([esp + 4] the Shift-JIS code; on_true ret, eax the glyph): a
// code below the table's first (0x8140) runs its binary search's upper bound under zero and reads far past the
// table (an Ending in Japanese, the user 17 Nov: code 0x8081); such a code gets glyph 0, as an unknown code does
bool Dw3KanjiGlyphLow(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t code = ::kernel::R32(ctx.esp + 4);
    if (code >= ::kernel::R32(0x222E60)) return false;
    static int logged = 0;
    if (logged++ < 4) LOGW("kanji: code %04X under the font's first, drawn blank", code);
    ctx.eax = 0;
    return true;
}

// [[hook]] at 0xC0922 (on_true 0xC0927), the Musou ending's line made (0xC0480: an entry of files 7 - 10, its $player
// / $force put in, then re-flowed by 0xC02C0(buffer, text, length, flag) at English word boundaries into the 0x2C7
// buffer it returns): the Japanese program has no such step (its 0xBF970 returns the text as it is, its lines broken
// by the file). With 日本語 a Japanese text is copied as it is: re-flowed it was torn mid-character, the ending's
// scroll nonsense (the user 18 Nov)
// 한국어: the Korean disc's particles after a name ($player$ha ...) are written as their fallbacks (은(는) ...:
// tools\xl\korean.py particles); with the name put in, each becomes the form the Korean program picks by the name's
// last syllable (하후돈은, 강유는), from the pack's xlm\particles.bin (korean.particle_table)
namespace {
struct KrParticle { std::string fallback, after_final, after_vowel; };
struct KrParticles { std::vector<KrParticle> forms; std::unordered_set<uint32_t> finals; };
const KrParticles& Particles() {
    static KrParticles p;
    static bool done = false;
    if (done) return p;
    done = true;
    std::ifstream f(dw3::XlKrDir() / "particles.bin", std::ios::binary);
    char tag[4] = {};
    uint32_t n = 0, m = 0;
    if (!f.read(tag, 4) || std::memcmp(tag, "KRPT", 4) || !f.read(reinterpret_cast<char*>(&n), 4) || n > 16) return p;
    auto str = [&](std::string& s) {
        uint8_t len = 0;
        if (!f.read(reinterpret_cast<char*>(&len), 1)) return false;
        s.resize(len);
        return bool(f.read(s.data(), len));
    };
    for (uint32_t i = 0; i < n; i++) {
        KrParticle k;
        if (!str(k.fallback) || !str(k.after_final) || !str(k.after_vowel) || k.fallback.empty()) return p = {}, p;
        p.forms.push_back(k);
    }
    if (!f.read(reinterpret_cast<char*>(&m), 4) || m > 4096) return p = {}, p;
    for (uint32_t i = 0; i < m; i++) {
        uint16_t c = 0;
        if (!f.read(reinterpret_cast<char*>(&c), 2)) return p = {}, p;
        p.finals.insert(c);
    }
    return p;
}
// each fallback right after a two-byte character: that character's form (a name not ending in a syllable keeps it)
void KrPickParticles(std::string& t) {
    const KrParticles& p = Particles();
    if (p.forms.empty()) return;
    for (size_t i = 2; i < t.size(); i++) {
        for (const KrParticle& k : p.forms) {
            if (t.compare(i, k.fallback.size(), k.fallback) != 0) continue;
            const uint8_t a = uint8_t(t[i - 2]), b = uint8_t(t[i - 1]);
            if (!((a >= 0x81 && a <= 0x9F) || (a >= 0xE0 && a <= 0xFC))) break;
            const std::string& pick = p.finals.count((uint32_t(a) << 8) | b) ? k.after_final : k.after_vowel;
            t.replace(i, k.fallback.size(), pick);
            i += pick.size() - 1;
            break;
        }
    }
}
}  // namespace

bool Dw3JpEndingNoWrap(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t dst = ::kernel::R32(ctx.esp), src = ::kernel::R32(ctx.esp + 4);
    if (dw3::ServedPack() < 3 || !dst || !HasSjis(src)) return false;
    std::string t;
    for (uint32_t n = 0; n < 0x2C6 && Byte(src + n); n++) t += char(Byte(src + n));
    if (dw3::KrLayout()) KrPickParticles(t);
    for (size_t n = 0; n < t.size(); n++) ::kernel::G<uint8_t>(dst + uint32_t(n)) = uint8_t(t[n]);
    ::kernel::G<uint8_t>(dst + uint32_t(t.size())) = 0;
    return true;
}

// [[hook]]s in 0xC0480 (the Musou ending's line, its $ tokens put in): at 0xC05A9 ($player), 0xC06F9 ($son) and
// 0xC0801 ($king, $boss) ecx the name about to be copied, esi its length, an English name (0x237568); with 日本語 its
// Japanese one (0x237968, the same number), as the Japanese program puts in (the user 29 Nov: a blank where the name
// was, its letters skipped by the kanji routine). At 0xC060F ($force: [esp] "Wei" / "Wu" / "Shu", esi its length)
// 魏 / 呉 / 蜀.
namespace {
uint32_t GuestLength(uint32_t t) {
    uint32_t n = 0;
    while (n < 64 && Byte(t + n)) n++;
    return n;
}
}  // namespace
void Dw3JpEndingName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || !ctx.ecx) return;
    for (uint32_t i = 0; i < 256; i++) {
        if (::kernel::R32(0x237568 + 4 * i) != ctx.ecx) continue;
        const uint32_t jp = ::kernel::R32(0x237968 + 4 * i);
        if (!jp || !HasSjis(jp)) return;
        ctx.ecx = jp, ctx.esi = GuestLength(jp);
        return;
    }
}
void Dw3JpEndingForce(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    if (dw3::ServedPack() == 4) {   // (한국어: the force's word from the menus' texts, 위 / 오 / 촉: tools\xl\kr_program.py)
        auto it = dw3::g_texts.find(::kernel::R32(ctx.esp));
        if (it != dw3::g_texts.end()) ::kernel::W32(ctx.esp, it->second), ctx.esi = GuestLength(it->second);
        return;
    }
    static uint32_t words = 0;   // 魏 呉 蜀, 4 bytes each
    if (!words) {
        words = mem::AllocSystem(16, 16);
        if (!words) return;
        const uint8_t w[12] = {0xE9, 0xB0, 0, 0, 0x8C, 0xE0, 0, 0, 0xE5, 0x86, 0, 0};
        std::memcpy(::kernel::HostPtr(words), w, sizeof(w));
    }
    const uint32_t s = ::kernel::R32(ctx.esp);
    const uint32_t k = s == 0x1D20B4 ? 0 : s == 0x1D20B0 ? 1 : s == 0x1D20AC ? 2 : 3;   // Wei Wu Shu
    if (k > 2) return;
    ::kernel::W32(ctx.esp, words + 4 * k);
    ctx.esi = 2;
}

// [[hook]]s in the Musou ending's scroll (0xBEF90, each frame; the Japanese program's 0xC05E0): its rows 24 apart and
// 24 high there, 26 and 26 in the Japanese one. At 0xBEFEA (eax a row's y - 0x18, its fade), 0xBF083 (edx its
// glyphs' bottom, y + 0x18), 0xBF0CF (edx the second drawing's bottom, y + 0x1B) and 0xBF119 (eax the next row's
// offset, + 0x18): 2 more, with 日本語
void Dw3JpEndingFade(X86Context& ctx, uint8_t* base) {   // 0xBEFEA
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.eax -= 2;
}
void Dw3JpEndingBottom(X86Context& ctx, uint8_t* base) {   // 0xBF083, 0xBF0CF
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.edx += 2;
}
void Dw3JpEndingRowNext(X86Context& ctx, uint8_t* base) {   // 0xBF119
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.eax += 2;
}
// [[hook]]s where the next paragraph is let in (0xC1163 ... 0xC202C: ecx = 0x1A8 - its lines x 24, compared with the
// paragraph before's place): the Japanese program's 0x1A6 - lines x 26
void Dw3JpEndingNext(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    const int lines = (0x1A8 - int(ctx.ecx)) / 24;
    ctx.ecx = uint32_t(0x1A6 - lines * 26);
}

// [[hook]] at 0xBE9F3, the Musou ending's glyph loop (0xBE8D0: its two text buffers, [edi + [0x5982A0] x 4 + 0x585F58]
// each, esi the glyph's packet x 0xD0): the US program sets the font texture and palette once a buffer, from its
// first glyph's TEX0 (+ 0x11CD0 / + 0x11CD4, + 0x11CD8 / + 0x11CDC: 0xEB5B0, then 0xECC70 its texture and palette),
// enough for the Latin font's one palette. The Japanese program sets them again for each glyph (0xC0017 there):
// the kanji font holds two glyphs a texel, its palette picking one, so with one palette a line every glyph in the
// other half showed its partner (大 as 台, the user 18 Nov). With 日本語 each glyph's own, as there
// Only the palette differs between glyphs (one font texture): the palette a glyph's TEX0 names (its CBP, (hi >> 5) &
// 0x3FFF; 0xEBA00 the palette object, as 0xECC70 finds it) set when it is not the one set already, with D3D's
// SetPalette (0x159390): 0xECC70 a glyph, every frame, slowed the ending's movie (the user 29 Nov)
namespace {
uint32_t g_ending_cbp = ~0u;   // the palette set for the ending's glyphs (its CBP)
uint32_t EndingBuffer(X86Context& ctx) { return ::kernel::R32(ctx.edi + ::kernel::R32(0x5982A0) * 4 + 0x585F58); }
uint32_t GlyphCbp(uint32_t g) { return (::kernel::R32(g + 0x11CD4) >> 5) & 0x3FFF; }
}  // namespace
// [[hook]] at 0xBE94A (0xECC70 has set a buffer's first glyph's texture and palette)
void Dw3JpEndingBufferTex(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t b = EndingBuffer(ctx);
    g_ending_cbp = b ? GlyphCbp(b) : ~0u;
}
void Dw3JpEndingGlyphTex(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    const uint32_t b = EndingBuffer(ctx);
    if (!b) return;
    const uint32_t cbp = GlyphCbp(b + ctx.esi);
    if (cbp == g_ending_cbp) return;
    const uint32_t saved = ctx.ecx;
    ctx.ecx = ::kernel::CallGuest(ctx, 0xEB5B0, {});
    const uint32_t palette = ::kernel::CallGuest(ctx, 0xEBA00, {cbp});
    ctx.ecx = saved;
    ::kernel::CallGuest(ctx, 0x159390, {0, palette});
    g_ending_cbp = cbp;
}

// [[hook]] at 0xC20E5, the Musou ending set up (0xC2070: its counters cleared, each paragraph with a text reset by
// 0xBE480): each paragraph's shown flag (0x5843E0 + 0x3C n, 13 of them, set as it starts to scroll, cleared as it
// leaves the top; 0xBE8D0 draws those set) is left as it was. An ending cut short (a save reloaded, the user 29 Nov)
// left its last paragraphs shown: the next ending drew them, made again at its box's y (448), over each other at the
// bottom from its first frame. With 日本語 cleared here
void Dw3JpEndingShownClear(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (dw3::ServedPack() < 3) return;
    for (uint32_t n = 0; n < 13; n++) ::kernel::W32(0x5843E0 + 0x3C * n, 0);
}

void Dw3GermanWrapFit(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t t = dw3::ServedPack() >= 3 ? SwapText(ctx, 4) : ::kernel::R32(ctx.esp + 4);
    if (HasSjis(t)) {   // (0x7EBE0 counts the line breaks: it counts a stand-in of that many line feeds)
        static uint32_t feeds = 0;
        if (!feeds) feeds = mem::AllocSystem(256, 16);
        if (!feeds) return;
        int lines = 0, widest = 0;
        KanjiLayout(t, int(::kernel::R32(ctx.esp + 8)), lines, widest, KanjiCell(int(::kernel::R32(ctx.esp + 0xC))));
        lines = std::clamp(lines, 0, 255);
        std::memset(::kernel::HostPtr(feeds), 0xA, size_t(lines));
        ::kernel::G<uint8_t>(feeds + uint32_t(lines)) = 0;
        ::kernel::W32(ctx.esp + 4, feeds);
        return;
    }
    if (dw3::g_active != 1) return;
    uint32_t s = SwapText(ctx, 4);
    int width = int(::kernel::R32(ctx.esp + 8)), size = int(::kernel::R32(ctx.esp + 0xC));
    int fit = FitSize(s, width, size);
    if (fit != size) ::kernel::W32(ctx.esp + 0xC, uint32_t(fit));
}

// [[hook]] at 0x7F3F0, a text drawn in the box 0x80030 set up ([esp + 0x14] the text, [esp + 0xC] its packet's
// letters; glyph size [0x404820], line height [0x404848], the box from [0x406668] to [0x404824], [0x404838] to
// [0x404830]); on_true "ret": drawn at the size that fits, the box's sizes put back after.
// - with a pack: a word wider than its box at the glyph size it fits at;
// - an item description (kDescLetters: tools/xl/items_xbe.py DESC_LETTERS, the GET ITEM box, the detail box): the
//   PAL packs' are up to 90 letters, more lines than the box (192 x 63) has: glyph size and line height go down
//   together until its lines fit the box's height (to half size at most)
constexpr uint32_t kGlyphSize = 0x404820, kLineHeight = 0x404848, kBoxLeft = 0x406668, kBoxRight = 0x404824,
                   kBoxTop = 0x404838, kBoxBottom = 0x404830;
constexpr uint32_t kDescLetters = 90;
constexpr uint32_t kCursorX = 0x40481C, kCursorY = 0x404834, kColour = 0x404828;   // (the box's pen and colour)

// ---- the battle preparation's header with 日本語 ----
// The US program builds the header's page once for each player (0x2AD55: the frame, a VS picture, the title and two
// lines, each side's force: the force table 0x237D68, English and Japanese by turns, the sides' forces at 0x344304) and
// places and draws it each frame (0x2A9C0, the panel's corner at [ebp - 0x10], [ebp - 4], the page at [ebp - 0x20]):
// the VS between the two lines, each line its force centered. The Japanese program's header (0x2ADA0 there) has, from
// the panel's corner: the title (32 x 32 kanji, centered at 0x68, 4 down: the US title's place), the forces in 24 x 24
// kanji 0x24 down, each centered in its 72 (the first side's from 0x78, the second's from 0xF0) with the VS picture
// (HUD atlas B 0x30, 0x1D8, 48 x 24) at 0xC0, 0x24 between them, and the commanders (0x87310 = the US 0x866C0, the
// side's commander's name number) 0x3C down, each centered in its 96 (from 0x5C, from 0xF4) with 総大将 (0x60, 0x1D8,
// 80 x 24) at 0xB0, 0x3C. With 日本語 the US header is laid out so: its VS picture at the Japanese one's place and size,
// its first line the two forces and its second the two commanders, each part at its place in its side's colour (3 the
// first side's, 1 the second's, as 0x7F880 gives the lines), and 総大将 a picture of its own: a packet list of one
// sprite (0xC8B60, 0xC9460 as the page's VS) added to the frame's chain after the page (0xE7390).
constexpr uint32_t kForces = 0x237D68, kSideForce = 0x344304, kCommander = 0x866C0, kNameTable = 0x237568;
constexpr uint32_t kPrepLineDrawn = 0x2AC02;          // (0x7F3F0's return address in 0x2A9C0: the line at [ebp - 0x14])
constexpr uint32_t kGlyphPacket = 0xD0;               // (a glyph's packet in a line's buffer)
constexpr uint32_t kListHeader = 0xC8B60, kSprite = 0xC9460, kKick = 0xE7390;
namespace dw3 { uint32_t XlForceName(uint32_t f); }   // src/game/xl_forces.cpp: XL's forces 21-24
namespace {
std::string GuestString(uint32_t p) {
    std::string s;
    for (uint32_t n = 0; p && n < 24 && Byte(p + n); n++) s += char(Byte(p + n));
    return s;
}
std::string SideForce(uint32_t side) {   // the side's force in Japanese
    const uint32_t force = ::kernel::R32(kSideForce + 4 * side);
    if (force >= 21) {   // (the table's forces: 0x15 entries, Bandits / Rogues / Pirates last; XL's 21-24 its own)
        const uint32_t xl = dw3::XlForceName(force);
        return xl && Byte(xl) >= 0x81 ? GuestString(xl) : std::string();
    }
    const uint32_t jp = ::kernel::R32(kForces + 8 * force + 4);
    // (the program's own strings; 한국어: the Korean pack's copies, in its own memory)
    const bool ok = (jp >= 0x1D0000 && jp < 0x240000) || (dw3::ServedPack() == 4 && jp && Byte(jp) >= 0x81);
    return ok ? GuestString(jp) : std::string();
}
std::string SideCommander(X86Context& ctx, uint32_t side) {   // the side's commander in Japanese
    const uint32_t who = ::kernel::CallGuest(ctx, kCommander, {side});
    if (who >= 256) return {};
    const uint32_t name = ::kernel::R32(kNameTable + 4 * (who + 256));   // (the names in Shift-JIS)
    return name && Byte(name) >= 0x81 ? GuestString(name) : std::string();
}
uint32_t GuestCopy(uint32_t& buf, const std::string& s) {
    if (!buf) buf = mem::AllocSystem(32, 16);
    if (!buf || s.size() > 30) return 0;
    std::memcpy(::kernel::HostPtr(buf), s.c_str(), s.size() + 1);
    return buf;
}
void W16(uint32_t va, uint32_t v) { ::kernel::G<uint16_t>(va) = uint16_t(v); }
// a sprite packet's corners (0xC9460's packet: x, y << 4 at + 0x80 and + 0x90)
void PlaceSprite(uint32_t pkt, int x, int y, int w, int h) {
    W16(pkt + 0x80, uint32_t(x) << 4), W16(pkt + 0x82, uint32_t(y) << 4);
    W16(pkt + 0x90, uint32_t(x + w) << 4), W16(pkt + 0x92, uint32_t(y + h) << 4);
}
uint32_t g_commander_list = 0;   // 総大将's packet list (header + one sprite), built with the page
bool g_commander_built = false;

// a header line (0x2ABFD: [esp + 4] its glyphs' packets, + 0xC how many): its two parts at the Japanese places
bool PrepLine(X86Context& ctx) {
    const uint32_t line = ::kernel::R32(ctx.ebp - 0x14);
    if (line > 1) return false;
    static uint32_t text[2] = {};
    std::string part[2];
    for (uint32_t s = 0; s < 2; s++) part[s] = line == 0 ? SideForce(s) : SideCommander(ctx, s);
    if (part[0].empty() || part[1].empty()) return false;
    const int x0 = int(::kernel::R32(ctx.ebp - 0x10)), y0 = int(::kernel::R32(ctx.ebp - 4));
    const int y = y0 + (line == 0 ? 0x24 : 0x3C), room = line == 0 ? 3 : 4;
    const int from[2] = {line == 0 ? 0x78 : 0x5C, line == 0 ? 0xF0 : 0xF4};
    uint32_t a[5];
    for (int i = 0; i < 5; i++) a[i] = ::kernel::R32(ctx.esp + 4 + 4 * i);
    const uint32_t keep[] = {kGlyphSize, kLineHeight, kBoxLeft, kCursorX, kBoxRight, kBoxTop, kCursorY, kBoxBottom,
                             kColour};
    uint32_t was[std::size(keep)];
    for (size_t i = 0; i < std::size(keep); i++) was[i] = ::kernel::R32(keep[i]);
    uint32_t drawn = 0;
    for (uint32_t s = 0; s < 2 && drawn < a[2]; s++) {
        const int chars = int(part[s].size() / 2), x = x0 + from[s] + (room - chars) * 12;
        const uint32_t t = GuestCopy(text[s], part[s]);
        if (!t) break;
        ::kernel::W32(kGlyphSize, 24), ::kernel::W32(kLineHeight, 24);
        ::kernel::W32(kBoxLeft, uint32_t(x)), ::kernel::W32(kCursorX, uint32_t(x));
        ::kernel::W32(kBoxRight, uint32_t(x + 240));
        ::kernel::W32(kBoxTop, uint32_t(y)), ::kernel::W32(kCursorY, uint32_t(y));
        ::kernel::W32(kBoxBottom, uint32_t(y + 24));
        ::kernel::W32(kColour, s == 0 ? 3 : 1);
        drawn += ::kernel::CallGuest(ctx, kKanjiDraw, {a[0] + drawn * kGlyphPacket, a[1], a[2] - drawn, a[3], t});
    }
    for (size_t i = 0; i < std::size(keep); i++) ::kernel::W32(keep[i], was[i]);
    ctx.eax = drawn;
    return true;
}
}  // namespace

// [[hook]] at 0x2ADC0, the page's VS picture built (0xC9460: [esp] the packet, + 4 / + 8 the texture, + 0x18 u,
// + 0x1C v, + 0x20 width, + 0x24 height): with 日本語 the Japanese VS (48 wide), and 総大将's list built beside it
void Dw3JpPrepVsBuild(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    ::kernel::W32(ctx.esp + 0x20, 0x30);
    if (!g_commander_list) {   // (the chain keeps a list's address in 28 bits: low memory, as xl_options.cpp's)
        uint32_t at = 0, size = 0x1000;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at ||
            at + 0x1000 > 0x10000000u) {
            LOGW("lang: no low memory for 総大将's packets, the header without it");
            return;
        }
        g_commander_list = at;
    }
    const uint32_t tex = ::kernel::R32(ctx.esp + 4), pal = ::kernel::R32(ctx.esp + 8);
    ::kernel::CallGuest(ctx, kListHeader, {g_commander_list, 0xA});
    ::kernel::CallGuest(ctx, kSprite, {g_commander_list + 0x10, tex, pal, 0x280, 0x1C0, 0xFE00, 0x60, 0x1D8, 0x50, 0x18,
                                       2, 0, 1});
    g_commander_built = true;
}

// [[hook]] at 0x2AAB9, the VS picture placed for the frame (0x2A9C0): with 日本語 at the Japanese one's place, with a PAL
// pack at the European one's (under the middle of the names, which it centers: PalLongText below)
void Dw3JpPrepVsPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 && dw3::g_active == 1)
        PlaceSprite(::kernel::R32(ctx.ebp - 0x20) + 0x5B0, int(::kernel::R32(ctx.ebp - 0x10)) + 0xCC,
                    int(::kernel::R32(ctx.ebp - 4)) + 0x34, 0x28, 0x14);
    if (dw3::ServedPack() < 3) return;
    const int x0 = int(::kernel::R32(ctx.ebp - 0x10)), y0 = int(::kernel::R32(ctx.ebp - 4));
    PlaceSprite(::kernel::R32(ctx.ebp - 0x20) + 0x5B0, x0 + 0xC0, y0 + 0x24, 0x30, 0x18);
}

// [[hook]] at 0x2AC22, the header's page added to the frame's chain (0xE7390([ebp - 0x18], page, 0x3BF, 0, 0, 0)):
// with 日本語 総大将 after it, at its place; with a PAL pack its title's and names' list (PalLongText below)
namespace { void PalHeaderKick(X86Context& ctx); }
void Dw3JpPrepCommander(X86Context& ctx, uint8_t* base) {
    (void)base;
    PalHeaderKick(ctx);
    if (dw3::ServedPack() < 3 || !g_commander_built) return;
    const int x0 = int(::kernel::R32(ctx.ebp - 0x10)), y0 = int(::kernel::R32(ctx.ebp - 4));
    // (中文 PS2 / RE: the Taiwanese disc's 總帥 is two kanji in the left of the 80-wide cell, its middle 29 in: placed
    // under the VS's middle, 0xC0 + 24, as 総大将's three fill theirs)
    const int x = dw3::Ps2Layout() && !dw3::KrLayout() ? 0xBA : 0xB0;
    PlaceSprite(g_commander_list + 0x10, x0 + x, y0 + 0x3C, 0x50, 0x18);
    ::kernel::CallGuest(ctx, kKick, {::kernel::R32(ctx.ebp - 0x18), g_commander_list, 0xB, 0, 0, 0});
}

// ---- readings (furigana) over names with 日本語 ----
// The Japanese program writes a name's reading in 12 x 12 kana over it, centered, its top 12 above the name's, where
// a name has its own place: the item and weapon pages (0x2ED4E, 0x2DDCA, 0x7DF41, 0x7E5A2 there). The US program's
// drawings of those names (by their 0x7F3F0 calls' return addresses) get it: drawn after the name into the glyphs
// after its own (the drawing's buffer has room: 26 for an item, 16 for a weapon, the longest name and reading 5 + 11).
// The readings are the Japanese program's (lang\japanese\readings.bin: tools\xl\jp_program_strings.py readings).
namespace {
constexpr uint32_t kReadingSites[] = {0x2E2E2, 0x7D4BB, 0x2D3ED, 0x7CE84};   // (items x 2, weapons x 2)
constexpr int kReadingCell = 12;
bool IsReadingSite(uint32_t from) {
    if (dw3::ServedPack() != 3) return false;
    for (uint32_t s : kReadingSites)
        if (s == from) return true;
    return false;
}
const std::unordered_map<std::string, std::string>& Readings() {
    static std::unordered_map<std::string, std::string> m;
    static bool read = false;
    if (read) return m;
    read = true;
    // (the base game's names', and XL's from the Japanese XL disc: xl\runan\jp, tools\xl\port_japanese_xl.py)
    const std::filesystem::path xl_jp = dw3::XlJpDir();
    for (const std::filesystem::path& p : {dw3::LangPackDir(3) / "readings.bin",
                                           xl_jp.empty() ? std::filesystem::path() : xl_jp / "readings.bin"}) {
    std::ifstream f(p, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t n = 0;
    if (d.size() < 8 || std::memcmp(d.data(), "JPRD", 4)) continue;
    std::memcpy(&n, d.data() + 4, 4);
    size_t o = 8;
    for (uint32_t i = 0; i < n && o < d.size(); i++) {
        const size_t a = d[o];
        if (o + 1 + a >= d.size()) break;
        std::string name(reinterpret_cast<const char*>(&d[o + 1]), a);
        const size_t b = d[o + 1 + a];
        if (o + 2 + a + b > d.size()) break;
        m[name] = std::string(reinterpret_cast<const char*>(&d[o + 2 + a]), b);
        o += 2 + a + b;
    }
    }
    LOGI("lang: %zu Japanese readings", m.size());
    return m;
}
// after a name drawn (a: the drawing's arguments, ctx.eax its glyphs; x0, y0 where it began, cell its glyphs' width)
// The Musou ending's scroll (0xBEF90, each frame) puts a paragraph's glyph packets on its rows by counts of the
// text's bytes a line (one Latin letter, one glyph): a kanji is two bytes, one glyph, so a row took two lines' glyphs
// and drew them over each other (the user 18 Nov). With 日本語 each two-byte character's glyph is followed by one of
// no width, the packets as many as the bytes. (the two drawings of a line: 0xBE1C1 and 0xBE296, returns below)
constexpr uint32_t kEndingShadowDrawn = 0xBE1C6, kEndingDrawn = 0xBE29B;
void PadEndingGlyphs(X86Context& ctx, uint32_t buf, uint32_t text, uint32_t room) {
    // per text byte (line feeds aside) one packet: a two-byte character's glyph and an empty one before it, a digit's
    // glyph, and for a byte 0x7F650 skips (other ASCII: a space before $son, say) an empty one of its own, a copy of
    // the next glyph with no width (the user 29 Nov: a line with a skipped byte took the next line's glyphs)
    const uint32_t drawn = ctx.eax;
    std::vector<uint8_t> unit;   // per glyph drawn and per skipped byte, in order: 1 glyph, 2 two-byte glyph, 0 skipped
    uint32_t glyphs = 0;
    for (uint32_t i = 0; i < 1024 && Byte(text + i) && glyphs < drawn;) {
        const uint8_t c = Byte(text + i);
        if (c == '\n') { i++; continue; }
        if (c == 0x1B) { i += Byte(text + i + 1) == 'G' ? 3 : 2; continue; }   // (escape codes: no glyph, not counted)
        const bool two = (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC);
        if (two) unit.push_back(2), glyphs++, i += 2;
        else if (c >= '0' && c <= '9') unit.push_back(1), glyphs++, i++;
        else unit.push_back(0), i++;
    }
    while (!unit.empty() && unit.back() == 0) unit.pop_back();   // (after the last glyph: nothing to copy)
    uint32_t total = 0;
    for (uint8_t u : unit) total += u ? u : 1;
    if (total > room || glyphs != drawn || !drawn) return;   // (no room, or the glyphs not the text's: left as drawn)
    uint8_t* b = static_cast<uint8_t*>(::kernel::HostPtr(buf));
    uint32_t to = total, k = drawn;
    for (size_t n = unit.size(); n-- > 0;) {
        if (unit[n]) {
            k--, to--;
            if (to != k) std::memmove(b + to * kGlyphPacket, b + k * kGlyphPacket, kGlyphPacket);
            if (unit[n] == 1) continue;
        }
        to--;   // an empty one: a copy of the glyph after it, its corners all at its left (no width; the glyph's own
                // palette before it: the ending sets each glyph's, Dw3JpEndingGlyphTex)
        std::memcpy(b + to * kGlyphPacket, b + (to + 1) * kGlyphPacket, kGlyphPacket);
        uint8_t* e = b + to * kGlyphPacket;
        uint16_t x;
        std::memcpy(&x, e + 0x80, 2);
        for (uint32_t o : {0x80u, 0x98u, 0xB0u, 0xC8u}) std::memcpy(e + o, &x, 2);
    }
    ctx.eax = total;
}

void DrawReading(X86Context& ctx, const uint32_t (&a)[5], uint32_t x0, uint32_t y0, uint32_t cell) {
    const uint32_t drawn = ctx.eax;
    if (drawn == 0 || drawn >= a[2]) return;
    std::string name;
    for (uint32_t n = 0; n < 32 && Byte(a[4] + n); n++) name += char(Byte(a[4] + n));
    auto it = Readings().find(name);
    if (it == Readings().end()) return;
    static uint32_t text = 0;
    if (!text) text = mem::AllocSystem(64, 16);
    if (!text || it->second.size() > 62) return;
    std::memcpy(::kernel::HostPtr(text), it->second.c_str(), it->second.size() + 1);
    const int name_w = int(name.size() / 2) * int(cell), read_w = int(it->second.size() / 2) * kReadingCell;
    const int x = int(x0) + (name_w - read_w) / 2, y = int(y0) - kReadingCell;
    const uint32_t keep[] = {kGlyphSize, kLineHeight, kBoxLeft, kCursorX, kBoxRight, kBoxTop, kCursorY, kBoxBottom};
    uint32_t was[std::size(keep)];
    for (size_t i = 0; i < std::size(keep); i++) was[i] = ::kernel::R32(keep[i]);
    ::kernel::W32(kGlyphSize, kReadingCell), ::kernel::W32(kLineHeight, kReadingCell);
    ::kernel::W32(kBoxLeft, uint32_t(x)), ::kernel::W32(kCursorX, uint32_t(x)), ::kernel::W32(kBoxRight, uint32_t(x + 400));
    ::kernel::W32(kBoxTop, uint32_t(y)), ::kernel::W32(kCursorY, uint32_t(y)), ::kernel::W32(kBoxBottom, uint32_t(y + 12));
    const uint32_t more = ::kernel::CallGuest(ctx, kKanjiDraw, {a[0] + drawn * kGlyphPacket, a[1], a[2] - drawn, a[3], text});
    for (size_t i = 0; i < std::size(keep); i++) ::kernel::W32(keep[i], was[i]);
    ctx.eax = drawn + more;
}
}  // namespace

// ---- the battle preparation's header and the replay's force names with a PAL pack (Deutsch, Français) ----
// The US pages hold 18 letters of a force's name and 30 of a stage's title, enough for the English ones: "Les Armées de
// Dong Zhuo" (23) lost its last word, "Les Forces de Lu Bu" its last letter (the user 24 Dec, Chi Bi), and the header
// measures the names at 16 but draws them at 12, so long ones sit right of the middle. The European program (the
// European default.xbe: the header 0x2CBA0, the replay's names 0xBE8BF) has room for 23 and 40, and lays the header out
// from the panel's corner x0, y0:
// - a force: the largest letters from 16 down to 8 that leave it on one line (0x870F0), 18 a line, centered in 224 from
//   x0 + 0x70, y0 + 0x28 + 0x1C a side; the VS mark's 40 x 20 at x0 + 0xCC, under the names' middle;
// - the title: the largest from 16 to 12 on one line, else on two, centered in 224 from x0 + 0x68; one line 24 high,
//   10 down, two 18 high, 4 down;
// - the replay's names where the US program has them (measured and drawn at 12), only longer.
// With a pack so: the letters go to packet lists of their own (a header and a packet a letter, as 総大将's above), each
// added to the frame's chain after its page (0xE7390), and the page's own letters are drawn empty.
namespace {
constexpr uint32_t kPrepTitleDrawn = 0x2AB58, kReplayNameDrawn = 0xB2704;   // (0x7F3F0's return addresses)
constexpr uint32_t kTextBox = 0x80030, kTextDraw = 0x7F3F0, kTextWidth = 0x7EC90, kTextLines = 0x7EBE0;
constexpr uint32_t kFrameHalf = 0x5982A0;                    // (which of the two frames is being built)
constexpr uint32_t kForceLetters = 23, kTitleLetters = 40;
constexpr uint32_t kHeaderLetters = kTitleLetters + 2 * kForceLetters, kReplayLetters = 2 * kForceLetters;
constexpr uint32_t Quads(uint32_t letters) { return letters * kGlyphPacket / 16; }
constexpr uint32_t kHeaderBytes = 0x10 + kHeaderLetters * kGlyphPacket, kReplayBytes = 0x10 + kReplayLetters * kGlyphPacket;
uint32_t g_pal_lists = 0;              // the header's two lists, the replay's two, an empty text
uint32_t g_header_parts[2] = {};       // the parts drawn into a header's list this frame: 1 the title, 2 / 4 the sides
uint32_t g_replay_page[2] = {};        // the page each of the replay's lists goes with, once both names are in it
uint32_t HeaderList(uint32_t i) { return g_pal_lists + i * kHeaderBytes; }
uint32_t ReplayList(uint32_t i) { return g_pal_lists + 2 * kHeaderBytes + i * kReplayBytes; }
uint32_t EmptyText() { return g_pal_lists + 2 * (kHeaderBytes + kReplayBytes); }
bool PalLayout() { return dw3::g_active == 1 && dw3::ServedPack() < 3; }
bool PalLists() {
    if (g_pal_lists) return true;
    static bool failed = false;
    if (failed) return false;
    uint32_t at = 0, size = 0x10000;   // (the chain keeps a list's address in 28 bits: low memory)
    static_assert(2 * (kHeaderBytes + kReplayBytes) + 16 <= 0x10000);
    if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at ||
        at + 0x10000 > 0x10000000u) {
        failed = true;
        LOGW("lang: no low memory for the header's long names, they stay cut");
        return false;
    }
    g_pal_lists = at;
    std::memset(::kernel::HostPtr(at), 0, 0x10000);
    return true;
}
// the largest letters from most down to least that keep text in this width on one line, else those on the fewest lines
int PalSize(X86Context& ctx, uint32_t text, uint32_t width, int most, int least, int lines_ok) {
    int best = least, fewest = lines_ok + 1;
    for (int s = most; s >= least; s--) {
        const int n = int(::kernel::CallGuest(ctx, kTextLines, {text, width, uint32_t(s)})) + 1;
        if (n <= 1) return s;
        if (n < fewest) fewest = n, best = s;
    }
    return best;
}
bool PalLongText(X86Context& ctx) {
    const uint32_t from = ::kernel::R32(ctx.esp);
    if (from != kPrepTitleDrawn && from != kPrepLineDrawn && from != kReplayNameDrawn) return false;
    const bool replay = from == kReplayNameDrawn;
    const uint32_t half = ::kernel::R32(kFrameHalf) & 1;
    uint32_t a[5];
    for (int i = 0; i < 5; i++) a[i] = ::kernel::R32(ctx.esp + 4 + 4 * i);
    uint32_t page = 0, which = half;
    if (replay) {   // (its two pages built one after the other, a name for each side: edi)
        if (ctx.edi > 1) return false;
        page = a[0] - 0x430 - ctx.edi * 18 * kGlyphPacket;
        static uint32_t next = 0;
        if (ctx.edi == 0) next ^= 1, g_replay_page[next] = 0;
        which = next;
        if (ctx.edi == 0 && g_replay_page[which ^ 1] == page) g_replay_page[which ^ 1] = 0;
    } else if (from == kPrepTitleDrawn) {
        g_header_parts[half] = 0;
    }
    const uint32_t side = replay ? ctx.edi : ::kernel::R32(ctx.ebp - 0x14);
    if (!PalLayout() || !a[4] || (side > 1 && from != kPrepTitleDrawn) || !PalLists()) return false;

    uint32_t at = 0, room = kForceLetters;
    if (replay) {
        at = ReplayList(which) + 0x10 + side * kForceLetters * kGlyphPacket;
    } else {
        const uint32_t colour = ::kernel::R32(kColour);
        const int x0 = int(::kernel::R32(ctx.ebp - 0x10)), y0 = int(::kernel::R32(ctx.ebp - 4));
        const uint32_t width = 0xE0;
        const bool title = from == kPrepTitleDrawn;
        const int size = title ? PalSize(ctx, a[4], width, 16, 12, 2) : PalSize(ctx, a[4], width, 16, 8, 1);
        const bool two = title && ::kernel::CallGuest(ctx, kTextLines, {a[4], width, uint32_t(size)}) != 0;
        const int wide = int(::kernel::CallGuest(ctx, kTextWidth, {a[4], width, uint32_t(size)}));
        const int x = x0 + (title ? 0x68 : 0x70) + (int(width) - wide) / 2;
        const int y = title ? y0 + (two ? 4 : 10) : y0 + 0x28 + int(side) * 0x1C;
        const uint32_t line = title && !two ? 0x18 : 0x12;
        at = HeaderList(half) + 0x10 + (title ? 0 : kTitleLetters + side * kForceLetters) * kGlyphPacket;
        if (title) room = kTitleLetters;
        ::kernel::CallGuest(ctx, kTextBox, {uint32_t(size), line, width, title ? 0x20u : 0x12u, uint32_t(x), uint32_t(y),
                                            0xFE00});
        ::kernel::W32(kColour, colour);   // (the box's setup puts it back to white)
        static uint32_t logged[4] = {};
        uint32_t& l = logged[title ? 2 : side];
        if (l != a[4]) l = a[4], LOGI("lang: header %s: letters %d, %d wide, at %d of the panel, %s", title ? "title" : "force",
                                      size, wide, x - x0, two ? "two lines" : "one line");
    }
    g_fit_drawing = true;
    ::kernel::CallGuest(ctx, kTextDraw, {at, a[1], room, 1, a[4]});
    ::kernel::CallGuest(ctx, kTextDraw, {a[0], a[1], a[2], 1, EmptyText()});
    g_fit_drawing = false;
    if (replay) {
        if (side == 1) g_replay_page[which] = page;
    } else {
        g_header_parts[half] |= from == kPrepTitleDrawn ? 1 : 2u << side;
    }
    ctx.eax = 0;
    return true;
}
void PalKick(X86Context& ctx, uint32_t chain, uint32_t list, uint32_t letters) {
    ::kernel::CallGuest(ctx, kListHeader, {list, Quads(letters)});
    ::kernel::CallGuest(ctx, kKick, {chain, list, Quads(letters) + 1, 0, 0, 0});
}
}  // namespace

namespace {
void PalHeaderKick(X86Context& ctx) {   // (0x2AC22: the header's frame, [ebp - 0x18] the chain)
    const uint32_t half = ::kernel::R32(kFrameHalf) & 1;
    if (g_pal_lists && g_header_parts[half] == 7) PalKick(ctx, ::kernel::R32(ctx.ebp - 0x18), HeaderList(half), kHeaderLetters);
    g_header_parts[half] = 0;
}
}  // namespace

// [[hook]] at 0xB23E3, the replay's page added to the frame's chain ([esp] the chain, [esp + 4] the page): with a PAL
// pack its force names' list after it
void Dw3PalReplayNames(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_pal_lists || !PalLayout()) return;
    const uint32_t chain = ::kernel::R32(ctx.esp), page = ::kernel::R32(ctx.esp + 4);
    for (uint32_t i = 0; i < 2; i++)
        if (page && g_replay_page[i] == page) PalKick(ctx, chain, ReplayList(i), kReplayLetters);
}

namespace dw3 { bool JpGuardLineDrawn(uint32_t from, uint32_t buf, uint32_t glyphs); }   // (jp_names.cpp)

bool Dw3GermanTextFit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3 && ::kernel::R32(ctx.esp) == kPrepLineDrawn && PrepLine(ctx)) return true;
    if (HasSjis(dw3::ServedPack() >= 3 ? SwapText(ctx, 0x14) : ::kernel::R32(ctx.esp + 0x14))) {
        uint32_t a[5];
        for (int i = 0; i < 5; i++) a[i] = ::kernel::R32(ctx.esp + 4 + 4 * i);
        const uint32_t site = ::kernel::R32(ctx.esp);
        if (site == 0x2BD53) {   // the battle preparation's officer title: right-aligned in its 0x60, as the Japanese
                                 // program's (0x2C7AC there: x0 + 0xA8 - kanji x 24)
            uint32_t bytes = 0;
            while (bytes < 32 && Byte(a[4] + bytes)) bytes++;
            const uint32_t x = ::kernel::R32(kBoxLeft) + 0x60 - bytes / 2 * 24;
            ::kernel::W32(kBoxLeft, x), ::kernel::W32(kCursorX, x);
        }
        // 0x7F650 draws each glyph [0x404820] wide and the line height high: in a US box (Latin glyphs, 14 x 21 ...)
        // with no Japanese box for it, kanji a cell of the line height apart, square, as the Japanese boxes have them
        const uint32_t size = ::kernel::R32(kGlyphSize), line = ::kernel::R32(kLineHeight);
        const bool square = size > 0 && size < line && line <= 64;
        if (square) ::kernel::W32(kGlyphSize, line);
        // 한국어: Korean runs longer than the Japanese the boxes were made for (an item's effect wrapped a third line
        // onto the help bar): a text with more lines than its box holds drawn smaller, down to 3/4
        bool shrunk = false;
        const uint32_t size_was = ::kernel::R32(kGlyphSize), line_was = ::kernel::R32(kLineHeight);
        // (not the Musou ending's lines: its box is one row high (0xBE150, Dw3JpTextBox), every paragraph "overflowed"
        // and was drawn at 3/4, its letters squeezed (Jiang Wei's, the user's captures 4 Dec))
        const bool ending = site == kEndingShadowDrawn || site == kEndingDrawn;
        {
            static int logged = 0;
            if (ending && logged++ < 2)
                LOGI("ending text: glyph %u line %u box %d x %d", size_was, line_was,
                     int(::kernel::R32(kBoxRight)) - int(::kernel::R32(kBoxLeft)),
                     int(::kernel::R32(kBoxBottom)) - int(::kernel::R32(kBoxTop)));
        }
        if (dw3::ServedPack() == 4 && !ending) {
            const int width = int(::kernel::R32(kBoxRight)) - int(::kernel::R32(kBoxLeft));
            const int height = int(::kernel::R32(kBoxBottom)) - int(::kernel::R32(kBoxTop));
            int c = int(size_was), lh = int(line_was);
            auto overflows = [&] {
                int lines = 0, widest = 0;
                KanjiLayout(a[4], width, lines, widest, c);
                return lines > 1 && lines * lh > height + lh / 3;
            };
            if (width > 0 && height > 0 && c > 0 && lh > 0 && c <= 64 && overflows()) {
                while (c > int(size_was) * 3 / 4 && overflows()) {
                    c--;
                    lh = int(line_was) * c / int(size_was);
                }
                ::kernel::W32(kGlyphSize, uint32_t(c)), ::kernel::W32(kLineHeight, uint32_t(lh));
                shrunk = true;
            }
        }
        const uint32_t x0 = ::kernel::R32(kCursorX), y0 = ::kernel::R32(kCursorY), cell = ::kernel::R32(kGlyphSize);
        ctx.eax = ::kernel::CallGuest(ctx, kKanjiDraw, {a[0], a[1], a[2], a[3], a[4]});
        if (shrunk) ::kernel::W32(kGlyphSize, size_was), ::kernel::W32(kLineHeight, line_was);
        if (square) ::kernel::W32(kGlyphSize, size);
        if (IsReadingSite(::kernel::R32(ctx.esp))) DrawReading(ctx, a, x0, y0, cell);
        if (dw3::ServedPack() == 3) dw3::JpGuardLineDrawn(::kernel::R32(ctx.esp), a[0], ctx.eax);
        if (::kernel::R32(ctx.esp) == kEndingShadowDrawn || ::kernel::R32(ctx.esp) == kEndingDrawn)
            PadEndingGlyphs(ctx, a[0], a[4], a[2]);
        return true;
    }
    if (g_fit_drawing) return false;
    if (PalLongText(ctx)) return true;
    const bool pack = dw3::g_active == 1, desc = ::kernel::R32(ctx.esp + 0xC) == kDescLetters;
    if (!pack && !desc) return false;
    uint32_t s = pack ? SwapText(ctx, 0x14) : ::kernel::R32(ctx.esp + 0x14);
    if (!s) return false;
    int size = int(::kernel::R32(kGlyphSize)), line = int(::kernel::R32(kLineHeight));
    int width = int(::kernel::R32(kBoxRight)) - int(::kernel::R32(kBoxLeft));
    int fit = pack ? FitSize(s, width, size) : size, fit_line = line;
    if (desc && size > 4 && line > 0) {
        int height = int(::kernel::R32(kBoxBottom)) - int(::kernel::R32(kBoxTop));
        auto lines = [&](int sz) {
            return int(::kernel::CallGuest(ctx, 0x7EBE0, {s, uint32_t(width), uint32_t(sz)})) + 1;
        };
        while (fit > size / 2 && lines(fit) * (line * fit / size) > height) fit--;
        fit_line = line * fit / size;
    }
    if (fit == size) return false;
    uint32_t a[5];
    for (int i = 0; i < 5; i++) a[i] = ::kernel::R32(ctx.esp + 4 + 4 * i);
    ::kernel::W32(kGlyphSize, uint32_t(fit));
    ::kernel::W32(kLineHeight, uint32_t(fit_line));
    g_fit_drawing = true;
    uint32_t r = ::kernel::CallGuest(ctx, 0x7F3F0, {a[0], a[1], a[2], a[3], a[4]});
    g_fit_drawing = false;
    ::kernel::W32(kGlyphSize, uint32_t(size));
    ::kernel::W32(kLineHeight, uint32_t(line));
    ctx.eax = r;
    return true;
}
