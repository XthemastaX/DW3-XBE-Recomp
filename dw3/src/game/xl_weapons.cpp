// XL's 5th weapons, ids 130-170 (design: side-session-notes xl_5th_weapons_port.md).
// tools\xl\weapons_xbe.py moves the Xbox's 0x82 "none" / NPC codes 0x82 /
// 0x83 to XL's 0xAB / 0xAC, adds the .xlweap section (VA 0x640000) and repoints the owned records, names, "new" flags,
// picture arrays and the Weapon page list there. This file: the hooks for what a byte patch can't do, and the save.
// - The save is a raw copy of the block 0x2469C0-0x264BF0, which still holds the stock 130 owned records at 0x264340
//   with 0x82 = none: before each copy out records 0-129 go back there (0xAB -> 0x82), after each copy in they come
//   from there (0x82 -> 0xAB; an old save's 0x82 reads as none), and 130-170 live in xl_items.bin (appended after the
//   Warrior bodyguard, behind a tag, so files from before read as "none owned").
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>
#include <unordered_map>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {   // src/game/hutao.cpp: the Staff of Homa's pictures, two entries after the 5th weapons'
uint32_t HuTaoPictures();                                  // their count, 0 or 2
uint32_t HuTaoPictureFile(uint32_t k);                     // the TIM2 file of one
int HuTaoPictureHud(uint32_t id, int player);              // weapon id's picture on a player's HUD, -1 the game's
int HuTaoPictureShown(uint32_t id, uint32_t from);         // ... in a menu (0x89E00's return address)
uint32_t KafkaPictures();                                  // src/game/kafka.cpp: her katana's five, after those
uint32_t KafkaPictureFile(uint32_t k);
int KafkaPictureHud(uint32_t id, int player);
int KafkaPictureShown(uint32_t id, uint32_t from);
uint32_t RaidenPictures();                                 // src/game/raiden.cpp: Engulfing Lightning's two, after those
uint32_t RaidenPictureFile(uint32_t k);
int RaidenPictureHud(uint32_t id, int player);
int RaidenPictureShown(uint32_t id, uint32_t from);
uint32_t ZiluanPictures();                                 // src/game/ziluan.cpp: Ziluan's five swords, after those
uint32_t ZiluanPictureFile(uint32_t k);
int ZiluanPictureHud(uint32_t id, int player);
int ZiluanPictureShown(uint32_t id, uint32_t from);
uint32_t GuinaifenPictures();                              // src/game/guinaifen.cpp: her staff's four, after those
uint32_t GuinaifenPictureFile(uint32_t k);
int GuinaifenPictureHud(uint32_t id, int player);
int GuinaifenPictureShown(uint32_t id, uint32_t from);
}
void XlItemsChanged();   // src/game/xl_items.cpp: xl_items.bin to be written at the next save

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

// .xlweap (weapons_xbe.py)
constexpr uint32_t kSec = 0x640000;
constexpr uint32_t kOwned = kSec + 0x0000, kPreset5 = kSec + 0x1000, kInfo5 = kSec + 0x1300, kList = kSec + 0x2110;
constexpr uint32_t kXlFlags = kSec + 0x2800, kPics = kSec + 0x4000, kPicSize = 0x6440;
// the Xbox
constexpr uint32_t kStockOwned = 0x264340, kStockIds = 130, kFirst5 = 130, kIds = 171, kFifth = 41;
constexpr uint8_t kNone = 0xAB, kStockNone = 0x82, kEmptySlot = 0x19;
constexpr uint32_t kStockPics = 90, kPictures = 131, kUnknownPic = 89;
constexpr uint32_t kCharTable = 0x21B158, kCharStride = 0x120, kNpcRows = 0x23C6C4, kPlayers = 0x4117B8;

uint32_t Packs() { return kPictures + dw3::HuTaoPictures() + dw3::KafkaPictures() + dw3::RaidenPictures() + dw3::ZiluanPictures(); }   // (the Ma Chao costume's from there)
uint32_t Pictures() { return Packs() + dw3::GuinaifenPictures(); }   // (the tables hold 192)
bool Fifth(uint32_t id) { return id >= kFirst5 && id < kIds; }
uint32_t Rec(uint32_t id) { return kOwned + 16 * id; }

