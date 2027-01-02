// The mouse in the menus: pointing at an option moves the game's own cursor to it (the left click then confirms it as
// the A button, the SDK's menu keys). Each hook runs just before a menu reads its buttons and acts only when the mouse
// has moved since, so the keys, the wheel and a controller move the cursor as ever while the mouse rests. Player 1's
// menus only: the keyboard and mouse are controller 1. Nothing here runs in a battle (input::MenuPointer).
#include "game/menu_mouse.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "app/app.h"
#include "common/settings_ui.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {

bool& XlMode();   // src/game/xl_mode.cpp
bool& GuardPlayers();   // src/game/guard_players.cpp: three and four players on
bool RankPageTurn(X86Context& ctx);   // src/game/xl_rank_pages.cpp

namespace {

using ::kernel::R32;
using ::kernel::W32;

float MenuX(MenuPlace place, float x) {
    if (app::Get().aspect != 3 || place == kMenuPicture) return x;
    // the x the 2D is squeezed toward
    float to = place == kMenuLeft ? 0.0f : place == kMenuRight ? 640.0f : !HudEdges() ? 320.0f : place == kMenuBgPage ? 134.0f
               : place == kMenuBgEquip ? 224.0f : place == kMenuGuards ? 161.0f : 320.0f;
    if (to != 0 && to != 320 && to != 640) to = MenuPanel(to);
    return to + (x - to) / (0.75f * MenuWide());
}

// the pointer in the menus' own lines
bool Pointer(input::Pointer& p, bool resting = false) {
    if (!input::MenuPointer(p, resting)) return false;
    p.y = MenuLine(p.y);
    return true;
}

void Sound(X86Context& ctx, uint32_t n) { ::kernel::CallGuest(ctx, 0x19410, {n, 0x7F}); }

// a hook at a function's entry leaves its register arguments as they were
struct Keep {
    X86Context& ctx;
    uint32_t eax, ecx, edx;
    explicit Keep(X86Context& c) : ctx(c), eax(c.eax), ecx(c.ecx), edx(c.edx) {}
    ~Keep() { ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx; }
};

// the Options' screens' rows: descriptors at 0x242F90 (count, the rows' bar sprites), sprites at 0x23DB00 (+8 width,
// +0xC height, +0x10 x, +0x14 y)
int OptionsRow(uint32_t screen, float x, float y) {
    uint32_t desc = 0x242F90 + screen * 0x18C;
    int rows = int(R32(desc));
    if (rows > 7) return -1;
    for (int i = 0; i < rows; i++) {
        uint32_t s = 0x23DB00 + R32(desc + 4 + 4 * uint32_t(i)) * 36;
        int w = int(R32(s + 8)), h = int(R32(s + 0xC)), left = int(R32(s + 0x10)), top = int(R32(s + 0x14));
        if (screen == 2) OptionsPcRow(i, top);
        if (x >= float(left) && x < float(left + w) && y >= float(top) && y < float(top + h)) return i;
    }
    return -1;
}

// what lies under the pointer beside a row's label: one of its values (an orb or its word, a place on a volume's bar),
// or an arrow. The item table 0x2454F0 has 16 bytes a row (its left / right function first), a descriptor at +0x20 0x34
// a row: the orbs' count, 4 words' sprites, the orbs' places (their top left corners, 32 x 32)
struct Orb {
    int row = -1, value = -1, dir = 0;   // value -1: a step, dir 0 left, 1 right
};
constexpr uint32_t kItems = 0x2454F0;
uint32_t Item(uint32_t screen, uint32_t row) { return kItems + 16 * (screen * 7 + row); }

Orb OptionsOrb(uint32_t screen, float x, float y) {
    uint32_t desc = 0x242F90 + screen * 0x18C;
    uint32_t rows = R32(desc);
    if (rows > 7) return {};
    for (uint32_t r = 0; r < rows; r++) {
        if (!R32(Item(screen, r))) continue;
        const int row = int(r);
        uint32_t d = desc + 0x20 + 0x34 * r;
        auto ring = [&](uint32_t k, int axis) { return float(int(R32(d + 0x14 + 8 * k + 4 * uint32_t(axis)))); };
        auto arrows = [&](float left, float right, float top, float h, bool word) {
            if (y < top || y >= top + h) return Orb{};
            if (x >= left - 8 && x < left + 32) return Orb{row, -1, 0};
            if (x >= (word ? left + 32 : right - 16) && x < right + 24) return Orb{row, -1, 1};
            return Orb{};
        };
        Orb o;
        if (screen == 2 && r == 0) {   // DIFFICULTY: the words over their orbs, high and low in turn
            int ox[6], oy[6], n = OptionsDifficulty(ox, oy);
            const bool xbox = n == 0;
            if (xbox) {
                n = int(std::min<uint32_t>(R32(d), 4));
                for (int k = 0; k < n; k++) ox[k] = int(ring(uint32_t(k), 0)) + 16, oy[k] = int(ring(uint32_t(k), 1)) + 16;
            }
            float best = 1e9f;
            for (int k = 0; k < n; k++) {
                float dx = std::abs(x - float(ox[k])), dy = y - float(oy[k]);
                const bool orb = dx < 20 && std::abs(dy) < 20;
                const bool word = dy >= -46 && dy < -18 && dx < (k == 5 ? 64 : 42);
                if ((orb || word) && dx + (orb ? 0 : 20) < best) best = dx + (orb ? 0 : 20), o = {row, k, 0};
            }
        } else if (OptionsArrows(screen, r)) {   // LANGUAGE, VOCALS: arrow, word, arrow
            o = arrows(244, 420, float(int(R32(0x23DB00 + R32(desc + 4 + 4 * r) * 36 + 0x14))), 40, true);
        } else if (screen == 4 && (r == 1 || r == 2)) {   // the volumes: 0-15 from the first place to the second
            float x0 = ring(0, 0), x1 = ring(1, 0), top = ring(0, 1);
            if (y >= top && y < top + 30 && x >= x0 - 8 && x < x1 + 24 && x1 > x0)
                o = {row, std::clamp(int(std::lround((x - 8 - x0) * 15 / (x1 - x0))), 0, 15), 0};
        } else if (screen == 4 && r == 3) {   // the sound test's arrows
            o = arrows(210, 582, 238, 32, false);
        } else if (screen == 9 && r == 1) {
            o = arrows(268, 488, 180, 36, false);
        } else {
            for (uint32_t k = 0, n = std::min<uint32_t>(R32(d), 4); k < n; k++) {   // an orb, its word right of it
                float left = ring(k, 0) - 6, right = k + 1 < n ? ring(k + 1, 0) - 6 : left + 156;
                if (x >= left && x < right && y >= ring(k, 1) - 4 && y < ring(k, 1) + 36) o = {row, int(k), 0};
            }
        }
        if (o.row >= 0) return o;
    }
    return {};
}

int g_value = -1;   // the value a click sets, taken by the Options' left / right (OptionsValue)

// the row's own left / right function (screen, row, direction): once for an arrow; for a value the function is told it
// (OptionsValue) or, without that, asked again until the row has it (0x9C6B0 the row's value)
void OptionsSet(X86Context& ctx, uint32_t screen, const Orb& o) {
    const uint32_t row = uint32_t(o.row), change = R32(Item(screen, row));
    if (o.value < 0) {
        ::kernel::CallGuest(ctx, change, {screen, row, uint32_t(o.dir)});
        return;
    }
    auto now = [&] { return int(::kernel::CallGuest(ctx, 0x9C6B0, {screen, row, 0xFFFFFFFFu})); };
    for (int n = now(), steps = 0; n != o.value && steps < 16; steps++) {
        g_value = o.value;
        ::kernel::CallGuest(ctx, change, {screen, row, o.value > n ? 1u : 0u});
        g_value = -1;
        const int to = now();
        if (to == n) break;
        n = to;
    }
}

// an Options screen's rows and values under the mouse, its cursor at a guest address
void OptionsMouse(X86Context& ctx, MenuHover& hover, uint32_t screen, uint32_t cursor) {
    float x, y;
    bool clicked = false;
    if (hover.Moved(kMenuCentred, x, y)) {
        int at = OptionsRow(screen, x, y);
        if (at < 0) at = OptionsOrb(screen, x, y).row;
        if (at >= 0 && int(R32(cursor)) != at) {
            W32(cursor, uint32_t(at));
            Sound(ctx, 1);
        }
    }
    if (!hover.At(kMenuCentred, x, y, clicked)) return;
    const Orb o = OptionsOrb(screen, x, y);
    if (o.row < 0) return;
    input::MenuClickTaken();
    if (!clicked) return;
    W32(cursor, uint32_t(o.row));
    OptionsSet(ctx, screen, o);
}

// a grid of cells under the pointer: which, else -1
int Cell(float x, float y, float x0, float y0, float w, float h, int columns, int rows) {
    if (x < x0 || y < y0) return -1;
    int c = int((x - x0) / w), r = int((y - y0) / h);
    return c < columns && r < rows ? r * columns + c : -1;
}

// the preparation screen's Equipment pages (their left half at the screen's left with the HUD at its edges), player 1's
bool EquipmentMoved(MenuHover& hover, uint32_t player, float& x, float& y) {
    return R32(0x3A5CEC + 4 * player) == 0 && hover.Moved(HudEdges() ? kMenuLeft : kMenuCentred, x, y);
}

// the weapon lists' cells (All Weapons and the Database: 5 columns, 6 rows), the empty ones (-1) no choice
bool WeaponList(X86Context& ctx, float x, float y) {
    int at = Cell(x, y, 96, 160, 60, 40, 5, 6);
    if (at < 0 || uint32_t(at) == ctx.esi || int(R32(0x2BFD70 + 4 * uint32_t(at))) < 0) return false;
    Keep keep(ctx);
    Sound(ctx, 1);
    ::kernel::CallGuest(ctx, 0x24B00, {uint32_t(at)});
    ctx.esi = uint32_t(at);
    return true;
}

}  // namespace

