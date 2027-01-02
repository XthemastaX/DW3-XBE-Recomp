// XL mode: Xtreme Legends content laid over the stock game at run time, so the stock stages stay when it is off.
//
// An overlay folder (xl\<stage> beside the exe, made by tools\xl\build_overlay.py from a stock and an XL-installed
// game) holds what the XL install changes: xbe.ovl (bytes of default.xbe's sections, by address), linkdataUS.ovl and
// voice_us.ovl (bytes of the archives, by file offset, including what the install appends), files.txt (the archive
// files those touch), movie\*.xmv (movies served in place of the stock ones) and music\bg*.wav (XL's own music: bg23
// Theme of Lu Bu -Big Fat Mix- over the Terrible Mix, bg38 Cham-ba-ra as a new track). With XL mode on, the
// executable's bytes are the XL ones, archive reads get the XL bytes laid over them and the movies and music open from
// the overlay; off, everything is stock. On every switch the game's Z: cache copies of the touched files go (the game
// reads a file from Z: when its cache flag, a byte per file at 0x371330, is set, so a copy made in the other mode would
// be used).
//
// Two levels (user, 2026-11-07), as XL itself: XL content (settings.toml xl_mode, the F1 checkbox) is the master switch:
// off = the stock Xbox game, no XTREME / ORIGINAL bar. On = the XL game, whose main menu XTREME / ORIGINAL picks XL's
// mode (XL's flag gp-0x79C4 = 0x2D07AC, 1 Xtreme: written at 0x157AF0 / 0x157E98 / 0x158034 from the menu state,
// restored with a save at 0x157FF0 / 0x158148 / 0x158190). Only the stages follow the mode: the overlay's runs (XL's
// stage tables and files, its stage movies and voices) with XTREME; XL's title screen (archive file 1258), its opening
// movie and its music (Big Fat / Ancient Mix, Cham-ba-ra and their names) with XL content in either mode. Everything
// else XL adds (items, bodyguards, Options, Database, combo, 5th weapons, Very Hard) follows XL content (XlMode()); the
// stage-bound pieces follow XlXtreme(). The mode of the last interim save is kept in xl_items.bin (XlModeWrite) for
// Continue.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <istream>
#include <iterator>
#include <ostream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
}
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/code_mods.h"
#include "game/data_mods.h"
#include "game/xl_bodyguards.h"
#include "kernel/disc.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xbe/xbe.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace kernel {
extern const xbe::Image* g_image;   // the running xbe, parsed (sdk/runtime/kernel/boot.cpp)
}

namespace dw3 {

std::string VoiceOpen(const std::string& xbox);  // voices.cpp
std::string BattleMusicFile(const std::string& xbox);  // battle_music.cpp
void MusicLayersRead(uint64_t pos, uint8_t* buf, size_t got);  // music_layers.cpp
void XlSoldierTexLoad();                         // xl_soldier_tex.cpp
void XlSoldierTexSync(bool battle);
void XlBiosLoad();                              // xl_bios.cpp
void XlBiosSync();
void XlCostumeLoad();                           // xl_costume.cpp
void Wo2NuWaLoad();                             // wo2_nuwa.cpp
void Dw2LuBuLoad();                             // dw2_lubu.cpp
void ZiluanLoad();                              // ziluan.cpp
void HuTaoLoad();                               // hutao.cpp
void KafkaLoad();                               // kafka.cpp
void RaidenLoad();                              // raiden.cpp
void LingQiLoad();                              // lingqi.cpp
size_t LingQiLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t LingQiFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
void DongBaiLoad();                             // dongbai.cpp
size_t DongBaiLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t DongBaiFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
void GuinaifenLoad();                           // guinaifen.cpp
size_t GuinaifenLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t GuinaifenFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t RaidenLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t RaidenFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t KafkaLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t KafkaFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t HuTaoLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t HuTaoFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t ZiluanFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t ZiluanLineRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
size_t Wo2NuWaFilter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got);
void XlCostumeSync();
void XlFifthLoad();                             // xl_weapon_unlocks.cpp
void XlRetreatTable(bool xl);   // src/game/xl_musou.cpp
void XlFifthSync();
bool XlKanjiLoad(const std::filesystem::path& dir);   // src/game/xl_japanese_text.cpp
std::filesystem::path XlKanjiPicture();
void XlKanjiServed(bool merged);
void XlKanjiServedKorean(const std::filesystem::path& font, const std::filesystem::path& table,
                         const std::filesystem::path& glyphs);   // src/game/xl_japanese_text.cpp
bool KoreanActive();                                   // src/game/lang_korean.cpp: the Korean pack now
bool SlotPackInstalled(uint32_t p);                    // ... the Japanese slot's packs: 1 Korean, 2 中文 PS2, 3 中文 RE
uint32_t SlotPack();                                   // ... the one in the slot now (0 Japanese)
bool SlotPackActive();
std::filesystem::path SlotPackDir();                   // ... its folder
void SlotPacksLoad();
void XlKanjiServedPack(const std::filesystem::path& font, const std::filesystem::path& more);   // xl_japanese_text.cpp
std::filesystem::path KoreanDir();
size_t KoreanVoiceRead(uint64_t pos, uint8_t* buf, size_t want, size_t valid);
std::filesystem::path KoreanMovie(const std::string& name, bool base);
std::filesystem::path KoreanOpening();
bool GermanActive();                                   // src/game/lang_german.cpp: a PAL pack (German / French) now
std::filesystem::path GermanDir();
std::filesystem::path GermanPackDir(uint32_t which);   // lang\german, lang\french
uint32_t ActivePackLanguage();                         // ... which: 1 German, 2 French (0 none)
uint32_t ServedPack();                                 // ... the pack whose archive files are served (3 Japanese)
const char* GermanFormat(const char* en);              // ... a line in the PAL pack's language (formats.bin), else en
void LangXtremeChanged();                              // ... XTREME / ORIGINAL switched: the pack's stage titles
std::filesystem::path LangPackDir(uint32_t which);     // lang\<pack>
std::filesystem::path XlJpDir();                      // xl\runan\jp (the Japanese XL disc's menus), or empty
std::filesystem::path XlKrDir();                      // lang\korean\xlm (the Korean XL disc's), or empty
bool LangPackInstalled(uint32_t which);
void GermanLoad();
size_t GermanVoiceRead(uint64_t pos, uint8_t* buf, size_t want, size_t valid);
std::filesystem::path GermanMovie(const std::string& name, bool base);
bool MovieAudioOpen(const std::string& xbox, const std::filesystem::path& english, const std::filesystem::path& patch);
void MovieAudioForget(const std::string& xbox);
size_t MovieAudioRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t valid);   // src/game/movie_audio.cpp

namespace {

constexpr uint32_t kCacheFlags = 0x371330;  // a byte per linkdataUS file: 1 when the game has a copy on Z:

struct Run {
    uint64_t at;
    std::vector<uint8_t> xl, stock;  // stock: the guest's own bytes, kept for xbe runs
    bool always = false;             // past the stock archive's end (XlArchiveAppend): served with XL mode off too
    bool global = false;             // XL's in both modes (title screen, music names): with XL content on
    bool xl_file = false;            // Korean base text: a file the XL overlay changes (not served with XTREME)
    bool jp_text = false;            // XL's Japanese text (LoadJapaneseText): not served with Korean in its slot
};

// a file table row (the Korean pack's): file, start sector, sectors, size
struct Row {
    uint32_t file, sector, count, size;
};

struct Overlay {
    bool loaded = false;
    std::vector<Run> xbe, linkdata, voice, oped;   // oped: XL's celebration data past oped.bns's end (xl_celebration.cpp)
    std::vector<Run> voice_jp;   // XL's Japanese lines past voice_adpcm.bns's end (tools/xl/port_japanese.py)
    std::vector<uint32_t> files;
    std::filesystem::path movies, music;
    bool text_jp = false;        // XL's Japanese text laid in (tools/xl/port_japanese_text.py, LoadJapaneseText)
    bool kanji_jp = false;       // and its font (src/game/xl_japanese_text.cpp)
    // the Japanese slot's packs (src/game/lang_korean.cpp: 1 Korean, 2 中文 PS2, 3 中文 RE), each kept apart (the one
    // in the slot now served): the base game's text over the stock archive, XL's with XTREME, and their file table
    // rows; each row's stock and XL-overlay values (KoreanTable)
    struct Slot {
        std::vector<Run> base, xl;
        std::vector<Row> rows_base, rows_xl;
    } kr[4];
    std::vector<uint32_t> xl_files;   // files.txt (the overlay's own)
    // the PAL packs (src/game/lang_german.cpp: 1 German, 2 French), each kept apart: the one active now is served
    // (the Options' LANGUAGE row switches them while the game runs; the two packs change the same files)
    struct Pal {
        std::vector<Run> base, xl;
        std::vector<Row> rows_base, rows_xl;
        bool xl_ok = false;   // its XL text made for this overlay
        std::vector<Run> oped;   // its endings' scenes over oped.bns (the Japanese pack's oped.ovl)
    } pal[7];   // (3: the Japanese pack's pictures, laid under XL's runs: XL changes parts of the same banks;
                //  4-6: the Japanese slot packs' menu pictures (3 + the slot pack: lang\korean\xlm,
                //  lang\chinese_ps2\xlm, lang\chinese_re\xlm), served as pack 4 while that pack is in the slot)
};

Overlay g_ovl;
bool g_xl = false;      // the setting (settings.toml xl_mode): XL content, the master switch
bool g_xtreme = true;   // the main menu's XTREME / ORIGINAL (XL's gp-0x79C4), under the master switch
bool g_interim_xtreme = true;   // the mode of the last interim save (Continue resumes in it)
bool g_versus = false;  // in Versus Mode: the base game's, played as ORIGINAL (the user, 12 Nov: no XL stage data,
                        // XL's characters' content such as the Tactics costumes kept)
bool g_versus_xtreme = true;   // XTREME / ORIGINAL before Versus Mode, back on the main menu
bool g_applied = false; // what the guest's tables hold now: XL's stages (XL content on, XTREME)
bool g_global = false;  // XL's pieces of both modes applied (XL content on)
std::mutex g_lock;
// the Options' Movie Gallery playing a base-game movie (src/game/xl_options.cpp: its Original set's Heroes' Return, the
// stock OPENING.XMV the overlay replaces with XL's): movies open from the stock folder meanwhile
std::atomic<bool> g_stock_movies{false};

std::vector<Run> ReadOvl(const std::filesystem::path& p) {
    std::vector<Run> out;
    std::ifstream f(p, std::ios::binary);
    char magic[4];
    uint32_t n = 0;
    if (!f.read(magic, 4) || std::memcmp(magic, "XLOV", 4) || !f.read(reinterpret_cast<char*>(&n), 4)) return out;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t at;
        uint32_t len;
        f.read(reinterpret_cast<char*>(&at), 8);
        f.read(reinterpret_cast<char*>(&len), 4);
        Run r{at, std::vector<uint8_t>(len), {}};
        f.read(reinterpret_cast<char*>(r.xl.data()), len);
        if (!f) break;
        out.push_back(std::move(r));
    }
    return out;
}

