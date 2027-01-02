// Taller battle view: the console draws battles 448 lines tall (two 224 line views in 2P) inside the 480 line screen,
// with black bars above and below. These draw the full 480 lines. The camera's vertical field of view follows from
// its width and half height (0xE2117: aspect = width / (2 * half height), the horizontal field of view kept), so a
// taller view shows more above and below with nothing stretched.
//
// Pieces: the camera layout table at 0x221138 (x, y, width, half height, centre x, centre y per layout: 2P top,
// 2P bottom, 1P), the viewports the battle code sets (0x70D6F per camera, 0x70E9E after them, 0xD7DDA at stage
// start), and the screen space offset of 16 lines it sets with them (0xD775C, 0xD7DBE). config/game.toml lists the
// [[hook]]s.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <mutex>

#include "app/app.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "core/log.h"
#include "game/code_mods.h"
#include "game/menu_mouse.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"

bool XlBgEquipOpen();   // src/game/xl_bg_page.cpp: its BG equipment page is up

namespace dw3 {
void SoftResetFrame(X86Context& ctx);  // soft_reset.cpp
void MusicLayersFrame();                 // music_layers.cpp
void MusicVolumeFrame();                 // battle_music.cpp
void ButtonIconsFrame(X86Context& ctx);  // button_icons.cpp
void LanguageRowFrame();                 // lang_german.cpp
void VocalsRowFrame();                   // voices.cpp
void JpNamesFrame(X86Context& ctx);      // jp_names.cpp
void XlKanjiFrame(X86Context& ctx);      // xl_japanese_text.cpp
bool& HudEdges();                        // widescreen.cpp
void SoftResetInBattle();
}

namespace {
constexpr uint32_t kLayouts = 0x221138;
constexpr int32_t kTall[3][6] = {
    {0, 0, 640, 120, 320, 120},    // 2P top, was 0 16 640 112 320 128
    {0, 240, 640, 120, 320, 360},  // 2P bottom, was 0 240 640 112 320 352
    {0, 0, 640, 240, 320, 240},    // 1P, was 0 16 640 224 320 240
};

// The HUD keeps the console's 448 line layout. In a battle frame its lower panels move down toward the taller view's
// lower edge, as the PS2 version places them, each panel whole (HudShift in the SDK: every HUD piece whose middle lies
// below a line moves by the same amount, so names stay on their bars; the pieces above it move a little too). From PS2
// shots, tuned by eye: 1P, below line 240 36 lines, above 6; 2P top half, below line 120 17, above 4 (the message band
// across the middle goes with it); 2P bottom half, below line 360 26, above 4. HUD quads are the screen space ones at depth
// 0.0004 to 0.0005 (weapon trails sit near 0.9, full screen layers at 1). On when the battle render loop sets a view
// (0x70D6F), off at every Swap, so the title, menus and results never get it. rhw_max_z also tells the widescreen
// extension (src/common/widescreen.cpp) a battle frame is being drawn.
void Hud(bool battle, bool one_player = false) {
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    st.rhw_max_z = battle ? 0.001f : -1.0f;
    st.rhw_converted = false;
    st.rhw_split_y = battle && !one_player ? 240.0f : 1e30f;
    // the widescreen HUD at the edges: the panels' boxes, in the console's 448 line HUD coordinates (from captures);
    // the rest (dialogue, messages, banners, names over soldiers) stays centred. Last: the tallest piece a box takes
    // (0: any)
    static constexpr float k1P[][7] = {
        {418, 30, 640, 60, 2, 20, 0},   // Challenge mode's timer digits (24 wide, from x 420): right, with the minimap
        {0, 0, 330, 100, 1, 0, 0},      // officer's portrait, names and life bar, top left
        {330, 0, 495, 45, 1, 0, 0},     // the rest of a long life bar (officers with more life: to x 485 or so for
                                     // XL's Xu Zhu on Rogue Fortress; its 8 wide ticks stay out of the timer's box);
                                     // to 495 in the bar's own lines only (as in 2P): below them the minimap's
                                     // dots near its left edge (from x 465) stay with the minimap
        {465, 0, 640, 235, 2, 0, 0},    // morale and minimap (all above line 240: it moves whole, no block needed)
        // the K.O. count's (or Combo Mania's score's) thousands digit: a 64 wide quad from x 442 (middle 474), before
        // the player's box; 48 wide at least, so the bars' end pieces (to x 490) stay left
        {440, 340, 497, 480, 2, 48, 0},
        {0, 357, 497, 480, 1, 0, 0},    // player's portrait and bars (to x 490 with the most life and musou)
        {497, 357, 640, 480, 2, 0, 0},  // K.O. count (from x 500)
    };
    // each half's minimap (its 128 x 128 picture at x 500-628, lines 35-163 and 259-387, the dots, arrows and rings on
    // it) is a block (max height -1, HudShift): the picture crosses the half's line (120, 360) and would stretch while
    // each dot moved by its own side of the line, up to 14 lines off the picture; as a block all of it moves by 4
    static constexpr float k2P[][7] = {
        {498, 33, 630, 165, 2, 0, -1},  // top half: the minimap
        {0, 0, 330, 90, 1, 0, 0},       // top half: officer's names and life bar
        {330, 0, 495, 40, 1, 0, 0},     // the rest of a long life bar
        {495, 0, 640, 200, 2, 0, 0},    // morale, minimap, musou
        {498, 257, 630, 389, 2, 0, -1}, // bottom half: the minimap
        // player's name and bars (longer with more life and musou), pieces 32 lines tall at most: the dialogue's
        // portrait over the middle (x 24-88, lines 143-199 above the message band, 199-223 in it) has its upper
        // piece's middle in here and would leave its lower piece behind
        {0, 140, 497, 203, 1, 0, 40},
        {0, 241, 330, 330, 1, 0, 0},    // bottom half: officer's names and life bar
        {330, 241, 495, 262, 1, 0, 0},  // the rest of a long life bar
        {495, 241, 640, 480, 2, 0, 0},  // morale, minimap, musou
        {0, 360, 497, 480, 1, 0, 0},    // player's name and bars (longer with more life and musou)
    };
    // the end banner (0x56F50) over both halves is one block, with its strips above and below it to the screen's edges: its
    // band (lines 160-288), the letters and the upper rule went down by the upper half's 17 lines, the lower rule (288)
    // by the lower half's 4 and lay inside the band. All of it is in the middle, at depth 0 (the HUD from 0.0004), as is
    // a fade over the whole picture, which reaches the last line now
    static constexpr float kBanner[8] = {318, 60, 322, 390, 0, 0, -448, 1e-5f};
    const auto* boxes = one_player ? k1P : k2P;
    // two together in Challenge mode (guard_challenge.cpp): the timer is where one player has it, so its box comes first
    const uint32_t timer = battle && !one_player && ::kernel::G<uint16_t>(0x411928) == 10 ? 1 : 0;
    const uint32_t first = battle && !one_player ? 1 : 0;   // the banner's
    const uint32_t count = !battle ? 0 : one_player ? 7 : first + 10 + timer;
    if (first) std::copy(std::begin(kBanner), std::end(kBanner), st.rhw_sides[0].begin());
    for (uint32_t i = first; i < count; i++) {
        const float* box = i < first + timer ? k1P[0] : boxes[i - first - timer];
        for (int k = 0; k < 7; k++) st.rhw_sides[i][k] = box[k];
        st.rhw_sides[i][7] = 0;
    }
    st.rhw_side_count = count;
    // the frame copies of the screen effects (the rockslide, the river freezing): the console's 448 lines at 16, now 480
    st.rhw_copy_lo = battle ? 16.0f : 0.0f;
    st.rhw_copy_hi = battle ? 464.0f : 0.0f;
    st.rhw_copy_to = 480.0f;
    // names and life bars over soldiers: single quads (a few at most) at the soldier's depth
    st.rhw_tag_vertices = battle ? 8 : 0;
    if (!battle) {
        st.rhw_shift = st.rhw_shift2 = st.rhw_shift_above = st.rhw_shift2_above = 0;
    } else if (one_player) {
        st.rhw_pivot_y = 240;
        st.rhw_shift_above = 6;
        st.rhw_shift = 36;
    } else {
        st.rhw_pivot_y = 120;
        st.rhw_shift_above = 4;
        st.rhw_shift = 17;
        st.rhw_pivot2_y = 360;
        st.rhw_shift2_above = 4;
        st.rhw_shift2 = 26;
    }
}
}  // namespace
namespace dw3 {
bool BattleWide() { return app::Get().aspect == 3; }
}

