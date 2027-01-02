// XL's items. tools\xl\items_xbe.py moves the item tables to the .xlitem section (42 items: the Xbox's 0-24, 25 "no
// item" and the "?" picture, 26 unused (the blank picture), XL's 25-39 as 27-41) and repoints the code, and writes
// 27-41's info, names and texts from XL's executable: both modes have them (XL on PS2 is one game).
// - The save is a raw copy of the block 0x2469C0-0x264BF0, which still holds the old 25-item owned table at 0x26430C:
//   before each copy of the block out its items 0-24 come from the moved table, after each copy in they go back, and
//   items 26-41 are kept beside it (xl_items.bin next to the executable: one profile).
// - Drops: XL's units drop its new items with codes 0xDD-0xEB (item = code - 0xC4 in XL, here code - 0xC2), a rare box
//   (model 0x18) that becomes the item when picked up (XL SLUS 0x152190 / 0x1520B0 / 0x152510). The Xbox's spawn
//   (0x79C80) and pickup (0x797F0, 0x797A0) know codes below 0xDD only.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <vector>

#include "game/own_pictures.h"
#include "game/xl_bodyguards.h"
#include "app/app.h"
namespace dw3 {
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp
}
#include "core/log.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {   // src/game/xl_combo.cpp
uint32_t& XlComboTotal();
void XlComboCounts(int p, int& perfects, int& greats);
void XlComboFrame(uint32_t unit);
void XlComboReset(uint32_t unit);
}  // namespace dw3

void XlRanksWrite(std::ostream& f);   // src/game/xl_challenge.cpp
void XlRanksRead(std::istream& f);
void XlRanksDefault();
void XlGalleryWrite(std::ostream& f);   // src/game/xl_options.cpp: the Movie Gallery's Xtreme bits
void XlGalleryRead(std::istream& f);
void XlGalleryDefault();
void XlWarriorWrite(std::ostream& f);   // src/game/xl_warrior.cpp: the last interim save's Warrior bodyguard
void XlWarriorRead(std::istream& f);
void XlWeaponsToBlock();                // src/game/xl_weapons.cpp: the 5th weapons and the moved owned records
void XlWeaponsFromBlock();
void XlWeaponsWrite(std::ostream& f);
namespace dw3 {
void XlModeWrite(std::ostream& f);   // src/game/xl_mode.cpp: the last interim save's XTREME / ORIGINAL
void XlModeRead(std::istream& f);
void XlTacticsWrite(std::ostream& f);   // src/game/xl_costume_select.cpp: the Tactics costumes unlocked
void XlTacticsRead(std::istream& f);
void XlTacticsNewGame();
void FourViewsKosWrite(std::ostream& f);   // src/game/four_views.cpp: the last interim save's bodyguard K.O.s
void FourViewsKosRead(std::istream& f);
void JoinWrite(std::ostream& f);   // src/game/guard_join.cpp: the last interim save's players 3 and 4
void JoinRead(std::istream& f);
void GuardMapWrite(std::ostream& f);       // src/game/guard_map.cpp: where its bodyguards were, for the history
void GuardMapRead(std::istream& f);
void GuardRecordsWrite(std::ostream& f);   // src/game/guard_records.cpp: the challenge records of two to four players
void GuardRecordsRead(std::istream& f);
void GuardRecordsClear();
}
void XlWeaponsRead(std::istream& f);
void XlStagesWrite(std::ostream& f);   // src/game/xl_musou.cpp: XTREME's own Free Mode stage unlocks
void XlStagesRead(std::istream& f, bool had_file);   // had_file: xl_items.bin existed (else: XL starts locked)
void XlSlotModesWrite(std::ostream& f);   // src/game/xl_save_list.cpp: each Musou save slot's XTREME / ORIGINAL
void XlSlotModesRead(std::istream& f);
void XlNoviceWrite(std::ostream& f);   // src/game/xl_novice.cpp: the profile's Novice flag
void XlNoviceRead(std::istream& f);
void XlStagesNewGame();
void XlWeaponsNewGame();
namespace dw3 {
bool XlWeaponHasItem(uint32_t unit, uint32_t item);
bool XlNovice();   // src/game/xl_novice.cpp
uint32_t XlWeaponItemLevel(uint32_t unit, uint32_t item);
}
bool XlBgScrollEarned();   // src/game/xl_challenge.cpp: Ironman's BG Healing Scroll earned

namespace {
constexpr uint32_t kOldOwned = 0x26430C, kNewOwned = 0x5B2000, kStockItems = 25, kItems = 42;
constexpr uint32_t kExtraFirst = 26;                              // 26-41 kept beside the save
constexpr uint32_t kRareFirst = 0xDD, kRareLast = 0xEB, kRareToItem = 0xC2;
constexpr uint32_t kBoxModel = 0x221A28 + 0x18 * 0xA0;           // the drop models' table, 0x18 = the rare box

std::filesystem::path ExtraFile() { return app::ExeDir() / "xl_items.bin"; }
// without XL: what three and four players keep beside the save, alone (the hooks of the save are there for that)
std::filesystem::path PlayersFile() { return app::ExeDir() / "multiplayer.bin"; }
void PlayersWrite(std::ostream& f) {
    dw3::FourViewsKosWrite(f);    // the last interim save's bodyguard K.O.s (src/game/four_views.cpp)
    dw3::GuardMapWrite(f);        // then where they were until then (src/game/guard_map.cpp)
    dw3::GuardRecordsWrite(f);    // then the challenge records of two to four players (src/game/guard_records.cpp)
    dw3::JoinWrite(f);            // then who joined as players 3 and 4 in the last interim save (src/game/guard_join.cpp)
}
void PlayersRead(std::istream& f) {   // (none of it likewise in a file from before it)
    dw3::FourViewsKosRead(f);
    dw3::GuardMapRead(f);
    dw3::GuardRecordsRead(f);
    dw3::JoinRead(f);
}
void PlayersRead() {
    std::ifstream f(PlayersFile(), std::ios::binary);
    PlayersRead(f);
}
// items 26-41 in memory are the profile's: read from the file (a load) or changed in play (a pickup). Until then the
// file is not written at boot: the game copies a fresh profile's block then (0xBAAD0, before the save loads), which
// would write an empty list over the file. A save the player makes always writes it (Dw3XlItemsToBlock)
bool g_extra_valid = false;

bool RareCode(uint32_t code) { return dw3::XlMode() && code >= kRareFirst && code <= kRareLast; }

void ClearExtra() {
    for (uint32_t i = kExtraFirst; i < kItems; i++) {
        ::kernel::G<uint8_t>(kNewOwned + 2 * i) = uint8_t(kStockItems);
        ::kernel::G<uint8_t>(kNewOwned + 2 * i + 1) = 0;
    }
}
}  // namespace

namespace {
void ToBlock(bool write_file) {
    if (!dw3::XlInstalled()) {
        if (write_file) {
            std::ofstream f(PlayersFile(), std::ios::binary);
            PlayersWrite(f);
        }
        return;
    }
    std::memcpy(::kernel::HostPtr(kOldOwned), ::kernel::HostPtr(kNewOwned), 2 * kStockItems);
    XlWeaponsToBlock();   // the owned weapon records 0-129 into the block (its 0x82 = none), with the items or not
    if (!g_extra_valid || !write_file) return;
    std::ofstream f(ExtraFile(), std::ios::binary);
    f.write(static_cast<const char*>(::kernel::HostPtr(kNewOwned + 2 * kExtraFirst)), 2 * (kItems - kExtraFirst));
    uint32_t total = dw3::XlComboTotal();   // then XL's combo points (src/game/xl_combo.cpp)
    f.write(reinterpret_cast<const char*>(&total), sizeof(total));
    XlRanksWrite(f);   // then the Xtreme challenges' rankings (src/game/xl_challenge.cpp)
    dw3::xlbg::Write(f);   // then XL's bodyguards (src/game/xl_bodyguards.cpp)
    XlGalleryWrite(f);     // then the Movie Gallery's Xtreme unlocked / watched bits (src/game/xl_options.cpp)
    XlWarriorWrite(f);     // then the last interim save's Warrior bodyguard (src/game/xl_warrior.cpp)
    XlWeaponsWrite(f);     // then the 5th weapons owned (src/game/xl_weapons.cpp)
    dw3::XlModeWrite(f);   // then the last interim save's XTREME / ORIGINAL (src/game/xl_mode.cpp)
    dw3::xlbg::InterimWrite(f);   // then the last interim save's XL bodyguard battle state (src/game/xl_bg_battle.cpp)
    dw3::XlTacticsWrite(f);       // then the Tactics costumes unlocked (src/game/xl_costume_select.cpp)
    XlStagesWrite(f);             // then XTREME's own Free Mode stage unlocks (src/game/xl_musou.cpp)
    XlSlotModesWrite(f);          // then each Musou save slot's mode (src/game/xl_save_list.cpp)
    XlNoviceWrite(f);             // then the profile's Novice flag (src/game/xl_novice.cpp)
    PlayersWrite(f);              // then three and four players'
}
}  // namespace

// xl_items.bin now (src/game/xl_save_list.cpp: a Musou slot's mode as the slot is written)
void XlItemsWriteNow() { ToBlock(true); }

// [[hook]] before each copy of the save block out as the player saves (0xBB8F2, 0xBB915, 0xBB95E, 0xBB97D, 0xBB9A8: all
// in 0xBB8B0, which only the save steps reach). xl_items.bin is always written: the game reads the save back once it is
// written, so without the file a new player's first save put everything in it back to the defaults (25 Dec: a bodyguard
// unit made before the first save was gone after it)
void Dw3XlItemsToBlock(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!g_extra_valid && dw3::XlInstalled()) {
        // a file no save was loaded with (the save deleted or damaged): kept beside the new one
        std::error_code ec;
        const std::filesystem::path file = ExtraFile(), old = app::ExeDir() / "xl_items_old.bin";
        if (std::filesystem::exists(file, ec)) {
            std::filesystem::copy_file(file, old, std::filesystem::copy_options::overwrite_existing, ec);
            LOGW("items: xl_items.bin was not loaded with a save: %s", ec ? "no copy of it could be made"
                                                                          : "kept as xl_items_old.bin");
        }
        g_extra_valid = true;
        LOGI("items: the first save: xl_items.bin made with it");
    }
    ToBlock(true);
}