// XL's Japanese text (tools/xl/port_japanese_text.py, from the player's Japanese XL disc; optional): the Japanese places
// of the Xbox's English / Japanese file pairs, which the overlay fills with English or leaves the base game's. Its
// archive runs (text_jp.ovl: in place, or past everything the overlay has) go after the overlay's and are served the
// same way (XTREME); its file table entries (text_jp_xbe.ovl) go into the overlay's xbe runs, byte by byte where a run
// has the byte (so a run's stock copy stays the stock bytes), as new runs elsewhere; its files join files.txt's (the
// Z: cache copies). text_jp.txt names the overlay it was made for (sizes of xbe.ovl and linkdataUS.ovl, FNV-1a of
// xbe.ovl): with another overlay (a rebuild without the tool run again) the text is not used.
uint64_t Fnv64(const std::vector<uint8_t>& d) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (uint8_t c : d) h = (h ^ c) * 0x100000001B3ull;
    return h;
}

void LoadJapaneseText(const std::filesystem::path& dir) {
    std::ifstream ft(dir / "text_jp.txt");
    std::string word;
    unsigned long long xbe_size = 0, ld_size = 0;
    std::string hash;
    if (!(ft >> word >> xbe_size >> ld_size >> hash) || word != "key") {
        LOGI("xl: Japanese text: none (xl\\runan\\text_jp.txt; tools\\xl\\port_japanese_text.py makes it from the "
             "Japanese XL disc)");
        return;
    }
    std::ifstream fx(dir / "xbe.ovl", std::ios::binary);
    std::vector<uint8_t> xo((std::istreambuf_iterator<char>(fx)), std::istreambuf_iterator<char>());
    std::error_code ec;
    char want[24];
    std::snprintf(want, sizeof(want), "%016llx", static_cast<unsigned long long>(Fnv64(xo)));
    if (xo.size() != xbe_size || std::filesystem::file_size(dir / "linkdataUS.ovl", ec) != ld_size || hash != want) {
        LOGW("xl: Japanese text: made for another XL overlay (rebuilt since): not used; run "
             "tools\\xl\\port_japanese_text.py again");
        return;
    }
    std::vector<Run> runs = ReadOvl(dir / "text_jp.ovl"), table = ReadOvl(dir / "text_jp_xbe.ovl");
    if (runs.empty()) {
        LOGW("xl: Japanese text: text_jp.ovl missing or empty: not used");
        return;
    }
    size_t merged = 0, added = 0;
    for (const Run& t : table) {
        Run fresh{0, {}, {}};
        for (size_t k = 0; k < t.xl.size(); k++) {
            uint64_t at = t.at + k;
            Run* in = nullptr;
            for (Run& r : g_ovl.xbe)
                if (at >= r.at && at < r.at + r.xl.size()) in = &r;
            if (in) {
                in->xl[size_t(at - in->at)] = t.xl[k];
                merged++;
                continue;
            }
            if (fresh.xl.empty() || fresh.at + fresh.xl.size() != at) {
                if (!fresh.xl.empty()) g_ovl.xbe.push_back(std::move(fresh)), added++;
                fresh = Run{at, {}, {}};
            }
            fresh.xl.push_back(t.xl[k]);
        }
        if (!fresh.xl.empty()) g_ovl.xbe.push_back(std::move(fresh)), added++;
    }
    size_t nfiles = 0;
    for (uint32_t i; ft >> i; nfiles++)
        if (std::find(g_ovl.files.begin(), g_ovl.files.end(), i) == g_ovl.files.end()) g_ovl.files.push_back(i);
    for (Run& r : runs) r.jp_text = true, g_ovl.linkdata.push_back(std::move(r));
    g_ovl.text_jp = true;
    g_ovl.kanji_jp = XlKanjiLoad(dir);
    LOGI("xl: Japanese text: %zu archive runs, %zu table entries (%zu bytes in the overlay's runs, %zu new runs), %zu "
         "files; served with XTREME, read with Subtitles: Japanese", runs.size(), table.size(), merged, added, nfiles);
}

// the key line of a text made for one overlay (text_jp.txt, the Korean pack's xl\text.txt) against the overlay in
// dir; true: it matches, its file list in files
bool KeyMatches(const std::filesystem::path& txt, const std::filesystem::path& dir, std::vector<uint32_t>& files) {
    std::ifstream ft(txt);
    std::string word, hash;
    unsigned long long xbe_size = 0, ld_size = 0;
    if (!(ft >> word >> xbe_size >> ld_size >> hash) || word != "key") return false;
    std::ifstream fx(dir / "xbe.ovl", std::ios::binary);
    std::vector<uint8_t> xo((std::istreambuf_iterator<char>(fx)), std::istreambuf_iterator<char>());
    std::error_code ec;
    char want[24];
    std::snprintf(want, sizeof(want), "%016llx", static_cast<unsigned long long>(Fnv64(xo)));
    if (xo.size() != xbe_size || std::filesystem::file_size(dir / "linkdataUS.ovl", ec) != ld_size || hash != want)
        return false;
    for (uint32_t i; ft >> i;) files.push_back(i);
    return true;
}

std::vector<Row> ReadRows(const std::filesystem::path& p) {
    std::vector<Row> out;
    std::ifstream f(p, std::ios::binary);
    char magic[4];
    uint32_t n = 0;
    if (!f.read(magic, 4) || std::memcmp(magic, "KRTB", 4) || !f.read(reinterpret_cast<char*>(&n), 4)) return out;
    for (uint32_t i = 0; i < n; i++) {
        Row r;
        if (!f.read(reinterpret_cast<char*>(&r), sizeof(r))) break;
        out.push_back(r);
    }
    return out;
}

// a language pack's base text (the Korean pack's, src/game/lang_korean.cpp, or a PAL pack's,
// src/game/lang_german.cpp): base.ovl over the stock archive (a run of a file the XL overlay changes is not served with
// XTREME: XL's own text then), its rows base_tab.bin; into runs_out / rows_out (the Korean pack's Japanese files and
// the PAL packs' English ones share no file and no sector)
void LoadPackBase(const std::filesystem::path& k, std::vector<Run>& runs_out, std::vector<Row>& rows_out,
                  bool over_xl = false) {
    std::vector<Run> runs = ReadOvl(k / "base.ovl");
    std::vector<Row> rows = ReadRows(k / "base_tab.bin");
    for (Run& r : runs) {
        r.always = true;
        for (const Row& w : rows)
            if (r.at == uint64_t(w.sector) * 2048)
                r.xl_file = !over_xl &&
                            std::find(g_ovl.xl_files.begin(), g_ovl.xl_files.end(), w.file) != g_ovl.xl_files.end();
    }
    for (const Row& w : rows)
        if (std::find(g_ovl.files.begin(), g_ovl.files.end(), w.file) == g_ovl.files.end()) g_ovl.files.push_back(w.file);
    runs_out.insert(runs_out.end(), runs.begin(), runs.end());
    rows_out.insert(rows_out.end(), rows.begin(), rows.end());
    LOGI("%s: %zu base text files (%zu runs)", k.filename().string().c_str(), rows.size(), runs.size());
}

// a language pack's text and base text: base.ovl over the stock archive (LoadPackBase), and XL's (xl\text.ovl,
// text_xbe.ovl, served with XTREME) if made for this overlay (its key, xl\text.txt); into the given runs and rows
bool LoadPack(const std::filesystem::path& k, const std::filesystem::path& dir, const char* keeps,
              std::vector<Run>& base, std::vector<Row>& rows_base, std::vector<Run>& xl_runs,
              std::vector<Row>& rows_xl) {
    LoadPackBase(k, base, rows_base);
    std::vector<uint32_t> xl_files;
    bool xl = !g_ovl.xbe.empty() && KeyMatches(k / "xl" / "text.txt", dir, xl_files);
    if (xl) {
        std::vector<Run> runs = ReadOvl(k / "xl" / "text.ovl");
        // (the pack's runs inside the menu bank 1258, XL's title in its language, in both modes as XL's own title runs)
        uint64_t t0 = uint64_t(kernel::R32(0x22F740 + 16 * 1258)) * 2048;
        uint64_t t1 = t0 + uint64_t(kernel::R32(0x22F744 + 16 * 1258)) * 2048;
        for (Run& r : runs)
            if (r.at >= t0 && r.at + r.xl.size() <= t1) r.global = true;
        xl_runs.insert(xl_runs.end(), runs.begin(), runs.end());
        for (const Run& t : ReadOvl(k / "xl" / "text_xbe.ovl")) {
            uint32_t file = uint32_t((t.at - 0x22F740) / 16), e[3] = {};
            std::memcpy(e, t.xl.data(), std::min<size_t>(12, t.xl.size()));
            rows_xl.push_back({file, e[0], e[1], e[2]});
        }
        for (uint32_t i : xl_files)
            if (std::find(g_ovl.files.begin(), g_ovl.files.end(), i) == g_ovl.files.end()) g_ovl.files.push_back(i);
    }
    LOGI("%s: XL's text %s%s", k.filename().string().c_str(),
         xl ? "for this overlay" :
         g_ovl.xbe.empty() ? "not used (no XL content installed)" :
                             "not used (made for another XL overlay, or none in the pack): XL's stages keep ",
         xl || g_ovl.xbe.empty() ? "" : keeps);
    return xl;
}

