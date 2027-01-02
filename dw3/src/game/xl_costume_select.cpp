// XL's third costume on the Xbox character select: the Dynasty Tactics outfit of Lu Bu (0xC) and
// Sun Shang Xiang (0xD). The same stop serves Nu Wa's (0x28) Warriors Orochi 2 costume (k = 2) when the user's add-on
// pack is installed (src/game/wo2_nuwa.cpp: its pictures, face, battle files and voices; no unlock), and Lu Bu has a
// second stop after his Tactics one (k = 3, costume value 3): his Dynasty Warriors 2 costume, when its add-on pack is
// installed (src/game/dw2_lubu.cpp). Cao Cao (0xB) has a costume-2 stop (k = 4) for Ziluan's DW3-style outfit from
// DW3 Complete Edition Remastered when its add-on pack is installed (src/game/ziluan.cpp). Research: side-session-notes xl_costume_select.md (sections 2, 3, 3b, 4),
// xl_costume_select_hooks.md (this design), xl_warrior_pick.md (the select's slots and pads).
// The battle files (model, texture) are swapped in src/game/xl_costume.cpp (XlTacticsFiles). GUESS = not proven by code.
//
// What it does (user's design, 2026-11-07):
// - On the character select (0x380E0, slot loop 0x37D60), with Lu Bu or Sun Shang Xiang highlighted, a carousel
//   press (button 8 or 4, 0x37EFB / 0x37F6F) first stops on the Tactics outfit: no carousel turn, the full-body key
//   art becomes XL's Tactics picture (XL LINKDAT2 1474 #82 / #83) and the big face and the carousel face XL's Tactics
//   face (XL 2041 #0 / #1). The next press moves the carousel on, in its direction (XL 0x1E5D60 / 0x1E5E58); with
//   kOtherWayBack the opposite direction goes back to the normal outfit instead (no move).
// - Either confirm (0x110, or the alt costume button 0x400) on the stop stores costume 2 (0x442C0(slot, 2)), which
//   0x86A90 copies into P + 0x76 like 0 / 1. Elsewhere the alt colour button works as before. Once unlocked as XL
//   unlocks it (the unlocks below; 2026-11-08, before then unlocked from the start), every mode the select runs
//   except mode 0xC (it has no costumes: 0x37E5E / 0x37EC2), per slot.
// - Costume 2 elsewhere: the two screens that show a player's key art by costume (0xE6EE0, 0xB8F60 / 0xB9017:
//   0x37200(char + 0x29 * (costume != 0))) get the Tactics picture; the face cache (0x4236C8 / 0x423300 / 0x423304,
//   uploaded once at boot by 0x89540) shows the Tactics face for the battle (0x6E410 .. 0xBB620), like XL 0x1C3980.
// - Same character in VS (0x38067, mode 9): the Xbox forces the two players apart (0 <-> 1); with a 2 on either side
//   the picks are kept (GUESS: the Tactics model is per type, as in XL, so the two can't look apart anyway).
//
// Data (made by the parent, not here): xl\runan\tactics_art.bin = XL 1474 #82, #83, each a 0x3D-sector chunk
// (0x1E800 bytes, TIM2 384 x 320 8-bit: pixels + 0x40, CLUT + 0x1E040); xl\runan\tactics_faces.bin = XL 2041
// (container: count, sizes / 16, entries from ((count + 4) >> 2) << 4; TIM2 64 x 80 8-bit, pixels + 0x40, CLUT
// + 0x1440).
//
// Hooks (config/game.toml):
//   [[hook]]  # a slot's loop starting (0x37D60, eax = the slot): its Tactics stop off
//   at = 0x37D60
//   call = "Dw3XlTacticsSlot"
//   [[hook]]  # a slot opening / closing (0x378C0, eax = the slot): its Tactics stop off
//   at = 0x378C0
//   call = "Dw3XlTacticsSlot"
//   [[hook]]  # the carousel turning (0x377D0; every cursor move): the active slot leaves the Tactics stop
//   at = 0x377D0
//   call = "Dw3XlTacticsTurn"
//   [[hook]]  # button 8 pressed (its sound played; esi slot, edi cursor): Lu Bu / Sun Shang Xiang stop on Tactics
//   at = 0x37F25
//   call = "Dw3XlTacticsPrev"
//   on_true = 0x38059   # one frame (0x376D0), back to the loop: no carousel turn
//   [[hook]]  # button 4 pressed (its sound played; esi slot, edi cursor): the same
//   at = 0x37F9F
//   call = "Dw3XlTacticsNext"
//   on_true = 0x38059
//   [[hook]]  # confirm 0x110 storing the costume (0x442C0(slot [esp], 0 [esp + 4])): 2 on the Tactics stop
//   at = 0x37E7D
//   call = "Dw3XlTacticsConfirm"
//   [[hook]]  # confirm 0x400 storing the costume (0x442C0(slot [esp], 1 [esp + 4])): 2 on the Tactics stop
//   at = 0x37ED2
//   call = "Dw3XlTacticsConfirm"
//   [[hook]]  # VS, same character in both slots (mode 9, slot 2 done): keep the picks when one is Tactics
//   at = 0x38090
//   call = "Dw3XlTacticsSameChar"
//   on_true = 0x380A8   # mov [ebx], edi; return
//   [[hook]]  # the key art's draw (0x36170): its CLUT (edx; ecx the type shown)
//   at = 0x361AB
//   call = "Dw3XlTacticsArtClut"
//   [[hook]]  # the key art's draw: tile esi's texture (ecx)
//   at = 0x361DC
//   call = "Dw3XlTacticsArtTile"
//   [[hook]]  # the big face's draw (0x894E0(face [esp], 0))
//   at = 0x36A73
//   call = "Dw3XlTacticsFace"
//   [[hook]]  # ... drawn: the cache back
//   at = 0x36A78
//   call = "Dw3XlTacticsFaceDone"
//   [[hook]]  # a carousel face's draw (0x894E0(face [esp], 0))
//   at = 0x36903
//   call = "Dw3XlTacticsFace"
//   [[hook]]  # ... drawn
//   at = 0x36908
//   call = "Dw3XlTacticsFaceDone"
//   [[hook]]  # slot 2: player 1's chosen face (0x894E0([0x372954] [esp], 0))
//   at = 0x35AC1
//   call = "Dw3XlTacticsDoneFace"
//   [[hook]]  # ... drawn
//   at = 0x35AC6
//   call = "Dw3XlTacticsFaceDone"
//   [[hook]]  # the select's cleanup (0x36E30) past its key art freed (0x360F0): the Tactics pictures freed too
//   at = 0x36F51
//   call = "Dw3XlTacticsSelectEnd"
//   [[hook]]  # a battle's set-up (0x6E410, every battle runner): the Tactics faces for players in costume 2
//   at = 0x6E410
//   call = "Dw3XlTacticsBattleFaces"
//   [[hook]]  # a battle's end (0xBB620, every battle runner): the normal faces back
//   at = 0xBB620
//   call = "Dw3XlTacticsBattleOver"
//   [[hook]]  # Free Mode's results done (0x6E690): a won battle against the Tactics Lu Bu unlocks his costume
//   at = 0x6E718
//   call = "Dw3XlTacticsFreeWon"
//   [[hook]]  # 0xE6EE0's key art read (0x37200 returned, eax the buffer; esi the player)
//   at = 0xE6F17
//   call = "Dw3XlTacticsArtRead1"
//   [[hook]]  # 0xB8F60's key art read, two-player list (eax the buffer; ebx the entry: + 0 char, + 0x2C costume)
//   at = 0xB8FBE
//   call = "Dw3XlTacticsArtRead2"
//   [[hook]]  # 0xB9017's key art read, one player (eax the buffer; esi char, ebx costume)
//   at = 0xB9035
//   call = "Dw3XlTacticsArtRead3"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3::xlbg {
bool System();        // src/game/xl_bodyguards.cpp: XL's bodyguard system runs (else the Xbox's own)
bool WarriorMode();   // XL's WARRIOR BODYGUARD picked for this battle
}
namespace dw3 {
void XlTacticsFiles(int k, bool on);   // src/game/xl_costume.cpp: the Tactics outfit's battle files in / out
// src/game/wo2_nuwa.cpp: Nu Wa's WO2 costume (k = 2 here) from the user's add-on pack, when installed
bool Wo2NuWaReady();
const uint8_t* Wo2NuWaArt(bool second);
bool Wo2NuWaSecondReady();   // ... and her second colour (k = 9, costume value 3)
const uint8_t* Wo2NuWaFace();
const uint8_t* Wo2NuWaGameOver();
void Wo2NuWaBattle(bool on);
// src/game/dw2_lubu.cpp: Lu Bu's Dynasty Warriors 2 costume (k = 3 here, costume value 3) from the user's add-on pack
bool Dw2LuBuReady();
const uint8_t* Dw2LuBuArt();
const uint8_t* Dw2LuBuFace();
const uint8_t* Dw2LuBuGameOver();
void Dw2LuBuBattle(bool on);
// src/game/ziluan.cpp: Cao Cao's Ziluan costume (k = 4 here, costume value 2) from the user's add-on pack
bool ZiluanReady();
const uint8_t* ZiluanArt();
const uint8_t* ZiluanFace();
const uint8_t* ZiluanGameOver();
void ZiluanBattle(bool on);
// src/game/hutao.cpp: Zhao Yun's Hu Tao costume (k = 5 here, costume value 2) from the user's add-on pack
bool HuTaoReady();
bool HuTaoAltReady();              // ... and Hu Tao's second outfit (k = 7, costume value 3)
const uint8_t* HuTaoArt(int look);
const uint8_t* HuTaoFace(int look);
const uint8_t* HuTaoGameOver(int look);
void HuTaoBattle(bool on, int look, int cpu);
bool Dw2LuBuStockSlot(bool alternate);   // src/game/dw2_lubu.cpp
// src/game/kafka.cpp: Zhen Ji's Kafka costume (k = 6 here, costume value 2) from the user's add-on pack
bool KafkaReady();
const uint8_t* KafkaArt();
const uint8_t* KafkaFace();
const uint8_t* KafkaGameOver();
void KafkaBattle(bool on);
// src/game/raiden.cpp: Guan Yu's Raiden Shogun costume (k = 8 here, costume value 2) from the user's add-on pack
bool RaidenReady();
const uint8_t* RaidenArt();
const uint8_t* RaidenFace();
const uint8_t* RaidenGameOver();
void RaidenBattle(bool on);
// src/game/lingqi.cpp: Lu Ling Qi for Lu Bu (k = 10 here, costume value 4, host 0) from the user's add-on pack
bool LingQiReady(int host);
const uint8_t* LingQiArt(int host);
const uint8_t* LingQiFace(int host);
const uint8_t* LingQiGameOver(int host);
void LingQiBattle(int host, bool on, bool type);
void LingQiShared(int host);
// src/game/dongbai.cpp: Dong Bai for Dong Zhuo (k = 11 / 12 here, her two dresses, costume values 2 / 3) from the user's add-on pack
bool DongBaiReady(int look);
const uint8_t* DongBaiArt(int look);
const uint8_t* DongBaiFace(int look);
const uint8_t* DongBaiGameOver(int look);
void DongBaiBattle(bool on, int look, int cpu);
// src/game/guinaifen.cpp: Ma Chao's costume (k = 14 here, costume value 2) from the user's add-on pack
bool GuinaifenReady();
const uint8_t* GuinaifenArt();
const uint8_t* GuinaifenFace();
const uint8_t* GuinaifenGameOver();
void GuinaifenBattle(bool on);
uint32_t CostumeMirrorType();   // a mirror match's character type (~0: none): the face cache keeps the stock face
void CostumeMirrorEnd();
void CostumeUnitsReset();
bool XlTacticsMirror(int k, int player);   // src/game/xl_costume.cpp: a Tactics costume vs its normal outfit
bool XlSpecialChiBi();   // src/game/xl_special_chibi.cpp: this Free Mode battle is XL's special Chi Bi (L2 + R2 start)
bool XlXtreme();         // src/game/xl_mode.cpp
}
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp: the running slot's XL stage
void XlItemsChanged();   // src/game/xl_items.cpp: xl_items.bin to be written at the next save

