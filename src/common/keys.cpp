// The player's keys: what they are bound to, what is held, and the KEYBOARD page of the settings panel.
//
// The window's messages say what goes down and comes up, by the key's place on the keyboard, so that W A S D are the same
// four keys on every layout. A key keeps the meaning it was pressed with until it is let go: the Escape that pauses does
// not also back out, a click that closes a menu does not fire.
//
// The actions, their default keys, the steps of the walking speed and the wheel are SCDA-XBERecomp's, src/core/input.cpp
// (TGP482, Joshhhuaaa, MIT), given to the buttons of this game.
#include "common/keys.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <span>
#include <string_view>
#include <utility>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "app/panel.h"
#include "common/mouse.h"
#include "common/port.h"
#include "core/input.h"

#ifndef _WIN32
namespace app {
char32_t KeyCharacter(int code);  // window_linux.cpp: what the player's layout has on the key with this scan code
}
#endif

namespace keys {

namespace {

#ifndef _WIN32
// what the window gives, by Windows' numbers (window_linux.cpp)
enum : uint32_t {
    WM_SIZE = 0x0005, WM_SETFOCUS = 0x0007, WM_KILLFOCUS = 0x0008, WM_MOUSEACTIVATE = 0x0021, WM_KEYDOWN = 0x0100,
    WM_KEYUP = 0x0101, WM_CHAR = 0x0102, WM_SYSKEYDOWN = 0x0104, WM_SYSKEYUP = 0x0105, WM_SYSCHAR = 0x0106,
    WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202, WM_RBUTTONDOWN = 0x0204, WM_RBUTTONUP = 0x0205,
    WM_MBUTTONDOWN = 0x0207, WM_MBUTTONUP = 0x0208, WM_MOUSEWHEEL = 0x020A, WM_XBUTTONDOWN = 0x020B, WM_XBUTTONUP = 0x020C,
    WM_MOUSELEAVE = 0x02A3
};
constexpr uintptr_t VK_SHIFT = 0x10, VK_MENU = 0x12;
constexpr int HTCLIENT = 1;
#endif

// ---- The keys ------------------------------------------------------------------------------------------------------
// A key's code is its scan code, with kExtended for the second one of that code; then the mouse's.
constexpr int kExtended = 0x100;
enum : int16_t {
    kNone = 0, kEsc = 0x01, kBackspace = 0x0E, kTab = 0x0F, kEnter = 0x1C, kCtrl = 0x1D, kLeftShift = 0x2A,
    kNumStar = 0x37, kRightShift = 0x36, kAlt = 0x38, kSpace = 0x39, kF1 = 0x3B, kF5 = 0x3F, kF8 = 0x42, kNumPoint = 0x53,
    kExtraKey = 0x56,  // beside the left Shift on European keyboards
    kRightAlt = kExtended + kAlt, kUp = 0x148, kLeft = 0x14B, kRight = 0x14D, kDown = 0x150, kDelete = 0x153,
    kLmb = 0x200, kRmb, kMmb, kMouse4, kMouse5, kWheelUp, kWheelDown,
    kCodes
};
constexpr int16_t kW = 0x11, kA = 0x1E, kS = 0x1F, kD = 0x20, kQ = 0x10, kE = 0x12, kR = 0x13, kP = 0x19, kC = 0x2E,
                  kV = 0x2F, kH = 0x23, k1 = 0x02, k2 = 0x03, k3 = 0x04, k4 = 0x05;

// What can be bound: the settings file's name, also the shown one but for a character, which the player's layout says.
// Left out are F3, F4 and F10, which the program has, and Windows' own.
struct Key {
    int16_t code;
    const char* name;
    bool Character() const { return !name[1] || code == kExtraKey; }
};
constexpr Key kKeys[] = {
    {kEsc, "ESC"}, {0x02, "1"}, {0x03, "2"}, {0x04, "3"}, {0x05, "4"}, {0x06, "5"}, {0x07, "6"}, {0x08, "7"}, {0x09, "8"},
    {0x0A, "9"}, {0x0B, "0"}, {0x0C, "-"}, {0x0D, "="}, {kBackspace, "BACKSPACE"}, {kTab, "TAB"}, {kQ, "Q"}, {kW, "W"},
    {kE, "E"}, {kR, "R"}, {0x14, "T"}, {0x15, "Y"}, {0x16, "U"}, {0x17, "I"}, {0x18, "O"}, {kP, "P"}, {0x1A, "["},
    {0x1B, "]"}, {kEnter, "ENTER"}, {kCtrl, "CTRL"}, {kA, "A"}, {kS, "S"}, {kD, "D"}, {0x21, "F"}, {0x22, "G"}, {kH, "H"},
    {0x24, "J"}, {0x25, "K"}, {0x26, "L"}, {0x27, ";"}, {0x28, "'"}, {0x29, "`"}, {kLeftShift, "SHIFT"}, {0x2B, "\\"},
    {0x2C, "Z"}, {0x2D, "X"}, {kC, "C"}, {kV, "V"}, {0x30, "B"}, {0x31, "N"}, {0x32, "M"}, {0x33, ","}, {0x34, "."},
    {0x35, "/"}, {kRightShift, "RSHIFT"}, {kNumStar, "NUM*"}, {kAlt, "ALT"}, {kSpace, "SPACE"}, {0x3A, "CAPSLOCK"},
    {kF1, "F1"}, {0x3C, "F2"}, {kF5, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {kF8, "F8"}, {0x43, "F9"}, {0x57, "F11"},
    {0x58, "F12"}, {0x45, "PAUSE"}, {0x46, "SCROLL"}, {0x47, "NUM7"}, {0x48, "NUM8"}, {0x49, "NUM9"}, {0x4A, "NUM-"},
    {0x4B, "NUM4"}, {0x4C, "NUM5"}, {0x4D, "NUM6"}, {0x4E, "NUM+"}, {0x4F, "NUM1"}, {0x50, "NUM2"}, {0x51, "NUM3"},
    {0x52, "NUM0"}, {kNumPoint, "NUM."}, {kExtraKey, "102ND"}, {0x11C, "NUMENTER"}, {0x11D, "RCTRL"}, {0x135, "NUM/"},
    {kRightAlt, "RALT"}, {0x145, "NUMLOCK"}, {0x147, "HOME"}, {kUp, "UP"}, {0x149, "PAGEUP"}, {kLeft, "LEFT"},
    {kRight, "RIGHT"}, {0x14F, "END"}, {kDown, "DOWN"}, {0x151, "PAGEDOWN"}, {0x152, "INSERT"}, {kDelete, "DELETE"},
    {0x15D, "MENU"}, {kLmb, "LMB"}, {kRmb, "RMB"}, {kMmb, "MMB"}, {kMouse4, "MOUSE4"}, {kMouse5, "MOUSE5"},
    {kWheelUp, "WHEEL UP"}, {kWheelDown, "WHEEL DOWN"}};

const Key* Find(int code) {
    auto at = std::find_if(std::begin(kKeys), std::end(kKeys), [&](const Key& k) { return k.code == code; });
    return at == std::end(kKeys) ? nullptr : at;
}

int16_t CodeOf(std::string_view name) {
    auto same = [](char a, char b) { return (a >= 'a' && a <= 'z' ? a - 32 : a) == b; };
    for (const Key& k : kKeys)
        if (std::equal(name.begin(), name.end(), k.name, k.name + std::strlen(k.name), same)) return k.code;
    return kNone;
}

std::atomic<void*> g_hwnd{nullptr};

// what the player's layout has on the key, 0 for nothing that can be shown
char32_t Character(int code) {
#ifdef _WIN32
    // the layout is the window thread's
    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(static_cast<HWND>(g_hwnd.load()), nullptr));
    const UINT vk = MapVirtualKeyExW(UINT(code), MAPVK_VSC_TO_VK_EX, layout);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return vk;
    const char32_t c = vk ? MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) & 0x7FFF : 0;  // the top bit is a dead key's
#else
    const char32_t c = app::KeyCharacter(code);
#endif
    return (c > ' ' && c < 0x7F) || (c > 0xA0 && c <= 0xFF) ? c : 0;  // as far as the fonts go
}

std::string Label(int code) {
    const Key* key = Find(code);
    if (!key) return {};
    const char32_t c = key->Character() ? Character(code) : 0;
    if (!c) return key->name;
    if (c < 0x80) return std::string(1, char(c));
    return {char(0xC0 | c >> 6), char(0x80 | (c & 0x3F))};
}

// ---- The actions ---------------------------------------------------------------------------------------------------
enum : uint16_t { kPadUp = 1, kPadDown = 2, kPadLeft = 4, kPadRight = 8, kStart = 16, kBack = 32, kLThumb = 64, kRThumb = 128 };
enum : int8_t { kNoAnalog = -1, kPadA, kPadB, kPadX, kPadY, kBlack, kWhite, kLT, kRT };

struct Bind {
    Action action;
    const char* id;  // in the settings file
    const char* label;
    int16_t keys[2];
    uint16_t button = 0;
    int8_t analog = kNoAnalog;
};
constexpr Bind kCampaign[] = {
    {Action::kForward, "move_forward", "MOVE FORWARD", {kW}},
    {Action::kBack, "move_back", "MOVE BACK", {kS}},
    {Action::kLeft, "move_left", "MOVE LEFT", {kA}},
    {Action::kRight, "move_right", "MOVE RIGHT", {kD}},
    {Action::kFaster, "faster", "WALK FASTER / ZOOM IN", {kWheelUp}},
    {Action::kSlower, "slower", "WALK SLOWER / ZOOM OUT", {kWheelDown}},
    {Action::kJump, "jump", "JUMP", {kLeftShift}, 0, kPadY},
    {Action::kCrouch, "crouch", "CROUCH", {kC}, 0, kPadB},
    {Action::kWall, "back_to_wall", "BACK TO WALL", {kQ}, kLThumb},
    {Action::kFire, "fire", "FIRE", {kLmb}, 0, kRT},
    {Action::kAltFire, "alt_fire", "ALTERNATE FIRE", {kRmb}, 0, kLT},
    {Action::kInteract, "interact", "INTERACT", {kSpace, kEnter}, 0, kPadA},
    {Action::kUse, "use", "USE / EQUIP", {kE, kMmb}, 0, kPadX},
    {Action::kReload, "reload", "RELOAD", {kR}},
    {Action::kFireMode, "fire_mode", "FIRE MODE", {k4}},
    {Action::kSnipe, "snipe", "SNIPE / ZOOM", {k1}, kRThumb},
    {Action::kNight, "night_vision", "NIGHT VISION", {k2}, kPadLeft},
    {Action::kThermal, "thermal_vision", "THERMAL VISION", {k3}, kPadRight},
    {Action::kPadUp, "pad_up", "D-PAD UP", {kUp}, kPadUp},
    {Action::kPadDown, "pad_down", "D-PAD DOWN", {kDown}, kPadDown},
    {Action::kWhistle, "whistle", "WHISTLE", {kV}, 0, kBlack},
    {Action::kInventory, "quick_inventory", "QUICK INVENTORY", {kCtrl}, 0, kWhite},
    {Action::kOpsat, "opsat", "OPSAT", {kF1}, kBack},
    {Action::kQuickSave, "quick_save", "QUICK SAVE", {kF5}},
    {Action::kQuickLoad, "quick_load", "QUICK LOAD", {kF8}},
    {Action::kPause, "pause", "PAUSE", {kEsc}, kStart}};
// What the buttons do there is from the bindings of the running game, not from the file on the disc.
constexpr Bind kVersus[] = {
    {Action::kForward, "move_forward", "MOVE FORWARD", {kW}},
    {Action::kBack, "move_back", "MOVE BACK", {kS}},
    {Action::kLeft, "move_left", "MOVE LEFT", {kA}},
    {Action::kRight, "move_right", "MOVE RIGHT", {kD}},
    {Action::kFaster, "faster", "WALK FASTER / ZOOM IN", {kWheelUp}},
    {Action::kSlower, "slower", "WALK SLOWER / ZOOM OUT", {kWheelDown}},
    {Action::kInteract, "interact", "INTERACT", {kLeftShift}, 0, kPadA},
    {Action::kJump, "jump", "JUMP", {kSpace}, 0, kPadY},
    {Action::kCrouch, "crouch", "CROUCH / ROLL", {kC}, 0, kPadB},
    {Action::kFire, "fire", "FIRE", {kLmb}, 0, kRT},
    {Action::kAltFire, "alt_fire", "ALTERNATE FIRE", {kRmb}, 0, kLT},
    {Action::kUse, "use", "USE / EQUIP", {kE}, 0, kPadX},
    {Action::kReload, "reload", "RELOAD", {kR}},
    {Action::kFireMode, "fire_mode", "FIRE MODE", {k4}},
    {Action::kWall, "choose_gadget", "CHOOSE GADGET (HOLD)", {kQ}, kLThumb},
    {Action::kSnipe, "binoculars", "BINOCULAR VISION", {kMmb}, kRThumb},
    {Action::kNight, "headset_left", "HEADSET LEFT", {k2}, kPadLeft},
    {Action::kThermal, "headset_right", "HEADSET RIGHT", {k3}, kPadRight},
    {Action::kPadUp, "pad_up", "LASER / D-PAD UP", {kUp}, kPadUp},
    {Action::kPadDown, "pad_down", "TORCH / D-PAD DOWN", {kDown}, kPadDown},
    {Action::kInventory, "listen", "LISTEN / NEXT PLAYER", {kV}, 0, kWhite},
    {Action::kWhistle, "enhanced_reality", "ENHANCED REALITY", {kH}, 0, kBlack},
    {Action::kOpsat, "show_controls", "SHOW CONTROLS", {kF1}, kBack},
    {Action::kPause, "pause", "PAUSE", {kEsc}, kStart}};

// All three programs write the one settings file, so each keeps both sets of keys.
struct Set {
    std::span<const Bind> binds;
    const char* id;
    const char* title;
};
constexpr Set kSets[] = {{kCampaign, "keys_campaign", "CAMPAIGN"}, {kVersus, "keys_versus", "VERSUS"}};
constexpr size_t kMostBinds = std::max(std::size(kCampaign), std::size(kVersus));

using Codes = std::array<std::array<int16_t, 2>, kMostBinds>;  // by the set's binds
constexpr Codes Defaults(const Set& set) {
    Codes codes{};
    for (size_t i = 0; i < set.binds.size(); i++) codes[i] = {set.binds[i].keys[0], set.binds[i].keys[1]};
    return codes;
}

size_t Own() { return port::kProgram == port::Program::kVersus ? 1 : 0; }

// In a menu the keys are fixed: they are a controller's there, and while typing only those that are no letters.
struct MenuBind {
    int16_t code;
    uint16_t button;
    int8_t analog;
    bool typing = false;
};
constexpr MenuBind kMenu[] = {
    {kUp, kPadUp, kNoAnalog, true}, {kDown, kPadDown, kNoAnalog, true}, {kLeft, kPadLeft, kNoAnalog, true},
    {kRight, kPadRight, kNoAnalog, true}, {kEnter, 0, kPadA, true}, {kEsc, 0, kPadB, true},
    {kW, kPadUp, kNoAnalog}, {kS, kPadDown, kNoAnalog}, {kA, kPadLeft, kNoAnalog}, {kD, kPadRight, kNoAnalog},
    {kSpace, 0, kPadA}, {kBackspace, 0, kPadB}, {kQ, 0, kPadX}, {kR, 0, kPadY}, {kP, kStart, kNoAnalog},
    {kTab, kBack, kNoAnalog}};

// ---- The state, all under the lock ---------------------------------------------------------------------------------
std::mutex g_lock;
std::array<Codes, 2> g_binds = {Defaults(kSets[0]), Defaults(kSets[1])};

enum class As : uint8_t { kNothing, kPlay, kMenu, kText };
struct State {
    bool down = false;
    bool scripted = false;  // the input script's, which works without the focus
    As as = As::kNothing;
    int64_t until = 0;      // held at least so long: the game looks once a frame
};
State g_keys[kCodes];

constexpr int64_t kLeastMs = 40, kNotchMs = 80;  // a key, a notch of the wheel
constexpr int kNotch = 120;                      // WHEEL_DELTA
int g_wheel = 0, g_wheel_part = 0;
uint32_t g_pressed = 0;  // by Action
bool g_clicked = false, g_released = false, g_right_clicked = false;
std::u16string g_text;
int g_digit = -1;
bool g_want_digits = false;

struct Point {
    int x = 0, y = 0;
};
Point g_client, g_mouse;  // the window's size and the cursor in it
bool g_inside = false, g_focus = false, g_moved = false;
bool g_activating = false;  // the click on its way only brings the window to the front
bool g_scripted_pointer = false;
float g_pointer_x = 0, g_pointer_y = 0;

int g_speed = 4;
bool g_stepped = false;
float g_dead_zone = 0;

struct Press {
    uint16_t buttons;
    int analog;
    int ms;
    int64_t since;  // 0 until the game has looked
};
std::deque<Press> g_taps;

// a row of the page waits for its key
struct Capture {
    enum { kIdle, kWaiting, kBound, kDone } state = kIdle;
    size_t set = 0, bind = 0;
    int slot = 0;
    int64_t seen = 0;  // the page was last drawn
};
Capture g_capture;

int64_t g_want_start = 0;       // until then, see WantStart
std::atomic<int8_t> g_mode{-1};  // before a game side has said: by the player's look
std::atomic<bool> g_keyboard{true};

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool Held(int code, As as, int64_t now) {
    const State& k = g_keys[code];
    return code != kNone && k.as == as && (k.down || now < k.until);
}

// nothing pressed so far is for what comes next
void Forget() {
    g_wheel = g_wheel_part = 0;
    g_pressed = 0;
    g_clicked = g_released = g_right_clicked = g_moved = false;
    g_text.clear();
    g_digit = -1;
}

void ChangeKey(size_t set, size_t bind, int slot, int16_t code) {
    for (auto& codes : g_binds[set])
        for (int16_t& c : codes)
            if (code != kNone && c == code) c = kNone;  // a key does one thing
    g_binds[set][bind][size_t(slot)] = code;
}

bool Waiting() { return g_capture.state == Capture::kWaiting && app::panel::IsOpen() && NowMs() - g_capture.seen < 500; }

void Answer(int code) {
    if (code == kEsc) {
        g_capture.state = Capture::kDone;
        return;
    }
    const bool none = code == kDelete || code == kBackspace;
    if (!none && !Find(code)) return;
    ChangeKey(g_capture.set, g_capture.bind, g_capture.slot, none ? int16_t(kNone) : int16_t(code));
    g_capture.state = Capture::kBound;
}

// 0 to 9, 10 the star, 11 for #, as the reference has them; -1 for another key
int Digit(int code) {
    if (code >= 0x02 && code <= 0x0B) return (code - 1) % 10;
    if (code == kNumStar) return 10;
    if (code == kNumPoint) return 11;
    static constexpr int kPad[] = {7, 8, 9, -1, 4, 5, 6, -1, 1, 2, 3, 0};
    return code >= 0x47 && code <= 0x52 ? kPad[code - 0x47] : -1;
}

void Notches(int up) {
    constexpr int kMost = 10;  // not taken for a while, in a movie
    g_wheel = std::clamp(g_wheel + up, -kMost, kMost);
}

void GoDown(int code, bool scripted) {
    if (code <= kNone || code >= kCodes) return;
    const int64_t now = NowMs();
    const bool wheel = code == kWheelUp || code == kWheelDown;
    State& key = g_keys[code];
    key = {.down = !wheel, .scripted = scripted, .as = As::kNothing, .until = now + (wheel ? kNotchMs : kLeastMs)};
    if (Waiting()) return Answer(code);
    if (app::panel::IsOpen()) return;
    if (Find(code)) g_keyboard = true;  // not F3, F4 and F10, which are the port's
    const Mode mode = GetMode();
    if (mode != Mode::kText && g_want_digits && Digit(code) >= 0) {
        g_digit = Digit(code);
        return;
    }
    if (mode != Mode::kPlay) {
        key.as = mode == Mode::kText ? As::kText : As::kMenu;
        if (wheel) Notches(code == kWheelUp ? 1 : -1);
        if (code == kLmb) g_clicked = true;
        if (code == kRmb) g_right_clicked = true;
        return;
    }
    key.as = As::kPlay;
    const std::span<const Bind> binds = kSets[Own()].binds;
    for (size_t i = 0; i < binds.size(); i++) {
        const auto& codes = g_binds[Own()][i];
        if (codes[0] != code && codes[1] != code) continue;
        g_pressed |= 1u << int(binds[i].action);
        if (binds[i].action == Action::kFaster) Notches(1);
        if (binds[i].action == Action::kSlower) Notches(-1);
    }
}

void GoUp(int code) {
    if (code <= kNone || code >= kCodes) return;
    State& key = g_keys[code];
    if (code == kLmb && key.down && (key.as == As::kMenu || key.as == As::kText) && GetMode() != Mode::kPlay) g_released = true;
    key.down = false;
}

void Turn(int delta) {
    if (delta * g_wheel_part < 0) g_wheel_part = 0;  // the other way starts anew
    g_wheel_part += delta;
    for (; g_wheel_part >= kNotch; g_wheel_part -= kNotch) GoDown(kWheelUp, false);
    for (; g_wheel_part <= -kNotch; g_wheel_part += kNotch) GoDown(kWheelDown, false);
}

void Type(char16_t c) {
    constexpr size_t kMost = 64;
    if (app::panel::IsOpen() || GetMode() != Mode::kText || g_text.size() >= kMost) return;
    if (c == '\b' || c == '\r' || (c >= ' ' && c != 0x7F)) g_text += c;
}

// the focus is gone, and with it the news of what is let go
void LetGo() {
    for (State& key : g_keys)
        if (!key.scripted) key = {};
    Forget();
    g_inside = false;
}

int KeyCode(uintptr_t vk, intptr_t lp) {
    int code = int(lp >> 16 & 0x7F) | (lp & 1 << 24 ? kExtended : 0);
#ifdef _WIN32
    // sent by a program that gives no scan code
    if (!(code & 0x7F)) {
        const UINT scan = MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_VSC_EX);
        code = int(scan & 0x7F) | (scan >> 8 == 0xE0 ? kExtended : 0);
    }
#else
    (void)vk;
#endif
    return code;
}

