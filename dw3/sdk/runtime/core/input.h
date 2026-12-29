#pragma once
#include <cstdint>

namespace input {

// the console controller's report, analog buttons are 0-255
struct Pad {
    bool connected = false;
    uint16_t buttons = 0;  // dpad up/down/left/right, start, back, left thumb, right thumb
    uint8_t analog[8] = {};  // A B X Y black white left trigger right trigger
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

void Init();  // window thread, before boot; the game code window starts it earlier
uint16_t HeldOnAnyController();  // face buttons as XINPUT_GAMEPAD_A/B/X/Y masks, GameInfo::pad left out
// the controller on that port, then GameInfo::pad
Pad Poll(int port);
void Rumble(int port, uint16_t left, uint16_t right);
// the controller on that port is a PlayStation one (DualShock 3/4, DualSense), for button pictures
bool IsPlayStation(int port);
// the controller last pressed or moved, on any port (before any, the lowest port's) is a PlayStation one
bool LastUsedIsPlayStation();
// for button pictures: the keyboard or mouse was pressed after any controller (LastUsedIsPlayStation watches those: call
// it first), or no controller is plugged in; false with keyboard play off. The mouse's movement alone doesn't count.
bool KeyboardLastUsed();
void NoteKeyboardUsed();  // a key, click or wheel notch in the game window (keyboard.cpp)

// keyboard and mouse play (keyboard.cpp): a virtual controller merged into port 1's report; keys and mouse buttons
// press its buttons, triggers and sticks (a diagonal is full on both axes), and the mouse's movement can move its
// right stick. The first 8 controls are Pad::buttons' bits in order, the next 8 Pad::analog's.
enum Control : uint8_t {
    kDpadUp, kDpadDown, kDpadLeft, kDpadRight, kStart, kBack, kLeftThumb, kRightThumb,
    kA, kB, kX, kY, kBlack, kWhite, kLeftTrigger, kRightTrigger,
    kLeftStickUp, kLeftStickDown, kLeftStickLeft, kLeftStickRight,
    kRightStickUp, kRightStickDown, kRightStickLeft, kRightStickRight,
    kControlCount
};
inline constexpr int kKeysPerControl = 2;
// Windows virtual-key codes (VK_LBUTTON and the other mouse buttons too), 0 for none
struct KeyLayout {
    uint8_t keys[kControlCount][kKeysPerControl];
};
// playing: GameInfo::keys, else the SDK's (WASD, J I L K, Shift, Space, Enter); menus (GameInfo::in_menu says when):
// GameInfo::menu_keys, else the SDK's (arrows and wheel, left click / Space confirm, right click / Backspace cancel)
const KeyLayout& DefaultKeys(bool menu = false);
const KeyLayout& CurrentKeys(bool menu = false);  // as the player set them
void Window(void* hwnd);         // window thread, once the game window is up
// window thread, each message after ImGui's; true takes it
bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp);
// with keyboard play on: the keyboard has port 1 alone and the controllers the ports after it (off: shared port 1)
void PadsAfterKeyboard(bool on);
bool KeyboardOn();               // the keyboard is controller 1 (port 1 reports a controller)
void MouseLookWanted(bool on);   // a game feature uses the mouse as the right stick: mouse look on, as its setting
void MouseAimWanted(bool on);    // a game feature aims with the mouse itself (TakeMouseAim): the mouse is held for it
// the mouse's movement since the last call (y down; the keyboard window's invert applied) and the degrees a count is
// worth at its sensitivity; true when it moved. While a game takes it, mouse look's stick stays still.
bool TakeMouseAim(int& dx, int& dy, float& degrees_per_count);
// the mouse's pointer in the game's menus (GameInfo::in_menu), for a game that highlights what it points at
struct Pointer {
    float x = 0, y = 0;             // in the picture, 0-640 and 0-480 (the 16:9 picture's full width is 640 too)
    uint32_t moves = 0, clicks = 0;  // movements and left clicks so far: act on a new one, a resting mouse is no choice
};
// false outside menus and while a key, a controller or nothing was used last, or off the picture
// (resting: also then, wherever the mouse lies: for a click, which a hidden pointer makes too)
bool MenuPointer(Pointer& p, bool resting = false);
// the pointer is over something a click works itself: a left click begun in the next moment isn't the menus' confirm
void MenuClickTaken();
void KeyboardInto(Pad& pad);     // the keyboard's controls merged into port 1's report (Poll calls it)
// a game's own page for the keys (as the rebind window below). A key set where another control of the layout has it
// changes places with it, so that no key does two things; false, with nothing changed, when that would leave a control
// the menus can't do without (their directions, A and B) with no key. vk 0 clears the slot, by the same rule
bool SetKey(bool menu, Control c, int slot, uint8_t vk);
void ResetKeys(bool menu);
// a key's name to read ("Left Shift", "Left Click", ";" as the keyboard has it), "None" for 0
const char* KeyText(uint8_t vk);
// waiting for a key: from CaptureKeys(true) the keyboard and mouse press nothing in the game, and CapturedKey is the
// key, mouse button or wheel notch pressed since (0: none yet). CaptureKeys(false) once done: what is still held
// counts from its next press
void CaptureKeys(bool on);
uint8_t CapturedKey();
uint32_t& MouseSensitivity();    // percent, 10 to 1000: mouse look's and TakeMouseAim's
bool& MouseInvert();
// the settings file's [keyboard] table; toml::table
void LoadKeys(const void* table);
void SaveKeys(void* table);
// the rebind window, inside an ImGui frame; true when a setting changed (the caller saves)
bool KeyboardUi(bool* open);

}  // namespace input