// ---- the unlocks (XL: [0x29CCF8] Lu Bu, [0x29CCFC] Sun Shang Xiang, in XL's save; research xl_costume_select.md) ----
// Saved in xl_items.bin as the "XLTC" block (after XL's bodyguard interim state): a save without it starts locked, as
// a new game does. The checks run with XL content on only.
// - Sun Shang Xiang (XL 0x1D83D4-0x1D8480, in the main menu's set-up 0x1D7FC0): every one of the 41 characters'
//   merit (record + 0xC) >= 99999 and every weapon id 0-170 owned (+0xB != 0xAB). Here it runs when a select slot
//   opens (0x37D60 / 0x378C0), the first moment the flag matters; XL's main menu always comes before the select.
// - Lu Bu (XL 0x144FC4): a won Free Mode battle against the Tactics Lu Bu, who appears (XL 0x1588E0 bit value 4) in
//   Free Mode (0x411928 == 7), not unlocked yet, nobody (player or Warrior bodyguard) playing Lu Bu, difficulty 3
//   (Very Hard, 0x41192C), slot 0x49 (XL's Chi Bi, Dong Zhuo's side), and the Musou progress (record + 0x14) == 10
//   (cleared) for Diao Chan, Lu Bu, Dong Zhuo, Yuan Shao, Zhang Jiao, Meng Huo, Zhu Rong. XL's other path to the same
//   enemy (0x144EF4, the special Chi Bi's L2 + R2 start, once the costume is unlocked) is src/game/xl_special_chibi.cpp
//   (LT + RT here), which also gives both paths XL's white / silver enemy soldiers and Cham-ba-ra. XL's slot 0x49 runs
//   as XTREME's slot 17 here (XlSlotOf).
// - XL also opens the alternate colour of the unlocked one's kingdom (0x1E5200: Lu Bu -> Other, Sun Shang Xiang ->
//   Wu; XL otherwise opens a kingdom's alternate colours once one of its characters cleared Musou Mode). The Xbox has
//   no such lock (the alt confirm 0x37EB2 always works), so nothing to port there.
namespace dw3 {
bool g_tactics_unlocked[2] = {};   // 0 Lu Bu, 1 Sun Shang Xiang
bool g_tactics_enemy = false;      // this battle has the Tactics Lu Bu as the enemy (XL 0x334AF7 bit value 4)

void XlTacticsUnlock(int k, bool on, const char* why) {
    if (k < 0 || k > 1 || g_tactics_unlocked[k] == on) return;
    g_tactics_unlocked[k] = on;
    XlItemsChanged();
    LOGI("xl costume: %s's Tactics costume %s (%s)", k ? "Sun Shang Xiang" : "Lu Bu", on ? "unlocked" : "locked", why);
}
bool XlTacticsUnlocked(int k) { return k >= 0 && k < 2 && g_tactics_unlocked[k]; }

namespace {
constexpr char kTacticsTag[4] = {'X', 'L', 'T', 'C'};
constexpr uint8_t kTacticsVersion = 1;
constexpr uint32_t kCharRecords = 0x263D48, kCharRecord = 0x24, kWeaponOwned = 0x640000;
}  // namespace

// xl_items.bin: "XLTC", version, length, then the bytes (Lu Bu, Sun Shang Xiang)
void XlTacticsWrite(std::ostream& f) {
    uint8_t d[8] = {uint8_t(kTacticsTag[0]), uint8_t(kTacticsTag[1]), uint8_t(kTacticsTag[2]), uint8_t(kTacticsTag[3]),
                    kTacticsVersion, 2, uint8_t(g_tactics_unlocked[0]), uint8_t(g_tactics_unlocked[1])};
    f.write(reinterpret_cast<const char*>(d), sizeof(d));
}
void XlTacticsRead(std::istream& f) {
    g_tactics_unlocked[0] = g_tactics_unlocked[1] = false;   // a file from before: locked
    uint8_t h[6], d[255] = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h)) || std::memcmp(h, kTacticsTag, 4) || h[4] < 1 || h[5] < 2 ||
        !f.read(reinterpret_cast<char*>(d), h[5]))
        return;
    g_tactics_unlocked[0] = d[0] != 0;
    g_tactics_unlocked[1] = d[1] != 0;
    LOGI("xl costume: Tactics costumes from the save: Lu Bu %s, Sun Shang Xiang %s", d[0] ? "unlocked" : "locked",
         d[1] ? "unlocked" : "locked");
}
void XlTacticsNewGame() { g_tactics_unlocked[0] = g_tactics_unlocked[1] = false; }

// XL 0x1D83D4: all 41 at the merit cap and weapons 0-170 all owned -> Sun Shang Xiang's
// What still stands in the way is logged when it changes.
void XlTacticsCheckSsx() {
    if (!XlMode() || g_tactics_unlocked[1]) return;
    static int last_char = -2, last_weapon = -2;
    auto why = [](int c, int w) {
        if (c == last_char && w == last_weapon) return;
        last_char = c, last_weapon = w;
        if (c >= 0) LOGI("xl costume: Sun Shang Xiang's Tactics costume waits: character %d's merit is below 99999", c);
        else LOGI("xl costume: Sun Shang Xiang's Tactics costume waits: weapon %d not owned", w);
    };
    for (uint32_t c = 0; c < 0x29; c++)
        if (int32_t(::kernel::R32(kCharRecords + kCharRecord * c + 0xC)) < 99999) return why(int(c), -1);
    for (uint32_t id = 0; id < 0xAB; id++)
        if (::kernel::G<uint8_t>(kWeaponOwned + 16 * id + 0xB) == 0xAB) return why(-1, int(id));
    XlTacticsUnlock(1, true, "every character at 99999 merit, every weapon owned");
}

// XL 0x1588E0 (0x158C30-0x158CF4): the Tactics Lu Bu as the enemy of this battle
bool XlTacticsLuBuEnemy() {
    if (!XlMode() || g_tactics_unlocked[0] || ::kernel::R16(0x411928) != 7) return false;
    // XL's slot 0x49 (Chi Bi, Dong Zhuo's side) is XTREME's slot 17 here
    if (!XlXtreme() || XlSlotOf(::kernel::G<uint8_t>(0x4117A4)) != 0x49) return false;
    // from here on a Free Mode XTREME Chi Bi on Dong Zhuo's side: why it is not the Tactics Lu Bu's battle is logged
    // The player struct's +0x74 / +0x75 hold the Xbox's own Warrior bodyguard as saved for the character (its
    // Equipment page). With XL's bodyguards that is not this battle's bodyguard unless WARRIOR BODYGUARD was picked,
    // so a stale Lu Bu there (Nu Wa's save, user 2026-11-13) no longer turns the battle down.
    bool warrior = !xlbg::System() || xlbg::WarriorMode();
    for (uint32_t p = 0; p < 2; p++) {   // nobody playing Lu Bu, nor a Warrior bodyguard Lu Bu (XL 0x334AF6)
        uint32_t pl = 0x4117B8 + 0x78 * p;
        if (!::kernel::G<uint8_t>(pl + 0x64)) continue;
        if (::kernel::R32(pl + 0x58) == 0xC ||
            (warrior && ::kernel::G<uint8_t>(pl + 0x74) == 1 && ::kernel::G<uint8_t>(pl + 0x75) == 0xC)) {
            LOGI("xl costume: no Tactics Lu Bu at Chi Bi: player %u plays Lu Bu or has him as Warrior bodyguard", p + 1);
            return false;
        }
    }
    // the Options difficulty (0x2469C4): the battle's own (0x41192C) is copied from it at 0x8773B, after this set-up,
    // so on the first battle after a start it still held the boot value (user 2026-11-13: Very Hard read as 0)
    if (uint32_t d = ::kernel::R32(0x2469C4); d != 3) {
        LOGI("xl costume: no Tactics Lu Bu at Chi Bi: difficulty %u, not Very Hard", d);
        return false;
    }
    bool ok = true;
    for (uint32_t c : {9u, 12u, 17u, 18u, 27u, 35u, 36u})
        if (uint32_t m = ::kernel::R32(kCharRecords + kCharRecord * c + 0x14); m != 10) {
            LOGI("xl costume: no Tactics Lu Bu at Chi Bi: character %u's Musou progress is %u, not 10 (cleared)", c, m);
            ok = false;
        }
    if (ok) LOGI("xl costume: Chi Bi, Very Hard, all seven courses cleared: the Tactics Lu Bu is the enemy");
    return ok;
}
}  // namespace dw3

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

// ---- the select (0x37AB0 init, 0x380E0 run, 0x37D60 slot loop) ----
constexpr uint32_t kList = 0x371C00;          // + 4 * cursor: the character in the carousel
constexpr uint32_t kActiveSlot = 0x372A34;    // the slot running (0x378C0)
constexpr uint32_t kSelMode = 0x372A4C;       // the select's mode (4 Musou, 7 Free, 9 VS, 10 Challenge, 0xC no costume)
constexpr uint32_t kShownType = 0x372BBC;     // the key art shown: the type (0x23877A[15c], == c for the 41)
// the select's own key art (0x37220): 0x371CC0 + 0x3C * type its 15 tiles 128 x 64 (3 x 5), 0x372960 + 4 * type its
// CLUT; left alone (the draw's hooks send the Tactics objects instead, so nothing needs restoring or double-freeing)
constexpr uint32_t kCostumeFlags = 0x3ADE98;  // + 4 * slot: 0x442C0 / 0x442D0, into P + 0x76 by 0x86A90
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;   // + 0x58 char, + 0x64 present, + 0x76 costume
constexpr uint32_t kMode = 0x411928;          // game mode (7 Free)
// ---- the face cache (0x89540 at boot; drawn by 0x894E0(face, grey)) ----
constexpr uint32_t kFaceTex = 0x4236C8;       // + 4 * face
constexpr uint32_t kFaceClut = 0x423300;      // + 8 * face; + 4: the greyed CLUT
// ---- the texture manager (as 0x37220 / 0x89540 / xl_bg_drops.cpp's PicMake) ----
constexpr uint32_t kTexMgr = 0x5A0D00, kAlloc = 0x8CC30, kFree = 0x8CC50, kPlaceOf = 0xD8340, kClutOf = 0xD8380,
                   kUploadTile = 0xEC350,    // this, (obj, place, fmt, w, h, tile w, tile h, col, row, pixels) ret 0x28
                   kUploadPixels = 0xEBFC0,  // this, (obj, place, fmt, w, h, pixels) ret 0x18
                   kUploadClut = 0xEC0C0,    // this, (obj, clut, 0, 16, 16, colours) ret 0x18
                   kFreeUpload = 0xEC1D0;    // this, (obj) ret 4
