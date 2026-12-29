// keyboard and mouse play: a virtual controller merged into port 1's report, rebound in the settings window
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include <imgui.h>
#include <imgui_internal.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"

namespace input {

namespace {

// the mouse wheel as two keys of its own, Windows leaves these codes unassigned: a notch is a short press
constexpr uint8_t kWheelUp = 0x0E, kWheelDown = 0x0F;

// playing: WASD the left stick, arrows the d-pad, J I L K the face buttons as the pad's diamond (X left, Y top,
// B right, A bottom), left and right click X and Y
constexpr KeyLayout kSdkKeys = [] {
    KeyLayout l{};
    auto set = [&](Control c, uint8_t a, uint8_t b = 0) {
        l.keys[c][0] = a;
        l.keys[c][1] = b;
    };
    set(kDpadUp, VK_UP);
    set(kDpadDown, VK_DOWN);
    set(kDpadLeft, VK_LEFT);
    set(kDpadRight, VK_RIGHT);
    set(kStart, VK_RETURN);
    set(kBack, VK_TAB);
    set(kLeftThumb, 'Q');
    set(kRightThumb, 'E');
    set(kA, 'K');
    set(kB, 'L');
    set(kX, 'J', VK_LBUTTON);
    set(kY, 'I', VK_RBUTTON);
    set(kBlack, 'O');
    set(kWhite, 'U');
    set(kLeftTrigger, VK_LSHIFT);
    set(kRightTrigger, VK_SPACE);
    set(kLeftStickUp, 'W');
    set(kLeftStickDown, 'S');
    set(kLeftStickLeft, 'A');
    set(kLeftStickRight, 'D');
    return l;
}();

// menus: arrows and the wheel the d-pad, left click / Space confirm (A), right click / Backspace cancel (B), Enter
// Start, Esc Back, Tab X, Q and E the triggers
constexpr KeyLayout kSdkMenuKeys = [] {
    KeyLayout l{};
    auto set = [&](Control c, uint8_t a, uint8_t b = 0) {
        l.keys[c][0] = a;
        l.keys[c][1] = b;
    };
    set(kDpadUp, VK_UP, kWheelUp);
    set(kDpadDown, VK_DOWN, kWheelDown);
    set(kDpadLeft, VK_LEFT);
    set(kDpadRight, VK_RIGHT);
    set(kStart, VK_RETURN);
    set(kBack, VK_ESCAPE);
    set(kA, VK_LBUTTON, VK_SPACE);
    set(kB, VK_RBUTTON, VK_BACK);
    set(kX, VK_TAB);
    set(kLeftTrigger, 'Q');
    set(kRightTrigger, 'E');
    return l;
}();

// the settings file's names
constexpr const char* kControlKeys[kControlCount] = {
    "dpad_up", "dpad_down", "dpad_left", "dpad_right", "start", "back", "left_thumb", "right_thumb",
    "a", "b", "x", "y", "black", "white", "left_trigger", "right_trigger",
    "left_stick_up", "left_stick_down", "left_stick_left", "left_stick_right",
    "right_stick_up", "right_stick_down", "right_stick_left", "right_stick_right"};
constexpr const char* kControlNames[kControlCount] = {
    "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Start", "Back", "Left stick click", "Right stick click",
    "A", "B", "X", "Y", "Black", "White", "Left trigger", "Right trigger",
    "Left stick up", "Left stick down", "Left stick left", "Left stick right",
    "Right stick up", "Right stick down", "Right stick left", "Right stick right"};

struct Settings {
    bool enabled = true;
    bool mouse_look = false;          // the mouse's movement moves the right stick, the cursor hidden in the window
    uint32_t mouse_sensitivity = 100;  // percent
    bool mouse_invert = false;        // mouse up is right stick down
    KeyLayout keys{};       // playing
    KeyLayout menu_keys{};  // in the game's menus (GameInfo::in_menu)
    bool loaded = false;
};
Settings g_set;

HWND g_hwnd = nullptr;
std::atomic<bool> g_active{false};   // the game window is in front and no settings window is up
std::atomic<bool> g_captured{false};  // mouse look holds the cursor
std::atomic<bool> g_wanted{false};    // a game feature wants mouse look too (MouseLookWanted)
bool g_hidden = false;                // the cursor is hidden over the game (window thread)
std::atomic<int> g_wheel[2] = {};     // wheel notches up and down not yet pressed
int g_wheel_rest = 0;                 // part of a notch from a fine-stepped wheel
std::atomic<int> g_dx{0}, g_dy{0};    // raw mouse movement not yet read
std::atomic<bool> g_aim_wanted{false};  // a game reads the mouse for its own aiming (MouseAimWanted)
std::atomic<int> g_adx{0}, g_ady{0};  // raw mouse movement for that aiming
std::atomic<uint64_t> g_aim_ms{0};    // when the game last took it (GetTickCount64)
std::atomic<bool> g_menu{false};      // the game is in a menu (GameInfo::in_menu, read on the game's threads)
std::atomic<uint64_t> g_pointer_ms{0};  // when the mouse was last used in a menu, 0 once a key or controller was
std::atomic<bool> g_focus_click{false};  // a click brought the window to the front: not the menu's click
std::atomic<uint32_t> g_moves{0}, g_clicks{0};  // the mouse's movements and left clicks in menus (MenuPointer)
std::atomic<uint64_t> g_click_taken_ms{0};  // when MenuClickTaken was last called
std::atomic<bool> g_capturing{false};       // a page waits for a key (CaptureKeys)
std::atomic<bool> g_capture_done{false};    // ... no longer: what is held counts from its next press
constexpr uint64_t kPointerMs = 3000;  // the pointer stays this long after the mouse's last use
constexpr UINT_PTR kTimer = 0x4B42;   // "KB"

STICKYKEYS g_sticky{sizeof(STICKYKEYS)};
FILTERKEYS g_filter{sizeof(FILTERKEYS)};
bool g_access_saved = false, g_access_off = false;

const KeyLayout& Keys() {
    if (!g_set.loaded) {
        g_set.keys = DefaultKeys();
        g_set.menu_keys = DefaultKeys(true);
        g_set.loaded = true;
    }
    return g_set.keys;
}

// Shift pressed 5 times (guard) asks to turn sticky keys on, and right Shift held 8 seconds filter keys: those
// shortcuts are off while the game window is in front, unless the player uses the feature; as it was on leaving
void AccessibilityShortcuts(bool off) {
    if (!g_access_saved) {
        SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(g_sticky), &g_sticky, 0);
        SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(g_filter), &g_filter, 0);
        g_access_saved = true;
        std::atexit([] { AccessibilityShortcuts(false); });
    }
    if (off == g_access_off) return;
    g_access_off = off;
    STICKYKEYS sk = g_sticky;
    FILTERKEYS fk = g_filter;
    if (off) {
        if (!(sk.dwFlags & SKF_STICKYKEYSON)) sk.dwFlags &= ~(SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY);
        if (!(fk.dwFlags & FKF_FILTERKEYSON)) fk.dwFlags &= ~(FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY);
    }
    // not written to the user's profile (no SPIF_UPDATEINIFILE): a crash leaves it so only until sign-out
    SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof(sk), &sk, 0);
    SystemParametersInfoW(SPI_SETFILTERKEYS, sizeof(fk), &fk, 0);
}

