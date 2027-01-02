// Battle and menu music (Mods window, F2): the track a battle plays in place of its stage's own, and the menus'.
// - Menus: the main menu (track 31), Musou / Free Mode select (28) and briefing (29), results (30), Options and
//   Database (36), Game Over (35), and the battle's end: victory (32), defeat by being slain (33) or by the commander
//   (34): settings menu_<key>; every play of that track takes its choice (not the Options music player's own pick,
//   0x9C894), from its next start.
// - The choice: one track for all battles (default: each stage's own), and per stage (map) one that wins over it
//   ("as All battles", "the stage's own" or a track). Saved in settings.toml's [battle_music]: all = key, map_NN = key.
//   Between the two, one per theme (Gate Captain's idea): DW3's battle tracks 0-23 and Cham-ba-ra, theme_NN = key. It
//   plays wherever the game starts that track, an event's too (All battles and a stage's choice take the battle's only).
//   Taken when the battle's music starts, so a change counts from the next battle.
// - Music volume: a percentage of the volume the game plays music at (battles, menus, jingles: every music stream,
//   audio::SetMusicGain), at once. Setting volume; over 100 % a limiter keeps it from clipping.
//   volume_battles_only: menus keep the game's own; a battle is from its music's start to its loop's exit, pauses and
//   victory / defeat jingles included (MusicVolumeFrame).
//   Origins' layered themes (*) have a volume of their own in its place, volume_origins: with few enemies near, out of
//   combat or in a duel only some of their layers play, 1 to 7 dB below the full mix.
// - The tracks: DW3's own 38 (the music player's list, 0x23D750: where, title, second title line; XL's Cham-ba-ra, 38,
//   when the overlay has it), and WAV files in music\<game>\ beside the exe (the setup imports DW4's there:
//   tools\music\import_dw4_music.py) and in an add-on pack's mods\<pack>\music\. A tracks.toml beside them names them
//   (game = "...", [[track]] file, number, title, where, loop = the loop's 64-sample block); without one each .wav is
//   listed by its name, with the loop start of its wsmp chunk (DW4's own files have one). The files must be what DW3's
//   music is: Xbox ADPCM (format 0x69), stereo, 44100 Hz. No music ships with the port.
// - How: the battle start (0x71AA9) pushes the stage's track for the play function (0x17390: [0x58785C], or for 0x25 the
//   slot's from 0x221180); that number is remembered. While that battle lasts, every play of it (the start, and an
//   event's replay of it) takes the chosen track: a DW3 one by number (its path and loop block from the tables, XL's
//   loop points as src/game/xl_music.cpp has them), a file by the path d:\media\sounds\xbm.wav, which the file system
//   opens as the chosen file (BattleMusicFile). Other tracks a battle plays (Lu Bu's theme from an event, the victory
//   and defeat jingles) stay as they are.
// - Keep my music (setting keep): a battle's chosen track plays on when an event asks for another (0xC5751: the event
//   action 0xC5740 queues it, the only way an event changes music). Not queued, so it neither fades nor starts again.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "audio/audio.h"
#include "common/search_box.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/battle_music.h"
#include "game/music_layers.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool InBattle();                          // src/game/soft_reset.cpp
bool XlMusicServed(const char* name);     // src/game/xl_mode.cpp