bool OptionsValue(uint32_t& value) {
    if (g_value < 0) return false;
    value = uint32_t(g_value);
    return true;
}

bool MenuHover::At(MenuPlace place, float& x, float& y, bool& clicked) {
    using namespace std::chrono;
    uint64_t now = uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    const bool first = now - seen > 300;
    seen = now;
    input::Pointer p;
    const bool over = Pointer(p, true);
    clicked = over && !first && p.clicks != clicks;
    clicks = p.clicks;
    if (!over) return false;
    x = MenuX(place, p.x);
    y = p.y;
    return true;
}

bool MenuHover::Moved(MenuPlace place, float& x, float& y) {
    input::Pointer p;
    if (!Pointer(p) || p.moves == moves) return false;
    moves = p.moves;
    x = MenuX(place, p.x);
    y = p.y;
    return true;
}

int MenuHover::Row(MenuPlace place, float x0, float x1, float y, float step, float h, int rows) {
    float px, py;
    if (!Moved(place, px, py) || px < x0 || px >= x1 || py < y) return -1;
    int r = int((py - y) / step);
    return r < rows && py - y - float(r) * step < h ? r : -1;
}

}  // namespace dw3

using namespace dw3;

// [[hook]] at 0x30570, the pause menu's and the preparation screen's input (eax: player 1's cursor, [esp+0xC]: who has
// chosen already, a bit each): rows at x 0-168, from y 136, 36 apart, the last (Begin / Resume) at 352
void Dw3MousePause(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!hover.Moved(HudEdges() ? kMenuLeft : kMenuCentred, x, y) || x >= 176) return;
    if (R32(0x3A5CEC) != 0 || (R32(R32(ctx.esp + 0xC)) & 1)) return;
    int rows = int(R32(0x36DD78)), at = -1;
    if (y >= 352 && y < 376) at = rows - 1;
    else if (y >= 136 && y < 352 && int(y - 136) % 36 < 24) at = int(y - 136) / 36;
    if (at < 0 || at >= rows || (at == rows - 1 && y < 352)) return;
    Keep keep(ctx);
    if (int(R32(keep.eax)) == at) return;
    W32(keep.eax, uint32_t(at));
    Sound(ctx, 1);
}

