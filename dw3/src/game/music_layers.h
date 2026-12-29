// Battle themes that follow the battle: a track whose layers are mixed as it plays (src/game/music_layers.cpp)
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace dw3 {
// The state a layered track is held in, or -1: it follows the battle. [battle_music] origins_state in settings.toml. A
// change is heard at once, also in a battle.
int& MusicLayersHeld();
struct MusicLayersState {
    const char *key, *name, *plays;   // in settings.toml, in the menu, the instruments heard
};
const MusicLayersState* MusicLayersStates(int& count);
// a track's .lay file (music\<game>\layers\<track>.lay), or empty
std::filesystem::path MusicLayersOf(const std::filesystem::path& wav);
// the battle's chosen file is about to play: its layers are loaded, or (none, or a menu's play) it plays as it is
void MusicLayersPlay(const std::filesystem::path& wav, bool battle);
// the file system's read of the served music file (src/game/xl_mode.cpp Filter)
void MusicLayersRead(uint64_t pos, uint8_t* buf, size_t got);
void MusicLayersFrame();            // each frame, at the Swap: what the battle is like now
std::string MusicLayersStatus();    // the menu's line: "" when no layered track plays
}  // namespace dw3
