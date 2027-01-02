// Voices: the game's own Japanese voices, the English voice mod's Type B or Type C, or the German voice mod (Type C, from
// DW4(E)'s German voices, by the DW3 Project), chosen in the settings screen.
//
// The mod changes five sound files (media\sounds\fv.xwb, fv1.xwb, fv2.xwb, gv.xwb: the officers' battle voices;
// pv.bns: the player characters' voice banks) and 81 dwords of default.xbe's player voice table (VA 0x205D60, a sector
// and size per character into pv.bns). tools\voices\build_voices.py makes voices\typeB and voices\typeC beside the exe
// from the stock files and the mod's patches, and voices\table.bin with the table's stock, Type B and Type C values.
// With a type chosen, those files open in place of the stock ones and its values are in the table; Original leaves the
// stock files and puts the stock values back, except for a file in voices\original (tools\voices\fix_slots.py: the
// stock pv.bns with some characters' Special / Musou / True Musou clips swapped back). The game opens these files at
// each stage load, so a change takes effect from the next battle. German (tools\voices\add_german.py) is voices\typeCde
// with its own table values in voices\typeCde\table.bin ("XLVD": VA, value). German Type B (tools\voices\build_german_b.py:
// the German DW2 release's voices, German Type C's for the characters DW2 lacks) is voices\typeBde, the same way, and so
// are French Type C (build_french_c.py, DW4 Empires French) in voices\typeCfr and French Type B in voices\typeBfr.
//
// All voice lines for CPU officers (PC only): the game gives a CPU officer 5 lines (fv1.xwb officers 0-19, fv2.xwb
// 20-40, 5 each) and its entry lookup (0x16EF0, types 9 / 10, from 0x1A250) folds the player's 10 voice codes onto
// them. With the option on and <dir>\cpu\fv1.xwb / fv2.xwb there (tools\voices\build_cpu_voices.py: 10 per officer in
// pv.bns's slot order), those open instead, the bank loader's entry count check (0x218360 + bank * 4) gets their count,
// their entry tables move out of the sound object (0x274840, where each bank's table holds exactly the stock count;
// 0x16C60 returns a table's place) and the lookup returns officer * 10 + the code's player slot. gv.xwb (type 5,
// generic officers, 6 each) works the same with a cpu\gv.xwb of 10 per voice. A real Xbox would need the memory.
//
// German Type C's Hero 1 add-on (tools\voices\build_german_hero1.py): voices\typeCde\hero1\gv.xwb and cpu\gv.xwb,
// German Type C's generic banks with the Hero (voice 5) speaking with DW4's Hero 1 voice, the DW3 German dub's actor,
// in place of Hero 2. With German Type C chosen and "German Type C: Hero 1 voice" on, gv.xwb opens from there.
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {

namespace {

// 0 the game's own (Japanese), 1 Type B, 2 Type C, 3 German Type C, 4 German Type B, 5 French Type C, 6 French Type B
uint32_t g_voices = 0;
constexpr uint32_t kTypes = 7;
const char* const kDirs[kTypes] = {"original", "typeB", "typeC", "typeCde", "typeBde", "typeCfr", "typeBfr"};
const char* const kNames[kTypes] = {"original (Japanese)", "Type B",        "Type C",       "German Type C",
                                    "German Type B",       "French Type C", "French Type B"};

struct Row {
    uint32_t va, value[3];  // stock, Type B, Type C
};
std::vector<Row> g_table;
bool g_table_tried = false;
std::vector<std::pair<uint32_t, uint32_t>> g_own[kTypes];   // a type's own table.bin ("XLVD": VA, value), types 3 on

const char* const kFiles[] = {"FV.XWB", "FV1.XWB", "FV2.XWB", "GV.XWB", "PV.BNS"};

std::filesystem::path Dir() { return app::ExeDir() / "voices"; }

// CPU officers' banks: the sound object's bank number, the stock lines per officer, the file
constexpr uint32_t kSound = 0x274840, kCounts = 0x218360;
struct CpuBank {
    uint32_t bank, per;
    const char* file;
    uint32_t stock = 0;  // entry count the game expects (read once)
    uint32_t wide = 0;   // entry count of the 10-line file opened last, 0: the game's own
    uint32_t table = 0;  // its entry table (guest memory, 20 bytes per entry)
    uint32_t room = 0;   // entries the table holds
};
CpuBank g_cpu[] = {{9, 5, "fv1.xwb"}, {10, 5, "fv2.xwb"}, {5, 6, "gv.xwb"}};
bool g_cpu_lines = true;
bool g_hero1 = false;  // German Type C: the Hero 1 add-on's gv banks

std::filesystem::path Hero1Dir() { return Dir() / "typeCde" / "hero1"; }

// the 10-line file's entry count (officers * 10), 0 if it is not one
uint32_t WideCount(const std::filesystem::path& p, const CpuBank& c) {
    std::ifstream f(p, std::ios::binary);
    uint32_t h[4] = {};
    if (!f.read(reinterpret_cast<char*>(h), 16) || h[0] != 0x444E4257 || h[1] != 1) return 0;
    return h[3] == c.stock / c.per * 10 ? h[3] : 0;
}

// before the game reads that bank's file: the 10-line file in its place, or the game's own (empty: no change)
std::string CpuOpen(CpuBank& c, const std::filesystem::path& dir, std::string normal) {
    if (!c.stock) c.stock = ::kernel::R32(kCounts + c.bank * 4);
    std::filesystem::path w = dir / "cpu" / c.file;
    std::error_code ec;
    uint32_t n = g_cpu_lines && !dir.empty() && std::filesystem::exists(w, ec) ? WideCount(w, c) : 0;
    if (n && n > c.room) {
        c.table = mem::AllocSystem(n * 20, 64);
        c.room = c.table ? n : 0;
        if (!c.table) n = 0;
    }
    c.wide = n;
    ::kernel::W32(kCounts + c.bank * 4, n ? n : c.stock);
    if (!n) return normal;
    LOGI("voices: CPU officers' %s with all lines (%u)", c.file, n);
    return w.string();
}

// the CPU bank by the sound object's bank number (5, 9, 10), if it is one
CpuBank* Cpu(uint32_t bank) {
    for (CpuBank& c : g_cpu)
        if (c.bank == bank) return &c;
    return nullptr;
}

void LoadTable() {
    if (g_table_tried) return;
    g_table_tried = true;
    std::ifstream f(Dir() / "table.bin", std::ios::binary);
    char magic[4];
    uint32_t n = 0;
    if (!f.read(magic, 4) || std::memcmp(magic, "XLVT", 4) || !f.read(reinterpret_cast<char*>(&n), 4) || n > 4096) return;
    g_table.resize(n);
    f.read(reinterpret_cast<char*>(g_table.data()), std::streamsize(n * sizeof(Row)));
    if (!f) g_table.clear();
    for (uint32_t t = 3; t < kTypes; t++) {
        std::ifstream d(Dir() / kDirs[t] / "table.bin", std::ios::binary);
        if (d.read(magic, 4) && !std::memcmp(magic, "XLVD", 4) && d.read(reinterpret_cast<char*>(&n), 4) && n <= 4096) {
            g_own[t].resize(n);
            d.read(reinterpret_cast<char*>(g_own[t].data()), std::streamsize(n * 8));
            if (!d) g_own[t].clear();
        }
    }
}

bool TypeInstalled(uint32_t type) {
    if (type == 0) return true;
    std::error_code ec;
    if (type >= kTypes || (type >= 3 && g_own[type].empty())) return false;
    return std::filesystem::exists(Dir() / kDirs[type] / "pv.bns", ec);
}

}  // namespace

uint32_t& VoiceType() { return g_voices; }

bool VoiceTypeInstalled(uint32_t type) {
    LoadTable();
    return type == 0 || (!g_table.empty() && TypeInstalled(type));
}

void SlotPackTableGone();   // below: the slot pack's player voice table no longer in the game's memory

// the table's values for the chosen type, in the game's memory (at load, and on every change)
void VoiceApply() {
    LoadTable();
    uint32_t type = g_voices < kTypes && VoiceTypeInstalled(g_voices) ? g_voices : 0;
    for (const Row& r : g_table) ::kernel::W32(r.va, r.value[type < 3 ? type : 0]);
    for (const auto& [va, value] : g_own[type]) ::kernel::W32(va, value);
    SlotPackTableGone();
    LOGI("voices: %s", kNames[type]);
}

void VoiceSet(uint32_t type) {
    g_voices = type;
    VoiceApply();
}

bool& CpuVoiceLines() { return g_cpu_lines; }

bool& GermanHero1() { return g_hero1; }

bool GermanHero1Installed() {
    std::error_code ec;
    return std::filesystem::exists(Hero1Dir() / "gv.xwb", ec);
}

std::filesystem::path SlotPackDirOf(uint32_t p);   // src/game/lang_korean.cpp: a Japanese-slot pack's folder
void ZiluanPvTable(bool mine);                     // src/game/ziluan.cpp: his bank's entry in the voice table
void HuTaoPvTable(bool mine);                      // src/game/hutao.cpp: hers
void KafkaPvTable(bool mine);                      // src/game/kafka.cpp: the same
void RaidenPvTable(bool mine);                     // src/game/raiden.cpp: the same
void LingQiPvTable(bool mine);   // src/game/lingqi.cpp
void DongBaiPvTable(bool mine);   // src/game/dongbai.cpp
void GuinaifenPvTable(bool mine);   // src/game/guinaifen.cpp
void RaidenSpecial(uint32_t type, uint32_t code);  // ... the Raiden Shogun's two Special lines in turn
void RaidenSpecialAt(uint32_t entry);

// the Japanese slot pack's combat voices (lang\<pack>\voices: pv.bns and its table, fv*.xwb, gv.xwb, cpu\; the Korean
// pack's from the Korean disc's sound banks, tools/xl/port_korean.py; 中文 PS2's from the Taiwanese disc's): with that
// pack's dub (DubSlot: the VOCALS row's choice, else the pack in the slot), Vocals: Japanese ([0x2469CC] = 1) and the
// game's own voices chosen (a voice mod's choice stays).
// Decided when pv.bns opens at a stage load, which also sets the player voice table (VA 0x205D60) for the file
// opened: the pack's values, or back to the chosen type's.
namespace {
std::vector<std::pair<uint32_t, uint32_t>> g_korean_table, g_korean_stock;
bool g_korean_on = false;
uint32_t g_korean_pack = 0;   // the pack g_korean_table is read from
void KoreanTable(bool on);

bool KoreanCombat() {
    const uint32_t pack = DubSlot();
    if (!pack || g_voices != 0 || ::kernel::R32(0x2469CC) != 1) return false;
    std::error_code ec;
    if (g_korean_pack != pack) {   // (another pack's dub: its own table)
        KoreanTable(false);
        g_korean_table.clear();
        g_korean_pack = pack;
    }
    if (g_korean_table.empty()) {
        std::ifstream f(SlotPackDirOf(pack) / "voices" / "table.bin", std::ios::binary);
        char magic[4];
        uint32_t n = 0;
        if (f.read(magic, 4) && !std::memcmp(magic, "XLVD", 4) && f.read(reinterpret_cast<char*>(&n), 4) && n <= 4096) {
            g_korean_table.resize(n);
            f.read(reinterpret_cast<char*>(g_korean_table.data()), std::streamsize(n * 8));
            if (!f) g_korean_table.clear();
        }
    }
    return !g_korean_table.empty() && std::filesystem::exists(SlotPackDirOf(pack) / "voices" / "pv.bns", ec);
}

void KoreanTable(bool on) {
    if (on == g_korean_on) return;
    if (on) {
        g_korean_stock.clear();
        for (const auto& [va, v] : g_korean_table) g_korean_stock.push_back({va, ::kernel::R32(va)});
        for (const auto& [va, v] : g_korean_table) ::kernel::W32(va, v);
    } else {
        for (const auto& [va, v] : g_korean_stock) ::kernel::W32(va, v);
    }
    g_korean_on = on;
    LOGI("voices: combat voices %s", on ? (SlotPackDirOf(g_korean_pack) / "voices").string().c_str() : "back to the chosen type's");
}
}  // namespace

// VoiceApply (any VOCALS / voice type change) wrote the chosen type's values over the whole player voice table: the
// pack's are gone, so the next pv.bns open writes them again. Before, a stale "on" kept the type's sectors against the
// pack's pv.bns, and every player bank loaded after the change read the wrong place in it: garbled player voices from
// the next battle on (the user 16 Dec: fine on the first load, garbled after)
void SlotPackTableGone() { g_korean_on = false; }

// a sound file the chosen type replaces opens from its folder (empty: no change)
std::string VoiceOpen(const std::string& xbox) {
    bool type_ok = g_voices < kTypes && VoiceTypeInstalled(g_voices);
    for (const char* name : kFiles) {
        size_t n = std::strlen(name);
        if (xbox.size() < n + 1 || xbox[xbox.size() - n - 1] != '\\') continue;
        bool same = true;
        for (size_t i = 0; i < n && same; i++)
            same = std::toupper(uint8_t(xbox[xbox.size() - n + i])) == uint8_t(name[i]);
        if (!same) continue;
        std::string lower(name);
        for (char& c : lower) c = char(std::tolower(uint8_t(c)));
        bool korean = KoreanCombat();
        if (lower == "pv.bns") {   // the table to match the pv.bns now opened (Ziluan's entry kept over it)
            ZiluanPvTable(false);
            HuTaoPvTable(false);
            KafkaPvTable(false);
            RaidenPvTable(false);
            LingQiPvTable(false);
            DongBaiPvTable(false);
            GuinaifenPvTable(false);
            KoreanTable(korean);
            ZiluanPvTable(true);
            HuTaoPvTable(true);
            KafkaPvTable(true);
            RaidenPvTable(true);
            LingQiPvTable(true);
            DongBaiPvTable(true);
            GuinaifenPvTable(true);
        }
        std::filesystem::path dir = korean    ? SlotPackDirOf(g_korean_pack) / "voices"
                                    : type_ok ? Dir() / kDirs[g_voices]
                                              : std::filesystem::path();
        if (!korean && type_ok && g_voices == 3 && g_hero1 && lower == "gv.xwb" && GermanHero1Installed()) {
            dir = Hero1Dir();
            LOGI("voices: German Type C's Hero with the Hero 1 voice");
        }
        std::filesystem::path p = dir / lower;
        std::error_code ec;
        std::string normal = (korean || type_ok) && std::filesystem::exists(p, ec) ? p.string() : std::string();
        for (CpuBank& c : g_cpu)
            if (lower == c.file) return CpuOpen(c, dir, normal);
        return normal;
    }
    return {};
}

// ---- The Options' VOCALS row (src/game/xl_options.cpp draws and cycles it; the user, 4 Dec 2026) ----
// A voice set chosen apart from the text's language (the LANGUAGE row): the dub of the dialogue, the narration and the
// movies, and the combat voices. Each value is a dub and a voice type: ENGLISH, ENGLISH TYPE B / C (the English voice
// mod), FRANÇAIS (+ TYPE B / C), DEUTSCH (+ TYPE B / C), 日本語, 한국어, 中文 PS2, 中文 RE. The dub is a language
// pack's voice.dat (German, French: lang\german, lang\french, played with Vocals: English, [0x2469CC] = 0; Korean,
// 中文: lang\korean, lang\chinese_ps2, lang\chinese_re with Vocals: Japanese), read from that pack whatever the text;
// the Japanese-slot packs' own combat voices come with their dub (KoreanCombat, voice type 0). A French / German
// TYPE B / C value without its language pack is that mod's voices with the English dub.
// Kept as vocals_dub (0 English, 1 Japanese, 2 German, 3 French, 4 Korean, 5 中文 PS2, 6 中文 RE) and voices; with
// vocals_dub unset (never chosen) or nothing beyond the Xbox's own installed, the dub follows the text as before
// (Vocals: English plays the English slot's pack, Japanese the Japanese slot's) and the row is the Xbox's own.
uint32_t ActivePackLanguage();   // src/game/lang_german.cpp
std::filesystem::path LangPackDir(uint32_t which);
namespace {
uint32_t g_dub = 0xFFFFFFFF;
constexpr uint32_t kDubs = 7;
struct VocalSet {
    uint32_t dub, type;
};
// in the row's order (its words: src/game/xl_options.cpp kVocalWords)
constexpr VocalSet kSets[] = {{0, 0}, {0, 1}, {0, 2}, {3, 0}, {3, 6}, {3, 5}, {2, 0},
                              {2, 4}, {2, 3}, {1, 0}, {4, 0}, {5, 0}, {6, 0}};
constexpr uint32_t kSetCount = sizeof(kSets) / sizeof(kSets[0]);
constexpr const char* kDubName[kDubs] = {"English", "Japanese", "German", "French", "Korean", "Chinese (PS2)", "Chinese (RE)"};

// a dub's pack has its voices (voice.bin and voice.dat), kept for a second: the voice hooks ask it for every clip
bool DubInstalledNow(uint32_t d) {
    std::error_code ec;
    std::filesystem::path dir;
    if (d == 2 || d == 3) {
        if (!LangPackInstalled(d - 1)) return false;
        dir = LangPackDir(d - 1);
    } else if (d >= 4 && d < kDubs) {
        if (!SlotPackInstalled(d - 3)) return false;
        dir = SlotPackDirOf(d - 3);
    } else {
        return d < 2;
    }
    return std::filesystem::exists(dir / "voice.bin", ec) && std::filesystem::exists(dir / "voice.dat", ec);
}
struct Known {
    std::mutex lock;
    std::chrono::steady_clock::time_point at[kDubs + 1];
    bool known[kDubs + 1] = {}, answer[kDubs + 1] = {};
} g_known;
bool DubInstalled(uint32_t d) {
    if (d >= kDubs) return false;
    if (d < 2) return true;
    std::lock_guard<std::mutex> hold(g_known.lock);
    const auto now = std::chrono::steady_clock::now();
    if (!g_known.known[d] || now - g_known.at[d] >= std::chrono::seconds(1)) {
        g_known.answer[d] = DubInstalledNow(d);
        g_known.known[d] = true, g_known.at[d] = now;
    }
    return g_known.answer[d];
}
// the dub a value plays: its own, the English one for a mod's value without its pack
uint32_t SetDub(const VocalSet& s) {
    if (DubInstalled(s.dub)) return s.dub;
    return s.dub >= 4 ? 1 : 0;
}
}  // namespace

uint32_t& VocalsDubSetting() { return g_dub; }

bool VocalsAvailable(uint32_t i) {
    if (i >= kSetCount) return false;
    const VocalSet& s = kSets[i];
    if (!VoiceTypeInstalled(s.type)) return false;
    return s.type != 0 || DubInstalled(s.dub);   // (a mod's value: with the English dub when its pack is missing)
}

// anything beyond the Xbox's own two (ENGLISH, 日本語); kept for a second (the voice hooks ask it)
bool VocalsRowWanted() {
    static std::mutex lock;
    static std::chrono::steady_clock::time_point at;
    static bool known = false, answer = false;
    std::lock_guard<std::mutex> hold(lock);
    const auto now = std::chrono::steady_clock::now();
    if (known && now - at < std::chrono::seconds(1)) return answer;
    answer = false;
    for (uint32_t i = 0; i < kSetCount && !answer; i++)
        answer = VocalsAvailable(i) && !(kSets[i].type == 0 && kSets[i].dub < 2);
    known = true, at = now;
    return answer;
}

uint32_t VocalsDub() {
    if (g_dub < kDubs && VocalsRowWanted()) return SetDub({g_dub, 0});
    if (::kernel::R32(0x2469CC) == 1) return SlotPack() ? 3 + SlotPack() : 1;
    const uint32_t e = ActivePackLanguage();
    return e == 1 ? 2 : e == 2 ? 3 : 0;
}
uint32_t DubPal() {
    const uint32_t d = VocalsDub();
    return d == 2 ? 1 : d == 3 ? 2 : 0;
}
uint32_t DubSlot() {
    const uint32_t d = VocalsDub();
    return d >= 4 ? d - 3 : 0;
}

uint32_t VocalsCount() { return kSetCount; }
// the value shown now: the dub and voice type in use, else the dub's first value
uint32_t VocalsNow() {
    const uint32_t d = VocalsDub(), t = g_voices < kTypes && VoiceTypeInstalled(g_voices) ? g_voices : 0;
    uint32_t first = kSetCount;
    for (uint32_t i = 0; i < kSetCount; i++) {
        if (!VocalsAvailable(i) || SetDub(kSets[i]) != d) continue;
        if (kSets[i].type == t) return i;
        if (first == kSetCount) first = i;
    }
    return first < kSetCount ? first : 0;
}
// a value chosen on the row: its dub (Vocals: Japanese for 日本語, 한국어, 中文) and voice type; the caller saves
void VocalsSet(uint32_t i) {
    if (i >= kSetCount) i = 0;
    const VocalSet& s = kSets[i];
    g_dub = s.dub;
    const uint32_t d = SetDub(s);
    ::kernel::W32(0x2469CC, d == 1 || d >= 4 ? 1 : 0);
    VoiceSet(s.type);
    LOGI("vocals: %s dub, %s combat voices", kDubName[d], s.type ? kNames[s.type] : d >= 4 ? "the pack's" : kNames[0]);
}
// the LANGUAGE row set to a language (src/game/xl_options.cpp LangSet): VOCALS to that language's voice set, the
// voice mod's TYPE B / C kept where the language has that variant (English, French, German), else the language's
// own; nothing installed for it: VOCALS stays
void VocalsFollowLanguage(uint32_t dub) {
    if (dub >= kDubs) return;
    const uint32_t t = g_voices < kTypes ? g_voices : 0;
    const bool b = t == 1 || t == 4 || t == 6, c = t == 2 || t == 3 || t == 5;
    uint32_t pick = kSetCount;
    for (int pass = 0; pass < 2 && pick == kSetCount; pass++)
        for (uint32_t i = 0; i < kSetCount && pick == kSetCount; i++) {
            const VocalSet& s = kSets[i];
            if (s.dub != dub || !VocalsAvailable(i)) continue;
            const bool sb = s.type == 1 || s.type == 4 || s.type == 6, sc = s.type == 2 || s.type == 3 || s.type == 5;
            if (pass == 0 ? (s.type != 0 && ((b && sb) || (c && sc))) : s.type == 0) pick = i;
        }
    if (pick == kSetCount) return;
    if (pick == VocalsNow() && g_dub == dub) return;
    LOGI("vocals: following LANGUAGE");
    VocalsSet(pick);
}

// each frame (src/game/taller_view.cpp): the game's Vocals ([0x2469CC], from its saved options, read after the boot)
// kept to the chosen dub
void VocalsRowFrame() {
    if (g_dub >= kDubs || !VocalsRowWanted()) return;
    const uint32_t d = VocalsDub(), want = d == 1 || d >= 4 ? 1 : 0, now = ::kernel::R32(0x2469CC);
    if (now == want || now > 1) return;
    ::kernel::W32(0x2469CC, want);
    LOGI("vocals: Vocals %u -> %u (the %s dub)", now, want, kDubName[d]);
}

}  // namespace dw3

