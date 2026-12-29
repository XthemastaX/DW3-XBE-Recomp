// XL's 5th weapons (ids 130-170): the built-in item on the weapon detail panel, and the 5th weapons' element rule in
// battle. The weapons themselves, their records and their extras (dw3::XlWeaponXlFlags) are src/game/xl_weapons.cpp.
//
// What XL does (SLUS_206.17):
// - The detail panel (XL 0x1FEB70 fill, 0x1FEDA0 draw; the Xbox's 0x2DC90 / 0x2D1A0, used by the Weapon page, the
//   Database and the results' All Weapons) draws the 5 attribute rows. For an empty row (kind 0x28) of a weapon id >=
//   0x82 whose owned record's u64 flags have any item-effect bit (0-39), XL 0x1FF228-0x1FF424 draws, in place of the
//   row's stat name and "+%2d", the NAME of the item of the lowest such bit (XL 0x252EE0[bit], e.g. "Red Hare Saddle")
//   and an empty value string (XL 0x2CD548). Every 5th weapon with an item has exactly 4 attributes, so it is one row.
// - Item effects: XL bits 0-24 are the Xbox's; the converted record +0xC keeps them, and 0xE77F0 ORs +0xC into unit
//   +0x280 (as an equipped item's mask), so e.g. Demon Slayer's Red Hare Saddle (bit 13) already works in battle
//   (0xB043C: +0x280 & 0x2000 -> start on Red Hare). XL bits 28 / 39 go through dw3::XlWeaponHasItem.
// - Elements: XL bits 42/43/44 = the Xbox's +0x280 bits 27/28/29 (the converted +0xC carries them). Every 5th weapon
//   has XL bit 46, which changes when its element fires (XL 0x10262C-0x102688, 0x102A24-0x102B2C, 0x15D08C-0x15D1C8):
//   without bit 46 on attacks flagged 0x40000 (the Xbox's rule, all its 4th weapons), with bit 46 on attacks flagged
//   0x10 instead. The flag is data: each unit type's attack table (an archive file of 32-byte records, loaded by
//   0x44BA0) is the same in both games except bit 0x10. The Xbox's has it on the Musou records; XL took it off those
//   and put it on 0-3 chosen attacks a character (e.g. Lu Bu's records 9, 11, 65), so in XL a 5th weapon's element
//   fires on those attacks only. The port keeps the Xbox's files and asks XL's bit per record instead
//   (xl_attack10.inc, tools/xl/make_attack10.py; the loaded tables found by hook 0x44C17). The forced elements
//   (attack flags 0x2000000 / 0x4000000) are unchanged.
// - XL bit 45 (7 weapons: Tempest Sword, Elder Moon, Flash Blade, Griffin Feather, Mystic Blade, Seven Seas Blade, Tri
//   Blade; the panel's swirl icon) is checked in battle in one place only (XL 0x101330; every test of unit +0x270 was
//   read): a hit by such a unit, not a Musou hit (attack flags 0x80000C), makes its hit effect object of XL's new type
//   0x19 instead of the attack's own (+0x1C; 7 kept). A hit effect object (Xbox 0x31470 / XL 0x1E9550) carries an
//   attack record (the attacker's while it is in its attack window, else the type's table entry) and its size / time
//   come from the type's 0x30-byte entry (Xbox 0x21AA60, types 0-0x15; XL 0x28B940, 0-0x19). Type 0x19 is a bigger,
//   longer one (60 / 50, 0x12 frames, flags 2), and its hits knock the enemy up (below, XL 0x102D30). Ported: the swap (0x168C1) and XL's entry
//   0x19 (.xlweap + 0x3F00, hooks in 0x31470 / 0x31660).
// - XL bit 46 alone (the item weapons; the panel's starburst icon) has no battle effect of its own in XL's code: it
//   only switches the 0x10 rule above.
// - The panel icons XL draws for bit 45 (icon 3, a swirl: wind) and bit 46 alone (icon 4, a starburst: sun) are laid
//   into the Xbox's menu atlas when it loads (below; xl\runan\element_icons.bin).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <unordered_set>
#include <vector>

