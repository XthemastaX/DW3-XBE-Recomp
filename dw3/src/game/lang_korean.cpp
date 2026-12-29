// The Japanese slot's language packs: Korean (lang\korean beside the exe, tools\xl\port_korean.py from the player's
// Korean XL disc, Jin Samguk Mussang 2 with Maengjangjeon), 中文 PS2 (lang\chinese_ps2, tools\xl\port_chinese_ps2.py
// from the Taiwanese PS2 release, XL's part from the Remaster) and 中文 RE (lang\chinese_re, all from DW3 Complete
// Edition Remastered). One of them takes the game's Japanese slot, text (Options > Settings > Subtitles: Japanese,
// [0x2469D0] = 1) and voices (Vocals: Japanese, [0x2469CC] = 1). Switched while the game runs (Options > Settings >
// LANGUAGE: 日本語 / 한국어 / 中文 PS2 / 中文 RE): every installed pack's data is read at boot, and SlotSwitch lays the
// chosen one in and the other out (the font's code table, the program's strings, the file table rows:
// src/game/xl_mode.cpp serves a pack's archive data only while it is the one in the slot; the font picture, opened
// again by the language row's reload, src/game/xl_options.cpp LangSet); with Japanese nothing here runs.
// The packs share one format (the Korean pack's, below); the Chinese ones add font_more.bin (codes past the 2128 the
// table holds, slots 2128 on in a 768-row font.tm2: src/game/xl_japanese_text.cpp XlKanjiServedPack).
//
// What the pack changes, all only while Korean is active:
// - The font: media\KANJI.TM2 opens as the pack's font.tm2 (the Xbox's layout with the Korean glyphs), and the code
//   table the game searches (VA 0x222E60, 2128 sorted codes, 0x7ED50 and the name cache's own search at 0x7FFB0) holds
//   the pack's font.bin. The Korean text is re-encoded into Shift-JIS shaped codes (tools\xl\korean.py), so the
//   Xbox's text code reads it as it reads Japanese, no routine changed.
// - Text files: the base game's Japanese text files in Korean (base.ovl / base_tab.bin over the stock archive), and
//   XL's (xl\text.ovl / text_xbe.ovl, made for one XL overlay: the key in xl\text.txt, as XL's Japanese text) with
//   XTREME. Served by src/game/xl_mode.cpp's read filter; the file table rows set here (KoreanTable).
// - Program strings (strings.bin): the data pointers to the Xbox's Japanese strings (officer, unit and force names,
//   the battle notices' Japanese rows, ...) point at the Korean ones.
// - Voices (voice.bin / voice.dat): the clips with a Korean recording read from the pack (served inside
//   voice_adpcm.bns past its end) by src/game/xl_extend.cpp's clip hooks, and the intro narration (the Korean disc's
//   own narrator) by its narration hook; the rest stay Japanese.
// - Movies (movie\*.xap XL's, base_movie\*.xap the base game's): audio patches with the Korean dub's sound for the
//   English movies, played in place of the Japanese ones (src/game/movie_audio.cpp).
// - Movie subtitles: the Korean disc has none; every movie shows the English lines with Korean active
//   (src/game/xl_ru_nan.cpp, as XL's movies with Japanese).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)