// [[hook]] at 0xBAADF, the fresh profile's copy out (at boot, before the save loads, and a new game), and at 0xBDC7C, the
// boot's when no save was loaded: the block only,
// never xl_items.bin. A change marked before the save loaded (11-09: XTREME's stage unlock loop runs at boot) made this
// copy write the fresh profile over the file, wiping the player's XL bodyguards, items, rankings and gallery
void Dw3XlItemsToBlockFresh(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    ToBlock(false);
}

// [[hook]] after each copy into the save block (0xBBA97, 0xBBAC5, 0xBBAEA, 0xBDC4B)
void Dw3XlItemsFromBlock(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::XlInstalled()) {
        PlayersRead();
        return;
    }
    std::memcpy(::kernel::HostPtr(kNewOwned), ::kernel::HostPtr(kOldOwned), 2 * kStockItems);
    ClearExtra();
    std::ifstream f(ExtraFile(), std::ios::binary);
    const bool had_file = f.is_open();   // none: a base-game save (or a new profile) meeting XL for the first time
    uint8_t d[2 * (kItems - kExtraFirst)];
    if (f.read(reinterpret_cast<char*>(d), sizeof(d)))
        std::memcpy(::kernel::HostPtr(kNewOwned + 2 * kExtraFirst), d, sizeof(d));
    uint32_t total = 0;   // XL's combo points, after the items (none in files from before them)
    if (!f.read(reinterpret_cast<char*>(&total), sizeof(total))) total = 0;
    dw3::XlComboTotal() = total;
    XlRanksRead(f);   // the rankings (defaults in files from before them)
    dw3::xlbg::Read(f);   // XL's bodyguards (defaults likewise)
    XlGalleryRead(f);     // the Movie Gallery's bits (XL's start values likewise)
    XlWarriorRead(f);     // the interim save's Warrior bodyguard (none likewise)
    XlWeaponsFromBlock();  // the owned weapon records 0-129 from the block
    XlWeaponsRead(f);     // the 5th weapons owned (none likewise)
    dw3::XlModeRead(f);   // the last interim save's mode (XTREME likewise)
    dw3::xlbg::InterimRead(f);   // the last interim save's XL bodyguard battle state (none likewise)
    dw3::XlTacticsRead(f);       // the Tactics costumes unlocked (locked likewise)
    XlStagesRead(f, had_file);   // XTREME's stage unlocks (an XL file from before them: the save's open slots)
    XlSlotModesRead(f);          // each Musou save slot's mode (ORIGINAL likewise)
    XlNoviceRead(f);             // the profile's Novice flag (off likewise)
    if (had_file) PlayersRead(f);   // three and four players'
    else PlayersRead();             // ... from before XL was added
    // Ironman's reward, the BG Healing Scroll (XL: BG item 9), for saves that earned it before the bodyguards had it
    if (XlBgScrollEarned() && dw3::xlbg::D().items[9][0] == dw3::xlbg::kNoItem) {
        dw3::xlbg::D().items[9][0] = 9, dw3::xlbg::D().items[9][1] = 0;
        LOGI("items: the BG Healing Scroll earned in Ironman, now owned");
    }
    g_extra_valid = true;
}

// XL's BG items / weapons granted (src/game/xl_bg_drops.cpp): xl_items.bin is written at the next save
void XlItemsChanged() { g_extra_valid = true; }

// [[hook]] at 0xBAA50, a new game's data: no items past the Xbox's
void Dw3XlItemsNewGame(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::XlInstalled()) {
        dw3::GuardRecordsClear();
        return;
    }
    ClearExtra();
    XlRanksDefault();
    dw3::GuardRecordsClear();
    dw3::xlbg::Defaults();
    XlGalleryDefault();
    XlWeaponsNewGame();
    dw3::XlTacticsNewGame();
    XlStagesNewGame();
}

// [[hook]] at 0x79CF7, a dropped item spawning (eax = its code, esi = the drop, edx its owner): XL's rare items as XL
// spawns them, a rare box (on_true 0x79D71, the function's return)
bool Dw3XlItemSpawn(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!RareCode(ctx.eax)) return false;
    ::kernel::W32(ctx.esi + 0x104, ctx.edx);
    ::kernel::G<uint16_t>(ctx.esi + 0x108) = 0;
    ::kernel::G<uint8_t>(ctx.esi + 0x10E) = dw3::XlNovice() ? 2 : 1;   // Novice: no red pulse (XL 0x1522A8)
    ::kernel::G<uint16_t>(ctx.esi + 0x10C) = uint16_t(ctx.eax);
    ::kernel::W32(ctx.esi + 0x100, kBoxModel);
    ctx.eax = 1;
    LOGI("items: rare drop %02X spawned", ::kernel::G<uint16_t>(ctx.esi + 0x10C));
    return true;
}

// [[hook]] at 0x79803, a picked-up item's kind (esi = its code; after the push of edi and ecx = the code, so the jump keeps
// the stack): XL's rare items go to the item handler, as codes
// 0x19-0x31 do (on_true 0x79816)
bool Dw3XlItemPickupKind(X86Context& ctx, uint8_t* base) {
    (void)base;
    return RareCode(ctx.esi);
}

// [[hook]] at 0x797D7, the item handler's item from the code (al; the item = al - 0x19): XL's rare items are code - 0xC2
void Dw3XlItemPickup(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t code = ctx.eax & 0xFF;
    if (!RareCode(code)) return;
    uint32_t item = code - kRareToItem;
    ctx.eax = (ctx.eax & ~0xFFu) | ((item + 0x19) & 0xFF);
    g_extra_valid = true;
    LOGI("items: picked up XL item %u (here %u)", item - 2, item);
}

// Item pictures: the builder 0x89AE0 (at the prep screen and each battle's load) makes a texture a picture from the
// picture bank (linkdataUS 1265: items 0-24, 25 the "?", 26 a blank). tools\xl\items_xbe.py moves its two arrays to
// .xlitem with 42 entries and has it make 42: pictures 27-41 are XL's (LINKDAT2 1476's 25-39), which items_xbe.py puts
// in .xlitem's file data (XL's whole bank could not replace the stock one: the builder loads the file into a passing
// buffer, and the bigger one did not fit at a battle's load). The hooks here run its two 0x6C loops (27 dwords) to 42
// and give 27-41 their data.
namespace {
constexpr uint32_t kPictures = 42, kUnknownPicture = 25, kStockPictures = 27;
constexpr uint32_t kPictureData = 0x5B2000 + 0x30000, kPictureSize = 0x5E40;   // items_xbe.py's PICS, PIC_SIZE
uint32_t Picture(uint32_t i) { return i < kPictures ? i : kUnknownPicture; }
}  // namespace

// [[hook]]s at the builder's and the release's loops over the arrays, cmp esi, 0x6C (a byte offset): 42 entries
// (0x89B27, on_true 0x89AE6; 0x89CBB, on_true 0x89C70)
bool Dw3XlPictureAllocLoop(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.esi < 4 * kPictures;
}

// [[hook]] at 0x89B47, the builder's picture esi found in the bank (eax, from 0xD88A0): XL's from .xlitem
void Dw3XlPictureSource(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi >= kStockPictures && ctx.esi < kPictures)
        ctx.eax = kPictureData + (ctx.esi - kStockPictures) * kPictureSize;
}

// [[hook]] where an item's picture is read by ebx (the battle's equipped items: 0x898F2, 0x8992C, 0x89966, 0x899A0,
// 0x899E0)
void Dw3XlItemPictureEbx(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.ebx = Picture(ctx.ebx);
}

// [[hook]] at 0x89A9C, an item's picture drawn (edi)
void Dw3XlItemPictureEdi(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.edi = Picture(ctx.edi);
}

