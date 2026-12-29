// XL's battle notices (F1 "Battle notices: XL's wording", xl_notices in settings.toml, on by default; XL content on
// only). The generic notices ("%s has begun battle with %s!", "Enemy reinforcements have appeared!", the bodyguards'
// and officers' parting lines ...) are a table in the program: the Xbox's English at 0x265A60 (38 lines; its Japanese
// follow, used with Japanese subtitles: 0xD60E0 picks by [0x2469D0]), XL's at SLUS 0x288EE0 (33 lines, the same order,
// the Xbox's rows 23-27 twice). XL's translators worded them their own way (single "!" for the Xbox's "!!", "Bodyguard
// has retreated!" for "Bodyguard has died in battle!", Guan Yu's and the Xiahous' lines ...). With the setting on, the
// Xbox's English rows point at XL's lines (xl\runan\notices.bin, tools\xl\make_notices.py from the player's disc).
//
// The same setting gives Novice XL's "A treasure chest has appeared!" in place of the rare item's notice (XL 0x227D10;
// src/game/xl_novice.cpp): XL's US release never showed it, its check text matching none of the stage files' wordings,
// while the Japanese one matches all 34 (notes/xl_novice.md).
//
// With XL's Japanese text (tools/xl/port_japanese_text.py, from the player's Japanese XL disc) the Xbox's Japanese rows
// get XL's Japanese lines as well (notices_jp.bin, the same layout; an empty line keeps the Xbox's row: XL's bodyguard
// line names the bodyguard, the Xbox's row is given no name), and Novice's treasure chest line has its Japanese.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
bool& XlMode();
bool XlJapaneseText();   // src/game/xl_mode.cpp
bool GermanActive();     // src/game/lang_german.cpp
std::filesystem::path GermanDir();
uint32_t ServedPack();             // ... 4: the Japanese slot's pack's menus (한국어, 中文)
std::filesystem::path XlKrDir();   // ... that pack's menus folder (lang\<pack>\xlm), or empty
}

namespace {
constexpr uint32_t kTable = 0x265A60, kRows = 38, kXlLines = 33, kTreasure = 33;
// the Xbox's row -> XL's line
constexpr uint8_t kXlOf[kRows] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                  19, 20, 21, 22, 23, 24, 25, 26, 27, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};

bool g_setting = true;
struct State {
    bool tried = false, ok = false;
    uint32_t line[kXlLines + 1] = {};   // guest addresses of XL's lines
    uint32_t stock[kRows] = {};
    bool applied = false;
    bool jp = false;                    // notices_jp.bin read: XL's Japanese lines (0: keep the Xbox's row)
    uint32_t line_jp[kXlLines + 1] = {};
    uint32_t stock_jp[kRows] = {};
} g;