// a picture index for 0x89E00's banks: 0-88 own, 4th -> 3rd's, "?" 89, 5th 90-130
uint32_t Picture(uint32_t id) {
    if (Fifth(id)) return kStockPics + (id - kFirst5);
    if (id >= kIds) return kUnknownPic;
    return id >= 0x59 ? id - 0x29 : id;
}
// ... or a costume pack's: Hu Tao's k-th, Kafka's k-th, the Raiden Shogun's, Ziluan's, the Ma Chao costume's (-1: not)
uint32_t Shown(uint32_t id, int hutao, int kafka, int raiden, int ziluan, int guinaifen) {
    if (guinaifen >= 0) return Packs() + uint32_t(guinaifen);
    if (ziluan >= 0) return kPictures + dw3::HuTaoPictures() + dw3::KafkaPictures() + dw3::RaidenPictures() + uint32_t(ziluan);
    if (hutao >= 0) return kPictures + uint32_t(hutao);
    if (raiden >= 0) return kPictures + dw3::HuTaoPictures() + dw3::KafkaPictures() + uint32_t(raiden);
    return kafka >= 0 ? kPictures + dw3::HuTaoPictures() + uint32_t(kafka) : Picture(id);
}

// what a 5th weapon carries that the Xbox's u32 has no room for (XL's u64 at .xlweap + 0x2800): item effects 25-39 (the
// port's items 27-41: XlHasItem), XL's bits 45 / 46 (GUESS: an element class and the element trigger rule; not ported
// yet, kept here for the hooks that will), and the XL-only attribute kinds 27-29 (Arrows / Meat Bun / Charge: levels)
struct WeaponFx {
    uint64_t items = 0;      // 1 << port item
    uint64_t xl = 0;         // XL's raw flags
    uint8_t level[3] = {};   // kinds 27, 28, 29
};
std::unordered_map<uint32_t, WeaponFx> g_fx;   // unit -> its weapon's extras (set at each apply, so units reused are fine)
}  // namespace

// ---- id space: the getters (byte patches made their NPC branch >= 0xAB; 0x82-0xAA arrive here) ----
// [[hook]] at 0xE7419, 0xE7400's < 0xAB path: a 5th id (or a 5th record's model, = id) -> its info (XL 0x195FC0:
// 0x82..0xAA -> info[id - 41]); on_true 0xE7433 (ret)
bool Dw3XlWeaponInfo(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 0x82 || ctx.eax >= kNone) return false;
    ctx.eax = kInfo5 + (ctx.eax - 0x82) * 0x38;
    return true;
}
// [[hook]] at 0xE7796, 0xE7780's (apply info to unit ecx) < 0xAB path: the same; on_true 0xE77B0
bool Dw3XlWeaponInfoApply(X86Context& ctx, uint8_t* base) { return Dw3XlWeaponInfo(ctx, base); }

// [[hook]] at 0xE7849, 0xE7830 (apply weapon id to a unit with no record: modes 9/10, officers' char record +6, spawns):
// a 5th id applies its fixed record, as a 4th id its preset; on_true 0xE7859 (mov [esp+8], eax; jmp 0xE77F0)
bool Dw3XlWeaponApplyId(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 0x82 || ctx.eax >= kNone) return false;
    ctx.eax = kPreset5 + (ctx.eax - 0x82) * 16;
    return true;
}

// [[hook]]s at 0xE75F0 / 0xE7880 / 0xE7A41, the record makers' (0xE75E0, 0xE7870, the random box 0xE7990) id >= 0x59
// path, before the 4th preset's model is read: a 5th id's model is id - 41 (XL 0x195600); an NPC code (>= 0xAB) keeps
// its own (the stock read past the presets; XL makes it code - 41). on_true 0xE75FD / 0xE788D / 0xE7A4E (store al)
bool Dw3XlWeaponMakerModel(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 0x82) return false;
    if (ctx.eax < kNone) ctx.eax -= 41;
    return true;
}

// [[hook]] at 0xE78D3, "can character ecx use weapon eax" (0xE78C0; the Database's usable-by faces): a 5th id is its
// character's (XL 0x194810); on_true 0xE78E4 (pop ebp; ret)
bool Dw3XlWeaponUsable(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 0x82) return false;
    ctx.eax = Fifth(ctx.eax) && ctx.ecx == ctx.eax - kFirst5;
    return true;
}