// the controller's part of KeyboardActive: a new press or push there, or its coming and going
void Watch(const input::Pad& pad) {
    static bool connected = false;
    static uint32_t held = 0;
    constexpr int kPushed = 10000;
    constexpr uint8_t kPulled = 0x40;
    if (pad.connected != connected) g_keyboard = !(connected = pad.connected);
    uint32_t now = pad.buttons;
    for (int i = 0; i < 8; i++) now |= uint32_t(pad.analog[i] > kPulled) << (16 + i);
    int bit = 24;
    for (int v : {pad.lx, pad.ly, pad.rx, pad.ry}) {
        now |= uint32_t(v > kPushed) << bit++;
        now |= uint32_t(v < -kPushed) << bit++;
    }
    if (now & ~held) g_keyboard = false;
    held = now;
}

// ---- The page on the settings panel ----------------------------------------------------------------------------------
void PercentRow(const char* label, uint32_t& value) {
    if (int step = app::panel::OptionRow(label, (std::to_string(value) + "%").c_str())) {
        value = uint32_t(std::clamp(int(value) + step * 10, 10, 500));
        app::Save();
    }
}

void SwitchRow(const char* label, bool& value) {
    if (app::panel::OptionRow(label, value ? "ON" : "OFF")) {
        value = !value;
        app::Save();
    }
}