namespace {
constexpr uint32_t kFontTable = 0x222E60, kFontSlots = 2128;
constexpr uintmax_t kFontSize = 327872, kFontTallSize = 327872 + 128 * 1024 / 2;   // 640 / 768 rows
constexpr uint32_t kXtremePara = 0x80000000;   // voice.bin narration entries for XTREME (XL's paragraphs)
constexpr uint32_t kXtremeClip = 0x80000000;   // voice.bin clip entries for XTREME (a stock clip XL repoints)
constexpr uint64_t kVoiceBase = 0x40000000;   // voice.dat's place inside voice_adpcm.bns (tools/xl/port_korean.py)
constexpr uint32_t kPacks = 4;                 // 0 Japanese (no pack), 1 Korean, 2 中文 PS2, 3 中文 RE
constexpr const char* kPackDir[kPacks] = {"", "korean", "chinese_ps2", "chinese_re"};
constexpr const char* kPackName[kPacks] = {"Japanese", "Korean", "Chinese (PS2)", "Chinese (RE)"};

uint32_t g_setting = 0;   // settings.toml "language": the Japanese slot's pack (kPackDir's index)
int g_active = -1;        // the pack in the slot: decided at boot (-1 not yet), then by SlotSwitch

std::vector<uint8_t> Read(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// a pack's data, read at boot (SlotPacksLoad) whenever it is installed
struct Pack {
    bool prepared = false;
    std::vector<uint8_t> codes;                              // font.bin: the code table
    std::vector<std::pair<uint32_t, uint32_t>> strings;      // (data pointer's address, the pack's string's)
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> clips;   // clip -> sector, size
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> paras;   // intro paragraph (| kXtremePara) -> sector, size
    uint64_t voice_size = 0;
} g_packs[kPacks];

// what the laid pack replaced (kept to put back)
uint32_t g_laid = 0;   // the pack whose table and strings the guest holds (0 none)
std::vector<uint8_t> g_stock_codes;
std::unordered_map<uint32_t, uint32_t> g_stock_strings;   // a pointer's value before any pack

struct Voice {   // the slot pack's voice.dat, open while it is read
    std::ifstream file;
    uint32_t pack = 0;
    std::mutex lock;
} g_voice;

std::filesystem::path PackDir(uint32_t p) { return app::ExeDir() / "lang" / kPackDir[p < kPacks ? p : 0]; }
}  // namespace

uint32_t& LanguageSetting() { return g_setting; }

// a pack is there (pack.json, the font, its code table): 1 Korean, 2 中文 PS2, 3 中文 RE
bool SlotPackInstalled(uint32_t p) {
    if (p < 1 || p >= kPacks) return false;
    std::error_code ec;
    const std::filesystem::path d = PackDir(p);
    const uintmax_t font = std::filesystem::file_size(d / "font.tm2", ec);
    return std::filesystem::exists(d / "pack.json", ec) && (font == kFontSize || font == kFontTallSize) &&
           std::filesystem::file_size(d / "font.bin", ec) == 4 * kFontSlots;
}
bool KoreanInstalled() { return SlotPackInstalled(1); }

// the pack in the Japanese slot now (0: Japanese)
uint32_t SlotPack() {
    if (g_active < 0) {
        const uint32_t want = g_setting < kPacks ? g_setting : 0;
        g_active = want && SlotPackInstalled(want) ? int(want) : 0;
        if (want && !g_active)
            LOGW("lang: the Japanese slot is %s but lang\\%s (its pack) is missing or incomplete: Japanese",
                 kPackName[want], kPackDir[want]);
    }
    return uint32_t(g_active);
}
bool SlotPackActive() { return SlotPack() != 0; }
// Korean (only) in the Japanese slot: the Korean pack's own screens (its menus, the intro box)
bool KoreanActive() { return SlotPack() == 1; }

// the slot pack's folder (lang\korean, lang\chinese_ps2, lang\chinese_re), the Korean one with none in the slot
std::filesystem::path SlotPackDir() { return PackDir(SlotPack() ? SlotPack() : 1); }
std::filesystem::path KoreanDir() { return SlotPackDir(); }
std::filesystem::path SlotPackDirOf(uint32_t p) { return PackDir(p); }

namespace {
// pack p's code table and strings laid in (the one laid before taken out first), or the Xbox's back (p 0)
void Lay(uint32_t p) {
    if (p && !g_packs[p].prepared) p = 0;
    if (p == g_laid) return;
    if (g_stock_codes.empty()) {
        g_stock_codes.resize(4 * kFontSlots);
        std::memcpy(g_stock_codes.data(), ::kernel::HostPtr(kFontTable), g_stock_codes.size());
    }
    for (const auto& [va, s] : g_packs[g_laid].strings) ::kernel::W32(va, g_stock_strings[va]);
    std::memcpy(::kernel::HostPtr(kFontTable), (p ? g_packs[p].codes : g_stock_codes).data(), 4 * kFontSlots);
    for (const auto& [va, s] : g_packs[p].strings) {
        if (!g_stock_strings.count(va)) g_stock_strings[va] = ::kernel::R32(va);
        ::kernel::W32(va, s);
    }
    g_laid = p;
}
}  // namespace

void XlPackSwitched();   // src/game/xl_mode.cpp: the file table rows for the packs now, the Z: copies dropped

// pack p in the Japanese slot (0: Japanese; the Options' LANGUAGE row, while the game runs): the setting, the code
// table and strings, the archive data's rows; true when it changed (the caller reloads the font and the menus)
bool SlotSwitch(uint32_t p) {
    SlotPack();   // (the boot's decision first)
    if (p >= kPacks) p = 0;
    g_setting = p;
    const uint32_t want = p && g_packs[p].prepared ? p : 0;
    if (p && !want) LOGW("lang: lang\\%s (the %s pack) is missing or incomplete: Japanese", kPackDir[p], kPackName[p]);
    if (int(want) == g_active) return false;
    g_active = int(want);
    Lay(want);
    {
        std::lock_guard<std::mutex> l(g_voice.lock);
        g_voice.file.close();   // (the next read opens the new pack's voice.dat)
    }
    XlPackSwitched();
    LOGI("lang: the Japanese slot now %s", kPackName[want]);
    return true;
}
bool KoreanSwitch(bool on) { return SlotSwitch(on ? 1 : 0); }

namespace {
// pack p's data (its code table, program strings, voices)
void LoadPack(uint32_t p) {
    Pack& k = g_packs[p];
    const std::filesystem::path dir = PackDir(p);
    k.codes = Read(dir / "font.bin");
    if (k.codes.size() != 4 * kFontSlots) return;
    std::vector<uint8_t> s = Read(dir / "strings.bin");
    uint32_t n = 0, done = 0;
    if (s.size() >= 8 && !std::memcmp(s.data(), "KRST", 4)) std::memcpy(&n, s.data() + 4, 4);
    size_t at = 8, total = 0;
    for (uint32_t i = 0, o = 8; i < n && o + 8 <= s.size(); i++) {
        uint32_t len;
        std::memcpy(&len, s.data() + o + 4, 4);
        total += len + 1;
        o += 8 + len;
    }
    uint32_t pool = total ? mem::AllocSystem(uint32_t(total + 15) & ~15u, 16) : 0;
    for (uint32_t i = 0; pool && i < n && at + 8 <= s.size(); i++) {
        uint32_t va, len;
        std::memcpy(&va, s.data() + at, 4);
        std::memcpy(&len, s.data() + at + 4, 4);
        if (at + 8 + len > s.size()) break;
        std::memcpy(::kernel::HostPtr(pool), s.data() + at + 8, len);
        ::kernel::G<uint8_t>(pool + len) = 0;
        k.strings.push_back({va, pool});
        pool += len + 1;
        at += 8 + len;
        done++;
    }
    std::vector<uint8_t> v = Read(dir / "voice.bin");
    uint32_t nv = 0;
    if (v.size() >= 8 && !std::memcmp(v.data(), "KRVO", 4)) std::memcpy(&nv, v.data() + 4, 4);
    for (uint32_t i = 0; i < nv && 8 + 12 * (i + 1) <= v.size(); i++) {
        uint32_t e[3];
        std::memcpy(e, v.data() + 8 + 12 * i, 12);
        k.clips[e[0]] = {e[1], e[2]};
    }
    // then the narration: u32 m, {paragraph (bit 31: XTREME's), sector, size}
    size_t pa = 8 + 12 * size_t(nv);
    uint32_t np = 0;
    if (pa + 4 <= v.size()) std::memcpy(&np, v.data() + pa, 4);
    for (uint32_t i = 0; i < np && pa + 4 + 12 * (i + 1) <= v.size(); i++) {
        uint32_t e[3];
        std::memcpy(e, v.data() + pa + 4 + 12 * i, 12);
        k.paras[e[0]] = {e[1], e[2]};
    }
    std::error_code ec;
    k.voice_size = std::filesystem::file_size(dir / "voice.dat", ec);
    if (ec) k.voice_size = 0, k.clips.clear(), k.paras.clear();
    k.prepared = true;
    LOGI("lang: %s pack ready: font %u codes, %u program strings, %zu voice clips, %zu narration paragraphs",
         kPackName[p], kFontSlots, done, k.clips.size(), k.paras.size());
}

const Pack* Now() { return g_active > 0 && g_packs[g_active].prepared ? &g_packs[g_active] : nullptr; }
// the pack whose dub plays (src/game/voices.cpp DubSlot: the VOCALS row's choice, else the one in the slot): its
// voices, movie sound and narration, whatever the text
const Pack* DubNow() {
    const uint32_t p = DubSlot();
    return p && p < kPacks && g_packs[p].prepared ? &g_packs[p] : nullptr;
}
}  // namespace

// at boot, before the game runs: every installed pack's code table, program strings and voices (the LANGUAGE row
// switches between them), the slot's laid in
void SlotPacksLoad() {
    for (uint32_t p = 1; p < kPacks; p++)
        if (SlotPackInstalled(p)) LoadPack(p);
    Lay(SlotPack());
    if (SlotPack()) LOGI("lang: the Japanese slot is %s", kPackName[SlotPack()]);
}
void KoreanLoad() { SlotPacksLoad(); }

// a clip's recording in the slot pack's language with Vocals: Japanese ([0x2469CC] = 1): word 0 its sector, 1 its size
bool KoreanClip(uint32_t clip, uint32_t word, uint32_t& out) {
    const Pack* k = DubNow();
    if (!k || ::kernel::R32(0x2469CC) != 1) return false;
    // with XTREME, a stock clip number XL's overlay repointed to its own line: the pack's XL line (voice.bin key with
    // kXtremeClip: tools/xl/zh_voices.py), the base game's line kept for the base game (as the German pack's)
    auto it = XlXtreme() ? k->clips.find(clip | kXtremeClip) : k->clips.end();
    if (it == k->clips.end()) it = k->clips.find(clip);
    if (it == k->clips.end()) return false;
    out = word ? it->second.second : it->second.first;
    return true;
}

// a movie's audio patch in the slot pack's language (src/game/movie_audio.cpp: the pack's sound for the Xbox's English
// movie): XL's (the pack's movie folder, for the overlay's movie of that name) or the base game's (base_movie, for the
// stock one); the game opens the non-U names with Vocals: Japanese ([0x2469CC] = 1)
std::filesystem::path KoreanMovie(const std::string& name, bool base) {
    if (!DubNow() || ::kernel::R32(0x2469CC) != 1) return {};
    std::filesystem::path p = PackDir(DubSlot()) / (base ? "base_movie" : "movie") /
                              (std::filesystem::path(name).stem().string() + ".xap");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return {};
    LOGI("lang: %s movie %s with the %s audio", base ? "base" : "XL", name.c_str(), kPackName[DubSlot()]);
    return p;
}

// XL's opening movie with the pack's title logo (its movie\opening.xmv, a whole movie: its picture differs; the Korean
// pack's), for the overlay's opening.xmv with that pack in the slot
std::filesystem::path KoreanOpening() {
    if (!Now()) return {};
    std::filesystem::path p = SlotPackDir() / "movie" / "opening.xmv";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return {};
    LOGI("lang: XL's opening with the %s title", kPackName[SlotPack()]);
    return p;
}

// an intro paragraph's narration in the slot pack's language with Vocals: Japanese (XTREME: XL's paragraphs and the
// ones XL repoints first)
bool KoreanNarration(uint32_t para, bool xtreme, uint32_t& sector, uint32_t& size) {
    const Pack* k = DubNow();
    if (!k || ::kernel::R32(0x2469CC) != 1) return false;
    auto it = xtreme ? k->paras.find(para | kXtremePara) : k->paras.end();
    if (it == k->paras.end()) it = k->paras.find(para);
    if (it == k->paras.end()) return false;
    sector = it->second.first;
    size = it->second.second;
    return true;
}

// voice_adpcm.bns reads past VOICE_BASE: the dub's pack's voice.dat (returns the bytes now valid)
size_t KoreanVoiceRead(uint64_t pos, uint8_t* buf, size_t want, size_t valid) {
    const Pack* k = DubNow();
    const uint32_t pack = DubSlot();
    if (!k || !k->voice_size || pos + want <= kVoiceBase || pos >= kVoiceBase + k->voice_size) return valid;
    uint64_t lo = std::max<uint64_t>(pos, kVoiceBase), hi = std::min<uint64_t>(pos + want, kVoiceBase + k->voice_size);
    std::lock_guard<std::mutex> l(g_voice.lock);
    if (g_voice.file.is_open() && g_voice.pack != pack) g_voice.file.close();
    if (!g_voice.file.is_open()) g_voice.file.open(PackDir(pack) / "voice.dat", std::ios::binary), g_voice.pack = pack;
    g_voice.file.clear();
    g_voice.file.seekg(std::streamoff(lo - kVoiceBase));
    g_voice.file.read(reinterpret_cast<char*>(buf + (lo - pos)), std::streamsize(hi - lo));
    if (lo - pos <= valid) valid = std::max<size_t>(valid, size_t(hi - pos));
    return valid;
}

}  // namespace dw3

