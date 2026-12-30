// XL's soldier uniforms (XL content on; research in side-session-notes lady_guard_colours.md). The Xbox's soldier
// textures (linkdataUS 137-152, XFTX: one 256 x 256 8-bit picture, 4 palettes per uniform) are the PS2 game's; XL added
// uniforms for its bodyguard colours (Male 10 -> 18, Nanman Male 2 -> 10, Nanman Female 2 -> 18) and redid the Lady
// Guard's sheet (model 0x2B: 2 -> 16 uniforms, other pixels in its lower-right parts, all palettes new; the mesh is the
// same). tools\xl\make_soldier_tex.py converts XL's tm3 files into xl\runan\soldier_tex.bin; its files are laid past
// the archive's end (XlArchiveAppend, src/game/xl_mode.cpp) and the file table entries point at them while XL mode is
// applied (stock entries back when it is off). The Lady Guard's sheet only with xl_bg_lady_xl (default on): then
// stage Lady Guards wear it too, as in XL, with XL's three stage-row colours (0x174 -> 3, 0x175 / 0x177 -> 8).
// The loader (0x44770) sizes the buffer from the entry's sector count; 0x823C0 builds the palettes from the file's
// count byte, so the bigger files need nothing else. The uniform counts (model table 0x21B138 + model * 0x120 + 0xA,
// read only by src/game/xl_bg_battle.cpp's clamp, never by the game) and the stage rows change only at a battle start
// (hook 0x71965), so a mid-battle switch never gives a unit a colour its loaded texture lacks.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

#include "game/xl_bodyguards.h"
#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool& XlMode();                                            // src/game/xl_mode.cpp
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);
}

namespace {

constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kModelTable = 0x21B138, kModelStride = 0x120, kUniforms = 0xA;
constexpr uint32_t kCharTable = 0x238778;   // 15-byte rows, byte 3 = uniform
constexpr uint32_t kLadyFile = 139;

struct Tex {
    uint32_t file, model, uniforms, size, start = 0;
    uint32_t stock[3] = {};
    int16_t stock_uniforms = 0;
    bool saved = false, served = false, counted = false;
};

struct Row {
    uint32_t row;
    uint8_t xl, stock;
};

std::vector<Tex> g_tex;
Row g_rows[3] = {{0x174, 3, 0}, {0x175, 8, 0}, {0x177, 8, 0}};
bool g_rows_saved = false, g_rows_xl = false;
bool g_lady_setting = true;    // xl_bg_lady_xl
bool g_lady_battle = false;    // the battle's Lady Guards wear XL's sheet (set at the battle start)
std::mutex g_lock;

// the game's Z: copy of a file and its cache flag (flags: the game is set up; at the image load only the copy goes)
void DropCopy(uint32_t id, bool flags = true) {
    if (flags) *static_cast<uint8_t*>(::kernel::HostPtr(kCacheFlags + id)) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", id);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}

uint32_t UniformsAt(uint32_t model) { return kModelTable + model * kModelStride + kUniforms; }

bool Wanted(const Tex& t, bool on) { return on && (t.file != kLadyFile || g_lady_setting); }

}  // namespace

namespace dw3 {

bool& XlBgLadyXl() { return g_lady_setting; }

// the Lady Guards of the battle running wear XL's sheet (src/game/xl_bg_battle.cpp's colour)
bool XlLadyXlBattle() { return g_lady_battle; }

// image loaded (XlLoaded, before the game runs): soldier_tex.bin's files past the archive's end
void XlSoldierTexLoad() {
    std::ifstream f(app::ExeDir() / "xl" / "runan" / "soldier_tex.bin", std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto u32 = [&](size_t o) { return o + 4 <= b.size() ? uint32_t(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | uint32_t(b[o + 3]) << 24) : 0u; };
    if (b.size() < 8 || b[0] != 'X' || b[1] != 'L' || b[2] != 'S' || b[3] != 'T') {
        LOGW("xl: soldier_tex.bin missing, XL's soldier uniforms not served");
        return;
    }
    uint32_t n = u32(4);
    size_t at = (8 + 16 * size_t(n) + 2047) / 2048 * 2048;
    for (uint32_t i = 0; i < n; i++) {
        Tex t{u32(8 + 16 * i), u32(12 + 16 * i), u32(16 + 16 * i), u32(20 + 16 * i)};
        if (t.file >= 2006 || t.model >= 0x39 || at + t.size > b.size()) {
            LOGW("xl: soldier_tex.bin entry %u bad", i);
            g_tex.clear();
            return;
        }
        t.start = XlArchiveAppend(std::vector<uint8_t>(b.begin() + at, b.begin() + at + t.size));
        DropCopy(t.file, false);   // a copy left from a run in the other mode
        at += (t.size + 2047) / 2048 * 2048;
        g_tex.push_back(t);
    }
    LOGI("xl: soldier_tex.bin: %zu textures past the archive's end", g_tex.size());
}

// the file table entries as XL mode and xl_bg_lady_xl ask; at a battle start (battle = true) also the uniform counts
// and the Lady Guards' stage rows
void XlSoldierTexSync(bool battle) {
    std::lock_guard<std::mutex> lock(g_lock);
    bool on = XlMode() || xlbg::System();   // XL content (either mode), or XL's bodyguards in the base game
    for (Tex& t : g_tex) {
        uint32_t e = kFileTable + 16 * t.file;
        if (!t.saved) {
            for (int k = 0; k < 3; k++) t.stock[k] = ::kernel::R32(e + 4 * k);
            t.stock_uniforms = ::kernel::G<int16_t>(UniformsAt(t.model));
            t.saved = true;
        }
        bool want = Wanted(t, on);
        if (want != t.served) {
            uint32_t v[3] = {t.start, (t.size + 2047) / 2048, t.size};
            for (int k = 0; k < 3; k++) ::kernel::W32(e + 4 * k, want ? v[k] : t.stock[k]);
            DropCopy(t.file);
            t.served = want;
        }
        if (battle && want != t.counted) {
            ::kernel::G<int16_t>(UniformsAt(t.model)) = want ? int16_t(t.uniforms) : t.stock_uniforms;
            t.counted = want;
        }
    }
    if (!battle) return;
    bool lady = false;
    for (const Tex& t : g_tex)
        if (t.file == kLadyFile) lady = t.counted;
    if (!g_rows_saved) {
        for (Row& r : g_rows) r.stock = ::kernel::G<uint8_t>(kCharTable + 15 * r.row + 3);
        g_rows_saved = true;
    }
    if (lady != g_rows_xl) {
        for (const Row& r : g_rows) ::kernel::G<uint8_t>(kCharTable + 15 * r.row + 3) = lady ? r.xl : r.stock;
        g_rows_xl = lady;
    }
    if (lady != g_lady_battle) LOGI("xl: Lady Guards wear %s sheet", lady ? "XL's" : "the Xbox's");
    g_lady_battle = lady;
}

}  // namespace dw3

// [[hook]] at 0x71965 (a battle starting, `call 0x409B0`, the preload; the models and textures load later, 0x45F70):
// XL's soldier textures, their uniform counts and the Lady Guards' stage rows as XL mode and xl_bg_lady_xl say now
void Dw3XlSoldierTexBattle(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::xlbg::SquadsAtStart();   // the last word on the squads' sizes
    dw3::XlSoldierTexSync(true);
}
