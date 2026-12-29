// Data mods: mods\<folder>\ beside the exe, each with a mod.toml (MODDING.md). Switched on and off in the Mods window
// (F2); a change takes effect at the next start. A mod's folder can hold:
//   media\...              in place of the game's own file of that path (D:\media\...): movies (.xmv), music and sound
//                          banks (.wav, .xwb), voice files, the oped.bns, ... (served when the game opens the file)
//   linkdata\<n>.bin       in place of linkdataUS.bns file n (0-2005), any size: models, textures, menus, stage data
//                          (laid past the archive's end, as the XL overlay's own added files, and the file table
//                          pointed at it before the game runs)
//   textures\...           texture replacements, as textures\replacement (the renderer's pack; yours win)
// mod.toml: name, author, version, description (strings), requires_xl (true: only with Xtreme Legends installed),
// priority (a number: higher wins where two mods replace the same file; then the folder name, A first).
// Folders without a mod.toml (the costume add-on packs, mods\wo2_nuwa and mods\dw2_lubu) are not data mods.
// The game keeps copies of archive files on its Z: cache drive (hdd\Z): those of every file a mod replaced, now or at
// the last start (mods\.replaced.txt), go at each start, so turning a mod off brings the game's own file back.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "game/code_mods.h"
#include "game/data_mods.h"
#include "core/log.h"
#include "gpu/texturedumper.h"
#include "kernel/kernel.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
bool XlInstalled();                                           // src/game/xl_mode.cpp

namespace fs = std::filesystem;

// struct DataMod: data_mods.h

namespace {

constexpr uint32_t kFileTable = 0x22F740;   // linkdataUS's file table: {first sector, sectors, size, 0} per file
constexpr uint32_t kFiles = 2006;

std::vector<DataMod> g_mods;
std::vector<std::pair<std::string, fs::path>> g_media;   // lower-case path under media\ -> the mod's file (winner first)
bool g_loaded = false;
struct Entry { uint32_t file, sector, sectors, size; };
std::vector<Entry> g_entries;   // the file table entries the mods set (DataModsReapply)

fs::path ModsDir() { return app::ExeDir() / "mods"; }

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

std::set<std::string> Disabled() {
    std::set<std::string> out;
    std::ifstream f(ModsDir() / "disabled.txt");
    for (std::string line; std::getline(f, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line[0] != '#') out.insert(Lower(line));
    }
    return out;
}

void Scan() {
    g_mods.clear();
    std::error_code ec;
    std::set<std::string> off = Disabled();
    for (auto& e : fs::directory_iterator(ModsDir(), ec)) {
        if (!e.is_directory(ec) || !fs::exists(e.path() / "mod.toml", ec)) continue;
        // scripts and patches alone are a code mod (code_mods.cpp); one that brings files too is in both lists
        if (IsCodeMod(e.path()) && !fs::exists(e.path() / "media", ec) && !fs::exists(e.path() / "linkdata", ec) &&
            !fs::exists(e.path() / "textures", ec))
            continue;
        DataMod m;
        m.dir = e.path();
        m.folder = e.path().filename().string();
        try {
            toml::table t = toml::parse_file((e.path() / "mod.toml").string());
            m.name = t["name"].value_or(m.folder);
            m.author = t["author"].value_or(std::string("unknown"));
            m.version = t["version"].value_or(std::string());
            m.description = t["description"].value_or(std::string());
            m.requires_xl = t["requires_xl"].value_or(false);
            m.priority = int(t["priority"].value_or(int64_t(0)));
        } catch (const toml::parse_error& err) {
            LOGW("data mods: %s\\mod.toml: %s (skipped)", m.folder.c_str(), err.description().data());
            continue;
        }
        m.on = !off.count(Lower(m.folder));
        g_mods.push_back(std::move(m));
    }
    // load order: higher priority first (it wins), then the folder name
    std::sort(g_mods.begin(), g_mods.end(), [](const DataMod& a, const DataMod& b) {
        return a.priority != b.priority ? a.priority > b.priority : Lower(a.folder) < Lower(b.folder);
    });
}

// the archive files a mod replaced at the last start (their Z: copies must go even if the mod is off now)
std::set<uint32_t> LastReplaced() {
    std::set<uint32_t> out;
    std::ifstream f(ModsDir() / ".replaced.txt");
    for (uint32_t i; f >> i;) out.insert(i);
    return out;
}

void DropZCopies(const std::set<uint32_t>& files) {
    fs::path z = kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    for (uint32_t i : files) {
        char nm[16];
        std::snprintf(nm, sizeof(nm), "DATA%04u", i);
        std::error_code ec;
        fs::remove(z / nm, ec);
    }
}

}  // namespace