// Two 5 x 5 item grids, cell = item: the Item page (0x26A20; filled at 0x269B0 into 0x30C9E8, 25 dwords, the item or
// 25 when not owned, the "?"; cursor 0x30F514, 25 when on the equipped slots) and the item viewer the Database opens
// (0x1DDA0; filled at 0x7CA30 into 0x3FE578, cursor esi). They show 8 rows of 5 (the Xbox's 25 items, then
// XL's 27-41) through the same 5 x 5 window, which scrolls when the cursor moves past its top or bottom row (wrapping
// as the stock grids do). Their checks that took any item >= 25 as "no item" take only 25 (not owned) and 26 (an
// empty equipped slot): items_xbe.py makes those compares 0x2A and the hooks below jump for 25 and 26.
namespace {
constexpr uint32_t kCells = 25, kColumns = 5, kWindowRows = 5;
struct Grid {
    uint32_t cells;   // the 25 dwords
    uint32_t row;     // the window's top row
};
Grid g_page{0x30C9E8, 0}, g_viewer{0x3FE578, 0};
// the results' All Items view (0x7B0C0) blinks the battle's new items (byte 1 in 0x5B2300 by item): by cell, set here
// on each fill while that view is open, so the blink follows the scroll
constexpr uint32_t kViewerNew = 0x3FE5E0, kNewByItem = 0x5B2300;
bool g_viewer_new = false;

// both modes (XL on PS2 is one game: its items work in the original modes too; items_xbe.py gives both their data)
uint32_t Rows() { return (kStockItems + (kItems - kExtraFirst - 1) + kColumns - 1) / kColumns; }
// the item at a place in the full list (0-39): the Xbox's 0-24, then 27-41
uint32_t ListItem(uint32_t at) { return at < kStockItems ? at : at + 2; }

bool NoneItem(uint32_t item) { return item == kStockItems || item == kStockItems + 1; }

void Fill(const Grid& g) {
    for (uint32_t c = 0; c < kCells; c++) {
        uint32_t at = g.row * kColumns + c, item = kStockItems;
        if (at < Rows() * kColumns && ListItem(at) < kItems) {
            uint32_t i = ListItem(at);
            if (::kernel::G<uint8_t>(kNewOwned + 2 * i) != kStockItems) item = i;
        }
        ::kernel::W32(g.cells + 4 * c, item);
        if (&g == &g_viewer && g_viewer_new)
            ::kernel::W32(kViewerNew + 4 * c, item < kItems && !NoneItem(item) && ::kernel::G<uint8_t>(kNewByItem + item) == 1);
    }
}

// up and down in a grid, cursor in a register: the next cell, the window scrolling at its top or bottom row
void Up(Grid& g, uint32_t& cursor) {
    uint32_t last = Rows() - kWindowRows;
    if (cursor >= kColumns) cursor -= kColumns;
    else if (g.row > 0) g.row--, Fill(g);
    else g.row = last, Fill(g), cursor += kCells - kColumns;
}
void Down(Grid& g, uint32_t& cursor) {
    uint32_t last = Rows() - kWindowRows;
    if (cursor < kCells - kColumns) cursor += kColumns;
    else if (g.row < last) g.row++, Fill(g);
    else g.row = 0, Fill(g), cursor -= kCells - kColumns;
}

bool NoItem(uint32_t item) { return item == kStockItems || item == kStockItems + 1; }

struct XlEquip {
    uint32_t unit = 0;
    uint64_t mask = 0;     // bit n: the port's item n
    uint8_t level[64] = {};  // a stat item's level (the owned entry's second byte: the stat amount itself)
};
XlEquip g_xl_equip[4];   // players 1 and 2, then two Warrior bodyguards (WARRIOR ITEMS)

// ---- XL's own Item page grid (F1 "Item page: XL's 8 x 5 grid"; research side-session-notes xl_item_page_research.md)
// XL's Item page (SLUS 0x208C40, draw 0x209ED0) shows all 40 items at once, 8 x 5, cell = item (the Xbox's 0-24, then
// 27-41 here), no scrolling: cells 40 x 40 at (70 + 40 c, 181 + 40 r), the cursor's cell 50 x 50 at (-5, -5) and
// brighter (0x80 against 0x40) with a 50 x 50 pulsing frame; Up / Down +-8 and Left / Right in the row, wrapping. The
// rest (slots, equip, remove, its blink and fly, sounds, help) is the Xbox's page's own, which matches. The grid needs
// 40 cells where the Xbox keeps 25 (0x30C9E8, followed by other fields), so the cells live here and the page's reads
// of them are hooked. Off: the port's scrolling 5-wide grid.
constexpr uint32_t kXlCells = 40, kXlColumns = 8;
bool g_xl_grid_setting = true;
bool g_xl_grid = false;           // latched when the page opens
uint32_t g_xl_cells[kXlCells];    // the item shown in each cell (kStockItems: the "?")
uint32_t g_xl_packets = 0;        // 40 cell sprites x 2 buffers (0x160 each), made from the stock cell 0's
bool g_xl_packets_ready = false;

// the draw list keeps a packet's address masked with 0x9FFFFFFF (0xE7390): the cell packets need low memory, as
// src/game/xl_bg_page.cpp's (AllocSystem's addresses come out garbled: the crash of the first try)
bool XlPackets() {
    if (g_xl_packets) return true;
    uint32_t at = 0, size = (kXlCells * 0x160 + 0xFFF) & ~0xFFFu;
    uint32_t st = mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !at || at + size > 0x10000000u) {
        LOGW("items: no low memory for XL's grid (%08X at %08X): the scrolling grid stays", st, at);
        return false;
    }
    g_xl_packets = at;
    LOGI("items: XL's grid packets at %08X", at);
    return true;
}
uint32_t XlCellItem(uint32_t c) { return c < kXlCells ? g_xl_cells[c] : kStockItems; }

// the same 8 x 5 for the item viewer the Database opens and the results' All Items view (one list, 0x3FE578, drawn by
// 0x7C790): XL's Database viewer (dbase.bin 0x5AACD0, draw 0x5B2BC0) has 42 x 50 cells at (52 + 42 c, 108 + 50 r), the
// cursor's 52 x 60 at (-5, -5)
bool g_xl_view = false;
uint32_t g_xl_vcells[kXlCells];
uint32_t g_xl_vpackets = 0;        // 40 x 0x6E0 (picture + frame, 2 buffers), made from the stock cell 0's
bool g_xl_vpackets_ready = false;
bool XlViewPackets() {
    if (g_xl_vpackets) return true;
    uint32_t at = 0, size = (kXlCells * 0x6E0 + 0xFFF) & ~0xFFFu;
    uint32_t st = mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !at || at + size > 0x10000000u) {
        LOGW("items: no low memory for XL's viewer grid (%08X at %08X): the scrolling grid stays", st, at);
        return false;
    }
    g_xl_vpackets = at;
    return true;
}
void XlViewOpen() {
    g_xl_view = g_xl_grid_setting && XlViewPackets();
    if (!g_xl_view) return;
    for (uint32_t c = 0; c < kXlCells; c++) {
        uint32_t i = ListItem(c);
        g_xl_vcells[c] = i < kItems && ::kernel::G<uint8_t>(kNewOwned + 2 * i) != kStockItems ? i : kStockItems;
    }
    g_xl_vpackets_ready = false;
}
void XlGridOpen() {
    g_xl_grid = g_xl_grid_setting && XlPackets();
    if (!g_xl_grid) return;
    for (uint32_t c = 0; c < kXlCells; c++) {
        uint32_t i = ListItem(c);
        g_xl_cells[c] = i < kItems && ::kernel::G<uint8_t>(kNewOwned + 2 * i) != kStockItems ? i : kStockItems;
    }
    g_xl_packets_ready = false;   // the stock packets are rebuilt at each opening (0x26570)
}
}  // namespace

namespace dw3 {
bool& XlItemGridXl() { return g_xl_grid_setting; }
bool XlItemPageGrid() { return g_xl_grid; }      // (the mouse: src/game/menu_mouse.cpp)
bool XlItemViewerGrid() { return g_xl_view; }
}

// [[hook]] at 0x26A0E, the Item page's grid filled (0x269B0, at the page's entry): from the top
void Dw3XlItemGridFill(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page.row = 0;
    Fill(g_page);
    XlGridOpen();
}

// [[hook]] at 0x26B11, the cursor going into the grid at the slot's equipped item (ebx; 0 for none): the window
// scrolled so the item shows
void Dw3XlItemGridEnter(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t item = ::kernel::R32(0x30F500 + 4 * ctx.ebp), at = 0;
    if (item < kStockItems) at = item;
    else if (item > kExtraFirst && item < kItems) at = item - 2;
    if (g_xl_grid) {   // XL's grid: every item has its cell
        ctx.ebx = at;
        return;
    }
    uint32_t row = at / kColumns;
    g_page.row = row < kWindowRows ? 0 : row - (kWindowRows - 1);
    Fill(g_page);
    ctx.ebx = at - g_page.row * kColumns;
}

// [[hook]] at 0x26D5E, up pressed in the Item page's grid (cursor ebx; on_true 0x26E03, where the cursor is shown)
bool Dw3XlItemGridUp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_grid) {
        ctx.ebx = (ctx.ebx + kXlCells - kXlColumns) % kXlCells;
        return true;
    }
    Up(g_page, ctx.ebx);
    return true;
}

// [[hook]] at 0x26D90, down pressed (on_true 0x26E03)
bool Dw3XlItemGridDown(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_grid) {
        ctx.ebx = (ctx.ebx + kXlColumns) % kXlCells;
        return true;
    }
    Down(g_page, ctx.ebx);
    return true;
}

// [[hook]] at 0x7CA7E, the item viewer's grid filled (0x7CA30: the Database's viewer, and the results' item list)
void Dw3XlItemViewerFill(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_viewer.row = 0;
    g_viewer_new = false;   // the Database's viewer: no blink
    Fill(g_viewer);
    XlViewOpen();
}

// [[hook]] at 0x7B0E8, the results' All Items view marked its new items by cell (taking cell = item, 25 cells): by
// item instead, scrolling with the grid (its up / down: Dw3XlItemViewerUp / Down at 0x7B1F3 / 0x7B260)
void Dw3XlItemResultsNew(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_viewer_new = true;
    Fill(g_viewer);
    XlViewOpen();
}

// [[hook]]s at 0x1DEA4 and 0x1DED6, up and down in the Database's item viewer (cursor esi; on_true 0x1DF49), and at
// 0x7B1F3 / 0x7B260 in the results' All Items view (on_true 0x7B200 / 0x7B2B4)
bool Dw3XlItemViewerUp(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_view) {
        ctx.esi = (ctx.esi + kXlCells - kXlColumns) % kXlCells;
        return true;
    }
    Up(g_viewer, ctx.esi);
    return true;
}
bool Dw3XlItemViewerDown(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_xl_view) {
        ctx.esi = (ctx.esi + kXlColumns) % kXlCells;
        return true;
    }
    Down(g_viewer, ctx.esi);
    return true;
}

// [[hook]]s where the grids test an item for "none" (their compare made 0x2A): the Item page's 0x267E2 (esi, on_true
// 0x26822), 0x26843 (esi, on_true 0x2687F), 0x268A7 (ebx, after the compare and push edi; on_true 0x2699C), 0x26B81
// (eax, on_true 0x26B9E); the item viewer's 0x1DE3F (eax, on_true 0x1DE5E), 0x1DF60 (eax, on_true 0x1DF7F)
bool Dw3XlItemNoneEsi(X86Context& ctx, uint8_t* base) {
    (void)base;
    return NoItem(ctx.esi);
}
bool Dw3XlItemNoneEbx(X86Context& ctx, uint8_t* base) {
    (void)base;
    return NoItem(ctx.ebx);
}
bool Dw3XlItemNoneEax(X86Context& ctx, uint8_t* base) {
    (void)base;
    return NoItem(ctx.eax);
}

