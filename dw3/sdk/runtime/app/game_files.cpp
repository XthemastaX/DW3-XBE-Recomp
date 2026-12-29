// The game in assets: its files, or a disc image (.iso) with this executable's xbe on it. The xbe must be the one
// this executable was recompiled from; another release's would run its own data under this code.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <fstream>

#include "app/app.h"
#include "core/log.h"
#include "image_code.h"
#include "image_symbols.h"
#include "kernel/crypto.h"
#include "kernel/disc.h"
#include "xbe/xbe.h"

extern const char kImageSha1[];  // the xbe recompiled into this executable, written by CMake

namespace app {

namespace {

namespace fs = std::filesystem;

// assets beside the exe or in any folder above it (the build output)
fs::path FindAssets() {
    auto dir = ExeDir();
    std::error_code ec;
    for (int i = 0; i < 6; i++) {
        if (fs::is_directory(dir / "assets", ec)) return dir / "assets";
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}

bool ReadHostFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

// the xbe's code is the code recompiled into this executable: the bytes xbe_recomp decoded as instructions hash the
// same (image_code.h). Its data may differ, such as a roster edited in the xbe: the game reads that at run time.
bool CodeMatches(const std::vector<uint8_t>& data) {
    xbe::Image img;
    std::string error;
    if (!img.Parse(data, error)) return false;
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint8_t b) { h = (h ^ b) * 1099511628211ull; };
    auto mix32 = [&mix](uint32_t v) {
        for (int i = 0; i < 4; i++) mix(uint8_t(v >> (8 * i)));
    };
    for (const auto& run : kImageCodeRuns) {
        mix32(run[0]);
        mix32(run[1]);
        for (uint32_t va = run[0]; va < run[0] + run[1]; va++) {
            int64_t o = img.Offset(va);
            mix(o >= 0 && size_t(o) < img.file.size() ? img.file[size_t(o)] : 0);
        }
    }
    return h == kImageCodeHash;
}

// assets\xbe_source.txt: a path to the xbe to run, read at each start (a modding folder's live default.xbe, kept up to
// date by its own tools), as long as its code is this build's; assets\default.xbe stays the copy the build was made from
fs::path XbeSource(const fs::path& assets) {
    std::ifstream f(assets / "xbe_source.txt");
    std::string line;
    if (!f || !std::getline(f, line)) return {};
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);  // a UTF-8 byte order mark from Notepad or PowerShell
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '"')) line.pop_back();
    while (!line.empty() && (line.front() == ' ' || line.front() == '"')) line.erase(line.begin());
    if (line.empty()) return {};
    return fs::u8path(line);
}

// compiler\config\accepted_xbe.txt: more releases this build can run (a SHA-1 a line, '#' comments). A game whose
// own xbe patches are optional (DW3: XL's table patches, made only with the XL disc) lists the unpatched xbe here;
// the first start compiles the game code from whichever xbe the player has (game_code.cpp)
bool Accepted(const std::string& sha) {
    std::ifstream f(ExeDir() / "compiler" / "config" / "accepted_xbe.txt");
    for (std::string line; std::getline(f, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line[0] != '#' && line.substr(0, 40) == sha) return true;
    }
    return false;
}

}  // namespace

std::string Sha1(const std::vector<uint8_t>& data) {
    alignas(8) uint8_t ctx[128];
    uint8_t digest[20];
    crypto::ShaInit(ctx);
    crypto::ShaUpdate(ctx, data.data(), data.size());
    crypto::ShaFinal(ctx, digest);
    std::string hex;
    for (uint8_t b : digest) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

bool FindGame(GameFiles& game) {
    fs::path assets = FindAssets();
    std::vector<fs::path> isos;
    std::error_code ec;
    if (!assets.empty())
        for (auto& e : fs::directory_iterator(assets, ec)) {
            std::wstring ext = e.path().extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (ext == L".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
        }
    std::sort(isos.begin(), isos.end());

    // the first copy with this xbe wins, the extracted files before any image; another release is kept to offer
    GameFiles other;
    std::unique_ptr<kernel::Disc> other_disc;
    fs::path other_name;
    auto consider = [&](const fs::path& name, std::vector<uint8_t> xbe, std::unique_ptr<kernel::Disc> disc) {
        std::string sha = Sha1(xbe);
        bool same = sha == kImageSha1, code = same || CodeMatches(xbe), listed = !code && Accepted(sha);
        bool match = same || code || listed;
        LOGR("Game: %s in %s, sha1 %s%s", IMAGE_XBE, name.string().c_str(), sha.c_str(),
             same    ? ""
             : code  ? ", same code as this build, edited data (roster, tables)"
             : listed ? ", a release this build accepts (compiler\\config\\accepted_xbe.txt)"
                      : ", another release (or its code changed: rebuild)");
        if (match) {
            game = {assets, std::move(xbe)};
            kernel::MountDisc(std::move(disc));
            return true;
        }
        if (other_name.empty()) {
            other = {assets, std::move(xbe)};
            other_disc = std::move(disc);
            other_name = name;
        }
        return false;
    };

    std::vector<uint8_t> xbe;
    // the live xbe named by xbe_source.txt first; game files still come from assets (the D: folder)
    // (a bad xbe_source.txt never stops the start: anything thrown falls through to assets\default.xbe)
    if (!assets.empty()) try {
        fs::path src = XbeSource(assets);
        if (!src.empty()) {
            std::u8string u8 = src.u8string();
            std::string name(u8.begin(), u8.end());
            if (ReadHostFile(src, xbe)) {
                std::string sha = Sha1(xbe);
                if (sha == kImageSha1 || CodeMatches(xbe) || Accepted(sha)) {
                    LOGR("Game: %s from %s (xbe_source.txt), sha1 %s%s", IMAGE_XBE, name.c_str(), sha.c_str(),
                         sha == kImageSha1 ? "" : ", same code as this build, edited data (roster, tables)");
                    game = {assets, std::move(xbe)};
                    return true;
                }
                LOGR("Game: %s (xbe_source.txt) has code this build wasn't made from (rebuild to use it), so the "
                     "build's own assets\\%s runs instead", name.c_str(), IMAGE_XBE);
            } else {
                LOGR("Game: can't read %s (xbe_source.txt), so assets\\%s runs instead", name.c_str(), IMAGE_XBE);
            }
        }
    } catch (const std::exception& e) {
        LOGR("Game: xbe_source.txt skipped (%s)", e.what());
    }
    xbe.clear();
    if (!assets.empty() && ReadHostFile(assets / IMAGE_XBE, xbe) && consider(assets, std::move(xbe), nullptr)) return true;
    for (const fs::path& iso : isos) {
        auto disc = std::make_unique<kernel::Disc>();
        std::string error;
        if (!disc->Open(iso, error)) {
            LOGW("game: %s: %s", iso.string().c_str(), error.c_str());
            continue;
        }
        if (!disc->Load(IMAGE_XBE, xbe)) {
            LOGW("game: %s has no %s", iso.string().c_str(), IMAGE_XBE);
            continue;
        }
        if (consider(iso, std::move(xbe), std::move(disc))) return true;
    }

    if (other_name.empty()) {
        MessageBoxW(nullptr, kGame.missing, kGame.short_title, MB_ICONERROR);
        return false;
    }
    std::wstring text = other_name.filename().wstring() +
                        L" is a different release of the game than this build was made from, and will most likely "
                        L"crash.\n\nStart it anyway?";
    if (MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return false;
    game = std::move(other);
    kernel::MountDisc(std::move(other_disc));
    return true;
}

}  // namespace app