// ---- the menus over the whole height (Duwang's, 29 Dec 2026) ----
// The console lays its menus, title and results out in 448 lines and leaves the last 32 of the 480 black. Every 2D
// piece the game draws (pictures, boxes, letters) goes through 0x55B30, its corners already in screen lines: outside
// battle frames it is marked to be drawn over 480 instead (Dw3MenuPiece). The corners stay as the game has them and the
// vertex shader makes them taller (src/common/widescreen.cpp): moved here, they fell between the console's lines, and each
// piece showed a little of the picture beside its own on its sheet (faint lines along the bars and boxes). Battle frames keep the console's lines (Hud above places
// their pieces), a movie's subtitles are in 480 lines already (MovieSubtitles).
// With kMenusKeepShape the pieces are as much wider too in 16:9 wide, where the 2D is squeezed to 3/4 toward the middle,
// an edge or a panel's own x (src/common/widescreen.cpp): squeezed less, toward the same place, so what sits at an edge
// stays there. The mark goes with each draw in the renderer's state (rhw_zoom_x: kMenuTall both ways, -kMenuTall the
// height alone), as drawing is on a thread of its own.
namespace {
uint32_t g_menu_height = dw3::kMenusKeepShape;   // the setting
bool g_menu_mod = false;        // the player's Menu Stretch code mod does the same: it does it, not Dw3MenuPiece
bool g_battle_frame = false;    // the battle loop drew a view in this frame
bool g_menu_tall = false;       // the last frame's menus filled the height ...
bool g_menu_wide = false;       // ... and kept their shape

bool MenusWider() { return g_menu_height == dw3::kMenusKeepShape && !g_menu_mod && app::Get().aspect == 3; }
void MenuMark(float mark) {
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    d3d::State().rhw_zoom_x = mark;
}

void MenuHeightFrame() {
    g_menu_mod = dw3::CodeModRunning("menu_stretch");
    g_menu_tall = !g_battle_frame && ::kernel::R32(0x453B00) == 0 && (g_menu_height != dw3::kMenusOriginal || g_menu_mod);
    g_menu_wide = g_menu_tall && MenusWider();
    g_battle_frame = false;
}
}  // namespace
namespace dw3 {
// four_views.cpp draws all screens itself and passes Dw3TallerBattleViewport by: a battle frame all the same, or its
// messages, displays and map would be drawn as a menu's pieces (wider, the map off the middle)
void BattleHud(bool one_player) {
    Hud(true, one_player);
    g_battle_frame = true;
}
uint32_t& MenuHeight() { return g_menu_height; }
float MenuLine(float y) { return g_menu_tall ? y / kMenuTall : y; }
float MenuWide() { return g_menu_wide ? kMenuTall : 1.0f; }
// squeezed to 3/4 toward `to`, the panel's middle is the screen's: the x that keeps it there with a wider panel
float MenuPanel(float to) {
    if (!g_menu_wide) return to;
    constexpr float kWas = 0.75f, kNow = 0.75f * kMenuTall;
    const float middle = (320 - to * (1 - kWas)) / kWas;
    return (320 - middle * kNow) / (1 - kNow);
}
}  // namespace dw3