#include "app/app.h"

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint64_t XlWeaponXlFlags(uint32_t unit);   // src/game/xl_weapons.cpp
bool KafkaElement(uint32_t rec, uint32_t unit);   // src/game/kafka.cpp: a hit of her C4, all of which have the element
}

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kOwned = 0x640000, kXlFlags = 0x640000 + 0x2800;   // .xlweap (weapons_xbe.py)
constexpr uint32_t kItemNames = 0x5B2000 + 0x380;                      // .xlitem: item names, port ids 0-41
constexpr uint32_t kFirst5 = 130, kIds = 171;
// the detail panel (0x2DC90 fills these, 0x2D1A0 draws)
constexpr uint32_t kPanelId = 0x3443A0, kPanelKinds = 0x3443A4;
constexpr uint32_t kEmpty = 0x19;

// the built-in item a panel row shows (0: none): row `row` empty, the weapon a 5th one that is owned (XL reads the
// owned record's flags; ours are the fixed preset's, the same bits), with an item-effect bit 0-39 -> the item's name
uint32_t RowItemName(uint32_t row) {
    if (row >= 5 || R32(kPanelKinds + 4 * row) != kEmpty) return 0;
    uint32_t id = R32(kPanelId);
    if (id < kFirst5 || id >= kIds || G<uint8_t>(kOwned + 16 * id + 0xB) != id) return 0;
    uint64_t items = G<uint64_t>(kXlFlags + 8 * (id - kFirst5)) & 0xFFFFFFFFFFull;
    if (!items) return 0;
    uint32_t b = 0;
    while (!(items >> b & 1)) b++;
    uint32_t item = b < 25 ? b : b + 2;   // XL items 25-39 are the port's 27-41
    return R32(kItemNames + 4 * item);
}
uint32_t Row(X86Context& ctx) { return R32(ctx.ebp - 0x28); }   // 0x2D1A0's row counter

// XL bit 46: the unit's element fires on XL's attack flag 0x10, not 0x40000
bool Rule46(uint32_t unit) { return unit && (dw3::XlWeaponXlFlags(unit) >> 46 & 1); }

// XL's flag 0x10 per Xbox attack file (generated)
struct Attack10 {
    uint16_t file, size;
    uint8_t n, recs[4];
};
const Attack10 kAttack10[] = {
#include "xl_attack10.inc"
};
std::map<uint32_t, const Attack10*> g_tables;   // a loaded attack table's address -> its file's row

// the model list's index of model m (0x451E0 does it in the guest: the list 0x3946F0, 0x39 ends it)
int CallModelIndex(uint32_t m) {
    for (uint32_t k = 0; k < 0x1A; k++) {
        uint8_t t = G<uint8_t>(0x3946F0 + k);
        if (t == 0x39) return -1;
        if (t == m) return int(k);
    }
    return -1;
}
const Attack10* RowOf(uint32_t file) {
    for (const Attack10& a : kAttack10)
        if (a.file == file) return &a;
    return nullptr;
}
bool Listed(const Attack10* row, uint32_t index) {
    for (uint8_t i = 0; row && i < row->n; i++)
        if (row->recs[i] == index) return true;
    return false;
}
// has XL's copy of attack record `rec` flag 0x10? `owner` is the unit whose +0x2C it is (0x69A20: rec = its table
// +0x28 + (motion - 0x96) * 32; +0x19E its unit type, 0x45240), so the record's index and file come from the unit: the
// table may be any copy of the file (a player's own set is loaded by 0x44AF0, not 0x44BA0). The captured tables are
// the fallback.
bool Xl10Find(uint32_t rec, uint32_t owner, uint32_t& file, uint32_t& index) {
    file = 0, index = 0xFFFF;
    if (owner) {
        uint32_t base = R32(owner + 0x28), type = G<uint8_t>(owner + 0x19E), model = G<uint8_t>(owner + 0x252);
        int16_t f = G<int16_t>(0x23C6B8 + 16 * type + 0xA);
        // a playable officer's tables are his model's (0x45690), when the base is that slot's
        if (model < 0x29) {
            int16_t fm = G<int16_t>(0x21B140 + 0x120 * model + 0xE);
            uint32_t slot = R32(0x3AF770 + 0x90 * uint32_t(std::max(0, CallModelIndex(model))) + 0x18);
            if (fm > 0 && fm < 2006 && slot == base) f = fm;
        }
        if (base && rec >= base && f > 0 && f < 2006) {
            uint32_t off = rec - base, size = R32(0x22F748 + 16 * uint32_t(f));
            if (off < size && off % 32 == 0) {
                file = uint32_t(f), index = off / 32;
                return Listed(RowOf(file), index);
            }
        }
    }
    auto it = g_tables.upper_bound(rec);
    if (it == g_tables.begin()) return false;
    --it;
    uint32_t off = rec - it->first;
    if (off >= it->second->size || off % 32) return false;
    file = it->second->file, index = off / 32;
    return Listed(it->second, index);
}
// the same, logged when the attacker's record changes (a hit, not a frame)
bool Xl10(uint32_t rec, uint32_t unit, const char* where = nullptr) {
    uint32_t file, index;
    bool on = Xl10Find(rec, unit, file, index) || dw3::KafkaElement(rec, unit);
    static uint32_t last_rec = 0, last_unit = 0;
    if (where && unit && (rec != last_rec || unit != last_unit)) {
        last_rec = rec, last_unit = unit;
        LOGI("weapons: 5th weapon element gate (%s): unit %08X record %08X = file %u record %u (motion 0x%X), flags %08X, "
             "XL flag 0x10 %s, %zu tables known",
             where, unit, rec, file, index, index == 0xFFFF ? 0 : index + 0x96, rec ? R32(rec + 4) : 0, on ? "yes: element on" : "no",
             g_tables.size());
    }
    return on;
}
}  // namespace