// The stage introduction's text box (Japanese subtitles: the paragraph drawn by the Japanese text code, 0x1EF41) is set
// up at 0x1EF31 as 0x7F890(24, 24, 21 letters, 4 lines, x 0x50, y 0x110, colour) and drawn with at most 0x54 = 84
// letters. Korean takes more cells than Japanese (its spaces are full-width cells here): the disc's paragraphs run to
// 119, so with Korean active the box has 19-pixel letters, 26 a line, 5 lines (about the same 504 x 96 pixels); the
// pack breaks the paragraphs at spaces for 26 (tools/xl/korean.py wrap).
// Every letter is a 0xD0-byte draw packet in the box's record (0x2791E0 + frame * 0x4450: 0x10 + 84 * 0xD0, sent
// whole, 0x445 qwords): more than 84 letters ran into the other frame's record (the text flickered). With Korean the
// paragraph is drawn into the English box's record instead (0x281A80 + frame * 0x11110: 336 letters; unused with
// Japanese subtitles; the kanji writer 0x7F2D0 fills each packet, texture included) and the function goes on in the
// English branch (0x1F3CF: the same code with 336 for the letters' fade-in and the record's size).
// The game sets up only the current setting's records at the start (0x1FBA7), so the English record's header is written here.
namespace {
bool g_introEnglishRecord = false;
}