// [[hook]] at 0x2C3E4, the Personal page's equipped item names written (packet [ebp - 0x24]): tools\xl\items_xbe.py
// moved them to the packet's end, NAME_LETTERS + 1 letters each (27; the last always a blank); the old names' letters
// (0x33E0, 16 a slot, 0xD00 apart) are still drawn with the packet, so they become copies of that blank
void Dw3XlPersonalNames(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kNameLetters = 26;   // items_xbe.py NAME_LETTERS
    constexpr uint32_t kLetter = 0xD0, kOld = 0x33E0, kOldSlot = 0xD00, kNew = 0xA070,
                       kNewSlot = (kNameLetters + 1) * kLetter;
    uint32_t packet = ::kernel::R32(ctx.ebp - 0x24);
    for (uint32_t k = 0; k < 5; k++) {
        const void* blank = ::kernel::HostPtr(packet + kNew + k * kNewSlot + kNameLetters * kLetter);
        for (uint32_t g = 0; g < 16; g++)
            std::memcpy(::kernel::HostPtr(packet + kOld + k * kOldSlot + g * kLetter), blank, kLetter);
    }
}

// The battle's equipped items (0x13170: each of the player's 5, 0xE7610 adds its stats and effect bit to the unit's
// mask at + 0x280) skipped any item >= 25 (cmp al, 25; jae): items_xbe.py makes the compare 42 and this hook skips
// only 25 and 26 (at 0x13177, on_true 0x13193)
bool Dw3XlItemNoneAl(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t item = ctx.eax & 0xFF, p = ctx.edi / 0x78;
    if (NoItem(item)) return true;
    if (item > kExtraFirst && item < kItems && p < 2) {
        XlEquip& e = g_xl_equip[p];
        e.mask |= 1ull << item;
        e.level[item] = ::kernel::G<uint8_t>(kNewOwned + 2 * item + 1);
        // XL's Mountain Quiver (XL 25, here 27; XL 0x1950B0): arrows + its level, after the 20 a player starts with
        if (item == 27) ::kernel::G<uint16_t>(ctx.esi + 0x260) = uint16_t(::kernel::G<uint16_t>(ctx.esi + 0x260) + e.level[item]);
    }
    return false;
}

// XL's items equipped by each player's unit (only players have items on the Xbox): the battle's equipped-item loop
// (0x13170, player info edi = player * 0x78, unit esi) is skipped in VS and Challenge and with flag 0x10 of
// 0x3E4BC4, so [[hook]] at 0x13126, before those tests: a fresh list for this unit
void Dw3XlEquipClear(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = ctx.edi / 0x78;
    if (ctx.edi % 0x78 == 0 && p < 2) g_xl_equip[p] = XlEquip{ctx.esi, 0};
    if (ctx.edi == 0) g_xl_equip[2] = g_xl_equip[3] = XlEquip{};   // (player 1 spawns first: last battle's warriors gone)
}

// PC OPTIONS > WARRIOR ITEMS (the user, 4 Dec 2026; F1 "Warrior bodyguard: own weapon + items"): a Warrior bodyguard
// fights with its officer's own weapon and 5 equipped items, as the officer does when played. The Xbox's warrior path
// (0x13339-0x1344D) gives it the record's life / Musou / attack / defense (0x263D48 + officer * 0x24) and applies its
// weapon by id through 0xE7830, which for weapons below 0x59 gives no attributes (4th weapons: the NPC preset's), and
// no items. The player's path (0x13141-0x1319B) applies the owned weapon's record (0xE77F0, 0x640000 + id * 16: its
// attributes and effect bits) and each of the 5 items (0xE7610, the owned entry 0x5B2000 + item * 2: stat or effect
// bit in + 0x280), skipped in modes 9 / 10 and with flag 0x10 of 0x3E4BC4; the same here, with the record's weapon
// (+6) and items (+7..+0xB) and XL's items 27-41 listed for XlHasItem as Dw3XlItemNoneAl does for players.
// [[hook]] at 0x13427 (unit esi, edi = officer * 0x24; 0x18 bytes of the path's arguments on the stack): on_true
// 0x13435, past the 0xE7830 call, esp as if its 2 arguments were pushed (0x13435's add esp, 0x20 takes them).
namespace {
bool g_warrior_items = false;
}
namespace dw3 {
bool& WarriorItems() { return g_warrior_items; }
}
bool Dw3WarriorItems(X86Context& ctx, uint8_t* base) {
    (void)base;
    using ::kernel::G;
    if (!g_warrior_items || (G<uint8_t>(0x3E4BC4) & 0x10)) return false;
    const uint16_t mode = ::kernel::R16(0x411928);
    if (mode == 9 || mode == 10 || ctx.edi % 0x24 || ctx.edi / 0x24 >= 0x29) return false;
    const uint32_t unit = ctx.esi, officer = ctx.edi / 0x24, rec = 0x263D48 + ctx.edi;
    const uint8_t weapon = G<uint8_t>(unit + 0x257);   // the record's (+6), or a better one (guard_level.cpp)
    const uint8_t atk0 = G<uint8_t>(unit + 0x25A), def0 = G<uint8_t>(unit + 0x25B);
    const uint16_t life0 = G<uint16_t>(unit + 0x230), musou0 = G<uint16_t>(unit + 0x262);
    // the weapon: its owned record when the save has it (a record's + 0xB is 0xAB for a weapon not owned), else as stock
    const bool owned = weapon < 0xAB && G<uint8_t>(0x640000 + 16 * weapon + 0xB) != 0xAB;
    if (owned) ::kernel::CallGuest(ctx, 0xE77F0, {unit, 0x640000 + 16u * weapon});
    else ::kernel::CallGuest(ctx, 0xE7830, {unit, uint32_t(weapon)});
    // its own slot in the XL item list (two warriors at most: one a player)
    XlEquip& e = g_xl_equip[2 + (g_xl_equip[2].unit && g_xl_equip[2].unit != unit ? 1 : 0)];
    e = XlEquip{unit, 0};
    uint8_t items[5];
    for (uint32_t i = 0; i < 5; i++) {
        const uint32_t item = items[i] = G<uint8_t>(rec + 7 + i);
        if (item >= kItems || NoItem(item)) continue;
        ::kernel::CallGuest(ctx, 0xE7610, {unit, kNewOwned + 2 * item});
        if (item > kExtraFirst) {
            e.mask |= 1ull << item;
            e.level[item] = G<uint8_t>(kNewOwned + 2 * item + 1);
            if (item == 27) G<uint16_t>(unit + 0x260) = uint16_t(G<uint16_t>(unit + 0x260) + e.level[item]);
        }
    }
    // a byte stat past 255 would wrap round: kept at 255
    if (G<uint8_t>(unit + 0x25A) < atk0) G<uint8_t>(unit + 0x25A) = 0xFF;
    if (G<uint8_t>(unit + 0x25B) < def0) G<uint8_t>(unit + 0x25B) = 0xFF;
    LOGI("warrior items: officer %u, weapon %u (%s), items %u %u %u %u %u: life %u->%u, musou %u->%u, attack %u->%u, "
         "defense %u->%u", officer, weapon, owned ? "owned record" : "by id", items[0], items[1], items[2], items[3],
         items[4], life0, G<uint16_t>(unit + 0x230), musou0, G<uint16_t>(unit + 0x262), atk0, G<uint8_t>(unit + 0x25A),
         def0, G<uint8_t>(unit + 0x25B));
    ctx.esp -= 8;
    return true;
}

namespace dw3 {
// a stat item's level on the unit (0: not equipped)
uint32_t XlItemLevel(uint32_t unit, uint32_t item) {
    if (!unit || item >= 64) return 0;
    for (const XlEquip& e : g_xl_equip)
        if (e.unit == unit) return (e.mask >> item) & 1 ? e.level[item] : XlWeaponItemLevel(unit, item);
    return XlWeaponItemLevel(unit, item);   // a 5th weapon's attribute (Meat Bun, Charge)
}

// the unit has the port's item `item` (27-41) equipped
bool XlHasItem(uint32_t unit, uint32_t item) {
    if (!unit || item >= 64) return false;
    for (const XlEquip& e : g_xl_equip)
        if (e.unit == unit) return ((e.mask >> item) & 1) || XlWeaponHasItem(unit, item);
    return XlWeaponHasItem(unit, item);   // a 5th weapon's built-in item (Divine Helm, Musou Armor, ...)
}
}  // namespace dw3

// XL's Scroll of Accuracy (XL item 29, here 31; its effect bit here 0x40000000, the mask's bits 0x10000000 and
// 0x20000000 being the Xbox's own): "Attack x2 but defense drops after getting knocked down". As XL does (SLUS
// 0x142854, 0x152050, 0x103BA8, 0x153050, 0x15E690): when the unit is knocked down (the routine that checks the
// near-death items, 0x6B730) with the scroll equipped and none of attack up (state + 0x1A8 bit 4), defense up (bit 8)
// or the scroll's state, the state starts for 600 frames (750 with The Art of War, bit 0x10000), with the power-up
// sound and flash; while it lasts the unit deals double damage (not with attack up, nor to a target with defense up)
// and takes double damage (not with defense up or attack up), glows as with attack up and fills attack up's meter under the life bar (XL 0x1CF860). XL keeps the state in the
// unit (flag 0x2000, timer + 0x27C); here it is kept beside it. Its message over the unit is XL's code 0x19 ("Attack x2
// 10 Secs").
namespace {
constexpr uint32_t kScrollBit = 0x40000000, kArtOfWarBit = 0x10000;
constexpr uint32_t kMask = 0x280, kState = 0x1A8, kAttackUp = 4, kDefenseUp = 8;
struct Scroll {
    int left, total;   // frames
};
std::unordered_map<uint32_t, Scroll> g_scroll;   // unit -> its state
uint32_t g_knocked = 0;                         // the unit on the knocked-down path this call (0x6B730)
bool ScrollOn(uint32_t unit) {
    auto it = g_scroll.find(unit);
    return it != g_scroll.end() && it->second.left > 0;
}
}  // namespace
namespace dw3 {
bool HuTaoAttackShown(uint32_t unit);   // src/game/hutao.cpp: attack up is only shown (Versus Mode), it does nothing
bool XlScrollOn(uint32_t unit) { return ScrollOn(unit); }
}  // namespace dw3
namespace {
uint32_t PowerState(uint32_t unit) {
    return ::kernel::R32(unit + kState) & ~(dw3::HuTaoAttackShown(unit) ? kAttackUp : 0u);
}
}  // namespace

