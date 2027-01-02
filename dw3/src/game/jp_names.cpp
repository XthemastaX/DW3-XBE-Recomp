// The battle's names in Japanese (the LANGUAGE row's 日本語): the target panel's leader with 軍団 after the name, as
// Shin Sangoku Musou 2 writes it.
//
// The US program draws names from media\name_us.tm2 (1024 x 640, 4-bit; 128 x 24 cells, 8 a row, two names a cell in
// 2 bits each: name n in cell n / 2, layer n & 1), which the Japanese pack serves with every name in kanji
// (tools\xl\jp_name_pictures.py). The target panel's line of the unit's leader (0x58450: the name number at
// [panel + 0x2228]) draws the same cell as every other place, where the Japanese program writes the name and 軍団 after
// it. lang\japanese\name_leaders.bin holds each name with 軍団 as a cell; the picture has spare cells (the boot
// converts it 512 rows high, 0x7FEE6: the names take rows 0-15, Unit Info's side headers 16-17, cells 288-335 are
// free), so a leader the panel shows is written into one (the one shown longest ago when all are taken), the picture
// is converted again at the next Swap with the boot's arguments (0xD8AA0(file, 0, 0, 4, 0xD0, 1)), and from then the
// panel's line draws that cell. Until it is converted the line keeps the plain name.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t ServedPack();                               // lang_german.cpp: 3 with 日本語
std::filesystem::path LangPackDir(uint32_t which);   // lang\<pack>
std::filesystem::path XlKrDir();                     // lang\korean\xlm (the Korean menus), or empty
const char* GermanFormat(const char* en);
void ZiluanNameCell(uint8_t* file, size_t size);    // ziluan.cpp: his name into spare cell 335
void HuTaoNameCell(uint8_t* file, size_t size);     // hutao.cpp: the same for Zhao Yun's Hu Tao costume, cell 334
uint32_t HuTaoNameNumber(uint32_t n);
bool HuTaoNameActive();
uint32_t HuTaoUnitName(uint32_t unit, uint32_t n);    // ... a unit's own (a mirror match too)
uint32_t ZiluanUnitName(uint32_t unit, uint32_t n);
void KafkaNameCell(uint8_t* file, size_t size);     // kafka.cpp: the same for Zhen Ji's Kafka costume, cell 333
uint32_t KafkaNameNumber(uint32_t n);
bool KafkaNameActive();
uint32_t KafkaUnitName(uint32_t unit, uint32_t n);
void RaidenNameCell(uint8_t* file, size_t size);    // raiden.cpp: the same for Guan Yu's Raiden Shogun costume, cell 332
uint32_t RaidenNameNumber(uint32_t n);
bool RaidenNameActive();
uint32_t RaidenUnitName(uint32_t unit, uint32_t n);
void LingQiNameCell(uint8_t* file, size_t size);    // lingqi.cpp: the same for Lu Bu's Lu Ling Qi costume, cell 331
uint32_t LingQiNameNumber(uint32_t n);
bool LingQiNameActive();
uint32_t LingQiUnitName(uint32_t unit, uint32_t n);
void DongBaiNameCell(uint8_t* file, size_t size);    // dongbai.cpp: the same for Dong Zhuo's Dong Bai costumes, cell 330
uint32_t DongBaiNameNumber(uint32_t n);
bool DongBaiNameActive();
uint32_t DongBaiUnitName(uint32_t unit, uint32_t n);
void GuinaifenNameCell(uint8_t* file, size_t size);    // guinaifen.cpp: the same for Ma Chao's costume, cell 329
uint32_t GuinaifenNameNumber(uint32_t n);
bool GuinaifenNameActive();
uint32_t GuinaifenUnitName(uint32_t unit, uint32_t n);
uint32_t CostumeMirrorPlayerUnit();                    // wo2_nuwa.cpp: a mirror match's costume player's unit
bool GuardFree();                                    // guard_versus.cpp: Versus Mode, everyone for themselves
bool GuardPartner(uint32_t unit);                    // ... a Warrior of a player there
uint32_t GuardRow(uint32_t unit);                    // guard_npc.cpp: a Warrior bodyguard's row in the characters' table
uint32_t ZiluanNameNumber(uint32_t n);               // ... Cao Cao's name number in his costume's battle: 335
bool ZiluanNameActive();            // lang_german.cpp: the pack's line for a port line, else en
uint32_t SlotPack();                                 // lang_korean.cpp: the Japanese slot's pack (1 Korean, 2-3 中文)
bool KrLayout();                                     // lang_german.cpp: 한국어's menus (the Korean program's places)

namespace {
constexpr uint32_t kConvertHud = 0xD8AA0;
constexpr uint32_t kNames = 256, kCellW = 128, kCellH = 24, kWidth = 1024, kHeight = 640, kConverted = 512;
constexpr uint32_t kFirst = 288, kSlots = 41;   // the spare cells' name numbers (rows 18-20; 329-335: the Ma Chao costume's, Dong Bai's, Lu Ling Qi's, Raiden's, Kafka's, Hu Tao's
                                                // and Ziluan's names, hutao.cpp, ziluan.cpp)
constexpr uint32_t kPersonCell = 287;            // a fixed cell: 人 (jp_name_pictures.py PERSON_CELL, row 17)
constexpr uint32_t kPixels = 0x40;              // the TIM2's pixels (file header 16, picture header 48)
constexpr uint32_t kFileSize = kPixels + kWidth * kHeight / 2 + 128;   // (+ the two 16-colour palettes)

struct Slot {
    int key = -1;       // what it holds: a name number (with 軍団), + kReadingKey for a name's reading
    bool live = false;  // converted: the texture has it
    uint32_t used = 0;  // when it was last shown
};
constexpr int kReadingKey = 0x1000;
constexpr int kSmallKey = 0x2000;   // + a name number: the name at 20 x 20 (name_small.bin)

std::mutex g_lock;
bool g_read = false, g_ok = false;
std::vector<uint8_t> g_leaders;   // kNames cells of kCellW x kCellH levels
std::vector<uint8_t> g_readings;  // ... each name's reading (name_readings.bin; empty: none)
std::vector<uint8_t> g_small;     // ... each name at 20 x 20 (name_small.bin; empty: none)
std::vector<uint8_t> g_file;      // the served picture, with the leaders written in
Slot g_slot[kSlots];
uint32_t g_tick = 0, g_buffer = 0;
uint32_t g_reading_list = 0, g_reading_at = 0;   // (readings' lists for the frame, one after another: a
                                                 // screen kicks per slot; jp_names.cpp ReadingKick)
bool g_dirty = false;

bool Read() {
    // (한국어: the Korean menus' cells, lang\korean\xlm: tools\xl\kr_base.py names_picture; read again on a switch)
    static uint32_t read_for = 0;
    const uint32_t pack = ServedPack() == 4 ? 4 + SlotPack() : 3;   // (each slot pack's menus their own cells)
    if (g_read && read_for == pack) return g_ok;
    if (g_read) {
        g_ok = false;
        g_leaders.clear(), g_readings.clear(), g_small.clear(), g_file.clear();
        for (Slot& s : g_slot) s = {};
    }
    g_read = true;
    read_for = pack;
    const std::filesystem::path dir = pack >= 4 ? XlKrDir() : LangPackDir(3);
    std::ifstream f(dir / "name_leaders.bin", std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::ifstream p(dir / "name_us.tm2", std::ios::binary);
    g_file.assign(std::istreambuf_iterator<char>(p), std::istreambuf_iterator<char>());
    uint32_t h[3] = {};
    if (d.size() >= 16) std::memcpy(h, d.data() + 4, 12);
    if (d.size() < 16 || std::memcmp(d.data(), "JPLD", 4) || h[0] != kNames || h[1] != kCellW || h[2] != kCellH ||
        d.size() < 16 + size_t(kNames) * kCellW * kCellH || g_file.size() != kFileSize) {
        LOGW("japanese: name_leaders.bin / name_us.tm2 missing or not as expected: leaders shown without 軍団");
        return false;
    }
    g_leaders.assign(d.begin() + 16, d.begin() + 16 + size_t(kNames) * kCellW * kCellH);
    HuTaoNameCell(g_file.data(), g_file.size());
    KafkaNameCell(g_file.data(), g_file.size());
    RaidenNameCell(g_file.data(), g_file.size());
    LingQiNameCell(g_file.data(), g_file.size());
    DongBaiNameCell(g_file.data(), g_file.size());
    GuinaifenNameCell(g_file.data(), g_file.size());
    ZiluanNameCell(g_file.data(), g_file.size());   // (converted again from this copy: his cell kept)
    std::ifstream r(dir / "name_readings.bin", std::ios::binary);
    std::vector<uint8_t> e((std::istreambuf_iterator<char>(r)), std::istreambuf_iterator<char>());
    if (e.size() >= 16 + size_t(kNames) * kCellW * kCellH && !std::memcmp(e.data(), "JPRC", 4))
        g_readings.assign(e.begin() + 16, e.begin() + 16 + size_t(kNames) * kCellW * kCellH);
    std::ifstream sm(dir / "name_small.bin", std::ios::binary);
    std::vector<uint8_t> m((std::istreambuf_iterator<char>(sm)), std::istreambuf_iterator<char>());
    if (m.size() >= 16 + size_t(kNames) * kCellW * kCellH && !std::memcmp(m.data(), "JPSM", 4))
        g_small.assign(m.begin() + 16, m.begin() + 16 + size_t(kNames) * kCellW * kCellH);
    g_ok = true;
    return true;
}

// a key's cell (a name with 軍団, or its reading) into spare cell s of the picture
void Write(uint32_t s, int key) {
    const uint32_t c = (kFirst + s) / 2, layer = (kFirst + s) & 1;
    const uint32_t cx = (c % (kWidth / kCellW)) * kCellW, cy = (c / (kWidth / kCellW)) * kCellH;
    const std::vector<uint8_t>& from = key >= kSmallKey ? g_small : key >= kReadingKey ? g_readings : g_leaders;
    const uint8_t* src = from.data() + size_t(key & 0xFF) * kCellW * kCellH;
    for (uint32_t y = 0; y < kCellH; y++)
        for (uint32_t x = 0; x < kCellW; x++) {
            const uint32_t px = cx + x, py = cy + y;
            uint8_t& b = g_file[kPixels + (py * kWidth + px) / 2];
            const uint32_t shift = (px & 1) * 4 + layer * 2;
            b = uint8_t((b & ~(3u << shift)) | ((src[y * kCellW + x] & 3u) << shift));
        }
}
// the spare cell holding a key, when the texture has it (-1: not yet: it is written and converted at the next Swap,
// in the cell shown longest ago when all are taken); g_lock held
int Cell(int key) {
    g_tick++;
    uint32_t oldest = 0;
    for (uint32_t s = 0; s < kSlots; s++) {
        if (g_slot[s].key == key) {
            g_slot[s].used = g_tick;
            return g_slot[s].live ? int(kFirst + s) : -1;
        }
        if (g_slot[s].used < g_slot[oldest].used) oldest = s;
    }
    g_slot[oldest] = {key, false, g_tick};
    Write(oldest, key);
    g_dirty = true;
    return -1;
}
}  // namespace

// each Swap (src/game/taller_view.cpp): the picture converted again when a leader was written in
void JpNamesFrame(X86Context& ctx) {
    g_reading_at = 0;   // (the frame's reading lists drawn: the ring from its start again)
    uint32_t buffer;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_dirty || !g_ok) return;
        if (!g_buffer) g_buffer = mem::AllocSystem((kFileSize + 63) & ~63u, 64);
        if (!g_buffer) return;
        std::memcpy(::kernel::HostPtr(g_buffer), g_file.data(), g_file.size());
        const uint16_t rows = kConverted;   // (as the boot: 0x7FEE6)
        std::memcpy(static_cast<uint8_t*>(::kernel::HostPtr(g_buffer)) + 0x26, &rows, 2);
        for (Slot& s : g_slot)
            if (s.key >= 0) s.live = true;
        g_dirty = false;
        buffer = g_buffer;
    }
    ::kernel::CallGuest(ctx, kConvertHud, {buffer, 0, 0, 4, 0xD0, 1});
}

}  // namespace dw3