namespace {
namespace fs = std::filesystem;

constexpr uint32_t kPlayerNames = 0x23D750;   // music player: 3 strings per entry (where, title, second line)
constexpr uint32_t kPaths = 0x218458, kLoopBlocks = 0x1D1A08, kDw3Tracks = 38, kChambara = 38;
constexpr uint32_t kMapNames = 0x2374A8, kMaps = 23;   // "The Yellow Turban Rebellion" ... "Pirate Attack on the High Seas"
constexpr uint32_t kMap = 0x4117A5;
constexpr const char* kServedPath = "d:\\media\\sounds\\xbm.wav";

struct Track {
    std::string key;     // dw3/NN, or the file's path from the exe's folder (music/dw4/BG12.wav)
    std::string group;   // the game or pack it comes from
    std::string label;   // "13. THE SEVENTH CAPTURE (Nanman Theme)"
    int dw3 = -1;        // DW3's track number, or -1: a file
    fs::path file;
    uint32_t loop = 0;   // the loop's block (72 bytes, 64 samples; 0 the whole file)
    bool layered = false;   // it has layers that follow the battle (src/game/music_layers.cpp)
};

std::vector<Track> g_tracks;
std::recursive_mutex g_list;   // g_tracks: the menu (UI thread) and the battle start (game thread)
bool g_scanned = false;
std::string g_all;                       // "" the stage's own
std::string g_map[kMaps];                // "" as All battles, "stage" the stage's own
// menu music: the DW3 track each menu screen plays, and its choice ("" the game's own); settings key menu_<key>
struct Menu {
    uint32_t track;
    const char *key, *name;
};
constexpr Menu kMenus[] = {
    {31, "main", "Main menu (Mode Select)"},
    {28, "select", "Musou / Free Mode: character and stage select"},
    {29, "briefing", "Musou / Free Mode: briefing"},
    {30, "results", "Results"},
    {36, "options", "Options and Database"},
    {35, "gameover", "Game Over"},
    // the battle's end (0x70600..0x707A2 queues one through 0x17620, played once; nothing waits for its end)
    {32, "victory", "Victory"},
    {33, "slain", "Defeat: you were slain"},
    {34, "commander", "Defeat: commander slain, or battle lost"},
};
constexpr size_t kMenuCount = sizeof(kMenus) / sizeof(kMenus[0]);
constexpr size_t kJingles = kMenuCount - 3;   // from here on: the battle's end
std::string g_menu[kMenuCount];
constexpr size_t kThemes = 25;   // the battle tracks: 0-23 and Cham-ba-ra
std::string g_theme[kThemes];    // "" the game's own, or All battles at a battle's start
uint32_t ThemeTrack(size_t i) { return i + 1 == kThemes ? kChambara : uint32_t(i); }
constexpr uint32_t kPlayerPick = 0x9C894;   // the Options music player's play call (its own pick stays as it is)
uint32_t g_menu_logged = ~0u;   // the menu track last logged
bool g_open = false;
constexpr int kMaxVolume = 400;
int g_volume = 100, g_volume_origins = 100;   // %
std::atomic<bool> g_origins{false};           // the track playing is one of Origins' layered themes

bool g_battles_only = false;
std::atomic<bool> g_keep{false};              // an event's music leaves the battle's chosen track playing
std::atomic<bool> g_battle_started{false};   // the battle's music was started, its loop not left yet
float g_gain = 1;                            // as last given to the sound output

float WantedGain() {
    return g_battles_only && !g_battle_started && !InBattle() ? 1.0f : float(std::clamp(g_origins ? g_volume_origins : g_volume, 0, kMaxVolume)) / 100;
}
void ApplyVolume() { audio::SetMusicGain(g_gain = WantedGain()); }

// this battle's choice
std::mutex g_mutex;
bool g_active = false, g_seen = false;
uint32_t g_stage_track = 0;
Track g_now;
fs::path g_served;
bool g_logged_play = false;
bool g_stage_own = false;             // this stage is set to its own music: a choice for its theme doesn't count
uint32_t g_sounding_track = ~0u;      // the battle track last started by the game, and what played for it ("" itself)
std::string g_sounding;

std::string Guest(uint32_t a) {
    if (!a || a == 0xFFFFFFFFu) return {};
    const char* s = reinterpret_cast<const char*>(::kernel::HostPtr(a));
    return s ? std::string(s) : std::string();
}
std::string Trim(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    size_t i = s.find_first_not_of(' ');
    return i == std::string::npos ? std::string() : s.substr(i);
}
std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

std::string MapName(uint32_t m) {
    if (m >= kMaps) return "Map " + std::to_string(m);
    std::string s = Guest(::kernel::R32(kMapNames + 4 * m));
    return s.empty() ? "Map " + std::to_string(m) : s;
}

// a file's format and its wsmp loop start: false if DW3's music player can't play it
bool WaveInfo(const fs::path& p, uint32_t& loop, std::string& why) {
    std::ifstream f(p, std::ios::binary);
    uint8_t h[12];
    if (!f.read(reinterpret_cast<char*>(h), 12) || std::memcmp(h, "RIFF", 4) || std::memcmp(h + 8, "WAVE", 4)) {
        why = "not a WAV file";
        return false;
    }
    bool fmt = false;
    for (int n = 0; n < 16; n++) {
        uint8_t c[8];
        if (!f.read(reinterpret_cast<char*>(c), 8)) break;
        uint32_t size;
        std::memcpy(&size, c + 4, 4);
        if (!std::memcmp(c, "data", 4)) break;
        std::vector<uint8_t> b(std::min<uint32_t>(size, 4096));
        f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
        if (size > b.size()) f.seekg(size - b.size(), std::ios::cur);
        if (size & 1) f.seekg(1, std::ios::cur);
        if (!std::memcmp(c, "fmt ", 4) && b.size() >= 8) {
            uint16_t tag, ch;
            uint32_t rate;
            std::memcpy(&tag, b.data(), 2), std::memcpy(&ch, b.data() + 2, 2), std::memcpy(&rate, b.data() + 4, 4);
            if (tag != 0x69 || ch != 2 || rate != 44100) {
                char w[96];
                std::snprintf(w, sizeof(w), "format %#x, %u channels, %u Hz (DW3 plays Xbox ADPCM stereo 44100 Hz)",
                              tag, ch, rate);
                why = w;
                return false;
            }
            fmt = true;
        } else if (!std::memcmp(c, "wsmp", 4) && b.size() >= 36) {
            uint32_t loops, start;
            std::memcpy(&loops, b.data() + 16, 4), std::memcpy(&start, b.data() + 28, 4);
            if (loops) loop = start / 64;
        }
    }
    if (!fmt) why = "no fmt chunk";
    return fmt;
}

// one folder of tracks: its tracks.toml's names and order, else its .wav files by name
void ScanFolder(const fs::path& dir, const std::string& key_dir, std::string group) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    std::vector<Track> found;
    fs::path names = dir / "tracks.toml";
    toml::table t;
    bool have_names = false;
    if (fs::is_regular_file(names, ec)) {
        try {
            t = toml::parse_file(names.string());
            have_names = true;
            if (auto g = t["game"].value<std::string>()) group = *g;
        } catch (const toml::parse_error& e) {
            LOGW("battle music: %s: %s", names.string().c_str(), e.what());
        }
    }
    auto add = [&](const std::string& file, std::string label, int64_t loop) {
        Track tr;
        tr.file = dir / file;
        tr.key = key_dir + "/" + file;
        tr.group = group;
        std::string why;
        uint32_t wsmp = 0;
        if (!fs::is_regular_file(tr.file, ec)) return;
        if (!WaveInfo(tr.file, wsmp, why)) {
            LOGW("battle music: %s left out: %s", tr.file.string().c_str(), why.c_str());
            return;
        }
        tr.loop = loop >= 0 ? uint32_t(loop) : wsmp;
        tr.label = label.empty() ? fs::path(file).stem().string() : label;
        tr.layered = !MusicLayersOf(tr.file).empty();
        if (tr.layered) tr.label += " *";
        found.push_back(std::move(tr));
    };
    if (have_names) {
        if (const toml::array* a = t["track"].as_array())
            for (const toml::node& n : *a) {
                const toml::table* r = n.as_table();
                if (!r) continue;
                std::string file = (*r)["file"].value_or(std::string());
                std::string title = (*r)["title"].value_or(std::string()), where = (*r)["where"].value_or(std::string());
                int64_t number = (*r)["number"].value_or(int64_t(0)), loop = (*r)["loop"].value_or(int64_t(-1));
                std::string label = title.empty() ? fs::path(file).stem().string() : title;
                if (number > 0) label = std::to_string(number) + ". " + label;
                if (!where.empty()) label += " (" + where + ")";
                add(file, label, loop);
            }
    } else {
        std::vector<std::string> files;
        for (const fs::directory_entry& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file(ec) && Lower(e.path().extension().string()) == ".wav")
                files.push_back(e.path().filename().string());
        std::sort(files.begin(), files.end());
        for (const std::string& f : files) add(f, {}, -1);
    }
    if (!found.empty()) LOGI("battle music: %zu tracks from %s (%s)", found.size(), dir.string().c_str(), group.c_str());
    g_tracks.insert(g_tracks.end(), found.begin(), found.end());
}

