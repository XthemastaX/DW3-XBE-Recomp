// Pictures of the port's own that a battle's draws use at any moment: they stay (src/game/own_pictures.cpp)
#pragma once
#include <cstdint>
#include <vector>

namespace dw3 {
enum class OwnPicture : uint32_t { Combo = 0 /* five */, ScoreLabel = 5, BeastStar, GaugeLightning, Count };

// a TIM2 picture (4-bit, 32-bit colours) kept as picture `which` (+ index); tex0: its register for 0xC9460. False:
// not such a picture, or no memory
bool KeepPicture(OwnPicture which, uint32_t index, const std::vector<uint8_t>& tim2, uint32_t tex0[2]);
}  // namespace dw3