// at image load, after the XL overlay is read (src/game/xl_mode.cpp XlLoaded): the archive files and the media list
void DataModsLoad() {
    if (g_loaded) return;
    g_loaded = true;
    Scan();
    std::set<uint32_t> replaced, done;
    std::set<std::string> media_done;
    std::vector<fs::path> textures;
    bool xl = XlInstalled();
    for (DataMod& m : g_mods) {
        if (!m.on) continue;
        if (m.requires_xl && !xl) {
            LOGW("data mods: %s needs Xtreme Legends installed (skipped)", m.folder.c_str());
            continue;
        }
        m.active = true;
        std::error_code ec;
        // linkdata\<n>.bin
        for (auto& e : fs::directory_iterator(m.dir / "linkdata", ec)) {
            std::string stem = e.path().stem().string();
            char* end = nullptr;
            unsigned long n = std::strtoul(stem.c_str(), &end, 10);
            if (!end || *end || stem.empty() || n >= kFiles || Lower(e.path().extension().string()) != ".bin") {
                LOGW("data mods: %s\\linkdata\\%s: not <file number>.bin (skipped)", m.folder.c_str(),
                     e.path().filename().string().c_str());
                continue;
            }
            if (done.count(uint32_t(n))) continue;   // a mod loaded before (higher priority) has it
            std::ifstream f(e.path(), std::ios::binary);
            std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (d.empty()) continue;
            uint32_t sector = XlArchiveAppend(d);
            uint32_t e0 = kFileTable + 16 * uint32_t(n);
            kernel::W32(e0, sector);
            kernel::W32(e0 + 4, uint32_t((d.size() + 2047) / 2048));
            kernel::W32(e0 + 8, uint32_t(d.size()));
            g_entries.push_back({uint32_t(n), sector, uint32_t((d.size() + 2047) / 2048), uint32_t(d.size())});
            done.insert(uint32_t(n));
            replaced.insert(uint32_t(n));
            m.files++;
        }
        // media\...
        fs::path media = m.dir / "media";
        for (auto it = fs::recursive_directory_iterator(media, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string rel = Lower(fs::relative(it->path(), media, ec).string());
            if (media_done.insert(rel).second) {
                g_media.emplace_back(rel, it->path());
                m.media++;
            }
        }
        if (fs::is_directory(m.dir / "textures", ec)) {
            textures.push_back(m.dir / "textures");
            m.textures = 1;
        }
        LOGI("data mods: %s%s%s (%s): %u archive files, %u media files%s", m.name.c_str(),
             m.version.empty() ? "" : " ", m.version.c_str(), m.folder.c_str(), m.files, m.media,
             m.textures ? ", textures" : "");
    }
    std::set<uint32_t> drop = LastReplaced();
    drop.insert(replaced.begin(), replaced.end());
    DropZCopies(drop);
    {
        std::ofstream f(ModsDir() / ".replaced.txt");
        for (uint32_t i : replaced) f << i << "\n";
    }
    gpu::texturedumper::SetExtraPacks(textures);
    if (!g_mods.empty())
        LOGI("data mods: %zu installed, %zu on", g_mods.size(),
             size_t(std::count_if(g_mods.begin(), g_mods.end(), [](const DataMod& m) { return m.active; })));
}

// after XL content is applied or switched (xl_mode.cpp XlLoaded / XlSet): the mods' file table entries again, so a
// mod's file wins over XL's version of it too (XL's stage files are table entries XL sets; its title screen and the
// like are bytes inside a file, which a mod's whole file replaces anyway)
void DataModsReapply() {
    for (const Entry& e : g_entries) {
        uint32_t a = kFileTable + 16 * e.file;
        kernel::W32(a, e.sector);
        kernel::W32(a + 4, e.sectors);
        kernel::W32(a + 8, e.size);
    }
}

// a file the game opens (src/game/xl_mode.cpp's open filter, ahead of the voices and XL's): an active mod's copy
std::string DataModsOpen(const std::string& xbox) {
    if (g_media.empty()) return {};
    std::string l = Lower(xbox);
    size_t k = l.find("\\media\\");
    if (k == std::string::npos) return {};
    std::string rel = l.substr(k + 7);
    for (const auto& [path, file] : g_media)
        if (path == rel) return file.string();
    return {};
}

// the Mods window's list (src/common/settings_ui.cpp): scanned again when it opens
std::vector<DataMod>& DataMods() {
    if (!g_loaded) Scan();
    return g_mods;
}

// the Mods window's checkbox: mods\disabled.txt, read at the next start
void DataModsSave() {
    std::error_code ec;
    fs::create_directories(ModsDir(), ec);
    std::ofstream f(ModsDir() / "disabled.txt");
    f << "# data mods switched off in the Mods window (F2); read at start\n";
    for (const DataMod& m : g_mods)
        if (!m.on) f << m.folder << "\n";
}

}  // namespace dw3