// [[hook]] at 0xA86A0, the Options list's input: two columns, the Xbox's 4 rows 56 apart (and the bodyguard editor's
// under the right one), or XL's 5 rows 42 apart
void Dw3MouseOptList(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!hover.Moved(kMenuCentred, x, y) || y < 122) return;
    int col = x < 272 ? 0 : x >= 368 ? 1 : -1;
    if (col < 0) return;
    int rows = OptionsListRows(), per = rows == 10 ? 5 : 4, step = rows == 10 ? 42 : 56;
    int r = int(y - 122) / step;
    if (int(y - 122) % step >= 40) return;
    int at = r < per ? col * per + r : (rows == 9 && col == 1 && r == 4) ? 8 : -1;
    uint32_t cursor = R32(0x454120) + 0xD8;
    if (at < 0 || int(R32(cursor)) == at) return;
    Keep keep(ctx);
    W32(cursor, uint32_t(at));
    Sound(ctx, 1);
}

// [[hook]] at 0xA8950, the input of the Options' screens with rows (Settings, Sound and the rest)
void Dw3MouseOptRows(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    uint32_t m = R32(0x454120);
    Keep keep(ctx);
    OptionsMouse(ctx, hover, R32(m + 0xD0), m + 0xD8);
}

// [[hook]] at 0x9FCB0, the Controller page's input (eax: the controller), its screen and cursor its own; 0xB, 0xD and
// 0xF are its button lists
void Dw3MouseOptController(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    uint32_t m = R32(0x454120), screen = R32(m + 0x130);
    if (ctx.eax != 0 || (screen != 10 && screen != 12 && screen != 14)) return;
    Keep keep(ctx);
    const uint32_t controller = R32(0x456B90);   // whose values the rows' functions work on
    W32(0x456B90, 0);
    OptionsMouse(ctx, hover, screen, m + 0x150);
    W32(0x456B90, controller);
}

// [[hook]] at 0x97AE6, the main menu's loop past its input (ebx: the front orb): the ring turns to the orb pointed at,
// the shorter way, once the pointer has stayed on it a moment (not each orb it crosses). The orb then lies elsewhere
// and another under the pointer: that one counts only after the pointer has left it. A click made while the ring
// turned confirms the orb (on_true 0x978F7: the loop's confirm, one argument pushed, the controller at [esp+0xC])
bool Dw3MouseRing(X86Context& ctx, uint8_t* base) {
    (void)base;
    static uint32_t moves = 0;
    static int over = -1, frames = 0, settled = -1;
    input::Pointer p;
    if (!Pointer(p)) {
        over = settled = -1;
        return false;
    }
    if (p.moves != moves) W32(0x453094, 0);   // the idle count to the demo, as a button
    int n = int(R32(0x453188)), cur = int(ctx.ebx);
    auto under = [&] {
        float x = MenuX(kMenuCentred, p.x), best = 0;
        int at = -1;
        for (int k = 0; k < std::min(n, 8); k++) {
            uint32_t o = MainMenuPlaces() + 16 * uint32_t(k);
            float dx = x - float(int(R32(o + 4))), dy = p.y - float(int(R32(o + 8)));
            float r = 0.75f * float(60 + int(R32(o + 12)) * 20 / 100), d = (dx * dx + dy * dy) / (r * r);
            if (d < 1 && (at < 0 || d < best)) at = int(R32(o)), best = d;
        }
        return at;
    };
    int at = under();
    if (at != settled) settled = -1;
    bool moved = p.moves != moves;
    moves = p.moves;
    if (at < 0 || at >= n || at == cur || at == settled) {
        over = -1;
        return false;
    }
    if (at != over) {
        if (!moved) return false;   // the ring turned by a button under a resting mouse
        over = at, frames = 0;
    }
    if (++frames < 4) return false;
    int ahead = (at - cur + n) % n;
    bool next = ahead <= n - ahead;
    for (int steps = next ? ahead : n - ahead; steps > 0; steps--) {
        int to = (cur + (next ? 1 : n - 1)) % n;
        Sound(ctx, 0);
        ::kernel::CallGuest(ctx, 0x975A0, {uint32_t(to), next ? 2u : 1u});
        ctx.ebx = uint32_t(cur = to);
    }
    over = -1;
    uint32_t clicks = p.clicks;
    if (!Pointer(p)) return false;
    settled = under();
    moves = p.moves;
    if (p.clicks == clicks) return false;
    W32(ctx.esp + 0xC, 0);
    ctx.esp -= 4;
    W32(ctx.esp, 0);
    return true;
}