constexpr uint32_t kTexOk = 0x53544558, kPalOk = 0x5350414C;   // + 0x60 of an uploaded texture / CLUT
constexpr uint32_t kPicBytes = 0x1E800;       // one key art chunk (0x3D sectors)
constexpr uint32_t kArtW = 0x180, kArtH = 0x140, kTileW = 0x80, kTileH = 0x40;
constexpr uint32_t kFaceW = 0x40, kFaceH = 0x50;
constexpr uint8_t kZhaoYun = 0, kGuanYu = 1, kLuXun = 7, kCaoCao = 0xB, kLuBu = 0xC, kSsx = 0xD, kDongZhuo = 17, kMaChao = 19, kZhenJi = 30, kNuWa = 0x28, kNone = 0x29;
constexpr uint8_t kCostumeTactics = 2;
constexpr uint8_t kPrev = 1, kNext = 2;       // the carousel's directions (0x377D0's 3rd arg): button 8, button 4
constexpr bool kOtherWayBack = false;         // true: from the stop the other direction goes back to normal, no move
                                              // false: XL's rule, any press from the stop moves the carousel on

// 0 Lu Bu, 1 Sun Shang Xiang (Tactics), 2 Nu Wa (Warriors Orochi 2, an add-on pack: src/game/wo2_nuwa.cpp),
// 3 Lu Bu (Dynasty Warriors 2, an add-on pack: src/game/dw2_lubu.cpp): his second stop, after Tactics, costume 3
// 4 Cao Cao (Ziluan's outfit from DW3 Remastered, an add-on pack: src/game/ziluan.cpp), costume 2
// 5 Zhao Yun (Hu Tao of Genshin Impact, an add-on pack: src/game/hutao.cpp), costume 2
// 6 Zhen Ji (Kafka, an add-on pack: src/game/kafka.cpp), costume 2
// 7 Zhao Yun (Hu Tao in Cherries Snow-Laden, the same pack): his second stop, costume 3
// 8 Guan Yu (the Raiden Shogun, an add-on pack: src/game/raiden.cpp), costume 2
// 9 Nu Wa (WO2 in the second colour, the same pack): her second stop, costume 3. Only the sheet and the key art differ from
//   2, so in a battle the two are one costume (BattleStop); which unit gets which sheet: src/game/wo2_nuwa.cpp
// 10 Lu Bu (Lu Ling Qi, an add-on pack: src/game/lingqi.cpp): his third stop, costume 4
// 11 Dong Zhuo (Dong Bai, an add-on pack: src/game/dongbai.cpp), costume 2; 12 the same in her plaid dress, costume 3
// 13 Lu Xun (Lu Ling Qi, the same pack as 10), costume 2
// 14 Ma Chao (an add-on pack: src/game/guinaifen.cpp), costume 2
constexpr int kStops = 15, kLingQi = 10, kDongBai = 11, kDongBai2 = 12, kLingQiXun = 13, kGuinaifen = 14;
constexpr uint8_t kStopChar[kStops] = {kLuBu, kSsx, kNuWa, kLuBu, kCaoCao, kZhaoYun, kZhenJi, kZhaoYun, kGuanYu, kNuWa, kLuBu, kDongZhuo, kDongZhuo, kLuXun, kMaChao};
constexpr uint8_t kCostumeDw2 = 3, kCostumeThird = 4;
constexpr uint8_t kStopCostume[kStops] = {kCostumeTactics, kCostumeTactics, kCostumeTactics,
                                          kCostumeDw2,     kCostumeTactics, kCostumeTactics, kCostumeTactics, kCostumeDw2, kCostumeTactics,
                                          kCostumeDw2, kCostumeThird, kCostumeTactics, kCostumeDw2, kCostumeTactics, kCostumeTactics};
const char* const kStopName[kStops] = {"Lu Bu (Tactics)", "Sun Shang Xiang (Tactics)", "Nu Wa (WO2)", "Lu Bu (DW2)",
                                       "Cao Cao (Ziluan)", "Zhao Yun (Hu Tao)", "Zhen Ji (Kafka)", "Zhao Yun (Hu Tao, Cherries Snow-Laden)",
                                       "Guan Yu (Raiden Shogun)", "Nu Wa (WO2, second colour)", "Lu Bu (Lu Ling Qi)",
                                       "Dong Zhuo (Dong Bai)", "Dong Zhuo (Dong Bai, plaid)", "Lu Xun (Lu Ling Qi)", "Ma Chao (Guinaifen)"};
int Tk(uint32_t c) {   // the character's costume-2 stop
    return c == kLuBu ? 0 : c == kSsx ? 1 : c == kNuWa ? 2 : c == kCaoCao ? 4 : c == kZhaoYun ? 5 : c == kZhenJi ? 6 : c == kGuanYu ? 8 : c == kDongZhuo ? kDongBai : c == kLuXun ? kLingQiXun : c == kMaChao ? kGuinaifen : -1;
}
int SecondStop(uint32_t c) { return c == kLuBu ? 3 : c == kZhaoYun ? 7 : c == kNuWa ? 9 : c == kDongZhuo ? kDongBai2 : -1; }   // ... costume-3 stop
int ThirdStop(uint32_t c) { return c == kLuBu ? kLingQi : -1; }   // ... costume-4 stop
// the stop of a character worn in a costume (2 to 4), or -1
int KOf(uint32_t c, uint32_t costume) {
    if (costume == kCostumeTactics) return Tk(c);
    return costume == kCostumeDw2 ? SecondStop(c) : costume == kCostumeThird ? ThirdStop(c) : -1;
}
// a stop's costume in a battle, and its face: Nu Wa's two colours are one
int BattleStop(int k) { return k == 9 ? 2 : k; }
int BattleK(uint32_t c, uint32_t costume) { return BattleStop(KOf(c, costume)); }
bool IsStopCostume(uint32_t costume) { return costume >= kCostumeTactics && costume <= kCostumeThird; }

// ---- the files ----
struct Files {
    bool tried = false;
    std::vector<uint8_t> art, faces, gameover;
} g_files;
constexpr uint32_t kGameOverBytes = 0x46800;   // a Game Over picture: linkdataUS 5's 0x8D-sector chunk

