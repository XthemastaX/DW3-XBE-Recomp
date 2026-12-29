// XL's 5th weapons won as XL wins them (user, 2026-11-07; research side-session-notes xl_5th_weapons_unlocks.md,
// xl_5th_weapons_dump.txt). The weapons themselves (ids 130-170) are src/game/xl_weapons.cpp.
//
// XL uses the base game's 4th-weapon machinery, which the Xbox has:
//   1. a hidden crate in the map's object file (cb2): kind +7 = 2, group +9 = N (hidden until group N opens), item
//      +0xA = drop code + 1; 5th crates 0xB5..0xDD = character 0..40 (drop 0xB4 + c = weapon box 0x32 + id 130 + c);
//   2. a stage event (the slot's condition / action files) testing "a player is character C" (type 14) and "difficulty
//      == 3" (type 17, Very Hard) plus the stage's own conditions; its action 21 opens group N (message "A Special Item
//      has been discovered!" and a map marker come with it, actions 1 and 38 / 26-27);
//   3. at battle setup a crate gate hides for good a crate whose code is a 4th / 5th weapon unless the difficulty and
//      the character match (XL 0x1061A0, the Xbox's 0x394AE has the 4th branch only).
// This file: the data (xl\runan\fifth_unlocks.bin, tools\xl\make_5th_unlocks.py: XL's 5th events in the base slots'
// event files, the crate bytes in the base cb2 files), the gate's 5th branch, XL's extra rule for Zhuge Liang's (type
// 14: 1000 K.O.s), Very Hard always selectable as in XL, and log lines.
//
// XL content only (user, 2026-11-07): with XL content (the master switch) off the game is stock. With it on, both of
// XL's modes have them, as XL: ORIGINAL (the base stages) serves every base slot's files; XTREME serves those of the
// base stages XTREME keeps (the slots XL's stages replace or hide, 0 / 1 Ru Nan, 4, 7, 8, 19, 22, 25, 27, 28, 29, 35,
// 36, 38: Huang Gai, Nu Wa, Sun Ce, Da Qiao, Fu Xi, Zhou Yu, Xiao Qiao, Ma Chao, Xiahou Yuan, Xu Huang, Guan Yu, Sun
// Shang Xiang, Zhang Fei, Cao Cao, Liu Bei, Xiahou Dun, Lu Xun, are won with ORIGINAL).
// XL-only stages already ported (59 Yuan Shao, 63 Meng Huo, 88 Zhang He) carry XL's own event files and cb2
// (tools\xl\port_musou_battles.py); they need only the gate. Not ported yet: 64, 67 (Diao Chan's: XL code 0x2204A0
// puts drop 0xBD on Lu Bu's unit), 72, 86, 92, 93.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t XlArchiveAppend(const std::vector<uint8_t>& data);   // src/game/xl_mode.cpp
bool XlApplied();
bool XlXtreme();
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFileTable = 0x22F740, kCacheFlags = 0x371330;
constexpr uint32_t kCb2Sectors = 0x21F078;   // per map, 16 bytes: {sector, sector count}: the cb2 read by raw sectors
                                             // (0x3A4FC, modes other than 9 / 10)
constexpr uint32_t kGb2Sectors = 0x221270;   // the same for the map's gb2 (0x71D3B; VS / Challenge use 0x2213E0)
// the crates' state blocks (0x93160 makes them at setup; the frame's 0x93A60 runs them): a list from [0x452CD4],
// block +0 next, +4 the object (its cb2 record copy at +0x54: id +0x58, group +0x5D, item +0x5E, position +0x60),
// +8 the group it waits for (the gb2 object's +0x96), +0xA state (0 hidden until its group's bit is in [0x452CD0],
// 1 shown, 2 broken, 4 off)
constexpr uint32_t kBlocks = 0x452CD4, kGroupMask = 0x452CD0;
constexpr uint32_t kSlot = 0x4117A4, kDifficulty = 0x41192C;
constexpr uint32_t kPlayerActive = 0x41181C, kPlayerChar = 0x411810, kPlayerKos = 0x4117DC, kPlayerStride = 0x78;
constexpr uint32_t kIsPlayed = 0x860F0;      // (character, 2): player 1 or 2 is active and is that character
constexpr uint32_t kOwned = 0x640000;        // .xlweap's owned records (weapons_xbe.py), +0xB = id, 0xAB none
constexpr uint32_t kFirst5 = 130, kFifth = 41;
constexpr uint8_t kFirstCrate = 0xB5, kLastCrate = 0xB5 + kFifth - 1;   // item byte = drop + 1