// [[hook]] at 0x6B730, the start of the knocked-down path, where the near-death items are checked (unit esi)
void Dw3XlScrollKnocked(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_knocked = ctx.esi;
}

// [[hook]] at 0x6B7B1, past the near-death items: a tail many of the routine's paths share, so the scroll starts only
// when this call came through 0x6B730 (unit esi)
void Dw3XlScrollTrigger(X86Context& ctx, uint8_t* base) {
    (void)base;
    bool knocked = g_knocked == ctx.esi;
    g_knocked = 0;
    if (!knocked) return;
    uint32_t unit = ctx.esi, mask = ::kernel::R32(unit + kMask), state = PowerState(unit);
    if (!(mask & kScrollBit) || (state & (kAttackUp | kDefenseUp)) || ScrollOn(unit)) return;
    int frames = (mask & kArtOfWarBit) ? 750 : 600;
    g_scroll[unit] = {frames, frames};
    // the power-up's sound and flash, as the near-death items' (0x6B798)
    ::kernel::CallGuest(ctx, ::kernel::G<uint8_t>(unit + 0x242) ? 0x4DF40 : 0x4DF70, {unit + 0x160});
    // and XL's message over the unit, "Attack x2 10 Secs" (code 0x19: items_xbe.py adds its row to the message table)
    ::kernel::CallGuest(ctx, 0x7E010, {0x19, unit});
    LOGI("items: Scroll of Accuracy on (%d frames)", frames);
}

// [[hook]] at 0x14C99, a hit's damage (eax) past attack up and defense up (attacker edi, target esi)
void Dw3XlScrollDamage(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t attacker = PowerState(ctx.edi), target = PowerState(ctx.esi);
    int32_t damage = int32_t(ctx.eax);
    if (!(attacker & kAttackUp) && !(target & kDefenseUp) && ScrollOn(ctx.edi)) damage *= 2;
    if (!(target & (kDefenseUp | kAttackUp)) && ScrollOn(ctx.esi)) damage *= 2;
    ctx.eax = uint32_t(damage);
}

// [[hook]] at 0x8A9DF, a unit's power-up glow (unit ebx): the scroll's state glows as attack up does, by its time
// (on_true 0x8A9F3 with ecx the frames left, as from + 0x210)
bool Dw3XlScrollGlow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((::kernel::R32(ctx.ebx + kState) & kAttackUp) || !ScrollOn(ctx.ebx)) return false;
    ctx.ecx = uint32_t(int32_t(int16_t(g_scroll[ctx.ebx].left)));
    return true;
}

// [[hook]] at 0x793F0, a unit's power-up timers counted down (unit [esp + 4])
void Dw3XlScrollTick(X86Context& ctx, uint8_t* base) {
    (void)base;
    auto it = g_scroll.find(::kernel::R32(ctx.esp + 4));
    if (it != g_scroll.end() && it->second.left > 0 && --it->second.left == 0) LOGI("items: Scroll of Accuracy off");
    dw3::XlComboFrame(::kernel::R32(ctx.esp + 4));   // a player's combo grade (src/game/xl_combo.cpp)
}

// [[hook]] at 0x793D0, a unit's power-up timers cleared (unit [esp + 4])
void Dw3XlScrollReset(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_scroll.erase(::kernel::R32(ctx.esp + 4));
    dw3::XlComboReset(::kernel::R32(ctx.esp + 4));
}

// [[hook]] at 0xB17A1, the HUD's power-up meters filled (0xB16F7: attack up, defense up, speed up; record ecx, unit
// ebp): without attack up, the scroll's state fills attack up's meter (record + 0x20, 60 full) and blinks it in its last
// third (+ 0x2C), as XL does
void Dw3XlScrollMeter(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((::kernel::R32(ctx.ebp + kState) & kAttackUp) || !ScrollOn(ctx.ebp)) return;
    const Scroll& sc = g_scroll[ctx.ebp];
    int total = sc.total < 1 ? 1 : sc.total, left = sc.left < total ? sc.left : total;
    ::kernel::W32(ctx.ecx + 0x20, uint32_t(left * 60 / total));
    ::kernel::W32(ctx.ecx + 0x2C, ::kernel::R32(ctx.ecx + 0x2C) + (left * 3 < total ? 4 : 1));
}

// XL's Musou Armor (item 41 here) shows its "?" tinted by the combo points total until it is earned (XL 0x20A0F8 on the
// Item page, dbase.bin 0x5B2E64): under 25000 as is, then blue, yellow and red by 25000 steps, pulsing with the grid's
// 64-frame blink (brightness b, pulse a = b at the top of the blink: blue R = G = 1.5a, B = 1.5b; yellow R = G = 1.5b,
// B = 1.5a; red R = 1.5b, G = B = 1.5a)
namespace {
void TintArmorSprite(uint32_t sprite, uint32_t blink);
void MusouArmorTint(const Grid& g, uint32_t cell, uint32_t sprite, uint32_t blink) {
    constexpr uint32_t kArmor = 41;
    uint32_t at = g.row * kColumns + cell;
    if (::kernel::R32(g.cells + 4 * cell) != kStockItems || at >= Rows() * kColumns || ListItem(at) != kArmor) return;
    TintArmorSprite(sprite, blink);
}
void TintArmorSprite(uint32_t sprite, uint32_t blink) {
    uint32_t total = dw3::XlComboTotal();
    if (total < 25000 || total >= 99999) return;
    int b = ::kernel::G<uint8_t>(sprite), t = int(blink & 63);
    int a = (t < 32 ? t : 64 - t) * b / 32;
    int hi = std::min(b * 3 / 2, 255), lo = std::min(a * 3 / 2, 255);
    int r = lo, gr = lo, bl = hi;   // blue
    if (total >= 75000) r = hi, gr = lo, bl = lo;        // red
    else if (total >= 50000) r = hi, gr = hi, bl = lo;   // yellow
    ::kernel::G<uint8_t>(sprite) = uint8_t(r);
    ::kernel::G<uint8_t>(sprite + 1) = uint8_t(gr);
    ::kernel::G<uint8_t>(sprite + 2) = uint8_t(bl);
}
}  // namespace

// [[hook]] at 0x25F7A, an Item page cell's colour set (cell [ebp - 0x28], its sprite [ebp - 4], colour at + 0x80; the
// page's blink 0x310064)
void Dw3XlArmorTintPage(X86Context& ctx, uint8_t* base) {
    (void)base;
    MusouArmorTint(g_page, ::kernel::R32(ctx.ebp - 0x28), ::kernel::R32(ctx.ebp - 4) + 0x80, ::kernel::R32(0x310064));
}

// [[hook]] at 0x7C8C1, a Database item viewer cell's colour set (cell edi, its sprite esi, colour at + 0x80; the
// viewer's blink 0x3FE548)
void Dw3XlArmorTintViewer(X86Context& ctx, uint8_t* base) {
    (void)base;
    MusouArmorTint(g_viewer, ctx.edi, ctx.esi + 0x80, ::kernel::R32(0x3FE548));
}

// XL's Master's Cloak (XL item 37, here 39): "automatic mid-air evade". XL's air recovery (0x141880 at 0x141980; the
// Xbox's 0x69F60, from 0x6B04C after the air-hit test) needs jump pressed; XL also takes a living unit with the
// cloak. [[hook]] at 0x69F7A, the jump test (unit ecx; on_true 0x69F83, the recovery)
bool Dw3XlCloakEvade(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ::kernel::G<uint8_t>(ctx.ecx + 0x24A) == 0 && dw3::XlHasItem(ctx.ecx, 39);
}

// XL's Mountain Pouch (XL 26, here 28): "Meat Bun Recovery", a player's food heals its level more (XL 0x152E00).
// [[hook]] at 0x79580, the food pickup's entry (amount [esp+4], unit [esp+8])
void Dw3XlPouch(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t unit = ::kernel::R32(ctx.esp + 8);
    if (!unit || ::kernel::G<uint8_t>(unit + 0x242) != 0) return;
    uint32_t lv = dw3::XlItemLevel(unit, 28);
    if (lv) ::kernel::W32(ctx.esp + 4, ::kernel::R32(ctx.esp + 4) + lv);
    LOGI("items: food %d for the player (Mountain Pouch level %u)", int32_t(::kernel::R32(ctx.esp + 4)), lv);
}

// XL's Bronze Flask (XL 27, here 29): "Charge", a hit with flag bit 0 (the charge attacks, a guess) deals level * 0.2 / 30
// more (XL 0x102C0C, multiplier + 0x278). [[hook]] at 0x1542F (damage edi, attacker [ebp+8], hit info ebx)
void Dw3XlFlask(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!(::kernel::R32(ctx.ebx + 4) & 1)) return;
    uint32_t lv = dw3::XlItemLevel(::kernel::R32(ctx.ebp + 8), 29);
    if (lv) ctx.edi = uint32_t(int32_t(float(int32_t(ctx.edi)) * (1.0f + float(lv) * 0.2f / 30.0f)));
}

// XL's Divine Helm (XL 28, here 30): "no dizziness after strong attacks", the dizzy reaction (0x1F) becomes 0x11 (XL
// 0x102ECC). [[hook]] at 0x155D4 (reaction edx and [esp+0x18], target esi)
void Dw3XlHelm(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edx == 0x1F && dw3::XlHasItem(ctx.esi, 30)) ctx.edx = 0x11, ::kernel::W32(ctx.esp + 0x18, 0x11);
}

// The random stat box (0xC7B10, type 0) picks from items 0-12; XL's from 0-12 and its three stat items (0x1D0500). The
// total now runs to item 29's weight (items_xbe.py): [[hook]] at 0xC7BB0, past item 12 (eax 13, ebx 12): 27-29 by
// their running weights (info 0x5B2100, 8 bytes an item, weight at + 5; roll edi)
void Dw3XlStatBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ebx != 0xC || ctx.eax != 0xD) return;
    for (uint32_t i = 27; i <= 29; i++)
        if (int32_t(ctx.edi) < int32_t(::kernel::G<uint8_t>(0x5B2100 + 8 * i + 5)) || i == 29) {
            ctx.eax = i, ctx.ecx = 0x5B2100 + 8 * i;
            return;
        }
}