// true when one of the two keys is picked, which is then waited for
bool KeyRow(size_t set, size_t i) {
    std::array<int16_t, 2> codes;
    {
        std::lock_guard lock(g_lock);
        codes = g_binds[set][i];
    }
    const app::panel::RowBox box = app::panel::MeasureRow();
    const float gap = ImGui::GetStyle().ItemSpacing.x, w = (box.block_w - gap) / 2;
    bool picked = false;
    ImGui::PushID(int(set * kMostBinds + i));
    app::panel::RowLabel(box, kSets[set].binds[i].label);
    for (int slot = 0; slot < 2; slot++) {
        const std::string text = codes[size_t(slot)] ? Label(codes[size_t(slot)]) : "-";
        ImGui::SetCursorPos(ImVec2(box.row_x + box.row_w - box.block_w + float(slot) * (w + gap), box.row_y));
        ImGui::PushID(slot);
        if (ImGui::Button(text.c_str(), ImVec2(w, box.row_h))) {
            std::lock_guard lock(g_lock);
            g_capture = {.state = Capture::kWaiting, .set = set, .bind = i, .slot = slot, .seen = NowMs()};
            picked = true;
        }
        if (ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false))) {
            {
                std::lock_guard lock(g_lock);
                ChangeKey(set, i, slot, kNone);
            }
            app::Save();
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    app::panel::EndRow(box);
    return picked;
}