// ---- names drawn at the Japanese program's sizes ----
// The picture's kanji are the font's own 24 x 24 glyphs (tools\xl\jp_name_pictures.py, from a cell's left + 1). The
// US program draws a cell's 128 x 24 (Unit Info's side headers 94 x 24) into the rectangle each caller gives
// (0x7FC20(kind, number, _, x, y, z, width, height ...) -> 0xC92C0: the screen rectangle and the picture's apart):
// 1:1 for the names over the units and the target panel's unit (24 x 24, as the Japanese program's: 0x88950 there, a
// glyph a quad), squeezed into 96 x 24 for Unit Info's lists and leader and 96 x 20 for its officers. The Japanese
// program writes those as text: Unit Info's lists 20 x 20 kanji centered in their column, the leader 24 x 24, the
// officers under it 20 x 20, the side headers 22 x 22 centered. With 日本語 these rectangles are made so: the cell
// scaled to the kanji's size, centered where the Japanese program centers.
namespace dw3 {
namespace {
constexpr float kNameKanji = 24.0f;
constexpr int kSideChars[21] = {3, 3, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2};   // (jp_name_pictures SIDES)
int NameChars(uint32_t n) {   // a name's kanji (the name table's Shift-JIS half, 0x237568 + 0x400)
    const uint32_t p = ::kernel::R32(0x237568 + 4 * (n + 256));
    int bytes = 0;
    while (p && bytes < 32 && (::kernel::R32(p + uint32_t(bytes)) & 0xFF)) bytes++;
    return bytes / 2;
}
// a 0x7FC20 call (at its call: [esp] kind, + 4 number, + 0xC x, + 0x10 y, + 0x18 width, + 0x1C height)
void Scale(X86Context& ctx, float px, int column, int cell_w, int chars) {
    const float s = px / kNameKanji;
    const int w = int(cell_w * s + 0.5f), h = int(24 * s + 0.5f);
    int x = int(::kernel::R32(ctx.esp + 0xC)), y = int(::kernel::R32(ctx.esp + 0x10));
    const int was_h = int(::kernel::R32(ctx.esp + 0x1C));
    if (column > 0 && chars > 0) x += column / 2 - int(chars * px / 2) - int(s + 0.5f);
    y += (was_h - h) / 2;
    ::kernel::W32(ctx.esp + 0xC, uint32_t(x)), ::kernel::W32(ctx.esp + 0x10, uint32_t(y));
    ::kernel::W32(ctx.esp + 0x18, uint32_t(w)), ::kernel::W32(ctx.esp + 0x1C, uint32_t(h));
}
// a 0x7FC20 call's name drawn 20 x 20 from its own cell (name_small.bin), 1:1: its glyphs' left at x, top at y
// (false: not in the texture yet, or no such cells; the caller scales the 24 x 24 cell meanwhile)
bool Small(X86Context& ctx, int x, int y) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!Read() || g_small.empty()) return false;
    const int cell = Cell(kSmallKey + int(::kernel::R32(ctx.esp + 4)));
    if (cell < 0) return false;
    ::kernel::W32(ctx.esp + 4, uint32_t(cell));
    ::kernel::W32(ctx.esp + 0xC, uint32_t(x - 1)), ::kernel::W32(ctx.esp + 0x10, uint32_t(y - 2));   // (glyphs 1, 2 in)
    ::kernel::W32(ctx.esp + 0x18, kCellW), ::kernel::W32(ctx.esp + 0x1C, kCellH);
    return true;
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x22CAF, Unit Info's lists (a name in its 96 column): with 日本語 20 x 20 kanji, centered
void Dw3JpUnitListName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0) return;
    const uint32_t n = ::kernel::R32(ctx.esp + 4);
    if (n >= 256) return;
    const int column = int(::kernel::R32(ctx.esp + 0x18)), chars = dw3::NameChars(n);
    const int x = int(::kernel::R32(ctx.esp + 0xC)) + column / 2 - chars * 10;
    const int y = int(::kernel::R32(ctx.esp + 0x10)) + (int(::kernel::R32(ctx.esp + 0x1C)) - 20) / 2;
    if (!dw3::Small(ctx, x, y)) dw3::Scale(ctx, 20, column, 128, chars);
}
// ---- readings (furigana) over names drawn from the picture ----
// Where the US program draws a name as a cell of the picture (Unit Info's leader ...), the Japanese program writes the
// name as text with its reading over it (12 x 12 kana, centered over the name, its top 12 above the name's). Here a
// screen's hooks queue each such name as it is placed (ReadingQueue: where its kanji begin and their size); after the
// screen's packet list is added to the frame's chain, the readings are drawn by sprites of their own (ReadingKick:
// each reading's cell, name_readings.bin, in the picture's spare cells as the 軍団 ones, its 16-high kana drawn 12
// high by 0xC92C0 with the picture's texture) in a packet list of their own (low memory: the chain keeps 28 bits).
namespace dw3 {
namespace {
struct QueuedReading { uint32_t n; int x, y, px; uint32_t z; int cell; };   // (cell >= 0: that cell as it is)
std::vector<QueuedReading> g_queued;
constexpr uint32_t kReadingMax = 24, kSpriteQwords = 0xD;   // (0xC92C0's packet: 0xD0 bytes)
constexpr uint32_t kReadingRing = 0x10000;
}  // namespace

// a fixed cell of the picture (the 人 after a count: jp_name_pictures.py PERSON_CELL) drawn 1:1, its glyph from x, y
void CellQueue(int cell, int x, int y, uint32_t z) {
    if (g_queued.size() < kReadingMax) g_queued.push_back({0, x, y, 24, z, cell});
}

// a name n drawn this frame, its kanji px high from x, y (its top)
void ReadingQueue(uint32_t n, int x, int y, int px, uint32_t z) {
    if (n < kNames && g_queued.size() < kReadingMax) g_queued.push_back({n, x, y, px, z, -1});
}

// the queued names' readings added to the chain (0xE7390's first argument: the screen's list's)
void ReadingKick(X86Context& ctx, uint32_t chain) {
    std::vector<QueuedReading> q;
    q.swap(g_queued);
    if (q.empty() || ServedPack() < 3) return;
    if (!g_reading_list) {
        uint32_t at = 0, size = kReadingRing;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at ||
            at + kReadingRing > 0x10000000u)
            return;
        g_reading_list = at;
    }
    const uint32_t need = 0x10 + uint32_t(q.size()) * kSpriteQwords * 16;
    if (g_reading_at + need > kReadingRing) return;
    const uint32_t list = g_reading_list + g_reading_at;
    uint32_t sprites = 0;
    for (const QueuedReading& r : q) {
        int cell = r.cell;
        if (cell < 0) {
            std::lock_guard<std::mutex> lock(g_lock);
            if (!Read() || g_readings.empty()) return;
            cell = Cell(kReadingKey + int(r.n));
        }
        if (cell < 0) continue;
        const uint32_t c = uint32_t(cell) / 2, layer = uint32_t(cell) & 1;
        const uint32_t u = (c % (kWidth / kCellW)) * kCellW, v = (c / (kWidth / kCellW)) * kCellH;
        const uint32_t tex = ::kernel::R32(layer ? 0x404850 : 0x404840), pal = ::kernel::R32(layer ? 0x404854 : 0x404844);
        const bool fixed = r.cell >= 0;
        // (a reading: 0.75, the 16-high kana 12 high, 3 below the cell's top; a fixed cell 1:1)
        const int w = fixed ? int(kCellW) : int(kCellW) * 3 / 4, h = fixed ? int(kCellH) : int(kCellH) * 3 / 4;
        const int x = fixed ? r.x - 1 : r.x + NameChars(r.n) * r.px / 2 - w / 2, y = fixed ? r.y : r.y - 12 - 3;
        const uint32_t pkt = list + 0x10 + sprites * kSpriteQwords * 16;
        ::kernel::CallGuest(ctx, 0xC92C0, {pkt, tex, pal, uint32_t(x), uint32_t(y), r.z, uint32_t(w), uint32_t(h), u, v,
                                           kCellW, kCellH, 2, 1, 1});
        for (uint32_t o : {0x70u, 0x88u, 0xA0u, 0xB8u}) {   // (each corner's colour: white, opaque)
            ::kernel::G<uint8_t>(pkt + o) = 0x80, ::kernel::G<uint8_t>(pkt + o + 1) = 0x80;
            ::kernel::G<uint8_t>(pkt + o + 2) = 0x80, ::kernel::G<uint8_t>(pkt + o + 3) = 0x80;
            ::kernel::G<float>(pkt + o + 4) = 1.0f;
        }
        sprites++;
    }
    if (!sprites) return;
    ::kernel::CallGuest(ctx, 0xC8B60, {list, sprites * kSpriteQwords});
    ::kernel::CallGuest(ctx, 0xE7390, {chain, list, sprites * kSpriteQwords + 1, 0, 0, 0});
    g_reading_at += (0x10 + sprites * kSpriteQwords * 16 + 0x3F) & ~0x3Fu;
}
}  // namespace dw3

// [[hook]] at 0x22408, Unit Info's leader: with 日本語 24 x 24 kanji, and its reading (as the Japanese program's,
// 0x221F2 there: 332 down where the name is 344)
void Dw3JpUnitLeaderName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0 || ::kernel::R32(ctx.esp + 4) >= 256) return;
    dw3::Scale(ctx, 24, 0, 128, 0);
    // (centered on 0x108, as the Japanese program's: 0x2222B there, (0x16 - kanji) x 12; the cell's glyphs from 1)
    ::kernel::W32(ctx.esp + 0xC, uint32_t(0x108 - dw3::NameChars(::kernel::R32(ctx.esp + 4)) * 12 - 1));
    dw3::ReadingQueue(::kernel::R32(ctx.esp + 4), int(::kernel::R32(ctx.esp + 0xC)) + 1,
                      int(::kernel::R32(ctx.esp + 0x10)), 24, ::kernel::R32(ctx.esp + 0x14));
}