// a settings or debug window is up (window thread, ImGui's windows read under the UI lock)
bool OverlayUp() {
    std::lock_guard lock(app::UiLock());
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return false;
    for (ImGuiWindow* w : g->Windows)
        if (w->WasActive && !w->Hidden && !w->IsFallbackWindow && !(w->Flags & ImGuiWindowFlags_ChildWindow)) return true;
    return false;
}

// the cursor's middle of the game's picture, on screen
RECT ClientMiddle() {
    RECT r;
    GetClientRect(g_hwnd, &r);
    POINT c{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    ClientToScreen(g_hwnd, &c);
    return RECT{c.x, c.y, c.x + 1, c.y + 1};
}

bool CursorOverPicture() {
    POINT p;
    RECT r;
    return GetCursorPos(&p) && ScreenToClient(g_hwnd, &p) && GetClientRect(g_hwnd, &r) && PtInRect(&r, p);
}

// window thread: whether the keyboard plays; the cursor is hidden over the game's picture unless a settings or
// debug window is up or the mouse is in use in a menu, and mouse look and aiming hold it in the middle while playing
void Update() {
    bool front = g_hwnd && GetForegroundWindow() == g_hwnd && !IsIconic(g_hwnd);
    bool active = front && !OverlayUp();
    g_active = active;
    AccessibilityShortcuts(front && g_set.enabled);
    bool menu = g_menu && g_set.enabled;
    bool capture = active && !menu && g_set.enabled && (g_set.mouse_look || g_wanted || g_aim_wanted);
    if (capture != g_captured) {
        g_captured = capture;
        if (!capture) {
            ClipCursor(nullptr);
            g_dx = 0;
            g_dy = 0;
        }
    }
    if (capture) {  // again each time: a moved or resized window
        RECT clip = ClientMiddle();
        ClipCursor(&clip);
    }
    uint64_t used = g_pointer_ms;
    bool pointer = menu && used && GetTickCount64() - used < kPointerMs;
    bool hide = active && (capture || (!pointer && CursorOverPicture()));
    if (hide != g_hidden) {
        g_hidden = hide;
        ShowCursor(hide ? FALSE : TRUE);
    }
}

// a wheel notch as a press of 60 ms and a let-go of 40 ms, so a game reading once a frame sees each one; Poll's lock
bool WheelHeld(int dir) {
    static uint64_t until[2] = {};
    static bool on[2] = {};
    uint64_t now = GetTickCount64();
    if (on[dir]) {
        if (now < until[dir]) return true;
        on[dir] = false;
        until[dir] = now + 40;
    }
    if (now < until[dir] || g_wheel[dir].load() <= 0) return false;
    g_wheel[dir]--;
    on[dir] = true;
    until[dir] = now + 60;
    return true;
}

bool Down(uint8_t vk) {
    if (!vk) return false;
    if (vk == kWheelUp || vk == kWheelDown) return WheelHeld(vk == kWheelDown);
    if (vk >= VK_LBUTTON && vk <= VK_XBUTTON2 && vk != VK_CANCEL) {
        // mouse buttons count over the game's picture only (not its title bar or borders), or while mouse look holds it
        if (!g_captured && !CursorOverPicture()) return false;
    }
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// keys held while a settings window was up or the game was in the background (Enter or a click that closed it)
// count from their next press; Poll's lock
std::bitset<256> g_blocked;

bool Held(const KeyLayout& l, Control c) {
    bool held = false;
    for (uint8_t vk : l.keys[c]) {
        bool down = Down(vk);
        if (g_blocked.test(vk)) {
            if (!down) g_blocked.reset(vk);
            continue;
        }
        held |= down;
    }
    return held;
}

// the mouse's speed as the right stick: full tilt at about 1500 counts a second at 100%, past the games' dead zone
// as soon as it moves
void MouseStick(int16_t& rx, int16_t& ry) {
    static LARGE_INTEGER freq{}, last{};
    static float sx = 0, sy = 0;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    double dt = double(now.QuadPart - last.QuadPart) / double(freq.QuadPart);
    if (dt >= 0.008) {  // Poll runs on several threads at their own pace: the speed over at least 8 ms
        last = now;
        if (GetTickCount64() - g_aim_ms < 100) {  // the game aims with the mouse now: no stick from it
            g_dx = 0;
            g_dy = 0;
        }
        dt = std::min(dt, 0.1);
        float scale = float(g_set.mouse_sensitivity) / 100.0f / 1500.0f;
        auto tilt = [](float v) {
            constexpr float kDead = 0.25f;
            if (std::fabs(v) < 1e-4f) return 0.0f;
            return std::copysign(std::min(kDead + (1.0f - kDead) * std::fabs(v), 1.0f), v);
        };
        sx = tilt(float(g_dx.exchange(0) / dt) * scale);
        sy = tilt(float(g_dy.exchange(0) / dt) * scale);
    }
    if (sx == 0 && sy == 0) return;
    rx = int16_t(std::lround(sx * 32767));
    ry = int16_t(std::lround((g_set.mouse_invert ? sy : -sy) * 32767));  // mouse y is down, the stick's up
}

// names in the settings file and the rebind window
struct KeyName {
    uint8_t vk;
    const char* name;
};
constexpr KeyName kKeyNames[] = {
    {VK_LBUTTON, "MouseLeft"}, {VK_RBUTTON, "MouseRight"}, {VK_MBUTTON, "MouseMiddle"}, {VK_XBUTTON1, "Mouse4"},
    {VK_XBUTTON2, "Mouse5"}, {kWheelUp, "WheelUp"}, {kWheelDown, "WheelDown"}, {VK_BACK, "Backspace"}, {VK_TAB, "Tab"}, {VK_RETURN, "Enter"}, {VK_PAUSE, "Pause"},
    {VK_CAPITAL, "CapsLock"}, {VK_ESCAPE, "Escape"}, {VK_SPACE, "Space"}, {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"},
    {VK_END, "End"}, {VK_HOME, "Home"}, {VK_LEFT, "Left"}, {VK_UP, "Up"}, {VK_RIGHT, "Right"}, {VK_DOWN, "Down"},
    {VK_INSERT, "Insert"}, {VK_DELETE, "Delete"}, {VK_MULTIPLY, "NumpadMultiply"}, {VK_ADD, "NumpadAdd"},
    {VK_SUBTRACT, "NumpadSubtract"}, {VK_DECIMAL, "NumpadDecimal"}, {VK_DIVIDE, "NumpadDivide"},
    {VK_LSHIFT, "LShift"}, {VK_RSHIFT, "RShift"}, {VK_LCONTROL, "LCtrl"}, {VK_RCONTROL, "RCtrl"}, {VK_LMENU, "LAlt"},
    {VK_RMENU, "RAlt"}, {VK_OEM_1, "Semicolon"}, {VK_OEM_PLUS, "Equals"}, {VK_OEM_COMMA, "Comma"},
    {VK_OEM_MINUS, "Minus"}, {VK_OEM_PERIOD, "Period"}, {VK_OEM_2, "Slash"}, {VK_OEM_3, "Grave"},
    {VK_OEM_4, "LBracket"}, {VK_OEM_5, "Backslash"}, {VK_OEM_6, "RBracket"}, {VK_OEM_7, "Quote"},
    {VK_OEM_102, "OEM102"}};

std::string KeyToName(uint8_t vk) {
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Numpad" + std::to_string(vk - VK_NUMPAD0);
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    for (const KeyName& k : kKeyNames)
        if (k.vk == vk) return k.name;
    char hex[8];
    std::snprintf(hex, sizeof(hex), "VK_%02X", vk);
    return hex;
}

uint8_t NameToKey(const std::string& n) {
    if (n.size() == 1 && ((n[0] >= '0' && n[0] <= '9') || (n[0] >= 'A' && n[0] <= 'Z'))) return uint8_t(n[0]);
    for (int vk = 1; vk < 256; vk++)
        if (KeyToName(uint8_t(vk)) == n) return uint8_t(vk);
    return 0;
}

// keys the window keeps (settings, mods, capture) or that are only the either-side twins of a bindable one
bool Bindable(int vk) {
    switch (vk) {
        case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LWIN: case VK_RWIN: case VK_APPS:
        case VK_F1: case VK_F2: case VK_F3: case VK_SNAPSHOT: case VK_CANCEL:
            return false;
    }
    return vk > 0 && vk < 0xFF;
}

}  // namespace

bool HasMenuKeys() { return app::kGame.in_menu != nullptr; }

const KeyLayout& DefaultKeys(bool menu) {
    if (menu) return app::kGame.menu_keys ? *app::kGame.menu_keys : kSdkMenuKeys;
    return app::kGame.keys ? *app::kGame.keys : kSdkKeys;
}

const KeyLayout& CurrentKeys(bool menu) {
    Keys();
    return menu && HasMenuKeys() ? g_set.menu_keys : g_set.keys;
}

void Window(void* hwnd) {
    g_hwnd = static_cast<HWND>(hwnd);
    RAWINPUTDEVICE mouse{0x01, 0x02, 0, g_hwnd};  // generic desktop, mouse: its movement for mouse look
    if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) LOGW("input: no raw mouse input (%lu)", GetLastError());
    SetTimer(g_hwnd, kTimer, 50, nullptr);
    Keys();
    LOGI("input: keyboard as controller 1 %s%s", g_set.enabled ? "on" : "off",
         g_set.enabled && g_set.mouse_look ? ", mouse look" : "");
}

bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp) {
    if (hwnd != g_hwnd) return false;
    if (g_active && g_set.enabled) {  // a press in the game (not the window's own keys, nor a held key's repeats)
        bool key = (msg == WM_KEYDOWN && !(wp >= VK_F1 && wp <= VK_F12)) || (msg == WM_SYSKEYDOWN && wp == VK_MENU);
        if ((key && !(lp & (1 << 30))) || msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN ||
            msg == WM_XBUTTONDOWN || msg == WM_MOUSEWHEEL)
            NoteKeyboardUsed();
        if (key) g_pointer_ms = 0;
    }
    switch (msg) {
        case WM_TIMER:
            if (wp != kTimer) return false;
            Update();
            return true;
        case WM_ACTIVATE:
            g_focus_click = LOWORD(wp) == WA_CLICKACTIVE;
            Update();
            return false;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MOUSEMOVE: {  // the cursor shown or hidden as soon as it comes over the picture
            static LPARAM at = -1;  // Windows also sends moves that go nowhere
            if (g_menu && (msg != WM_MOUSEMOVE || lp != at)) {
                g_pointer_ms = GetTickCount64();
                if (msg == WM_MOUSEMOVE) g_moves++;
                if (msg == WM_LBUTTONDOWN && !g_focus_click) g_clicks++;
            }
            at = lp;
            Update();
            return false;
        }
        case WM_SIZE:
        case WM_MOVE:
            Update();
            return false;
        case WM_MOUSEWHEEL: {
            if (!g_active || !g_set.enabled) {
                g_wheel_rest = 0;
                return false;
            }
            if (g_menu) g_pointer_ms = GetTickCount64();
            g_wheel_rest += GET_WHEEL_DELTA_WPARAM(wp);
            for (; g_wheel_rest >= WHEEL_DELTA; g_wheel_rest -= WHEEL_DELTA)
                if (g_wheel[0] < 4) g_wheel[0]++;
            for (; g_wheel_rest <= -WHEEL_DELTA; g_wheel_rest += WHEEL_DELTA)
                if (g_wheel[1] < 4) g_wheel[1]++;
            return false;
        }
        case WM_DESTROY:
            KillTimer(g_hwnd, kTimer);
            ClipCursor(nullptr);
            AccessibilityShortcuts(false);
            return false;
        case WM_INPUT: {
            if (!g_captured) return false;
            RAWINPUT ri;
            UINT size = sizeof(ri);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) !=
                    UINT(-1) &&
                ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                g_dx += ri.data.mouse.lLastX;
                g_dy += ri.data.mouse.lLastY;
                g_adx += ri.data.mouse.lLastX;
                g_ady += ri.data.mouse.lLastY;
            }
            return false;  // DefWindowProc cleans up
        }
    }
    return false;
}