const char* const kNames[kFifth] = {
    "Zhao Yun", "Guan Yu", "Zhang Fei", "Xiahou Dun", "Dian Wei", "Xu Zhu", "Zhou Yu", "Lu Xun", "Taishi Ci",
    "Diao Chan", "Zhuge Liang", "Cao Cao", "Lu Bu", "Sun Shang Xiang", "Liu Bei", "Sun Jian", "Sun Quan", "Dong Zhuo",
    "Yuan Shao", "Ma Chao", "Huang Zhong", "Xiahou Yuan", "Zhang Liao", "Sima Yi", "Lu Meng", "Gan Ning", "Jiang Wei",
    "Zhang Jiao", "Xu Huang", "Zhang He", "Zhen Ji", "Huang Gai", "Sun Ce", "Wei Yan", "Pang Tong", "Meng Huo",
    "Zhu Rong", "Da Qiao", "Xiao Qiao", "Fu Xi", "Nu Wa"};

// XL's rules: XL content on (XTREME or ORIGINAL)
bool Active() { return dw3::XlMode(); }

// ---- the data: files served past the archive's end ----
struct Served {
    uint32_t file, size, flags, map, slot;
    uint32_t at = 0;            // its first sector past the archive's end
    uint32_t orig[3] = {};      // the file table entry before (sector, sectors, size)
    uint32_t orig_sec[2] = {};  // a cb2's / gb2's raw-sector entry before
};
constexpr uint32_t kXlOk = 1, kCb2 = 2, kGb2 = 4;
uint32_t SectorTable(const Served& s) {
    return s.map >= 23 ? 0 : (s.flags & kCb2) ? kCb2Sectors + 16 * s.map : (s.flags & kGb2) ? kGb2Sectors + 16 * s.map : 0;
}
std::vector<Served> g_served;

void DropCopy(uint32_t file, bool flags) {
    if (flags) G<uint8_t>(kCacheFlags + file) = 0;
    std::filesystem::path z = ::kernel::ResolvePath("Z:\\", 0);
    if (z.empty()) return;
    char nm[16];
    std::snprintf(nm, sizeof(nm), "DATA%04u", file);
    std::error_code ec;
    std::filesystem::remove(z / nm, ec);
}

// XL content on: ORIGINAL all of them; XTREME those of the base stages it keeps (the overlay leaves their files)
bool Wanted(const Served& s) {
    if (!dw3::XlMode()) return false;
    return dw3::XlApplied() ? (s.flags & kXlOk) != 0 : true;
}

// the crates seen at this battle's setup: (slot, group) -> (character, shown)
std::map<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, bool>> g_crates;
// XL's rare-item crates seen at setup: (slot, group) -> drop code
std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_rare;

// the crate blocks holding a 5th weapon or an XL rare item, logged with their state (what: when)
void LogSpecialCrates(const char* what) {
    int n = 0;
    for (uint32_t b = R32(kBlocks); b && n < 4096; b = R32(b), n++) {
        uint32_t obj = R32(b + 4);
        if (!obj) continue;
        uint8_t item = G<uint8_t>(obj + 0x5E);
        if (item < kFirstCrate) continue;
        LOGI("5th weapons: %s: crate item %02X object id %u: group %u, block %u group %u state %u, flags %02X, mask "
             "%08X", what, item, G<uint16_t>(obj + 0x58), G<uint8_t>(obj + 0x5D), G<uint8_t>(b + 0xB),
             G<uint8_t>(b + 8), G<uint8_t>(b + 0xA), G<uint8_t>(obj + 0x56), R32(kGroupMask));
    }
}
}  // namespace