// [[hook]] at 0x2251E, Unit Info's panel added to the frame's chain (0xE7390(ebp, ebx, 0x115, 0, 0, 0)): the
// readings after it
void Dw3JpUnitReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ReadingKick(ctx, ctx.ebp);
}

// [[hook]] at 0xB7E42, the stage's ranking, an entry's name (0xB7DFE: in its bar, x = the bar's left + 0x30, y its
// top + 4, 106 x 36: the cell squeezed and stretched): with 日本語 as the Japanese program's (0xB8DB2 there): 24 x 24,
// centered in the bar's 192 from its left, 0x10 below its top, its reading over it
void Dw3JpRankingName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0) return;
    const uint32_t n = ::kernel::R32(ctx.esp + 4);
    if (n >= 256) return;
    const int chars = dw3::NameChars(n);
    const int x = int(::kernel::R32(ctx.esp + 0xC)) - 0x30 + (8 - chars) * 12 - 1;
    const int y = int(::kernel::R32(ctx.esp + 0x10)) + 12;
    ::kernel::W32(ctx.esp + 0xC, uint32_t(x)), ::kernel::W32(ctx.esp + 0x10, uint32_t(y));
    ::kernel::W32(ctx.esp + 0x18, 128), ::kernel::W32(ctx.esp + 0x1C, 24);
    dw3::ReadingQueue(n, x + 1, y, 24, ::kernel::R32(ctx.esp + 0x14));
}
// [[hook]] at 0xB8076, the ranking screen's list added to the frame's chain ([esp] its chain): the readings after it
void Dw3JpRankingReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ReadingKick(ctx, ::kernel::R32(ctx.esp));
}
// [[hook]] at 0xB2DC9, the replay's officers (88 x 22 in their column): with 日本語 22 x 22, centered in it, as the
// Japanese program's (0xB3BC1 there)
void Dw3JpReplayName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0) return;
    const uint32_t n = ::kernel::R32(ctx.esp + 4);
    if (n < 256) dw3::Scale(ctx, 22, int(::kernel::R32(ctx.esp + 0x18)), 128, dw3::NameChars(n));
}
// The replay's two force names (0xB2695: the table 0x237D68, {English, Japanese} by force, ebx the force; ebp 0 or
// 0x11C the side). The English string is shared with a stage's title ("Yellow Turbans"), which the pack makes
// 黄巾の乱; the Japanese program draws the table's own Japanese (0xB34B3 there: 0x23A42C + 4), its box centered on
// 0xC4 + side x 0xF8 (12 a kanji). With 日本語 so: [[hook]] at 0xB26D6 (the box's x at [esp + 0x10]) and at 0xB26F3
// (ecx the string drawn)
static constexpr uint32_t kReplayForces = 0x237D68;
static uint32_t ReplayForce(X86Context& ctx) { return ::kernel::R32(kReplayForces + ctx.ebx * 8 + 4); }
void Dw3JpReplayForceBox(X86Context& ctx, uint8_t* base) {
    if (dw3::ServedPack() < 3 || ctx.ebx >= 21) return;
    const uint32_t s = ReplayForce(ctx);
    uint32_t n = 0;
    while (base[s + n]) ++n;
    ::kernel::W32(ctx.esp + 0x10, uint32_t(0xC4 + (ctx.ebp ? 0xF8 : 0) - int(n / 2) * 12));
}
void Dw3JpReplayForceText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ctx.ebx >= 21) return;
    ctx.ecx = ReplayForce(ctx);
}
// [[hook]] at 0xB5486, the results' defeated officers (88 x 24): with 日本語 20 x 20, as the Japanese program's
// (0xB62B3 there), centered where the PS2 release centers them: its two-kanji names start 62 right of the column's
// x (the user's captures, 18 Nov: measured against 撃破数 and the K.O. row's points), a center 82 right of it
void Dw3JpDefeatedName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0 || ::kernel::R32(ctx.esp + 4) >= 256) return;
    const int chars = dw3::NameChars(::kernel::R32(ctx.esp + 4));
    dw3::Scale(ctx, 20, 0, 128, 0);
    ::kernel::W32(ctx.esp + 0xC, uint32_t(int(::kernel::R32(ctx.esp + 0xC)) + 82 - chars * 10));
}

namespace dw3 {
namespace {
// a name cell placed as the Japanese program writes the name (at its call: [esp] kind, + 4 the name, + 0xC x,
// + 0x10 y, + 0x14 z, + 0x18 / + 0x1C the size): 24 x 24, its kanji from x, its top at y, its reading queued
void PlaceName(X86Context& ctx, int x, int y, bool reading) {
    const uint32_t n = ::kernel::R32(ctx.esp + 4);
    ::kernel::W32(ctx.esp + 0xC, uint32_t(x - 1)), ::kernel::W32(ctx.esp + 0x10, uint32_t(y));
    ::kernel::W32(ctx.esp + 0x18, kCellW), ::kernel::W32(ctx.esp + 0x1C, kCellH);
    if (reading) ReadingQueue(n, x, y, 24, ::kernel::R32(ctx.esp + 0x14));
}
bool NameCall(X86Context& ctx) {
    return ServedPack() >= 3 && ::kernel::R32(ctx.esp) == 0 && ::kernel::R32(ctx.esp + 4) < kNames;
}
bool g_guard_count = false;   // the results' bodyguard count drawn this frame (its 人: Dw3JpStatsReading)
}  // namespace
void JpGuardCountShown() { g_guard_count = true; }
}  // namespace dw3

// [[hook]] at 0x36407 (each frame) and 0x365A4 (built), the character select's name (x 0x94, y 0x100): with 日本語
// as the Japanese program's (0x36F2B there): 24 x 24 centered on 0xEC, 0xE4 down, its reading over it
static void SelectName(X86Context& ctx, bool reading) {
    if (!dw3::NameCall(ctx)) return;
    dw3::PlaceName(ctx, 0xEC - dw3::NameChars(::kernel::R32(ctx.esp + 4)) * 12, 0xE4, reading);
}
void Dw3JpSelectName(X86Context& ctx, uint8_t* base) {
    (void)base;
    SelectName(ctx, true);
}
void Dw3JpSelectNameBuilt(X86Context& ctx, uint8_t* base) {
    (void)base;
    SelectName(ctx, false);
}
// [[hook]] at 0x364C1, the character select's list added to the frame's chain (0xE7390(edi, ...)): the reading after it
void Dw3JpSelectReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ReadingKick(ctx, ctx.edi);
}

// [[hook]] at 0x2BC1A, the battle preparation's player name (x0 + 0x3C, y0 + 0xC): with 日本語 as the Japanese
// program's (0x2C670 there): 24 x 24 from x0 + 0x54 + (3 - kanji) x 12, its reading over it
void Dw3JpPrepName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::NameCall(ctx)) return;
    const int chars = dw3::NameChars(::kernel::R32(ctx.esp + 4));
    dw3::PlaceName(ctx, int(::kernel::R32(ctx.esp + 0xC)) + 0x18 + (3 - chars) * 12,
                   int(::kernel::R32(ctx.esp + 0x10)), true);
}
// [[hook]] at 0x2C9BA, the battle preparation's list added to the frame's chain ([ebp - 0x1C] its chain)
void Dw3JpPrepReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::ReadingKick(ctx, ::kernel::R32(ctx.ebp - 0x1C));
}