// ---- boxes ----
// [[hook]] at 0x79753, the weapon box pickup (0x796E0) of a fixed weapon not owned (eax = id >= 0x59, ecx = the picked
// list's next record): a 5th id copies its record from .xlweap (XL 0x152870: 0x28A9A0 + (id - 130) * 24); on_true 0x7975E
// (copy [eax] to [ecx])
bool Dw3XlWeaponBox(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Fifth(ctx.eax)) return false;
    ctx.eax = kPreset5 + (ctx.eax - kFirst5) * 16;
    LOGI("weapons: 5th weapon %u picked up", (ctx.eax - kPreset5) / 16 + kFirst5);
    return true;
}
// (the spawn 0x79D12 reads owned[code] + 0xB, as XL 0x152224 does with its own table: the 256-record table covers
// codes up to 0xDC, records 171-255 always none. No hook.)

// [[hook]] at 0x7A5B3, GET ITEM granting a weapon (eax = its id, the record about to be copied to the owned table):
// a 5th one is kept in xl_items.bin
void Dw3XlWeaponGranted(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Fifth(ctx.eax)) XlItemsChanged();
}

// ---- pictures (0x89E60 builds, 0x89E00 sends) ----
// [[hook]] at 0x89E15, 0x89E00's id (edi) not "?" (the 0xAB compare is a byte patch): a 5th's picture 90 + ...; on_true
// 0x89E1D. (Dw3XlBgWeaponPicture at 0x89E06 runs first: a BG stand-in -> 0xAB.)
bool Dw3XlWeaponPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t from = R32(ctx.esp + 8);   // (esi, edi pushed)
    ctx.edi = Shown(ctx.edi, dw3::HuTaoPictureShown(ctx.edi, from), dw3::KafkaPictureShown(ctx.edi, from), dw3::RaidenPictureShown(ctx.edi, from),
                   dw3::ZiluanPictureShown(ctx.edi, from), dw3::GuinaifenPictureShown(ctx.edi, from));
    return true;
}
// [[hook]]s at 0x89D30 / 0x89D76, the battle HUD's P1 / P2 weapon picture (eax = the player's weapon id); on_true
// 0x89D3C / 0x89D82
bool Dw3XlWeaponHudPicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.eax = Shown(ctx.eax, dw3::HuTaoPictureHud(ctx.eax, 0), dw3::KafkaPictureHud(ctx.eax, 0), dw3::RaidenPictureHud(ctx.eax, 0), dw3::ZiluanPictureHud(ctx.eax, 0), dw3::GuinaifenPictureHud(ctx.eax, 0));
    return true;
}
bool Dw3XlWeaponHudPicture2(X86Context& ctx, uint8_t* base) {
    (void)base;
    ctx.eax = Shown(ctx.eax, dw3::HuTaoPictureHud(ctx.eax, 1), dw3::KafkaPictureHud(ctx.eax, 1), dw3::RaidenPictureHud(ctx.eax, 1), dw3::ZiluanPictureHud(ctx.eax, 1), dw3::GuinaifenPictureHud(ctx.eax, 1));
    return true;
}
// [[hook]]s at 0x89EA7 (the builder's records made, esi = the byte offset; on_true 0x89E66) and 0x89FDD (the release,
// on_true 0x89F50): hers too (the tables have room: 192 entries each)
bool Dw3XlWeaponPictureRecords(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.esi < 4 * Pictures();
}
// [[hook]] at 0x89F28, the builder's count (cmp esi, 0x5A; 131 doesn't fit its imm8): on_true 0x89EC0
bool Dw3XlWeaponPictureLoop(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.esi < Pictures();
}
// [[hook]] at 0x89EC7, the bank entry for picture esi found (eax, from 0xD88A0 over linkdataUS 1266, 90 entries): 90-130
// come from .xlweap (XL's LINKDAT2 2264-2304, the same TIM2 format)
void Dw3XlWeaponPictureSource(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.esi >= kStockPics && ctx.esi < kPictures) ctx.eax = kPics + (ctx.esi - kStockPics) * kPicSize;
    else if (ctx.esi >= Packs() && dw3::GuinaifenPictures()) ctx.eax = dw3::GuinaifenPictureFile(ctx.esi - Packs());
    else if (const uint32_t z = kPictures + dw3::HuTaoPictures() + dw3::KafkaPictures() + dw3::RaidenPictures(); ctx.esi >= z && dw3::ZiluanPictures())
        ctx.eax = dw3::ZiluanPictureFile(ctx.esi - z);
    else if (ctx.esi >= kPictures + dw3::HuTaoPictures() + dw3::KafkaPictures()) ctx.eax = dw3::RaidenPictureFile(ctx.esi - kPictures - dw3::HuTaoPictures() - dw3::KafkaPictures());
    else if (ctx.esi >= kPictures + dw3::HuTaoPictures()) ctx.eax = dw3::KafkaPictureFile(ctx.esi - kPictures - dw3::HuTaoPictures());
    else if (ctx.esi >= kPictures) ctx.eax = dw3::HuTaoPictureFile(ctx.esi - kPictures);
}