std::vector<uint8_t> ReadRunan(const char* name) {
    std::ifstream f(app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
void LoadFiles() {
    if (g_files.tried) return;
    g_files.tried = true;
    g_files.art = ReadRunan("tactics_art.bin");
    if (g_files.art.size() < 2 * kPicBytes || std::memcmp(g_files.art.data(), "TIM2", 4) ||
        std::memcmp(g_files.art.data() + kPicBytes, "TIM2", 4)) {
        LOGW("xl costume: tactics_art.bin missing or bad, no Tactics stop on the character select");
        g_files.art.clear();
    }
    g_files.faces = ReadRunan("tactics_faces.bin");
    g_files.gameover = ReadRunan("tactics_gameover.bin");   // XL LINKDAT2 4 #41 (Lu Bu), #42 (Sun Shang Xiang)
    if (g_files.gameover.size() < 2 * kGameOverBytes || std::memcmp(g_files.gameover.data(), "TIM2", 4) ||
        std::memcmp(g_files.gameover.data() + kGameOverBytes, "TIM2", 4))
        g_files.gameover.clear();
    LOGI("xl costume: Tactics pictures %s, faces %s, Game Over %s", g_files.art.empty() ? "off" : "on",
         g_files.faces.size() > 16 ? "on" : "off", g_files.gameover.empty() ? "off" : "on");
}
const uint8_t* ArtOf(int k) {   // the TIM2 chunk of picture k (XL 1474 #82 + k)
    if (k == 2 || k == 9) return dw3::Wo2NuWaArt(k == 9);
    if (k == 3) return dw3::Dw2LuBuArt();
    if (k == 4) return dw3::ZiluanArt();
    if (k == 5 || k == 7) return dw3::HuTaoArt(k == 7);
    if (k == 6) return dw3::KafkaArt();
    if (k == 8) return dw3::RaidenArt();
    if (k == kLingQi || k == kLingQiXun) return dw3::LingQiArt(k == kLingQiXun);
    if (k == kDongBai || k == kDongBai2) return dw3::DongBaiArt(k - kDongBai);
    if (k == kGuinaifen) return dw3::GuinaifenArt();
    LoadFiles();
    return g_files.art.empty() ? nullptr : g_files.art.data() + k * kPicBytes;
}
const uint8_t* GameOverOf(int k) {   // Tactics Game Over picture k (0 Lu Bu, 1 Sun Shang Xiang)
    if (k == 2 || k == 9) return dw3::Wo2NuWaGameOver();
    if (k == 3) return dw3::Dw2LuBuGameOver();   // DW2 Lu Bu: the pack's, if it has one (else DW3 Lu Bu's own)
    if (k == 4) return dw3::ZiluanGameOver();    // the pack's, if it has one (else Cao Cao's own)
    if (k == 5 || k == 7) return dw3::HuTaoGameOver(k == 7);     // the same (else Zhao Yun's own)
    if (k == 6) return dw3::KafkaGameOver();     // the same (else Zhen Ji's own)
    if (k == 8) return dw3::RaidenGameOver();    // the same (else Guan Yu's own)
    if (k == kLingQi || k == kLingQiXun) return dw3::LingQiGameOver(k == kLingQiXun);     // the same (else his own)
    if (k == kDongBai || k == kDongBai2) return dw3::DongBaiGameOver(k - kDongBai);   // the same (else Dong Zhuo's own)
    if (k == kGuinaifen) return dw3::GuinaifenGameOver();   // the same (else Ma Chao's own)
    LoadFiles();
    return g_files.gameover.empty() ? nullptr : g_files.gameover.data() + k * kGameOverBytes;
}
const uint8_t* FaceOf(int k) {   // entry k of the face container (as 0xD88A0), a TIM2 64 x 80 8-bit
    if (k == 2 || k == 9) return dw3::Wo2NuWaFace();   // the pack's own TIM2, same format
    if (k == 3) return dw3::Dw2LuBuFace();
    if (k == 4) return dw3::ZiluanFace();
    if (k == 5 || k == 7) return dw3::HuTaoFace(k == 7);
    if (k == 6) return dw3::KafkaFace();
    if (k == 8) return dw3::RaidenFace();
    if (k == kLingQi || k == kLingQiXun) return dw3::LingQiFace(k == kLingQiXun);
    if (k == kDongBai || k == kDongBai2) return dw3::DongBaiFace(k - kDongBai);
    if (k == kGuinaifen) return dw3::GuinaifenFace();
    LoadFiles();
    const std::vector<uint8_t>& d = g_files.faces;
    if (d.size() < 16) return nullptr;
    uint32_t count;
    std::memcpy(&count, d.data(), 4);
    if (count <= uint32_t(k) || count > 64) return nullptr;
    size_t at = size_t((count + 4) >> 2) << 4;
    for (int j = 0; j < k; j++) {
        uint32_t s;
        std::memcpy(&s, d.data() + 4 + 4 * j, 4);
        at += size_t(s) << 4;
    }
    if (at + 0x40 + kFaceW * kFaceH + 0x400 > d.size() || std::memcmp(d.data() + at, "TIM2", 4)) return nullptr;
    return d.data() + at;
}

// a hook calling guest code keeps the guest's scratch registers: 0x37F9F's `dec edx` reads edx loaded at 0x37F96,
// and a hook may fall through to the original code
struct RegGuard {
    X86Context& ctx;
    uint32_t eax, ecx, edx;
    explicit RegGuard(X86Context& c) : ctx(c), eax(c.eax), ecx(c.ecx), edx(c.edx) {}
    ~RegGuard() { ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx; }
};

// a thiscall on the texture manager
uint32_t Mgr(X86Context& ctx, uint32_t fn, std::initializer_list<uint32_t> args) {
    uint32_t saved = ctx.ecx;
    ctx.ecx = kTexMgr;
    uint32_t r = CallGuest(ctx, fn, args);
    ctx.ecx = saved;
    return r;
}
void FreeObj(X86Context& ctx, uint32_t& o) {   // as 0x360F0: the upload, then the object
    if (!o) return;
    Mgr(ctx, kFreeUpload, {o});
    CallGuest(ctx, kFree, {o});
    o = 0;
}
uint32_t GuestCopy(X86Context& ctx, const uint8_t* p, uint32_t n) {   // a temporary guest copy (0x8CC30 heap)
    uint32_t g = CallGuest(ctx, kAlloc, {0x40, (n + 15) & ~15u});
    if (g) std::memcpy(::kernel::HostPtr(g), p, n);
    return g;
}

// ---- the key art: one 15-tile set per stop's picture, made when it is entered; once another is entered and it is off
// the screen, freed (the select's own art leaves the texture table room for about seven sets), the rest with the select's ----
struct Art {
    uint32_t tile[15] = {}, clut = 0;
    uint64_t seen = 0;   // last drawn (NowMs)
    bool ok = false, tried = false;
} g_art[kStops];

void ArtFree(X86Context& ctx, Art& a) {
    for (uint32_t& t : a.tile) FreeObj(ctx, t);
    FreeObj(ctx, a.clut);
    a = Art{};
}
// as 0x37220 for one picture: tiles 128 x 64 (row-major 3 x 5, place 0xD8340(0) + tile), CLUT 16 x 16 to 0xD8380(0)
bool ArtMake(X86Context& ctx, int k) {
    Art& a = g_art[k];
    if (a.ok || a.tried) return a.ok;
    a.tried = true;
    const uint8_t* pic = ArtOf(k);
    if (!pic) return false;
    uint32_t buf = GuestCopy(ctx, pic, kPicBytes);
    if (!buf) return false;
    uint32_t place = CallGuest(ctx, kPlaceOf, {0});
    bool ok = true;
    for (uint32_t row = 0; row < 5; row++)
        for (uint32_t col = 0; col < 3; col++) {
            uint32_t t = row * 3 + col;
            a.tile[t] = CallGuest(ctx, kAlloc, {0x10, 0x80});
            if (!a.tile[t]) {
                ok = false;
                continue;
            }
            Mgr(ctx, kUploadTile, {a.tile[t], place + t, 0x13, kArtW, kArtH, kTileW, kTileH, col, row, buf + 0x40});
            ok = ok && R32(a.tile[t] + 0x60) == kTexOk;
        }
    a.clut = CallGuest(ctx, kAlloc, {0x10, 0x80});
    if (a.clut) Mgr(ctx, kUploadClut, {a.clut, CallGuest(ctx, kClutOf, {0}), 0, 0x10, 0x10, buf + 0x40 + kArtW * kArtH});
    ok = ok && a.clut && R32(a.clut + 0x60) == kPalOk;
    CallGuest(ctx, kFree, {buf});
    if (!ok) {   // the manager's tables are full (0x300 textures, 0x180 CLUTs: 0xEC860)
        LOGW("xl costume: no room for the Tactics key art %d", k);
        ArtFree(ctx, a);   // (tried again at the next press)
        return false;
    }
    a.ok = true;
    return true;
}

// ---- the faces: the Tactics face's three objects, made once, exchanged with the cache's for char 0xC / 0xD ----
struct Face {
    uint32_t tex = 0, clut = 0, grey = 0;
    bool ok = false, tried = false;
    bool in = false;   // exchanged into the cache now
} g_face[kStops];

bool FaceMake(X86Context& ctx, int k) {
    Face& f = g_face[k];
    if (f.ok || f.tried) return f.ok;
    f.tried = true;
    const uint8_t* tim = FaceOf(k);
    if (!tim) {
        LOGW("xl costume: no Tactics face %d in tactics_faces.bin", k);
        return false;
    }
    const uint32_t n = 0x40 + kFaceW * kFaceH + 0x400;
    std::vector<uint8_t> grey(tim + 0x40 + kFaceW * kFaceH, tim + n);   // as 0x89540: (r + g + b) / 3, alpha kept
    for (size_t i = 0; i < grey.size(); i += 4) {
        uint8_t v = uint8_t((grey[i] + grey[i + 1] + grey[i + 2]) / 3);
        grey[i] = grey[i + 1] = grey[i + 2] = v;
    }
    uint32_t buf = GuestCopy(ctx, tim, n);
    uint32_t gbuf = GuestCopy(ctx, grey.data(), uint32_t(grey.size()));
    f.tex = CallGuest(ctx, kAlloc, {0x10, 0x80});
    f.clut = CallGuest(ctx, kAlloc, {0x10, 0x80});
    f.grey = CallGuest(ctx, kAlloc, {0x10, 0x80});
    if (buf && gbuf && f.tex && f.clut && f.grey) {
        Mgr(ctx, kUploadPixels, {f.tex, CallGuest(ctx, kPlaceOf, {0}), 0x13, kFaceW, kFaceH, buf + 0x40});
        uint32_t clut = CallGuest(ctx, kClutOf, {0});
        Mgr(ctx, kUploadClut, {f.clut, clut, 0, 0x10, 0x10, buf + 0x40 + kFaceW * kFaceH});
        Mgr(ctx, kUploadClut, {f.grey, clut, 0, 0x10, 0x10, gbuf});
        f.ok = R32(f.tex + 0x60) == kTexOk && R32(f.clut + 0x60) == kPalOk && R32(f.grey + 0x60) == kPalOk;
    }
    if (buf) CallGuest(ctx, kFree, {buf});
    if (gbuf) CallGuest(ctx, kFree, {gbuf});
    if (!f.ok) {
        LOGW("xl costume: no Tactics face %d (tactics_faces.bin missing or no room)", k);
        FreeObj(ctx, f.tex);
        FreeObj(ctx, f.clut);
        FreeObj(ctx, f.grey);
    }
    return f.ok;
}
// the cache's entry for char 0xC + k holds the Tactics face (on) or its own (off); the pointers are exchanged, the
// cache is never freed (0x89540 runs once, at boot: 0x858A0 -> 0x8A180)
void FaceSet(X86Context& ctx, int k, bool on) {
    Face& f = g_face[k];
    if (f.in == on || (on && !FaceMake(ctx, k)) || !f.ok) return;
    uint32_t c = kStopChar[k];
    // Lu Bu has three stops (0 Tactics, 3 DW2, 10 Lu Ling Qi) for one cache entry: only one of them in at a time
    if (on)
        for (int j = 0; j < kStops; j++)
            if (j != k && kStopChar[j] == c && g_face[j].in) FaceSet(ctx, j, false);
    auto swap = [](uint32_t at, uint32_t& mine) {
        uint32_t t = R32(at);
        W32(at, mine);
        mine = t;
    };
    swap(kFaceTex + 4 * c, f.tex);
    swap(kFaceClut + 8 * c, f.clut);
    swap(kFaceClut + 8 * c + 4, f.grey);
    f.in = on;
}

// ---- the stop, per slot ----
struct Stop {
    uint8_t c = kNone;   // the character on its Tactics stop (kNone: not on a stop)
    int k = -1;          // which stop (Lu Bu: 0 Tactics, 3 DW2 or 10 Lu Ling Qi)
    uint8_t dir = 0;     // the press that stopped there
    int64_t at = 0;      // when (ms): a tap reaches the carousel on two frames running, so the stop holds a moment
} g_stop[2];
constexpr int64_t kStopHoldMs = 250;
int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
int g_face_held = -1;    // a face exchanged for one select draw (Dw3XlTacticsFace .. Dw3XlTacticsFaceDone)
int g_face_was = -1;     // ... and the officer's other costume face it took the place of, for the battle
void FaceHold(X86Context& ctx, int k) {
    int was = -1;
    for (int j = 0; j < kStops; j++)
        if (j != k && kStopChar[j] == kStopChar[k] && g_face[j].in) was = j;
    FaceSet(ctx, k, true);
    if (g_face[k].in) g_face_held = k, g_face_was = was;
}

bool StopAllowedK(uint32_t slot, int k) {
    if (slot > 1 || k < 0 || R32(kSelMode) == 0xC) return false;
    if (k == 2) return dw3::Wo2NuWaReady();   // Nu Wa's WO2 costume: whenever its pack is installed, any mode
    if (k == 3) return dw3::Dw2LuBuReady();   // Lu Bu's DW2 costume: the same
    if (k == 4) return dw3::ZiluanReady();    // Cao Cao's Ziluan costume: the same
    if (k == 5) return dw3::HuTaoReady();     // Zhao Yun's Hu Tao costume: the same
    if (k == 6) return dw3::KafkaReady();     // Zhen Ji's Kafka costume: the same
    if (k == 7) return dw3::HuTaoAltReady();
    if (k == 9) return dw3::Wo2NuWaSecondReady();
    if (k == 8) return dw3::RaidenReady();    // Guan Yu's Raiden Shogun costume: the same
    if (k == kLingQi || k == kLingQiXun) return dw3::LingQiReady(k == kLingQiXun);   // Lu Bu's and Lu Xun's Lu Ling Qi costumes: the same
    if (k == kDongBai || k == kDongBai2) return dw3::DongBaiReady(k - kDongBai);   // Dong Zhuo's Dong Bai costumes: the same
    if (k == kGuinaifen) return dw3::GuinaifenReady();   // Ma Chao's costume: the same
    if (!dw3::XlTacticsUnlocked(k)) return false;   // XL: only once unlocked ([0x29CCF8] / [0x29CCFC])
    // XL's warrior pick (src/game/xl_warrior.cpp, slot 2 in Free Mode) has it too (user, 2026-11-07; XL: 0x334AF7)
    return ArtOf(k) != nullptr;
}
// the stops of character c in carousel order (Lu Bu: Tactics, DW2, Lu Ling Qi), the allowed ones; n = how many
int StopsOf(uint32_t slot, uint32_t c, int (&out)[3]) {
    int n = 0;
    for (int k : {Tk(c), SecondStop(c), ThirdStop(c)})
        if (StopAllowedK(slot, k)) out[n++] = k;
    return n;
}
// the key art shown is the active slot's stop (k), or -1
int ShownTactics(uint32_t type) {
    uint32_t slot = R32(kActiveSlot);
    if (slot > 1 || g_stop[slot].c != type) return -1;
    int k = g_stop[slot].k;
    if (k < 0 || !g_art[k].ok) return -1;
    g_art[k].seen = uint64_t(NowMs());
    return k;
}
// stop k about to be entered: the sets neither on a slot's stop nor drawn lately (a draw list may still hold those)
void ArtFreeOthers(X86Context& ctx, int k) {
    for (int j = 0; j < kStops; j++) {
        if (j == k || !g_art[j].ok || uint64_t(NowMs()) - g_art[j].seen < 250) continue;
        if ((g_stop[0].c != kNone && g_stop[0].k == j) || (g_stop[1].c != kNone && g_stop[1].k == j)) continue;
        ArtFree(ctx, g_art[j]);
    }
}
// one tap reaches here on two frames running (0xEADE0 and 0xEA730 both report it), a button held on every frame: the
// stop ignores presses for a moment after it was entered, so a single tap stays on it and the next tap moves on
bool StopIgnores(uint32_t slot, uint32_t cursor) {
    if (slot > 1 || g_stop[slot].c == kNone) return false;
    return g_stop[slot].c == R32(kList + 4 * cursor) && NowMs() - g_stop[slot].at < kStopHoldMs;
}
// a carousel press: true = handled here (a stop entered, or the next one, without a turn)
bool Press(X86Context& ctx, uint8_t dir) {
    uint32_t slot = ctx.esi, c = R32(kList + 4 * ctx.edi);
    int ks[3];
    const int n = slot < 2 ? StopsOf(slot, c, ks) : 0;
    if (!n) return false;
    Stop& s = g_stop[slot];
    if (StopIgnores(slot, ctx.edi)) return true;
    int next = 0;   // which of ks to enter: the first, or the one after the current stop
    if (s.c == c) {
        if (kOtherWayBack && dir != s.dir) {   // back to the normal outfit, no move
            s = Stop{};
            return true;
        }
        next = n;
        for (int i = 0; i + 1 < n; i++)
            if (ks[i] == s.k) next = i + 1;
    }
    for (; next < n; next++) {   // onto a stop (one whose pictures can't be made is skipped)
        RegGuard keep(ctx);
        ArtFreeOthers(ctx, ks[next]);
        if (!ArtMake(ctx, ks[next])) continue;
        FaceMake(ctx, BattleStop(ks[next]));
        s.c = uint8_t(c);
        s.k = ks[next];
        s.dir = dir;
        s.at = NowMs();
        LOGI("xl costume: slot %u on the %s stop", slot, kStopName[s.k]);
        return true;
    }
    s = Stop{};   // past the last stop: on with the carousel (0x377D0 clears it as well)
    return false;
}
}  // namespace

// [[hook]] at 0x37D60 (a slot's loop) and 0x378C0 (a slot opening / closing), eax = the slot: off its stop
void Dw3XlTacticsSlot(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax < 2) g_stop[ctx.eax] = Stop{};
    dw3::XlTacticsCheckSsx();
}

