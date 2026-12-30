#pragma once
// Code mods (src/game/code_mods.cpp, CODE_MODS.md): mods\<folder>\ with a main.lua or [[patch]]es, beside the exe.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct X86Context;

namespace dw3 {

void CodeModsInit();                                   // GameInfo::init: finds them, reads the player's choices
bool IsCodeMod(const std::filesystem::path& dir);      // it has a script or patches
std::string CodeModHooks(const std::vector<uint8_t>& xbe);   // GameInfo::code_hooks: their hooks and code for the recompiler
void CodeModHooksFailed(const std::string& log);       // GameInfo::code_hooks_failed: takes the bad ones out
std::string GameCodeConfig(const std::vector<uint8_t>& xbe);   // GameInfo::code_config (src/game/xl_mode.cpp)
void CodeModsLoaded();                                 // image in memory, before the game runs (xl_mode.cpp XlLoaded)
void CodeModsFrame(X86Context& ctx);                   // each picture of the game (taller_view.cpp Dw3TallerSwap)
void CodeModsBattleFrame();                            // each frame of a battle's loop (soft_reset.cpp Dw3BattleMerge)
void CodeModsBattleEnd();                              // the battle's loop left (soft_reset.cpp Dw3BattleLeave)
void CodeModsTab();                                    // the Mods window's tab (src/common/settings_ui.cpp)
bool CodeModRunning(const char* folder);               // the player has mods\<folder> on and it runs
bool SaveBackup(std::string& error);                   // src/game/save_backup.cpp: once a session, into save_backup

}  // namespace dw3