// [[hook]] at 0xB6179, the officer's name on the results' stats page and the save list's slots (x0 + 0x10,
// y0 + 0x7C, 96 x 32: squeezed and stretched): with 日本語 as the Japanese program's (0xB6FF4 there): 24 x 24 from
// x0 + 0x1C + (3 - kanji) x 12, 0x88 down, its reading over it
void Dw3JpStatsName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::NameCall(ctx)) return;
    const int chars = dw3::NameChars(::kernel::R32(ctx.esp + 4));
    dw3::PlaceName(ctx, int(::kernel::R32(ctx.esp + 0xC)) + 0xC + (3 - chars) * 12,
                   int(::kernel::R32(ctx.esp + 0x10)) + 0xC, true);
}
// [[hook]] at 0xB6AE2, that page's list added to the frame's chain ([ebp - 0x1C] its chain; the page's corner at
// [ebp - 0x14], [ebp - 4]): the reading after it, and the bodyguards' count's 人 (the Japanese program's "%d人",
// 0xB7581 there, its box from x0 + 0x110: the count's glyph drawn there, its 人 after it)
void Dw3JpStatsReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::g_guard_count) {
        dw3::g_guard_count = false;
        const int x0 = int(::kernel::R32(ctx.ebp - 0x14)), y0 = int(::kernel::R32(ctx.ebp - 4));
        if (dw3::ServedPack() >= 3) dw3::CellQueue(int(dw3::kPersonCell), x0 + 0x128, y0 + 0xB0, 0x64);
    }
    dw3::ReadingKick(ctx, ::kernel::R32(ctx.ebp - 0x1C));
}
// [[hook]] at 0xB52FD, the results' K.O. row's band placed (edx its left, eax its right, << 4): the US program puts it
// 0x18 left of the row's base (its picture's words for the English count); the Japanese program at the base itself
// (0xB615B there), where the picture's 人 follows the count's digits: with 日本語 so
void Dw3JpKoRowBand(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    ctx.edx += 0x18 << 4, ctx.eax += 0x18 << 4;
}
// [[hook]] at 0x80DD5, the K.O. counter's orb list added to the frame's chain (0xE7390([esp] chain, [esp + 4] the
// list, 0x15, ...): the orb (its sprite at the list + 0x10, corners x, y << 4 at + 0x80 and + 0x90) and the
// K.O.COUNT words). The Japanese program draws a third sprite there (0x80C90, the table 0x224FA0): 人 (the HUD
// atlas's 944, 64, 48 x 48) with palette 4 (gold; the orb's is 3), 0x54 right and 8 down of the orb's corner at the
// orb's scale. With 日本語 that sprite after the orb's list, before the count's digits (0xC92C0, the atlas's texture
// and palette 4 from 0x8A120)
void Dw3JpKoPerson(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    const uint32_t chain = ::kernel::R32(ctx.esp), list = ::kernel::R32(ctx.esp + 4);
    const uint32_t orb = list + 0x10;
    const int x1 = ::kernel::G<uint16_t>(orb + 0x80), y1 = ::kernel::G<uint16_t>(orb + 0x82);
    const int x2 = ::kernel::G<uint16_t>(orb + 0x90);
    if (x2 <= x1) return;
    const float s = float(x2 - x1) / float(144 << 4);   // (the orb's picture is 144 wide)
    static uint32_t mine = 0;
    if (!mine) {
        uint32_t at = 0, size = 0x1000;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at ||
            at + 0x1000 > 0x10000000u)
            return;
        mine = at;
    }
    const uint32_t buf = mine + (::kernel::R32(0x5982A0) & 1) * 0x800;   // (the frame's buffer, as the game's lists)
    const uint64_t tex = ::kernel::CallGuest64(ctx, 0x8A120, {4});
    const int x = int((x1 >> 4) + 0x54 * s), y = int((y1 >> 4) + 8 * s), wh = int(48 * s);
    const uint32_t pkt = buf + 0x10;
    ::kernel::CallGuest(ctx, 0xC8B60, {buf, 0xD});
    ::kernel::CallGuest(ctx, 0xC92C0, {pkt, uint32_t(tex), uint32_t(tex >> 32), uint32_t(x), uint32_t(y), 0xFFE2,
                                       uint32_t(wh), uint32_t(wh), 944, 64, 48, 48, 2, 1, 1});
    for (uint32_t o : {0x70u, 0x88u, 0xA0u, 0xB8u}) {   // (each corner's colour: neutral, opaque)
        ::kernel::G<uint8_t>(pkt + o) = 0x80, ::kernel::G<uint8_t>(pkt + o + 1) = 0x80;
        ::kernel::G<uint8_t>(pkt + o + 2) = 0x80, ::kernel::G<uint8_t>(pkt + o + 3) = 0x80;
        ::kernel::G<float>(pkt + o + 4) = 1.0f;
    }
    ::kernel::CallGuest(ctx, 0xE7390, {chain, buf, 0xE, 0, 0, 0});
}
// [[hook]] at 0x803C7, the K.O. counter's digits about to be built (0x803A0: [esp + 0x24] the first digit's x, 0x1BA,
// 0x20 a digit; split screen [esp + 0x30], 0x1E3, 0x19 a digit): with 한국어 as the Korean program places them, so the
// orb's 인 (Dw3JpKoPerson's sprite) shows beside the count. Its digits' routine (SLPM_675.50 0x1C4A08 / 0x1C4A20) has
// them end at x 0x20E (split 0x224) where Moushouden's (SLPM_651.70 0x1C38A8 / 0x1C38C0) end at 0x21A (0x22E): 12
// (10) further left
void Dw3KrKoDigits(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::KrLayout()) return;
    if (::kernel::R32(ctx.esp + 0x24) == 0x1BA) ::kernel::W32(ctx.esp + 0x24, 0x1BA - 0xC);
    if (::kernel::R32(ctx.esp + 0x30) == 0x1E3) ::kernel::W32(ctx.esp + 0x30, 0x1E3 - 0xA);
    static bool logged = false;
    if (!logged) logged = true, LOGI("korean: K.O. counter's digits at the Korean program's places");
}
// [[hook]] at 0x22B25, Unit Info's side headers (kind 1, its 72 column): with 日本語 22 x 22 kanji, centered
void Dw3JpUnitSideName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 1) return;
    const uint32_t n = ::kernel::R32(ctx.esp + 4);
    if (n < 21) dw3::Scale(ctx, 22, int(::kernel::R32(ctx.esp + 0x18)), 94, dw3::kSideChars[n]);
}
// [[hook]] at 0x583F6, the target panel's name band, piece by piece (0x5837E: eax the piece, 3 the start, 4 the band,
// 5 its fade; ebp, edi its left and right; edx the small layout's flag; ecx the panel): the US band is as wide as long
// English names (0x56-0xD6, then 0xD6-0xFE; small 0x22-0xA2, 0xA2-0xCA). The Japanese program's (0x59359 there) ends
// with the unit's name: 24 a kanji from 0x56 (small 20 from 0x22), the fade 0x28 after it; with 日本語 so
void Dw3JpPanelBand(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || (ctx.eax != 4 && ctx.eax != 5)) return;   // (한국어 too: the Korean program's bands are the same)
    // (the unit's name; a panel without one, the player's, its other line's)
    const uint32_t n1 = ::kernel::R32(ctx.ecx + 0x2224), n2 = ::kernel::R32(ctx.ecx + 0x2228);
    int chars = n1 < 256 ? dw3::NameChars(n1) : 0;
    if (chars <= 0 && n2 < 256) chars = dw3::NameChars(n2);
    static uint32_t logged[8] = {};
    for (uint32_t& l : logged) {
        if (l == ctx.ecx) break;
        if (!l) {
            l = ctx.ecx;
            LOGI("japanese: panel %08X name band: names %u / %u, %d kanji, small %u", ctx.ecx, n1, n2, chars, ctx.edx);
            break;
        }
    }
    if (chars <= 0) return;
    const bool small = ctx.edx != 0;
    const int end = (small ? 0x22 : 0x56) + chars * (small ? 20 : 24);
    if (ctx.eax == 4) ctx.edi = uint32_t(end);
    else ctx.ebp = uint32_t(end), ctx.edi = uint32_t(end + 0x28);
}

// [[hook]] at 0xB13A9, the player's panel's name band built, piece by piece (0xB1310: [esp + 0x14] the piece, 1 the
// band, 2 its fade; ebp its x, ebx its width; [esp + 0x4C] the player, [esp + 0x50] the small layout's flag): the US
// band is 0x80 wide from 0x56, its fade from 0xD6 (small 0x2C, 0xAC). The Japanese program's (0xB1F90 there) is as
// long as the player's name (its unit's name number at + 0x251, the units at 0x5428DC, 0x60 each: 0x531868 there):
// 24 a kanji, the fade after it (small 20); with 日本語 so
void Dw3JpPlayerBand(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t piece = ::kernel::R32(ctx.esp + 0x14);
    if (dw3::ServedPack() < 3 || (piece != 1 && piece != 2)) return;   // (한국어 too)
    const uint32_t player = ::kernel::R32(ctx.esp + 0x4C);
    if (player > 3) return;
    const uint32_t unit = ::kernel::R32(0x5428DC + player * 0x60);
    if (!unit) return;
    const int chars = dw3::NameChars(::kernel::R32(unit + 0x251) & 0xFF);
    if (chars <= 0) return;
    const bool small = ::kernel::R32(ctx.esp + 0x50) != 0;
    const int cell = small ? 20 : 24;
    if (piece == 1) ctx.ebx = uint32_t(chars * cell);
    else ctx.ebp = uint32_t((small ? 0x2C : 0x56) + chars * cell);
}

// [[hook]] at 0x224E6, Unit Info's officers under the leader (their 96 x 20, two columns from 0x152, 0x68 apart):
// with 日本語 20 x 20 kanji, each centered as the Japanese program's (0x22324 there: on 0x16C, 0x58 apart)
void Dw3JpUnitOfficerName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0 || ::kernel::R32(ctx.esp + 4) >= 256) return;
    const int chars = dw3::NameChars(::kernel::R32(ctx.esp + 4));
    const int col = int(::kernel::R32(ctx.esp + 0xC)) >= 0x152 + 0x68 ? 1 : 0;
    const int x = 0x16C + col * 0x58 - chars * 10, y = int(::kernel::R32(ctx.esp + 0x10));
    if (dw3::Small(ctx, x, y)) return;
    dw3::Scale(ctx, 20, 0, 128, 0);
    ::kernel::W32(ctx.esp + 0xC, uint32_t(x - 1));
}

// [[hook]] at 0x7FE50, the boot's font pictures (and the LANGUAGE row's change, src/game/xl_options.cpp): the name
// picture read again from its file, the spare cells empty
void Dw3JpNamesReload(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    std::lock_guard<std::mutex> lock(dw3::g_lock);
    for (dw3::Slot& s : dw3::g_slot) s = dw3::Slot{};
    dw3::g_dirty = false;
}

// ---- the battle-prep words (士気 階級 所属武将 / 兵力 称号 武勲ポイント) at the Japanese program's size ----
// They are pictures in the HUD atlas (rows 0xB0 / 0xC0, 16 high). The Japanese atlas has them 40, 40 and 80 wide from
// 0x1D8 (0x1D8, 0x200, 0x228); the US program cuts its words 54, 42 and 64 wide (0x1D8, 0x20E, 0x238). With 日本語
// the atlas's row is the Japanese one as it is (tools/xl/port_japanese_pack.py), each sprite cut where the Japanese
// program cuts it (0xC9460 built: [[hook]] at its entry), and where the program places it again each frame its right
// edge moved by the widths' difference (the [[hook]]s at those places' shl: the register x + the US width)
namespace {
struct PrepWord { uint32_t u, w, ju, jw; };
constexpr PrepWord kPrepWords[] = {{0x1D8, 0x36, 0x1D8, 0x28}, {0x20E, 0x2A, 0x200, 0x28}, {0x238, 0x40, 0x228, 0x50}};
constexpr uint32_t kPrepWordCalls[] = {0x215A0, 0x2160D, 0x22869, 0x22901, 0x2299E, 0x2CC4E, 0x2CCE4,
                                       0xB7010, 0xB706B, 0xB72D6, 0xB733E};
void PrepWordEdge(uint32_t& reg, int by) {
    if (dw3::ServedPack() >= 3) reg = uint32_t(int(reg) + by);
}
}  // namespace
static void SelectEmblem(X86Context& ctx);
void Dw3JpPrepWordCut(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    SelectEmblem(ctx);
    const uint32_t from = ::kernel::R32(ctx.esp);
    if (std::find(std::begin(kPrepWordCalls), std::end(kPrepWordCalls), from) == std::end(kPrepWordCalls)) return;
    const uint32_t u = ::kernel::R32(ctx.esp + 0x1C), v = ::kernel::R32(ctx.esp + 0x20), w = ::kernel::R32(ctx.esp + 0x24);
    if ((v != 0xB0 && v != 0xC0) || ::kernel::R32(ctx.esp + 0x28) != 0x10) return;
    for (const PrepWord& p : kPrepWords) {
        if (p.u != u || p.w != w) continue;
        ::kernel::W32(ctx.esp + 0x1C, p.ju), ::kernel::W32(ctx.esp + 0x24, p.jw);
        if (from == 0x2299E) ::kernel::W32(ctx.esp + 0x10, 0x144);   // (Unit Info's 所属武将: the Japanese x, 0x22893)
        return;
    }
}
// [[hook]] at 0xC9460 too (Dw3JpPrepWordCut calls it): the character select's faction emblem (0x36571: 0x94, 0xD0), with
// 日本語 at the Japanese program's place, 0x8C, 0xD8 (0x37121 there)
static void SelectEmblem(X86Context& ctx) {
    if (::kernel::R32(ctx.esp) != 0x36576 || ::kernel::R32(ctx.esp + 0x10) != 0x94) return;
    ::kernel::W32(ctx.esp + 0x10, 0x8C), ::kernel::W32(ctx.esp + 0x14, 0xD8);
}
void Dw3JpPrepWordEdgeEdxLess(X86Context& ctx, uint8_t* base) { (void)base; PrepWordEdge(ctx.edx, -2); }
void Dw3JpPrepWordEdgeEaxLess(X86Context& ctx, uint8_t* base) { (void)base; PrepWordEdge(ctx.eax, -2); }
void Dw3JpPrepWordEdgeEaxMore(X86Context& ctx, uint8_t* base) { (void)base; PrepWordEdge(ctx.eax, 16); }
void Dw3JpPrepWordEdgeEcxMore(X86Context& ctx, uint8_t* base) { (void)base; PrepWordEdge(ctx.ecx, 16); }