// the Japanese slot's packs' archive data (src/game/lang_korean.cpp), every one installed
void LoadKorean(const std::filesystem::path& dir) {
    static const char* const kDirs[4] = {"", "korean", "chinese_ps2", "chinese_re"};
    for (uint32_t p = 1; p < 4; p++) {
        if (!SlotPackInstalled(p)) continue;
        Overlay::Slot& s = g_ovl.kr[p];
        LoadPack(app::ExeDir() / "lang" / kDirs[p], dir, "Japanese", s.base, s.rows_base, s.xl, s.rows_xl);
        // its menus: the base game's menu pictures (lang\korean\xlm\base.ovl: tools\xl\kr_base.py; lang\chinese_ps2\
        // xlm: tools\xl\tw_base.py) and XL's own banks with the Korean XL disc's pictures (xlm\xl: tools\xl\
        // port_japanese_xl.py), served while its language is on the row (pack 4, as the Japanese pack's pictures):
        // they lie over the files English reads too
        std::error_code ec;
        const std::filesystem::path m = app::ExeDir() / "lang" / kDirs[p] / "xlm";
        if (!std::filesystem::exists(m / "lists.txt", ec) && !std::filesystem::exists(m / "menus.txt", ec)) continue;
        Overlay::Pal& o = g_ovl.pal[3 + p];
        std::vector<Run> none;
        std::vector<Row> no_rows;
        LoadPackBase(m, o.base, o.rows_base, true);
        o.xl_ok = LoadPack(m, dir, "English pictures", none, no_rows, o.xl, o.rows_xl);
    }
}

// the PAL pack served now (its runs and rows): none without one (4: the slot pack's menus)
const Overlay::Pal* PalNow() {
    uint32_t p = ServedPack();
    if (p == 4) return SlotPack() >= 1 && SlotPack() <= 3 ? &g_ovl.pal[3 + SlotPack()] : nullptr;
    return p >= 1 && p <= 3 ? &g_ovl.pal[p] : nullptr;
}
// the Japanese slot's pack served now: none with Japanese
const Overlay::Slot* SlotNow() {
    uint32_t p = SlotPack();
    return p >= 1 && p <= 3 ? &g_ovl.kr[p] : nullptr;
}
bool g_any_pack = false;   // a pack's archive data loaded (the file table rows kept by KoreanTable)

// the file table rows the language packs need, for the mode now (at load, after each Apply, after a pack switch): with
// XTREME XL's text's row, else (or a file XL's text lacks) a file the XL overlay changes keeps the overlay's row, else
// the base text's; files of XL's text only go back to the overlay's / stock row; a file of a PAL pack not active now
// goes back to the overlay's row with XTREME, else the stock one. Each row's stock value is read at load (before
// anything is applied), its overlay value is that with the overlay's xbe runs' bytes.
std::unordered_map<uint32_t, std::array<uint32_t, 3>> g_kr_stock, g_kr_overlay;

void KoreanTableInit() {
    auto addr = [](uint32_t f) { return 0x22F740u + 16 * f; };
    auto note = [&](uint32_t f) {
        if (g_kr_stock.count(f)) return;
        std::array<uint32_t, 3> v{::kernel::R32(addr(f)), ::kernel::R32(addr(f) + 4), ::kernel::R32(addr(f) + 8)};
        g_kr_stock[f] = v;
        auto* b = reinterpret_cast<uint8_t*>(v.data());
        for (const Run& r : g_ovl.xbe)
            for (uint32_t k = 0; k < 12; k++)
                if (!r.global && addr(f) + k >= r.at && addr(f) + k < r.at + r.xl.size()) b[k] = r.xl[addr(f) + k - r.at];
        g_kr_overlay[f] = v;
    };
    for (const Overlay::Slot& s : g_ovl.kr) {
        for (const Row& w : s.rows_base) note(w.file);
        for (const Row& w : s.rows_xl) note(w.file);
    }
    for (const Overlay::Pal& p : g_ovl.pal) {
        for (const Row& w : p.rows_base) note(w.file);
        for (const Row& w : p.rows_xl) note(w.file);
    }
}

void KoreanTable() {
    if (!g_any_pack) return;
    std::unordered_map<uint32_t, std::array<uint32_t, 3>> want;
    auto rows = [&](const std::vector<Row>& base, const std::vector<Row>& xl) {
        for (const Row& w : base) {
            bool xl_file = std::find(g_ovl.xl_files.begin(), g_ovl.xl_files.end(), w.file) != g_ovl.xl_files.end();
            want[w.file] = g_applied && xl_file ? g_kr_overlay[w.file] : std::array<uint32_t, 3>{w.sector, w.count, w.size};
        }
        for (const Row& w : xl) {
            if (g_applied) want[w.file] = {w.sector, w.count, w.size};
            else if (!want.count(w.file)) want[w.file] = g_kr_stock[w.file];
        }
    };
    if (const Overlay::Slot* s = SlotNow()) rows(s->rows_base, s->rows_xl);
    if (const Overlay::Pal* p = PalNow()) rows(p->rows_base, p->rows_xl);
    // (the files of a pack not in use: the overlay's row with XTREME, else the stock one)
    auto rest = [&](const std::vector<Row>& v) {
        for (const Row& w : v)
            if (!want.count(w.file)) want[w.file] = g_applied ? g_kr_overlay[w.file] : g_kr_stock[w.file];
    };
    for (const Overlay::Pal& p : g_ovl.pal) rest(p.rows_base), rest(p.rows_xl);
    for (const Overlay::Slot& s : g_ovl.kr) rest(s.rows_base), rest(s.rows_xl);
    for (const auto& [f, v] : want)
        for (uint32_t b = 0; b < 3; b++) ::kernel::W32(0x22F740u + 16 * f + 4 * b, v[b]);
}

void Load() {
    if (g_ovl.loaded) return;
    g_ovl.loaded = true;
    std::filesystem::path dir = app::ExeDir() / "xl" / "runan";
    g_ovl.xbe = ReadOvl(dir / "xbe.ovl");
    g_ovl.linkdata = ReadOvl(dir / "linkdataUS.ovl");
    g_ovl.voice = ReadOvl(dir / "voice_us.ovl");
    g_ovl.oped = ReadOvl(dir / "oped.ovl");   // tools/xl/make_celebrations.py
    for (Run& r : g_ovl.oped) r.always = true;
    g_ovl.voice_jp = ReadOvl(dir / "voice_adpcm.ovl");   // tools/xl/port_japanese.py
    std::ifstream ft(dir / "files.txt");
    for (uint32_t i; ft >> i;) g_ovl.files.push_back(i);
    g_ovl.movies = dir / "movie";
    g_ovl.music = dir / "music";
    // the runs XL has in both modes: archive bytes inside file 1258 (the menu bank: XL's title screen), xbe bytes of the
    // music player's names (tools/xl/port_music.py: -DW BIG FAT MIX-, -DW ANCIENT MIX-)
    uint64_t t0 = uint64_t(kernel::R32(0x22F740 + 16 * 1258)) * 2048;
    uint64_t t1 = t0 + uint64_t(kernel::R32(0x22F744 + 16 * 1258)) * 2048;
    size_t nglobal = 0;
    for (Run& r : g_ovl.linkdata)
        if (r.at >= t0 && r.at + r.xl.size() <= t1) r.global = true, nglobal++;
    // (the overlay keeps only the bytes that differ: "-DW BIG FAT", "-DW ANCIENT", the " MIX-" being the stock's; a
    // match on "... MIX" missed both, so ORIGINAL showed -DW TERRIBLE MIX- / -DW EMERGENCY MIX-, user 5 Dec)
    for (Run& r : g_ovl.xbe) {
        std::string t(r.xl.begin(), r.xl.end());
        if (t.find("-DW BIG FAT") != std::string::npos || t.find("-DW ANCIENT") != std::string::npos)
            r.global = true, nglobal++;
    }
    LOGI("xl: %zu runs XL has in both modes (title screen, music names)", nglobal);
    LOGI("xl: overlay %s: %zu xbe runs, %zu archive runs, %zu voice runs, %zu oped runs, %zu files",
         dir.string().c_str(), g_ovl.xbe.size(), g_ovl.linkdata.size(), g_ovl.voice.size(), g_ovl.oped.size(),
         g_ovl.files.size());
    // the language packs: Korean in the Japanese slot (XL's Japanese text then not used); every PAL pack installed
    // (the English slot's: the one active now served, the Options' LANGUAGE row switches them)
    // (the Korean pack's data whenever it is installed: the LANGUAGE row switches it in and out, KoreanSwitch)
    bool pal = LangPackInstalled(1) || LangPackInstalled(2) || LangPackInstalled(3);
    const bool kr = SlotPackInstalled(1) || SlotPackInstalled(2) || SlotPackInstalled(3);
    GermanActive();   // (the boot's pack decided before its data is read)
    if (kr || pal) {
        g_any_pack = true;
        g_ovl.xl_files = g_ovl.files;
        if (kr) LoadKorean(dir);
        for (uint32_t p : {1u, 2u}) {
            if (!LangPackInstalled(p)) continue;
            Overlay::Pal& o = g_ovl.pal[p];
            o.xl_ok = LoadPack(GermanPackDir(p), dir, "English", o.base, o.rows_base, o.xl, o.rows_xl);
        }
        // the Japanese pack: pictures only, laid under XL's runs (the same banks: XL's own pictures win)
        if (LangPackInstalled(3)) {
            LoadPackBase(GermanPackDir(3), g_ovl.pal[3].base, g_ovl.pal[3].rows_base, true);
            g_ovl.pal[3].oped = ReadOvl(GermanPackDir(3) / "oped.ovl");   // (the endings' Japanese narration)
            // XL's own banks with the Japanese XL disc's pictures (xl\runan\jp\xl: tools\xl\port_japanese_xl.py), over
            // XL's runs as the German pack's XL text
            if (std::filesystem::path jp = XlJpDir(); !jp.empty()) {
                std::vector<Run> none;
                std::vector<Row> no_rows;
                Overlay::Pal& o = g_ovl.pal[3];
                o.xl_ok = LoadPack(jp, dir, "English pictures", none, no_rows, o.xl, o.rows_xl);
            }
        }
        // XL's Japanese text before the rows' overlay values are noted: its table entries (an appended 1262: XL's
        // intro paragraphs) are part of them, which the PAL packs' XL rows go back to when not served (the user
        // 30 Nov: XL stages' introductions blank with 日本語); with the Korean pack too (not served while it is on:
        // the Korean XL text has the same files)
        if (!g_ovl.xbe.empty()) LoadJapaneseText(dir);
        KoreanTableInit();
        if (kr) SlotPacksLoad();
        GermanLoad();
        KoreanTable();
    }
    if (!g_any_pack && !g_ovl.xbe.empty()) LoadJapaneseText(dir);
}