// [[hook]] at 0x377D0, the carousel turning (buttons 8 / 4, kingdom jumps 0x8000 / 0x4000): off the active slot's stop
void Dw3XlTacticsTurn(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    uint32_t slot = R32(kActiveSlot);
    if (slot < 2 && g_stop[slot].c != kNone) LOGI("xl costume: slot %u leaves the stop (carousel turn)", slot);
    if (slot < 2) g_stop[slot] = Stop{};
}

// [[hook]] at 0x37F19 (button 8) / 0x37F8D (button 4), before the press's sound: on_true 0x38059 while the stop ignores
// presses, or a button held ticks on every frame (X, 27 Dec 2026)
bool Dw3XlTacticsHeld(X86Context& ctx, uint8_t* base) {
    (void)base;
    return StopIgnores(ctx.esi, ctx.edi);
}

// [[hook]] at 0x37F25 (button 8) / 0x37F9F (button 4), the press's sound played, before the turn (esi the slot, edi
// the cursor; the stack balanced): on_true 0x38059 = one frame and back to the loop, no turn
bool Dw3XlTacticsPrev(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Press(ctx, kPrev);
}
bool Dw3XlTacticsNext(X86Context& ctx, uint8_t* base) {
    (void)base;
    return Press(ctx, kNext);
}

// [[hook]] at 0x37E7D / 0x37ED2, a confirm calling 0x442C0(slot [esp], costume [esp + 4]): costume 2 on the stop
void Dw3XlTacticsConfirm(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t slot = R32(ctx.esp);
    if (slot < 2 && g_stop[slot].c != kNone && g_stop[slot].k >= 0) {
        W32(ctx.esp + 4, kStopCostume[g_stop[slot].k]);
        LOGI("xl costume: slot %u picks %s", slot, kStopName[g_stop[slot].k]);
    }
}

// [[hook]] at 0x38090, VS with the same character in both slots (slot 2 done): the Xbox makes slot 2 the other colour
// (P1 alt -> 0, else 1); with a Tactics pick on either side both picks stay (on_true 0x380A8)
bool Dw3XlTacticsSameChar(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return IsStopCostume(R32(kCostumeFlags)) || IsStopCostume(R32(kCostumeFlags + 4));
}

// [[hook]] at 0x361AB in the key art's draw (0x36170; ecx the type shown, edx its CLUT object about to be sent)
void Dw3XlTacticsArtClut(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = ShownTactics(ctx.ecx);
    if (k >= 0) ctx.edx = g_art[k].clut;
}
// [[hook]] at 0x361DC in the key art's draw (esi the tile 0-14, ecx its texture object about to be sent)
void Dw3XlTacticsArtTile(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = ShownTactics(R32(kShownType));
    if (k >= 0 && ctx.esi < 15) ctx.ecx = g_art[k].tile[ctx.esi];
}

// [[hook]] at 0x36A73 (the big face) / 0x36903 (a carousel face), 0x894E0(face [esp], grey [esp + 4]) about to run:
// the active slot's stop character shows the Tactics face for this draw
void Dw3XlTacticsFace(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t face = R32(ctx.esp), slot = R32(kActiveSlot);
    if (slot > 1 || g_stop[slot].c != face) return;
    int k = BattleStop(g_stop[slot].k);
    if (k < 0 || g_face[k].in) return;
    RegGuard keep(ctx);
    FaceHold(ctx, k);
}
// [[hook]] at 0x35AC1, slot 2 showing player 1's chosen face (0x894E0([0x372954] [esp], 0)): Tactics when player 1
// picked costume 2
void Dw3XlTacticsDoneFace(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = BattleK(R32(ctx.esp), R32(kCostumeFlags));
    if (k < 0 || g_face[k].in) return;
    RegGuard keep(ctx);
    FaceHold(ctx, k);
}
// [[hook]] at 0x36A78 / 0x36908 / 0x35AC6, the face drawn: the cache's own back
void Dw3XlTacticsFaceDone(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_face_held < 0) return;
    RegGuard keep(ctx);
    FaceSet(ctx, g_face_held, false);
    if (g_face_was >= 0) FaceSet(ctx, g_face_was, true);
    g_face_held = g_face_was = -1;
}

// [[hook]] at 0x36F51, the select's cleanup (0x36E30) past its own key art freed (0x360F0)
void Dw3XlTacticsSelectEnd(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_stop[0] = g_stop[1] = Stop{};
    RegGuard keep(ctx);
    for (Art& a : g_art) ArtFree(ctx, a);   // made again on the next select's first stop
}

namespace {
// a mirror match of character c: both players present as c, exactly one in costume 2 -> that player, else -1
int MirrorPlayer(uint32_t c) {
    int two = -1, other = -1;
    for (int p = 0; p < 2; p++) {
        uint32_t pl = kPlayers + p * kPlayerSize;
        if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != c) continue;
        (G<uint8_t>(pl + 0x76) == kCostumeTactics ? two : other) = p;
    }
    return two >= 0 && other >= 0 ? two : -1;
}

// ---- the CPU officers' looks (src/game/cpu_costumes.cpp) ----
int CpuStop(uint32_t c, int look) {   // the stop of a look, or -1
    if (look == dw3::kCpuTactics) return c == kLuBu || c == kSsx ? Tk(c) : -1;
    if (look == dw3::kCpuModel) return c == kLuBu ? 3 : c == kSsx ? -1 : Tk(c);
    if (look == dw3::kCpuModel2) return c == kLuBu ? kLingQi : BattleStop(c == kZhaoYun || c == kNuWa || c == kDongZhuo ? SecondStop(c) : -1);
    return -1;
}
// this battle's looks into want[]: files for the type when no player plays the officer, else for the CPU's copies only,
// in the battle's one second model slot. An officer whom a player or a Warrior bodyguard wears in a special costume is left
// for the roster (Dw3CpuCostumeRoster): only then is it known whether the CPU has a copy
uint64_t g_beside = 0;                    // the officers it has done in this battle
int g_pair_type = -1, g_pair_slot = -1;   // player and own officer as bodyguard in two special costumes: their stops
int g_beside_lingqi = -1;                 // Lu Ling Qi has the type's slot, this other stop of Lu Bu's the second one
void CpuLooks(bool (&want)[kStops], bool slot) {
    // slot: the second slot is spoken for: the player's own officer as bodyguard in another outfit, or (below) two
    // players as one character, one of them in a costume
    if (G<uint8_t>(kPlayers + 0x64) && G<uint8_t>(kPlayers + kPlayerSize + 0x64) &&
        R32(kPlayers + 0x58) == R32(kPlayers + kPlayerSize + 0x58)) {
        const uint8_t a = G<uint8_t>(kPlayers + 0x76), b = G<uint8_t>(kPlayers + kPlayerSize + 0x76);
        slot |= a != b && (IsStopCostume(a) || IsStopCostume(b)) && BattleK(R32(kPlayers + 0x58), a) != BattleK(R32(kPlayers + 0x58), b);
    }
    for (uint32_t c = 0; c < kNone; c++) {
        const int look = dw3::CpuLook(c);
        if (!look) continue;
        if (c == kLuBu && dw3::g_tactics_enemy) {
            dw3::CpuLookDrop(c, "the Tactics Lu Bu's battle");
            continue;
        }
        const int k = CpuStop(c, look);
        const bool guard = dw3::CpuCostumeWarrior(c);
        bool played = false, special = false;
        for (uint32_t p = 0; p < 2; p++) {
            const uint32_t pl = kPlayers + p * kPlayerSize;
            if (!G<uint8_t>(pl + 0x64)) continue;
            if (R32(pl + 0x58) == c) played = true, special |= KOf(c, G<uint8_t>(pl + 0x76)) >= 0;
            if (guard && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == c) special |= KOf(c, dw3::WarriorCostume(p)) >= 0;
        }
        if (special) continue;   // Dw3CpuCostumeRoster
        if (!played && !guard) {
            if (look == dw3::kCpuAlternate) dw3::CpuCostumeAlternate(c, true);
            else if (k >= 0) want[k] = true;
            continue;
        }
        if (look == dw3::kCpuAlternate) {   // beside a player: Dw3CpuCostumeUnit
            if (!played) dw3::CpuLookDrop(c, "a player's Warrior bodyguard, whose colour it would change");
            continue;
        }
        if (slot) {
            dw3::CpuLookDrop(c, "no second model slot left");
        } else {
            slot = true;
            want[k] = true;
            dw3::CpuMirrorForce(c);
        }
    }
}
}  // namespace