namespace {
// The preparation screen and the battle's pause menu (both the menu loop 0x30B70, from 0x30E10), in 16:9 with the HUD at the edges: their 2D
// goes to the screen's sides as the battle HUD's does. From captures (the console's 640 x 448 lines): a full screen
// untextured background at depth 1 (stays whole), the round frame as two side panels at depth 0.0039 (x 0-128 and its
// mirror 512-640, the brown corners in them), the title box, side names, menu choices and Begin / Resume on the left
// (x 0-364), the mode, 2P Press Start and Time Remaining on the right (x 392-616, lines 22-100), the button guide
// across the bottom (lines 402-434, stays centred). The map in the middle is 3D. Unit Info and Conditions put their
// lists and names on the same sides.
std::atomic<int> g_menu{0};
// a page of the menu is open (the shared menu loop 0x30B70 calls one per choice: Equipment / Personal, Conditions, Unit
// Info, Introduction, History...): its content in the middle stays centred whole (text lines run across the screen's
// middle), only the frame, the top band and the side lists go to the edges
std::atomic<bool> g_page{false};
// the Equipment page (0x23C10) and its sub-page (0x23D2B on: 1 Weapon 0x1EAE0, 2 Item 0x26A20, 3 Bodyguards 0x21EA0,
// 4 XL's Bodyguards page in its place; 0 its own buttons): laid out as two halves on the screen's sides, as Gate Captain asked (notes\gc_menu_issues)
std::atomic<bool> g_equipment{false};
std::atomic<int> g_equipment_sub{0};
// which page (for its own layout): 0 other, 1 Unit Info (0x23350), 2 Personal (0x24010), 3 Conditions (0x29EB0)
std::atomic<int> g_page_kind{0};
// the results' battle record (Free Mode / Musou after a battle: the replay map, the two officer lists, REW / FF /
// Review / Exit; loop 0xB3750, called from 0xB3B93): the same 2D layout scheme as the menu (kRecord)
std::atomic<bool> g_record{false};

void MenuHud() {
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    // the menu's 2D sits at depth 0 to 0.0078; character select (in the same flow) draws its portraits and stage behind
    // it (0.98 and more), which stay as the rest of the screen, squeezed to the middle. 0.009 also tells the widescreen
    // extension this is a menu frame, not a battle's (0.001)
    st.rhw_max_z = 0.009f;
    st.rhw_converted = true;  // the menu's quad lists are converted on the CPU
    st.rhw_split_y = 1e30f;
    // all above the button guide (lines 402-434), which stays centred whole. The boxes reach far past the screen's
    // edges: pieces slide in and out from there, and one leaving its box mid slide would jump to the middle
    static constexpr float kMain[][7] = {
        // Conditions' VICTORY / DEFEAT lines (letters x 200-600, lines 308-400, 24 tall) when a frame of the page is
        // laid out as the menu (11-09 captures 172022 / 174359: cut at x 380 and 500); short pieces only, so the
        // frame's tall side panels and BEGIN (x 15-130) keep their sides
        {204, 300, 600, 400, 0, 0, 32},   // from x 204: BEGIN's border (x 156-176) and the 1P / 2P tags (middle 200)
                                          // go left; the first letter (x 200-216) has its middle at 208
        {230, 180, 410, 270, 0, 0},       // a confirmation box (the pause menu's Quit: x 243-397, lines 197-251), whole
                                           // (from x 230: the 1P / 2P tags beside the choices, x 176-224, middle 200,
                                           // stayed in the middle when this began at 200; 11-09 captures)
                                           // in the middle (it crossed the left box's edge at 380: its left half moved)
        {380, -1000, 2000, 120, 2, 0},     // mode, 2P Press Start, Time Remaining
        {500, 120, 2000, 400, 2, 0},       // the frame's right panel
        {-1000, -1000, 380, 400, 1, 0},    // the frame's left panel, the title box, the menu choices, Begin / Resume
    };
    // a page's content is drawn a letter at a time, and any box edge it crosses splits its lines, so a page moves only
    // what no line crosses: the top band and the frame's two panels (128 wide, full height: their middle at line 224)
    static constexpr float kPage[][7] = {
        {380, -1000, 2000, 50, 2, 0},  // the mode and 2P Press Start (lines 22-46)
        {-1000, -1000, 370, 76, 1, 0},  // the page's tab (lines 16-74: its bottom edge, the red line, at 66-74 on
                                        // Introduction stayed in the middle when this ended at 60); below it, a page's
                                        // own content stays together in the middle
        {-1000, 220, 140, 228, 1, 120},  // the frame's left panel
        {500, 220, 2000, 228, 2, 120},   // the frame's right panel
    };
    // the Equipment page: the tab, Weapon / Item / Bodyguards and the frame on the left; the portrait, class, points
    // and stat bars at the bottom left (their box, lines 304-464, ends at x 488) also left, so the points and bars stay
    // with the stat names; the black list panel (x 472-656 with its borders) on the right
    // Round 3: the bottom left box slides up from below the screen as the page opens (lines 393-478 mid slide), so it
    // goes left below line 400 too, except the button guide's pieces (x 360-630, lines 402-434: narrow letters and
    // icons) that stay centred; "2P" (x ~455) goes with Press Start on the right
    static constexpr float kEquipment[][7] = {
        {380, -1000, 2000, 50, 2, 0},   // the mode and 2P Press Start (lines 22-46)
        {-1000, 302, 482, 400, 1, 0},   // the bottom left box (from its top edge, line 304), its right border (x 472-488)
        {-1000, 400, 358, 2000, 1, 0},  // sliding in: its portrait, name, class and stat names (left of the guide)
        {358, 400, 482, 440, 1, 60},    // sliding in, across the guide's lines: its bars and backings (wide pieces)
        {358, 440, 482, 2000, 1, 0},    // sliding in, below the guide
        {470, 398, 490, 2000, 1, 0},    // sliding in: its right border (x 472-488, middle at line 438 mid slide: it
                                        // stayed in the middle, between the guide's X and Enter; 11-09 181126)
        {470, -1000, 2000, 400, 2, 0},  // the list panel
        {470, 440, 2000, 2000, 2, 0},   // the list panel's bottom border (x 472-656, lines 448-464), with it
        {-1000, -1000, 470, 400, 1, 0}, // the tab, the buttons, the frame's left panel
    };
    // its Item page: the tab, the ITEM heading, the five equipped items and the item grid on the left (x 32-380); the
    // stat bars, the item's picture, name and value on the right (x 400-624)
    static constexpr float kItem[][7] = {
        // split at 402 (was 390): XL's 8 x 5 grid (F1, src/game/xl_items.cpp) ends at x 390 and its cursor cell and
        // frame reach 395, whose right edge went with the right panel (user 2026-11-13); the right side starts at 408
        {402, -1000, 2000, 400, 2, 0},
        {-1000, -1000, 402, 400, 1, 0},
    };
    // Gate Captain's second review (notes\gc_menu_issues, round 2; from the 11-02 captures, console coordinates). Its
    // Weapon page: the tabs, the equipped weapon's picture, the stat bars and the four weapons on the left (the bars'
    // border is the picture frame's, so they go with it), the weapon's detail panel on the right
    static constexpr float kWeapon[][7] = {
        {-1000, -1000, 416, 228, 1, 0},
        // to x 406: the cursor's right edge on the third weapon (x 396-408, middle 402) went right with the detail
        // panel (user 2026-11-16, capture 220454); the panel's own left border (x 408-416) has its middle at 412
        {-1000, 228, 406, 400, 1, 0},
        {400, -1000, 2000, 414, 2, 0},
    };
    // its Bodyguards page: the tabs at the line on the left, the frame's panels at the edges, and the settings panel
    // (x 200-546, middle 373) in the screen's middle: squeezed toward x 161 (side 10 + 161, src/common/widescreen.cpp),
    // which puts its middle at the 16:9 screen's; its top left corner piece (middle 205, 80) goes with the panel
    static constexpr float kBodyguards[][7] = {
        {200, 79, 210, 81, 171, 0},
        {380, -1000, 2000, 50, 2, 0},
        {-1000, -1000, 380, 60, 1, 0},   // the EQUIPMENT tab, its closing strip included
        {-1000, -1000, 210, 100, 1, 0},
        {-1000, 220, 140, 228, 1, 120},
        {500, 220, 2000, 228, 2, 120},
        {200, 60, 2000, 400, 171, 0},
    };
    // XL's Bodyguards page (XL content on, src/game/xl_bg_page.cpp): its three boxes span x 128-636 (the rows, the
    // bottom left box, the members column), so the frame's panels' boxes come first and the page goes as one block
    // toward the 16:9 middle: its middle (x 382) squeezed toward x 134 (side 10 + 134: 134 + (382 - 134) * 3 / 4 =
    // 320). The box reaches past the right edge for the slide in from x 640
    static constexpr float kXlBodyguards[][7] = {
        {380, -1000, 2000, 50, 2, 0},
        {-1000, -1000, 380, 60, 1, 0},   // the EQUIPMENT tab, its closing strip included
        {-1000, -1000, 210, 100, 1, 0},  // the tabs at the line
        {-1000, 220, 140, 228, 1, 120},
        {500, 220, 2000, 228, 2, 120},
        {120, 88, 2000, 410, 144, 0},
    };
    // XL's BG equipment page (CHANGE EQUIPMENT on XL's Bodyguards page): the comparison bars (x 410-618 from line 52),
    // the headers and grid (x 84-418, the grid sliding in from the left, the headers from the right) and the detail
    // panel (x 412-620) as one block, its middle (x 352) squeezed toward x 224 (side 10 + 224: 224 + (352 - 224) * 3 /
    // 4 = 320); the frame's panels first (no piece of the page has its middle on their lines 220-228)
    static constexpr float kXlBgEquip[][7] = {
        {380, -1000, 2000, 50, 2, 0},
        {-1000, -1000, 380, 60, 1, 0},
        {-1000, -1000, 210, 100, 1, 0},
        {-1000, 220, 140, 228, 1, 120},
        {500, 220, 2000, 228, 2, 120},
        {-1000, 50, 2000, 410, 234, 0},
    };
    // Conditions (capture 11-11 202442, console coordinates): only its tab (CONDITIONS, x 40-224, lines 16-56), the
    // mode and 2P band and the frame's panels move. The commanders' names (x 104-232 and 408-536, lines 60-84), their
    // rules (lines 84-88) and the lines from them down to the map (x 244-395, lines 85-278) stay together in the middle,
    // as do VICTORY / DEFEAT and their texts (lines 296-456): kPage's tab box (to line 76) took the left name to the
    // edge, apart from its rule and line
    static constexpr float kConditions[][7] = {
        {380, -1000, 2000, 50, 2, 0},     // the mode and 2P Press Start (lines 22-46)
        {-1000, -1000, 370, 58, 1, 0},    // the tab
        {-1000, 220, 140, 228, 1, 120},   // the frame's left panel
        {500, 220, 2000, 228, 2, 120},    // the frame's right panel
    };
    // Unit Info: the two side lists (their names and borders with the shaded backings, x 0-160 and 480-640) at the edges
    static constexpr float kUnitInfo[][7] = {
        {-1000, -1000, 370, 76, 1, 0},   // the tab and its bottom edge (lines 66-74; a dot of it stayed in the middle)
        {380, -1000, 2000, 50, 2, 0},
        {-1000, 60, 160, 354, 1, 0},
        {480, 60, 2000, 354, 2, 0},
    };
    // Personal (the pause menu's): the right column (WEAPON / ITEM / BODYGUARDS, x 470 on) at the right edge with its
    // backing, the portrait and bars at the bottom left; the middle detail panel stays
    static constexpr float kPersonal[][7] = {
        {-1000, 302, 482, 400, 1, 0},   // from line 302: the detail panel's bottom edge (x 48-472, lines 296-304,
                                         // middle 300) stays with the panel (11-09 capture 174508: it stuck out left)
        // the bottom left box slides up from below the screen as the page opens and down as it closes (the 11-08
        // captures: its backing at lines 363-491 mid slide): left below line 400 too, except the button guide's band,
        // icons and letters (lines 402-434, none taller than 32), which stay centred
        {-1000, 398, 2000, 438, 0, 0, 32},
        {-1000, 398, 488, 2000, 1, 0},
        {470, -1000, 2000, 400, 2, 0},
        {470, 440, 2000, 2000, 2, 0},   // the right column's bottom border (x 472-656, lines 448-464), with it (11-09 180544)
        {-1000, -1000, 370, 60, 1, 0},
        {-1000, 220, 140, 228, 1, 120},
    };
    // the results' battle record (capture 11-11 201433, console coordinates): the frame is two full width strips (top
    // lines 0-64, bottom 384-448) with the corners at their ends: left unsqueezed (side 3, nothing shifted) they span the
    // 16:9 width, the corners at its corners (the strips' art a third wider). The allied list (names x 12-100, bars
    // 0-112, stars to 104, rows from line 74) on the left, the enemy list (from x 528, from line 96) and FREE MODE (x
    // 448-616, lines 22-34) on the right. The force names (Yellow Turbans x 116-279, Han Forces 419-564, lines 64-76),
    // the title, the morale bar, the map, the timer and the button guide stay centred
    static constexpr float kRecord[][7] = {
        {-1000, -1000, 2000, 2000, 3, 600, 0},   // the frame's two strips (640 wide; nothing else that wide is 2D here)
        {440, -1000, 2000, 50, 2, 0},            // FREE MODE
        {520, 80, 2000, 398, 2, 0},              // the enemy list
        {-1000, 78, 114, 398, 1, 0},             // the allied list
    };
    // the menu's message boxes ("Please reconnect the controller...", "Player 2 has joined the battle.") span the screen
    // (x 48-592, lines 184-296 or lower with more choices), across every box below: their frames and text are the only
    // pieces at depth 0 between lines 100 and 440 (the menu's are at 0.0005 and deeper; "FREE MODE" at depth 0 is at
    // lines 22-34), so a box ahead of the layout keeps those in the middle and the menu stays at the edges (11-09
    // captures: their left halves had gone to the left edge with the menu choices)
    constexpr bool pad_gone = true;
    const float(*boxes)[7] = kMain;
    uint32_t n = uint32_t(sizeof(kMain) / sizeof(kMain[0]));
    if (g_record) {
        boxes = kRecord;
        n = 4;
    } else if (g_equipment && g_equipment_sub == 0) {
        boxes = kEquipment;
        n = 9;
    } else if (g_equipment && g_equipment_sub == 1) {
        boxes = kWeapon;
        n = 3;
    } else if (g_equipment && g_equipment_sub == 2) {
        boxes = kItem;
        n = 2;
    } else if (g_equipment && g_equipment_sub == 3) {
        boxes = kBodyguards;
        n = 7;
    } else if (g_equipment && g_equipment_sub == 4) {
        boxes = XlBgEquipOpen() ? kXlBgEquip : kXlBodyguards;   // XL's BG equipment page over XL's Bodyguards page
        n = 6;
    } else if (g_page && g_page_kind == 1) {
        boxes = kUnitInfo;
        n = 4;
    } else if (g_page && g_page_kind == 2) {
        boxes = kPersonal;
        n = 7;
    } else if (g_page && g_page_kind == 3) {
        boxes = kConditions;
        n = 4;
    } else if (g_page) {
        boxes = kPage;
        n = 4;
    }
    static const void* s_last = nullptr;   // the layout in use, logged when it changes (16:9 menu checks)
    if (boxes != s_last) {
        s_last = boxes;
        LOGI("16:9 menu layout: %s", boxes == kMain ? "menu" : boxes == kPage ? "page" : boxes == kEquipment ? "Equipment"
             : boxes == kWeapon ? "Weapon" : boxes == kItem ? "Item" : boxes == kBodyguards ? "Bodyguards"
             : boxes == kXlBodyguards ? "XL Bodyguards" : boxes == kXlBgEquip ? "XL BG equipment"
             : boxes == kUnitInfo ? "Unit Info" : boxes == kRecord ? "results record"
             : boxes == kConditions ? "Conditions" : "Personal");
    }
    // first in every layout: the pieces the game parks off the console's screen (x 640 on, lines 448 on: unused
    // labels, bars and boxes) are inside the 16:9 screen's extra width and lines 448-480, a scrap at the bottom right
    // (Personal, 11-08); to the right side they go past its edge
    static constexpr float kParked[7] = {600, 440, 1e9f, 1e9f, 2, 0, 0};
    for (int k = 0; k < 7; k++) st.rhw_sides[0][k] = kParked[k];
    st.rhw_sides[0][7] = 0;
    uint32_t first = 1;
    if (pad_gone) {   // the box's frame and text at depth 0 (below 0.0001) stay in the middle
        // the box sits lower with more menu choices (2P QUIT: lines 304-416), so lines 100-440: below "FREE MODE"
        static constexpr float kPadBox[8] = {40, 100, 600, 440, 0, 0, 0, 0.0004f};   // "joined": 0.0002
        for (int k = 0; k < 8; k++) st.rhw_sides[1][k] = kPadBox[k];
        first = 2;
    }
    // the button guide (lines 402-434: its band, icons and letters, at depth 0.0005; the menu's own pieces at 0.0039
    // and deeper) stays centred whole in every layout, ahead of the boxes, which can then take the pieces sliding past
    // it (a box's border crossing the guide's lines as it slides in)
    static constexpr float kGuide[8] = {-1000, 398, 2000, 438, 0, 0, 32, 0.001f};
    for (int k = 0; k < 8; k++) st.rhw_sides[first][k] = kGuide[k];
    first++;
    uint32_t used = first;
    for (uint32_t i = 0; i < n && used < st.rhw_sides.size(); i++, used++) {
        for (int k = 0; k < 7; k++) st.rhw_sides[used][k] = boxes[i][k];
        st.rhw_sides[used][7] = 0;
    }
    for (uint32_t i = 0; i < used; i++) {
        auto& b = st.rhw_sides[i];
        if (b[4] > 9.5f) b[4] = 10 + dw3::MenuPanel(b[4] - 10);
        if (!g_menu_tall || !g_menu_mod) continue;
        // the code mod moves the corners themselves, cut to 1/16: one on a box's border is still in
        constexpr float kSlack = 0.1f;
        b[1] = b[1] * dw3::kMenuTall - kSlack, b[3] = b[3] * dw3::kMenuTall + kSlack;
        if (b[6] > 0) b[6] = b[6] * dw3::kMenuTall + kSlack;
    }
    st.rhw_side_count = used;
    st.rhw_copy_lo = st.rhw_copy_hi = 0;
    st.rhw_tag_vertices = 0;
    st.rhw_shift = st.rhw_shift2 = st.rhw_shift_above = st.rhw_shift2_above = 0;
}

}  // namespace