// ---- XL's combat items (notes in the shared notes folder, items_combat.md) ----
// XL's Lightning Bow (XL 32, here 34): "lightning arrows". An arrow of an owner with the bow gets flag 0x100 (XL
// 0x1E9810; over Fire Arrows' 0x10), and on a hit the target gets the lightning element (state 0x40; fire is 0x20; XL
// 0x1E8D60). XL's spark trail on the arrow (0x1E9B80) is not ported.
// [[hook]] at 0x31628, an arrow made (projectile esi, owner edx; on_true 0x3164B, the return with eax = esi)
bool Dw3XlBowArrow(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlHasItem(ctx.edx, 34)) return false;
    ::kernel::G<uint16_t>(ctx.esi + 0x5C) = uint16_t(::kernel::G<uint16_t>(ctx.esi + 0x5C) | 0x100);
    ::kernel::G<uint8_t>(ctx.esi + 0x59) = 0xFF;
    ctx.eax = ctx.esi;
    return true;
}
// [[hook]] at 0x31C14, an arrow's hit (arrow + 0x40 in ebx; the target's record esi, its unit at + 0xB8)
void Dw3XlBowHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if ((::kernel::G<uint16_t>(ctx.ebx + 0x1C) & 0x110) != 0x100) return;
    uint32_t unit = ::kernel::R32(ctx.esi + 0xB8);
    if (unit) ::kernel::W32(unit + 0x1A8, ::kernel::R32(unit + 0x1A8) | 0x40);
}

// XL's Seal of Darkness (XL 33, here 35): "Imperial Seal x2", the Imperial Seal's power-up (timer index 2) lasts twice
// as long (XL 0x152C70). [[hook]] at 0x7969C, its time about to be stored (cx; index edi, unit esi)
void Dw3XlSeal(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi != 2 || !dw3::XlHasItem(ctx.esi, 35)) return;
    ctx.ecx = (ctx.ecx & 0xFFFF0000u) | uint16_t(int16_t(ctx.ecx & 0xFFFF) * 2);
}

// XL's Divine Gauntlet (XL 36, here 38): "Attack x2 item hits through guard". As XL (0x102930): a guarded hit from an
// attacker with attack up (or the Scroll of Accuracy's state) still takes damage / 10, 1 at most, never the last life
// point. [[hook]]s at 0x152EC and 0x1533F, the guard path's two exits (attacker [ebp+8], target esi, damage edi)
void Dw3XlGauntlet(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t a = ::kernel::R32(ctx.ebp + 8);
    if (!a || !dw3::XlHasItem(a, 38) || !((PowerState(a) & kAttackUp) || ScrollOn(a))) return;
    int d = int(int32_t(ctx.edi)) / 10, chip = d < 2 ? d : 1;
    if (chip <= 0) return;
    ::kernel::CallGuest(ctx, 0x69820, {ctx.esi, uint32_t(-chip)});
    if (::kernel::G<int16_t>(ctx.esi + 0x22C) <= 0) ::kernel::G<int16_t>(ctx.esi + 0x22C) = 1;
}

// XL's Legendary Scroll (XL 38, here 40): "Musou hits through guard". A Musou hit (attack flags 0x80000C) on a guard
// always gets the heavy guard recoil (0x31), past the Buckler and small-damage tests (XL 0x1028A8); and as XL
// (0x1403D0) a Musou drains its gauge twice as fast with it.
// [[hook]] at 0x152F1 (attack info ebx, attacker [ebp+8]; on_true 0x1530D, the recoil 0x31)
bool Dw3XlScrollGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    return (::kernel::R32(ctx.ebx + 4) & 0x80000C) && dw3::XlHasItem(::kernel::R32(ctx.ebp + 8), 40);
}
// [[hook]] at 0x6A41B, a Musou's gauge drained a point (gauge eax, unit esi)
void Dw3XlScrollDrain(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlHasItem(ctx.esi, 40)) ctx.eax -= 1;
}

// XL's Musou Armor (XL 39, here 41): "no knockback from arrows", an arrow's hit gets no reaction, as the Gold Harness
// gives on horseback (XL 0x1030B8). [[hook]] at 0x15747, an arrow's hit (target esi; on_true 0x15763, no reaction)
bool Dw3XlArmorArrows(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::XlHasItem(ctx.esi, 41);
}

// XL's Imperial Harness (XL 30, here 32): "run over all enemies with any horse". A horse tramples only targets whose
// class is at least its power (plain horses 8: none); XL lets its rider with the harness trample any (0x1D6E64).
// [[hook]] at 0x7917E, that test (horse ebx, its rider at + 0x210; on_true 0x7918B, the trample)
bool Dw3XlImperialHarness(X86Context& ctx, uint8_t* base) {
    (void)base;
    return dw3::XlHasItem(::kernel::R32(ctx.ebx + 0x210), 32);
}

// XL's Marching Drum (XL 35, here 37): "unit morale rises faster", the enemy side's morale loss from a kill doubles
// while either player has it (XL 0x1BB748, 0x18C0FC). [[hook]]s at the morale calls 0x124F0, 0x1250A, 0xDA768,
// 0xDA77E (0x86FB0(side [esp], unit [esp+4], delta [esp+8]))
void Dw3XlDrum(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.esp) == 0) return;   // the players' side
    for (uint32_t p = 0; p < 2; p++) {
        if (dw3::XlHasItem(::kernel::R32(0x5428B8 + p * 0x60 + 0x24), 37)) {
            ::kernel::W32(ctx.esp + 8, uint32_t(int32_t(::kernel::R32(ctx.esp + 8)) * 2));
            return;
        }
    }
}

// ---- XL's Beast Harness (XL 34, here 36): "shows the position of the last horse you rode" (XL 0x15F960 / 0x1604E8 /
// 0x1630E0). On the minimap, a green star at the horse whose last
// rider (horse + 0x214, set on mounting) is the player, while the player is on foot, within 5000; fading out from
// 4000. XL's icon is not in the Xbox's HUD sheet: xl\runan\beast_icon.tm2 (tools/xl/port_musou_battles.py). Its
// place as the minimap's dots (0x8FCB0): the offset scaled by the zoom's S, through the minimap's matrix
// (XGVec4Transform 0xF33CE), corners at 1.5 x the dots' half size H. On the big map (XL 0x161D20, 0x15EF28) wherever the
// horse is, as bright as the map, placed as its dots (0x8EB00).
namespace {
constexpr uint32_t kMapBlock = 0x423A80, kMapBlockSize = 0x17650, kHorses = 0x221710, kHorseSize = 0x230;
constexpr uint32_t kBhPackets = 0x63C000, kBhPacketSize = 0xC0;   // low memory (28-bit draw chain): Xtreme menu rows' spare
struct Beast {
    bool tried = false;
    std::vector<uint8_t> file;
    uint32_t scratch = 0, tex[2] = {};   // tex: the kept picture's register (src/game/own_pictures.cpp)
    bool show[2] = {};
} g_bh;

// Setup of v1.0 and v1.0.1 left out the star's first 8 of 24 columns, and an update doesn't run it again: such a picture
// (4 bits, 32 x 32, nothing in columns 16 to 23) is moved into place, its missing side the other one's mirror image
void WholeBeastStar(std::vector<char>& d) {
    if (d.size() < 64 + 32 * 32 / 2) return;
    auto at = [&](int x, int y) -> char& { return d[64 + (y * 32 + x) / 2]; };
    auto get = [&](int x, int y) { return (uint8_t(at(x, y)) >> (x & 1) * 4) & 15; };
    auto set = [&](int x, int y, int v) { at(x, y) = char((uint8_t(at(x, y)) & (x & 1 ? 0x0F : 0xF0)) | v << (x & 1) * 4); };
    for (int y = 0; y < 24; y++)
        for (int x = 16; x < 24; x++)
            if (get(x, y)) return;
    for (int y = 0; y < 24; y++) {
        for (int x = 23; x >= 8; x--) set(x, y, get(x - 8, y));
        for (int x = 0; x < 8; x++) set(x, y, get(23 - x, y));
    }
    LOGI("items: Beast Harness star of an older Setup made whole");
}

bool BeastTexture() {
    if (!g_bh.tried) {
        g_bh.tried = true;
        std::ifstream f(dw3::XlRunanFile("beast_icon.tm2"), std::ios::binary);
        std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (d.size() < 64) {
            LOGW("items: beast_icon.tm2 missing, no Beast Harness marker");
            return false;
        }
        WholeBeastStar(d);
        g_bh.scratch = mem::AllocSystem(64, 16);
        g_bh.file.assign(d.begin(), d.end());
    }
    return !g_bh.file.empty() && g_bh.scratch && dw3::KeepPicture(dw3::OwnPicture::BeastStar, 0, g_bh.file, g_bh.tex);
}

float Fl(uint32_t a) { return ::kernel::G<float>(a); }

// the last horse a player's character on foot rode, 0 none to show
uint32_t LastHorse(uint32_t unit) {
    if (!unit || ::kernel::G<uint8_t>(unit + 0x24A) || ::kernel::R32(unit + 0x38) || !dw3::XlHasItem(unit, 36)) return 0;
    uint32_t horses = ::kernel::R32(kHorses), horse = 0;
    for (uint32_t i = 0; horses && i < 40; i++)
        if (::kernel::R32(horses + i * kHorseSize + 0x214) == unit) horse = horses + i * kHorseSize;
    return horse;
}
// player p's packet for this frame: the star with its middle at cx, cy
uint32_t BeastPacket(uint32_t p) { return kBhPackets + (p * 2 + (::kernel::R32(0x5982A0) & 1)) * kBhPacketSize; }
void BeastStar(X86Context& ctx, uint32_t p, uint32_t zoom, float cx, float cy, int alpha) {
    const uint32_t pk = BeastPacket(p), sp = pk + 0x10;
    const float hx = 1.5f * Fl(0x23ACB8 + zoom), hy = 1.5f * Fl(0x23ACBC + zoom);
    ::kernel::CallGuest(ctx, 0xC8B60, {pk, 0xA0 / 16});
    ::kernel::CallGuest(ctx, 0xC9460, {sp, g_bh.tex[0], g_bh.tex[1], 0, 0, 0xFFE0, 0, 0, 24, 24, 2, 0, 1});
    ::kernel::G<uint16_t>(sp + 0x80) = uint16_t(int((cx - hx) * 16)), ::kernel::G<uint16_t>(sp + 0x82) = uint16_t(int((cy - hy) * 16));
    ::kernel::G<uint16_t>(sp + 0x90) = uint16_t(int((cx + hx) * 16)), ::kernel::G<uint16_t>(sp + 0x92) = uint16_t(int((cy + hy) * 16));
    ::kernel::G<uint8_t>(sp + 0x73) = uint8_t(std::min(alpha, 128));
}
}  // namespace
namespace dw3 {
// player p's star on a big map (its block, already placed) into a draw chain
void XlBeastOnBigMap(X86Context& ctx, uint32_t blk, uint32_t chain, uint32_t p, uint32_t unit) {
    const uint32_t horse = p < 2 ? LastHorse(unit) : 0;
    const int alpha = int(::kernel::G<uint8_t>(blk + 0x1760C)) * 128 / 30;
    if (!horse || alpha <= 0 || !BeastTexture()) return;
    const uint32_t zoom = ::kernel::G<uint8_t>(blk + 0x1760F) * 0x3C;
    const float cx = Fl(0x23ACC0 + zoom) * Fl(horse + 0x160) + Fl(0x23ACDC + zoom) + Fl(blk + 0x10);
    const float cy = Fl(0x23ACC4 + zoom) * (80000.0f - Fl(horse + 0x168) + Fl(blk + 0x1C) * 500.0f) + Fl(0x23ACE0 + zoom) - Fl(blk + 0x14);
    static uint32_t said[2] = {};
    if (said[p] != horse) LOGI("items: Beast Harness, player %u's horse on the big map, %.0f, %.0f", p + 1, Fl(horse + 0x160), Fl(horse + 0x168));
    said[p] = horse;
    BeastStar(ctx, p, zoom, cx, cy, alpha);
    ::kernel::CallGuest(ctx, 0xE7390, {chain, BeastPacket(p), 0xA0 / 16 + 1, 0, 0, 0});
}
}  // namespace dw3