// the list: DW3's (live from the music player's strings, so a language pack's names show), then the folders'
void Scan() {
    std::lock_guard<std::recursive_mutex> lock(g_list);
    g_tracks.clear();
    for (uint32_t k = 0; k <= kChambara; k++) {
        if (k == kChambara && !XlMusicServed("bg38.wav")) break;
        Track tr;
        tr.key = "dw3/" + std::string(k < 10 ? "0" : "") + std::to_string(k);
        tr.group = "Dynasty Warriors 3";
        tr.dw3 = int(k);
        std::string title = "CHAM-BA-RA", where = "Special Stage";
        if (k < kDw3Tracks) {
            where = Trim(Guest(::kernel::R32(kPlayerNames + 12 * k)));
            title = Trim(Trim(Guest(::kernel::R32(kPlayerNames + 12 * k + 4))) + " " +
                         Trim(Guest(::kernel::R32(kPlayerNames + 12 * k + 8))));
        }
        char l[160];
        std::snprintf(l, sizeof(l), "%02u. %s (%s)", k, title.c_str(), where.c_str());
        tr.label = l;
        g_tracks.push_back(std::move(tr));
    }
    std::error_code ec;
    fs::path music = app::ExeDir() / "music";
    if (fs::is_directory(music, ec)) {
        std::vector<fs::path> games;
        for (const fs::directory_entry& e : fs::directory_iterator(music, ec))
            if (e.is_directory(ec)) games.push_back(e.path());
        std::sort(games.begin(), games.end());
        for (const fs::path& g : games) ScanFolder(g, "music/" + g.filename().string(), g.filename().string());
    }
    fs::path mods = app::ExeDir() / "mods";
    if (fs::is_directory(mods, ec)) {
        std::vector<fs::path> packs;
        for (const fs::directory_entry& e : fs::directory_iterator(mods, ec))
            if (e.is_directory(ec)) packs.push_back(e.path());
        std::sort(packs.begin(), packs.end());
        for (const fs::path& p : packs)
            ScanFolder(p / "music", "mods/" + p.filename().string() + "/music", "Pack: " + p.filename().string());
    }
    g_scanned = true;
}