// ---- the Weapon page's list: 5 (XL 0x194770: base, base + 1, 3rd, 4th, 5th) ----
// [[hook]] at 0x1E9FD, the list fill 0x1E9E0 (eax = the character, ecx = the player's weapon id), replaced: the list at
// .xlweap + 0x2110 (5 ids, 0xAB = not owned), the current id at 0x277ED8; eax = the current one's cell. on_true 0x1EA56
// (mov esp, ebp; pop ebp; ret: the pushes after 0x1E9FD are skipped with it)
bool Dw3XlWeaponList(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = ctx.eax, cur = ctx.ecx, ids[5];
    W32(0x277ED8, cur);
    if (c < 0x29) {
        uint8_t b = G<uint8_t>(kCharTable + c * kCharStride);
        ids[0] = b, ids[1] = uint8_t(b + 1), ids[2] = 0x30 + c, ids[3] = 0x59 + c, ids[4] = kFirst5 + c;
    } else {   // generic officers: the NPC row (kind 0 here, as the stock call), no 5th
        for (int i = 0; i < 4; i++) ids[i] = G<uint8_t>(kNpcRows + i);
        ids[4] = kNone;
    }
    uint32_t at = 0;
    for (uint32_t i = 0; i < 5; i++) {
        uint32_t id = ids[i] < kIds && G<uint8_t>(Rec(ids[i]) + 0xB) != kNone ? ids[i] : kNone;
        W32(kList + 4 * i, id);
        if (id == cur) at = i;
    }
    ctx.eax = at;
    return true;
}
// [[hook]] at 0x1E68B, the page's set-up (after it cleared cells 0-3): cell 4 too
void Dw3XlWeaponListInit(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    W32(kList + 16, 0);
}
// ---- the Weapon page's 5th cell ----
// XL's layout (XL 0x205600 draw, 0x204AA0 input), 640 x 448 menu coordinates, cells 120 x 80:
//   row 0:  [0 base] [1 base+1] [2 3rd]        x 48, 168, 288   y 240
//   row 1:       [3 4th] [4 5th]               x 108, 228       y 320   (half a cell to the right)
// slide in: x = anim * 0x120 / 12 - 0xF0 + offset (anim 0x278F04, 0..12; XL 0x2484), so row 0 starts at 48 (the Xbox's
// 2 x 2 grid used 0x170 and started at 128).
// moves: up c >= 3 -> c - 3; down 0 -> 3, 1 -> 4, 2 -> 4; left blocked at 0 and 3; right blocked at 2 and 4.

