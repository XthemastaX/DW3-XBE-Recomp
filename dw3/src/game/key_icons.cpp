// Keyboard and mouse button pictures, after the 2026 Remaster's: every key the same white square with a grey line inside
// and dark letters, a long name squeezed into it (Enter, Space, Shift) or shortened (BS, PgDn). Drawn with Windows'
// font from the player's own keys, 8 dots a pixel, then brought down to the game's 24-pixel cells and 16 colours; and
// again at the screen's own resolution (key_sharp.cpp shows those over the game's).
// Where a button has a key and a mouse button, the key is shown.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/key_icons.h"

#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")

namespace dw3 {

namespace {

constexpr int kDots = 8;   // dots a pixel
constexpr uint8_t kWhite = 248, kLine = 205, kDark = 50;
constexpr uint8_t kWheelUp = 0x0E, kWheelDown = 0x0F;   // the wheel's key codes (sdk keyboard.cpp)

bool IsMouse(uint8_t vk) {
    return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2 ||
           vk == kWheelUp || vk == kWheelDown;
}

// the key shown for a control: its first keyboard key, else its first mouse button, 0 none
uint8_t Shown(const input::KeyLayout& l, input::Control c) {
    uint8_t mouse = 0;
    for (uint8_t vk : l.keys[c]) {
        if (vk && !IsMouse(vk)) return vk;
        if (!mouse) mouse = vk;
    }
    return mouse;
}

std::wstring Label(uint8_t vk) {
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::wstring(1, wchar_t(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"N" + std::to_wstring(vk - VK_NUMPAD0);
    switch (vk) {
        case VK_BACK: return L"BS";
        case VK_TAB: return L"Tab";
        case VK_RETURN: return L"Enter";
        case VK_PAUSE: return L"Pause";
        case VK_CAPITAL: return L"Caps";
        case VK_ESCAPE: return L"Esc";
        case VK_SPACE: return L"Space";
        case VK_PRIOR: return L"PgUp";
        case VK_NEXT: return L"PgDn";
        case VK_END: return L"End";
        case VK_HOME: return L"Home";
        case VK_INSERT: return L"Ins";
        case VK_DELETE: return L"Del";
        case VK_MULTIPLY: return L"N*";
        case VK_ADD: return L"N+";
        case VK_SUBTRACT: return L"N-";
        case VK_DECIMAL: return L"N.";
        case VK_DIVIDE: return L"N/";
        case VK_LSHIFT: return L"Shift";
        case VK_RSHIFT: return L"RShft";
        case VK_LCONTROL: return L"Ctrl";
        case VK_RCONTROL: return L"RCtrl";
        case VK_LMENU: return L"Alt";
        case VK_RMENU: return L"RAlt";
        case VK_NUMLOCK: return L"NumLk";
        case VK_SCROLL: return L"ScrLk";
    }
    // the other keys by what they type on the player's own keyboard (Ö, #, ;)
    if (wchar_t c = wchar_t(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7FFF); c > 0x20) return std::wstring(1, c);
    wchar_t name[32] = {};
    if (GetKeyNameTextW(LONG(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16), name, 32) > 0)
        return std::wstring(name).substr(0, 5);
    wchar_t hex[8];
    std::swprintf(hex, 8, L"x%02X", vk);
    return hex;
}

// a cell's dots: covered or not, and how light
struct Canvas {
    explicit Canvas(int dots = kDots) : K(dots), N(kKeyCell * dots), on(size_t(N * N)), light(size_t(N * N)) {}
    int K, N;   // dots a pixel, a cell's dots
    std::vector<uint8_t> on, light;

    template <class In>
    void Fill(uint8_t c, In in) {   // in(x, y), in the cell's pixels
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++)
                if (in((float(x) + 0.5f) / K, (float(y) + 0.5f) / K)) on[size_t(y * N + x)] = 1, light[size_t(y * N + x)] = c;
    }
};

struct Box {
    float x0, y0, x1, y1;
};

bool InRound(float x, float y, const Box& b, float r) {
    if (x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) return false;
    float dx = std::max({b.x0 + r - x, x - (b.x1 - r), 0.0f}), dy = std::max({b.y0 + r - y, y - (b.y1 - r), 0.0f});
    return dx * dx + dy * dy <= r * r;
}

Box Grow(const Box& b, float d) { return {b.x0 - d, b.y0 - d, b.x1 + d, b.y1 + d}; }

void Cap(Canvas& c, const Box& b, float r, bool line) {
    c.Fill(kWhite, [&](float x, float y) { return InRound(x, y, b, r); });
    if (line)
        c.Fill(kLine, [&](float x, float y) {
            return InRound(x, y, Grow(b, -2.2f), r - 0.8f) && !InRound(x, y, Grow(b, -2.9f), r - 1.2f);
        });
}

// text at an em of em pixels in the middle of b, squeezed to its width when wider
void Text(Canvas& c, const std::wstring& s, const Box& b, float em) {
    const int K = c.K, w = 150 * K, h = int(em * float(K) * 2);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HFONT font = CreateFontW(-int(em * K), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    if (dc && bmp && font) {
        HGDIOBJ old_bmp = SelectObject(dc, bmp), old_font = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 40, 4, s.c_str(), int(s.size()));
        GdiFlush();
        const auto* px = static_cast<const uint32_t*>(bits);
        auto ink = [&](int x, int y) { return (px[y * w + x] & 0xFF) != 0; };
        int x0 = w, y0 = h, x1 = 0, y1 = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (ink(x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
        if (x1 > x0) {
            const float tw = std::min(float(x1 - x0) / K, b.x1 - b.x0), th = float(y1 - y0) / K;
            const float cx = (b.x0 + b.x1) / 2;
            float cy = (b.y0 + b.y1) / 2;
            TEXTMETRICW tm;
            if (IsCharAlphaNumericW(s[0]) && GetTextMetricsW(dc, &tm)) {   // capitals in the middle, a p's tail below
                const float base = float(4 + tm.tmAscent), cap = 0.7f * em * K;
                cy = std::min(cy + (float(y0 + y1) / 2 - (base - cap / 2)) / K, b.y1 + 0.4f - th / 2);
            }
            const Box t{cx - tw / 2, cy - th / 2, cx + tw / 2, cy + th / 2};
            c.Fill(kWhite, [&](float x, float y) { return InRound(x, y, Grow(t, 0.6f), 0); });   // the line stops at it
            c.Fill(kDark, [&](float x, float y) {
                if (!InRound(x, y, t, 0)) return false;
                int sx = x0 + int((x - t.x0) / tw * float(x1 - x0)), sy = y0 + int((y - t.y0) * K);
                return sx < x1 && sy < y1 && ink(sx, sy);
            });
        }
        SelectObject(dc, old_bmp);
        SelectObject(dc, old_font);
    }
    if (font) DeleteObject(font);
    if (bmp) DeleteObject(bmp);
    if (dc) DeleteDC(dc);
}

// an arrow r from its middle to its tip; dir 0 up, 1 down, 2 left, 3 right. head only: a triangle
void Arrow(Canvas& c, float cx, float cy, float r, int dir, bool head = false) {
    c.Fill(kDark, [&](float x, float y) {
        float dx = (x - cx) / r, dy = (y - cy) / r;
        float along = dir == 0 ? -dy : dir == 1 ? dy : dir == 2 ? -dx : dx, across = std::fabs(dir < 2 ? dx : dy);
        if (head) return along >= -0.5f && along <= 0.7f && across <= (0.7f - along) * 0.85f;
        if (along >= 0 && along <= 1) return across <= (1 - along) * 0.85f;
        return along < 0 && along >= -0.95f && across <= 0.3f;
    });
}

int ArrowDir(uint8_t vk) { return vk == VK_UP ? 0 : vk == VK_DOWN ? 1 : vk == VK_LEFT ? 2 : vk == VK_RIGHT ? 3 : -1; }

// the mouse, what is used of it dark; both: the wheel either way
void Mouse(Canvas& c, uint8_t vk, bool both = false) {
    const Box body{4.5f, 1, 19.5f, 23};
    const float r = 7.4f;
    c.Fill(kWhite, [&](float x, float y) { return InRound(x, y, body, r); });
    auto inside = [&](float x, float y) { return InRound(x, y, Grow(body, -1.1f), r - 1.1f); };
    c.Fill(kLine, [&](float x, float y) {
        return inside(x, y) && ((std::fabs(x - 12) < 0.4f && y < 10.4f) || std::fabs(y - 10.4f) < 0.4f);
    });
    const bool wheel = both || vk == kWheelUp || vk == kWheelDown;
    if (vk == VK_LBUTTON || vk == VK_RBUTTON) {
        c.Fill(kDark, [&](float x, float y) {
            return inside(x, y) && y < 9.8f && (vk == VK_LBUTTON ? x < 11.4f : x > 12.6f);
        });
    } else if (wheel || vk == VK_MBUTTON) {
        const Box w{10.4f, 3.4f, 13.6f, 9.2f};
        c.Fill(kWhite, [&](float x, float y) { return InRound(x, y, Grow(w, 0.7f), 2); });
        c.Fill(kDark, [&](float x, float y) { return InRound(x, y, w, 1.6f); });
        if (both || vk == kWheelUp) Arrow(c, 12, both ? 14.0f : 16.0f, 3, 0, true);
        if (both || vk == kWheelDown) Arrow(c, 12, both ? 18.6f : 16.0f, 3, 1, true);
    } else {   // the side buttons, by their number
        Text(c, vk == VK_XBUTTON1 ? L"4" : L"5", {7, 11.5f, 17, 21.5f}, 11);
    }
}

// one key (or mouse button) in b; a whole cell, or one of a few small ones in it
void Key(Canvas& c, uint8_t vk, const Box& b) {
    const float w = b.x1 - b.x0, h = b.y1 - b.y0;
    const bool whole = w > 20;
    Cap(c, b, whole ? 2.8f : 2.0f, whole);
    const float cx = (b.x0 + b.x1) / 2, cy = (b.y0 + b.y1) / 2;
    if (!vk) {   // no key set
        c.Fill(kDark, [&](float x, float y) { return std::fabs(x - cx) < w * 0.2f && std::fabs(y - cy) < 0.9f; });
    } else if (int d = ArrowDir(vk); d >= 0) {
        Arrow(c, cx, cy, std::min(w, h) * (whole ? 0.32f : 0.38f), d);
    } else if (IsMouse(vk)) {   // (among small keys: its short name)
        Text(c, vk == VK_LBUTTON ? L"LM" : vk == VK_RBUTTON ? L"RM" : vk == VK_MBUTTON ? L"MM" : vk == kWheelUp ? L"W+"
                : vk == kWheelDown ? L"W-" : vk == VK_XBUTTON1 ? L"M4" : L"M5",
             Grow(b, -1), std::min(h, w * 1.3f) * 0.8f);
    } else {
        const std::wstring s = Label(vk);
        Text(c, s, Grow(b, whole ? -1.4f : -0.9f), whole ? (s.size() < 3 ? 17.0f : 15.0f) : std::min(h * 0.85f, 11.5f));
    }
}

constexpr Box kWhole{1, 1, 23, 23};

void Single(Canvas& c, uint8_t vk) {
    if (IsMouse(vk)) Mouse(c, vk);
    else Key(c, vk, kWhole);
}

// a prompt for two or four directions
void Directions(Canvas& c, const input::KeyLayout& l, bool vertical, bool horizontal) {
    const uint8_t v[4] = {Shown(l, input::kDpadUp), Shown(l, input::kDpadDown), Shown(l, input::kDpadLeft),
                          Shown(l, input::kDpadRight)};
    const int from = vertical ? 0 : 2, to = horizontal ? 4 : 2;
    bool none = true, arrows = true;
    for (int d = from; d < to; d++) none &= !v[d], arrows &= ArrowDir(v[d]) == d;
    if (none) return Key(c, 0, kWhole);
    if (arrows) {
        Cap(c, kWhole, 2.8f, true);
        if (vertical && horizontal) {
            for (int d = 0; d < 4; d++)
                Arrow(c, 12 + (d == 2 ? -4.6f : d == 3 ? 4.6f : 0), 12 + (d == 0 ? -4.6f : d == 1 ? 4.6f : 0), 3.9f, d, true);
        } else if (vertical) {
            Arrow(c, 8.2f, 12, 5.6f, 0), Arrow(c, 15.8f, 12, 5.6f, 1);
        } else {
            Arrow(c, 12, 8.2f, 5.6f, 2), Arrow(c, 12, 15.8f, 5.6f, 3);
        }
        return;
    }
    if (vertical && horizontal) {   // laid as on the keyboard: up over left, down, right
        const Box at[4] = {{8.1f, 1.5f, 15.9f, 11.7f}, {8.1f, 12.3f, 15.9f, 22.5f}, {0, 12.3f, 7.8f, 22.5f}, {16.2f, 12.3f, 24, 22.5f}};
        for (int d = 0; d < 4; d++) Key(c, v[d], at[d]);
        return;
    }
    if (v[from] == kWheelUp && v[from + 1] == kWheelDown) return Mouse(c, 0, true);
    Key(c, v[from], {0.2f, 5, 11.8f, 19});
    Key(c, v[from + 1], {12.2f, 5, 23.8f, 19});
}

// the cell brought down to w x h pixels of KeyPalette
void Put(const Canvas& c, int w, int h, uint8_t* out, int pitch) {
    const int N = c.N;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int x0 = x * N / w, x1 = (x + 1) * N / w, y0 = y * N / h, y1 = (y + 1) * N / h;
            int n = 0, sum = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++)
                    if (c.on[size_t(sy * N + sx)]) n++, sum += c.light[size_t(sy * N + sx)];
            const int all = (x1 - x0) * (y1 - y0);
            const float cover = float(n) / float(all);
            uint8_t v = 0;
            if (cover > 0.92f) v = uint8_t(6 + std::clamp(int(std::lround((float(sum) / float(n) - kDark) / 22.0f)), 0, 9));
            else if (cover > 0.08f) v = uint8_t(std::clamp(int(std::lround(cover * 6)), 1, 5));
            out[y * pitch + x] = v;
        }
}

// the atlas's cell n; false for the ones left clear
bool Cell(Canvas& c, const input::KeyLayout& keys, int n) {
    switch (n) {
        case 0: Single(c, Shown(keys, input::kA)); break;
        case 1: Single(c, Shown(keys, input::kB)); break;
        case 2: Single(c, Shown(keys, input::kY)); break;
        case 3: Single(c, Shown(keys, input::kX)); break;
        case 4: Directions(c, keys, true, false); break;
        case 5: Directions(c, keys, false, true); break;
        case 6: Directions(c, keys, true, true); break;
        case 7: Single(c, Shown(keys, input::kLeftTrigger)); break;
        case 8: Single(c, Shown(keys, input::kRightTrigger)); break;
        case 10: Single(c, Shown(keys, input::kStart)); break;
        case 12: Single(c, Shown(keys, input::kBack)); break;
        default: return false;   // START and BACK, two cells each: their key in the second, by its word
    }
    return true;
}

}  // namespace

void KeyPalette(uint8_t rgba[16][4]) {
    std::memset(rgba, 0, 64);
    for (int i = 1; i < 16; i++) {
        const uint8_t v = i < 6 ? kWhite : uint8_t(kDark + 22 * (i - 6));
        rgba[i][0] = rgba[i][1] = rgba[i][2] = v;
        rgba[i][3] = i < 6 ? uint8_t(128 * i / 6) : 128;
    }
}

void DrawKeyCells(const input::KeyLayout& keys, uint8_t (&out)[kKeyCell][kKeyCells * kKeyCell]) {
    std::memset(out, 0, sizeof(out));
    for (int n = 0; n < kKeyCells; n++) {
        Canvas c;
        if (!Cell(c, keys, n)) continue;
        Put(c, kKeyCell, kKeyCell, &out[0][n * kKeyCell], kKeyCells * kKeyCell);
    }
}

void DrawKeyCellsSharp(const input::KeyLayout& keys, int k, uint8_t full, std::vector<uint8_t>& bgra) {
    constexpr int kOver = 4;   // dots a pixel of the picture, each way
    const int side = kKeyCell * k, width = kKeyCells * side;
    bgra.assign(size_t(width) * size_t(side) * 4, kWhite);   // (clear pixels light too: no dark rim where they blend)
    for (size_t i = 3; i < bgra.size(); i += 4) bgra[i] = 0;
    for (int n = 0; n < kKeyCells; n++) {
        Canvas c(k * kOver);
        if (!Cell(c, keys, n)) continue;
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                int on = 0, sum = 0;
                for (int j = 0; j < kOver; j++)
                    for (int i = 0; i < kOver; i++) {
                        const size_t at = size_t((y * kOver + j) * c.N + x * kOver + i);
                        if (c.on[at]) on++, sum += c.light[at];
                    }
                if (!on) continue;
                uint8_t* p = &bgra[size_t(y * width + n * side + x) * 4];
                p[0] = p[1] = p[2] = uint8_t(sum / on);
                p[3] = uint8_t(on * full / (kOver * kOver));
            }
    }
}

void DrawKey(const input::KeyLayout& keys, input::Control control, int w, int h, uint8_t* out) {
    Canvas c;
    Single(c, Shown(keys, control));
    Put(c, w, h, out, w);
}

}  // namespace dw3