const Track* Find(const std::string& key) {
    if (!g_scanned) Scan();
    for (const Track& t : g_tracks)
        if (t.key == key) return &t;
    return nullptr;
}

std::string Dw3Key(uint32_t track) { return "dw3/" + std::string(track < 10 ? "0" : "") + std::to_string(track); }
std::string ThemeKey(size_t i) { return Dw3Key(ThemeTrack(i)); }

// the choice for a theme by its track, "" none
std::string ThemeChoice(uint32_t track) {
    std::lock_guard<std::recursive_mutex> list(g_list);
    for (size_t i = 0; i < kThemes; i++)
        if (ThemeTrack(i) == track) return g_theme[i];
    return {};
}

std::string Label(const std::string& key, const char* none) {
    if (key.empty()) return none;
    if (key == "stage") return "The stage's own";
    const Track* t = Find(key);
    return t ? t->group + ": " + t->label : key + " (not found)";
}

uint32_t ServedPath() {
    static uint32_t a = [] {
        uint32_t n = uint32_t(std::strlen(kServedPath) + 1);
        uint32_t p = mem::AllocSystem(n, 16);
        std::memcpy(::kernel::HostPtr(p), kServedPath, n);
        return p;
    }();
    return a;
}

// the track picker: a combo listing every track under its game's heading; true when it changed
bool Picker(const char* id, std::string& key, const char* none, bool stage_choice) {
    bool changed = false;
    ImGui::SetNextItemWidth(-1);
    const char* part;
    if (!SearchCombo(id, Label(key, none).c_str(), "Type a part of a track's or a game's name", part)) return false;
    bool any = false;
    const std::string now = key;
    if (SearchHas(none, part) && (any = true, SearchItem(none, now.empty()))) key.clear(), changed = true;
    if (stage_choice && SearchHas("The stage's own", part) && (any = true, SearchItem("The stage's own", now == "stage"))) key = "stage", changed = true;
    std::string group;
    for (const Track& t : g_tracks) {
        if (!SearchHas(t.label + " " + t.group, part)) continue;
        any = true;
        if (t.group != group) ImGui::SeparatorText((group = t.group).c_str());
        ImGui::PushID(t.key.c_str());
        if (SearchItem(t.label.c_str(), now == t.key)) key = t.key, changed = true;
        ImGui::PopID();
    }
    SearchComboEnd(any);
    return changed;
}

}  // namespace

void BattleMusicSettingsLoad(const void* table) {
    const toml::table* t = (*static_cast<const toml::table*>(table))["battle_music"].as_table();
    if (!t) return;
    g_all = (*t)["all"].value_or(std::string());
    MusicLayersHeld() = -1;
    int states = 0;
    const MusicLayersState* state = MusicLayersStates(states);
    // (layers = false, from before the states could be picked: the full mix, Normal)
    const std::string held = (*t)["origins_state"].value_or(std::string((*t)["layers"].value_or(true) ? "" : "normal"));
    for (int i = 0; i < states; i++)
        if (held == state[i].key) MusicLayersHeld() = i;
    g_volume = int(std::clamp<int64_t>((*t)["volume"].value_or(int64_t(100)), 0, kMaxVolume));
    // (settings from before Origins' own: as loud as the music was)
    g_volume_origins = int(std::clamp<int64_t>((*t)["volume_origins"].value_or(int64_t(g_volume)), 0, kMaxVolume));
    g_battles_only = (*t)["volume_battles_only"].value_or(false);
    g_keep = (*t)["keep"].value_or(false);
    ApplyVolume();
    for (size_t i = 0; i < kMenuCount; i++)
        g_menu[i] = (*t)[std::string("menu_") + kMenus[i].key].value_or(std::string());
    for (size_t i = 0; i < kThemes; i++) {
        char k[16];
        std::snprintf(k, sizeof(k), "theme_%02u", ThemeTrack(i));
        g_theme[i] = (*t)[k].value_or(std::string());
    }
    for (uint32_t m = 0; m < kMaps; m++) {
        char k[16];
        std::snprintf(k, sizeof(k), "map_%02u", m);
        g_map[m] = (*t)[k].value_or(std::string());
    }
}
void BattleMusicSettingsSave(void* table) {
    toml::table mine;
    if (!g_all.empty()) mine.insert_or_assign("all", g_all);
    if (g_volume != 100) mine.insert_or_assign("volume", int64_t(g_volume));
    if (g_volume != 100 || g_volume_origins != 100) mine.insert_or_assign("volume_origins", int64_t(g_volume_origins));
    if (g_battles_only) mine.insert_or_assign("volume_battles_only", true);
    if (g_keep) mine.insert_or_assign("keep", true);
    int states = 0;
    const MusicLayersState* state = MusicLayersStates(states);
    if (const int held = MusicLayersHeld(); held >= 0) mine.insert_or_assign("origins_state", std::string(state[held].key));
    for (size_t i = 0; i < kMenuCount; i++)
        if (!g_menu[i].empty()) mine.insert_or_assign(std::string("menu_") + kMenus[i].key, g_menu[i]);
    for (size_t i = 0; i < kThemes; i++) {
        if (g_theme[i].empty()) continue;
        char k[16];
        std::snprintf(k, sizeof(k), "theme_%02u", ThemeTrack(i));
        mine.insert_or_assign(k, g_theme[i]);
    }
    for (uint32_t m = 0; m < kMaps; m++) {
        if (g_map[m].empty()) continue;
        char k[16];
        std::snprintf(k, sizeof(k), "map_%02u", m);
        mine.insert_or_assign(k, g_map[m]);
    }
    // written when empty too: app::Save keeps the file's tables that are not given, a reset would come back
    static_cast<toml::table*>(table)->insert_or_assign("battle_music", std::move(mine));
}