bool KeyboardOn() { return g_set.enabled; }

void MouseLookWanted(bool on) { g_wanted = on; }

void MouseAimWanted(bool on) { g_aim_wanted = on; }

bool TakeMouseAim(int& dx, int& dy, float& degrees_per_count) {
    uint64_t now = GetTickCount64(), last = g_aim_ms.exchange(now);
    dx = g_adx.exchange(0);
    dy = g_ady.exchange(0);
    if (!g_captured || now - last > 100) dx = dy = 0;  // a new aim: what moved before it is not its
    if (g_set.mouse_invert) dy = -dy;
    // 0.03 degrees a count at 100% (an 800 dpi mouse: about 24 degrees an inch)
    degrees_per_count = 0.03f * float(g_set.mouse_sensitivity) / 100.0f;
    return dx || dy;
}

void MenuClickTaken() { g_click_taken_ms = GetTickCount64(); }

bool MenuPointer(Pointer& p, bool resting) {
    p.moves = g_moves;
    p.clicks = g_clicks;
    uint64_t used = g_pointer_ms;
    if (!g_hwnd || !g_active || !g_menu || !g_set.enabled) return false;
    if (!resting && (!used || GetTickCount64() - used >= kPointerMs)) return false;
    POINT at;
    RECT r;
    if (!GetCursorPos(&at) || !ScreenToClient(g_hwnd, &at) || !GetClientRect(g_hwnd, &r)) return false;
    // the picture in the window, as D3D12Backend::BlitFrame places it
    float w = float(r.right), h = float(r.bottom), aspect = app::Widescreen() ? 16.0f / 9.0f : 4.0f / 3.0f;
    float vw = std::min(w, h * aspect), vh = vw / aspect;
    if (vw < 1 || vh < 1) return false;
    p.x = (float(at.x) - (w - vw) / 2) * 640.0f / vw;
    p.y = (float(at.y) - (h - vh) / 2) * 480.0f / vh;
    return p.x >= 0 && p.x < 640 && p.y >= 0 && p.y < 480;
}