// [[hook]] at 0x973CE, the main menu's two-choice bar (NEW GAME / LOAD GAME, XTREME / ORIGINAL), edi and 0x453180 its
// choice: two bars from the middle to the right edge, lines 328-376 and 376-424
void Dw3MouseBar(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    int at = hover.Row(kMenuCentred, 280, 1000, 328, 48, 48, 2);
    if (at < 0 || uint32_t(at) == ctx.edi) return;
    ctx.edi = uint32_t(at);
    W32(0x453180, uint32_t(at));
    W32(0x453094, 0);
    Sound(ctx, 0);
}

// [[hook]] at 0x6D600, the message box, each frame: open (0x3DC864 2) with a question waiting (0x3DC84C 1), YES and NO
// 96 wide either side of its middle on its last 32 lines; 0x3D71B0 0 YES, 1 NO; asked of the pad 0x3DC83C
void Dw3MouseYesNo(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    if (R32(0x3DC864) != 2 || R32(0x3DC84C) != 1) return;
    uint32_t pad = R32(0x3A5CEC + 4 * R32(0x3DC83C));
    float x, y;
    if ((pad != 0 && pad != 4) || !hover.Moved(kMenuCentred, x, y)) return;
    float middle = float(int(R32(0x3D71B4)) + int(R32(0x3DC86C)) / 2);
    float bottom = float(int(R32(0x3D71AC)) + int(R32(0x3DC878)));
    if (y < bottom - 32 || y >= bottom || x < middle - 96 || x >= middle + 96) return;
    uint32_t at = x < middle ? 0 : 1;
    if (R32(0x3D71B0) == at) return;
    Keep keep(ctx);
    W32(0x3D71B0, at);
    Sound(ctx, 1);
}

// ---- the preparation screen's Equipment ----

// [[hook]] at 0x23CC3, the Equipment page before its buttons (edi the player, ebp its cursor): WEAPON, ITEM and
// BODYGUARDS at lines 80, 116 and 152
void Dw3MouseEquipment(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!EquipmentMoved(hover, ctx.edi, x, y) || x >= 176 || y < 80) return;
    uint32_t at = uint32_t(y - 80) / 36;
    if (at >= 3 || int(y - 80) % 36 >= 26 || at == ctx.ebp) return;
    Keep keep(ctx);
    Sound(ctx, 1);
    ctx.ebp = ctx.esi = at;
    ::kernel::CallGuest(ctx, 0x23930, {});
}

// [[hook]] at 0x1EB58, the Weapon page before its buttons (esi the player, ebx the cell): the weapons, 120 x 80, XL's
// three and two (src/game/xl_weapons.cpp; the XL game's All Weapons list then reads its flags at 0x64000B) or the
// Xbox's two and two
void Dw3MouseWeapons(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!EquipmentMoved(hover, ctx.esi, x, y) || y < 240 || y >= 400) return;
    const bool xl = R32(0x24B77) == 0x64000B, second = y >= 320;
    const int columns = !xl || second ? 2 : 3, c = Cell(x, 0, !xl ? 128 : second ? 108 : 48, 0, 120, 80, columns, 1);
    if (c < 0) return;
    const uint32_t at = uint32_t(c + (second ? (xl ? 3 : 2) : 0));
    if (at == ctx.ebx) return;
    Keep keep(ctx);
    Sound(ctx, 1);
    ctx.eax = at;
    ::kernel::CallGuest(ctx, 0x1E910, {ctx.esi});
    ctx.ebx = at;
}

// [[hook]] at 0x24D2D, the Weapon page's All Weapons list before its buttons (ebx the player, esi the cell)
void Dw3MouseAllWeapons(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (EquipmentMoved(hover, ctx.ebx, x, y)) WeaponList(ctx, x, y);
}