void MusicVolumeFrame() {
    static bool seen = false;
    if (InBattle()) seen = true;
    else if (seen) seen = g_battle_started = false;   // that battle is over
    const float want = WantedGain();
    if (want == g_gain) return;
    // into a battle at once, out of it over half a second (its music may still sound)
    const float step = std::fabs(want - g_gain) > 0.02f && !InBattle() && !g_battle_started ? 0.1f : 1.0f;
    g_gain = step == 1.0f ? want : g_gain + (want - g_gain) * step;
    if (g_gain == want) LOGI("battle music: music volume now %d%% (%s)", int(std::lround(want * 100)), !InBattle() && !g_battle_started ? "menus" : g_origins ? "Origins theme" : "battle");
    audio::SetMusicGain(g_gain);
}

bool BattleMusicOpen() { return g_open; }
void BattleMusicShow(bool open) { g_open = open; }

void BattleMusicButton() {
    if (ImGui::Button("Battle and menu music...")) {
        Scan();   // new files since the last look
        g_open = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Pick the music battles play (for all battles, per stage or per theme) and the menus'.\n"
                          "Any DW3 track, add-on packs' music (mods\\<pack>\\music) and music the setup imports from\n"
                          "your other Dynasty Warriors discs (music\\ beside the exe). Takes effect from the next battle.");
    int n = 0;
    for (const std::string& m : g_map) n += !m.empty();
    int themes = 0;
    for (const std::string& m : g_theme) themes += !m.empty();
    int menus = 0;
    for (const std::string& m : g_menu) menus += !m.empty();
    std::lock_guard<std::recursive_mutex> list(g_list);
    ImGui::SameLine();
    if (g_all.empty() && !n) ImGui::TextDisabled("(each stage's own)");
    else if (!g_all.empty()) ImGui::TextDisabled("(all: %s%s)", Label(g_all, "").c_str(), n ? ", some stages own" : "");
    else ImGui::TextDisabled("(%d stage%s changed)", n, n == 1 ? "" : "s");
    if (themes) {
        ImGui::SameLine();
        ImGui::TextDisabled("(%d theme%s changed)", themes, themes == 1 ? "" : "s");
    }
    if (menus) {
        ImGui::SameLine();
        ImGui::TextDisabled("(%d menu%s / jingle%s changed)", menus, menus == 1 ? "" : "s", menus == 1 ? "" : "s");
    }
}