// [[hook]] at 0xAEC1E, the Musou load screen's officers (a name's cell squeezed into 72 x 24): with 日本語 24 x 24
// kanji from the box's left, as the Japanese program's (0xAF82F there: 24 x 24, 3 wide, at the same x and y)
void Dw3JpLoadName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0 || ::kernel::R32(ctx.esp + 4) >= 256) return;
    const int chars = dw3::NameChars(::kernel::R32(ctx.esp + 4));
    dw3::Scale(ctx, 24, 0, 128, 0);
    // (centered under the faction emblem, 30 right of the box's left, as the Japanese release shows it: the user's
    // capture 18 Nov; the cell's glyphs from 1)
    ::kernel::W32(ctx.esp + 0xC, uint32_t(int(::kernel::R32(ctx.esp + 0xC)) + 30 - chars * 12 - 1));
}

// [[hook]] at 0x366D5, the character select's CLEAR (the HUD atlas's 0x2C8, 0xB0, 88 x 24: [esp + 4] x, [esp + 8] y
// pushed): with 日本語 at the Japanese program's place, 0x78, 0xC0 (0x372B1 there), clear of the name and its reading
void Dw3JpSelectClear(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp + 4) != 0xC4 || ::kernel::R32(ctx.esp + 8) != 0xD8) return;
    ::kernel::W32(ctx.esp + 4, 0x78), ::kernel::W32(ctx.esp + 8, 0xC0);
}

// [[hook]]s at 0x228B0 and 0x22938, Unit Info's morale stars (0xC9460 each, x from 0x10A, 8 apart) and troop bar
// (0xC9590 at 0x10A), at their calls ([esp + 0xC] x): with 日本語 14 left, as the Japanese program's (0x2276E /
// 0x22832 there: from 0xFC, after its narrower 士気 / 兵力)
void Dw3JpUnitMeterLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3) return;
    ::kernel::W32(ctx.esp + 0xC, ::kernel::R32(ctx.esp + 0xC) - 14);
}

// ---- the battle preparation panel's bodyguards, as the Japanese program shows them ----
// The Japanese panel (0x2CE42 - 0x2D34B there, from the panel's corner x0 = [ebp - 0x14], y0 = [ebp - 4]) has five
// rows, 19.2 apart from y0 + 0xE8: a label sprite at x0 - 8 (0x3B x 0x13: タイプ 人数 モデル 兵種 方針, the page's
// five sprites the US program builds too, at page + 0x7580 + 0xA0 k, and never places) and its value in 19 x 19
// kanji at x0 + 0x34: the type (0x2381A8), "%d人", the model (an officer's name for type 1, else 0x2381B0), the kind
// (0x2381C4) and the policy (0x2381D8). The US panel (0x2B... - 0x2C9B5) writes "type　count人" or the officer's name
// in one line and the policy under it. With 日本語: [[hook]] at 0x2C922 places the labels; the US lines are drawn
// off the screen (lang_german.cpp Dw3GermanTextFit: dw3::JpGuardLineDrawn); [[hook]] at 0x2C9BA (the page added to
// the frame's chain, [esp] the chain) draws the values into a list of their own and adds it after the page.
namespace dw3 {
namespace {
constexpr uint32_t kGuardType = 0x359C14, kGuardCount = 0x344314, kGuardModel = 0x34436C, kGuardKind = 0x359C18,
                   kGuardPolicy = 0x365CB0;
constexpr uint32_t kGuardWords = 0x2381A8, kGuardModels = 0x2381B0, kGuardKinds = 0x2381C4, kGuardPolicies = 0x2381D8;
constexpr uint32_t kBox = 0x80030, kKanji = 0x7F650, kGuardGlyphs = 24, kGuardList = 0x10 + kGuardGlyphs * 0xD0;
uint32_t g_guard_lists = 0, g_guard_text = 0;
int RowY(int k) { return 0xE8 + k * 96 / 5; }
}  // namespace
}  // namespace dw3

void Dw3JpGuardLabels(X86Context& ctx, uint8_t* base) {
    (void)base;
    // (日本語 only: its labels are the Japanese atlas's pictures, タイプ 人数 ...; 한국어 keeps the US lines, written in
    // Korean as the Korean disc writes them: 사람수 2 / 병과 검병 / 방침 철벽, the user 1 Dec)
    if (dw3::ServedPack() != 3) return;
    const uint32_t page = ::kernel::R32(ctx.ebp - 0x24);
    const int x0 = int(::kernel::R32(ctx.ebp - 0x14)), y0 = int(::kernel::R32(ctx.ebp - 4));
    for (int k = 0; k < 5; k++) {
        const uint32_t pkt = page + 0x7580 + 0xA0 * uint32_t(k);
        const int x = x0 - 8, y = y0 + dw3::RowY(k);
        ::kernel::G<uint16_t>(pkt + 0x80) = uint16_t(x << 4), ::kernel::G<uint16_t>(pkt + 0x82) = uint16_t(y << 4);
        ::kernel::G<uint16_t>(pkt + 0x90) = uint16_t((x + 0x3B) << 4);
        ::kernel::G<uint16_t>(pkt + 0x92) = uint16_t((y + 0x13) << 4);
    }
}

namespace dw3 { extern bool g_xl_panel; }   // src/game/xl_equip_bg.cpp: XL's bodyguard section drawn instead
void Dw3JpGuardValues(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (ServedPack() != 3 || g_xl_panel) return;   // (日本語 only, as Dw3JpGuardLabels)
    if (!g_guard_lists) {   // (two lists, by the frame: low memory, the chain keeps 28 bits)
        uint32_t at = 0, size = 0x4000;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4) != 0 || !at || at + size > 0x10000000u)
            return;
        g_guard_lists = at;
        g_guard_text = at + 0x3000;
    }
    const uint32_t chain = ::kernel::R32(ctx.esp);
    const int x0 = int(::kernel::R32(ctx.ebp - 0x14)), y0 = int(::kernel::R32(ctx.ebp - 4));
    const uint32_t list = g_guard_lists + (::kernel::R32(0x5982A0) & 1) * 0x1800;
    const uint32_t type = ::kernel::R32(kGuardType), model = ::kernel::R32(kGuardModel);
    uint32_t value[5] = {};
    value[0] = type < 2 ? ::kernel::R32(kGuardWords + 4 * type) : 0;
    {   // "%d人"
        const uint32_t t = g_guard_text;
        char buf[16];
        const int n = std::snprintf(buf, sizeof(buf), "%u", ::kernel::R32(kGuardCount) % 1000);
        for (int i = 0; i < n; i++) ::kernel::G<uint8_t>(t + uint32_t(i)) = uint8_t(buf[i]);
        ::kernel::G<uint8_t>(t + uint32_t(n)) = 0x90, ::kernel::G<uint8_t>(t + uint32_t(n) + 1) = 0x6C;   // 人
        ::kernel::G<uint8_t>(t + uint32_t(n) + 2) = 0;
        value[1] = t;
    }
    value[2] = type == 1 ? (model < 256 ? ::kernel::R32(0x237568 + 4 * (model + 256)) : 0)
                         : (model < 5 ? ::kernel::R32(kGuardModels + 4 * model) : 0);
    const uint32_t kind = ::kernel::R32(kGuardKind), policy = ::kernel::R32(kGuardPolicy);
    value[3] = kind < 5 ? ::kernel::R32(kGuardKinds + 4 * kind) : 0;
    value[4] = policy < 10 ? ::kernel::R32(kGuardPolicies + 4 * policy) : 0;
    uint32_t drawn = 0;
    for (int k = 0; k < 5; k++) {
        if (!value[k] || drawn >= kGuardGlyphs) continue;
        ::kernel::CallGuest(ctx, kBox, {19, 19, 19 * 6, 19, uint32_t(x0 + 0x34), uint32_t(y0 + RowY(k)), 0xFE00});
        drawn += ::kernel::CallGuest(ctx, kKanji, {list + 0x10 + drawn * 0xD0, 1, kGuardGlyphs - drawn, 1, value[k]});
    }
    if (!drawn) return;
    ::kernel::CallGuest(ctx, 0xC8B60, {list, drawn * 0xD});
    ::kernel::CallGuest(ctx, 0xE7390, {chain, list, drawn * 0xD + 1, 0, 0, 0});
}

namespace dw3 {
// the US panel's bodyguard lines (their 0x7F3F0 drawings' return addresses), drawn with 日本語 off the screen
bool JpGuardLineDrawn(uint32_t from, uint32_t buf, uint32_t glyphs) {
    if (from != 0x2C50F && from != 0x2C593 && from != 0x2C98E) return false;
    for (uint32_t g = 0; g < glyphs && g < 64; g++)
        for (uint32_t o : {0x80u, 0x98u, 0xB0u, 0xC8u}) ::kernel::G<uint16_t>(buf + g * 0xD0 + o) = uint16_t(0x280 << 4);
    return true;
}
}  // namespace dw3

// [[hook]]s at 0x202EF and 0x203FF, the bodyguard screen's (護衛兵編成, 0x20260) box (0x2A0B0, [esp + 0x10] its width
// 0x14A) and cursor bar (0x2A450, [esp + 0xC] its width 0x127), at their calls: with 日本語 the Japanese program's
// widths, 0x100 and 0xE1 (0x200F9 / 0x2020C there; the wider ones were the English text's room)
void Dw3JpGuardBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3 && ::kernel::R32(ctx.esp + 0x10) == 0x14A) ::kernel::W32(ctx.esp + 0x10, 0x100);
}
void Dw3JpGuardCursor(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3 && ::kernel::R32(ctx.esp + 0xC) == 0x127) ::kernel::W32(ctx.esp + 0xC, 0xE1);
}