// [[hook]] at 0x6E410, a battle's set-up (every battle runner: 0x6E4xx, 0x6E690, 0x6E780, 0x6E7D0; the players'
// structs are final, a Continue's restored by 0xBB0A0): the Tactics face for a present player in costume 2, as XL
// 0x1C3980(1) (the face cache serves the HUD, Preparation, messages: every face of that character, enemy ones too)
// again: a Warrior bodyguard was changed after it, on the Bodyguards page (Dw3CpuCostumeRoster)
namespace {
uint32_t g_guards_set = 0;   // the Warrior bodyguards the costumes were set up for
bool g_battle_set = false;
uint32_t GuardsNow() {
    uint32_t v = 0;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + p * kPlayerSize;
        const bool warrior = G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1;
        v = v << 16 | (warrior ? 0x8000u | uint32_t(G<uint8_t>(pl + 0x75)) << 8 | G<uint8_t>(pl + 0x77) : 0u);
    }
    return v;
}
void BattleSetUp(X86Context& ctx, bool again) {
    bool want[kStops] = {};
    dw3::CostumeMirrorEnd();   // a battle left without its end (soft reset)
    dw3::LingQiBattle(0, false, false);   // (last in, so first out)
    dw3::CostumeUnitsReset();
    dw3::CpuMirrorForce(~0u);
    // XL 0x1588E0: the Tactics Lu Bu as the enemy (his model, texture, skeleton and face are per type, as a player's)
    // or XL 0x144EF4: the special Chi Bi (src/game/xl_special_chibi.cpp)
    const bool special = !again && dw3::XlSpecialChiBi();
    if (!again) dw3::g_tactics_enemy = dw3::XlTacticsLuBuEnemy() || special;
    dw3::CpuCostumesStart();   // before the first WarriorCostume
    g_guards_set = GuardsNow(), g_battle_set = true;
    for (uint32_t p = 0; p < 2; p++) {
        uint32_t pl = kPlayers + p * kPlayerSize;
        int k = BattleK(R32(pl + 0x58), G<uint8_t>(pl + 0x76));
        if (k >= 0 && G<uint8_t>(pl + 0x64)) want[k] = true;
        // a Warrior bodyguard (src/game/xl_warrior.cpp: +0x74 1, +0x75 the officer; its costume: WarriorCostume)
        int w = G<uint8_t>(pl + 0x74) == 1 && dw3::CpuCostumeWarrior(G<uint8_t>(pl + 0x75)) ? BattleK(G<uint8_t>(pl + 0x75), dw3::WarriorCostume(p)) : -1;
        if (w >= 0 && G<uint8_t>(pl + 0x64)) want[w] = true;
    }
    if (dw3::g_tactics_enemy) {
        want[0] = true;
        if (!again) LOGI("xl costume: the Tactics Lu Bu is this battle's enemy (%s)",
             special ? "the special Chi Bi, LT + RT" : "Free Mode, Very Hard, XL slot 0x49");
    }
    // a player's own officer as Warrior bodyguard (the mod, src/game/xl_warrior.cpp), one of the two in a special
    // costume: it goes to the second model slot for its wearer. Both in different ones (Hu Tao's two, the Tactics
    // and the DW2 Lu Bu): the player's are the type's files, the guard's go to the second slot for the guard alone
    int guard_player = -1;   // the player in the costume beside such a guard
    bool guard_slot = false;
    int pair_mine = -1, pair_his = -1;
    dw3::CostumeMirrorGuard(false);
    for (uint32_t p = 0; p < 2 && !guard_slot; p++) {
        const uint32_t pl = kPlayers + p * kPlayerSize, c = R32(pl + 0x58);
        if (!G<uint8_t>(pl + 0x64) || c >= kNone || !dw3::CpuCostumeWarrior(c) || G<uint8_t>(pl + 0x74) != 1 ||
            G<uint8_t>(pl + 0x75) != c)
            continue;
        const int mine = BattleK(c, G<uint8_t>(pl + 0x76)), his = BattleK(c, dw3::WarriorCostume(p));
        if (mine == his) continue;
        if (mine >= 0 && his >= 0) {
            const uint32_t two = kPlayers + (1 - p) * kPlayerSize;   // the other player as this officer too: no slot left
            const bool ready = c == kZhaoYun ? dw3::HuTaoReady() && dw3::HuTaoAltReady()
                               : c == kDongZhuo ? dw3::DongBaiReady(0) && dw3::DongBaiReady(1)
                                             : c == kLuBu && ((mine != 3 && his != 3) || dw3::Dw2LuBuReady()) &&
                                                   ((mine != kLingQi && his != kLingQi) || dw3::LingQiReady(0)) && !dw3::g_tactics_enemy;
            if (ready && !(G<uint8_t>(two + 0x64) && R32(two + 0x58) == c)) {
                guard_slot = true;
                pair_mine = mine, pair_his = his;
                dw3::CostumeMirrorGuard(true, true);
                LOGI("xl costume: player %u's own officer is the bodyguard, each in the special costume picked", p + 1);
            }
            if (!guard_slot || c == kLuBu) want[his] = false;   // (Hu Tao's, Dong Bai's: HuTaoBattle, DongBaiBattle take both)
            continue;
        }
        guard_slot = true;
        if (mine >= 0) guard_player = int(p);
        else dw3::CostumeMirrorGuard(true);
        dw3::CpuMirrorForce(c);
        LOGI("xl costume: player %u's own officer is the bodyguard: the %s's costume in the second model slot", p + 1,
             mine >= 0 ? "player" : "bodyguard");
    }
    // Lu Ling Qi and another special Lu Bu worn in one battle (two players, a player and a bodyguard, the Tactics Lu Bu as
    // the enemy): she has the type's slot, the other outfit the second one, with DW3's moves, for its wearers. A third
    // outfit, or no slot left: she stands for it too
    g_beside_lingqi = -1;
    if (!dw3::LingQiReady(0)) want[kLingQi] = false;
    if (!dw3::LingQiReady(1)) want[kLingQiXun] = false;
    if (pair_mine >= 0 && kStopChar[pair_mine] == kLuBu) {   // (the player's; the guard's below)
        for (int k : {0, 3, kLingQi}) want[k] = k == pair_mine;
    } else if (want[kLingQi] && (want[0] || (want[3] && dw3::Dw2LuBuReady()))) {
        if (!guard_slot || dw3::CpuMirrorForced(kLuBu)) {
            g_beside_lingqi = want[0] && (dw3::g_tactics_enemy || !want[3] || !dw3::Dw2LuBuReady()) ? 0 : 3;
            if (dw3::CpuMirrorForced(kLuBu)) dw3::CpuMirrorForce(~0u);
            guard_slot = true;
            guard_player = -1;
        }
        want[0] = want[3] = false;
        LOGI("xl costume: Lu Ling Qi and %s in one battle%s", g_beside_lingqi == 3 ? "the DW2 Lu Bu" : "another special Lu Bu",
             g_beside_lingqi < 0 ? ": no second model slot left, every Lu Bu is her" : "");
    }
    CpuLooks(want, guard_slot);
    if (!dw3::Dw2LuBuReady()) want[3] = false;   // the Mods switch off: nothing of DW2
    if (want[3] && want[0]) {   // Tactics and DW2 Lu Bu share the type's files: DW2 for every Lu Bu
        LOGI("xl costume: the Tactics and the DW2 Lu Bu in one battle: every Lu Bu wears DW2");
        want[0] = false;
    }
    if (!dw3::HuTaoReady()) want[5] = false;        // the same for Hu Tao
    if (!dw3::HuTaoAltReady()) want[7] = false;
    for (int d = 0; d < 2; d++)
        if (!dw3::DongBaiReady(d)) want[kDongBai + d] = false;   // the same for Dong Bai
    if (!dw3::GuinaifenReady()) want[kGuinaifen] = false;   // the same for Ma Chao's costume
    for (int k = 0; k < kStops; k++) {
        if (k == 2 && !dw3::Wo2NuWaReady()) want[k] = false;   // the Mods switch off: nothing of WO2
        if (k == 4 && !dw3::ZiluanReady()) want[k] = false;    // the same for Ziluan
        if (k == 6 && !dw3::KafkaReady()) want[k] = false;     // the same for Kafka
        if (k == 8 && !dw3::RaidenReady()) want[k] = false;    // the same for the Raiden Shogun
        if (k == 2) {
            dw3::Wo2NuWaBattle(want[k]);   // first: it decides a mirror match
        } else if (k == 3) {
            dw3::Dw2LuBuBattle(want[k]);   // its own mirror match (Lu Bu in costume 3 vs Lu Bu in 0 / 1)
        } else if (k == 4) {
            dw3::ZiluanBattle(want[k]);    // its own mirror match (Cao Cao in costume 2 vs Cao Cao in 0 / 1)
        } else if (k == 5) {
            dw3::HuTaoBattle(want[5] || want[7], want[5] ? 0 : 1, -1);   // the same, both outfits
        } else if (k == 7 || k == 9 || k == kDongBai2) {   // (done with 5; with 2; with kDongBai)
        } else if (k == 6) {
            dw3::KafkaBattle(want[k]);     // the same
        } else if (k == 8) {
            dw3::RaidenBattle(want[k]);    // the same
        } else if (k == kLingQi) {
            dw3::LingQiBattle(0, want[k], g_beside_lingqi >= 0);   // the same, unless she has the type's slot
        } else if (k == kLingQiXun) {
            dw3::LingQiBattle(1, want[k], false);   // the same
        } else if (k == kDongBai) {
            dw3::DongBaiBattle(want[kDongBai] || want[kDongBai2], want[kDongBai] ? 0 : 1, -1);   // the same, both dresses
        } else if (k == kGuinaifen) {
            dw3::GuinaifenBattle(want[k]);   // the same
        } else {
            // both players this character, one in costume 2: the costume for that player only, else per type
            int mp = want[k] && !dw3::g_tactics_enemy ? MirrorPlayer(kStopChar[k]) : -1;
            const bool cpu = want[k] && dw3::CpuMirrorForced(kStopChar[k]);   // a CPU look beside a player's normal outfit
            if (mp < 0 && cpu && guard_player >= 0 && R32(kPlayers + uint32_t(guard_player) * kPlayerSize + 0x58) == kStopChar[k])
                mp = guard_player;   // the player in it, the own officer as bodyguard not
            if ((mp < 0 && !cpu) || !dw3::XlTacticsMirror(k, mp)) dw3::XlTacticsFiles(k, want[k]);
        }
        FaceSet(ctx, k, want[k] && dw3::CostumeMirrorType() != kStopChar[k]);
        if (want[k])
            LOGI("xl costume: battle face %d %s", k,
                 g_face[k].in ? "costume" : dw3::CostumeMirrorType() == kStopChar[k] ? "stock (mirror match: per draw)"
                                                                                    : "NOT swapped");
    }
    g_pair_type = pair_mine, g_pair_slot = pair_his, g_beside = 0;
    if (pair_mine >= 0) {
        // Lu Bu's: the player's files are in, now the guard's for the second slot
        if (pair_his == 0) {
            dw3::XlTacticsMirror(0, -1);
        } else if (pair_his == 3) {
            dw3::CpuMirrorForce(kLuBu);
            dw3::Dw2LuBuBattle(true);
        } else if (pair_his == kLingQi) {
            dw3::CpuMirrorForce(kLuBu);
            dw3::LingQiBattle(0, true, false);
        }
        if (pair_mine == kLingQi) dw3::LingQiShared(0);
        FaceSet(ctx, pair_mine, true);   // the portraits: the player's
        dw3::CostumeMirrorTypeWorn(true);
    }
    if (g_beside_lingqi >= 0) {   // the other outfit's files, for the player in it, else a bodyguard, else the enemy
        int p = -1;
        for (uint32_t i = 0; i < 2; i++)
            if (const uint32_t pl = kPlayers + i * kPlayerSize; G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == kLuBu &&
                                                                BattleK(kLuBu, G<uint8_t>(pl + 0x76)) == g_beside_lingqi)
                p = int(i);
        if (g_beside_lingqi == 0) {
            dw3::XlTacticsMirror(0, p);
        } else {
            dw3::CpuMirrorForce(kLuBu);
            dw3::Dw2LuBuBattle(true);
        }
        bool guard = false;
        for (uint32_t i = 0; i < 2; i++) {
            const uint32_t pl = kPlayers + i * kPlayerSize;
            guard |= G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == kLuBu &&
                     dw3::CpuCostumeWarrior(kLuBu) && BattleK(kLuBu, dw3::WarriorCostume(i)) == g_beside_lingqi;
        }
        dw3::CostumeMirrorGuard(p < 0 && guard, p < 0 && guard);
        dw3::CostumeMirrorGuardToo(p >= 0 && guard);
        if (dw3::g_tactics_enemy) dw3::CostumeMirrorCpu(true);   // (the enemy wears it, a player in it or not)
        dw3::CostumeMirrorTypeWorn(true);
        dw3::LingQiShared(0);
    }
    // two players as one character, one in the costume the CPU's copies have too: the second slot is theirs as well
    if (const uint32_t c = dw3::CostumeMirrorType(); c < kNone) {
        const int k = CpuStop(c, dw3::CpuLook(c));
        for (uint32_t p = 0; p < 2 && k >= 0; p++) {
            const uint32_t pl = kPlayers + p * kPlayerSize;
            if (G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == c && BattleK(c, G<uint8_t>(pl + 0x76)) == k)
                dw3::CostumeMirrorCpu(true);
        }
    }
}
}  // namespace
void Dw3XlTacticsBattleFaces(X86Context& ctx, uint8_t* base) {
    (void)base;
    RegGuard keep(ctx);
    BattleSetUp(ctx, false);
}