// [[hook]] at 0x16C60, the sound object's entry table of a bank (thiscall: [esp+4] entry, [esp+8] bank; ret 8): a
// 10-line CPU bank's table is its own
bool Dw3CpuVoiceTable(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ecx != dw3::kSound) return false;
    const dw3::CpuBank* c = dw3::Cpu(::kernel::R32(ctx.esp + 8));
    if (!c || !c->wide) return false;
    ctx.eax = c->table + ::kernel::R32(ctx.esp + 4) * 20;
    return true;
}

// [[hook]] at 0x16EF0, a sound's entry ([esp+4] type, [esp+8] officer, [esp+12] voice code; cdecl): with a 10-line
// CPU bank, the officer's line for the code in pv.bns's slot order (the game's player mapping, 0x16FDD)
bool Dw3CpuVoiceEntry(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t type = ::kernel::R32(ctx.esp + 4), officer = ::kernel::R32(ctx.esp + 8), code = ::kernel::R32(ctx.esp + 12);
    dw3::RaidenSpecial(type, code);
    if (type != 5 && type != 9 && type != 10) return false;
    const dw3::CpuBank* c = dw3::Cpu(type);  // types 5, 9, 10 play from banks 5, 9, 10
    if (!c || !c->wide) return false;
    if (type == 10) officer = officer == 0x37 ? 19 : officer == 0x3A ? 20 : officer - 20;  // as 0x1703F
    if (officer >= c->wide / 10) return false;
    static const uint8_t kSlot[10] = {0, 1, 2, 3, 6, 7, 8, 9, 4, 5};  // Atk1-3, Special; Dmg1-3, Defeat; Musou, TMusou
    // other codes: the game's own pick for them (fv: Dmg2, gv: Dmg1)
    ctx.eax = officer * 10 + (code < 10 ? kSlot[code] : type == 5 ? 6 : 7);
    if (type == 9 && officer == 1 && code == 3) dw3::RaidenSpecialAt(c->table + 20 * ctx.eax);
    return true;
}