// [[hook]] at the entry of the menu loop (0x30B70) of the preparation screen and the pause menu: open
void Dw3MenuOpen(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_menu++;
}

// Movie subtitles: the game draws them at lines 372-420 of its 480 (the movie picture is the whole 640 x 480). The
// real Xbox's output (the user's capture of the Wu Zhang Plains movie, 11-11) shows them lower, near the bottom (about
// 84-92% of the picture). While a movie plays (its subtitle object [0x453B00] lives from 0x9A365 to 0x98D52) the 2D
// below line 300 nearer than the movie (the subtitles at depth 0.99985; the movie's picture is at 1) moves down 28
// lines, to 400-448. The widescreen extension treats the frame as before (outside battles, centred)
void MovieSubtitles() {
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    auto& st = d3d::State();
    st.rhw_max_z = 0.9999f;
    st.rhw_converted = false;
    st.rhw_split_y = 1e30f;
    st.rhw_side_count = 0;
    st.rhw_copy_lo = st.rhw_copy_hi = 0;
    st.rhw_tag_vertices = 0;
    st.rhw_pivot_y = 300;
    st.rhw_shift_above = 0;
    st.rhw_shift = 28;
    st.rhw_shift2 = st.rhw_shift2_above = 0;
}

// a page opening or closing lays out its own draws from now, not from the end of the frame: the page's first frames
// were laid out as the menu (VICTORY / DEFEAT, the tab and the names jumping to the edges for a moment, 11-11 202442)
void LayoutNow() {
    if ((g_menu > 0 || g_record) && dw3::HudEdges() && app::Get().aspect == 3) MenuHud();
}