// [[hook]] at 0x44B48 (0x44AF0, a single unit type's files, e.g. a player's own set: eax = the attack table file
// [esi+0xA] just loaded, esi = 0x23C6B8 + type * 16): remember it too
void Dw3XlAttackTableLoaded2(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t file = uint32_t(int32_t(G<int16_t>(ctx.esi + 0xA))), at = ctx.eax;
    if (!at || file >= 2006) return;
    uint32_t size = R32(0x22F748 + 16 * file);
    for (auto it = g_tables.begin(); it != g_tables.end();)
        it = (it->first < at + size && at < it->first + it->second->size) ? g_tables.erase(it) : std::next(it);
    if (const Attack10* row = RowOf(file)) {
        g_tables[at] = row;
        if (row->n) LOGI("weapons: attack table %u (a unit's own set) at %08X (XL's flag 0x10 on %u records, first %u)",
                         file, at, row->n, row->recs[0]);
    }
}

// [[hook]] at 0x4475B (0x44670, a model's files: eax = its attack table, the char table's +0xE file, edi = model *
// 0x120; the slot's +0x18, which 0x45690 gives a playable officer's unit +0x28): remember it. This is where a player's
// own moves come from (Liu Bei 638, Sima Yi 640, ... : the clones' own files, not the officer type's generic set)
void Dw3XlAttackTableModel(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t file = uint32_t(int32_t(G<int16_t>(ctx.edi + 0x21B14E))), at = ctx.eax;
    if (!at || file >= 2006) return;
    uint32_t size = R32(0x22F748 + 16 * file);
    for (auto it = g_tables.begin(); it != g_tables.end();)
        it = (it->first < at + size && at < it->first + it->second->size) ? g_tables.erase(it) : std::next(it);
    if (const Attack10* row = RowOf(file)) {
        g_tables[at] = row;
        if (row->n) LOGI("weapons: attack table %u (a character's own) at %08X (XL's flag 0x10 on %u records, first %u)",
                         file, at, row->n, row->recs[0]);
    }
}

// [[hook]] at 0x44C17 (0x44BA0, the unit types' files: eax = the attack table file [ebp-4] just loaded): remember it
void Dw3XlAttackTableLoaded(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t file = R32(ctx.ebp - 4), at = ctx.eax;
    if (!at || file >= 2006) return;
    const Attack10* row = nullptr;
    for (const Attack10& a : kAttack10)
        if (a.file == file) row = &a;
    // drop the tables this one's memory overlaps (an earlier battle's); its size from the file table (+8)
    uint32_t size = R32(0x22F748 + 16 * file);
    for (auto it = g_tables.begin(); it != g_tables.end();)
        it = (it->first < at + size && at < it->first + it->second->size) ? g_tables.erase(it) : std::next(it);
    if (row) g_tables[at] = row;
    if (row && row->n)
        LOGI("weapons: attack table %u at %08X (XL's flag 0x10 on %u records, first %u)", file, at, row->n, row->recs[0]);
}