void KeyboardInto(Pad& p) {
    p.connected = true;  // controller 1 is there for keyboard-only play
    if (!g_hwnd) return;
    Keys();
    static bool was_menu = false;
    bool menu = app::kGame.in_menu && app::kGame.in_menu();
    g_menu = menu;
    if (p.buttons || std::any_of(p.analog, p.analog + 8, [](uint8_t v) { return v > 64; }) ||
        std::max({std::abs(int(p.lx)), std::abs(int(p.ly)), std::abs(int(p.rx)), std::abs(int(p.ry))}) > 16000)
        g_pointer_ms = 0;  // the controller took over from the mouse
    if (g_focus_click.exchange(false) && menu)
        for (int vk : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON})
            if (GetAsyncKeyState(vk) & 0x8000) g_blocked.set(size_t(vk));
    // in the background, under a settings window, or the layout just changed (a menu's click starting a battle):
    // what is held counts from its next press
    if (!g_active || menu != was_menu) {
        was_menu = menu;
        for (const KeyLayout* layout : {&g_set.keys, &g_set.menu_keys})
            for (const auto& keys : layout->keys)
                for (uint8_t vk : keys)
                    if (vk && (GetAsyncKeyState(vk) & 0x8000)) g_blocked.set(vk);
        if (!g_active) return;
    }
    if (const bool capturing = g_capturing; capturing || g_capture_done.exchange(false)) {
        for (int vk = 1; vk < 256; vk++)
            if (GetAsyncKeyState(vk) & 0x8000) g_blocked.set(size_t(vk));
        if (capturing) return;
    }
    static bool was_left = false;   // a click the game takes itself is no button until let go
    bool left = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (menu && left && !was_left && GetTickCount64() - g_click_taken_ms < 100) g_blocked.set(VK_LBUTTON);
    was_left = left;
    const KeyLayout& l = menu ? g_set.menu_keys : g_set.keys;
    for (int c = 0; c < 8; c++)
        if (Held(l, Control(c))) p.buttons |= uint16_t(1u << c);
    for (int c = 8; c < 16; c++)
        if (Held(l, Control(c))) p.analog[c - 8] = 0xFF;
    // a stick's keys win over the controller's stick; opposite keys together are the middle
    auto stick = [&](Control neg, Control pos, int16_t& axis) {
        int v = int(Held(l, pos)) - int(Held(l, neg));
        if (v) axis = int16_t(v > 0 ? 32767 : -32768);
    };
    stick(kLeftStickLeft, kLeftStickRight, p.lx);
    stick(kLeftStickDown, kLeftStickUp, p.ly);
    stick(kRightStickLeft, kRightStickRight, p.rx);
    stick(kRightStickDown, kRightStickUp, p.ry);
    if (g_captured) MouseStick(p.rx, p.ry);
}