// [[hook]] at 0x26AB3, the Item page before its buttons (esi the player, [esp+0x10] 1 on the five slots, ebp the slot,
// 0 in the grid, ebx its cell)
void Dw3MouseItems(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!EquipmentMoved(hover, ctx.esi, x, y)) return;
    Keep keep(ctx);
    if (R32(ctx.esp + 0x10)) {
        int at = Cell(x, y, 80, 116, 60, 56, 5, 1);
        if (at < 0 || uint32_t(at) == ctx.ebp) return;
        Sound(ctx, 1);
        ctx.ebp = ctx.edi = uint32_t(at);
        ::kernel::CallGuest(ctx, 0x26830, {ctx.esi});
        return;
    }
    int at = XlItemPageGrid() ? Cell(x, y, 70, 181, 40, 40, 8, 5) : Cell(x, y, 106, 176, 50, 45, 5, 5);
    if (at < 0 || uint32_t(at) == ctx.ebx) return;
    Sound(ctx, 1);
    ctx.ebx = ctx.eax = uint32_t(at);
    ::kernel::CallGuest(ctx, 0x267D0, {ctx.esi, ctx.ebp});
}

// ---- the Xbox's Bodyguards page (Preparation > Equipment; XL's page in its place: src/game/xl_bg_page.cpp) ----

static int g_guard_step = 0;   // this frame's click on the row's value: -1 its left half, 1 its right half

// [[hook]] at 0x21F8F, the page (0x21EA0: esi the player, ebx and [ebp - 4] the row, drawn from 0x2A4D48) before its
// direction buttons: 5 rows from line 100, 32 apart, in the box from x 208. Pointing at one selects it; a click on the
// left or right half of its value (the arrows at its ends included) is left or right, the hooks below. With an officer
// for a bodyguard (0x2AD180 1) the 4th row is passed over, as by the buttons
void Dw3MouseGuards(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    g_guard_step = 0;
    float x, y;
    if (R32(0x3A5CEC + 4 * ctx.esi) != 0) return;
    const bool moved = hover.Moved(kMenuGuards, x, y);
    bool clicked = false;
    if (!hover.At(kMenuGuards, x, y, clicked) || x < 208 || x >= 538 || y < 96 || y >= 256) return;
    const uint32_t row = uint32_t(y - 96) / 32;
    if (row == 3 && R32(0x2AD180) == 1) return;
    if ((moved || clicked) && row != ctx.ebx) {
        ctx.ebx = row;
        W32(ctx.ebp - 4, row);
        W32(0x2A4D48, row);
        Sound(ctx, 1);
    }
    if (x < 304) return;   // its label
    input::MenuClickTaken();
    if (clicked && row == ctx.ebx) g_guard_step = x < (row != 1 ? 412 : ServedPack() >= 3 ? 364 : 394) ? -1 : 1;
}
// [[hook]]s at 0x22078 and 0x22160, its left and right buttons (on_true 0x220A3 / 0x2218B: pressed)
bool Dw3MouseGuardsLeft(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return g_guard_step < 0;
}
bool Dw3MouseGuardsRight(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    return g_guard_step > 0;
}

// ---- the Database ([0x276F8C]; XL's top menu: src/game/xl_database.cpp, its BODYGUARD EQUIPMENT: xl_bg_page.cpp) ----

// [[hook]] at 0x1D3E1, the Xbox's top menu's input: +0 the cursor, +4 the one before, +0x14 the pictures' cross-fade
void Dw3MouseDatabase(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    int at = hover.Row(kMenuCentred, 0, 320, 128, 68, 64, 3);
    uint32_t d = R32(0x276F8C);
    if (at < 0 || uint32_t(at) == R32(d)) return;
    Keep keep(ctx);
    W32(d + 4, R32(d));
    W32(d + 0x14, 0);
    W32(d, uint32_t(at));
    Sound(ctx, 1);
}

// [[hook]] at 0x1C530, OFFICERS before its buttons: pointing at a name of the 8 shown (+0x1A00 the names, +0x1A04 the
// first shown, +0x1A08 the cursor among them, +0x1A0C the officer) shows it, a click on a tab (+0x1698 0 the letters,
// 2 the forces; +0x169C the first tab shown, +0x16A0 the tab) or on the arrows beside them turns to it
void Dw3MouseOfficers(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    uint32_t d = R32(0x276F8C), kind = R32(d + 0x1698);
    if (kind != 0 && kind != 2) return;
    Keep keep(ctx);
    float x, y;
    if (hover.Moved(kMenuCentred, x, y)) {
        int at = Cell(x, y, 38, 132, 246, 32, 1, int(std::min<uint32_t>(R32(d + 0x1A00), 8)));
        if (at >= 0 && uint32_t(at) != R32(d + 0x1A08)) {
            W32(d + 0x1D98, 0x3C);
            W32(d + 0x1A08, uint32_t(at));
            W32(d + 0x1A0C, R32(d + 0x16A4 + 4 * (uint32_t(at) + R32(d + 0x1A04))));
            Sound(ctx, 1);
        }
    }
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked) || y < 76 || y >= 116) return;
    const int tab = Cell(x, y, 34, 76, 62, 40, 4, 1);
    const uint32_t first = R32(d + 0x169C);
    const bool left = kind == 0 && x >= 4 && x < 32 && first > 0, right = kind == 0 && x >= 286 && x < 316 && first < 6;
    if (tab < 0 && !left && !right) return;
    input::MenuClickTaken();
    if (!clicked || uint32_t(tab) == R32(d + 0x16A0)) return;
    if (right || left) {
        W32(d + (right ? 0x1DA8 : 0x1DA4), 0x10);
        W32(d + 0x169C, right ? first + 1 : first - 1);
    } else {
        W32(d + 0x16A0, uint32_t(tab));
    }
    W32(d + 0x1D98, 0x3C);
    ::kernel::CallGuest(ctx, 0x1BF00, {});
    Sound(ctx, 1);
}