namespace {
// the CPU has officer c too, whom a player or a Warrior bodyguard plays in a special costume: its copies get the look of
// the Mods window (none chosen: the officer's own outfit), the players and the guard keep theirs. Two model slots for c:
// - there are two looks of c already (set up before the roster was loaded): the CPU's copies take the one that is theirs
// - else the worn costume's files are the type's: the CPU's other special costume goes to the second slot; for the stock
//   outfit the costume goes there instead, for its wearers (so that names, lines and faces of the rest are the officer's),
//   but for the DW2 Lu Bu, whose moves are the type's: there the stock outfit does
void CpuBeside(X86Context& ctx, uint32_t c) {
    if (c == kLuBu && dw3::g_tactics_enemy) return;
    int worn[2] = {-1, -1}, guard = -1;
    bool played = false;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + p * kPlayerSize;
        if (!G<uint8_t>(pl + 0x64)) continue;
        if (R32(pl + 0x58) == c) played = true, worn[p] = BattleK(c, G<uint8_t>(pl + 0x76));
        if (dw3::CpuCostumeWarrior(c) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == c) guard = BattleK(c, dw3::WarriorCostume(p));
    }
    if (worn[0] < 0 && worn[1] < 0 && guard < 0) return;
    if ((g_beside >> c & 1) || !dw3::CpuOfficerInRoster(c)) return;
    g_beside |= 1ull << c;
    const int look = dw3::CpuLook(c), e = CpuStop(c, look);   // e: -1 the officer's own outfit, in either colour
    const uint32_t mirror = dw3::CostumeMirrorType();
    if (mirror == c) {
        int type = -1, slot = worn[1] >= 0 ? worn[1] : worn[0] >= 0 ? worn[0] : guard;
        if (g_pair_type >= 0) type = g_pair_type, slot = g_pair_slot;
        else if (worn[0] >= 0 && worn[1] >= 0 && worn[0] != worn[1]) type = worn[0];
        if (c == kLuBu && g_beside_lingqi >= 0) type = kLingQi, slot = g_beside_lingqi;
        const bool player = g_pair_type < 0 && (worn[0] == slot || worn[1] == slot);
        if (e == slot) {
            dw3::CostumeMirrorCpu(true);
            dw3::CostumeMirrorGuard(guard == slot);
        } else {
            if (player) {
                dw3::CostumeMirrorCpu(false);
                dw3::CostumeMirrorGuard(false);
                dw3::CostumeMirrorGuardToo(guard == slot);
            } else {
                dw3::CostumeMirrorGuard(true, true);
            }
            if (type >= 0) dw3::CostumeMirrorTypeWorn(true);
            if (e != type) dw3::CpuLookDrop(c, "two other outfits of this officer are in the battle");
        }
        LOGI("cpu costumes: officer %u has two outfits in the battle (%d, %d), the CPU's copy wears %s", c, type, slot,
             e == slot ? "the second" : "the first");
        return;
    }
    int type = worn[0] >= 0 ? worn[0] : worn[1] >= 0 ? worn[1] : guard;
    if (c == kLuBu && (worn[0] == 3 || worn[1] == 3 || guard == 3)) type = 3;   // Tactics and DW2 together: DW2 for all
    if (e == type) return;
    if (mirror < kNone) {
        LOGI("cpu costumes: officer %u: the second model slot is officer %u's, the CPU's copy looks as the one picked", c, mirror);
        dw3::CpuLookDrop(c, "no second model slot left");
        return;
    }
    LOGI("cpu costumes: the CPU has officer %u too: a second model slot for %s", c, e >= 0 || type == 3 ? "its copy" : "the costume picked");
    if (e >= 0) {
        if (c == kZhaoYun) {
            dw3::HuTaoBattle(true, type == 7 ? 1 : 0, e == 7 ? 1 : 0);
        } else if (c == kDongZhuo) {
            dw3::DongBaiBattle(true, type == kDongBai2 ? 1 : 0, e == kDongBai2 ? 1 : 0);
        } else if (e == 0) {
            dw3::XlTacticsMirror(0, -1);
        } else if (e == 3) {
            dw3::CpuMirrorForce(c);
            dw3::Dw2LuBuBattle(true);
        } else if (e == kLingQi) {
            dw3::CpuMirrorForce(c);
            dw3::LingQiBattle(0, true, false);
        }
        if (type == kLingQi) dw3::LingQiShared(0);
    } else if (type == 3) {
        dw3::Dw2LuBuStockSlot(look == dw3::kCpuAlternate);
    } else if (worn[0] == type && worn[1] == type) {
        dw3::CpuLookDrop(c, "both players wear the costume");   // (the slot serves one)
        return;
    } else {
        const int mine = worn[0] == type ? 0 : worn[1] == type ? 1 : -1;
        auto files = [&](bool on) {
            if (type == 2) dw3::Wo2NuWaBattle(on);
            else if (type == 4) dw3::ZiluanBattle(on);
            else if (type == 5 || type == 7) dw3::HuTaoBattle(on, type == 7, -1);
            else if (type == 6) dw3::KafkaBattle(on);
            else if (type == 8) dw3::RaidenBattle(on);
            else if (type == kLingQi) dw3::LingQiBattle(0, on, false);
            else if (type == kLingQiXun) dw3::LingQiBattle(1, on, false);
            else if (type == kDongBai || type == kDongBai2) dw3::DongBaiBattle(on, type - kDongBai, -1);
            else if (type == kGuinaifen) dw3::GuinaifenBattle(on);
            else if (on) dw3::XlTacticsMirror(type, mine);
            else dw3::XlTacticsFiles(type, false);
        };
        files(false);
        FaceSet(ctx, type, false);   // the player's face: per draw
        if (look == dw3::kCpuAlternate && !played) dw3::CpuCostumeAlternate(c, true);
        dw3::CpuMirrorForce(c);
        files(true);
        if (mine >= 0) {
            dw3::CostumeMirrorGuard(false);
            dw3::CostumeMirrorGuardToo(guard == type);
        } else {
            dw3::CostumeMirrorGuard(true, true);
        }
        return;
    }
    if (dw3::CostumeMirrorType() != c) {
        dw3::CpuLookDrop(c, "its files could not be set up");
        return;
    }
    dw3::CostumeMirrorGuard(false);   // (a guard wears the type's)
    dw3::CostumeMirrorTypeWorn(true);
}
}  // namespace

// [[hook]] at 0x40AE0, the battle's model list about to be made, the roster loaded and the players' records taken
// (0x41710): the looks of the CPU's copies of the players' officers and Warrior bodyguards, the players' first
void Dw3CpuCostumeRoster(X86Context& ctx, uint8_t* base) {
    (void)base;
    RegGuard keep(ctx);
    // the Bodyguards page comes after 0x6E410: a Warrior bodyguard chosen, changed or taken out there
    if (g_battle_set && GuardsNow() != g_guards_set) {
        LOGI("xl costume: the Warrior bodyguards were changed (%08X -> %08X): the costumes set up again", g_guards_set, GuardsNow());
        BattleSetUp(ctx, true);
    }
    if (!dw3::CpuCostumesOn()) return;
    uint32_t done[4] = {kNone, kNone, kNone, kNone};
    int n = 0;
    auto one = [&](uint32_t c) {
        if (c >= kNone || std::find(done, done + n, c) != done + n) return;
        done[n++] = c;
        CpuBeside(ctx, c);
    };
    for (uint32_t p = 0; p < 2; p++)
        if (G<uint8_t>(kPlayers + p * kPlayerSize + 0x64)) one(R32(kPlayers + p * kPlayerSize + 0x58));
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + p * kPlayerSize;
        if (G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && dw3::CpuCostumeWarrior(G<uint8_t>(pl + 0x75))) one(G<uint8_t>(pl + 0x75));
    }
}
// [[hook]] at 0xBB620, a battle over (every battle runner): the normal faces back (XL 0x1C3980(0))
void Dw3XlTacticsBattleOver(X86Context& ctx, uint8_t* base) {
    (void)base;
    RegGuard keep(ctx);
    dw3::LingQiBattle(0, false, false);   // (last in, so first out)
    g_beside_lingqi = -1;
    for (int k = 0; k < kStops; k++) {
        FaceSet(ctx, k, false);
        if (k == 2) dw3::Wo2NuWaBattle(false);
        else if (k == 3) dw3::Dw2LuBuBattle(false);
        else if (k == 4) dw3::ZiluanBattle(false);
        else if (k == 5) dw3::HuTaoBattle(false, 0, -1);
        else if (k == 7 || k == 9 || k == kLingQi || k == kDongBai2) continue;
        else if (k == kDongBai) dw3::DongBaiBattle(false, 0, -1);
        else if (k == kGuinaifen) dw3::GuinaifenBattle(false);
        else if (k == kLingQiXun) dw3::LingQiBattle(1, false, false);
        else if (k == 6) dw3::KafkaBattle(false);
        else if (k == 8) dw3::RaidenBattle(false);
        else dw3::XlTacticsFiles(k, false);
    }
    dw3::g_tactics_enemy = false;
    dw3::CostumeMirrorEnd();
    dw3::CpuMirrorForce(~0u);
    dw3::CpuCostumesEnd();
    g_battle_set = false;
}