namespace {
// the Weapon page (the Xbox's 0x1E0B0 draw / 0x1EAE0 loop)
constexpr uint32_t kCursor = 0x277EC0;       // the cursor cell (0-4, 5 = none); 0x1EAE0 keeps it in ebx too
constexpr uint32_t kSlide = 0x278F04;        // the page's slide in / out, 0..12
constexpr uint32_t kCells = 0x277EE0;        // cell c, buffer b: + c * 0x2A0 + b * 0x150 (cells 0-3 only)
constexpr uint32_t kCellBlock = 0x150;       // packet header 0x10 + picture sprite 0xA0 + "UNIQUE" tag sprite 0xA0
constexpr uint32_t kCell4 = kSec + 0x3000;   // .xlweap + 0x3000: cell 4's two buffers (2 x 0x150; 0x3000-0x4000 is
                                             // free: STRINGS_END 0x3000, PICS 0x4000; reserve it in weapons_xbe.py)
constexpr uint32_t kBuffer = 0x5982A0;       // the frame's buffer 0 / 1
constexpr uint32_t kSelect = 0x1E910;        // eax = cell, [esp+4] = player: cursor, detail panel, stat bars
constexpr uint32_t kSound = 0x19410;         // (id, 0x7F); 1 = the cursor tick

// Option A (XL's): row and column of a cell
constexpr int kRow[5] = {0, 0, 0, 1, 1}, kCol[5] = {0, 1, 2, 0, 1};
int CellDx(uint32_t c) { return kCol[c] * 0x78 + kRow[c] * 0x3C; }   // from x 48 (the grid's left at rest)
int CellDy(uint32_t c) { return kRow[c] * 0x50; }                    // from y 240
// XL 0x204AA0's moves; dir 0 up, 1 down, 2 left, 3 right
uint32_t XlMove(uint32_t c, int dir) {
    switch (dir) {
    case 0: return c >= 3 ? c - 3 : c;
    case 1: return c < 3 ? (c + 2 < 4 ? c + 3 : c + 2) : c;
    case 2: return c != 0 && c != 3 ? c - 1 : c;
    default: return c != 2 && c != 4 ? c + 1 : c;
    }
}
/* Option B (the Xbox's 2 x 2 kept, cell 4 as a third column at the top right; GUESS-level, not XL's):
     row 0: [0] [1] [4]      x 48, 168, 288  y 240   (the grid moved 0x50 left so it ends at 408 as XL's)
     row 1: [2] [3]          x 48, 168       y 320
   constexpr int kRow[5] = {0, 0, 1, 1, 0}, kCol[5] = {0, 1, 0, 1, 2};   CellDx = kCol * 0x78, CellDy = kRow * 0x50
   uint32_t XlMove(uint32_t c, int dir) {
       static constexpr uint8_t kTo[4][5] = {
           {0, 1, 0, 1, 4},   // up
           {2, 3, 2, 3, 3},   // down (4 -> 3: GUESS, or 4 to stay)
           {0, 0, 2, 2, 1},   // left
           {1, 4, 3, 4, 4},   // right (3 -> 4: GUESS)
       };
       return kTo[dir][c];
   } */

bool Move(X86Context& ctx, int dir) {
    uint32_t c = ctx.ebx, n = c < 5 ? XlMove(c, dir) : c;
    if (n != c) {
        ::kernel::CallGuest(ctx, kSound, {1, 0x7F});
        ctx.eax = n;                                       // CallGuest passes the registers in and puts them back
        ::kernel::CallGuest(ctx, kSelect, {ctx.esi});     // esi = the player (0x1EAE0's argument)
        ctx.ebx = n;
    }
    return true;   // on_true 0x1ED78 (call 0x2FDC0; jmp 0x1EB30): the stock move is skipped
}
}  // namespace