namespace dw3 {

// image loaded (XlLoaded, before the game runs): the files past the archive's end, the entries they replace noted
void XlFifthLoad() {
    std::ifstream f(app::ExeDir() / "xl" / "runan" / "fifth_unlocks.bin", std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t n = 0;
    if (d.size() < 16 || std::memcmp(d.data(), "XL5U", 4) != 0 || (std::memcpy(&n, d.data() + 8, 4), n == 0) ||
        16 + 32ull * n > d.size()) {
        LOGW("5th weapons: fifth_unlocks.bin missing or bad (tools\\xl\\make_5th_unlocks.py), no 5th-weapon events");
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t e[8];
        std::memcpy(e, d.data() + 16 + 32 * i, 32);
        if (e[0] >= 2006 || uint64_t(e[2]) + e[1] > d.size()) continue;
        Served s{e[0], e[1], e[3], e[4], e[5]};
        s.at = XlArchiveAppend(std::vector<uint8_t>(d.begin() + e[2], d.begin() + e[2] + e[1]));
        for (int j = 0; j < 3; j++) s.orig[j] = R32(kFileTable + 16 * s.file + 4 * j);
        if (uint32_t t = SectorTable(s))
            for (int j = 0; j < 2; j++) s.orig_sec[j] = R32(t + 4 * j);
        g_served.push_back(s);
        DropCopy(s.file, false);
    }
    LOGI("5th weapons: fifth_unlocks.bin: %zu files (event files, cb2 and gb2 of the base stages)", g_served.size());
}

// the entries at the served files or back (after the image load and every XL mode switch)
void XlFifthSync() {
    uint32_t on = 0, off = 0;
    for (Served& s : g_served) {
        uint32_t e = kFileTable + 16 * s.file;
        uint32_t sectors = (s.size + 2047) / 2048;
        bool want = Wanted(s), now = R32(e) == s.at;
        if (want) {
            on++;
            if (!now) {
                W32(e, s.at), W32(e + 4, sectors), W32(e + 8, s.size);
                DropCopy(s.file, true);
            }
            if (uint32_t t = SectorTable(s)) W32(t, s.at), W32(t + 4, sectors);
        } else {
            off++;
            if (now) {   // ours still there (an entry no overlay run covers): the one from before back
                for (int j = 0; j < 3; j++) W32(e + 4 * j, s.orig[j]);
                DropCopy(s.file, true);
            }
            if (uint32_t t = SectorTable(s); t && R32(t) == s.at)
                for (int j = 0; j < 2; j++) W32(t + 4 * j, s.orig_sec[j]);
        }
    }
    if (!g_served.empty()) LOGI("5th weapons: %u files served, %u stock", on, off);
}

}  // namespace dw3

// ---- (a) the crate gate's 5th branch ----
// [[hook]] at 0x394AE, the battle setup's crate gate (esi = the object, its file record at +0x54: group +0x5D, item
// +0x5E; edi = the instance, ebp = its state block, ebx = 0x10). Codes 0x8C..0xB4 (4th) run the stock branch (Hard+
// and the character); 0xB5..0xDD (5th, XL 0x1061A0): difficulty >= 3 and 0x860F0(c - 0xB5, 2), else disabled as the
// stock does (flags &= ~1, instance +0x90 |= 0x10, state 4: never shown, not even by its group). on_true 0x394EA
// XL gates only 4th (0x8C..0xB4) and 5th (0xB5..0xDD) codes; the Xbox's 4th branch takes every code from 0x8C up, so a
// crate holding one of XL's rare items (0xDE..0xEC = drop codes 0xDD..0xEB, XL items 25-39; You Ting's Imperial
// Harness, 0xE3) was disabled for good: with XL content on those skip the gate, as in XL.
bool Dw3XlFifthCrateGate(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint8_t c = G<uint8_t>(ctx.esi + 0x5E);
    if (c > kLastCrate && Active()) {
        uint32_t slot = G<uint8_t>(kSlot), group = G<uint8_t>(ctx.esi + 0x5D);
        g_rare[{slot, group}] = c - 1u;
        LOGI("5th weapons: slot %u crate with XL item code %02X (group %u): not gated (XL's rare item); object id %u at "
             "(%.0f %.0f %.0f), block %u group %u state %u", slot, c - 1, group, G<uint16_t>(ctx.esi + 0x58),
             G<float>(ctx.esi + 0x60), G<float>(ctx.esi + 0x64), G<float>(ctx.esi + 0x68), G<uint8_t>(ctx.ebp + 0xB),
             G<uint8_t>(ctx.ebp + 8), G<uint8_t>(ctx.ebp + 0xA));
        // where to look, in the units of the events' map markers (action 38 takes the position / 100; You Ting's
        // Imperial Harness: (95, 530), its event's marker (85, 535))
        LOGI("5th weapons:   that crate is at map marker position (%.0f, %.0f)", G<float>(ctx.esi + 0x60) / 100,
             G<float>(ctx.esi + 0x68) / 100);
        return true;
    }
    if (c < kFirstCrate || c > kLastCrate || !Active()) return false;
    uint32_t ch = c - kFirstCrate, group = G<uint8_t>(ctx.esi + 0x5D), diff = R32(kDifficulty);
    bool shown = diff >= 3 && ::kernel::CallGuest(ctx, kIsPlayed, {ch, 2}) != 0;
    if (!shown) {
        G<uint8_t>(ctx.esi + 0x56) &= 0xFE;
        W32(ctx.edi + 0x90, R32(ctx.edi + 0x90) | 0x10);
        G<uint8_t>(ctx.ebp + 0xA) = 4;
    }
    uint32_t slot = G<uint8_t>(kSlot);
    g_crates[{slot, group}] = {ch, shown};
    LOGI("5th weapons: slot %u crate %s's (group %u) %s (difficulty %u); object id %u at (%.0f %.0f %.0f), flags "
         "%02X, block group %u state %u", slot, kNames[ch], group, shown ? "waits for its event" : "gated off", diff,
         G<uint16_t>(ctx.esi + 0x58), G<float>(ctx.esi + 0x60), G<float>(ctx.esi + 0x64), G<float>(ctx.esi + 0x68),
         G<uint8_t>(ctx.esi + 0x56), G<uint8_t>(ctx.ebp + 8), G<uint8_t>(ctx.ebp + 0xA));
    if (shown && G<uint8_t>(ctx.ebp + 8) != group)   // the gb2's +0x96 not served (fifth_unlocks.bin from before)
        LOGW("5th weapons: %s's crate waits for group %u, not %u: it would never show", kNames[ch],
             G<uint8_t>(ctx.ebp + 8), group);
    return true;
}

// [[hook]] at 0x92660, open crate group [esp + 4] (event action 21, from 0x61BB4): a 5th crate shown by its event
void Dw3XlFifthCrateOpen(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t group = R32(ctx.esp + 4) & 0xFF;
    if (auto r = g_rare.find({G<uint8_t>(kSlot), group}); r != g_rare.end()) {
        LOGI("5th weapons: event opened group %u: the crate of XL's rare item code %02X", group, r->second);
        LogSpecialCrates("group opened");
    }
    auto it = g_crates.find({G<uint8_t>(kSlot), group});
    if (it == g_crates.end()) return;
    LOGI("5th weapons: event opened group %u: %s's 5th weapon crate%s", group, kNames[it->second.first],
         it->second.second ? "" : " (gated off, stays hidden)");
    // the 5th crates' blocks now (the frame's state machine shows a state-0 block whose group bit is set)
    int n = 0;
    for (uint32_t b = R32(kBlocks); b && n < 4096; b = R32(b), n++) {
        uint32_t obj = R32(b + 4);
        if (!obj) continue;
        uint8_t item = G<uint8_t>(obj + 0x5E);
        if (item < kFirstCrate || item > kLastCrate) continue;
        LOGI("5th weapons:   crate %s's: object id %u group %u, block group %u state %u, flags %02X, mask %08X",
             kNames[item - kFirstCrate], G<uint16_t>(obj + 0x58), G<uint8_t>(obj + 0x5D), G<uint8_t>(b + 8),
             G<uint8_t>(b + 0xA), G<uint8_t>(obj + 0x56), R32(kGroupMask) | (1u << (group & 31)));
    }
}

// ---- (c) Diao Chan's: code, not a crate ----
// [[hook]] at 0x12E93, a unit spawning (eax = its record, esi = the live unit; cl = the record's drop, +0x17, which goes
// to the unit's +0x258 next): XL's unit setup (0x2204A0, slot 67, Diao Chan's Escape on Diao Chan's side) gives Lu Bu
// (side 1 record 0) drop 0xBD, her Imperial Mace, on Very Hard when a player is Diao Chan (0x15BFE0(9, 2); the Xbox's
// 0x860F0). Here on his spawn, XTREME only
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
void Dw3XlDiaoChanDrop(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlXtreme() || XlSlotOf(G<uint8_t>(kSlot)) != 67 || ctx.eax != R32(0x39CEB0)) return;
    if (R32(kDifficulty) != 3 || ::kernel::CallGuest(ctx, kIsPlayed, {9, 2}) == 0) return;
    ctx.ecx = (ctx.ecx & ~0xFFu) | 0xBD;
    LOGI("5th weapons: Diao Chan's Escape: Lu Bu carries Diao Chan's Imperial Mace (drop BD)");
}