void BattleMusicUi() {
    std::lock_guard<std::recursive_mutex> list(g_list);
    if (!g_scanned) Scan();
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 900.0f);
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(em * 56, io.DisplaySize.x * 0.95f), io.DisplaySize.y * 0.88f), ImGuiCond_Always);
    bool save = false, open = true;
    if (ImGui::Begin("Battle and menu music", &open,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted("The music battles and menus play in place of the game's own.");
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Changes take effect from the next battle.");
        if (ImGui::Button("Reset all")) {
            g_all.clear();
            for (std::string& m : g_map) m.clear();
            for (std::string& m : g_theme) m.clear();
            for (std::string& m : g_menu) m.clear();
            save = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Look for new music")) Scan();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Lists the files in music\\<game>\\ and mods\\<pack>\\music\\ again.");
        ImGui::SameLine();
        if (ImGui::Button("Back to Mods")) open = false;
        if (std::any_of(g_tracks.begin(), g_tracks.end(), [](const Track& t) { return t.layered; })) {
            int states = 0;
            const MusicLayersState* state = MusicLayersStates(states);
            int& held = MusicLayersHeld();
            auto label = [&](int i) {
                return i < 0 ? std::string("Dynamic: follows the battle") : std::string(state[i].name) + ": " + state[i].plays;
            };
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Origins state (*)");
            ImGui::SameLine(em * 13);
            ImGui::SetNextItemWidth(em * 26);
            const bool list = ImGui::BeginCombo("##state", label(held).c_str(), ImGuiComboFlags_HeightLarge);
            if (!list && ImGui::IsItemHovered())
                ImGui::SetTooltip("How Origins' battle themes (marked *) play in battles.\n"
                                  "Dynamic: they change with the battle, as in Origins. Fewer instruments with few enemies around\n"
                                  "you, drums alone in a duel, no lead in your Musou attack, percussion and orchestra up near the\n"
                                  "enemy commander, no drums while paused.\n"
                                  "Any other: that version all the time. A change is heard at once.");
            if (list) {
                for (int i = -1; i < states; i++) {
                    if (ImGui::Selectable(label(i).c_str(), i == held) && i != held) {
                        held = i;
                        save = true;
                        LOGI("battle music: Origins state %s", label(i).c_str());
                    }
                    if (i == held) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (std::string now = MusicLayersStatus(); !now.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("(%s)", now.c_str());
            }
        }
        auto volume = [&](const char* id, const char* label, int& v, const char* tip) {
            ImGui::PushID(id);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(em * 13);
            ImGui::SetNextItemWidth(em * 20);
            if (ImGui::SliderInt("##volume", &v, 0, kMaxVolume, "%d%%", ImGuiSliderFlags_AlwaysClamp)) ApplyVolume();
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                save = true;
                LOGI("battle music: %s %d%%", label, v);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
            ImGui::SameLine();
            ImGui::BeginDisabled(v == 100);
            if (ImGui::Button("Reset")) {
                v = 100;
                ApplyVolume();
                save = true;
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        };
        const bool origins = std::any_of(g_tracks.begin(), g_tracks.end(), [](const Track& t) { return t.layered; });
        volume("music", "Music volume", g_volume,
               "Raise it if the music is too quiet against the sound effects. It changes at once, for all\n"
               "music: battles, menus and jingles, on top of the game's own BGM volume (Options).\n"
               "The loudest parts are held back so they never crackle. Sound effects, voices and movies stay as\n"
               "they are.");
        ImGui::SameLine();
        if (ImGui::Checkbox("Only in battles", &g_battles_only)) {
            ApplyVolume();
            save = true;
            LOGI("battle music: music volume %d%% %s", g_volume, g_battles_only ? "only in battles" : "everywhere");
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The slider changes the music in battles only (their pause screen and the victory and defeat\n"
                              "jingles too). Menus, briefing and results play at the game's own volume.");
        if (origins)
            volume("origins", "Origins themes (*)", g_volume_origins,
                   "The volume of Origins' battle themes, the tracks marked *, in place of Music volume.\n"
                   "They are quieter than other music when only some of their instruments play.");
        ImGui::SeparatorText("All battles");
        if (Picker("##all", g_all, "Each stage's own", false)) save = true;
        if (bool keep = g_keep; ImGui::Checkbox("Keep my music when an event changes it", &keep)) {
            g_keep = keep;
            save = true;
            LOGI("battle music: events %s", keep ? "keep the chosen music" : "change the music");
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Some battle events start another track, such as Lu Bu's theme. With this on, the music you picked\n"
                              "for the battle plays on without a break, also where you picked music for the event's theme. Stages\n"
                              "left at their own music still change with events, and the victory and defeat jingles still play.\n"
                              "Counts from the next event.");
        auto rows = [&](const char* id, size_t from, size_t to) {
            if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) return;
            ImGui::TableSetupColumn("Menu", ImGuiTableColumnFlags_WidthFixed, em * 25);
            ImGui::TableSetupColumn("Music", ImGuiTableColumnFlags_WidthStretch);
            for (size_t i = from; i < to; i++) {
                ImGui::PushID(kMenus[i].key);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (!g_menu[i].empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", kMenus[i].name);
                else ImGui::TextUnformatted(kMenus[i].name);
                ImGui::TableNextColumn();
                if (Picker("##menu", g_menu[i], "The game's own", false)) save = true;
                ImGui::PopID();
            }
            ImGui::EndTable();
        };
        if (ImGui::BeginTabBar("##lists")) {
            if (ImGui::BeginTabItem("By stage")) {
                ImGui::TextDisabled("Wins over its theme's music and All battles.");
                if (ImGui::BeginTable("##stages", 2, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                    ImGui::TableSetupColumn("Stage", ImGuiTableColumnFlags_WidthFixed, em * 15);
                    ImGui::TableSetupColumn("Music", ImGuiTableColumnFlags_WidthStretch);
                    for (uint32_t m = 0; m < kMaps; m++) {
                        ImGui::PushID(int(m));
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        std::string name = MapName(m);
                        if (!g_map[m].empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", name.c_str());
                        else ImGui::TextUnformatted(name.c_str());
                        ImGui::TableNextColumn();
                        if (Picker("##music", g_map[m], "As its theme, or All battles", true)) save = true;
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("By theme")) {
                ImGui::TextDisabled("Wherever the game would play that theme, also when an event starts it. Wins over All battles.");
                if (ImGui::BeginTable("##themes", 2, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                    ImGui::TableSetupColumn("Theme", ImGuiTableColumnFlags_WidthFixed, em * 25);
                    ImGui::TableSetupColumn("Music", ImGuiTableColumnFlags_WidthStretch);
                    for (size_t i = 0; i < kThemes; i++) {
                        const Track* own = Find(ThemeKey(i));   // (Cham-ba-ra: only with XL)
                        if (!own) continue;
                        ImGui::PushID(int(i));
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        if (!g_theme[i].empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", own->label.c_str());
                        else ImGui::TextUnformatted(own->label.c_str());
                        ImGui::TableNextColumn();
                        if (Picker("##theme", g_theme[i], "The game's own, or All battles", false)) save = true;
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Menus and jingles")) {
                ImGui::SeparatorText("Victory and defeat (played once)");
                rows("##jingles", kJingles, kMenuCount);
                ImGui::SeparatorText("Menu music");
                rows("##menus", 0, kJingles);
                ImGui::TextDisabled("A menu's change plays the next time its music starts.");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        size_t files = std::count_if(g_tracks.begin(), g_tracks.end(), [](const Track& t) { return t.dw3 < 0; });
        if (!files)
            ImGui::TextDisabled("No other games' music found. The setup imports DW4's into music\\dw4 (Setup.bat).");
    }
    ImGui::End();
    if (save) app::Save();
    if (!open) g_open = false;
}

namespace {
// the play function plays t in place of its track: a DW3 one by number (false: the game goes on), a file through
// ServedPath (true)
bool Play(X86Context& ctx, const Track& t, bool battle) {
    g_origins = t.layered;
    MusicLayersPlay(t.dw3 < 0 ? t.file : fs::path(), battle);   // a layered track follows the battle
    if (t.dw3 >= 0) {
        uint32_t k = uint32_t(t.dw3);
        ctx.esi = k;   // (restored at the function's end: pop esi)
        if (k < kDw3Tracks) ctx.edx = ::kernel::R32(kPaths + 4 * k), ctx.ecx = ::kernel::R32(kLoopBlocks + 4 * k);
        return false;  // xl_music.cpp: Cham-ba-ra's path, XL's loop points
    }
    g_served = t.file;
    ctx.edx = ServedPath();
    ctx.ecx = t.loop;
    return true;
}

// a menu screen's track: its choice, or false for the game's own (and the music player's own pick)
bool MenuMusic(X86Context& ctx) {
    if (::kernel::R32(ctx.esp + 4) == kPlayerPick) return false;   // [esp]: esi saved, [esp + 4]: the return address
    for (size_t i = 0; i < kMenuCount; i++) {
        if (ctx.esi != kMenus[i].track || g_menu[i].empty()) continue;
        std::lock_guard<std::recursive_mutex> list(g_list);
        const Track* t = Find(g_menu[i]);
        if (!t) {
            if (g_menu_logged != ctx.esi) LOGW("menu music: %s: %s isn't there any more", kMenus[i].name, g_menu[i].c_str());
            g_menu_logged = ctx.esi;
            return false;
        }
        if (g_menu_logged != ctx.esi)
            LOGI("menu music: %s (track %u): %s: %s", kMenus[i].name, ctx.esi, t->group.c_str(), t->label.c_str());
        g_menu_logged = ctx.esi;
        return Play(ctx, *t, false);
    }
    g_menu_logged = ~0u;   // another track: the next menu change logs again
    return false;
}
}  // namespace

namespace {
// a battle track with a choice for its theme: what Play says in file, or false for none
bool ThemeMusic(X86Context& ctx, bool& file) {
    if (::kernel::R32(ctx.esp + 4) == kPlayerPick || (g_stage_own && ctx.esi == g_stage_track)) return false;
    const std::string key = ThemeChoice(ctx.esi);
    if (key.empty()) return false;
    std::lock_guard<std::recursive_mutex> list(g_list);
    const Track* t = Find(key);
    if (!t) {
        LOGW("battle music: theme %u's track %s isn't there any more; the game's own", ctx.esi, key.c_str());
        return false;
    }
    LOGI("battle music: theme %u: %s: %s", ctx.esi, t->group.c_str(), t->label.c_str());
    g_sounding = key;
    file = Play(ctx, *t, true);
    return true;
}
}  // namespace

bool BattleMusicPath(X86Context& ctx) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_origins = false;   // (Play sets it for the track it gives)
    if (g_active) {
        if (InBattle()) g_seen = true;
        else if (g_seen) g_active = false;   // that battle is over
    }
    g_sounding_track = ctx.esi, g_sounding.clear();
    if (bool file = false; (!g_active || ctx.esi != g_stage_track) && ThemeMusic(ctx, file)) return file;
    // the menus' tracks (28-36) are never a stage's: they take their choice whatever the battle's state
    if (!g_active || ctx.esi != g_stage_track) {
        MusicLayersPlay({}, false);   // the battle's layered track, if one played, is over
        return MenuMusic(ctx);
    }
    if (!g_logged_play) {
        g_logged_play = true;
        LOGI("battle music: playing %s: %s (stage's track %u)", g_now.group.c_str(), g_now.label.c_str(), g_stage_track);
    }
    g_sounding = g_now.key;
    return Play(ctx, g_now, true);
}

std::string BattleMusicFile(const std::string& xbox) {
    if (xbox.size() < 15 || Lower(xbox.substr(xbox.size() - 15)) != "\\sounds\\xbm.wav") return {};
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_served.empty()) return {};
    return g_served.string();
}

}  // namespace dw3

// [[hook]] at 0x71AA9, the battle start's play call ([esp] = the stage's track, [esp + 4] = -1): the choice for this
// battle (its map's, else All battles', else none)
void Dw3BattleMusicStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    g_battle_started = true;
    uint32_t track = ::kernel::R32(ctx.esp), map = ::kernel::G<uint8_t>(kMap);
    std::string key = map < kMaps ? g_map[map] : std::string();
    const char* from = "this stage's choice";
    if (key.empty()) key = ThemeChoice(track), from = "its theme's choice";
    if (key.empty()) key = g_all, from = "All battles";
    std::lock_guard<std::mutex> lock(g_mutex);
    g_stage_own = key == "stage";
    g_stage_track = track;
    g_active = g_seen = g_logged_play = false;
    std::string name = MapName(map);
    if (key.empty() || key == "stage") {
        LOGI("battle music: map %u (%s), the stage's own track %u", map, name.c_str(), track);
        return;
    }
    std::lock_guard<std::recursive_mutex> list(g_list);
    Scan();   // (files added or removed since)
    const Track* t = Find(key);
    if (!t) {
        LOGW("battle music: map %u (%s): %s's track %s isn't there any more; the stage's own track %u", map,
             name.c_str(), from, key.c_str(), track);
        return;
    }
    g_now = *t;
    g_active = true;
    LOGI("battle music: map %u (%s), %s: %s: %s (in place of track %u%s)", map, name.c_str(), from, t->group.c_str(),
         t->label.c_str(), track, t->dw3 < 0 ? ("; " + t->file.string() + ", loop block " + std::to_string(t->loop)).c_str() : "");
}

// [[hook]] at 0xC5751, the event action "play music" about to queue its track ([esp]): true: not queued, the battle's
// chosen track plays on. Only while that one is playing: another already on (the option just turned on) can still change.
// Nor is a theme queued whose choice is the very track playing: it would only start again
bool Dw3BattleMusicEvent(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    constexpr uint32_t kPlaying = 0x2184F0, kQueueState = 0x2747DC;   // the queue: 1 fading out, 2 about to play
    const uint32_t track = ::kernel::R32(ctx.esp), queue = ::kernel::R32(kQueueState);
    std::lock_guard<std::mutex> lock(g_mutex);
    const uint32_t playing = ::kernel::R32(kPlaying);
    const bool settled = queue != 1 && queue != 2;
    const bool keep = g_active && g_keep && playing == g_stage_track && settled;
    const bool stage = track == g_stage_track;
    const std::string choice = stage && g_active ? g_now.key : stage && g_stage_own ? std::string() : ThemeChoice(track);
    const bool same = !choice.empty() && settled && playing == g_sounding_track && choice == g_sounding;
    if (g_active || !choice.empty())
        LOGI("battle music: an event asks for track %u: %s", track,
             keep ? "the chosen music plays on" : same ? "its choice is playing already" : "it plays");
    return keep || same;
}
