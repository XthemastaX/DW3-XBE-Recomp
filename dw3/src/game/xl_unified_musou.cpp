// Unified Musou Mode (F1, Xtreme Legends: "Musou Mode: one character list", xl_unified_musou, off by default; XL
// content on): as the remasters have it, one Musou Mode with every character that has a story, no XTREME / ORIGINAL
// question before NEW GAME. XL's seven (Diao Chan, Lu Bu, Dong Zhuo, Yuan Shao, Zhang Jiao, Meng Huo, Zhu Rong) play
// their XL courses in XTREME; everyone else plays the base game's story in ORIGINAL. Off: nothing here runs.
// - The character list (0x36CF0, src/game/xl_musou.cpp's hooks): the Xbox's Musou characters and the seven together
//   (the seven each still by their unlock, as XTREME lists them).
// - The mode: the Musou run (0x6E4A0(play data slot or -1): NEW GAME after the character select, LOAD GAME after
//   the save list) looks the character's course up first (0x6E4DD); here, just before, the character [0x411810] sets
//   XTREME or ORIGINAL (the game's tables switch with it, src/game/xl_mode.cpp). A loaded slot's own mode
//   (src/game/xl_save_list.cpp) agrees: the seven only ever have XTREME courses.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
bool& XlMode();
void XlSetXtreme(bool xtreme);
bool XlIsXtremeMusouChar(uint32_t ch);   // src/game/xl_musou.cpp
void XlRetreatTable(bool xl);            // src/game/xl_musou.cpp: XL's retreat motions for its seven
}  // namespace dw3

namespace {
bool g_setting = false;
constexpr uint32_t kMusouChar = 0x411810;
}  // namespace

namespace dw3 {
bool& XlUnifiedMusou() { return g_setting; }   // xl_unified_musou in settings.toml (src/common/game_info.cpp)
// Musou Mode as one list (src/game/xl_mode.cpp: no question; src/game/xl_musou.cpp: the list)
bool XlUnifiedMusouOn() { return g_setting && XlMode(); }
}  // namespace dw3

// [[hook]] at 0x6E4C2, the Musou run's play data set up (new or loaded), its course looked up next: XL's retreat
// motions (XL content on), and unified, the character's mode
void Dw3XlUnifiedMusouRun(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::XlRetreatTable(dw3::XlMode());   // every Musou run, unified or not
    if (!dw3::XlUnifiedMusouOn()) return;
    uint32_t ch = ::kernel::R32(kMusouChar);
    bool xtreme = dw3::XlIsXtremeMusouChar(ch);
    LOGI("xl unified musou: character %u, %s", ch, xtreme ? "XTREME (XL's course)" : "ORIGINAL");
    if (xtreme != dw3::XlXtreme()) dw3::XlSetXtreme(xtreme);
}