// [[hook]] at 0x6E718 in Free Mode's runner (0x6E690), its results (0xB3B40(7)) done and not quit (eax != 0): a won
// battle ([0x411927] & 0x1B == 0, the Xbox's loss test just after; XL 0x334AF3) against the Tactics Lu Bu unlocks
// his costume (XL 0x144F88-0x144FC4)
void Dw3XlTacticsFreeWon(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!dw3::g_tactics_enemy) return;
    if (G<uint8_t>(0x411927) & 0x1B) {
        LOGI("xl costume: the battle against the Tactics Lu Bu lost, no unlock");
        return;
    }
    dw3::XlTacticsUnlock(0, true, "the Tactics Lu Bu beaten in Free Mode");
}

// the key art screens: 0x37200(char + 0x29 * (costume != 0)) read the alternate's chunk (0x1E800 bytes, from
// 0x32F20's 0x3D sectors); costume 2 of Lu Bu / Sun Shang Xiang gets the Tactics picture over it
namespace {
void ArtRead(uint32_t buffer, uint32_t c, uint32_t costume) {
    int k = KOf(c, costume);
    if ((k == 2 || k == 9) && !dw3::Wo2NuWaReady()) return;   // the Mods switch off (DW2, Ziluan: ArtOf is null then)
    const uint8_t* pic = k >= 0 ? ArtOf(k) : nullptr;
    if (pic && buffer) std::memcpy(::kernel::HostPtr(buffer), pic, kPicBytes);
}
}  // namespace
// [[hook]] at 0xE6F17 in 0xE6EE0 (esi the player; char 0x59C4D4[esi], costume 0x59A2C0[esi] from P + 0x58 / + 0x76)
void Dw3XlTacticsArtRead1(X86Context& ctx, uint8_t* base) {
    (void)base;
    ArtRead(ctx.eax, R32(0x59C4D4 + 4 * ctx.esi), R32(0x59A2C0 + 4 * ctx.esi));
}
// [[hook]] at 0xB8FBE in 0xB8F60's two-player loop (ebx the entry 0x54772C + 0x34 i: + 0 char, + 0x2C costume)
void Dw3XlTacticsArtRead2(X86Context& ctx, uint8_t* base) {
    (void)base;
    ArtRead(ctx.eax, R32(ctx.ebx), R32(ctx.ebx + 0x2C));
}
// [[hook]] at 0xB9035, its one-player case (esi = [0x54772C] char, ebx = [0x547758] costume)
void Dw3XlTacticsArtRead3(X86Context& ctx, uint8_t* base) {
    (void)base;
    ArtRead(ctx.eax, ctx.esi, ctx.ebx);
}

// [[hook]] at 0x6E979 in 0x6E920, Game Over's picture load (0x32EF0 returned, eax = the 0x46800-byte buffer of
// linkdataUS 5's chunk for player 1's character): player 1 in the Tactics costume as Lu Bu / Sun Shang Xiang gets XL's
// Tactics Game Over (LINKDAT2 4 #41 / #42), as XL 0x20E960 does (player 1 only)
void Dw3XlTacticsGameOver(X86Context& ctx, uint8_t* base) {
    (void)base;
    int k = KOf(R32(kPlayers + 0x58), G<uint8_t>(kPlayers + 0x76));
    if (k < 0 || !ctx.eax) return;
    if (const uint8_t* pic = GameOverOf(k)) {
        std::memcpy(::kernel::HostPtr(ctx.eax), pic, kGameOverBytes);
        LOGI("xl costume: costume Game Over (%s)", kStopName[k]);
    }
}

// ---- a player's own face in Nu Wa's WO2 costume (k = 2), per draw: right in a DW3 Nu Wa vs WO2 Nu Wa match, where the
// face cache keeps her stock face (src/game/wo2_nuwa.cpp), and before the battle's set-up swaps it ----
namespace {
// face [esp] about to be drawn (0x894E0(face, grey)) for a player shown as character c in costume `costume`: a
// costume-2 stop character's costume face for this draw (FaceDone puts it back)
void HoldStopFace(X86Context& ctx, uint32_t c, uint32_t costume) {
    int k = BattleK(c, costume);
    if (k < 0 || R32(ctx.esp) != c || g_face[k].in || g_face_held >= 0) return;
    if (k == 2 && !dw3::Wo2NuWaReady()) return;
    if (k == 3 && !dw3::Dw2LuBuReady()) return;
    if (k == 4 && !dw3::ZiluanReady()) return;
    if (k == 5 && !dw3::HuTaoReady()) return;
    if (k == 6 && !dw3::KafkaReady()) return;
    if (k == 7 && !dw3::HuTaoAltReady()) return;
    if (k == 8 && !dw3::RaidenReady()) return;
    if ((k == kLingQi || k == kLingQiXun) && !dw3::LingQiReady(k == kLingQiXun)) return;
    if ((k == kDongBai || k == kDongBai2) && !dw3::DongBaiReady(k - kDongBai)) return;
    if (k == kGuinaifen && !dw3::GuinaifenReady()) return;
    RegGuard keep(ctx);
    FaceHold(ctx, k);
}
void HoldPlayerFace(X86Context& ctx, uint32_t p) {
    uint32_t pl = kPlayers + p * kPlayerSize;
    if (p < 2 && G<uint8_t>(pl + 0x64)) HoldStopFace(ctx, R32(pl + 0x58), G<uint8_t>(pl + 0x76));
}
}  // namespace
// [[hook]] at 0xE6529, the VS mode battle screen's faces (0xE62C0 loop: [esp] the face, edi -> its entry in
// 0x59B2D0 + 16 * player + 4 * n, n 0 the player (GUESS: 1-3 the bodyguards); that screen's character and costume per
// player at 0x59C4D4 / 0x59A2C0, as its key art, Dw3XlTacticsArtRead1)
void Dw3Wo2FaceVs(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t off = ctx.edi - 0x59B2D0, p = off >> 4;
    if (ctx.edi < 0x59B2D0 || p > 1 || (off & 0xF)) return;
    HoldStopFace(ctx, R32(0x59C4D4 + 4 * p), R32(0x59A2C0 + 4 * p));
}
// [[hook]] at 0xB2087, a player's HUD face (0xB17B0; edx the HUD block 0x542998 + 0x25E0 * player)
void Dw3Wo2FaceHud(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = (ctx.edx - 0x542998) / 0x25E0;
    if (ctx.edx >= 0x542998 && p < 2) HoldPlayerFace(ctx, p);
}
// [[hook]] at 0x96452 / 0x96487, the main menu's Continue panel (0x96400): player 1's / player 2's face, from the
// interim save's copy of the player structs (0x255200 + 0x3620 = 0x258820 + 0x78 * p, restored by 0xBB0A0, read by
// 0x964B0): its costume face when that player saved in costume 2
namespace {
void ContinueFace(X86Context& ctx, uint32_t p) {
    uint32_t pl = 0x258820 + kPlayerSize * p;
    if (G<uint8_t>(pl + 0x64)) HoldStopFace(ctx, R32(pl + 0x58), G<uint8_t>(pl + 0x76));
}
}  // namespace
void Dw3CostumeFaceContinue1(X86Context& ctx, uint8_t* base) {
    (void)base;
    ContinueFace(ctx, 0);
}
void Dw3CostumeFaceContinue2(X86Context& ctx, uint8_t* base) {
    (void)base;
    ContinueFace(ctx, 1);
}
// [[hook]] at 0xAEC44, the pause screen's faces (0xAEA28; face [edi + 0x542894], edi = 16 * side + 4 * place, the player's
// officer among his side's): a costume-2 player's costume face (in a mirror match the cache keeps the stock one)
void Dw3CostumeFacePause(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.edi < 32) HoldPlayerFace(ctx, ctx.edi / 16);
}
namespace dw3 {
// ... players 3 and 4's (guard_pause.cpp): 0x894E0 with officer `face`'s in that costume
void CostumeFaceDraw(X86Context& ctx, uint32_t face, bool grey, uint32_t costume) {
    ctx.esp -= 4;
    W32(ctx.esp, face);
    HoldStopFace(ctx, face, costume);
    ctx.esp += 4;
    ::kernel::CallGuest(ctx, 0x894E0, {face, grey});
    Dw3XlTacticsFaceDone(ctx, nullptr);
}
}  // namespace dw3

// ---- the select's name for a costume with its own (X, 2026-12-21) ----
// The name under the key art (0x7FC20(0, [0x372934] the name number, 7, 0x94, 0x100, ...): each frame at 0x36407, as
// built at 0x365A4) while the active slot is on a costume stop that makes the officer someone else: that costume's cell
// in the name pictures (ziluan.cpp / hutao.cpp / kafka.cpp / raiden.cpp put them there; jp_names.cpp Dw3JpSpareCellOk
// lets 329-335 through in any language). A costume of the officer himself (Tactics, Nu Wa's WO2, Lu Bu's DW2) keeps his.
// A new pack with its own name: its cell here, by its stop.
namespace {
constexpr uint32_t kStopNameCell[kStops] = {0, 0, 0, 0, 335 /* Ziluan */, 334 /* Hu Tao */, 333 /* Kafka */,
                                            334 /* Hu Tao, Cherries Snow-Laden */, 332 /* the Raiden Shogun */, 0,
                                            331 /* Lu Ling Qi */, 330 /* Dong Bai */, 330 /* Dong Bai, plaid */, 331 /* Lu Ling Qi */, 329 /* Ma Chao's costume */};
int g_name_logs = 0;
}  // namespace
// [[hook]] at 0x36407 and 0x365A4 (before jp_names.cpp's): [esp] the kind (0 a name), [esp + 4] the number
void Dw3XlCostumeSelectName(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t slot = R32(kActiveSlot);
    if (slot > 1 || g_stop[slot].c == kNone || g_stop[slot].k < 0 || R32(ctx.esp) != 0) return;
    const uint32_t cell = kStopNameCell[g_stop[slot].k];
    if (!cell) return;
    if (g_name_logs++ < 4) LOGI("xl costume: the select's name: %s's cell %u", kStopName[g_stop[slot].k], cell);
    W32(ctx.esp + 4, cell);
}
