// Pictures of the port's own that a battle's draws use at any moment: they stay (src/game/own_pictures.cpp)
#pragma once
#include <cstdint>
#include <vector>

namespace dw3 {
enum class OwnPicture : uint32_t { Combo = 0 /* five */, ScoreLabel = 5, BeastStar, GaugeLightning, SubtitleOutline, Count };

// a TIM2 picture (4-bit, 32-bit colours) kept as picture `which` (+ index); tex0: its register for 0xC9460. False:
// not such a picture, or no memory
bool KeepPicture(OwnPicture which, uint32_t index, const std::vector<uint8_t>& tim2, uint32_t tex0[2]);
// where a kept picture's pixels are, for gpu::SetOverlay
uint32_t PictureData(OwnPicture which);

// The subtitles' outlines (src/common/sharp_text.cpp draws them, subtitle_outline.cpp shows them): a cell for each of the
// letter font's 16 x 24 ones, in its order, with room around the letter
constexpr uint32_t kOutlineW = 512, kOutlineH = 256, kOutlineMargin = 4, kOutlineCellW = 16 + 2 * kOutlineMargin, kOutlineCellH = 24 + 2 * kOutlineMargin;
constexpr uint32_t kOutlineAcross = kOutlineW / kOutlineCellW, kOutlineCells = kOutlineAcross * (kOutlineH / kOutlineCellH);
}  // namespace dw3