// Over the page while a key is waited for, and until it is up again: neither it nor the click is one for the page.
void DrawCapture() {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, app::panel::GetColors().background);
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 140));  // ImGui's own is a white veil
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::BeginPopupModal("##key", nullptr, kFlags)) {
        bool bound = false, over = false;
        const char* label;
        {
            std::lock_guard lock(g_lock);
            g_capture.seen = NowMs();
            label = kSets[g_capture.set].binds[g_capture.bind].label;
            bound = g_capture.state == Capture::kBound;
            if (bound) g_capture.state = Capture::kDone;
            over = g_capture.state == Capture::kDone && std::none_of(std::begin(g_keys), std::end(g_keys), [&](const State& k) {
                       return k.down || g_capture.seen < k.until;
                   });
        }
        if (bound) app::Save();
        app::panel::Section(label);
        ImGui::TextUnformatted("Press a key or a mouse button, or turn the wheel");
        ImGui::TextUnformatted("Delete: no key    Escape: as it was");
        if (over) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
}

// the page has the running program's keys, in the front end both games'
bool Shown(size_t set) { return port::kProgram == port::Program::kFrontEnd || set == Own(); }

void DrawPage() {
    app::panel::Section("MOUSE");
    PercentRow("HORIZONTAL SENSITIVITY", mouse::sensitivity);
    PercentRow("VERTICAL SENSITIVITY", mouse::sensitivity_y);
    PercentRow("AIM HORIZONTAL SENSITIVITY", mouse::aim_sensitivity);
    PercentRow("AIM VERTICAL SENSITIVITY", mouse::aim_sensitivity_y);
    SwitchRow("INVERT X", mouse::invert_x);
    SwitchRow("INVERT Y", mouse::invert_y);
    bool picked = false;
    for (size_t set = 0; set < std::size(kSets); set++) {
        if (!Shown(set)) continue;
        app::panel::Section(kSets[set].title);
        for (size_t i = 0; i < kSets[set].binds.size(); i++) picked |= KeyRow(set, i);
    }
    if (picked) ImGui::OpenPopup("##key");
    DrawCapture();
    app::panel::SetHint("Enter or click: new key    Delete: none");
}