// ---- the detail panel's item row ----
// [[hook]] at 0x2D7D3 (cmp [row*4 + 0x3443A4], 0x19: an empty row is blanked): a 5th weapon's built-in item gets the
// row drawn as an attribute; on_true 0x2D8FC
bool Dw3XlWeaponItemRow(X86Context& ctx, uint8_t* base) {
    (void)base;
    return RowItemName(Row(ctx)) != 0;
}
// [[hook]]s at 0x2DA46 / 0x2DA8C (push eax: the row's name, the stat text of the kind, for the width test / the draw):
// the item's name
void Dw3XlWeaponItemRowName(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t n = RowItemName(Row(ctx))) ctx.eax = n;
}
// [[hook]] at 0x2DACB (the row's value printed into [ebp-0x44] by "+%2d"): empty for the item (XL 0x2CD548 = "")
void Dw3XlWeaponItemRowValue(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (RowItemName(Row(ctx))) G<uint8_t>(ctx.ebp - 0x44) = 0;
}

// ---- the element rule of XL bit 46 (every 5th weapon) ----
// The hit 0x150B0 (attacker [ebp+8], attack record [ebp+0x10] = ebx, its flags eax = [ebx+4]):
// [[hook]] at 0x1517C (test eax, 0x40000 before the third element's (+0x280 bit 29) damage; XL 0x102628): a bit-46
// attacker without XL's flag 0x10 skips it; on_true 0x151D4
bool Dw3XlFifthElemCSkip(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Rule46(R32(ctx.ebp + 8)) && !Xl10(R32(ctx.ebp + 0x10), R32(ctx.ebp + 8), "hit, 3rd element");
}
// [[hook]] at 0x15181 (its je): a bit-46 attacker with XL's flag 0x10 goes on to the element test; on_true 0x15183
bool Dw3XlFifthElemCGo(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Rule46(R32(ctx.ebp + 8));
}
// [[hook]] at 0x1534D (and ecx, 0x40000 with ecx = the flags: the gate of the first and second elements, +0x280 bits
// 27 / 28; XL 0x102A50 / 0x102AD8): for a bit-46 attacker the gate is flag 0x10
void Dw3XlFifthElemAB(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Rule46(R32(ctx.ebp + 8))) ctx.ecx = Xl10(R32(ctx.ebp + 0x10), R32(ctx.ebp + 8), "hit, 1st / 2nd element") ? 0x40000 : 0;
}
// [[hook]] at 0x8B3C0 (and edx, 0x40000 with edx = the attack flags of record [[esp+0xC]+0x2C]: the element's hit
// effect, unit [esp+0x10]; XL 0x15D08C): the same gate
void Dw3XlFifthElemFx(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (Rule46(R32(ctx.esp + 0x10))) ctx.edx = Xl10(R32(R32(ctx.esp + 0xC) + 0x2C), R32(ctx.esp + 0xC)) ? 0x40000 : 0;
}
// [[hook]] at 0x8AF3F (test [edx+4], 0x40000 before the third element's test on unit ecx; XL 0x15E424): a bit-46 unit
// without XL's flag 0x10 skips it; on_true 0x8B1E2
bool Dw3XlFifthElemC2Skip(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Rule46(ctx.ecx) && !Xl10(ctx.edx, R32(ctx.esi + 0xC8));   // edx = [[esi+0xC8]+0x2C]
}
// [[hook]] at 0x8AF46 (its je): a bit-46 unit with flag 0x10 goes on; on_true 0x8AF4C
bool Dw3XlFifthElemC2Go(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Rule46(ctx.ecx);
}

// ---- XL bit 45: the hit effect type 0x19 ----
namespace {
constexpr uint32_t kSpark19 = 0x640000 + 0x3F00;   // .xlweap + 0x3F00 (free: cell 4 ends at 0x32A0, pictures at 0x4000)
constexpr uint32_t kWindType = 0x19;
// XL 0x28B940 + 0x19 * 0x30 (SLUS_206.17), the Xbox's entry format: +4 flags 0x40000000, +0x20 60.0f, +0x24 50.0f,
// +0x28 0x12, +0x2C 2
constexpr uint8_t kXlSpark19[0x30] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x14, 0x00, 0x11, 0x00, 0x00,
    0x0E, 0x14, 0x25, 0x00, 0x00, 0x00, 0x25, 0x00, 0x00, 0x0B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x70, 0x42, 0x00, 0x00, 0x48, 0x42, 0x12, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00};