// [[hook]] at 0x29EB1, inside Conditions' entry (0x29EB0, whose first instruction has Dw3MenuPage): its own layout
void Dw3MenuConditions(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = true;
    g_page_kind = 3;
    LayoutNow();
}

// [[hook]] at the entry of the results' battle record loop (0xB3750) / after it returns (0xB3B98): its layout
void Dw3RecordOpen(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_record = true;
}
void Dw3RecordClose(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_record = false;
}

// [[hook]] where the menu loop's calls return (0x30E25, 0x30E70): closed
void Dw3MenuClose(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (g_menu > 0) g_menu--;
    g_page = false;
    g_page_kind = 0;
    g_equipment = false;
    g_equipment_sub = 0;
}

// [[hook]] at the entry of each page the menu loop opens (0x29EB0, 0x23350, 0x200A0, 0x24010, 0x25A80,
// 0x303D0, 0x30060, 0x30290): a page is open
void Dw3MenuPage(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = true;
    LayoutNow();
}

// [[hook]] at 0x30C83, after the menu loop's slide out for a page (0x30830(menu, 1); the page's choice in esi, as its
// dispatch 0x30C86 reads it): the page's layout from here. The menu's pieces slide out under the menu's own layout (a
// page's boxes split them mid slide: Gate Captain's round 3, "the text boxes jut out"); the page's own pieces slide in
// inside the page's call. Once the page call returns (0x30D1C) the menu's layout comes back before the menu slides in
// (0x30D22; under a page's boxes its title box and Time Remaining split: "Y | ellow Turbans", "89' | 59'76").
void Dw3MenuPageStart(X86Context& ctx, uint8_t* base) {
    (void)base;
    switch (ctx.esi) {
    case 0: g_page = true, g_equipment = true, g_equipment_sub = 0; break;   // Equipment
    case 2: g_page = true, g_page_kind = 1; break;                           // Unit Info
    case 6: g_page = true, g_page_kind = 2; break;                           // Personal
    case 1: g_page = true, g_page_kind = 3; break;                           // Conditions
    case 3: case 4: case 7: case 8: g_page = true; break;                    // the other pages
    default: break;                                                          // 5, 9: not pages
    }
    LayoutNow();
}

