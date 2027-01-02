// XL's content in Japanese (Options > Settings > Subtitles: Japanese, dword 0x2469D0 = 1), from the player's Japanese XL
// disc (tools/xl/port_japanese_text.py; optional: without its files everything stays as before). The text itself is
// archive data the XL overlay serves with XTREME (src/game/xl_mode.cpp: text_jp.ovl / text_jp_xbe.ovl, in the Japanese
// places of the Xbox's English / Japanese file pairs); this file is the font.
//
// The Xbox draws Japanese from media\KANJI.TM2 (1024 x 640, 4-bit: two 2-bit glyphs a pixel, the even slot in the low
// bits, the odd one in the high bits, read through two palettes; 42 glyph pairs of 24 x 24 a row, 0x7EF20 / 0x7F2D0).
// A character's slot is its index in the sorted table of 2128 Shift-JIS codes at 0x222E60, found by 0x7ED50 (a binary
// search with the count 0x84F hard-coded; 0 when missing). The picture's place (texture table 0x265D58, entry 3:
// 1024 x 640) has room for 2184 slots; XL's Japanese text uses characters the table lacks, so the tool draws them from
// the Japanese disc's font into the free slots 2128 on (kanji_jp.tm2, the Xbox's picture with them) and lists their
// codes (kanji_jp.bin: "XLKJ", u32 first slot, u32 count, the codes sorted). With XL content on, that picture is served
// for media\KANJI.TM2 (src/game/xl_mode.cpp Open) and the search below gives the new codes their slots; every other
// code keeps the Xbox's slot and glyph (the picture's other pixels are the Xbox's). The game loads the font once at
// boot: which picture it has is remembered at the open, so the new slots are given only with this one loaded.
//
// The kana name editor's characters (Moushouden's lists: jp\name_glyphs.bin, the 1715 the Xbox font lacks, glyphs cut
// from Moushouden's own list pictures, the same font) get the picture's free slots as they are first drawn: the glyph
// written into our copy of the picture, which is converted again (0xD8AA0, as the boot's 0x7FE9A) at the next Swap.
// The tall picture's rows 640-767 are only ours if name_us.tm2 (texture table entry 4, converted next at boot with its
// height cut to 512 rows, 0x7FEE6) moves 128 rows up: its place 0x3240 -> 0x3340, still before entry 5 at 0x3740.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
void ZiluanNameCell(uint8_t* file, size_t size);   // src/game/ziluan.cpp: his name into spare cell 335
void SharpNamesLoaded(const uint8_t* file, size_t size);   // src/common/sharp_names.cpp
void HuTaoNameCell(uint8_t* file, size_t size);    // src/game/hutao.cpp: hers into 334
void KafkaNameCell(uint8_t* file, size_t size);    // src/game/kafka.cpp: hers into 333
void RaidenNameCell(uint8_t* file, size_t size);   // src/game/raiden.cpp: hers into 332
void LingQiNameCell(uint8_t* file, size_t size);   // src/game/lingqi.cpp
void DongBaiNameCell(uint8_t* file, size_t size);   // src/game/dongbai.cpp
void GuinaifenNameCell(uint8_t* file, size_t size);   // src/game/guinaifen.cpp

