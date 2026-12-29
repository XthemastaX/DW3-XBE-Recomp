#pragma once
// Data mods (src/game/data_mods.cpp, MODDING.md): mods\<folder>\mod.toml beside the exe.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace dw3 {

struct DataMod {
    std::string folder, name, author, version, description;
    bool requires_xl = false;
    int priority = 0;
    bool on = true;        // the player's choice (mods\disabled.txt lists the ones off)
    bool active = false;   // loaded at this start
    std::filesystem::path dir;
    uint32_t files = 0, media = 0, textures = 0;
};

void DataModsLoad();                                  // at image load (xl_mode.cpp XlLoaded)
void DataModsReapply();                               // after XL is applied: the mods' files win again
std::string DataModsOpen(const std::string& xbox);    // a mod's copy of a file the game opens, or empty
std::vector<DataMod>& DataMods();                     // the Mods window's list
void DataModsSave();                                  // the Mods window's switches into mods\disabled.txt

}  // namespace dw3