// ---- the bodyguard screen (護衛兵編成, 0x20260; the Japanese program's 0x20080) in its Japanese layout ----
// From the box's corner X = [ebp - 0x14], Y = [ebp - 4]. The Japanese program draws the values in 24 x 24 kanji, right
// at X + 0xD8 (rows Y + 0x10 / 0x50 / 0x70 / 0x90; the count's digits as the US one's), the rank and title right at
// X + 0xE0 (Y + 0xB7 / 0xCF, their labels at X + 0x68), the stat block from X + 0x20, the arrows at the value's ends.
// The US one centers Latin values in a wider box and moves the rank block 0x32 and the stat block 0x28 right.
namespace dw3 {
namespace {
constexpr uint32_t kGsType = 0x2AD180, kGsModel = 0x2AD1A4, kGsRow = 0x2A4D48, kGsRank = 0x2AD198, kGsTitle = 0x2A4D4C;
uint32_t GsChars(uint32_t s) {   // a Shift-JIS string's characters
    uint32_t n = 0;
    while (s && n < 64 && (::kernel::R32(s + n) & 0xFF)) n++;
    return n / 2;
}
uint32_t GsModelText() {
    const uint32_t m = ::kernel::R32(kGsModel);
    return ::kernel::R32(kGsType) ? (m < 256 ? ::kernel::R32(0x237568 + 4 * m) : 0)
                                  : (m < 5 ? ::kernel::R32(0x2381B0 + 4 * m) : 0);
}
}  // namespace
// the value boxes (0x80030 by their return addresses, from Dw3JpTextBox): true when set
bool JpGuardScreenBox(X86Context& ctx, uint32_t from) {
    switch (from) {   // (the screen's calls only: elsewhere ebp is anything, even 0)
        case 0x20BD3: case 0x20D83: case 0x20E4C: case 0x20E6B: case 0x210FB: case 0x207C0: case 0x208A1: break;
        default: return false;
    }
    const int X = int(::kernel::R32(ctx.ebp - 0x14)), Y = int(::kernel::R32(ctx.ebp - 4));
    int x = 0, y = 0, w = 2;
    switch (from) {
        case 0x20BD3: x = X + 0xA8, y = Y + 0x10; break;                                       // type
        case 0x20D83: w = 4, x = X + 0xD8 - int(GsChars(GsModelText())) * 24, y = Y + 0x50; break;   // model
        case 0x20E4C: case 0x20E6B: x = X + 0xA8, y = Y + 0x70; break;                         // kind
        case 0x210FB: x = X + 0xA8, y = Y + 0x90; break;                                       // policy
        case 0x207C0: {                                                                        // rank
            const uint32_t r = ::kernel::R32(kGsRank);
            w = 3, x = X + 0xE0 - int(GsChars(r < 16 ? ::kernel::R32(0x2381E0 + 4 * r) : 0)) * 24, y = Y + 0xB7;
            break;
        }
        case 0x208A1: {                                                                        // title
            const uint32_t t = ::kernel::R32(kGsTitle);
            w = 2, x = X + 0xE0 - int(GsChars(t < 16 ? ::kernel::R32(0x2381F0 + 4 * t) : 0)) * 24, y = Y + 0xCF;
            break;
        }
        default: return false;
    }
    ::kernel::W32(ctx.esp + 4, 24), ::kernel::W32(ctx.esp + 8, 24);
    ::kernel::W32(ctx.esp + 0xC, uint32_t(w * 24)), ::kernel::W32(ctx.esp + 0x10, 24);
    ::kernel::W32(ctx.esp + 0x14, uint32_t(x)), ::kernel::W32(ctx.esp + 0x18, uint32_t(y));
    return true;
}
}  // namespace dw3

// [[hook]] at 0x20590: the arrows (k = [ebp - 0x18], 0 left / 1 right; [ebp - 0x10] their x) of the row chosen
void Dw3JpGuardArrows(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (ServedPack() < 3) return;
    const int X = int(::kernel::R32(ctx.ebp - 0x14)), k = int(::kernel::R32(ctx.ebp - 0x18));
    const uint32_t row = ::kernel::R32(kGsRow);
    int x;
    if (row == 1) x = X + (k ? 0xA8 : 0x80);                                                   // the count
    else if (row == 2) x = k ? X + 0xD8 : X + 0x68 + (4 - int(GsChars(GsModelText()))) * 24;   // the model
    else x = X + (k ? 0xD8 : 0x98);
    ::kernel::W32(ctx.ebp - 0x10, uint32_t(x));
}
// [[hook]]s at 0x20722 / 0x20803 (edx the rank / title label's x, + 0x32): the Japanese X + 0x68
void Dw3JpGuardRankLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.edx = uint32_t(int(ctx.edx) - 0x32 + 8);
}
// [[hook]]s at 0x20C2F / 0x20CAC (the count's digits, + 0x1E: eax / ecx) and 0x20985 (the stat bars, + 0x28 more:
// eax): as the Japanese program's, without them (X + 0x90 / 0xB8, the bars X + 0x58)
void Dw3JpGuardCountEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.eax = uint32_t(int(ctx.eax) - 0x1E);
}
void Dw3JpGuardCountEcx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.ecx = uint32_t(int(ctx.ecx) - 0x1E);
}
void Dw3JpGuardBars(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.eax = uint32_t(int(ctx.eax) - 0x28);
}
// [[hook]] at 0x208E4 (edx the stat block's x, + 0x28): the Japanese X + 0x20
void Dw3JpGuardStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() >= 3) ctx.edx = uint32_t(int(ctx.edx) - 0x28);
}

// ---- the Database's index by the officers' readings, as the Japanese program's ----
// The US program sorts its 0xD7 officers by their English names (0x1A8D0: the list at [0x276F8C] + 0x133C, the
// records 0x18 each from 0x218504: the name, the type) and fills a tab with those whose first letter lies in
// [A D G J M P S V Y Z 0x7F][k], [k + 1] (0x1A980: into [0x276F8C] + 0x16A4, eax their count; types 0x27 / 0x28
// left out). The Japanese program sorts by the readings (its records' katakana: lang\japanese\db_readings.bin) and
// fills its tabs by the readings' first kana: ア カ サ タ ナ ハ マ ヤ ラ ワ (ン the end). With 日本語 so:
// [[hook]]s at 0x1A8D0 and 0x1A980 (on_true "ret").
namespace dw3 {
namespace {
constexpr uint32_t kDbOfficers = 0xD7, kDbBase = 0x276F8C, kDbList = 0x133C, kDbTab = 0x16A4;
constexpr uint32_t kDbRecords = 0x218504, kDbStride = 0x18;
constexpr uint16_t kDbKana[11] = {0x8341, 0x834A, 0x8354, 0x835E, 0x8369, 0x836E, 0x837D, 0x8384, 0x8389, 0x838F,
                                  0x8393};   // ア カ サ タ ナ ハ マ ヤ ラ ワ ン
// (한국어: each officer's Korean name, EUC-KR, from the Korean menus: tools\xl\kr_base.py; 가나다 order by its codes)
const std::vector<std::string>& DbReadings() {
    static std::vector<std::string> by[5];
    static bool read[5] = {};
    const int kr = ServedPack() == 4 ? 1 + int(SlotPack() < 4 ? SlotPack() : 0) : 0;   // (each slot pack's own)
    std::vector<std::string>& r = by[kr];
    if (read[kr]) return r;
    read[kr] = true;
    std::ifstream f((kr ? XlKrDir() : LangPackDir(3)) / "db_readings.bin", std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t n = 0;
    if (d.size() < 8 || std::memcmp(d.data(), "JPDB", 4)) return r;
    std::memcpy(&n, d.data() + 4, 4);
    size_t o = 8;
    for (uint32_t i = 0; i < n && o < d.size(); i++) {
        const size_t len = d[o];
        if (o + 1 + len > d.size()) break;
        r.emplace_back(reinterpret_cast<const char*>(&d[o + 1]), len);
        o += 1 + len;
    }
    if (r.size() != kDbOfficers) r.clear();
    return r;
}
// 한국어: the Korean program's tab bounds (its table at SLPM_675.50 file 0x1CE470: 가 나 다 라 마 바 사 아 자 차 카 타 파
// 하 ～), EUC-KR: its fourteen tabs ㄱ .. ㅎ (the Xbox's ten, scroll 0-6 + 4 shown, go to scroll 0-10 with 한국어:
// Dw3KrDatabase* below)
constexpr uint32_t kDbTabsKr = 14;
constexpr uint16_t kDbHangul[kDbTabsKr + 1] = {0xB0A1, 0xB3AA, 0xB4D9, 0xB6F3, 0xB8B6, 0xB9D9, 0xBBE7, 0xBEC6,
                                               0xC0DA, 0xC2F7, 0xC4AB, 0xC5B8, 0xC6C4, 0xC7CF, 0xFFFF};
uint16_t DbFirst(const std::string& s) {
    return s.size() >= 2 ? uint16_t(uint8_t(s[0]) << 8 | uint8_t(s[1])) : 0;
}
// 中文 (中文 PS2 / RE): the Taiwanese program's index, its records' bopomofo (Big5, db_readings.bin: tools/xl/tw_base.py)
// and its 37 tabs ㄅ .. ㄩ (Big5 A374-A37E, A3A1-A3BA: a tab each, by the reading's first symbol), cut from the
// Taiwanese Database picture as the disc lays it out (tw_base.DB_ATLAS)
constexpr uint32_t kDbTabsZh = 37;
uint16_t DbBopomofo(uint32_t k) { return uint16_t(k < 11 ? 0xA374 + k : 0xA3A1 + (k - 11)); }
bool DbKorean() { return ServedPack() == 4 && SlotPack() == 1 && !DbReadings().empty(); }
bool DbChinese() { return ServedPack() == 4 && SlotPack() >= 2 && !DbReadings().empty(); }
uint32_t DbTabCount() { return DbChinese() ? kDbTabsZh : kDbTabsKr; }
}  // namespace
}  // namespace dw3

bool Dw3JpDatabaseSort(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    using namespace dw3;
    if (ServedPack() < 3 || DbReadings().empty()) return false;
    const auto& r = DbReadings();
    std::vector<uint32_t> order(kDbOfficers);
    for (uint32_t i = 0; i < kDbOfficers; i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return r[a] < r[b]; });
    const uint32_t list = ::kernel::R32(kDbBase) + kDbList;
    for (uint32_t i = 0; i < kDbOfficers; i++) ::kernel::W32(list + 4 * i, order[i]);
    return true;
}

bool Dw3JpDatabaseTab(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (ServedPack() < 3 || DbReadings().empty() || ctx.ecx >= (ServedPack() == 4 ? DbTabCount() : 10)) return false;
    const auto& r = DbReadings();
    uint16_t lo, hi;
    if (DbChinese()) {
        lo = DbBopomofo(ctx.ecx), hi = uint16_t(lo + 1);
    } else {
        const uint16_t* bounds = ServedPack() == 4 ? kDbHangul : kDbKana;
        lo = bounds[ctx.ecx], hi = bounds[ctx.ecx + 1];
    }
    const uint32_t b = ::kernel::R32(kDbBase), list = b + kDbList, out = b + kDbTab;
    uint32_t n = 0;
    for (uint32_t i = 0; i < kDbOfficers; i++) {
        const uint32_t who = ::kernel::R32(list + 4 * i);
        if (who >= kDbOfficers) continue;
        const uint32_t type = ::kernel::R32(kDbRecords + kDbStride * who + 4);
        if (type == 0x27 || type == 0x28) continue;
        const uint16_t c = DbFirst(r[who]);
        if (c >= lo && c < hi) ::kernel::W32(out + 4 * n++, who);
    }
    ctx.eax = n;
    return true;
}