bool SetKey(bool menu, Control c, int slot, uint8_t vk) {
    Keys();
    if (slot < 0 || slot >= kKeysPerControl || (vk && !Bindable(vk))) return false;
    KeyLayout l = menu ? g_set.menu_keys : g_set.keys;
    const uint8_t had = l.keys[c][slot];
    for (auto& keys : l.keys)
        for (uint8_t& k : keys)
            if (vk && k == vk) k = had;
    l.keys[c][slot] = vk;
    if (menu)
        for (Control need : {kDpadUp, kDpadDown, kDpadLeft, kDpadRight, kA, kB})
            if (std::none_of(std::begin(l.keys[need]), std::end(l.keys[need]), [](uint8_t k) { return k != 0; }))
                return false;
    (menu ? g_set.menu_keys : g_set.keys) = l;
    return true;
}

void ResetKeys(bool menu) {
    Keys();
    (menu ? g_set.menu_keys : g_set.keys) = DefaultKeys(menu);
}

const char* KeyText(uint8_t vk) {
    static std::string text[256];
    std::string& t = text[vk];
    if (!t.empty()) return t.c_str();
    constexpr KeyName kText[] = {
        {0, "None"}, {VK_LBUTTON, "Left Click"}, {VK_RBUTTON, "Right Click"}, {VK_MBUTTON, "Middle Click"},
        {VK_XBUTTON1, "Mouse 4"}, {VK_XBUTTON2, "Mouse 5"}, {kWheelUp, "Wheel Up"}, {kWheelDown, "Wheel Down"},
        {VK_CAPITAL, "Caps Lock"}, {VK_PRIOR, "Page Up"}, {VK_NEXT, "Page Down"}, {VK_LEFT, "Left Arrow"},
        {VK_UP, "Up Arrow"}, {VK_RIGHT, "Right Arrow"}, {VK_DOWN, "Down Arrow"}, {VK_MULTIPLY, "Num *"},
        {VK_ADD, "Num +"}, {VK_SUBTRACT, "Num -"}, {VK_DECIMAL, "Num ."}, {VK_DIVIDE, "Num /"},
        {VK_LSHIFT, "Left Shift"}, {VK_RSHIFT, "Right Shift"}, {VK_LCONTROL, "Left Ctrl"},
        {VK_RCONTROL, "Right Ctrl"}, {VK_LMENU, "Left Alt"}, {VK_RMENU, "Right Alt"}};
    for (const KeyName& k : kText)
        if (k.vk == vk) return (t = k.name).c_str();
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return (t = "Num " + std::to_string(vk - VK_NUMPAD0)).c_str();
    if (vk >= VK_OEM_1) {   // a sign, as the keyboard's language has it there
        const UINT ch = MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7FFF;
        if (ch > 0x20 && ch < 0x7F) return (t = std::string(1, char(ch))).c_str();
    }
    return (t = KeyToName(vk)).c_str();
}