// [[hook]] at 0x1DAC0, WEAPONS before its buttons (esi the cell)
void Dw3MouseDbWeapons(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (hover.Moved(kMenuCentred, x, y)) WeaponList(ctx, x, y);
}

// [[hook]] at 0x1DE70, ITEMS before its buttons (esi the cell); on_true 0x1DF49, the cell shown
bool Dw3MouseDbItems(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    if (!hover.Moved(kMenuCentred, x, y)) return false;
    int at = XlItemViewerGrid() ? Cell(x, y, 52, 108, 42, 50, 8, 5) : Cell(x, y, 80, 120, 60, 54, 5, 5);
    if (at < 0 || uint32_t(at) == ctx.esi) return false;
    Sound(ctx, 1);
    ctx.esi = uint32_t(at);
    return true;
}

// ---- the stage select (0xD0360: ebx the stage in the list, edi the side; 0x594FD0 each stage's map, 0x594F34 how
// many) ----

// [[hook]] at 0xD03BB, the stages before their buttons: the list turns to a stage clicked, a picture of the strip on
// the left (80 lines each, the chosen one's at 296, the stages after it above) or a dot on the map (0x265908, x and y).
// Pointing alone doesn't: the strip would run away under the pointer. A click elsewhere, the chosen stage's picture too,
// stays the A button
void Dw3MouseStages(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float x, y;
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked)) return;
    const int n = int(R32(0x594F34)), cur = int(ctx.ebx);
    if (n < 2) return;
    int ahead = 0;   // stages to go up the list
    if (x >= 44 && x < 226 && y >= 56 && y < 448) {
        ahead = y < 136 ? 3 : y < 216 ? 2 : y < 272 ? 1 : y >= 400 ? -1 : 0;
        if (std::abs(ahead) >= n) return;
    } else {
        float best = 12 * 12;
        for (int i = 0; i < n; i++) {
            const uint32_t map = R32(0x594FD0 + 4 * uint32_t(i));
            if (i == cur || map >= 0x17) continue;
            const uint32_t at = R32(0x265908 + 4 * map);
            const float dx = x - float(int16_t(at)), dy = y - float(int16_t(at >> 16)), far = dx * dx + dy * dy;
            if (far >= best) continue;
            best = far;
            ahead = (i - cur + n) % n;
            if (ahead > n - ahead) ahead -= n;
        }
    }
    if (!ahead) return;
    input::MenuClickTaken();
    if (!clicked) return;
    Keep keep(ctx);
    for (int step = std::abs(ahead); step > 0; step--) {
        Sound(ctx, 0);
        ctx.eax = ctx.ebx;
        ctx.ebx = ::kernel::CallGuest(ctx, 0xD0130, {ahead > 0 ? 1u : 2u});
    }
}

// [[hook]] at 0xD04C4, a stage's sides before their buttons: 32 lines each, the last ending at line 272
void Dw3MouseSides(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    const int merged = XlMergedSides(ctx.ebx), n = merged ? merged : int(R32(0x594F18));
    int at = hover.Row(kMenuCentred, 320, 1000, float(0x110 - 32 * n), 32, 32, n);
    if (at < 0 || at == (merged ? XlMergedSide(ctx.edi) : int(ctx.edi))) return;
    Keep keep(ctx);
    Sound(ctx, 0);
    ctx.edi = merged ? XlMergedSideTo(ctx, ctx.ebx, at) : uint32_t(at);
    W32(0x594F1C, ctx.edi);
}

// ---- the Options' Ranking and Gallery ([0x454120] the Options' state) ----

// an arrow of the Options' lists flashing as its button makes it (0x9E6C0: ecx frames, the sprite, 2)
static void OptionsArrow(X86Context& ctx, uint32_t sprite) {
    ctx.ecx = 8;
    ::kernel::CallGuest(ctx, 0x9E6C0, {sprite, 2});
}

// [[hook]] at 0x9F320, Ranking's input: pointing at a stage (9 rows 28 apart from line 128; +0x28F8 the stages, +0x295C
// the first shown, +0x2960 the cursor among them; the first 3 categories have them) shows its records, a click on the
// arrows over and under them scrolls, one on the arrows beside the category (+0x2958) or on its name turns to another, one on the
// label under it to the records for another number of players
void Dw3MouseRanking(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    const uint32_t m = R32(0x454120);
    Keep keep(ctx);
    float x, y;
    const bool stages = R32(m + 0x2958) < 3;
    const uint32_t all = R32(m + 0x28F8), top = R32(m + 0x295C);
    if (hover.Moved(kMenuCentred, x, y) && stages) {
        int at = Cell(x, y, 108, 128, 180, 28, 1, int(std::min<uint32_t>(all, 9)));
        if (at >= 0 && uint32_t(at) != R32(m + 0x2960)) {
            W32(m + 0x2960, uint32_t(at));
            Sound(ctx, 1);
        }
    }
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked)) return;
    if (y >= 26 && y < 70 && x >= 330 && x < 590) {
        input::MenuClickTaken();
        if (!clicked) return;
        const bool back = x < 366;
        const uint32_t n = XlMode() ? 9 : 5, cat = R32(m + 0x2958);   // (XL's 4 more: src/game/xl_rank_pages.cpp)
        W32(m + 0x1D20, back ? 0x70 : 0x71), W32(m + 0x1D24, 0), W32(m + 0x1D28, 0x10), W32(m + 0x1AE0, 0xB);
        W32(m + 0x2958, back ? (cat + n - 1) % n : (cat + 1) % n);
        Sound(ctx, 1);
    } else if (!stages && GuardPlayers() && y >= 74 && y < 112 && x >= 294 && x < 614) {
        input::MenuClickTaken();
        if (clicked) RankPageTurn(ctx);   // (xl_rank_pages.cpp)
    } else if (stages && x >= 160 && x < 236 && ((y >= 110 && y < 128 && top > 0) || (y >= 380 && y < 404 && top + 9 < all))) {
        input::MenuClickTaken();
        if (!clicked) return;
        const bool up = y < 128;
        OptionsArrow(ctx, up ? 0x83 : 0x84);
        W32(m + 0x295C, up ? top - 1 : top + 1);
        Sound(ctx, 1);
    }
}