// [[hook]]s at Unit Info's (0x23350, choice 2; 0x29EB0 is Conditions', choice 1: the two were swapped before 11-08)
// and Personal's (0x24010) entries: a page with its own layout
void Dw3MenuUnitInfo(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = true;
    g_page_kind = 1;
}
void Dw3MenuPersonal(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = true;
    g_page_kind = 2;
}

// [[hook]] after the menu loop's fade out of a page (0x30D27): back to the menu
void Dw3MenuPageDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = false;
    g_page_kind = 0;
    g_equipment = false;
    g_equipment_sub = 0;
    LayoutNow();
}

// [[hook]] at the Equipment page's entry (0x23C10): a page, laid out as kEquipment
void Dw3MenuEquipment(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_page = true;
    g_equipment = true;
    g_equipment_sub = 0;
    LayoutNow();
}

bool XlBgPageOn();   // src/game/xl_bg_page.cpp: XL's Bodyguards page replaces the Xbox's

// [[hook]] at the Equipment page's sub-pages: Weapon (0x1EAE0), Item (0x26A20), Bodyguards (0x21EA0)
void Dw3MenuWeapon(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_equipment_sub = 1;
}
void Dw3MenuItem(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_equipment_sub = 2;
}
void Dw3MenuBodyguards(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_equipment_sub = XlBgPageOn() ? 4 : 3;   // 4: XL's page in its place (kXlBodyguards)
}


