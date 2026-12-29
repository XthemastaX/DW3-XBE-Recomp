// Battle music (Mods window, F2): the track a battle plays in place of its stage's own (src/game/battle_music.cpp)
#pragma once
#include <cstdint>
#include <string>

struct X86Context;

namespace dw3 {
void BattleMusicSettingsLoad(const void* table);   // settings.toml's toml::table, [battle_music]
void BattleMusicSettingsSave(void* table);
bool BattleMusicOpen();          // its menu is up (in the Mods window's place)
void BattleMusicShow(bool open);
void BattleMusicButton();        // the Mods window's button and summary
void BattleMusicUi();
// the play function (0x173F1, src/game/xl_music.cpp): the battle's track swapped for the choice. true: a file of its
// own (edx path, ecx loop block set; nothing more to do), false: go on (esi may now be another DW3 track)
bool BattleMusicPath(X86Context& ctx);
// the file system (src/game/xl_mode.cpp Open): the host file for the chosen track's path, or empty
std::string BattleMusicFile(const std::string& xbox);
}  // namespace dw3