// [[hook]] at 0x93AB1, the crate state machine (0x93A60) showing a hidden crate whose group opened (esi = the block,
// eax = the object): a 5th-weapon or XL rare-item crate's, logged
void Dw3XlSpecialCrateShown(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint8_t item = G<uint8_t>(ctx.eax + 0x5E);
    if (item < kFirstCrate || !Active()) return;
    LOGI("5th weapons: slot %u crate item %02X (object id %u, group %u) now visible at (%.0f %.0f %.0f)",
         G<uint8_t>(kSlot), item, G<uint16_t>(ctx.eax + 0x58), G<uint8_t>(ctx.eax + 0x5D), G<float>(ctx.eax + 0x60),
         G<float>(ctx.eax + 0x64), G<float>(ctx.eax + 0x68));
}

// [[hook]] at 0xBB21C, an interim save's crates and opened groups restored (0x931D0, 0x92070; next 0x922A0 shows the
// open groups): the special crates' state, logged
void Dw3XlSpecialCratesRestored(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (Active()) LogSpecialCrates("interim save restored");
}

// [[hook]] at 0x93B80, a broken crate's drop (0x93A60's break, edi = the object, al = its item byte; next it spawns
// item - 1 with 0x79BB0): a 5th crate's
void Dw3XlFifthCrateBroken(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint8_t item = uint8_t(ctx.eax);
    if (item > kLastCrate && Active()) {
        LOGI("5th weapons: crate of XL's rare item broken (object id %u, item %02X): spawns code %02X",
             G<uint16_t>(ctx.edi + 0x58), item, item - 1);
        return;
    }
    if (item < kFirstCrate || item > kLastCrate) return;
    LOGI("5th weapons: %s's crate broken (object id %u, item %02X): spawns code %02X", kNames[item - kFirstCrate],
         G<uint16_t>(ctx.edi + 0x58), item, item - 1);
}