namespace {
std::bitset<256> g_held_before;   // down as the wait began: counts once let go (the page's thread)
}

void CaptureKeys(bool on) {
    if (on) {
        for (int vk = 1; vk < 256; vk++) g_held_before.set(size_t(vk), (GetAsyncKeyState(vk) & 0x8000) != 0);
    } else {
        g_capture_done = true;
    }
    g_wheel[0] = g_wheel[1] = 0;
    g_capturing = on;
}

uint8_t CapturedKey() {
    if (!g_capturing || !g_active) return 0;
    if (g_wheel[0].exchange(0) > 0) return kWheelUp;
    if (g_wheel[1].exchange(0) > 0) return kWheelDown;
    for (int vk = 1; vk < 256; vk++) {
        if (!(GetAsyncKeyState(vk) & 0x8000)) {
            g_held_before.reset(size_t(vk));
            continue;
        }
        if (g_held_before.test(size_t(vk)) || !Bindable(vk)) continue;
        if (vk <= VK_XBUTTON2 && !CursorOverPicture()) continue;   // (a click on the window's title bar)
        return uint8_t(vk);
    }
    return 0;
}

uint32_t& MouseSensitivity() { return g_set.mouse_sensitivity; }
bool& MouseInvert() { return g_set.mouse_invert; }

