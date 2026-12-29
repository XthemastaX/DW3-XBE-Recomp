// Shi Huan (officer 0x78, one of Cao Cao's generic officers, at Guan Du among others): the base game (PS2, Xbox) gives
// him the Private's class, XL a generic officer's. XL's officer table (SLUS file 0x154382, 15 bytes per officer, the
// Xbox's at VA 0x23877A) differs from the Xbox's in his row only (of the officers'; besides 0x174 / 0x175 / 0x177 /
// 0x194, other rows): byte 0, the class that picks the model, 0x29 (Private) -> 0x32 (the generic Hero class of Cao
// Hong, Yue Jin, Yu Jin), and bytes 4-10, the stats, the Private's 46 46 46 46 64 46 82 -> the Hero class's 55 55 55
// 55 73 4B 8C (Cao Hong's row exactly). Colour (byte 1, 0) and weapon / moveset (byte 2, 0x11) stay. So XL changes
// him everywhere he appears, not per stage.
// F1, Xtreme Legends: "Shi Huan as XL's Hero" (xl_shi_huan_hero, on by default): with XL content on, his row is XL's;
// turned off, or with XL content off, the base game's. Written into his row at each battle's unit setup (and after an
// interim save's restore), before the battle's models load. Plain guest memory: back-portable.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
namespace dw3 {
bool& XlMode();   // src/game/xl_mode.cpp: XL content on

namespace {
bool g_hero = true;
constexpr uint32_t kRow = 0x23877A + 15 * 0x78;
constexpr uint8_t kPrivate[11] = {0x29, 0x00, 0x11, 0x02, 0x46, 0x46, 0x46, 0x46, 0x64, 0x46, 0x82};
constexpr uint8_t kHero[11] = {0x32, 0x00, 0x11, 0x02, 0x55, 0x55, 0x55, 0x55, 0x73, 0x4B, 0x8C};
int g_logged = -1;
}  // namespace

bool& ShiHuanHero() { return g_hero; }   // xl_shi_huan_hero in settings.toml (src/common/game_info.cpp)

// his row as the setting and XL content say (called at a battle's unit setup and after an interim save's restore)
void XlApplyShiHuan() {
    bool hero = g_hero && XlMode();
    const uint8_t* row = hero ? kHero : kPrivate;
    for (uint32_t i = 0; i < 11; i++) ::kernel::G<uint8_t>(kRow + i) = row[i];
    if (g_logged != int(hero)) {
        g_logged = int(hero);
        LOGI("shi huan: %s (officer 0x78 class %02X)", hero ? "XL's generic Hero" : "the base game's Private", row[0]);
    }
}
}  // namespace dw3