// [[hook]] at 0x9040E, the minimap's dots placed (0x8FF00: block ebx, its matrix at esp + 0x30): the marker's packet
void Dw3XlBeastFill(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t blk = ctx.ebx, p = (blk - kMapBlock) / kMapBlockSize;
    if (blk < kMapBlock || (blk - kMapBlock) % kMapBlockSize || p > 1) return;
    g_bh.show[p] = false;
    uint32_t unit = ::kernel::R32(blk + 0x14C68);
    const uint32_t horse = ::kernel::G<uint8_t>(blk + 0x14C71) ? LastHorse(unit) : 0;
    if (!horse) return;
    const float dx = Fl(horse + 0x160) - Fl(blk), dz = Fl(horse + 0x168) - Fl(blk + 8), d2 = dx * dx + dz * dz;
    if (d2 >= 25e6f || !BeastTexture()) return;
    uint32_t zoom = ::kernel::G<uint8_t>(blk + 0x1760F) * 0x3C, fade = ::kernel::G<uint8_t>(blk + 0x1760C);
    uint32_t v = g_bh.scratch, out = g_bh.scratch + 16;
    ::kernel::G<float>(v) = dx * Fl(0x23ACC8 + zoom);
    ::kernel::G<float>(v + 4) = -dz * Fl(0x23ACCC + zoom);
    ::kernel::G<float>(v + 8) = 0, ::kernel::G<float>(v + 12) = 1;
    ::kernel::CallGuest(ctx, 0xF33CE, {out, v, ctx.esp + 0x30});
    const float cx = Fl(out), cy = Fl(out + 4);
    float k = d2 < 16e6f ? 1.0f : std::max(0.0f, (5000.0f - std::sqrt(d2)) / 1000.0f);
    int alpha = int(128.0f * k * float(fade) / 30.0f);
    if (alpha <= 0) return;
    BeastStar(ctx, p, zoom, cx, cy, alpha);
    g_bh.show[p] = true;
}

// [[hook]] at 0x908C7, the normal minimap's player arrows about to be drawn (block ebx, draw chain [ebp - 0xC]): the
// marker under them
void Dw3XlBeastDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t blk = ctx.ebx, p = (blk - kMapBlock) / kMapBlockSize;
    if (blk < kMapBlock || (blk - kMapBlock) % kMapBlockSize || p > 1 || !g_bh.show[p]) return;
    ::kernel::CallGuest(ctx, 0xE7390, {::kernel::R32(ctx.ebp - 0xC), BeastPacket(p), 0xA0 / 16 + 1, 0, 0, 0});
}

// [[hook]] at 0x90922, the big map's player arrows about to be drawn (block ebx, draw chain [ebp - 0xC]): the star under
// them, while the player's own is shown
void Dw3XlBeastBigMap(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t blk = ctx.ebx, p = (blk - kMapBlock) / kMapBlockSize;
    if (blk < kMapBlock || (blk - kMapBlock) % kMapBlockSize || p > 1 || !::kernel::G<uint8_t>(blk + 0x14C5D)) return;
    dw3::XlBeastOnBigMap(ctx, blk, ::kernel::R32(ctx.ebp - 0xC), p, ::kernel::R32(blk + 0x14C68));
}

// XL's battle-performance bonus to a random stat box's rank (XL 0x1526E4-0x1527E0): (15 x Perfects + 5 x Greats) /
// max(seconds, 300) of 0.13 or more: + 2 rows, of 0.06 or more: + 1 (the rows' clamp to 13 is in 0xC7B10 /
// 0xC7A80, items_xbe.py). The Xbox's pickups are one list for both players: the better of the two.
// [[hook]] at 0x797C6, a random stat box picked up (rank eax about to be pushed)
void Dw3XlStatBoxBonus(X86Context& ctx, uint8_t* base) {
    (void)base;
    float seconds = std::max(float(::kernel::R32(0x411798)) / 60.0f, 300.0f), best = 0;
    for (int p = 0; p < 2; p++) {
        int perfects, greats;
        dw3::XlComboCounts(p, perfects, greats);
        best = std::max(best, float(15 * perfects + 5 * greats) / seconds);
    }
    if (best >= 0.13f) ctx.eax += 2;
    else if (best >= 0.06f) ctx.eax += 1;
}

// [[hook]] at 0x23F20, the pause menu's Personal page lists what it browses (player eax: page 0 the character, then each
// equipped slot + 0x66..+ 0x6A of the battle's player 0x4117B8 + 0x78 p that holds an item; count at 0x2BEB38, the
// slots after it). The game skipped items >= 25, so XL's had no page (on_true 0x23FAF, its ret)
bool Dw3XlPersonalPages(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kList = 0x2BEB38;
    uint32_t player = 0x4117B8 + ctx.eax * 0x78, n = 1;
    for (uint32_t k = 0; k < 5; k++) {
        uint8_t item = ::kernel::G<uint8_t>(player + 0x66 + k);
        if (!NoItem(item) && item < kItems) ::kernel::W32(kList + 4 * n++, k);
    }
    ::kernel::W32(kList, n);
    return true;
}

// ---- XL's 8 x 5 Item page grid: the hooks that only act with it on ----

// [[hook]] at 0x267D0, the grid cursor's item shown in the detail box (eax = the cell; [esp + 4] the player, [esp + 8]
// the slot; on_true "ret"): the cell's item from the 40, as 0x267D0 does with its 25
bool Dw3XlItemGridDetail(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    uint32_t cell = ctx.eax, p = ::kernel::R32(ctx.esp + 4), slot = ::kernel::R32(ctx.esp + 8);
    ::kernel::W32(0x30F514, cell);
    uint32_t item = XlCellItem(cell);
    X86Context keep = ctx;
    if (cell < kXlCells && item < kItems && !NoItem(item)) {
        ::kernel::CallGuest(ctx, 0x2E500, {2, 5, item, 0x198, 0x90, 0, 0});
        ::kernel::CallGuest(ctx, 0x2FAA0, {p, 1, 0x82, slot, item, 0x198, 0x30});
    } else {
        ::kernel::CallGuest(ctx, 0x2E580, {});
        ::kernel::CallGuest(ctx, 0x2ED00, {p, slot});
    }
    ctx = keep;
    return true;
}

// [[hook]]s at 0x26DB9 / 0x26DEC, left / right in the grid (its move sound's 8 bytes still on the stack; on_true
// 0x26E03): within the 8-wide row, wrapping
bool Dw3XlItemGridLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    ctx.esp += 8;
    ctx.ebx = ctx.ebx % kXlColumns == 0 ? ctx.ebx + kXlColumns - 1 : ctx.ebx - 1;
    return true;
}
bool Dw3XlItemGridRight(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    ctx.esp += 8;
    ctx.ebx = ctx.ebx % kXlColumns == kXlColumns - 1 ? ctx.ebx - (kXlColumns - 1) : ctx.ebx + 1;
    return true;
}

// [[hook]] at 0x26892, the equip reading the cursor's item (eax = the cell; on_true 0x26899)
bool Dw3XlItemGridEquip(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    ctx.ebx = XlCellItem(ctx.eax);
    return true;
}

// [[hook]] at 0x263EA, the equip's fly starting from the cursor's cell ([ebp - 0x24] x, [ebp - 0xC] y, from the 5-wide
// grid): XL's cell
void Dw3XlItemGridFlyFrom(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return;
    uint32_t c = ::kernel::R32(0x30F514);
    ::kernel::W32(ctx.ebp - 0x24, 70 + 40 * (c % kXlColumns));
    ::kernel::W32(ctx.ebp - 0xC, 181 + 40 * (c / kXlColumns));
}

// [[hook]] at 0x264D3, the flying picture's item (edx = the cell; on_true 0x264DA)
bool Dw3XlItemGridFlyItem(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    ctx.eax = XlCellItem(ctx.edx);
    return true;
}