bool EndsWith(const std::string& s, const char* tail) {
    size_t n = std::strlen(tail);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (std::toupper(uint8_t(s[s.size() - n + i])) != std::toupper(uint8_t(tail[i]))) return false;
    return true;
}

// archive reads: the XL bytes over the stock ones, and the appended part past the stock file's end
size_t Filter(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t want, size_t got) {
    if (EndsWith(xbox, ".XMV")) return MovieAudioRead(xbox, pos, buf, got);   // a language pack's movie sound
    if (EndsWith(xbox, "\\SOUNDS\\XBM.WAV")) {   // a chosen battle track: its layers, when it has them
        MusicLayersRead(pos, buf, got);
        return got;
    }
    // debugging (XL_TRACE=1, notes\modtest_trace_run.bat): each archive read with its guest address, to find which file
    // a texture or table came from
    static const bool trace = std::getenv("XL_TRACE") != nullptr;
    if (trace && EndsWith(xbox, "\\LINKDATAUS.BNS"))
        LOGI("xlread pos %llu len %zu va %08X", (unsigned long long)pos, want,
             uint32_t(buf - static_cast<uint8_t*>(kernel::HostPtr(0))));
    const std::vector<Run>* runs = EndsWith(xbox, "\\LINKDATAUS.BNS") ? &g_ovl.linkdata
                                   : EndsWith(xbox, "\\VOICE_US.BNS") ? &g_ovl.voice
                                   : EndsWith(xbox, "\\OPED.BNS")     ? &g_ovl.oped
                                   : EndsWith(xbox, "\\VOICE_ADPCM.BNS") ? &g_ovl.voice_jp
                                                                       : nullptr;
    if (!runs)   // Nu Wa's WO2 voices (pv.bns, fv2.xwb), Ziluan's and Hu Tao's (pv.bns)
        return Wo2NuWaFilter(xbox, pos, buf, want,   // (last: her fv2.xwb clips follow Kafka's)
                             KafkaFilter(xbox, pos, buf, want, GuinaifenFilter(xbox, pos, buf, want, DongBaiFilter(xbox, pos, buf, want, LingQiFilter(xbox, pos, buf, want, RaidenFilter(xbox, pos, buf, want,   // (hers follow Hu Tao's in fv1.xwb, Lu Ling Qi's hers, Dong Bai's those, then the Ma Chao costume's)
                             HuTaoFilter(xbox, pos, buf, want, ZiluanFilter(xbox, pos, buf, want, got))))))));
    size_t valid = got;
    auto lay = [&](const Run& r) {
        uint64_t lo = std::max<uint64_t>(r.at, pos), hi = std::min<uint64_t>(r.at + r.xl.size(), pos + want);
        if (lo >= hi) return;
        std::memcpy(buf + (lo - pos), r.xl.data() + (lo - r.at), size_t(hi - lo));
        if (lo - pos <= valid) valid = std::max<size_t>(valid, size_t(hi - pos));
    };
    // the Japanese slot pack's base text first (a file the XL overlay changes: not with XTREME), XL's last
    // (src/game/lang_korean.cpp)
    const Overlay::Pal* pal = runs == &g_ovl.linkdata ? PalNow() : nullptr;
    const Overlay::Slot* slot = SlotNow();
    const bool korean = slot != nullptr;   // (any slot pack: XL's Japanese text not served then)
    if (runs == &g_ovl.linkdata) {
        if (slot)
            for (const Run& r : slot->base)
                if (!(r.xl_file && g_applied)) lay(r);
        if (pal)
            for (const Run& r : pal->base)
                if (!(r.xl_file && g_applied)) lay(r);
    }
    if (runs == &g_ovl.oped)   // the language pack's endings (inside the stock file: XL's runs are past its end)
        if (const Overlay::Pal* p = PalNow())
            for (const Run& r : p->oped) lay(r);
    for (const Run& r : *runs) {
        if (!r.always && !(r.global ? g_global : g_applied)) continue;   // past the stock archive: always
        if (r.jp_text && korean) continue;
        lay(r);
    }
    if (runs == &g_ovl.linkdata && g_applied) {
        if (slot)
            for (const Run& r : slot->xl) lay(r);
        if (pal)
            for (const Run& r : pal->xl) lay(r);
    }
    if (runs == &g_ovl.linkdata && g_global && !g_applied) {   // ORIGINAL: the pack's runs in XL's both-mode title
        if (slot)
            for (const Run& r : slot->xl)
                if (r.global) lay(r);
        if (pal)
            for (const Run& r : pal->xl)
                if (r.global) lay(r);
    }
    if (runs == &g_ovl.voice_jp) valid = KoreanVoiceRead(pos, buf, want, valid);
    if (runs == &g_ovl.voice) valid = GermanVoiceRead(pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = ZiluanLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = HuTaoLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = KafkaLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = RaidenLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = LingQiLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = DongBaiLineRead(xbox, pos, buf, want, valid);
    if (runs == &g_ovl.voice || runs == &g_ovl.voice_jp) valid = GuinaifenLineRead(xbox, pos, buf, want, valid);
    return valid;
}

// the stage movies open from the overlay; the voice files of the chosen voices from theirs (voices.cpp)
std::string OpenOverlay(const std::string& xbox, const std::string& host) {
    bool kanji = EndsWith(xbox, "\\KANJI.TM2");   // the font, opened once at boot (src/game/xl_japanese_text.cpp)
    if (std::string m = DataModsOpen(xbox); !m.empty()) {   // a data mod's copy first (data_mods.cpp)
        if (kanji) XlKanjiServed(false);
        return m;
    }
    if (std::string v = VoiceOpen(xbox); !v.empty()) return v;
    // the Japanese pack's name pictures (every name in kanji: tools\xl\jp_name_pictures.py), with 日本語
    if (ServedPack() == 3 && EndsWith(xbox, "\\name_us.tm2")) {
        std::error_code ec;
        std::filesystem::path p = LangPackDir(3) / "name_us.tm2";
        if (std::filesystem::is_regular_file(p, ec)) {
            LOGI("japanese: name pictures from lang\\japanese\\name_us.tm2");
            return p.string();
        }
    }
    // ... and the Korean menus' (every name in Hangul: tools\xl\kr_base.py names_picture), with 한국어
    if (ServedPack() == 4 && EndsWith(xbox, "\\name_us.tm2")) {
        std::error_code ec;
        std::filesystem::path p = XlKrDir() / "name_us.tm2";
        if (!XlKrDir().empty() && std::filesystem::is_regular_file(p, ec)) {
            LOGI("lang: name pictures from %s", p.string().c_str());
            return p.string();
        }
    }
    // the German pack's name pictures (the troops' names German: tools\xl\port_german.py german_names)
    if (GermanActive() && EndsWith(xbox, "\\name_us.tm2")) {
        std::error_code ec;
        std::filesystem::path p = GermanDir() / "name_us.tm2";
        if (std::filesystem::is_regular_file(p, ec)) {
            LOGI("german: name pictures from lang\\german\\name_us.tm2");
            return p.string();
        }
    }
    // the Korean pack's font (src/game/lang_korean.cpp)
    if (kanji && KoreanActive()) {   // (XlKanjiServedKorean marks the font not the merged one)
        // (and the Korean editor's syllables the font lacks, given its free slots as names use them)
        if (std::filesystem::path kr = XlKrDir(); !kr.empty())
            XlKanjiServedKorean(KoreanDir() / "font.tm2", KoreanDir() / "font.bin", kr / "name_glyphs.bin");
        LOGI("korean: font from lang\\korean\\font.tm2");
        return (KoreanDir() / "font.tm2").string();
    }
    // a Chinese pack's (768 rows, its codes past the table's 2128 in font_more.bin)
    if (kanji && SlotPackActive()) {
        XlKanjiServedPack(SlotPackDir() / "font.tm2", SlotPackDir() / "font_more.bin");
        LOGI("lang: font from %s", (SlotPackDir() / "font.tm2").string().c_str());
        return (SlotPackDir() / "font.tm2").string();
    }
    // with XL content on, the Xbox's font with the characters XL's Japanese text adds (when the text is there)
    if (kanji) {
        bool merged = g_global && g_ovl.kanji_jp;
        XlKanjiServed(merged);
        return merged ? XlKanjiPicture().string() : std::string();
    }
    if (!g_global) return {};
    if (g_stock_movies && EndsWith(xbox, ".XMV")) return {};
    // XL's opening movie, its own movies (the Movie Gallery's, its stages') and its music in both modes; a stage movie
    // it replaces (S00, the Yellow Turbans') only with XTREME: ORIGINAL keeps the base game's
    if (!g_applied && EndsWith(xbox, ".XMV") && !EndsWith(xbox, "\\OPENING.XMV") && std::filesystem::exists(host))
        return {};
    // any movie the overlay has: replaced ones (S00) and XL's own (M00_01, opened by src/game/xl_ru_nan.cpp); any
    // music: XL's version of a track (bg23) and XL's own (bg38)
    std::filesystem::path dir;
    if (EndsWith(xbox, ".XMV")) dir = g_ovl.movies;
    else if (EndsWith(xbox, ".WAV") && xbox.find("\\sounds\\bg") != std::string::npos) dir = g_ovl.music;
    if (dir.empty()) return {};
    std::string name = std::filesystem::path(host).filename().string();
    if (dir == g_ovl.music)
        for (char& c : name) c = char(std::tolower(uint8_t(c)));
    std::filesystem::path p = dir / name;
    if (std::filesystem::exists(p)) return p.string();
    // a Japanese movie kept as an audio patch (<name>.xap for <name>U.XMV, tools/xl/port_japanese.py): its name, which
    // Open below turns into the English movie with the patch
    if (dir == g_ovl.movies && std::filesystem::exists(dir / (p.stem().string() + ".xap"))) return p.string();
    return {};
}

std::string Open(const std::string& xbox, const std::string& host) {
    if (std::string b = BattleMusicFile(xbox); !b.empty()) return b;   // src/game/battle_music.cpp: a chosen track
    bool movie = EndsWith(xbox, ".XMV");
    if (movie) MovieAudioForget(xbox);
    std::string r = OpenOverlay(xbox, host);
    if (!movie) return r;
    // a language pack's sound for the movie opened (XL's from the overlay, or the base game's from the stock folder):
    // the English movie (<name>U) with the pack's audio patch laid over it as it is read (src/game/movie_audio.cpp)
    std::filesystem::path served = r.empty() ? std::filesystem::path(host) : std::filesystem::path(r);
    bool xl = !r.empty();   // the overlay's movie (XL's, or one it replaces such as S00)
    // XL's opening: with Subtitles: Japanese (read from the save before the opening plays) its title logo in that
    // language: the Korean pack's own, or the Japanese disc's (tools/xl/port_japanese_text.py, Japanese XL disc)
    if (xl && EndsWith(xbox, "\\OPENING.XMV") && kernel::R32(0x2469D0) == 1) {
        if (std::filesystem::path k = KoreanOpening(); !k.empty()) return k.string();
        std::filesystem::path jp = g_ovl.movies / "opening_jp.xmv";
        std::error_code ec;
        // (a Chinese pack has no title logo of its own: the English one, not the Japanese)
        if (SlotPack() < 2 && std::filesystem::is_regular_file(jp, ec)) {
            LOGI("XL's opening with the Japanese title (Subtitles: Japanese)");
            return jp.string();
        }
    }
    // the German pack's (German active, Vocals: English: the game opens the English movie <name>U.XMV itself), over
    // that movie
    // (an overlay movie in the base game's place, such as S00: the base game's patch when it fits)
    for (bool base : {!xl, true}) {
        std::filesystem::path de = GermanMovie(served.filename().string(), base);
        if (!de.empty() && MovieAudioOpen(xbox, served, de)) {
            LOGI("movie audio: %s + %s", served.filename().string().c_str(), de.filename().string().c_str());
            return served.string();
        }
    }
    // (the Movie Gallery opens <name>.XMV in both Vocals settings: where the overlay has only XL's English <name>U.XMV,
    // the German patch over that one)
    if (xl) {
        std::filesystem::path en = served.parent_path() / (served.stem().string() + "U" + served.extension().string());
        std::error_code ec;
        if (!std::filesystem::exists(served, ec) && std::filesystem::exists(en, ec))
            if (std::filesystem::path de = GermanMovie(en.filename().string(), false);
                !de.empty() && MovieAudioOpen(xbox, en, de)) {
                LOGI("movie audio: %s = %s + %s", served.filename().string().c_str(), en.filename().string().c_str(),
                     de.filename().string().c_str());
                return en.string();
            }
    }
    // the patch: the Korean pack's, else the overlay's Japanese one (XL's movies, port_japanese.py)
    std::filesystem::path patch = KoreanMovie(served.filename().string(), !xl);
    std::filesystem::path own = served.parent_path() / (served.stem().string() + ".xap");
    std::error_code ec;
    bool whole = std::filesystem::exists(served, ec);   // false: the overlay has this movie only as a patch
    // the overlay's Japanese sound with Vocals: Japanese ([0x2469CC] = 1; the stage movies ask for <name>U.XMV
    // otherwise, the Movie Gallery for <name>.XMV in both: English then)
    bool jp_vocals = kernel::R32(0x2469CC) == 1;
    if (patch.empty() && xl && !whole && jp_vocals) patch = own;
    std::filesystem::path english = served.parent_path() / (served.stem().string() + "u" + served.extension().string());
    if (patch.empty()) return xl && !whole && std::filesystem::exists(english, ec) ? english.string() : r;
    if (std::filesystem::exists(english, ec) && MovieAudioOpen(xbox, english, patch)) {
        LOGI("movie audio: %s = %s + %s", served.filename().string().c_str(), english.filename().string().c_str(),
             patch.filename().string().c_str());
        return english.string();
    }
    // the overlay's Japanese patch when the Korean one does not apply
    if (xl && !whole && jp_vocals && patch != own && std::filesystem::exists(english, ec) &&
        MovieAudioOpen(xbox, english, own)) {
        LOGI("movie audio: %s = %s + %s", served.filename().string().c_str(), english.filename().string().c_str(),
             own.filename().string().c_str());
        return english.string();
    }
    // no patch fits (another English movie): the English movie rather than none
    if (xl && !whole && std::filesystem::exists(english, ec)) return english.string();
    return r;
}

// the game's Z: copies of the touched files go, and their cache flags (when the game is running)
void DropCache(bool flags) {
    std::filesystem::path z = kernel::ResolvePath("Z:\\", 0);
    for (uint32_t i : g_ovl.files) {
        if (flags) *static_cast<uint8_t*>(kernel::HostPtr(kCacheFlags + i)) = 0;
        if (z.empty()) continue;
        char nm[16];
        std::snprintf(nm, sizeof(nm), "DATA%04u", i);
        std::error_code ec;
        std::filesystem::remove(z / nm, ec);
    }
}

// global: XL content on; on: XL's stages too (XTREME)
void Apply(bool global, bool on, bool running) {
    std::lock_guard<std::mutex> lock(g_lock);
    Load();
    on = on && global;
    if (on == g_applied && global == g_global) return;
    for (Run& r : g_ovl.xbe) {
        auto* p = static_cast<uint8_t*>(kernel::HostPtr(uint32_t(r.at)));
        if (r.stock.empty()) r.stock.assign(p, p + r.xl.size());
        bool want = r.global ? global : on;
        std::memcpy(p, want ? r.xl.data() : r.stock.data(), r.xl.size());
    }
    g_applied = on;
    g_global = global;
    KoreanTable();
    LangXtremeChanged();   // (日本語: XL's stage titles in Japanese with XTREME, src/game/lang_german.cpp)
    DropCache(running);
    LOGI("xl: XL content %s%s", global ? "on, " : "off (stock)",
         global ? (on ? "XTREME (XL's stages)" : "ORIGINAL (the base stages)") : "");
}

}  // namespace