uint32_t Spark19() {
    for (uint32_t i = 0; i < sizeof(kXlSpark19); i++) G<uint8_t>(kSpark19 + i) = kXlSpark19[i];
    return kSpark19;
}
}  // namespace

// [[hook]] at 0x168C1 (push edx: the hit effect's type, edx = attack ecx's +0x1C, unit eax; XL 0x101308-0x101354): a
// bit-45 unit's non-Musou hit makes type 0x19 (type 7 stays)
void Dw3XlFifthWindSpark(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edx == 7 || (R32(ctx.ecx + 4) & 0x80000C) || !ctx.eax) return;
    if (dw3::XlWeaponXlFlags(ctx.eax) >> 45 & 1) ctx.edx = kWindType;
}
// [[hook]] at 0x314D3 (0x31470, ecx = the type's entry 0x21AA60 + type * 0x30, type [ebp+0x14]): type 0x19 -> XL's
void Dw3XlFifthWindEntry(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.ebp + 0x14) == kWindType) ctx.ecx = Spark19();
}
// [[hook]] at 0x3169A (0x31660, eax = the type's +0x24 scale just read from 0x21AA84 + type * 0x30): the same
void Dw3XlFifthWindScale(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.ebp + 0x14) == kWindType) ctx.eax = R32(Spark19() + 0x24);
}

// ---- XL's wind (bit 45, a swirl) and sun (bit 46 alone, a starburst) element icons on the detail panel ----
// XL 0x1FEB70 picks the icon from the weapon's flags: bit 42 / 43 / 44 / 45 / 46 -> 0-4, else 5 (none); 0x1FF0B8 draws
// icon i from its menu atlas at (992, 24 i), CLUT 0x35 + i. The Xbox (0x2DCC2: +0xC bits 27-29 -> 0-2, else 3 = none,
// hidden by 0x2D592) draws icon i at the same place with CLUT 0x37 + i. tools/xl/make_element_icons.py takes XL's icons
// 3 / 4 (pixels and CLUTs) into xl\runan\element_icons.bin; they are laid into the Xbox atlas's empty (992, 72-119)
// and its blank CLUTs 58 / 59 when the atlas (linkdataUS 1) loads, so the Xbox's own icon draw shows them as 3 / 4.
namespace {
constexpr uint32_t kIcon = 0x359C10;   // the panel's element icon (0-2, 3 = none)
bool g_icons_in = false;               // the atlas has XL's icons 3 / 4
bool g_xl_icon = false;                // the panel's icon 3 / 4 is XL's, shown
std::vector<uint8_t> g_icons;
}  // namespace

// [[hook]] at 0xD8AA3, in the HUD converter 0xD8AA0 (file [esp+0xC] after its sub esp, 8) past its entry, where
// src/game/button_icons.cpp knows the atlas by its hash and may lay the PlayStation buttons in: a 1024 x 256 4-bit
// picture with at least 60 CLUTs, its region (992, 72-119) empty or already ours, gets XL's icons 3 / 4
void Dw3XlElementIconsAtlas(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_icons.empty()) {
        std::ifstream f(app::ExeDir() / "xl" / "runan" / "element_icons.bin", std::ios::binary);
        g_icons.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (g_icons.size() != 4 + 2 * (24 * 12 + 64) || std::memcmp(g_icons.data(), "XLEI", 4)) {
            LOGW("weapons: xl\\runan\\element_icons.bin missing (tools\\xl\\make_element_icons.py), no wind / sun icons");
            g_icons.assign(1, 0);
            return;
        }
    }
    uint32_t t = R32(ctx.esp + 0xC);
    if (g_icons.size() < 4 || !t || std::memcmp(::kernel::HostPtr(t), "TIM2", 4)) return;
    // TIM2: 16-byte file header, then the picture's: +4 CLUT bytes, +8 pixel bytes, +0xC header size, +0x13 pixel
    // type, +0x14 / +0x16 width / height
    uint32_t clut = R32(t + 0x14), img = R32(t + 0x18), hdr = G<uint16_t>(t + 0x1C);
    if (G<uint16_t>(t + 0x24) != 1024 || G<uint16_t>(t + 0x26) != 256 || G<uint8_t>(t + 0x23) != 4 || clut < 60 * 64 ||
        img != 1024 * 256 / 2)
        return;
    uint32_t pix = t + 16 + hdr, pal = pix + img;
    const uint8_t* s = g_icons.data() + 4;
    // only into an empty region (or ours, a picture converted again)
    for (int i = 0; i < 2; i++, s += 64)
        for (int y = 0; y < 24; y++, s += 12) {
            const uint8_t* row = static_cast<const uint8_t*>(::kernel::HostPtr(pix + (24 * (3 + i) + y) * 512 + 496));
            for (int b = 0; b < 12; b++)
                if (row[b] && row[b] != s[b]) {
                    LOGW("weapons: the menu atlas at %08X has pictures where XL's element icons go, left as it is", t);
                    return;
                }
        }
    s = g_icons.data() + 4;
    for (int i = 0; i < 2; i++) {   // icons 3, 4
        for (int y = 0; y < 24; y++, s += 12)
            std::memcpy(::kernel::HostPtr(pix + (24 * (3 + i) + y) * 512 + 992 / 2), s, 12);
        std::memcpy(::kernel::HostPtr(pal + 64 * (0x3A + i)), s, 64);
        s += 64;
    }
    if (!g_icons_in) LOGI("weapons: XL's wind / sun element icons laid into the menu atlas at %08X", t);
    g_icons_in = true;
}

