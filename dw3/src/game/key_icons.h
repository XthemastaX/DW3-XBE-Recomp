#pragma once
// keyboard and mouse button pictures, drawn from the player's own keys (key_icons.cpp)
#include <cstdint>
#include <vector>

#include "core/input.h"

namespace dw3 {

constexpr int kKeyCell = 24;    // a button cell of the HUD atlas, square
constexpr int kKeyCells = 13;   // A, B, Y, X, d-pad up/down, left/right, all four, L, R, START (2 cells), BACK (2 cells)

// the 16 colours every cell is drawn in, RGBA with the console's alpha (0-128): 0 clear, 1-5 white edges, 6-15 greys
void KeyPalette(uint8_t rgba[16][4]);
// the atlas's button row for a layout, an index a pixel
void DrawKeyCells(const input::KeyLayout& keys, uint8_t (&out)[kKeyCell][kKeyCells * kKeyCell]);
// ... at k times the size, BGRA (alpha 0 to full): 312k x 24k
void DrawKeyCellsSharp(const input::KeyLayout& keys, int k, uint8_t full, std::vector<uint8_t>& bgra);
// the atlas's button row now shows these keys, as DrawKeyCells drew them: shown sharp (key_sharp.cpp)
void KeyRowPut(const input::KeyLayout& keys, const uint8_t (&px)[kKeyCell][kKeyCells * kKeyCell]);
// one control's key, w x h, an index a pixel
void DrawKey(const input::KeyLayout& keys, input::Control c, int w, int h, uint8_t* out);

}  // namespace dw3