void LoadKeys(const void* table) {
    const auto& t = *static_cast<const toml::table*>(table);
    Keys();
    const toml::table* k = t["keyboard"].as_table();
    if (!k) return;
    g_set.enabled = (*k)["enabled"].value_or(g_set.enabled);
    g_set.mouse_look = (*k)["mouse_look"].value_or(g_set.mouse_look);
    g_set.mouse_sensitivity = std::clamp((*k)["mouse_sensitivity"].value_or(g_set.mouse_sensitivity), 10u, 1000u);
    g_set.mouse_invert = (*k)["mouse_invert"].value_or(g_set.mouse_invert);
    // a control the file names takes its keys (an empty list: none); the others keep the defaults
    auto read = [](const toml::table& from, KeyLayout& l) {
        for (int c = 0; c < kControlCount; c++) {
            const toml::array* a = from[kControlKeys[c]].as_array();
            if (!a) continue;
            int n = 0;
            uint8_t keys[kKeysPerControl] = {};
            for (const auto& e : *a)
                if (auto s = e.value<std::string>(); s && n < kKeysPerControl)
                    if (uint8_t vk = NameToKey(*s); vk && Bindable(vk)) keys[n++] = vk;
            std::memcpy(l.keys[c], keys, sizeof(keys));
        }
    };
    read(*k, g_set.keys);
    if (const toml::table* m = (*k)["menu"].as_table()) read(*m, g_set.menu_keys);
}

void SaveKeys(void* table) {
    auto& t = *static_cast<toml::table*>(table);
    const KeyLayout& l = Keys();
    toml::table k{{"enabled", g_set.enabled},
                  {"mouse_look", g_set.mouse_look},
                  {"mouse_sensitivity", int64_t(g_set.mouse_sensitivity)},
                  {"mouse_invert", g_set.mouse_invert}};
    auto write = [](const KeyLayout& from, toml::table& to) {
        for (int c = 0; c < kControlCount; c++) {
            toml::array a;
            for (uint8_t vk : from.keys[c])
                if (vk) a.push_back(KeyToName(vk));
            to.insert(kControlKeys[c], std::move(a));
        }
    };
    write(l, k);
    if (HasMenuKeys()) {
        toml::table m;
        write(g_set.menu_keys, m);
        k.insert("menu", std::move(m));
    }
    t.insert_or_assign("keyboard", std::move(k));
}