// [[hook]] at 0x79D43, a dropped item spawned (eax = its code, esi = the drop; 0x79BB0): a 5th weapon's box
void Dw3XlFifthBoxSpawned(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t code = ctx.eax;
    if (code < 0x32 + kFirst5 || code >= 0x32 + kFirst5 + kFifth) return;
    LOGI("5th weapons: %s's weapon box (code %02X) dropped, glow %u", kNames[code - 0x32 - kFirst5], code,
         G<uint8_t>(ctx.esi + 0x10E));
}

// [[hook]] at 0x7973F, the weapon box pickup (0x796E0) of a fixed weapon (eax = code - 0x32 = id >= 0x59): a 5th
// weapon's box (codes 0xB4..0xDC). Not owned: Dw3XlWeaponBox (0x79753, src/game/xl_weapons.cpp) gives its record;
// owned: the stock random box. Log only.
void Dw3XlFifthBoxPicked(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t id = ctx.eax;
    if (id < kFirst5 || id >= kFirst5 + kFifth) return;
    bool owned = G<uint8_t>(kOwned + 16 * id + 0xB) != 0xAB;
    LOGI("5th weapons: %s's 5th weapon box (code %02X) picked up%s", kNames[id - kFirst5], id + 0x32,
         owned ? ", already owned: a random weapon box instead" : "");
}

