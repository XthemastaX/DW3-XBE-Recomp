// The looks of the playable officers the CPU plays (src/game/cpu_costumes.cpp)
#pragma once
#include <cstdint>

namespace dw3 {
enum { kCpuDefault, kCpuAlternate, kCpuTactics, kCpuModel, kCpuModel2, kCpuLooks };   // kCpuModel: the officer's add-on pack costume, 2 its second one (Hu Tao's outfit, Nu Wa's colour, Lu Bu's Lu Ling Qi, Dong Bai's plaid dress)

bool& CpuCostumesOn();
bool& CpuCostumeMovesOn();   // CPU officers in a pack costume use its own moves and weapon
void CpuCostumesSettingsLoad(const void* table);   // settings.toml's toml::table
void CpuCostumesSettingsSave(void* table);
bool CpuCostumesOpen();
void CpuCostumesShow(bool open);
void CpuCostumesButton();   // the Mods window's button
void CpuCostumesUi();

void CpuCostumesStart();            // a battle's set-up: the choices taken
void CpuCostumesEnd();
inline bool CpuIsModel(int look) { return look == kCpuModel || look == kCpuModel2; }
int CpuLook(uint32_t c);            // officer c's look this battle, kCpuDefault for none
// whether pack costume c's own moves go in this battle: a player in it has the player's setting (its moves are then every
// copy's), a costume that only the CPU wears by its look has CpuCostumeMovesOn
bool CpuModelMoves(uint32_t c, bool player_wears, bool players_setting);
// a weapon mesh for a unit of pack costume c's type: 1 the costume's whatever the unit holds, 0 the unit's own, -1 not a
// CPU look's unit (the player's rule; also a cutscene's actor, or unit 0, while a player plays the officer)
int CpuModelWeapon(uint32_t c, uint32_t unit);
void CpuLookDrop(uint32_t c, const char* why);
void CpuCostumeAlternate(uint32_t c, bool on);
bool CpuCostumeWarrior(uint32_t c);
// the costume player p's Warrior bodyguard wears in this battle (0 / 1 the game's two, 2 to 4 special, as the players' own)
uint8_t WarriorCostume(uint32_t p);
bool CpuOfficerInRoster(uint32_t c);
bool CpuOfficerUnit(uint32_t unit);
bool CpuSceneOfficer(uint32_t c);   // a generic scene's other officer is the CPU's copy of a player's, with a look of its own

// src/game/wo2_nuwa.cpp, the costume mirror's second model slot: asked for by a CPU look for type c (set before the
// costume's files go in), and the CPU's units of its type wear it
uint32_t CostumeMirrorType();
void CpuMirrorForce(uint32_t c);    // ~0: none
bool CpuMirrorForced(uint32_t c);
void CostumeMirrorCpu(bool on);
// a player's own officer as Warrior bodyguard wears it too (only: the CPU's copies not, they have the player's files)
void CostumeMirrorGuard(bool on, bool only = false);
void CostumeMirrorGuardToo(bool on);   // ... beside the costume's player, the CPU's copies not
void CostumeMirrorTypeWorn(bool on);   // the type's first model slot has a costume as well (set after the second's files)
void CostumeActorNew(uint32_t unit, bool cpu);   // a cutscene's actor: the CPU's copy of a player's officer or not
uint32_t CostumePlayerUnit(uint32_t p);
uint32_t CostumeMirrorEntry();      // the second slot's model list entry (~0: none)
int Wo2NuWaColour(int player, bool guard);   // src/game/wo2_nuwa.cpp: the texture slot of a WO2 Nu Wa, -1 the game's
bool CpuCostumeKeepsVoice(uint32_t c);   // the CPU's copies keep the stock voice lines in this battle
}  // namespace dw3