// [[hook]] at 0x2DD04 (0x2DC90, the panel's icon just set from the record): a 5th weapon's XL icon 3 / 4
void Dw3XlElementIconPick(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_xl_icon = false;
    uint32_t id = R32(kPanelId);
    if (id >= kFirst5 && id < kIds && !g_icons_in) {
        static bool told = false;
        if (!told) LOGW("weapons: detail panel of a 5th weapon, but XL's element icons are not in the menu atlas");
        told = true;
    }
    if (!g_icons_in || R32(kIcon) < 3 || id < kFirst5 || id >= kIds) return;
    uint64_t fl = G<uint64_t>(kXlFlags + 8 * (id - kFirst5));
    if (fl >> 42 & 7) return;   // elements 0-2: the Xbox's own icon already
    if (fl >> 45 & 1) ::kernel::W32(kIcon, 3), g_xl_icon = true;
    else if (fl >> 46 & 1) ::kernel::W32(kIcon, 4), g_xl_icon = true;
    static uint32_t last = 0;
    if (g_xl_icon && id != last) LOGI("weapons: detail panel, weapon %u: XL's %s icon", id, R32(kIcon) == 3 ? "wind" : "sun");
    last = id;
}
// [[hook]] at 0x2DDD0 (the panel cleared; it sets the icon to 3)
void Dw3XlElementIconClear(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_xl_icon = false;
}
// [[hook]] at 0x2D592 (cmp [0x359C10], 3; jge: no icon): XL's 3 / 4 are drawn; on_true 0x2D59F
bool Dw3XlElementIconShow(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return g_xl_icon && g_icons_in && (R32(kIcon) == 3 || R32(kIcon) == 4);
}

// ---- XL bit 45 (wind): what its hit effect type 0x19 does on a hit ----
// XL's hit effect objects are the attacks' invisible hit volumes (XL 0x1E8A00, the Xbox's 0x31780 / 0x31A00). When
// one hits a unit of the other side, XL 0x1E8D08 sets a flag ([gp-0x7158]) = the volume's type (+0x58) is 0x19 for the
// hit (0x1024E0); the hit (XL 0x102D30) then gives the target the knockback speeds 4.0 / 18.0 (+0x10 / +0x14) in
// place of the attack's (+0x10 / +0x11): the wind's hits throw the enemy up and away. That is all of it: no model,
// particle or file of its own (the Xbox has none missing).
namespace {
bool g_wind_hit = false;
}
// [[hook]] at 0x31BEA (a hit volume, ebx = it + 0x40, hits unit eax: call 0x150B0): is it XL's wind (type 0x19)?
void Dw3XlWindHitBegin(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_wind_hit = G<uint8_t>(ctx.ebx + 0x18) == kWindType;
    static bool told = false;
    if (g_wind_hit && !told) LOGI("weapons: XL's wind hit (unit %08X): knocked up", ctx.eax);
    told |= g_wind_hit;
}
// [[hook]] at 0x31BEF (the call returned)
void Dw3XlWindHitEnd(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_wind_hit = false;
}
// [[hook]] at 0x154E5 (0x150B0 set the target esi's knockback +0x10 / +0x14 from the attack): XL's wind's 4 / 18
void Dw3XlWindKnock(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_wind_hit) return;
    ::kernel::W32(ctx.esi + 0x10, 0x40800000);   // 4.0f
    ::kernel::W32(ctx.esi + 0x14, 0x41900000);   // 18.0f
}