namespace {
constexpr uint32_t kXboxSlots = 2128, kRoom = 26 * 42 * 2;   // the picture's 640 rows: 26 rows of 42 pairs
// (grown to 768 rows when XL's menus in Japanese need more: 32 rows; tools/xl/port_japanese_text.py make_font)
constexpr uint32_t kRoomTall = 32 * 42 * 2;
constexpr uintmax_t kPictureSize = 327872, kPictureTallSize = 327872 + 128 * 1024 / 2;

std::vector<uint32_t> g_codes;            // the added codes, sorted: slot g_first + index
uint32_t g_first = kXboxSlots;
std::filesystem::path g_picture;
std::atomic<bool> g_loaded{false};        // the game's font is kanji_jp.tm2
bool g_tall = false;                      // the picture has 768 rows

// the name editor's glyphs (jp\name_glyphs.bin) and the slots given to them
std::vector<uint32_t> g_more;             // codes, sorted
std::vector<uint8_t> g_more_px;           // 144 bytes each
std::vector<std::pair<uint32_t, uint32_t>> g_given;   // (code, slot), sorted by code
uint32_t g_next_slot = 0;
std::vector<uint8_t> g_pic;               // our copy of kanji_jp.tm2 (the slots' glyphs written in)
uint32_t g_guest = 0;                     // its guest copy for the converter
bool g_dirty = false;
// with 한국어 the Korean pack's font (lang\korean\font.tm2, 640 rows) and its editor's glyphs (lang\korean\xlm\
// name_glyphs.bin: the syllables it lacks, codes past its table's, tools\xl\korean.py Codec.extend): slots from past
// its codes to the picture's room
std::atomic<bool> g_kr{false};
// with 中文 PS2 / 中文 RE a Chinese pack's font (lang\chinese_*\font.tm2, 768 rows): its codes past the table's 2128 in
// font_more.bin (the "XLKJ" format of kanji_jp.bin), given slots 2128 on through g_codes as XL's Japanese additions are
std::atomic<bool> g_pack_font{false};
uint32_t g_room = 0;
std::filesystem::path g_dir;              // xl\runan (XlKanjiLoad's): the Japanese font's state read again after Korean

void ReadGlyphs(const std::filesystem::path& p) {
    g_more.clear();
    g_more_px.clear();
    std::ifstream gf(p, std::ios::binary);
    std::vector<uint8_t> gd((std::istreambuf_iterator<char>(gf)), std::istreambuf_iterator<char>());
    uint32_t m = 0;
    if (gd.size() >= 8 && !std::memcmp(gd.data(), "XLNG", 4)) std::memcpy(&m, gd.data() + 4, 4);
    if (m && gd.size() == 8 + 148ull * m) {
        g_more.resize(m);
        std::memcpy(g_more.data(), gd.data() + 8, 4ull * m);
        g_more_px.assign(gd.begin() + 8 + 4 * m, gd.end());
    }
}

void PutGlyph(uint32_t slot, const uint8_t* g) {
    if (g_pic.size() < 64) return;
    uint32_t hdr = uint32_t(g_pic[16 + 12]) | uint32_t(g_pic[16 + 13]) << 8;
    const uint32_t p = slot >> 1, x0 = (p % 42) * 24, y0 = (p / 42) * 24, sh = (slot & 1) * 2;
    for (uint32_t y = 0; y < 24; y++)
        for (uint32_t x = 0; x < 24; x++) {
            const uint32_t i = y * 24 + x;
            const uint8_t v = (g[i >> 2] >> ((i & 3) * 2)) & 3;
            const size_t at = 16 + hdr + ((y0 + y) * 1024 + x0 + x) / 2;
            if (at >= g_pic.size()) return;
            const uint32_t nib = ((x0 + x) & 1) * 4 + sh;
            g_pic[at] = uint8_t((g_pic[at] & ~(3u << nib)) | (v << nib));
        }
}
}  // namespace