bool KeyboardUi(bool* open) {
    if (!*open) return false;
    bool changed = false;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin("Keyboard and mouse", open,
                      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return false;
    }
    if (ImGui::Checkbox("Play with keyboard and mouse (as controller 1)", &g_set.enabled)) changed = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The keys below press controller 1's buttons, together with a controller plugged in as 1.\n"
                          "With no controller plugged in, controller 1 is still there for the keyboard.\n"
                          "F1, F2 and F3 stay the window's own.");
    if (ImGui::Checkbox("Mouse look: the mouse moves the right stick", &g_set.mouse_look)) changed = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The cursor is hidden and held in the window while you play; it comes back while a settings\n"
                          "window is open or the game is in the background. Only games that use the right stick react.");
    if (g_set.mouse_look || g_wanted) {
        int sens = int(g_set.mouse_sensitivity);
        ImGui::SetNextItemWidth(200);
        if (ImGui::SliderInt("Mouse sensitivity", &sens, 10, 400, "%d%%")) {
            g_set.mouse_sensitivity = uint32_t(sens);
            changed = true;
        }
        if (ImGui::Checkbox("Invert mouse up and down", &g_set.mouse_invert)) changed = true;
    }

    // two layouts when the game tells its menus apart: playing and menus
    static int tab = 0;
    if (HasMenuKeys()) {
        ImGui::Spacing();
        if (ImGui::RadioButton("Playing", tab == 0)) tab = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("Menus", tab == 1)) tab = 1;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Keys used while the game is in a menu (for Dynasty Warriors 3 also the battle's pause\n"
                              "screen). Playing keys do nothing there, and menu keys do nothing while playing.");
    } else {
        tab = 0;
    }
    KeyLayout& layout = tab ? g_set.menu_keys : g_set.keys;

    // click a key's box, then press a key or turn the wheel, or pick a mouse button; right click clears it
    static int capture_control = -1, capture_slot = 0;
    static std::bitset<256> held_at_start;
    float box = ImGui::GetFontSize() * 8;
    bool open_popup = false;
    if (ImGui::BeginTable("keys", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
        for (int c = 0; c < kControlCount; c++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kControlNames[c]);
            for (int s = 0; s < kKeysPerControl; s++) {
                ImGui::TableNextColumn();
                uint8_t vk = layout.keys[c][s];
                std::string label = (vk ? KeyToName(vk) : std::string("-")) + "##" + std::to_string(c * 4 + s);
                if (ImGui::Button(label.c_str(), ImVec2(box, 0))) {
                    capture_control = c;
                    capture_slot = s;
                    held_at_start.reset();
                    for (int k = 1; k < 256; k++)
                        if (GetAsyncKeyState(k) & 0x8000) held_at_start.set(size_t(k));
                    open_popup = true;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && vk) {
                    layout.keys[c][s] = 0;
                    changed = true;
                }
            }
        }
        ImGui::EndTable();
    }
    if (open_popup) ImGui::OpenPopup("Press a key");
    // no keyboard navigation in the popup: Space and Enter are keys to bind, not its buttons
    if (ImGui::BeginPopupModal("Press a key", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoNavInputs)) {
        int bind = 0;
        bool cancel = capture_control < 0;
        if (!cancel) {
            ImGui::Text("Press a key or turn the mouse wheel for %s,", kControlNames[capture_control]);
            ImGui::TextUnformatted("or pick a mouse button:");
            constexpr std::pair<uint8_t, const char*> kMouse[] = {{VK_LBUTTON, "Left click"},
                                                                  {VK_RBUTTON, "Right click"},
                                                                  {VK_MBUTTON, "Middle click"},
                                                                  {VK_XBUTTON1, "Mouse 4 (back)"},
                                                                  {VK_XBUTTON2, "Mouse 5 (forward)"}};
            for (size_t i = 0; i < std::size(kMouse); i++) {
                if (i) ImGui::SameLine();
                if (ImGui::Button(kMouse[i].second)) bind = kMouse[i].first;
            }
            if (ImGui::Button("Cancel")) cancel = true;
            // keys only: the mouse's buttons are the popup's own
            int wheel = io.MouseWheel > 0 ? kWheelUp : io.MouseWheel < 0 ? kWheelDown : 0;
            for (int k = 1; k < 256 && !bind && !cancel; k++) {
                if (k >= VK_LBUTTON && k <= VK_XBUTTON2) continue;
                bool down = k == wheel || (GetAsyncKeyState(k) & 0x8000) != 0;
                if (!down) {
                    held_at_start.reset(size_t(k));  // let go since the click: a new press counts
                    continue;
                }
                if (!held_at_start.test(size_t(k)) && Bindable(k)) bind = k;
            }
        }
        if (bind) {
            uint8_t (&slots)[kKeysPerControl] = layout.keys[capture_control];
            slots[capture_slot] = uint8_t(bind);
            for (int s = 0; s < kKeysPerControl; s++)  // once per control
                if (s != capture_slot && slots[s] == bind) slots[s] = 0;
            changed = true;
        }
        if (bind || cancel) {
            capture_control = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::Button(tab ? "Default menu keys" : "Default keys")) {
        layout = DefaultKeys(tab == 1);
        changed = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Click a box and press a key; right click clears it.");
    ImGui::End();
    return changed;
}

}  // namespace input