// The Original/Xtreme selector, as XL's main menu has it: with Musou or Free confirmed on the orb menu, a two-row
// XTREME / ORIGINAL bar under the mode's banner. It is the game's own two-choice bar (the NEW GAME / LOAD GAME one,
// run by 0x97380, drawn with the menu by 0x97140) showing XL's picture (LINKDAT2 2022 picture 22, same size and format
// as the bar's own, linkdataUS 1258 picture 39; exported to menu_xtreme.tm2 by tools\xl\make_menu.py).
// The menu's pictures live in the game's PS2-style texture memory: the menu bank loader (0xD9EA0) converts each TIM2
// file in the bank with 0xD8B50(file, place, &next place, id, 1) and keeps the resulting texture register. The selector
// converts XL's file into the bar picture's place, so the bar's sprites show it, and the original back afterwards.
constexpr uint32_t kConvert = 0xD8B50;
constexpr uint32_t kBarPicture = 39;   // the bar's picture in the menu bank (linkdataUS 1258)
constexpr uint32_t kBarRun = 0x97380;    // runs the bar: 4 top row, 5 bottom row (4 with *arg = 1: cancelled), 3 idle
constexpr uint32_t kBarState = 0x453070; // the bar's animation (0x971E0 steps it each frame): 0 sliding in (16 frames),
                                         // 1 shown, 2 confirmed (48 frames, then shown again), 3 sliding out (8), 4 hidden