// xl\runan's kanji_jp.bin and kanji_jp.tm2 (src/game/xl_mode.cpp, with the overlay's Japanese text): usable
bool XlKanjiLoad(const std::filesystem::path& dir) {
    g_dir = dir;
    g_given.clear();
    std::ifstream f(dir / "kanji_jp.bin", std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t first = 0, n = 0;
    if (d.size() >= 12) {
        std::memcpy(&first, d.data() + 4, 4);
        std::memcpy(&n, d.data() + 8, 4);
    }
    std::error_code ec;
    g_picture = dir / "kanji_jp.tm2";
    const uintmax_t size = std::filesystem::file_size(g_picture, ec);
    const uint32_t room = size == kPictureTallSize ? kRoomTall : kRoom;
    if (d.size() < 12 || std::memcmp(d.data(), "XLKJ", 4) || first != kXboxSlots || first + n > room ||
        d.size() < 12 + 4ull * n || (size != kPictureSize && size != kPictureTallSize)) {
        LOGW("xl japanese: kanji_jp.bin / kanji_jp.tm2 missing or not this build's: XL's added characters not drawn");
        return false;
    }
    g_codes.resize(n);
    std::memcpy(g_codes.data(), d.data() + 12, 4ull * n);
    if (!std::is_sorted(g_codes.begin(), g_codes.end())) {
        g_codes.clear();
        return false;
    }
    g_first = first;
    g_tall = size == kPictureTallSize;
    g_next_slot = first + n;
    {
        std::ifstream pf(g_picture, std::ios::binary);
        g_pic.assign(std::istreambuf_iterator<char>(pf), std::istreambuf_iterator<char>());
    }
    ReadGlyphs(dir / "jp" / "name_glyphs.bin");
    g_room = g_tall ? kRoomTall : 0;
    LOGI("xl japanese: font with %u added characters (slots %u-%u), %zu more for names as they are used", n, first,
         first + n - 1, g_more.size());
    return true;
}

// the Korean pack's font served for media\KANJI.TM2 (src/game/xl_mode.cpp): its picture, its code table's count (the
// slots past them free) and the Korean editor's glyphs
void XlKanjiServedKorean(const std::filesystem::path& font, const std::filesystem::path& table,
                         const std::filesystem::path& glyphs) {
    g_loaded = false;
    std::ifstream pf(font, std::ios::binary);
    std::vector<uint8_t> pic((std::istreambuf_iterator<char>(pf)), std::istreambuf_iterator<char>());
    std::ifstream tf(table, std::ios::binary);
    std::vector<uint8_t> t((std::istreambuf_iterator<char>(tf)), std::istreambuf_iterator<char>());
    uint32_t used = 0;
    for (size_t i = 0; i + 4 <= t.size(); i += 4) {
        uint32_t c;
        std::memcpy(&c, t.data() + i, 4);
        if (c != 0xFFFFFFFF) used++;
    }
    ReadGlyphs(glyphs);
    g_pack_font = false;
    if (pic.size() != kPictureSize || !used || g_more.empty()) {
        g_kr = false;
        return;
    }
    g_pic = std::move(pic);
    g_given.clear();
    g_next_slot = used;
    g_room = kRoom;
    g_kr = true;
    LOGI("korean: %zu name editor syllables the font lacks, given slots %u-%u as they are used", g_more.size(), used,
         kRoom - 1);
}

// a Chinese pack's font served for media\KANJI.TM2 (src/game/xl_mode.cpp): its picture (640 or 768 rows) and the
// codes past its table (more: "XLKJ", u32 first slot 2128, u32 n, the codes sorted), found by Dw3XlKanjiSlot
void XlKanjiServedPack(const std::filesystem::path& font, const std::filesystem::path& more) {
    g_kr = false;
    g_loaded = false;
    g_pack_font = true;   // (XlKanjiServed reads the Japanese font's state again after it)
    g_codes.clear();
    g_given.clear();
    g_more.clear();
    g_more_px.clear();
    std::ifstream pf(font, std::ios::binary);
    std::vector<uint8_t> pic((std::istreambuf_iterator<char>(pf)), std::istreambuf_iterator<char>());
    std::ifstream mf(more, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
    const bool tall = pic.size() == kPictureTallSize;
    uint32_t first = 0, n = 0;
    if (d.size() >= 12) {
        std::memcpy(&first, d.data() + 4, 4);
        std::memcpy(&n, d.data() + 8, 4);
    }
    const uint32_t room = tall ? kRoomTall : kRoom;
    if ((!tall && pic.size() != kPictureSize) || d.size() < 12 || std::memcmp(d.data(), "XLKJ", 4) ||
        first != kXboxSlots || first + n > room || d.size() < 12 + 4ull * n) {
        if (!d.empty()) LOGW("lang: %s not this font's: only the table's 2128 codes drawn", more.string().c_str());
        return;
    }
    g_codes.resize(n);
    std::memcpy(g_codes.data(), d.data() + 12, 4ull * n);
    if (!std::is_sorted(g_codes.begin(), g_codes.end())) {
        g_codes.clear();
        return;
    }
    g_first = first;
    g_tall = tall;
    g_room = room;
    g_next_slot = first + n;
    g_pic = std::move(pic);
    g_loaded = true;
    if (n) LOGI("lang: font with %u codes past the table (slots %u-%u), %s", n, first, first + n - 1,
                tall ? "768 rows" : "640 rows");
    else LOGI("lang: font with every code in the table, %s", tall ? "768 rows" : "640 rows");
}

// the picture served for media\KANJI.TM2
std::filesystem::path XlKanjiPicture() { return g_picture; }

// the game opened media\KANJI.TM2: ours (merged) or another (after the Korean or a Chinese font: the Japanese font's
// slots and name glyphs as at boot again)
void XlKanjiServed(bool merged) {
    const bool kr = g_kr.exchange(false), pack = g_pack_font.exchange(false);
    if ((kr || pack) && !g_dir.empty()) XlKanjiLoad(g_dir);
    else if (pack) g_codes.clear(), g_loaded = false;
    if (merged != g_loaded.exchange(merged))
        LOGI("xl japanese: font %s", merged ? "with XL's added characters" : "the Xbox's own");
}

}  // namespace dw3

// [[hook]] at 0x7ED50 (on_true "ret"), a character's glyph slot (the Shift-JIS code at [esp + 4]): XL's added codes get
// their slots when the game has the font with them; the rest the Xbox's search
bool Dw3XlKanjiSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    const bool kr = dw3::g_kr;
    if (!kr && (!dw3::g_loaded || dw3::g_codes.empty())) return false;
    uint32_t code = ::kernel::R32(ctx.esp + 4);
    auto it = std::lower_bound(dw3::g_codes.begin(), dw3::g_codes.end(), code);
    if (!kr && it != dw3::g_codes.end() && *it == code) {
        ctx.eax = dw3::g_first + uint32_t(it - dw3::g_codes.begin());
        return true;
    }
    // a name editor character: its slot (given now if it has none: the glyph shows from the next frame)
    auto gv = std::lower_bound(dw3::g_given.begin(), dw3::g_given.end(), std::make_pair(code, 0u));
    if (gv != dw3::g_given.end() && gv->first == code) {
        ctx.eax = gv->second;
        return true;
    }
    auto mo = std::lower_bound(dw3::g_more.begin(), dw3::g_more.end(), code);
    if (mo == dw3::g_more.end() || *mo != code || dw3::g_next_slot >= dw3::g_room) return false;
    const uint32_t slot = dw3::g_next_slot++;
    dw3::PutGlyph(slot, dw3::g_more_px.data() + 144 * size_t(mo - dw3::g_more.begin()));
    dw3::g_given.insert(gv, {code, slot});
    dw3::g_dirty = true;
    ctx.eax = slot;
    return true;
}

