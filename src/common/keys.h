#pragma once
#include <cstdint>
#include <string>

namespace input {
struct Pad;
}

// The keyboard and mouse as a PC game has them: actions the player can bind, the wheel, the mouse in menus, typed text.
// After SCDA-XBERecomp's src/core/input.cpp (TGP482, Joshhhuaaa, MIT). Always on, beside any controller. The game sides
// (src/campaign/controls.cpp, src/versus/controls.cpp) say each time the game reads its pad what the player is doing.
namespace keys {

// An action of a program that lacks it is never down and has no row.
enum class Action : uint8_t {
    kForward, kBack, kLeft, kRight,  // the left stick
    kJump, kCrouch, kWall, kFire, kAltFire, kInteract, kUse, kWhistle, kInventory, kOpsat, kSnipe,
    kNight, kThermal, kPadUp, kPadDown, kPause,  // a pad button each, see kDefaults in keys.cpp
    kFaster, kSlower,                            // the wheel: walking speed, zoom, lists
    kReload, kFireMode, kQuickSave, kQuickLoad,  // the game side acts on these (TakePress)
    kCount
};

// ---- any thread
bool KeyboardActive();                 // the keyboard or mouse was used last, not a controller: key names in prompts
std::string Name(Action action);       // its first key as shown to the player, "SPACE", "LMB"; empty without one. UTF-8:
                                       // a character on the player's own layout, Latin-1 at most
bool Has(Action action);               // this program has it

// ---- game thread, from the hook where the game reads its pad
enum class Mode : uint8_t {
    kPlay,     // keys as bound, mouse look, buttons fire
    kMenu,     // fixed menu keys, the cursor is free, clicks are for Clicked
    kText,     // a name is typed: letters go to TakeText and press nothing; arrows, Enter and Escape still do
};
void SetMode(Mode mode);
Mode GetMode();
// The move keys push the stick this far, 0 to 1, by the walking speed the wheel chose; false: always all the way (a
// ledge, a ladder, a menu). dead_zone is the game's own, made up for here so that the share arrives as meant.
void SetWalking(bool stepped, float dead_zone);
void StepSpeed(int notches);           // up faster
uint32_t MoveKeys();                   // held move keys: 1 up, 2 down, 4 left, 8 right
int TakeWheel();                       // whole notches (kFaster and kSlower presses too) since the last call, up positive
bool Down(Action action);              // held in play
bool TakePress(Action action);         // went down in play since the last call
void Tap(uint16_t buttons, int analog, int ms = 80);  // presses a pad button for the game: input::Pad::buttons bits, or an analog index (A B X Y black white LT RT), -1 none
std::u16string TakeText();             // typed since the last call in kText, backspace as '\b', Enter as '\r'
int TakeDigit();                       // a digit key pressed since the last call in play or a menu: 0 to 9, 10 '*', 11 '#', -1 none; kept only while WantDigits
void WantDigits(bool on);              // a keypad is used: digit keys press nothing else
void WantStart();                      // the page only waits for START: for a moment Enter, Space, Escape and a click press it

// The cursor on the game's 640x480 picture as it is shown now: the wide frame's black or squeezed sides are undone, so
// x can be below 0 or above 640 there. False without a free cursor in the window.
bool Pointer(float& x, float& y);
bool PointerMoved();                   // since the last call
bool Clicked();                        // the left button went down in kMenu or kText since the last call; not the click that led into it
bool Released();                       // and came up again
bool RightClicked();

// ---- runtime
void Init();                                   // GameInfo::init: adds the KEYBOARD tab to the panel
void Load(const void* table);                  // GameInfo::load and save, toml::table
void Save(void* table);
// Window thread, before the panel's and the mouse's: a key that is waited for is not one for the panel. On Linux the
// window gives the same messages (window_linux.cpp)
bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void Used();                                   // the mouse was moved in play
bool Cursor();                                 // GameInfo::cursor: a menu of the game takes the mouse, so its cursor shows
void Fill(input::Pad& pad);                    // port 0: adds what the keys press to a controller's own state, connected or not
void Script(const char* event);                // the input script: KEY+Space, KEY-Space, WHEEL:1, POINTER:320:240, CLICK, RCLICK, TEXT:abc

}  // namespace keys