// [[hook]] where the Equipment page's sub-page calls return (0x23D57): back to its buttons
void Dw3MenuEquipmentBack(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_equipment_sub = 0;
}

// [[hook]] before the layout table is read (0x706A8 and 0x717E9 set a camera from it): the full height layouts
void Dw3TallerTable(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 6; k++) ::kernel::W32(kLayouts + uint32_t(i * 24 + k * 4), uint32_t(kTall[i][k]));
}

// [[hook]] after the camera init stores its default half height 224 (0xE1F6A, camera in esi)
void Dw3TallerCameraInit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::R32(ctx.esi + 0xD8) == 224) ::kernel::W32(ctx.esi + 0xD8, 240);
}

// [[hook]] on a call to D3DDevice_SetViewport: the D3DVIEWPORT8 it gets (x, y, width, height) is at [esp]
void Dw3TallerViewport(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t vp = ::kernel::R32(ctx.esp);
    uint32_t y = ::kernel::R32(vp + 4), h = ::kernel::R32(vp + 12);
    if (h == 448 && y == 16) {
        ::kernel::W32(vp + 4, 0);
        ::kernel::W32(vp + 12, 480);
    } else if (h == 224 && (y == 16 || y == 240)) {
        ::kernel::W32(vp + 4, y == 16 ? 0 : 240);
        ::kernel::W32(vp + 12, 240);
    }
}

// [[hook]] on the battle render loop's per camera SetViewport (0x70D6F): as above, and this frame is a battle frame
// (the title and menus set the same 448 line viewport elsewhere, so only this call marks one)
void Dw3TallerBattleViewport(X86Context& ctx, uint8_t* base) {
    uint32_t h = ::kernel::R32(::kernel::R32(ctx.esp) + 12);
    Hud(true, h == 448);
    dw3::SoftResetInBattle();
    g_battle_frame = true;
    Dw3TallerViewport(ctx, base);
}

// [[hook]] at 0x55B30, a 2D piece about to be drawn: its corners' count at 0x3B8368, the corners at 0x3B8420 (8 bytes
// each: x, y in 1/16 pixels). Outside battle frames it is marked to go from the console's 448 lines to the whole 480
void Dw3MenuPiece(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (g_menu_height == dw3::kMenusOriginal || g_menu_mod || g_battle_frame || ::kernel::R32(0x453B00) != 0) return;
    constexpr uint32_t kCorners = 0x3B8422;
    const int32_t count = int32_t(::kernel::R32(0x3B8368));
    if (count <= 0 || count > 64) return;
    auto line = [](int32_t i) { return int32_t(int16_t(::kernel::R16(kCorners + 8 * uint32_t(i)))); };
    int32_t top = 0x7FFF, bottom = -0x8000;
    for (int32_t i = 0; i < count; i++) top = std::min(top, line(i)), bottom = std::max(bottom, line(i));
    // fills the height already (a fade, a movie's picture; not a small piece sliding past the last line), or a copy of
    // the whole picture (lines 16 to 464)
    if ((top <= 16 && std::abs(bottom - 480 * 16) <= 16) || (top == 16 * 16 && bottom == 464 * 16)) return;
    MenuMark(MenusWider() ? dw3::kMenuTall : -dw3::kMenuTall);
}

// [[hook]] at 0x5635B, after its only call: the piece is drawn, what comes next is as the console's
void Dw3MenuPieceDone(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (std::abs(d3d::State().rhw_zoom_x) == dw3::kMenuTall) MenuMark(1);
}

// [[hook]] on a call to D3DDevice_SetScreenSpaceOffset(x, y): y is at [esp + 4]
void Dw3TallerOffset(X86Context& ctx, uint8_t* base) {
    (void)base;
    float y;
    uint32_t bits = ::kernel::R32(ctx.esp + 4);
    std::memcpy(&y, &bits, 4);
    if (y == 16.0f) ::kernel::W32(ctx.esp + 4, 0);
}

// Weapon swing trails: the game projects the trail's strip itself (0x85380, 17 x 2 points, a screen space strip drawn at
// 0x856AF): x = (1 + x / w) * 320, y = (1 - y / w) * H / 2 + the camera's top line (0xE0BF0), H a constant, 448 for
// the 1P view and 224 for a 2P half, not the camera's height. With the taller view's 480 / 240 the trail sat
// (1 - y / w) * 16 lines (8 in 2P) above the blade: 16 at the middle, 32 at the bottom, in 4:3 and 16:9 alike. [[hook]] at
// 0x854A1, where H is at [esp + 0x20]: the taller view's height (the layouts in kTall)
void Dw3TallerTrail(X86Context& ctx, uint8_t* base) {
    (void)base;
    float h;
    uint32_t bits = ::kernel::R32(ctx.esp + 0x20);
    std::memcpy(&h, &bits, 4);
    if (h == 448.0f) h = 480.0f;
    else if (h == 224.0f) h = 240.0f;
    else return;
    std::memcpy(&bits, &h, 4);
    ::kernel::W32(ctx.esp + 0x20, bits);
}

// [[hook]] on a call to D3DDevice_Swap: the frame is done, the HUD adjustment waits for the next battle view
void Dw3TallerSwap(X86Context& ctx, uint8_t* base) {
    (void)base;
    MenuHeightFrame();
    Hud(false);
    if ((g_menu > 0 || g_record) && dw3::HudEdges() && app::Get().aspect == 3) MenuHud();
    else if (g_menu == 0 && !g_record && ::kernel::R32(0x453B00) != 0) MovieSubtitles();
    dw3::SoftResetFrame(ctx);
    dw3::CodeModsFrame(ctx);
    dw3::MusicLayersFrame();
    dw3::MusicVolumeFrame();
    dw3::ButtonIconsFrame(ctx);
    dw3::LanguageRowFrame();
    dw3::VocalsRowFrame();
    dw3::JpNamesFrame(ctx);
    dw3::XlKanjiFrame(ctx);
}

