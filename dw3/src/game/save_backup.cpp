// The player's save copied before a code mod is turned on for the first time (src/game/code_mods.cpp).
#include <ctime>
#include <filesystem>
#include <string>

#include "app/app.h"
#include "core/log.h"
#include "game/code_mods.h"

namespace dw3 {
namespace {
std::string g_backup, g_error;   // this session's backup folder; why there is none

// the save copied before the first change of a session: the game's save folder and xl_items.bin, into save_backup\ beside
// the exe. No backup, no change.
bool Backup() {
    if (!g_backup.empty()) return true;
    namespace fs = std::filesystem;
    const fs::path exe = app::ExeDir();
    const fs::path hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : std::string("hdd");
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    char name[32];
    std::strftime(name, sizeof(name), "%Y-%m-%d_%H%M%S", &tm);
    const fs::path to = exe / "save_backup" / name, save = exe / hdd / "E" / "UDATA";
    std::error_code ec;
    fs::create_directories(to, ec);
    if (!ec && fs::exists(save)) {
        fs::create_directories(to / hdd / "E", ec);
        if (!ec) fs::copy(save, to / hdd / "E" / "UDATA", fs::copy_options::recursive, ec);
    }
    if (!ec && fs::exists(exe / "xl_items.bin")) fs::copy_file(exe / "xl_items.bin", to / "xl_items.bin", ec);
    if (ec) {
        g_error = "The save could not be backed up (" + ec.message() + "), so nothing was changed.";
        LOGW("save backup: no backup: %s", ec.message().c_str());
        return false;
    }
    g_error.clear();
    g_backup = std::string("save_backup\\") + name;
    LOGI("save backup: the save backed up to %s", g_backup.c_str());
    return true;
}

}  // namespace

bool SaveBackup(std::string& error) {
    const bool ok = Backup();
    error = ok ? std::string() : g_error;
    return ok;
}
}  // namespace dw3