void RestorePage() {
    mouse::sensitivity = mouse::sensitivity_y = mouse::aim_sensitivity = mouse::aim_sensitivity_y = 100;
    mouse::invert_x = mouse::invert_y = false;
    {
        std::lock_guard lock(g_lock);
        for (size_t set = 0; set < std::size(kSets); set++)
            if (Shown(set)) g_binds[set] = Defaults(kSets[set]);
    }
    app::Save();
}

}  // namespace

// ---- Any thread ------------------------------------------------------------------------------------------------------
bool KeyboardActive() { return g_keyboard; }

bool Has(Action action) {
    if (port::kProgram == port::Program::kFrontEnd) return false;
    const std::span<const Bind> binds = kSets[Own()].binds;
    return std::any_of(binds.begin(), binds.end(), [&](const Bind& b) { return b.action == action; });
}

std::string Name(Action action) {
    if (!Has(action)) return {};
    const std::span<const Bind> binds = kSets[Own()].binds;
    std::array<int16_t, 2> codes{};
    {
        std::lock_guard lock(g_lock);
        for (size_t i = 0; i < binds.size(); i++)
            if (binds[i].action == action) codes = g_binds[Own()][i];
    }
    return Label(codes[0] ? codes[0] : codes[1]);
}

// ---- Game thread -----------------------------------------------------------------------------------------------------
void SetMode(Mode mode) {
    std::lock_guard lock(g_lock);
    if (g_mode.exchange(int8_t(mode)) != int8_t(mode)) Forget();
}