constexpr uint32_t kBarTimer = 0x453118; // frames in the current state
constexpr uint32_t kMenuFrame = 0x97140; // one frame of the orb menu (draws the bar)

struct BarSlot {
    bool seen = false;
    uint32_t place = 0, id = 0;
    std::vector<uint8_t> original;  // the bar's own TIM2 file
    std::vector<uint8_t> xl;        // XL's
    std::vector<uint8_t> bodyguard; // XL's NORMAL BODYGUARD / WARRIOR BODYGUARD (LINKDAT2 2022 picture 23)
    bool tried = false;
    uint32_t buffer = 0, buffer_size = 0;  // guest copy handed to the converter, then the next place it writes
} g_bar;

bool LoadBar() {
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) {   // (a pack switched)
        g_bar.tried = false;
        g_bar.xl.clear(), g_bar.bodyguard.clear();
    }
    if (g_bar.tried) return !g_bar.xl.empty();
    g_bar.tried = true;
    std::ifstream f(dw3::XlRunanFile("menu_xtreme.tm2"), std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() > 32 && std::memcmp(d.data(), "TIM2", 4) == 0) g_bar.xl = std::move(d);
    std::ifstream fb(dw3::XlRunanFile("menu_bodyguard.tm2"), std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(fb)), std::istreambuf_iterator<char>());
    if (b.size() > 32 && std::memcmp(b.data(), "TIM2", 4) == 0) g_bar.bodyguard = std::move(b);
    return !g_bar.xl.empty();
}

// converts a TIM2 file into the bar picture's place (as the bank loader did there, with that id)
void ConvertBar(X86Context& ctx, const std::vector<uint8_t>& file) {
    uint32_t need = (uint32_t(file.size()) + 15u) & ~15u;
    if (g_bar.buffer_size < need + 16) {
        g_bar.buffer = mem::AllocSystem(need + 16, 64);
        g_bar.buffer_size = g_bar.buffer ? need + 16 : 0;
    }
    if (!g_bar.buffer) return;
    std::memcpy(::kernel::HostPtr(g_bar.buffer), file.data(), file.size());
    ::kernel::CallGuest(ctx, kConvert, {g_bar.buffer, g_bar.place, g_bar.buffer + need, g_bar.id, 1});
}

// the selector has XL content to switch to and XL's bar picture
bool XlBarReady() {
    if (!LoadBar()) return false;
    std::lock_guard<std::mutex> lock(g_lock);
    Load();
    return !g_ovl.xbe.empty();
}

bool& XlMode() { return g_xl; }

// XL installed: the running default.xbe has XL's table patches (tools/xl/items_xbe.py's .xlitem section, made only by
// the builder's XL setup) and the overlay is there (xl\runan\xbe.ovl). The Xbox disc alone runs the stock xbe with a
// DLL built from config/game_base.toml (no XL hooks); XL content stays off then, its switch greyed out. Known once the
// image is parsed (the runtime's boot, before XlLoaded); false before. (Read from the runtime's parsed xbe: a read of
// the header in guest memory came back wrong at XlLoaded and turned XL off in a full XL install, 2026-11-14.)
int g_installed = -1;   // -1: not looked yet
bool XlInstalled() {
    if (g_installed >= 0) return g_installed != 0;
    if (!kernel::g_image) return false;   // not booted yet
    bool section = false;
    for (const auto& s : kernel::g_image->sections) section |= s.name == ".xlitem";
    std::error_code ec;
    bool overlay = std::filesystem::exists(app::ExeDir() / "xl" / "runan" / "xbe.ovl", ec);
    // xl\runan\setup.json (tools\setup\setup.py): the data's version; older data than this build reads is not used
    // (stale XL data crashed every challenge, 2026-11-03). A folder without it (a development one) is taken as is.
    constexpr int kDataVersion = 1;
    int version = -1;
    {
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "setup.json");
        std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        size_t k = s.find("\"data_version\"");
        if (k != std::string::npos && (k = s.find(':', k)) != std::string::npos) version = std::atoi(s.c_str() + k + 1);
    }
    bool current = version < 0 || version >= kDataVersion;
    g_installed = section && overlay && current;
    LOGI("xl: XL content %s (.xlitem section %s, xl\\runan %s%s)", g_installed ? "installed" : "not installed",
         section ? "yes" : "no", overlay ? "yes" : "no",
         current ? "" : ", made by an older setup: run the setup again");
    return g_installed != 0;
}

// GameInfo::code_config: the hooks for this xbe when compiler\config\DW3.config (Setup's) is gone: XL's with its tables
// in the xbe (.xlitem, as above), else the base game's. Picked by name alone it was dw3_sign.toml, which has no hooks:
// a crash as the first stage or demo loaded (GitHub issue 1, 28 Dec 2026)
std::string GameCodeConfig(const std::vector<uint8_t>& xbe) {
    auto u32 = [&](size_t at) {
        uint32_t v = 0;
        if (at + 4 <= xbe.size()) std::memcpy(&v, xbe.data() + at, 4);
        return v;
    };
    constexpr std::string_view kName = ".xlitem";
    uint32_t base = u32(0x104), count = std::min(u32(0x11C), 256u), headers = u32(0x120) - base;
    for (uint32_t i = 0; i < count; i++) {
        size_t name = u32(size_t(headers) + i * 0x38 + 0x14) - base;
        if (name + kName.size() < xbe.size() && !std::memcmp(xbe.data() + name, kName.data(), kName.size()) &&
            !xbe[name + kName.size()])
            return "game.toml";
    }
    return "game_base.toml";
}
// XL's Xtreme mode (XL content on and XTREME chosen): XL's stages
bool XlXtreme() { return g_xl && g_xtreme; }

// linkdataUS.bns read from outside the game: the stock archive's bytes at a place, how many there were
size_t LinkRaw(uint64_t at, uint8_t* out, uint32_t bytes) {
    if (const std::string host = ::kernel::ResolvePath("d:\\media\\linkdataUS.bns", 0); !host.empty()) {
        std::ifstream f(host, std::ios::binary);
        if (!f || !f.seekg(std::streamoff(at))) return 0;
        f.read(reinterpret_cast<char*>(out), bytes);
        return size_t(f.gcount());
    }
    const ::kernel::Disc* disc = ::kernel::MountedDisc();
    const ::kernel::Disc::Entry* e = disc ? disc->Find("media\\linkdataUS.bns") : nullptr;
    return e && !e->dir ? disc->Read(*e, at, out, bytes) : 0;
}
// the German pack's XL files served (its xl\text.ovl made for this overlay): its challenges.bin may point there
bool GermanXlText() {
    const Overlay::Pal* p = PalNow();
    return p && p->xl_ok;
}

// src/game/lang_german.cpp's SwitchPack: the file table rows for the pack now, the game's cached copies of the files the
// packs change dropped (read again from the archive as the next screen asks)
void XlPackSwitched() {
    std::lock_guard<std::mutex> lock(g_lock);
    KoreanTable();
    DropCache(true);
}

// a music file (bgNN.wav) opens from the overlay now, as Open serves it (src/game/xl_music.cpp: XL's loop points)
bool XlMusicServed(const char* name) {
    return g_global && !g_ovl.music.empty() && std::filesystem::exists(g_ovl.music / name);
}

// movies from the stock folder while on (src/game/xl_options.cpp's Movie Gallery)
void XlStockMovies(bool on) { g_stock_movies = on; }
bool XlStockMoviesOn() { return g_stock_movies; }

// what the guest's tables hold now (the overlay applied)
bool XlApplied() { return g_applied; }

// the language pack served now has its own copy of an archive file (its base rows; src/game/xl_ru_nan.cpp: file 94,
// the movies' subtitles in Japanese / Korean)
bool PackServesFile(uint32_t file) {
    // (a Chinese pack's own file 94 in its base rows: the Remaster's movie subtitles)
    if (const Overlay::Slot* s = SlotNow(); s && SlotPack() >= 2)
        for (const Row& w : s->rows_base)
            if (w.file == file) return true;
    const Overlay::Pal* p = PalNow();
    if (!p) return false;
    for (const Row& w : p->rows_base)
        if (w.file == file) return true;
    return false;
}

// XL's Japanese text is laid in (tools/xl/port_japanese_text.py made it for this overlay)
bool XlJapaneseText() { return g_ovl.text_jp; }

// more archive bytes at run time, laid past everything the overlay has (and past every file of the guest's table) like
// the install's appended files: served by Filter while XL mode is applied. Returns the first sector. Only before the
// game runs (XlLoaded): Filter reads the runs without the lock.
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data) {
    uint64_t end = 0;
    for (const Run& r : g_ovl.linkdata) end = std::max<uint64_t>(end, r.at + r.xl.size());
    // (every language pack's runs, the ones not in use too: the PAL packs append their files at the same place, and
    // the file table holds only the active one's rows, so a later switch must not land a pack on what is added here)
    for (const std::vector<Run>* v : {&g_ovl.pal[1].base, &g_ovl.pal[1].xl, &g_ovl.pal[2].base, &g_ovl.pal[2].xl,
                                      &g_ovl.pal[3].base, &g_ovl.pal[4].base, &g_ovl.pal[5].base, &g_ovl.pal[6].base})
        for (const Run& r : *v) end = std::max<uint64_t>(end, r.at + r.xl.size());
    for (const Overlay::Slot& s : g_ovl.kr)
        for (const std::vector<Run>* v : {&s.base, &s.xl})
            for (const Run& r : *v) end = std::max<uint64_t>(end, r.at + r.xl.size());
    for (uint32_t i = 0; i < 2006; i++) {
        uint32_t e = 0x22F740 + 16 * i;
        end = std::max<uint64_t>(end, (uint64_t(kernel::R32(e)) + kernel::R32(e + 4)) * 2048);
    }
    uint64_t sector = (end + 2047) / 2048;
    Run r{sector * 2048, data, {}, true};
    r.xl.resize((data.size() + 2047) / 2048 * 2048);
    g_ovl.linkdata.push_back(std::move(r));
    return uint32_t(sector);
}