// an "XLNT" file into guest memory: its lines' addresses (an empty line 0 when skip_empty); name in xl\runan, or a
// path of its own
bool ReadLines(const std::filesystem::path& name, uint32_t* line, bool skip_empty) {
    std::ifstream f(name.is_absolute() ? name : app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t n = 0;
    if (d.size() >= 8) std::memcpy(&n, d.data() + 4, 4);
    if (d.size() < 8 || std::memcmp(d.data(), "XLNT", 4) || n < kXlLines + 1 || 8 + 4 * n > d.size()) return false;
    for (uint32_t i = 0; i <= kXlLines; i++) {
        uint32_t o = 0;
        std::memcpy(&o, d.data() + 8 + 4 * i, 4);
        if (o >= d.size()) return false;
    }
    uint32_t a = mem::AllocSystem(uint32_t(d.size() + 15) & ~15u, 16);
    if (!a) return false;
    std::memcpy(::kernel::HostPtr(a), d.data(), d.size());
    for (uint32_t i = 0; i <= kXlLines; i++) {
        uint32_t o = 0;
        std::memcpy(&o, d.data() + 8 + 4 * i, 4);
        line[i] = skip_empty && d[o] == 0 ? 0 : a + o;
    }
    return true;
}

bool Load() {
    if (g.tried) return g.ok;
    g.tried = true;
    // German active (src/game/lang_german.cpp): the German pack's lines (the German XL disc's) in the English rows
    if (dw3::GermanActive() && ReadLines(dw3::GermanDir() / "notices.bin", g.line, false)) {
        LOGI("xl notices: XL's German lines (lang\\german\\notices.bin)");
    } else if (!ReadLines("notices.bin", g.line, false)) {
        LOGW("xl notices: xl\\runan\\notices.bin missing or old (tools\\xl\\make_notices.py): the Xbox's wording stays");
        return false;
    }
    g.ok = true;
    // a slot pack in the Japanese slot (한국어, 中文): its menus' own XL lines (lang\<pack>\xlm\notices_jp.bin: tools\xl\
    // tw_base.py), else the Xbox's rows as its pack has them (never the Japanese pack's Shift-JIS: in its font they
    // drew other characters, 袁術軍消滅 as 袁術柯會, the user 2 Dec)
    if (dw3::ServedPack() == 4) {
        const std::filesystem::path d = dw3::XlKrDir();
        g.jp = !d.empty() && std::filesystem::exists(d / "notices_jp.bin") && ReadLines(d / "notices_jp.bin", g.line_jp, true);
        LOGI("xl notices: the slot pack's XL lines %s", g.jp ? "read" : "missing: its own rows stay");
    } else if (dw3::XlJapaneseText()) {
        g.jp = ReadLines("notices_jp.bin", g.line_jp, true);
        LOGI("xl notices: XL's Japanese lines %s", g.jp ? "read" : "missing (notices_jp.bin): the Xbox's Japanese stays");
    }
    return true;
}
}  // namespace

namespace dw3 {
bool& XlNoticesSetting() { return g_setting; }
bool XlNoticesOn() { return g_setting && XlMode() && Load(); }

// the Xbox's English rows to XL's lines or back (at each battle's setup, src/game/xl_novice.cpp)
void XlNoticesApply() {
    static uint32_t seen = 0;
    if (PackChanged(seen)) {   // (a pack switched: the Xbox's rows back, the lines read again)
        if (g.applied) {
            const uint32_t jp = kTable + 4 * kRows;
            for (uint32_t r = 0; r < kRows; r++)
                ::kernel::W32(kTable + 4 * r, g.stock[r]), ::kernel::W32(jp + 4 * r, g.stock_jp[r]);
            g.applied = false;
        }
        g.tried = false;
    }
    bool want = XlNoticesOn();
    if (want == g.applied) return;
    // the Japanese rows follow the English ones (0xD60E0 picks by Subtitles, [0x2469D0])
    const uint32_t jp_table = kTable + 4 * kRows;
    if (want) {
        for (uint32_t r = 0; r < kRows; r++) {
            g.stock[r] = ::kernel::R32(kTable + 4 * r);
            ::kernel::W32(kTable + 4 * r, g.line[kXlOf[r]]);
            g.stock_jp[r] = ::kernel::R32(jp_table + 4 * r);
            if (g.jp && g.line_jp[kXlOf[r]]) ::kernel::W32(jp_table + 4 * r, g.line_jp[kXlOf[r]]);
        }
    } else {
        for (uint32_t r = 0; r < kRows; r++) {
            ::kernel::W32(kTable + 4 * r, g.stock[r]);
            ::kernel::W32(jp_table + 4 * r, g.stock_jp[r]);
        }
    }
    g.applied = want;
    LOGI("xl notices: %s wording", want ? "XL's" : "the Xbox's");
}

// XL's "A treasure chest has appeared!" (guest address), 0 with the setting off
uint32_t XlNoticesTreasure() { return XlNoticesOn() ? g.line[kTreasure] : 0; }
// its Japanese line (with XL's Japanese text), 0 without
uint32_t XlNoticesTreasureJp() { return XlNoticesOn() && g.jp ? g.line_jp[kTreasure] : 0; }
}  // namespace dw3