// [[hook]] at 0x1E151, the draw 0x1E0B0's cell loop (ebx = the cell 0-4, esi = its block, edi = its x, ebp = its y / 16;
// next: mov edx, edi; shl edx, 4; mov [esi + 0x90], dx; ...; shl ebp, 4): XL's place, and cell 4's block. The cursor
// frame (0x1E2A8: [esp+0x1C] = edi, ebp) and the "UNIQUE" tag (+0x46) follow from edi / ebp. Without this hook cell 4
// (0x1E2DA's 5th pass) writes into 0x278960 + b * 0x150 = the cursor frame's packet.
void Dw3XlWeaponCellPlace(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = ctx.ebx;
    if (c >= 5) return;
    int slide = int(R32(kSlide));
    ctx.edi = uint32_t(slide * 0x120 / 12 - 0xF0 + CellDx(c));   // XL 0x205690 / 0x205700 / 0x205720
    ctx.ebp = uint32_t((0xF0 + CellDy(c)) / 16);                 // 15 or 20: both rows are multiples of 16
    if (c == 4) {
        uint32_t b = R32(kBuffer) & 1, blk = kCell4 + b * kCellBlock;
        // the cells' blocks are plain packets, set up alike by 0x1E650 (0xC8B60 header, 0xC9460 picture / tag
        // sprites, no pointers); every field the loop writes (+0x80-0x97, 0xA0-0xA7, 0x120-0x147) is rewritten below
        std::memcpy(::kernel::HostPtr(blk), ::kernel::HostPtr(kCells + b * kCellBlock), kCellBlock);
        ctx.esi = blk;
    }
}
// [[hook]] at 0x1E486 (imul ecx, edi): the equip animation's picture flying from the cursor's cell to the big picture
// (0x30, 0x80); ecx = the cell's x - 0x30 (stock: (c % 2) * 0x78 + 0x50). XL 0x205AD0
void Dw3XlWeaponFlyX(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = R32(kCursor);
    if (c < 5) ctx.ecx = uint32_t(CellDx(c));   // 0x30 + CellDx - 0x30
}
// [[hook]] at 0x1E4B2 (imul ecx, edi): its y - 0x80 (stock: (c / 2) * 0x50 + 0x70). XL 0x205AEC
void Dw3XlWeaponFlyY(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t c = R32(kCursor);
    if (c < 5) ctx.ecx = uint32_t(0x70 + CellDy(c));   // 0xF0 + CellDy - 0x80
}
// [[hook]] at 0x1ECBE / 0x1ECFF / 0x1ED23 / 0x1ED53 (0x1EAE0: up / down / left / right pressed, ebx = the cell,
// esi = the player): XL's moves (0x204AA0); on_true 0x1ED78
bool Dw3XlWeaponUp(X86Context& ctx, uint8_t* base) { (void)base; return Move(ctx, 0); }
bool Dw3XlWeaponDown(X86Context& ctx, uint8_t* base) { (void)base; return Move(ctx, 1); }
bool Dw3XlWeaponLeft(X86Context& ctx, uint8_t* base) { (void)base; return Move(ctx, 2); }
bool Dw3XlWeaponRight(X86Context& ctx, uint8_t* base) { (void)base; return Move(ctx, 3); }

// [[hook]] at 0x2FAFF, the stat bars 0x2FAA0 (LIFE, MUSOU, ATTACK, DEFENSE on the Weapon and Item pages): their pulsing part
// is what the weapon shown adds, the stats with it less those with none. "None" is the Xbox's 0x82, pushed just before: with
// XL's ids that is Zhao Yun's War Dragon, so it had no pulse at all and any other weapon only where it beats it
void Dw3XlWeaponBarsNone(X86Context& ctx, uint8_t* base) {
    (void)base;
    W32(ctx.esp, kNone);
}

// ---- what the u32 can't carry: Divine Helm / Musou Armor, kinds 27-29 (and XL bits 45 / 46 for later) ----
// [[hook]] at 0xE7830 (apply by id): forget the unit's extras (an NPC weapon applies none)
void Dw3XlWeaponFxClear(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_fx.erase(R32(ctx.esp + 4));
}
// [[hook]] at 0xE77F0 (apply record [esp+8] to unit [esp+4]; also reached from 0xE7830's tail jump): a 5th weapon's
// extras for this unit
void Dw3XlWeaponFx(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t unit = R32(ctx.esp + 4), rec = R32(ctx.esp + 8), id = G<uint8_t>(rec + 0xB);
    g_fx.erase(unit);
    if (!Fifth(id)) return;
    WeaponFx fx;
    fx.xl = G<uint64_t>(kXlFlags + 8 * (id - kFirst5));
    for (int b = 25; b < 40; b++)
        if (fx.xl >> b & 1) fx.items |= 1ull << (b + 2);   // XL item b's effect = the port's item b + 2
    for (int s = 0; s < 5; s++) {
        uint8_t k = G<uint8_t>(rec + 2 * s), lv = G<uint8_t>(rec + 2 * s + 1);
        if (k >= 27 && k <= 29) fx.level[k - 27] = uint8_t(fx.level[k - 27] + lv);
    }
    // Arrows (27, the Mountain Quiver's stat): as the item does (Dw3XlItemNoneAl), arrows + level. GUESS: XL adds the
    // weapon's and the item's (both go through 0x1950B0)
    if (fx.level[0]) G<uint16_t>(unit + 0x260) = uint16_t(G<uint16_t>(unit + 0x260) + fx.level[0]);
    if (fx.items || fx.level[1] || fx.level[2] || (fx.xl >> 45 & 3)) g_fx[unit] = fx;
}