// [[hook]] at 0xAA290, the Movie Gallery's input: pointing at one of the 7 numbers shown (72 x 48, 66 apart from 118,
// 70; +0x2964 the first, +0x2968 the cursor among them, +0x296C the movie) selects it, a click on the arrows beside
// them scrolls
void Dw3MouseMovies(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    const uint32_t m = R32(0x454120), top = R32(m + 0x2964);
    Keep keep(ctx);
    float x, y;
    if (hover.Moved(kMenuCentred, x, y)) {
        int at = Cell(x, y, 121, 70, 66, 48, 7, 1);
        if (at >= 0 && uint32_t(at) != R32(m + 0x2968)) {
            W32(m + 0x2968, uint32_t(at));
            W32(m + 0x296C, top + uint32_t(at));
            Sound(ctx, 1);
        }
    }
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked) || y < 66 || y >= 122) return;
    const bool left = x >= 90 && x < 119 && top > 0, right = x >= 588 && x < 620 && top < GalleryLast();
    if (!left && !right) return;
    input::MenuClickTaken();
    if (!clicked) return;
    OptionsArrow(ctx, left ? 0x18B : 0x18C);
    W32(m + 0x2964, left ? top - 1 : top + 1);
    W32(m + 0x296C, R32(m + 0x2964) + R32(m + 0x2968));
    Sound(ctx, 1);
}

// [[hook]] at 0xA9CC0, the Gallery's Endings: pointing at a face (2 rows of 8, 62 x 74 from 83, 99; +0x2A3C the first
// column, +0x2A40 the cell, both put by 0x9C410 from eax and ecx) selects it, a click on the arrows beside them scrolls;
// with an officer chosen (+0x2A28 1) pointing at one of his 3 endings (+0x2A34) selects it, and a click on a face goes
// back to the faces with that one
void Dw3MouseEndings(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    const uint32_t m = R32(0x454120), mode = R32(m + 0x2A28);
    if (mode > 1) return;
    Keep keep(ctx);
    float x, y;
    auto to = [&](uint32_t column, uint32_t cell) {
        ctx.eax = column, ctx.ecx = cell;
        ::kernel::CallGuest(ctx, 0x9C410, {});
        Sound(ctx, 1);
    };
    if (hover.Moved(kMenuCentred, x, y)) {
        if (mode == 0) {
            int at = Cell(x, y, 83, 99, 62, 74, 8, 2);
            if (at >= 0 && uint32_t(at) != R32(m + 0x2A40)) to(R32(m + 0x2A3C), uint32_t(at));
        } else {
            int at = Cell(x, y, 230, 290, 72, 48, 3, 1);
            if (at >= 0 && uint32_t(at) != R32(m + 0x2A34)) {
                W32(m + 0x2A34, uint32_t(at));
                Sound(ctx, 1);
            }
        }
    }
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked)) return;
    const uint32_t column = R32(m + 0x2A3C);
    if (mode == 0) {
        const bool left = x >= 48 && x < 76 && column > 0, right = x >= 588 && x < 616 && column < 8;
        if ((!left && !right) || y < 150 || y >= 198) return;
        input::MenuClickTaken();
        if (!clicked) return;
        OptionsArrow(ctx, left ? 0x1B7 : 0x1B8);
        to(left ? column - 1 : column + 1, R32(m + 0x2A40));
        return;
    }
    int at = Cell(x, y, 83, 99, 62, 74, 8, 2);
    if (at < 0) return;
    input::MenuClickTaken();
    if (!clicked) return;
    W32(m + 0x2A28, 0), W32(m + 0xD8, 0);
    ctx.eax = 0, ctx.ecx = 0x12;
    ::kernel::CallGuest(ctx, 0x9B020, {});   // its help line
    to(column, uint32_t(at));
}

// ---- the Challenge list ----

