// XL's versions of the three Musou-only battles (tools\xl\port_musou_battles.py; slots 43-45): what their XL data
// needs from the game's code. On a real Xbox the port script's code patches do the same; here hooks stand in.
//
// - The leader. The unit setup of slots 43-45 (0x33EAA, 0x33ED8, 0x33F3C) writes the player's character into side 0's
//   first unit record (id at 0x394742), and the player placement (0x41710) then finds the player there: the player
//   becomes the commander. The base game's records hold a placeholder (0x194) there, so that is how its versions are
//   meant to play; XL's hold the story's leader (Zhang Jiao, Dong Zhuo, Zhu Rong), and XL never writes over them. So the
//   write happens only over the placeholder (high byte 1): base versions as before, XL's keep their leader, a player
//   of the leader plays the leader, anyone else joins at the free player records (251-254) beside them.
// - The Preparation screen's conditions: src/game/xl_conditions.cpp.
// - The loading splash's date line (the year): the game hides it for maps 20-22 always (0xD371A, 0xD3830, 0xD38E2
//   zero its fade, [0x596B3C]); XL only in Musou Mode. The base game's pictures have no date there, so this changes
//   nothing for them.
#include <cstdint>

#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kLeaderIdHigh = 0x394743;  // side 0, record 0, officer id's high byte (1: the placeholder 0x194)
constexpr uint32_t kMode = 0x411928, kMusou = 4;

}  // namespace

// [[hook]] at 0x33EAA, 0x33ED8, 0x33F3C (on_true: past the write): the leader record keeps an XL leader
bool Dw3XlPlaceLeader(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return ::kernel::G<uint8_t>(kLeaderIdHigh) != 1;
}

// [[hook]] at 0xD371A, 0xD3830, 0xD38E2 (on_true: past the store): the date line stays unless in Musou Mode
bool Dw3XlSplashDate(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return ::kernel::R16(kMode) != kMusou;
}