// [[hook]] at 0x25E61, the page's grid drawn (0x25E10: [ebp - 0x24] the slide's x base, 106 at rest; [ebp - 0xC] the
// y base, 176; [ebp - 0x2C] the draw list; on_true 0x26072, after the grid): XL's 40 cells (XL 0x209ED0)
bool Dw3XlItemGridDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_grid) return false;
    constexpr uint32_t kPacket = 0x160, kHalf = 0xB0, kStockCell = 0x30D2A0;
    if (!g_xl_packets_ready) {
        for (uint32_t c = 0; c < kXlCells; c++)
            std::memcpy(::kernel::HostPtr(g_xl_packets + c * kPacket), ::kernel::HostPtr(kStockCell), kPacket);
        g_xl_packets_ready = true;
    }
    X86Context keep = ctx;
    uint32_t buf = ::kernel::R32(0x5982A0), list = ::kernel::R32(keep.ebp - 0x2C);
    int bx = int32_t(::kernel::R32(keep.ebp - 0x24)) - 36, by = int32_t(::kernel::R32(keep.ebp - 0xC)) + 5;
    uint32_t cursor = ::kernel::R32(0x30F514), blink = ::kernel::R32(0x310064);
    bool show_cursor = ::kernel::R32(0x30D298) == 0 && cursor < kXlCells;
    // the cursor's cell last: it is drawn 5 px bigger all round, and its frame with it, over its neighbours (as XL)
    for (uint32_t k = 0; k < kXlCells; k++) {
        uint32_t c = show_cursor ? (cursor + 1 + k) % kXlCells : k;
        uint32_t pk = g_xl_packets + c * kPacket + buf * kHalf;
        bool on = show_cursor && c == cursor;
        int x = bx + 40 * int(c % kXlColumns), y = by + 40 * int(c / kXlColumns), w = 40;
        if (on) x -= 5, y -= 5, w = 50;
        ::kernel::G<uint16_t>(pk + 0x90) = uint16_t(x << 4);
        ::kernel::G<uint16_t>(pk + 0x92) = uint16_t(y << 4);
        ::kernel::W32(pk + 0x94, 0xFE00);
        ::kernel::G<uint16_t>(pk + 0xA0) = uint16_t((x + w) << 4);
        ::kernel::G<uint16_t>(pk + 0xA2) = uint16_t((y + w) << 4);
        ::kernel::W32(pk + 0xA4, 0xFE00);
        uint8_t b = on ? 0x80 : 0x40;
        ::kernel::G<uint8_t>(pk + 0x80) = b, ::kernel::G<uint8_t>(pk + 0x81) = b, ::kernel::G<uint8_t>(pk + 0x82) = b;
        ::kernel::G<uint8_t>(pk + 0x83) = 0x80;
        ::kernel::W32(pk + 0x84, 0x3F800000);
        if (ListItem(c) == 41 && g_xl_cells[c] == kStockItems) TintArmorSprite(pk + 0x80, blink);   // Musou Armor's "?"
        ::kernel::CallGuest(ctx, 0x89A90, {g_xl_cells[c]});
        ::kernel::CallGuest(ctx, 0xE7390, {list, pk, 0xB, 0, 0, 0});
        if (on) {   // the pulsing frame (0x25FB4 .. 0x2606A), XL's 50 x 50
            uint32_t frame = 0x30F520 + buf * 0x2D0;
            int t = int(blink), a = (t < 32 ? t : 64 - t) * 64 / 32 + 0x20;
            ::kernel::CallGuest(ctx, 0x2A450, {frame + 0x10, uint32_t(x), uint32_t(y), 50, 50, 10, uint32_t(a & 0xFF)});
            ::kernel::CallGuest(ctx, 0xE7390, {list, frame, 0x2D, 0, 0, 0});
        }
    }
    ctx = keep;
    return true;
}

// ---- XL's smaller rare-item descriptions (F1 "Item descriptions: XL's smaller text"; user 2026-11-13/14) ----
// The item detail box (0x2E170) lays out a rare item's description (kind byte 0x5B2104 set, 0x2E363) as a text box
// 0x80030(14, 21, 0xC0, 0x3F, x, y, z): glyph size 14, line height 21, 192 x 63. XL's longer descriptions ran past it
// into the button guide; XL's own box uses smaller letters. With the setting on (and XL content on) the glyph and line
// sizes are 3/4 of the Xbox's, so the lines fit the box. A normal item's attribute line (0x2E30B) stays as it is.
namespace {
bool g_xl_small_desc = true;
}  // namespace
namespace dw3 {
bool& XlSmallDescriptions() { return g_xl_small_desc; }
}

// [[hook]] at 0x2E375, the rare item's description box (call 0x80030: [esp] glyph size 14, [esp + 4] line height 21)
void Dw3XlDescLayout(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_small_desc || !dw3::XlMode()) return;
    ::kernel::W32(ctx.esp, ::kernel::R32(ctx.esp) * 3 / 4);
    ::kernel::W32(ctx.esp + 4, ::kernel::R32(ctx.esp + 4) * 3 / 4);
}

// ---- XL's 8 x 5 grid in the Database's item viewer and the results' All Items view (F1 "Item page: XL's 8 x 5 grid")

// [[hook]] at 0x7CA10, the list's item at a place ([esp + 4]; on_true "ret" with eax)
bool Dw3XlViewerItem(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_view) return false;
    uint32_t c = ::kernel::R32(ctx.esp + 4);
    ctx.eax = c < kXlCells ? g_xl_vcells[c] : kStockItems;
    return true;
}

// [[hook]]s at the viewers' "cursor < 25" checks before the detail box (cmp esi, 0x19; jge): 0x1DF52 (on_true 0x1DF57),
// 0x7B209 (on_true 0x7B20E), 0x7B2BD (on_true 0x7B2C6), 0x7A499 (on_true 0x7A49E): every one of the 40 has its detail
bool Dw3XlViewerInGrid(X86Context& ctx, uint8_t* base) {
    (void)base;
    return g_xl_view && ctx.esi < kXlCells;
}

// [[hook]]s at left / right (the move sound's 8 bytes still on the stack): the Database's 0x1DEFF / 0x1DF32 (on_true
// 0x1DF49), the results' 0x7B29D (on_true 0x7B2B4) / 0x7B334 (on_true 0x7B348)
bool Dw3XlViewerLeft(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_view) return false;
    ctx.esp += 8;
    ctx.esi = ctx.esi % kXlColumns == 0 ? ctx.esi + kXlColumns - 1 : ctx.esi - 1;
    return true;
}
bool Dw3XlViewerRight(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_view) return false;
    ctx.esp += 8;
    ctx.esi = ctx.esi % kXlColumns == kXlColumns - 1 ? ctx.esi - (kXlColumns - 1) : ctx.esi + 1;
    return true;
}

// [[hook]] at 0x7C7DD, the viewer grid's cells drawn (0x7C790: ecx = the slide's x base, 80 at rest; [esp + 0x18] the
// draw list; on_true 0x7C956, after the loop): XL's 40 cells, the cursor's last (it is bigger, over its neighbours)
bool Dw3XlViewerDraw(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_xl_view) return false;
    constexpr uint32_t kPacket = 0x6E0, kHalf = 0x370, kStockCell = 0x3F38B0;
    if (!g_xl_vpackets_ready) {
        for (uint32_t c = 0; c < kXlCells; c++)
            std::memcpy(::kernel::HostPtr(g_xl_vpackets + c * kPacket), ::kernel::HostPtr(kStockCell), kPacket);
        g_xl_vpackets_ready = true;
    }
    X86Context keep = ctx;
    uint32_t buf = ::kernel::R32(0x5982A0), list = ::kernel::R32(keep.esp + 0x18);
    int bx = int32_t(keep.ecx) - 28;
    uint32_t cursor = ::kernel::R32(0x3F37F8), blink = ::kernel::R32(0x3FE548);
    int t = int(blink & 63), pulse = (t < 32 ? t : 64 - t) * 64 / 32;
    for (uint32_t k = 0; k < kXlCells; k++) {
        uint32_t c = cursor < kXlCells ? (cursor + 1 + k) % kXlCells : k;
        uint32_t pk = g_xl_vpackets + c * kPacket + buf * kHalf, item = g_xl_vcells[c];
        bool on = c == cursor;
        int x = bx + 42 * int(c % kXlColumns), y = 108 + 50 * int(c / kXlColumns), w = 42, h = 50;
        if (on) x -= 5, y -= 5, w = 52, h = 60;
        ::kernel::G<uint16_t>(pk + 0x90) = uint16_t(x << 4);
        ::kernel::G<uint16_t>(pk + 0x92) = uint16_t(y << 4);
        ::kernel::W32(pk + 0x94, 0x64);
        ::kernel::G<uint16_t>(pk + 0xA0) = uint16_t((x + w) << 4);
        ::kernel::G<uint16_t>(pk + 0xA2) = uint16_t((y + h) << 4);
        ::kernel::W32(pk + 0xA4, 0x64);
        int b = on ? 0x80 : 0x40;
        if (g_viewer_new && !NoItem(item) && item < kItems && ::kernel::G<uint8_t>(kNewByItem + item) == 1)
            b += pulse;   // the results' new items blink (0x7C87E)
        b = std::min(b, 255);
        ::kernel::G<uint8_t>(pk + 0x80) = uint8_t(b), ::kernel::G<uint8_t>(pk + 0x81) = uint8_t(b);
        ::kernel::G<uint8_t>(pk + 0x82) = uint8_t(b);
        ::kernel::G<uint8_t>(pk + 0x83) = 0x80;
        ::kernel::W32(pk + 0x84, 0x3F800000);
        if (ListItem(c) == 41 && item == kStockItems) TintArmorSprite(pk + 0x80, blink);   // Musou Armor's "?"
        uint32_t alpha = on ? uint32_t(pulse + 0x20) : 0;   // the frame: the cursor's only (0x7C8CB)
        ::kernel::CallGuest(ctx, 0x2A450, {pk + 0xB0, uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), 0xC, alpha});
        ::kernel::CallGuest(ctx, 0x89A90, {item});
        ::kernel::CallGuest(ctx, 0xE7390, {list, pk, 0x37, 0, 0, 0});
    }
    ctx = keep;
    return true;
}