Mode GetMode() {
    const int8_t mode = g_mode;
    return mode >= 0 ? Mode(mode) : mouse::InPlay() ? Mode::kPlay : Mode::kMenu;
}

void SetWalking(bool stepped, float dead_zone) {
    std::lock_guard lock(g_lock);
    g_stepped = stepped;
    g_dead_zone = dead_zone;
}

void StepSpeed(int notches) {
    std::lock_guard lock(g_lock);
    g_speed = std::clamp(g_speed + notches, 0, 4);
}

static bool DownLocked(Action action, int64_t now) {
    const std::span<const Bind> binds = kSets[Own()].binds;
    for (size_t i = 0; i < binds.size(); i++)
        if (binds[i].action == action) return Held(g_binds[Own()][i][0], As::kPlay, now) || Held(g_binds[Own()][i][1], As::kPlay, now);
    return false;
}

bool Down(Action action) {
    std::lock_guard lock(g_lock);
    return DownLocked(action, NowMs());
}

static uint32_t MoveKeysLocked(int64_t now) {
    uint32_t held = 0;
    for (int i = 0; i < 4; i++) held |= uint32_t(DownLocked(Action(int(Action::kForward) + i), now)) << i;
    return held;
}

uint32_t MoveKeys() {
    std::lock_guard lock(g_lock);
    return MoveKeysLocked(NowMs());
}

int TakeWheel() {
    std::lock_guard lock(g_lock);
    return std::exchange(g_wheel, 0);
}

bool TakePress(Action action) {
    std::lock_guard lock(g_lock);
    const uint32_t bit = 1u << int(action);
    return std::exchange(g_pressed, g_pressed & ~bit) & bit;
}

void Tap(uint16_t buttons, int analog, int ms) {
    constexpr size_t kMost = 8;  // a wheel spun hard does not go on for seconds
    std::lock_guard lock(g_lock);
    if (g_taps.size() < kMost) g_taps.push_back({buttons, analog, ms, 0});
}

std::u16string TakeText() {
    std::lock_guard lock(g_lock);
    return std::exchange(g_text, {});
}

int TakeDigit() {
    std::lock_guard lock(g_lock);
    return std::exchange(g_digit, -1);
}

void WantDigits(bool on) {
    std::lock_guard lock(g_lock);
    g_want_digits = on;
    if (!on) g_digit = -1;
}

void WantStart() {
    constexpr int64_t kMoment = 200;  // the page says so again at each picture
    std::lock_guard lock(g_lock);
    g_want_start = NowMs() + kMoment;
}