// [[hook]] at 0x1EF31, the box's setup call: its arguments on the stack, ebx / [esp + 0x38] the record
void Dw3KoreanIntroBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_introEnglishRecord = false;
    if (!dw3::KoreanActive() || ::kernel::R32(0x2469D0) != 1) return;
    if (::kernel::R32(ctx.esp) != 0x18 || ::kernel::R32(ctx.esp + 8) != 0x15) return;   // not the stock call
    ::kernel::W32(ctx.esp, 19);
    ::kernel::W32(ctx.esp + 4, 19);
    ::kernel::W32(ctx.esp + 8, 26);
    ::kernel::W32(ctx.esp + 12, 5);
    uint32_t frame = ::kernel::R32(0x5982A0);
    if (ctx.ebx == 0x2791E0 + frame * 0x4450 && ::kernel::R32(ctx.esp + 0x38) == ctx.ebx) {
        ctx.ebx = 0x281A80 + frame * 0x11110;
        ::kernel::W32(ctx.esp + 0x38, ctx.ebx);
        // its header, as the box's set-up writes it (0xC8B60(record, 0x1110)) only with English subtitles at the start
        ::kernel::W32(ctx.ebx, 0x11000000);
        ::kernel::W32(ctx.ebx + 4, 0);
        ::kernel::W32(ctx.ebx + 8, 0);
        ::kernel::W32(ctx.ebx + 12, 0x50000000 | 0x1110);
        g_introEnglishRecord = true;
    }
    static bool logged = false;
    if (!logged) LOGI("korean: intro box 19-pixel letters, 26 x 5 lines, English record %s", g_introEnglishRecord ? "yes" : "no");
    logged = true;
}

// [[hook]] at 0x1EF41, the paragraph's draw call (dst, 1, letters, 1, text): the English record's 336 letters (the
// rest drawn blank)
void Dw3KoreanIntroLimit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_introEnglishRecord && ::kernel::R32(ctx.esp + 8) == 0x54) ::kernel::W32(ctx.esp + 8, 0x150);
}

// [[hook]] at 0x1EF46, after the draw: true goes on in the English branch (0x1F3CF) for the English record
bool Dw3KoreanIntroJoin(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    bool r = g_introEnglishRecord;
    g_introEnglishRecord = false;
    return r;
}