namespace dw3 {
// at each Swap (src/game/taller_view.cpp): the font converted again when slots were given glyphs
void XlKanjiFrame(X86Context& ctx) {
    if (!g_dirty || !(g_loaded || g_kr) || g_pic.empty()) return;
    g_dirty = false;
    if (!g_guest) g_guest = mem::AllocSystem(uint32_t(g_pic.size() + 15) & ~15u, 64);
    if (!g_guest) return;
    std::memcpy(::kernel::HostPtr(g_guest), g_pic.data(), g_pic.size());
    ::kernel::CallGuest64(ctx, 0xD8AA0, {g_guest, 0, 0, 3, 0xC0, 1});   // (as 0x7FE9A: entry 3, palette 0xC0)
}
}  // namespace dw3

// [[hook]] at 0x7FEE6, name_us.tm2 about to be converted at boot (its height cut to 512 rows): with the tall font its
// place moves past the font's 768 rows (texture table entry 4: 0x3240 -> 0x3340)
void Dw3XlNameUsPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    // (esi: the file as read; Ziluan's name into its spare cell 335, src/game/ziluan.cpp)
    dw3::HuTaoNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::KafkaNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::RaidenNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::LingQiNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::DongBaiNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::GuinaifenNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::ZiluanNameCell(static_cast<uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2);
    dw3::SharpNamesLoaded(static_cast<const uint8_t*>(::kernel::HostPtr(ctx.esi)), 0x40 + 1024 * 640 / 2 + 2 * 16 * 4);
    if (dw3::g_loaded && dw3::g_tall && ::kernel::R16(0x265D78) == 0x3240) {
        ::kernel::W16(0x265D78, 0x3340);
        LOGI("xl japanese: name_us.tm2 at texture place 0x3340 (past the font's 768 rows)");
    }
}