// ---- XL bit 45 (wind): the wind cloud ----
// XL's hit volumes run a per-type effect each frame (XL 0x1E98BC, a switch on +0x58 over 26 types; the Xbox's 0x3107C
// has 22): type 0x19 calls 0x11A330 -> 0x125C60(volume + 0x20 position, volume + 0x10 direction), every frame the volume
// lives, so a wind volume leaves a stream of small swirling clouds drifting along its direction. 0x125C60 makes a
// sprite effect (pool 0x164370(6), sprite sheet [gp-0x7518] picture 0x2D, size 80, colour 180 / 250 / 250, alpha 0x80)
// orbiting its start point (radius 25-80, a random start angle, turning pi/6-pi/3 a frame) while drifting, fading 4 a
// frame (update 0x125E50). Everything it uses is stock: the Xbox's builders are the same with its own addresses
// (XL 0x164370 = 0x90C10, 0x1C5FA0 = 0x535D0 with sheet [gp-0x7518] = descriptor 0x3B1C50 (both picture 0x2D in their
// other effects), 0x1C5F20 = 0x4F3E0, 0x1C5000 = 0x4F9D0 (colour), 0x1C5D00 / 0x1C5CA0 / 0x1647D0 = 0x4F3F0 / 0x4F530 /
// 0x90C00 (step, done, free); the effect object's fields are the same). No XL file is needed.
// The update runs from the fire's update 0x49AD0 (its entry hooked: an object tagged as ours runs this instead).
namespace {
constexpr uint32_t kWindUpdate = 0x49AD0, kWindTag = 0x444E4957;   // "WIND" at +0x33C (the start point's w, unused)
std::unordered_set<uint32_t> g_winds;
uint32_t g_rng = 0x1234567;
float Rand01() {   // XL: rand() / 2^31
    g_rng = g_rng * 1103515245u + 12345u;
    return float((g_rng >> 8) & 0xFFFFFF) / 16777216.0f;
}
float& F(uint32_t a) { return G<float>(a); }
uint32_t Bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
constexpr float kPi = 3.14159265f;

void WindCloud(X86Context& ctx, uint32_t pos, uint32_t dir) {
    uint32_t o = ::kernel::CallGuest(ctx, 0x90C10, {6});
    if (!o) return;
    ::kernel::CallGuest(ctx, 0x535D0, {o, pos, Bits(80.0f), Bits(80.0f), 0x3B1C50, 0x2D, 0x80});
    ::kernel::CallGuest(ctx, 0x4F3E0, {o});
    ::kernel::CallGuest(ctx, 0x4F9D0, {o, 0xB4, 0xFA, 0xFA, 0x80});
    G<uint8_t>(o + 0x2E8) = G<uint8_t>(o + 0x2E9);
    G<uint8_t>(o + 0x2EB) = 1;
    float r1 = Rand01();
    F(o + 0x254) += 160.0f * r1 - 120.0f;
    F(o + 0x300) = 25.0f + 55.0f * (1.0f - r1) * Rand01();
    F(o + 0x304) = 2.0f * kPi * Rand01() - kPi;
    F(o + 0x308) = kPi * (1.0f / 6.0f + Rand01() / 6.0f);
    std::memcpy(::kernel::HostPtr(o + 0x330), ::kernel::HostPtr(pos), 16);
    std::memcpy(::kernel::HostPtr(o + 0x340), ::kernel::HostPtr(dir), 16);
    std::memset(::kernel::HostPtr(o + 0x350), 0, 16);
    ::kernel::W32(o + 0x33C, kWindTag);
    ::kernel::W32(o + 0x364, kWindUpdate);
    g_winds.insert(o);
    static bool told = false;
    if (!told) LOGI("weapons: XL's wind cloud made (effect %08X)", o);
    told = true;
}
}  // namespace