bool Pointer(float& x, float& y) {
    if (app::panel::IsOpen() || GetMode() == Mode::kPlay) return false;
    const float aspect = app::FrameAspect();
    std::lock_guard lock(g_lock);
    if (g_scripted_pointer) {
        x = g_pointer_x;
        y = g_pointer_y;
        return true;
    }
    if (!g_focus || !g_inside || !g_client.x || !g_client.y) return false;
    // As the renderers place the frame: as large as fits, in the middle. What is drawn on it keeps its shape, so a line
    // of the picture is as wide as it is high in a wide frame too.
    const float w = float(g_client.x), h = float(g_client.y);
    const float line = std::min(w, h * aspect) / aspect / 480;
    x = 320 + (float(g_mouse.x) + 0.5f - w / 2) / line;
    y = 240 + (float(g_mouse.y) + 0.5f - h / 2) / line;
    return true;
}

static bool Take(bool& flag) {
    std::lock_guard lock(g_lock);
    return std::exchange(flag, false);
}
bool PointerMoved() { return Take(g_moved); }
bool Clicked() { return Take(g_clicked); }
bool Released() { return Take(g_released); }
bool RightClicked() { return Take(g_right_clicked); }

// ---- Runtime -----------------------------------------------------------------------------------------------------------
void Init() { app::panel::AddTab({"KEYBOARD", DrawPage, RestorePage}); }

void Load(const void* table) {
    const toml::table& t = *static_cast<const toml::table*>(table);
    // older files have one sensitivity for all
    mouse::sensitivity_y = t["mouse_sensitivity_y"].value_or(mouse::sensitivity);
    mouse::aim_sensitivity = t["mouse_aim_sensitivity"].value_or(mouse::sensitivity);
    mouse::aim_sensitivity_y = t["mouse_aim_sensitivity_y"].value_or(mouse::sensitivity_y);
    mouse::invert_x = t["mouse_invert_x"].value_or(mouse::invert_x);
    std::lock_guard lock(g_lock);
    for (size_t set = 0; set < std::size(kSets); set++) {
        for (size_t i = 0; i < kSets[set].binds.size(); i++) {
            const toml::array* names = t[kSets[set].id][kSets[set].binds[i].id].as_array();
            for (size_t slot = 0; names && slot < 2; slot++) {
                const toml::node* name = names->get(slot);
                g_binds[set][i][slot] = name ? CodeOf(name->value_or(std::string())) : int16_t(kNone);
            }
        }
    }
}

void Save(void* table) {
    toml::table& t = *static_cast<toml::table*>(table);
    t.insert_or_assign("mouse_sensitivity_y", int64_t(mouse::sensitivity_y));
    t.insert_or_assign("mouse_aim_sensitivity", int64_t(mouse::aim_sensitivity));
    t.insert_or_assign("mouse_aim_sensitivity_y", int64_t(mouse::aim_sensitivity_y));
    t.insert_or_assign("mouse_invert_x", mouse::invert_x);
    std::lock_guard lock(g_lock);
    for (size_t set = 0; set < std::size(kSets); set++) {
        toml::table binds;
        for (size_t i = 0; i < kSets[set].binds.size(); i++) {
            toml::array names;
            for (int16_t code : g_binds[set][i]) {
                const Key* key = Find(code);
                names.push_back(key ? key->name : "");
            }
            binds.insert_or_assign(kSets[set].binds[i].id, std::move(names));
        }
        t.insert_or_assign(kSets[set].id, std::move(binds));
    }
}

void Used() { g_keyboard = true; }

bool Cursor() { return g_mode > int8_t(Mode::kPlay) && g_keyboard && !app::panel::IsOpen(); }

bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    g_hwnd = hwnd;
    const Point at{int16_t(lp & 0xFFFF), int16_t(lp >> 16 & 0xFFFF)};
    auto button = [&](int code, bool down) {
        if (!down) GoUp(code);
        else if (!std::exchange(g_activating, false)) GoDown(code, false);
    };
    bool taken = false;
    std::lock_guard lock(g_lock);
    switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            constexpr int kF10 = 0x44;
            const int code = KeyCode(wp, lp);
            taken = Waiting() && code != kF10;
            if (!(lp & 1 << 30)) GoDown(code, false);  // bit 30: a held key's repeat
            break;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
            GoUp(KeyCode(wp, lp));
            // with both Shifts held Windows tells of only the last one let go
            if (wp == VK_SHIFT) {
                GoUp(kLeftShift);
                GoUp(kRightShift);
            }
            break;
        case WM_CHAR:
            if (!(wp == '\r' && lp & 1 << 30)) Type(char16_t(wp));
            break;
        case WM_LBUTTONDOWN: button(kLmb, true); break;
        case WM_LBUTTONUP: button(kLmb, false); break;
        case WM_RBUTTONDOWN: button(kRmb, true); break;
        case WM_RBUTTONUP: button(kRmb, false); break;
        case WM_MBUTTONDOWN: button(kMmb, true); break;
        case WM_MBUTTONUP: button(kMmb, false); break;
        case WM_XBUTTONDOWN:
        case WM_XBUTTONUP: button((wp >> 16 & 0xFFFF) == 1 ? kMouse4 : kMouse5, msg == WM_XBUTTONDOWN); break;
        case WM_MOUSEWHEEL:
            if (g_focus) Turn(int16_t(wp >> 16 & 0xFFFF));  // Windows turns the window under the cursor, focus or not
            break;
        case WM_MOUSEMOVE:
#ifdef _WIN32
            if (RECT size; GetClientRect(static_cast<HWND>(hwnd), &size)) g_client = {size.right, size.bottom};
#endif
            if ((at.x != g_mouse.x || at.y != g_mouse.y) && g_focus && g_inside && GetMode() != Mode::kPlay) {
                g_moved = true;
                if (!app::panel::IsOpen()) g_keyboard = true;
            }
            g_mouse = at;
            g_inside = at.x >= 0 && at.y >= 0 && at.x < g_client.x && at.y < g_client.y;
            break;
        case WM_MOUSELEAVE: g_inside = false; break;
        case WM_MOUSEACTIVATE: g_activating = (lp & 0xFFFF) == HTCLIENT; break;
        case WM_SIZE:
            if (at.x && at.y) g_client = at;  // not minimized
            break;
        case WM_SETFOCUS: g_focus = true; break;
        case WM_KILLFOCUS:
            g_focus = g_activating = false;
            LetGo();
            break;
    }
    // Alt as a key of the game's does not open the window's menu, which would hold up its messages
    if ((msg == WM_SYSKEYUP && wp == VK_MENU) || msg == WM_SYSCHAR)
        for (const auto& codes : g_binds[Own()])
            for (int16_t code : codes) taken |= code == kAlt || code == kRightAlt;
    if (taken) *result = 0;
    return taken;
}

void Fill(input::Pad& pad) {
    const int64_t now = NowMs();
    std::lock_guard lock(g_lock);
    Watch(pad);
    pad.connected = true;  // so the game finds a controller on a PC without one
    if (app::panel::IsOpen()) {
        for (State& key : g_keys) key.as = As::kNothing;
        g_taps.clear();
        Forget();
        return;
    }
    auto press = [&](uint16_t buttons, int analog) {
        pad.buttons |= buttons;
        if (analog >= 0) pad.analog[analog] = 0xFF;
    };
    const std::span<const Bind> binds = kSets[Own()].binds;
    for (const Bind& bind : binds)
        if (DownLocked(bind.action, now)) press(bind.button, bind.analog);
    for (const MenuBind& bind : kMenu)
        if (Held(bind.code, As::kMenu, now) || (bind.typing && Held(bind.code, As::kText, now))) press(bind.button, bind.analog);
    // A mission's briefing waits for the START button before the game asks for anything else
    const bool briefing = port::kProgram == port::Program::kCampaign && g_mode < 0, waits = now < g_want_start;
    if ((briefing || waits) && (Held(kEsc, As::kMenu, now) || Held(kLmb, As::kMenu, now))) press(kStart, kNoAnalog);
    if (waits && (Held(kEnter, As::kMenu, now) || Held(kSpace, As::kMenu, now))) press(kStart, kNoAnalog);

    // one after the other, with a moment between, so that the game sees each
    constexpr int64_t kApartMs = 40;
    while (!g_taps.empty() && g_taps.front().since && now - g_taps.front().since >= g_taps.front().ms + kApartMs) g_taps.pop_front();
    if (!g_taps.empty()) {
        Press& tap = g_taps.front();
        if (!tap.since) tap.since = now;
        if (now - tap.since < tap.ms) press(tap.buttons, tap.analog);
    }

    const uint32_t move = MoveKeysLocked(now);
    const int x = int(move >> 3 & 1) - int(move >> 2 & 1), y = int(move & 1) - int(move >> 1 & 1);
    float push = 1;
    if (g_stepped) {
        // The game takes its dead zone off each axis by itself. The least in Versus is what still walks there.
        static constexpr float kSpeeds[2][5] = {{0.2f, 0.48f, 0.66f, 0.83f, 1.0f}, {0.30f, 0.475f, 0.65f, 0.825f, 1.0f}};
        constexpr float kDiagonal = 0.70710678f;
        push = g_dead_zone + (1 - g_dead_zone) * kSpeeds[Own()][g_speed] * (x && y ? kDiagonal : 1.0f);
    }
    if (x) pad.lx = int16_t(float(x) * push * 32767);
    if (y) pad.ly = int16_t(float(y) * push * 32767);
}

void Script(const char* event) {
    const std::string_view what = event;
    std::lock_guard lock(g_lock);
    if (what.starts_with("KEY+")) GoDown(CodeOf(what.substr(4)), true);
    else if (what.starts_with("KEY-")) GoUp(CodeOf(what.substr(4)));
    else if (what.starts_with("WHEEL:")) Turn(std::atoi(event + 6) * kNotch);
    else if (what.starts_with("TEXT:")) for (char c : what.substr(5)) Type(char16_t(uint8_t(c)));
    else if (what == "CLICK" || what == "RCLICK") {
        const int code = what == "CLICK" ? kLmb : kRmb;
        GoDown(code, true);
        GoUp(code);
    } else if (std::sscanf(event, "POINTER:%f:%f", &g_pointer_x, &g_pointer_y) == 2) {
        g_scripted_pointer = g_moved = g_keyboard = true;
    }
}

}  // namespace keys