// ---- (b) Zhuge Liang's: XL's extra in condition type 14 ----
// [[hook]] at 0xC32A8, the condition evaluator's type 14 case (esi = the record: +0 event, +8 character, +0xA 0 =
// negated; edx = 0; the result at [esp + 0x14]). XL's 0x224D84: after the stock test, if slot [0x33490C] == 16,
// character 10 and event 21 and the result is true, it also needs a player (active) with K.O. count >= 1000 (XL
// 0x334944 + p * 0x90; Xbox 0x4117DC + p * 0x78). Only that record is done here, the stock way plus the rule; on_true
// 0xC36CA (the evaluator's return of [esp + 0x14])
bool Dw3XlFifthZhugeLiang(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Active() || G<uint8_t>(kSlot) != 16 || G<int16_t>(ctx.esi + 8) != 10 || R32(ctx.esi) != 21) return false;
    bool found = false;
    for (uint32_t p = 0; p < 2 && !found; p++)
        found = G<uint8_t>(kPlayerActive + p * kPlayerStride) && R32(kPlayerChar + p * kPlayerStride) == 10;
    bool r = G<int16_t>(ctx.esi + 0xA) == 0 ? !found : found;
    bool kos = false;
    if (r) {
        for (uint32_t p = 0; p < 2 && !kos; p++)
            kos = G<uint8_t>(kPlayerActive + p * kPlayerStride) && int32_t(R32(kPlayerKos + p * kPlayerStride)) >= 1000;
        static bool last = false;   // logged on change only
        if (kos != last) {
            last = kos;
            LOGI("5th weapons: Zhuge Liang's 5th (Chi Bi): %s", kos ? "1000 K.O.s reached" : "needs 1000 K.O.s");
        }
        r = kos;
    }
    W32(ctx.esp + 0x14, r ? 1 : 0);
    return true;
}

// ---- (f) Very Hard selectable ----
// [[hook]] at 0xA24E2, the Options' value cycle for the difficulty row (screen 2 row 0 = item 14 -> profile 0x2469C4):
// the stock has 4 values (EASY..VERY HARD) when [0x264BC2] & 2 (set at 0x356AD when a Musou Mode is finished on Hard,
// 0xBA680), else 3. XL drops that unlock: its Options' count for the row is a constant 5 (NOVICE..VERY HARD; LINKOVL
// opt 0x5CDF10, read by 0x5BAD20 / 0x5BC0B0, nothing writes it) and its unlock pass (0x22F4xx, the Xbox's 0x35520)
// has no Hard -> Very Hard tail. So with XL content on: 5 values always, NOVICE first, 6 with the port's VERY HARD (XL)
// (src/game/xl_options.cpp; 4 without the Options' pictures, which have their words). on_true 0xA24F4
int XlDifficultyValues();   // src/game/xl_options.cpp: 6, 5 or 0
bool Dw3XlFifthVeryHard(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!Active()) return false;
    int n = XlDifficultyValues();
    ctx.ecx = n ? uint32_t(n) : 4;
    return true;
}