// ---- 한국어: the Database's fourteen tabs, as the Korean program's (ㄱ ㄴ ㄷ ㄹ / ㅁ ㅂ ㅅ ㅇ / ㅈ ㅊ ㅋ ㅌ / ㅍ ㅎ) ----
// The Xbox's name tabs: tab k = scroll [state + 0x169C] (0-6, wrapped by 7 at 0x1BF8A) + slot [+ 0x16A0] (0-3),
// drawn with sprite packet 12 + k (0x1B01C); right goes on while scroll < 6 (0x1C3BE), its arrow while scroll + 4 <
// 10 (0x1AF76). Korean: scroll 0-10, so tabs 10-13 draw with packets 22-25, the force tabs' (그외 위 오 촉, drawn by
// force mode 0x1B123): in name mode those take ㅋ ㅌ ㅍ ㅎ's cells of the Korean tab picture (lang\korean\xlm, file
// 1277 #2: tools\xl\kr_base.py), in force mode their own again. NO DATA (packet 11, 0xE8 x 0x30 at v 0xA0) is lower
// in the Korean picture (under ㅍ ㅎ): v 0xC8, 0x18 high, its place 12 lower so its words stay where they were.
// A packet (0xB0 bytes, packet s at [0x276F7C + 4 frame] + 0x10 + 0xB0 s, both frames': builder 0xC9460): CLAMP
// at + 0x40, UV (16ths + 8) at + 0x78 / + 0x88, XY (16ths) at + 0x80 / + 0x90.
namespace dw3 {
namespace {
struct DbCell { uint16_t u, v, w, h; };
void DbPacket(uint32_t s, DbCell c, int dy) {   // (dy: the place moved by, when the cell's v changes)
    for (uint32_t f = 0; f < 2; f++) {
        const uint32_t buf = ::kernel::R32(0x276F7C + 4 * f);
        if (!buf) continue;
        const uint32_t p = buf + 0x10 + 0xB0 * s;
        // (already: the whole cell, its far corner too: 中文's box keeps the Xbox's top left, only its width changes)
        if (::kernel::G<uint16_t>(p + 0x78) == uint16_t(c.u << 4 | 8) &&
            ::kernel::G<uint16_t>(p + 0x7A) == uint16_t(c.v << 4 | 8) &&
            ::kernel::G<uint16_t>(p + 0x88) == uint16_t((c.u + c.w) << 4 | 8) &&
            ::kernel::G<uint16_t>(p + 0x8A) == uint16_t((c.v + c.h) << 4 | 8))
            continue;
        ::kernel::G<uint16_t>(p + 0x78) = uint16_t(c.u << 4 | 8);
        ::kernel::G<uint16_t>(p + 0x7A) = uint16_t(c.v << 4 | 8);
        ::kernel::G<uint16_t>(p + 0x88) = uint16_t((c.u + c.w) << 4 | 8);
        ::kernel::G<uint16_t>(p + 0x8A) = uint16_t((c.v + c.h) << 4 | 8);
        const uint64_t clamp = 0xAull | uint64_t(c.u) << 4 | uint64_t(c.u + c.w - 1) << 14 | uint64_t(c.v) << 24 |
                               uint64_t(c.v + c.h - 1) << 34;
        ::kernel::W32(p + 0x40, uint32_t(clamp));
        ::kernel::W32(p + 0x44, uint32_t(clamp >> 32));
        if (dy) {
            const uint16_t y0 = uint16_t(::kernel::G<uint16_t>(p + 0x82) + dy * 16);
            ::kernel::G<uint16_t>(p + 0x82) = y0;
            ::kernel::G<uint16_t>(p + 0x92) = uint16_t(y0 + c.h * 16);
        }
    }
}
// a packet's cell and its place the cell's size, centred where the place was (a smaller cell drawn unstretched)
void DbPacketSized(uint32_t s, DbCell c) {
    for (uint32_t f = 0; f < 2; f++) {
        const uint32_t buf = ::kernel::R32(0x276F7C + 4 * f);
        if (!buf) continue;
        const uint32_t p = buf + 0x10 + 0xB0 * s;
        if (::kernel::G<uint16_t>(p + 0x78) == uint16_t(c.u << 4 | 8) &&
            ::kernel::G<uint16_t>(p + 0x7A) == uint16_t(c.v << 4 | 8))
            continue;   // (already)
        const int x0 = ::kernel::G<uint16_t>(p + 0x80), y0 = ::kernel::G<uint16_t>(p + 0x82);
        const int x1 = ::kernel::G<uint16_t>(p + 0x90), y1 = ::kernel::G<uint16_t>(p + 0x92);
        const int nx = (x0 + x1) / 2 - c.w * 8, ny = (y0 + y1) / 2 - c.h * 8;
        ::kernel::G<uint16_t>(p + 0x80) = uint16_t(nx), ::kernel::G<uint16_t>(p + 0x82) = uint16_t(ny);
        ::kernel::G<uint16_t>(p + 0x90) = uint16_t(nx + c.w * 16), ::kernel::G<uint16_t>(p + 0x92) = uint16_t(ny + c.h * 16);
    }
    DbPacket(s, c, 0);
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x1B01C (the name tabs' loop: edi the scroll; tab scroll + slot drawn with packet 12 + scroll + slot):
// 中文's 37 tabs on packets 12-15, each frame the cells of the four in view (the Taiwanese picture's: 64 x 40, rows
// of four from (256, 40): ㄅ ㄆ ㄇ ㄈ / ㄉ ㄊ ㄋ ㄌ ...)
void Dw3ZhDatabaseTabs(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (!DbChinese()) return;
    for (uint32_t s = 0; s < 4; s++) {
        const uint32_t k = std::min<uint32_t>(ctx.edi + s, kDbTabsZh - 1);
        DbPacket(12 + s, {uint16_t(0x100 + 0x40 * (k % 4)), uint16_t(0x28 + 0x28 * (k / 4)), 0x40, 0x28}, 0);
    }
    ctx.edi = 0;
}

void Dw3KrDatabaseWrap(X86Context& ctx, uint8_t* base) {   // 0x1BF8F (idiv ecx = 7): 11 scrolls with 한국어
    (void)base;
    if (dw3::ServedPack() == 4 && !dw3::DbReadings().empty()) ctx.ecx = dw3::DbTabCount() - 3;
}

bool Dw3KrDatabaseRight(X86Context& ctx, uint8_t* base) {   // 0x1C3BE (cmp scroll, 6): on to scroll 10 with 한국어
    (void)base;
    if (dw3::ServedPack() != 4 || dw3::DbReadings().empty()) return false;
    return ::kernel::R32(ctx.eax + 0x169C) < dw3::DbTabCount() - 4;   // (true: 0x1C3C7, the scroll on)
}

bool Dw3KrDatabaseArrow(X86Context& ctx, uint8_t* base) {   // 0x1AF76 (scroll + 4 < 10): the right arrow
    (void)base;
    if (dw3::ServedPack() != 4 || dw3::DbReadings().empty()) return false;
    return ctx.edi + 4 < dw3::DbTabCount();   // (true: 0x1AF7E, drawn)
}

void Dw3KrDatabaseCells(X86Context& ctx, uint8_t* base) {   // 0x1B00C (eax: 0-1 name tabs, 2-3 force tabs)
    (void)base;
    using namespace dw3;
    static const DbCell force[4] = {{0x1C0, 0, 0x38, 0x28}, {0x118, 0, 0x38, 0x28}, {0x150, 0, 0x38, 0x28},
                                    {0x188, 0, 0x38, 0x28}};   // (packets 22-25: their descriptors at 0x219D14)
    static const DbCell kr[4] = {{0x188, 0x78, 0x38, 0x28}, {0x1C0, 0x78, 0x38, 0x28}, {0x118, 0xA0, 0x38, 0x28},
                                 {0x150, 0xA0, 0x38, 0x28}};   // ㅋ ㅌ ㅍ ㅎ
    if (DbChinese()) {   // (中文: the Taiwanese picture's force tabs 他 魏 吳 蜀, its box 256 wide, the note and
                         // NO DATA where it has them)
        static const DbCell zh_force[4] = {{0x1C0, 0, 0x40, 0x28}, {0x100, 0, 0x40, 0x28}, {0x140, 0, 0x40, 0x28},
                                           {0x180, 0, 0x40, 0x28}};
        for (uint32_t i = 0; i < 4; i++) DbPacket(22 + i, zh_force[i], 0);
        DbPacket(1, {0, 0, 0x100, 0x178}, 0);
        DbPacket(2, {0, 0, 0x100, 0x178}, 0);
        DbPacket(10, {0, 0x1C4, 0x118, 0x18}, 0);
        DbPacketSized(11, {0x13C, 0x18A, 0x70, 0x24});
        return;
    }
    const bool korean = DbKorean(), names = korean && ctx.eax < 2;
    for (uint32_t i = 0; i < 4; i++) DbPacket(22 + i, names ? kr[i] : force[i], 0);
    if (korean) DbPacket(11, {0x118, 0xC8, 0xE8, 0x18}, 12);
    else DbPacket(11, {0x118, 0xA0, 0xE8, 0x30}, -12);
}

// ---- the Database's readings and years, as the Japanese program draws them (its 0x1B320 - 0x1B497) ----
// Its list: each name (24 x 24, 4 kanji, centered from x + 0x10) with its reading beside it (16 x 16, 8 kana, centered
// from x + 0x70, 8 lower), in text slot 2i + 1; its header: the reading (16 x 16, slot 0x10) at the name's x, 8 above
// the US name's y, the name 8 lower; the years "birth～death" ("　？　" unknown). The US routine is 0x1AD30 ([esp] the
// text after its call, + 4 the slot, + 8 x, + 0xC y); the box sizes are set in lang_german.cpp Dw3JpDatabaseText.
namespace dw3 {
namespace {
uint32_t DbReadingText(uint32_t who) {   // the officer's reading in guest memory (copied once)
    static uint32_t at = 0;
    const auto& r = DbReadings();
    if (r.empty() || who >= kDbOfficers) return 0;
    if (!at) {
        uint32_t size = 0x2000;
        if (mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4) != 0 || !at) return at = 0;
        for (uint32_t i = 0; i < kDbOfficers; i++)
            for (size_t k = 0; k <= r[i].size() && k < 31; k++)
                ::kernel::G<uint8_t>(at + 32 * i + uint32_t(k)) = k < r[i].size() ? uint8_t(r[i][k]) : 0;
    }
    return at + 32 * who;
}
void DbDrawReading(X86Context& ctx, uint32_t who, uint32_t slot, int x, int y, uint32_t center) {
    const uint32_t s = DbReadingText(who);
    if (!s || !::kernel::G<uint8_t>(s)) return;
    // centered here, as 0x1AB90 does ((8 - kana) x 8): 0x1AD30 would measure 16 x 16 text at 24 a cell (KanjiCell),
    // wrapping and lifting a long reading; its box wide enough for 8 kana at that measure
    if (center) x += (8 - int(std::min<size_t>(DbReadings()[who].size() / 2, 8))) * 8;
    ::kernel::CallGuest(ctx, 0x1AD30, {s, slot, uint32_t(x), uint32_t(y), 0xF, 16, 16, 0xFFCF, 7, 1, 0, 0x100, 16});
}
}  // namespace
}  // namespace dw3

// [[hook]] at 0x1B3E4 (after a list name's 0x1AD30: esi its row, [edi + ebp] the officer)
void Dw3JpDatabaseListReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (ServedPack() != 3) return;
    const int x = int(::kernel::R32(ctx.esp + 8)), y = int(::kernel::R32(ctx.esp + 0xC));
    DbDrawReading(ctx, ::kernel::R32(ctx.edi + ctx.ebp), ctx.esi * 2 + 1, x + 0x60, y + 8, 1);
}
// [[hook]] at 0x1B463 (after the header name's 0x1AD30, moved 8 lower: esi the officer)
void Dw3JpDatabaseHeadReading(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (ServedPack() != 3) return;
    const int x = int(::kernel::R32(ctx.esp + 8)), y = int(::kernel::R32(ctx.esp + 0xC));
    DbDrawReading(ctx, ctx.esi, 0x10, x, y - 0x10, 0);
}
// [[hook]] at 0x1B4AF (eax the years 0x1AC40 built, "birth-death"): the Japanese "～"
void Dw3JpDatabaseYears(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || !ctx.eax) return;
    uint8_t tilde[2] = {0x81, 0x60};   // ～ (한국어: the Korean font's code for it)
    if (dw3::ServedPack() == 4) {
        const char* t = dw3::GermanFormat("~");
        if (!t || t[0] == '~' || !t[1]) return;
        tilde[0] = uint8_t(t[0]), tilde[1] = uint8_t(t[1]);
    }
    uint32_t n = 0;
    while (n < 0x40 && ::kernel::G<uint8_t>(ctx.eax + n)) n++;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t c = ::kernel::G<uint8_t>(ctx.eax + i);
        if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) { i++; continue; }
        if (c != '-') continue;
        for (uint32_t k = n + 1; k > i + 1; k--) ::kernel::G<uint8_t>(ctx.eax + k) = ::kernel::G<uint8_t>(ctx.eax + k - 1);
        ::kernel::G<uint8_t>(ctx.eax + i) = tilde[0], ::kernel::G<uint8_t>(ctx.eax + i + 1) = tilde[1];   // ～
        break;
    }
}