// Cutscene letterbox: two black PS2 style rectangles the engine builds at 0x66A60 in two buffers (0x3D0AF0 and
// 0x3D0C00, 0x110 apart): the top bar (640 x 48, colour bytes at +0, alpha +3) and the subtitle band (640 x 80 at line
// 368, colour at +0x80, alpha +0x83). [[hook]] at the entry of their draw (0x66B20): the top bar goes, the band behind
// the subtitles goes too (only the subtitles stay), so the taller picture shows in cutscenes.
void Dw3CutsceneBars(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    for (uint32_t b = 0x3D0AF0; b < 0x3D0D10; b += 0x110) {
        auto* top = static_cast<uint8_t*>(::kernel::HostPtr(b));
        auto* band = static_cast<uint8_t*>(::kernel::HostPtr(b + 0x80));
        top[3] = 0;
        if (band[3] == 0x80) band[3] = 0;
    }
    // a cutscene's subtitles stay centred with the widescreen HUD at the edges (they lie in the lower panels' boxes)
    std::lock_guard<std::recursive_mutex> lock(d3d::Lock());
    d3d::State().rhw_side_count = 0;
}

// 16:9 widescreen (aspect "16:9-wide"): [[hook]] where the battle camera pushes its aspect for the projection (0xE2151,
// eax; its vertical view was already worked out from the 4:3 aspect at 0xE215D): 4/3 wider, so the view widens
// sideways and keeps its height (src/common/widescreen.cpp keeps the 2D 4:3)
void Dw3WideAspect(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (app::Get().aspect != 3) return;
    float a;
    std::memcpy(&a, &ctx.eax, 4);
    a *= 4.0f / 3.0f;
    std::memcpy(&ctx.eax, &a, 4);
}

// the same for the projection the vertex shaders draw with (characters, terrain, buildings), built at 0x81220 from the
// shader camera (vertical view +0x24, aspect +0x30): [[hook]] at 0x81234, where the aspect is pushed from edx
void Dw3WideAspectShaders(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (app::Get().aspect != 3) return;
    float a;
    std::memcpy(&a, &ctx.edx, 4);
    a *= 4.0f / 3.0f;
    std::memcpy(&ctx.edx, &a, 4);
}

// the same for the view the terrain is culled against (0xCCF20 builds its corners from the camera's horizontal field of
// view): [[hook]] at 0xCCF64, where its half width at the far distance (tan(fov / 2) * far) is in [ebp - 4]
void Dw3WideCulling(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (app::Get().aspect != 3) return;
    float w;
    uint32_t bits = ::kernel::R32(ctx.ebp - 4);
    std::memcpy(&w, &bits, 4);
    w *= 4.0f / 3.0f;
    std::memcpy(&bits, &w, 4);
    ::kernel::W32(ctx.ebp - 4, bits);
}

// the scene engine of Opening Edit (Options) and the attract opening: its camera setup (0x11CED0) pushes an aspect of
// 1.5 with its near and far planes (1 and 20000) for a right handed projection, while it draws the whole 640 x 480
// frame; it is given the screen's aspect instead, 16:9 for the widescreen view, else 4:3
static float SceneAspect() { return app::Get().aspect == 3 ? 16.0f / 9.0f : 4.0f / 3.0f; }

// [[hook]] at 0x11CEDB, right after that push: the aspect at [esp]
void Dw3WideSceneAspect(X86Context& ctx, uint8_t* base) {
    (void)base;
    float a = SceneAspect();
    uint32_t bits;
    std::memcpy(&bits, &a, 4);
    ::kernel::W32(ctx.esp, bits);
}

// and live: the camera keeps the aspect it was set up with, so a switch between 4:3 and 16:9 during the scene showed the
// old shape. [[hook]] at its two SetTransform(PROJECTION, matrix) calls (the matrix at [esp + 4]): 0x11CDCD, a copy of
// the camera's, and 0x11D014, each frame, the camera's own (camera + 0x80, which its shaders use too). The horizontal
// scale becomes the vertical one over the aspect now, the same each time, so the camera keeps no drift
void Dw3SceneProjection(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t m = ::kernel::R32(ctx.esp + 4);
    float y, x;
    uint32_t bits = ::kernel::R32(m + 20);  // [1][1]
    std::memcpy(&y, &bits, 4);
    if (!(y > 0.0f)) return;
    x = y / SceneAspect();
    std::memcpy(&bits, &x, 4);
    ::kernel::W32(m, bits);  // [0][0]
}

// [[hook]] at 0x7E694, a pickup's message over a character ("Attack" "x2", "Life Recov." "+ 50"; 0x7E2B0): its four
// pieces' corners are laid out around the character's place on the screen (x at 0x222C08 on, 16 bytes a corner, two
// corners a piece). In 16:9 each piece is squeezed toward its own left edge like a name (rhw_tag_vertices), which left
// gaps between them, so the left edges come closer to the middle by as much; the widths stay
void Dw3PickupText(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (app::Get().aspect != 3) return;
    for (uint32_t piece = 0; piece < 4; piece++) {
        const uint32_t at = 0x222C08 + piece * 32;
        const uint32_t bits[2] = {::kernel::R32(at), ::kernel::R32(at + 16)};
        float x[2];
        std::memcpy(x, bits, sizeof x);
        const float left = std::floor(x[0] * 0.75f), right = left + (x[1] - x[0]);   // whole pixels, as the game cuts them
        uint32_t out[2];
        std::memcpy(&out[0], &left, 4);
        std::memcpy(&out[1], &right, 4);
        ::kernel::W32(at, out[0]);
        ::kernel::W32(at + 16, out[1]);
    }
}