// image loaded, before its entry point: the filters, and the mode the settings file asks for (the game's cache flags
// are not set up yet, its Z: copies of the touched files go either way)
void XlLoaded() {
    kernel::SetReadFilter(Filter);
    kernel::SetOpenFilter(Open);
    if (!XlInstalled()) g_xl = false;   // the Xbox disc alone: the stock game whatever settings.toml says
    Load();
    XlSoldierTexLoad();
    XlBiosLoad();
    XlCostumeLoad();
    Wo2NuWaLoad();
    Dw2LuBuLoad();
    ZiluanLoad();
    HuTaoLoad();
    KafkaLoad();
    RaidenLoad();
    LingQiLoad();
    DongBaiLoad();
    GuinaifenLoad();
    XlFifthLoad();
    DataModsLoad();   // the player's data mods last: a mod's file wins over the port's own (data_mods.cpp)
    Apply(g_xl, g_xtreme, false);
    if (!g_applied) DropCache(false);
    XlSoldierTexSync(false);
    XlBiosSync();
    XlCostumeSync();
    XlFifthSync();
    XlRetreatTable(g_xl);   // src/game/xl_musou.cpp: XL's retreat motions for its seven
    VoiceApply();
    DataModsReapply();   // a data mod's file wins over XL's (data_mods.cpp)
    CodeModsLoaded();    // the player's scripts last (code_mods.cpp)
}

// the setting changed while the game runs
void XlSet(bool on) {
    g_xl = on = on && XlInstalled();
    Apply(on, g_xtreme, true);
    XlSoldierTexSync(false);
    XlBiosSync();
    XlCostumeSync();
    XlFifthSync();
    XlRetreatTable(g_xl);   // src/game/xl_musou.cpp: XL's retreat motions for its seven
    DataModsReapply();   // a data mod's file wins over XL's (data_mods.cpp)
}

// the main menu's XTREME / ORIGINAL (XL content on): XL's mode, the master switch unchanged
void XlSetXtreme(bool xtreme) {
    g_xtreme = xtreme;
    XlSet(g_xl);
}

// Versus Mode is the base game's (the user, 12 Nov): ORIGINAL from its orb to the main menu's return, the mode
// before it given back then
void XlVersus(bool on) {
    if (on == g_versus || !XlInstalled()) return;
    g_versus = on;
    if (on) g_versus_xtreme = g_xtreme;
    LOGI("xl: %s", on ? "Versus Mode: ORIGINAL until the main menu" : "back from Versus Mode");
    XlSetXtreme(on ? false : g_versus_xtreme);
}

// xl_items.bin, after the 5th weapons: the mode of the last interim save ("XLXT", 1 XTREME / 0 ORIGINAL)
void XlInterimSaved() { g_interim_xtreme = g_xtreme; }
void XlModeWrite(std::ostream& f) {
    uint8_t d[5] = {'X', 'L', 'X', 'T', uint8_t(g_interim_xtreme)};
    f.write(reinterpret_cast<const char*>(d), sizeof(d));
}
void XlModeRead(std::istream& f) {
    uint8_t d[5];
    g_interim_xtreme = true;   // files from before: XTREME, as the old single switch had XL's stages
    if (f.read(reinterpret_cast<char*>(d), sizeof(d)) && !std::memcmp(d, "XLXT", 4)) g_interim_xtreme = d[4] != 0;
}

}  // namespace dw3

// [[hook]] at 0x979E3 in the orb menu loop (0x97890), with a confirmed orb's state in esi (4 Musou, 7 Free, 10
// Challenge, whose Xtreme list is src/game/xl_challenge.cpp; the orb table at 0x23C640: 6 and 8 Continue, 9 Versus,
// 10 Challenge, 11 Data Base, 12 Options): after the game's interim save question (0x972A0). Free Mode and Challenge
// ask XTREME / ORIGINAL here and set XL mode from the answer; Musou Mode asks after its NEW GAME / LOAD GAME bar (shown
// when a Musou game is in progress), as XL orders them (Dw3XtremeSelectMusou). true: cancelled, the loop goes on
// (on_true 0x97AEB, as the game's own cancels do).
namespace dw3 {
// a bar left on screen after a choice slides out (the game's own: state 3, 8 frames to hidden)
void SlideOut(X86Context& ctx) {
    if (::kernel::R32(kBarState) != 4) {
        ::kernel::W32(kBarState, 3);
        ::kernel::W32(kBarTimer, 0);
    }
    for (int frame = 0; frame < 30 && ::kernel::R32(kBarState) != 4; frame++) ::kernel::CallGuest(ctx, kMenuFrame, {});
}

// runs the bar with a picture: 4 top row, 5 bottom row, 3 left idle; *cancel set when cancelled
uint32_t RunBar(X86Context& ctx, const std::vector<uint8_t>& picture, uint32_t cancel) {
    ::kernel::W32(cancel, 0);
    ConvertBar(ctx, picture);
    uint32_t r = ::kernel::CallGuest(ctx, kBarRun, {cancel});
    SlideOut(ctx);   // then its picture goes back (a cancel slides it out already)
    ConvertBar(ctx, g_bar.original);
    return r;
}

int g_bar_row = -1;   // the row the bar begins on, -1 the game's own (the bottom one)

// the bar with a picture of the port's own, 288x96 4-bit pixels and their 16 colours, beginning on `row`: 0 the top row
// chosen, 1 the bottom one, -1 cancelled, -2 left idle, -3 no bar to show it in
int AskBar(X86Context& ctx, const std::vector<uint8_t>& pixels, const uint8_t (&colours)[16][4], int row, uint32_t cancel) {
    constexpr size_t kPixelsAt = 0x40, kPixels = 288 * 96 / 2;   // in the game's own file: after its two headers, then the colours
    std::vector<uint8_t> file = g_bar.original;
    if (!g_bar.seen || pixels.size() != kPixels || file.size() != kPixelsAt + kPixels + sizeof(colours)) {
        LOGW("menu bar: %zu bytes for a picture of %zu, not shown", pixels.size(), file.size());
        return -3;
    }
    std::memcpy(&file[kPixelsAt], pixels.data(), kPixels);
    std::memcpy(&file[kPixelsAt + kPixels], colours, sizeof(colours));
    g_bar_row = row;
    const uint32_t r = RunBar(ctx, file, cancel);
    g_bar_row = -1;
    return r == 3 ? -2 : ::kernel::R32(cancel) ? -1 : r == 4 ? 0 : 1;
}
int VersusAsk(X86Context& ctx, uint32_t cancel);   // guard_versus.cpp: which match for three or four, as AskBar -1, -2, or 0

// the notice (the user's wording, 11-09, after XL's own "In order to play the Original Scenarios" one)
constexpr const char* kSevenNotice = "In order to play the Xtreme Scenarios, one of the Other characters must be "
                                     "unlocked. Please select ORIGINAL from the Main Menu.";

// ... with 日本語, worded as the Japanese XL disc words its "Original Scenarios" one (SLPM_651.70 0x2CA220:
// オリジナルシナリオをプレイするには、... モード選択の「オリジナルシナリオ」を実行してください。), Shift-JIS:
// 猛将伝シナリオをプレイするには、/その他のキャラクターを１人以上/使用可能にする必要があります。/モード選択の「オリジナル」を/
// 選択してください。 (German / French: the packs' formats.bin, tools/xl/port_german.py PORT_HELP)
constexpr unsigned char kSevenNoticeJa[] = {
    0x96, 0xD2, 0x8F, 0xAB, 0x93, 0x60, 0x83, 0x56, 0x83, 0x69, 0x83, 0x8A, 0x83, 0x49, 0x82, 0xF0, 0x83, 0x76,
    0x83, 0x8C, 0x83, 0x43, 0x82, 0xB7, 0x82, 0xE9, 0x82, 0xC9, 0x82, 0xCD, 0x81, 0x41, 0x0A, 0x82, 0xBB, 0x82,
    0xCC, 0x91, 0xBC, 0x82, 0xCC, 0x83, 0x4C, 0x83, 0x83, 0x83, 0x89, 0x83, 0x4E, 0x83, 0x5E, 0x81, 0x5B, 0x82,
    0xF0, 0x82, 0x50, 0x90, 0x6C, 0x88, 0xC8, 0x8F, 0xE3, 0x0A, 0x8E, 0x67, 0x97, 0x70, 0x89, 0xC2, 0x94, 0x5C,
    0x82, 0xC9, 0x82, 0xB7, 0x82, 0xE9, 0x95, 0x4B, 0x97, 0x76, 0x82, 0xAA, 0x82, 0xA0, 0x82, 0xE8, 0x82, 0xDC,
    0x82, 0xB7, 0x81, 0x42, 0x0A, 0x83, 0x82, 0x81, 0x5B, 0x83, 0x68, 0x91, 0x49, 0x91, 0xF0, 0x82, 0xCC, 0x81,
    0x75, 0x83, 0x49, 0x83, 0x8A, 0x83, 0x57, 0x83, 0x69, 0x83, 0x8B, 0x81, 0x76, 0x82, 0xF0, 0x0A, 0x91, 0x49,
    0x91, 0xF0, 0x82, 0xB5, 0x82, 0xC4, 0x82, 0xAD, 0x82, 0xBE, 0x82, 0xB3, 0x82, 0xA2, 0x81, 0x42, 0x00};

// any of XL's seven Musou characters unlocked (0x264B98 + character, as XTREME's list checks them)
bool XlSevenUnlocked() {
    for (uint32_t ch : {0x09u, 0x0Cu, 0x11u, 0x12u, 0x1Bu, 0x23u, 0x24u})
        if (::kernel::G<uint8_t>(0x264B98 + ch)) return true;
    return false;
}

// a notice over the orb menu with the game's message box (0x969E0's box, an OK to close; the API as
// src/game/xl_options.cpp uses it), the menu drawn under it each frame
void Notice(X86Context& ctx, const char* text) {
    static uint32_t str = 0;
    if (!str) str = mem::AllocSystem(256, 16);
    if (!str) return;
    // (in the language shown: with 日本語 the Japanese line in the Japanese program's taller box, five lines 0x24 apart, as
    // its warning before a new game over an interim save (src/game/jp_names.cpp Dw3JpResumeBox); German / French the
    // pack's line)
    // (한국어: its line from the Korean menus' formats.bin, five lines as the Japanese one: tools/xl/port_japanese_xl.py)
    const bool ja = ServedPack() >= 3 && text == kSevenNotice;
    if (ja && ServedPack() == 3) text = reinterpret_cast<const char*>(kSevenNoticeJa);
    else text = GermanFormat(text);
    size_t n = std::min<size_t>(std::strlen(text), 255);
    std::memcpy(::kernel::HostPtr(str), text, n);
    ::kernel::G<char>(str + uint32_t(n)) = 0;
    ::kernel::CallGuest(ctx, 0x6CF10, {0x18, 0x38, ja ? 0xB8u : 0xE8u, 0x32, 0x210, ja ? 0xC8u : 0x98u});   // the box
    ::kernel::CallGuest(ctx, 0x6CEE0, {ja ? 0x24u : 0x18u, 0x18, 0x14, ja ? 5u : 3u});                    // its font
    ::kernel::CallGuest(ctx, 0x6CDC0, {str});
    ::kernel::CallGuest(ctx, 0x6CEC0, {0});                                      // an OK
    ::kernel::CallGuest(ctx, 0x6CD80, {0});                                      // shown
    for (int frame = 0; frame < 60 * 600; frame++) {
        uint32_t st = ::kernel::CallGuest(ctx, 0x6CD70, {});
        if (st == 2 && ::kernel::CallGuest(ctx, 0x6CEA0, {}) == 2) {   // OK pressed
            ::kernel::CallGuest(ctx, 0x6CEB0, {});
            ::kernel::CallGuest(ctx, 0x6D5B0, {0});                   // closing
        } else if (st == 0) {
            break;
        }
        ::kernel::CallGuest(ctx, kMenuFrame, {});
    }
}
}  // namespace dw3