// [[hook]] at 0x3107C (0x31040, a hit volume's per-type effect: ecx = its type, ebx = it + 0x10; cmp ecx, 0x15; ja to
// the common part): XL's type 0x19 makes a wind cloud (XL 0x1E9AF8)
void Dw3XlWindVolume(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.ecx == kWindType) WindCloud(ctx, ctx.ebx + 0x10, ctx.ebx);
}
// [[hook]] at 0x49AD0, the fire effect's update (its object [esp+4]): a wind cloud runs XL's 0x125E50 instead; on_true
// 0x49B7D (ret)
bool Dw3XlWindCloudUpdate(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t o = R32(ctx.esp + 4);
    if (!g_winds.count(o)) return false;
    if (R32(o + 0x33C) != kWindTag || R32(o + 0x364) != kWindUpdate) {   // freed and reused by the game
        g_winds.erase(o);
        return false;
    }
    ::kernel::CallGuest(ctx, 0x4F3F0, {o});
    if (::kernel::CallGuest(ctx, 0x4F530, {o})) {
        ::kernel::W32(o + 0x33C, 0);
        g_winds.erase(o);
        ::kernel::CallGuest(ctx, 0x90C00, {o});
        return true;
    }
    uint8_t a = G<uint8_t>(o + 0x2E3);
    G<uint8_t>(o + 0x2E3) = a < 4 ? 0 : uint8_t(a - 4);
    float ang = F(o + 0x304), rad = F(o + 0x300);
    F(o + 0x250) = F(o + 0x330) + rad * std::cos(ang);   // GUESS: XL 0x1B5048 / 0x1B5300 are cos / sin
    F(o + 0x258) = F(o + 0x338) + rad * std::sin(ang);
    F(o + 0x25C) = 1.0f;
    for (int i = 0; i < 4; i++) F(o + 0x350 + 4 * i) += F(o + 0x340 + 4 * i);
    for (int i = 0; i < 4; i++) F(o + 0x250 + 4 * i) += F(o + 0x350 + 4 * i);
    ang -= F(o + 0x308);
    while (ang < -kPi) ang += 2 * kPi;
    while (ang > kPi) ang -= 2 * kPi;
    F(o + 0x304) = ang;
    F(o + 0x2A8) = (2.0f * Rand01() - 1.0f) * kPi;
    return true;
}

// ---- Zhang Jiao's Thunder Staff (XL 0x1029D8, 0x15D344) ----
// Kept on purpose (the user's call, 2026-11-07): in the port his attacks proc both fire and lightning, where XL turns
// them all to lightning. It buffs a weak character; don't "fix" it to XL's lightning only.
// XL: a unit of character 0x1B (Zhang Jiao; XL +0x241, the Xbox's +0x251 = the officer row's +0) with element B (lightning:
// XL bit 43, the Xbox's +0x280 bit 28) turns his attacks' forced elements (flags 0x2000000 fire / 0x4000000) into
// lightning: the hit gets +0x1A8 0x40 (not fire's 0x20) and the lightning effect. His own file flags 0x2000000 on C4 (record
// 11), C6 (14, and its sequel 59-62) and all his Musou records, so with the Thunder Staff they are lightning (as
// kongming.net: C4, C6, Musou). (XL also gives his hits volume types 0x16 / 0x17 for 0x0B / 0x0C there, XL 0x101358, with
// their own effects: not ported, the Xbox has no such types.)
namespace {
bool ZhangJiaoBolt(uint32_t unit, uint32_t flags) {
    return unit && G<uint8_t>(unit + 0x251) == 0x1B && (R32(unit + 0x280) & 0x10000000) && (flags & 0x6000000);
}
}  // namespace
// [[hook]] at 0x15344 (0x150B0, test eax, 0x2000000: a forced fire; attacker [ebp+8]): Zhang Jiao's lightning; on_true
// 0x1537B (+0x1A8 |= 0x40)
bool Dw3XlZhangJiaoHit(X86Context& ctx, uint8_t* base) {
    (void)base;
    bool on = ZhangJiaoBolt(R32(ctx.ebp + 8), ctx.eax);
    static bool told = false;
    if (on && !told) LOGI("weapons: Zhang Jiao's Thunder Staff: a forced element is lightning");
    told |= on;
    return on;
}
// [[hook]] at 0x8B509 (test edi, 0x2000000: the forced element's effect, unit [esp+0x10]): his is lightning's;
// on_true 0x8B525
bool Dw3XlZhangJiaoFx(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ZhangJiaoBolt(R32(ctx.esp + 0x10), ctx.edi);
}