namespace dw3 {
// for xl_items.cpp's XlHasItem / XlItemLevel: the unit's weapon gives item `item` / kind `item`'s level
bool XlWeaponHasItem(uint32_t unit, uint32_t item) {
    auto it = g_fx.find(unit);
    return it != g_fx.end() && item < 64 && (it->second.items >> item & 1);
}
uint32_t XlWeaponItemLevel(uint32_t unit, uint32_t item) {
    auto it = g_fx.find(unit);
    return it != g_fx.end() && item >= 28 && item <= 29 ? it->second.level[item - 27] : 0;
}
// XL's raw flags of the unit's 5th weapon (0: none), for the bit 45 / 46 hooks to come
uint64_t XlWeaponXlFlags(uint32_t unit) {
    auto it = g_fx.find(unit);
    return it == g_fx.end() ? 0 : it->second.xl;
}
}  // namespace dw3

// ---- the save (called from xl_items.cpp's Dw3XlItemsToBlock / Dw3XlItemsFromBlock / Dw3XlItemsNewGame) ----
namespace {
constexpr uint32_t kTag = 0x35574C58;   // "XLW5"
void Default5th() {
    for (uint32_t id = kFirst5; id < kIds; id++) {
        uint8_t r[16] = {kEmptySlot, 1, kEmptySlot, 1, kEmptySlot, 1, kEmptySlot, 1, kEmptySlot, 1, uint8_t(id), kNone};
        std::memcpy(::kernel::HostPtr(Rec(id)), r, 16);
    }
}
}  // namespace

// before a copy of the save block out: records 0-129 into the block's table, none as the Xbox's 0x82
void XlWeaponsToBlock() {
    for (uint32_t id = 0; id < kStockIds; id++) {
        std::memcpy(::kernel::HostPtr(kStockOwned + 16 * id), ::kernel::HostPtr(Rec(id)), 16);
        if (G<uint8_t>(kStockOwned + 16 * id + 0xB) == kNone) G<uint8_t>(kStockOwned + 16 * id + 0xB) = kStockNone;
    }
}
// after a copy in: records 0-129 from the block (an old save's 0x82 is none: a real id 0-129 is never >= 0x82)
void XlWeaponsFromBlock() {
    for (uint32_t id = 0; id < kStockIds; id++) {
        std::memcpy(::kernel::HostPtr(Rec(id)), ::kernel::HostPtr(kStockOwned + 16 * id), 16);
        if (G<uint8_t>(Rec(id) + 0xB) >= kStockNone) G<uint8_t>(Rec(id) + 0xB) = kNone;
    }
}
// xl_items.bin, after XlWarriorWrite: the tag, then records 130-170
void XlWeaponsWrite(std::ostream& f) {
    uint32_t tag = kTag;
    f.write(reinterpret_cast<const char*>(&tag), 4);
    f.write(static_cast<const char*>(::kernel::HostPtr(Rec(kFirst5))), 16 * kFifth);
}
void XlWeaponsRead(std::istream& f) {
    uint32_t tag = 0;
    uint8_t d[16 * kFifth];
    Default5th();
    if (!f.read(reinterpret_cast<char*>(&tag), 4) || tag != kTag || !f.read(reinterpret_cast<char*>(d), sizeof(d)))
        return;   // a file from before: none owned
    for (uint32_t c = 0; c < kFifth; c++) {   // only well-formed records (+0xB = the id or none)
        uint8_t b = d[16 * c + 0xB];
        if (b == kFirst5 + c || b == kNone) std::memcpy(::kernel::HostPtr(Rec(kFirst5 + c)), d + 16 * c, 16);
    }
}
// a new game (0xBAA50's loop has set 130-255 to none already): XL owns no 5th weapon at the start (0x23FD20)
void XlWeaponsNewGame() { Default5th(); }