// [[hook]] at 0x352CA, the list before its buttons (edi the cursor): the Xbox's two rows from line 208, 96 apart, or
// XTREME's four from line 72, 82 apart; the cursor is stored as its buttons do (0x3539E)
void Dw3MouseChallenge(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    const int rows = XlChallengeRows();
    const int at = rows ? hover.Row(kMenuCentred, 40, 624, 72, 82, 82, rows) : hover.Row(kMenuCentred, 40, 624, 208, 96, 96, 2);
    if (at < 0 || uint32_t(at) == ctx.edi || R32(0x3A5CEC) != 0) return;
    Keep keep(ctx);
    Sound(ctx, 0);
    ctx.edi = uint32_t(at);
    W32(0x371BC0, ctx.edi), W32(0x371B44, ctx.edi), W32(0x371BB8, 0);
}

// ---- the Musou play data list (LOAD GAME and saving, 0xD5980; src/game/xl_save_list.cpp its rows) ----

// [[hook]] at 0xD59D6, the list before its buttons (edi the cursor, 0x597BCC too; 0x597BAC its row on the screen, 0x597BC4
// how many slots; saving (0x597BC0 1) is the list while ebx is 0): three rows from line 58, 116 apart. Pointing at one
// selects it, a click on the arrows left of them scrolls by one. Only a click on the chosen slot is the A button: one on
// another row selects that, one elsewhere does nothing. After the wheel or the keys moved the cursor, the pointer has to
// leave its place by a little first: the wheel shakes the mouse, and the list would never get past the row under it
void Dw3MousePlayData(X86Context& ctx, uint8_t* base) {
    (void)base;
    constexpr uint32_t kCursor = 0x597BCC, kRow = 0x597BAC;
    static MenuHover hover;
    static uint32_t last = 0;
    static bool rests = false;
    static float from_x = 0, from_y = 0;
    const uint32_t saving = R32(0x597BC0), count = R32(0x597BC4), cursor = ctx.edi, row = R32(kRow);
    if (saving > 1 || (saving && ctx.ebx) || R32(0x3A5CEC) != 0) return;
    const uint64_t before = hover.seen;
    float x, y;
    bool clicked = false;
    if (!hover.At(kMenuCentred, x, y, clicked)) return;
    if (cursor >= count || row > cursor) return;
    if (hover.seen - before > 300 || cursor != last) rests = true, from_x = x, from_y = y;   // just opened, or a button
    last = cursor;
    float mx, my;
    bool moved = hover.Moved(kMenuCentred, mx, my);
    if (rests && std::abs(x - from_x) + std::abs(y - from_y) >= 10) rests = false, moved = true;
    const uint32_t first = cursor - row;
    uint32_t to = cursor, to_row = row;
    if (x >= 28 && x < 60 && ((y >= 120 && y < 158) || (y >= 322 && y < 360))) {
        input::MenuClickTaken();
        if (!clicked) return;
        if (y < 200 ? first > 0 : first + 3 < count) to = y < 200 ? cursor - 1 : cursor + 1;
    } else {
        const int at = Cell(x, y, 60, 58, 560, 116, 1, 3);
        if (uint32_t(at) == row) return;
        if (at < 0 || first + uint32_t(at) >= count || !moved || rests) input::MenuClickTaken();
        if (at < 0 || first + uint32_t(at) >= count || (!clicked && (!moved || rests))) return;
        to_row = uint32_t(at), to = first + to_row;
    }
    Keep keep(ctx);
    Sound(ctx, to == cursor ? 4 : 0);   // (4: the end of the list, as its buttons)
    ctx.edi = last = to;
    W32(kCursor, to);
    W32(kRow, to_row);
}

// ---- Unit Info ----

// [[hook]] at 0x2340F, Unit Info before its buttons (ebx the player, edi the side: 0 the left list, 1 the right, 2 both
// empty; [esp + 0x10 + 4 * side] its cursor, 0x2B90A8 the units a side): 10 rows a side, 24 apart from line 104, 144 wide
// from 0 and from 496. The old unit's light goes out (0x23260: edx the side, esi the row), the new one's on (0x232B0:
// esi, eax), as its buttons do
void Dw3MouseUnitInfo(X86Context& ctx, uint8_t* base) {
    (void)base;
    static MenuHover hover;
    float px, y;
    if (ctx.edi > 1 || R32(0x3A5CEC + 4 * ctx.ebx) != 0 || !hover.Moved(kMenuPicture, px, y)) return;
    const float left = MenuX(HudEdges() ? kMenuLeft : kMenuCentred, px), right = MenuX(HudEdges() ? kMenuRight : kMenuCentred, px);
    uint32_t side;
    if (left >= 0 && left < 148) side = 0;
    else if (right >= 492 && right < 640) side = 1;
    else return;
    const int at = Cell(0, y, 0, 104, 1, 24, 1, std::min(int(R32(0x2B90A8 + 4 * side)), 10));
    const uint32_t cursors = ctx.esp + 0x10, was = R32(cursors + 4 * ctx.edi);
    if (at < 0 || (side == ctx.edi && uint32_t(at) == was)) return;
    Keep keep(ctx);
    const uint32_t esi = ctx.esi;
    Sound(ctx, 1);
    ctx.edx = ctx.edi, ctx.esi = was;
    ::kernel::CallGuest(ctx, 0x23260, {});
    W32(cursors + 4 * side, uint32_t(at));
    ctx.esi = side, ctx.eax = uint32_t(at);
    ::kernel::CallGuest(ctx, 0x232B0, {0x10});
    ctx.edi = side;
    ctx.esi = esi;
}