// [[hook]] at 0x7FC49, 0x7FC20's kind 0 (a name's cell) checked: a number from 0x100 is made an empty kind 2 (ecx 2,
// eax 0). With 日本語 the spare cells (jp_names.cpp Small: Unit Info's 20 x 20 names) and 人 are cells too
void Dw3JpSpareCellOk(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (const uint32_t n = ::kernel::R32(ctx.esp + 8); ::kernel::R32(ctx.esp + 4) == 0 && (n >= 329 && n <= 335)) {
        ctx.ecx = 0, ctx.eax = n;   // (Dw3CostumeNamePanel's: Hu Tao's and Ziluan's cells, any language)
        return;
    }
    if (ctx.ecx == 0 && HuTaoNameActive()) ctx.eax = HuTaoNameNumber(ctx.eax);     // (Hu Tao's)
    if (ctx.ecx == 0 && KafkaNameActive()) ctx.eax = KafkaNameNumber(ctx.eax);     // (Kafka's)
    if (ctx.ecx == 0 && RaidenNameActive()) ctx.eax = RaidenNameNumber(ctx.eax);   // (the Raiden Shogun's)
    if (ctx.ecx == 0 && LingQiNameActive()) ctx.eax = LingQiNameNumber(ctx.eax);   // (Lu Ling Qi's)
    if (ctx.ecx == 0 && DongBaiNameActive()) ctx.eax = DongBaiNameNumber(ctx.eax);   // (Dong Bai's)
    if (ctx.ecx == 0 && GuinaifenNameActive()) ctx.eax = GuinaifenNameNumber(ctx.eax);   // (the Ma Chao costume's)
    if (ctx.ecx == 0 && ZiluanNameActive()) ctx.eax = ZiluanNameNumber(ctx.eax);   // (any language: Ziluan's cell)
    if (ServedPack() < 3 || ::kernel::R32(ctx.esp + 4) != 0) return;
    const uint32_t n = ::kernel::R32(ctx.esp + 8);
    if ((n >= kFirst && n < kFirst + kSlots) || n == kPersonCell) ctx.ecx = 0, ctx.eax = n;
}

static uint32_t g_target_leader[2] = {~0u, ~0u};   // the target panel's leader in a mirror match: the costume's cell
static int TargetPanel(uint32_t at) { return at == 0x3BB0E0 ? 0 : at == 0x3BB0E0 + 0x2230 ? 1 : -1; }
// [[hook]] at 0x58456, the target panel's leader line (eax the leader's name number, read at 0x58450; its cell and
// palette follow from it): with 日本語 the cell of the name with 軍団
void Dw3JpLeaderName(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    if (const int p = TargetPanel(ctx.ecx + 0x2200); p >= 0 && g_target_leader[p] != ~0u) {
        ctx.eax = g_target_leader[p];   // (a mirror match)
        return;
    }
    // Cao Cao as Ziluan, Zhao Yun as Hu Tao: the costume's cell, any language (without 軍団)
    if (const uint32_t n = GuinaifenNameNumber(DongBaiNameNumber(LingQiNameNumber(RaidenNameNumber(KafkaNameNumber(HuTaoNameNumber(ZiluanNameNumber(ctx.eax))))))); n != ctx.eax) {
        ctx.eax = n;
        return;
    }
    if (ServedPack() < 3 || ctx.eax >= kNames) return;
    std::lock_guard<std::mutex> lock(g_lock);
    if (!Read()) return;
    const int cell = Cell(int(ctx.eax));
    if (cell >= 0) ctx.eax = uint32_t(cell);
}

// A costume's name (Hu Tao, Ziluan) for the one unit that wears it, so that in a mirror match only that player has it.
// [[hook]]s where a unit's name number (+0x251) was just read: 0xB14C0 (edx; ecx the unit) and 0xB14E4 (ecx; eax the
// unit), the player's panel in split screen and alone; 0x87D26 (ebx; edx the unit), the name over a unit, which takes
// its cell from the picture without 0x7FC20
static uint32_t CostumeUnitName(uint32_t unit, uint32_t n) { return dw3::GuinaifenUnitName(unit, dw3::DongBaiUnitName(unit, dw3::LingQiUnitName(unit, dw3::RaidenUnitName(unit, dw3::KafkaUnitName(unit, dw3::HuTaoUnitName(unit, dw3::ZiluanUnitName(unit, n))))))); }
void Dw3CostumeNamePanelSplit(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.edx = CostumeUnitName(ctx.ecx, ctx.edx);
}
void Dw3CostumeNamePanel(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.ecx = CostumeUnitName(ctx.eax, ctx.ecx);
}
void Dw3CostumeNameLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.ebx = CostumeUnitName(ctx.edx, ctx.ebx);
}
// the target panel (0x3BB0E0 + player * 0x2230): [[hook]] at 0x58058, its unit's number read (edi the unit, edx the
// number, esi the panel), kept as it is for the panel's other readers; [[hook]] at 0x58238, its cell about to be taken
// (eax the number, ecx the panel - 0x2200)
static uint32_t g_target_name[2] = {~0u, ~0u};   // the costume's cell, ~0 none
void Dw3CostumeNameTarget(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int p = TargetPanel(ctx.esi);
    if (p < 0) return;
    const uint32_t n = CostumeUnitName(ctx.edi, ctx.edx);
    g_target_name[p] = n != ctx.edx ? n : ~0u;
}
// [[hook]] at 0x580F3, the target's leader's name number (eax, 0x11000; edi the unit): by number both players of a
// mirror match are the same, so told by the leader's row, found as 0x11000 does (side * 255 + row, 72 bytes a row at
// 0x3986F8), against the costume player's own
void Dw3CostumeNameTargetLeader(X86Context& ctx, uint8_t* base) {
    (void)base;
    using ::kernel::G;
    const int p = TargetPanel(ctx.esi);
    if (p < 0) return;
    g_target_leader[p] = ~0u;
    const uint32_t mine = dw3::CostumeMirrorPlayerUnit(), unit = ctx.edi;
    if (dw3::GuardFree() && dw3::GuardPartner(unit)) {   // everyone for themselves: players 3 and 4 have no leader, their own
        if (const uint32_t row = dw3::GuardRow(unit); row != ~0u) {
            ctx.eax = G<uint8_t>(0x238778 + row * 15);
            g_target_leader[p] = CostumeUnitName(unit, ctx.eax);
            return;
        }
    }
    if (!mine) return;
    auto row = [](uint32_t u) { return G<uint8_t>(u + 0x244) * 255u + G<uint8_t>(u + 0x249); };
    const uint32_t r = 0x3986F8 + 72 * row(unit);
    const uint32_t group = G<uint8_t>(r + 0x3E) + 12u * G<uint8_t>(r + 0x34);
    if (G<uint8_t>(0x40E3B8 + 576 * group) + G<uint8_t>(unit + 0x244) * 255u != row(mine)) return;
    const uint32_t n = CostumeUnitName(mine, ctx.eax);
    if (n != ctx.eax) g_target_leader[p] = n;
}
void Dw3CostumeNameTargetDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int p = TargetPanel(ctx.ecx + 0x2200);
    if (p >= 0 && g_target_name[p] != ~0u) ctx.eax = g_target_name[p];
}

// [[hook]]s at 0x969FF and 0x96A0C (0x969E0, the main menu's warning before a new Free / Musou game over an interim
// save: the box 0x6CF10(0x18, 0x38, 0xE8, 0x32, 0x210, 0x98) and its text 0x6CEE0(0x18, 0x18, 0x14, 3), at their
// calls): with 日本語 the Japanese program's (0x9746A there): the box from y 0xB8, 0xC8 high, five lines 0x24 apart.
// Its Japanese text has five lines: in the US box they ran into はい / いいえ (the user 30 Nov)
void Dw3JpResumeBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp + 8) != 0xE8 || ::kernel::R32(ctx.esp + 0x14) != 0x98) return;
    ::kernel::W32(ctx.esp + 8, 0xB8);
    ::kernel::W32(ctx.esp + 0x14, 0xC8);
}
void Dw3JpResumeText(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::ServedPack() < 3 || ::kernel::R32(ctx.esp) != 0x18 || ::kernel::R32(ctx.esp + 0xC) != 3) return;
    ::kernel::W32(ctx.esp, 0x24);
    ::kernel::W32(ctx.esp + 0xC, 5);
}

// [[hook]] at 0x9D9DE, the Opening's variation row (0x9D9C0) after its wrap test (0x7EBE0, eax): with 日本語 its line
// (ランダムで再生, 全種を順次再生, 編集内容で再生 ...) stays one line of 16-pixel kanji; the test counts the Shift-JIS
// bytes as letters and halved the line (the user 30 Nov)
namespace { bool g_variation_wrapped = false; }   // (the line the test thought two: the draw still centres it so)
void Dw3JpVariationWrap(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_variation_wrapped = dw3::ServedPack() >= 3 && ctx.eax != 0;
    if (dw3::ServedPack() >= 3) ctx.eax = 0;
}

// an officer's reading (katakana, Shift-JIS; db_readings.bin) by his number (the officer records' +4), or null:
// Character Reset's name, as Moushouden draws it (src/game/xl_options.cpp)
const char* JpOfficerReading(uint32_t name) {
    using namespace dw3;
    const auto& r = DbReadings();
    if (ServedPack() != 3 || r.empty()) return nullptr;
    for (uint32_t who = 0; who < kDbOfficers; who++)
        if (::kernel::R32(kDbRecords + kDbStride * who + 4) == name) return r[who].empty() ? nullptr : r[who].c_str();
    return nullptr;
}

// [[hook]] at 0x9DA17, the variation row's y pushed (edx = its box's y + 2): with 日本語 a line the wrap test thought
// two (ランダムで再生, 全種を順次再生 ...) 12 lower, where the one-line ones (三國志・呉伝 ...) sit in the box (it sat on
// its top edge; all 8 lower put the one-line ones under it: the user 30 Nov)
void Dw3JpVariationY(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_variation_wrapped) ctx.edx += 12;
}
