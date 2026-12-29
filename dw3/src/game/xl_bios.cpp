// Officer biographies with XL's real typo fixes, in both modes (user, 2026-11-07; tools\xl\make_bios.py). The Database
// reads the biographies from linkdataUS file 1278 (0x4FE); xl\runan\bios.bin is that file with six of XL's 14 changes
// (XL's own slips left out). Its bytes are laid past the archive's end (XlArchiveAppend, served in either mode) and the
// file table entry points at them, set again after every XL mode switch (the switch may write the entry back).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
}

namespace {
constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330, kFile = 0x4FE;
uint32_t g_start = 0, g_size = 0;   // the fixed file past the archive's end (sector, bytes); 0: not served

// the game's Z: copy of the file and its cache flag (flags: the game is set up)
void DropCopy(bool flags) {
    if (flags) *static_cast<uint8_t*>(::kernel::HostPtr(kCacheFlags + kFile)) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", kFile);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}
}  // namespace

namespace dw3 {
bool GermanActive();   // src/game/lang_german.cpp
uint32_t ServedPack();  // ... 3: the Japanese pack, its own biographies

// image loaded (XlLoaded, before the game runs): the fixed biographies past the archive's end
void XlBiosLoad() {
    // (a PAL pack active, src/game/lang_german.cpp: the pack's biographies, its file 1278: XlBiosSync leaves its
    // row; the fixes appended either way, the Options' LANGUAGE row can switch to English)
    std::ifstream f(app::ExeDir() / "xl" / "runan" / "bios.bin", std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (b.size() < 8) {
        LOGW("xl: bios.bin missing, the officer biographies stay as the Xbox has them");
        return;
    }
    g_size = uint32_t(b.size());
    g_start = XlArchiveAppend(b);
    DropCopy(false);
    LOGI("xl: bios.bin: the officer biographies with XL's fixes (%u bytes)", g_size);
}

// the file table entry at the fixed file (after the image load and every XL mode switch)
void XlBiosSync() {
    if (!g_start || GermanActive() || ServedPack() >= 3) return;
    uint32_t e = kFileTable + 16 * kFile;
    if (::kernel::R32(e) == g_start && ::kernel::R32(e + 8) == g_size) return;
    ::kernel::W32(e, g_start);
    ::kernel::W32(e + 4, (g_size + 2047) / 2048);
    ::kernel::W32(e + 8, g_size);
    DropCopy(true);
}

}  // namespace dw3