namespace dw3 {
bool XlMergedFreeOn();   // src/game/xl_merged_free.cpp: Free Mode as one stage list (no XTREME / ORIGINAL)
bool XlUnifiedMusouOn();  // src/game/xl_unified_musou.cpp: Musou Mode as one character list (no XTREME / ORIGINAL)
}

// [[hook]] at 0x97B54, the main menu entered (0x97B50: its setup 0x96B90, then the orb loop): back from Versus Mode,
// its XTREME / ORIGINAL again before the menu is built
void Dw3XlMainMenuEnter(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    dw3::XlVersus(false);
}

// [[hook]] at 0x9738A, the two-choice bar begins, edi its row
void Dw3BarFirstRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::g_bar_row >= 0) ctx.edi = uint32_t(dw3::g_bar_row);
}

// (in an install without XL too, for the Versus Mode question)
bool Dw3XtremeSelect(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t state = ctx.esi;
    dw3::xlbg::SetWarriorMode(false);
    if (state == 9) {   // Versus Mode: the base game's (the orb table at 0x23C640)
        const int asked = dw3::VersusAsk(ctx, ctx.esp + 8);
        if (asked == -2) ctx.esi = 3;   // left idle, as below
        if (asked < 0) return true;
        dw3::XlVersus(true);
        return false;
    }
    // Continue (6, 8: the interim save) resumes in the mode it was saved in
    if ((state == 6 || state == 8) && dw3::g_xl && dw3::g_xtreme != dw3::g_interim_xtreme) {
        LOGI("xl: Continue: the interim save's mode, %s", dw3::g_interim_xtreme ? "XTREME" : "ORIGINAL");
        dw3::XlSetXtreme(dw3::g_interim_xtreme);
    }
    // XL content off: the stock menu, no bar
    if ((state != 7 && state != 10) || !dw3::g_xl || !dw3::g_bar.seen || !dw3::XlBarReady()) return false;
    const uint32_t cancel = ctx.esp + 8;  // the loop's own cancel flag (cleared at 0x9792A)
    uint32_t r = 4;
    if (state == 7 && dw3::XlMergedFreeOn()) {   // one stage list of both (src/game/xl_merged_free.cpp): no question
        LOGI("xl: selector: Free Mode, one stage list (no XTREME / ORIGINAL)");
    } else {
        for (;;) {
            r = dw3::RunBar(ctx, dw3::g_bar.xl, cancel);
            if (r == 3) {  // left idle: the menu times out as it would
                ctx.esi = 3;
                return true;
            }
            if (::kernel::R32(cancel)) return true;
            // Free Mode XTREME with none of XL's seven unlocked: the notice Musou Mode gives, then the choice again
            if (state != 7 || r != 4 || dw3::XlSevenUnlocked()) break;
            LOGI("xl: selector: Free Mode XTREME, none of XL's seven unlocked: the notice");
            dw3::Notice(ctx, dw3::kSevenNotice);
        }
    }
    bool xtreme = r == 4;  // the top row (the selection, 0x453180, is 0 for the top row)
    LOGI("xl: selector: %s %s", state == 7 ? "Free Mode" : "Challenge", xtreme ? "XTREME" : "ORIGINAL");
    dw3::XlSetXtreme(xtreme);
    // Free Mode with XL's bodyguards: XL's NORMAL BODYGUARD / WARRIOR BODYGUARD bar next (XL 0x1DE050(2) + 0x1DB470;
    // NORMAL first, no unlock); a Warrior bodyguard is then picked on the character select (src/game/xl_warrior.cpp)
    if (state == 7 && dw3::xlbg::System() && !dw3::g_bar.bodyguard.empty()) {
        r = dw3::RunBar(ctx, dw3::g_bar.bodyguard, cancel);
        if (r == 3) {
            ctx.esi = 3;
            return true;
        }
        if (::kernel::R32(cancel)) return true;
        dw3::xlbg::SetWarriorMode(r != 4);
        LOGI("xl: selector: %s BODYGUARD", r == 4 ? "NORMAL" : "WARRIOR");
    }
    return false;
}

// [[hook]] at 0x97A15 in the orb menu loop, past Musou's NEW GAME / LOAD GAME bar (esi 4 NEW GAME, or Musou with no
// game in progress; 5 LOAD GAME; other orbs come here with their own state, or skip it): XL asks XTREME / ORIGINAL
// after it (XL 0x1D8FE0: 0x1DA870, then 0x1DC090). true: cancelled or left idle (on_true 0x97AEB)
bool Dw3XtremeSelectMusou(X86Context& ctx, uint8_t* base) {
    (void)base;
    // LOAD GAME: no selector, the slot loaded sets the mode (src/game/xl_save_list.cpp; the user, 11-09)
    if (ctx.esi != 4 || !dw3::g_xl || !dw3::g_bar.seen || !dw3::XlBarReady()) return false;
    // one Musou Mode of both (src/game/xl_unified_musou.cpp): no question, the character chosen sets the mode
    if (dw3::XlUnifiedMusouOn()) return false;
    dw3::SlideOut(ctx);   // NEW GAME / LOAD GAME's bar, still shown after its choice
    const uint32_t cancel = ctx.esp + 8;
    uint32_t r;
    for (;;) {
        r = dw3::RunBar(ctx, dw3::g_bar.xl, cancel);
        if (r == 3) {
            ctx.esi = 3;
            return true;
        }
        if (::kernel::R32(cancel)) return true;
        // XTREME with none of XL's seven unlocked would list no one (XL always has them): a notice, then the choice again
        if (r != 4 || dw3::XlSevenUnlocked()) break;
        LOGI("xl: selector: Musou Mode XTREME, none of XL's seven unlocked: the notice");
        dw3::Notice(ctx, dw3::kSevenNotice);
    }
    bool xtreme = r == 4;
    LOGI("xl: selector: Musou Mode (%s) %s", ctx.esi == 5 ? "LOAD GAME" : "NEW GAME", xtreme ? "XTREME" : "ORIGINAL");
    dw3::XlSetXtreme(xtreme);
    return false;
}

// [[hook]] at 0xD9ED9, the menu bank loader's call converting picture esi (on the stack: file, place, &next place, id,
// 1): the bar picture's place, id and file, for the selector
void Dw3MenuBankPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi != dw3::kBarPicture) return;
    uint32_t file = ::kernel::R32(ctx.esp);
    uint32_t size = 16 + ::kernel::R32(file + 16);
    if (size > 0x100000) return;
    auto* p = static_cast<const uint8_t*>(::kernel::HostPtr(file));
    dw3::g_bar.original.assign(p, p + size);
    dw3::g_bar.place = ::kernel::R32(ctx.esp + 4);
    dw3::g_bar.id = ::kernel::R32(ctx.esp + 12);
    dw3::g_bar.seen = true;
    LOGI("xl: selector: bar picture at %X (id %u, %u bytes)", dw3::g_bar.place, dw3::g_bar.id, size);
}
