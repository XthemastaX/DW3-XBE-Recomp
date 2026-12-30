#pragma once
#include <cstdint>

#include "core/input.h"

struct X86Context;

namespace dw3 {

// where a menu's 2D lands in the 16:9-wide picture (aspect 3, 2D squeezed to 4:3 proportions)
enum MenuPlace {
    kMenuCentred,  // squeezed toward the middle
    kMenuLeft,     // squeezed toward the left edge (the pause menu's rows with the HUD at the screen's edges)
    kMenuRight,    // ... toward the right edge
    kMenuPicture,  // the picture's own x
    kMenuBgPage,   // XL's Bodyguards page and its equipment page: squeezed as src/game/taller_view.cpp places them
    kMenuBgEquip,
    kMenuGuards    // the Xbox's Bodyguards page, squeezed as there too
};

// src/game/taller_view.cpp, as the last picture drew the menus (MenuHeight): a line of the screen (of 480) in their own
// 448 line layout; how much wider than the console's they are; the x a 16:9 panel is squeezed toward, `to` at that width
float MenuLine(float y);
float MenuWide();
float MenuPanel(float to);

// a menu the mouse can point at: one per menu, asked once a frame before the menu reads its buttons
struct MenuHover {
    uint32_t moves = 0, clicks = 0;
    uint64_t seen = 0;
    // the pointer moved since the last call: where it is, in the menu's coordinates
    bool Moved(MenuPlace place, float& x, float& y);
    // ... over a row of a column (x0 to x1, the first at y, step apart, h tall): which, else -1
    int Row(MenuPlace place, float x0, float x1, float y, float step, float h, int rows);
    // where the pointer lies, moved or not, and whether the left button was clicked since the last call (asked each
    // frame: the click that opened the menu isn't one). Over a place that takes the click itself, call
    // input::MenuClickTaken each frame, so that it isn't the A button too
    bool At(MenuPlace place, float& x, float& y, bool& clicked);
};

// src/game/xl_options.cpp
uint32_t GalleryLast();                 // the Movie Gallery's last first number shown, of the set shown
int XlChallengeRows();                  // src/game/xl_challenge.cpp: the Challenge list with XTREME's 4 rows, else 0
int OptionsListRows();                  // the Options list's rows: 8, 9 (Create Bodyguard Unit) or XL's 10
bool OptionsPcRow(int row, int& y);     // PC OPTIONS' row on the Settings page: its y
int OptionsDifficulty(int* x, int* y);  // DIFFICULTY's values with NOVICE (up to 6) and their orbs, 0 the Xbox's row
bool OptionsArrows(uint32_t screen, uint32_t row);   // a Settings row drawn as an arrow, its value and an arrow
bool OptionsValue(uint32_t& value);     // menu_mouse.cpp: the value a clicked orb sets, for the Options' left / right
bool XlItemPageGrid();                  // src/game/xl_items.cpp: the Item page with XL's 8 x 5 grid ...
bool XlItemViewerGrid();                // ... and the Database's item viewer
int XlMergedSides(uint32_t stage);      // src/game/xl_merged_free.cpp: the merged stage's sides, 0 not merged
int XlMergedSide(uint32_t column);      // ... the one the cursor is on
uint32_t XlMergedSideTo(X86Context& ctx, uint32_t stage, int side);  // ... the cursor to one: its column
uint32_t MainMenuPlaces();              // src/game/quit_game.cpp: the main menu's orbs, 16 bytes each (index, x, y, size)

}  // namespace dw3
