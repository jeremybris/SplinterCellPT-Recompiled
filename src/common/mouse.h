#pragma once
#include <cstdint>

// The mouse as a look control. Windows' raw input; on Linux the runtime's window gives the counts (app::MouseLook). Its
// buttons, the wheel and the cursor in menus are keys.cpp's.
namespace mouse {

// settings.toml, in percent, 100 = 0.04 degrees a count: across and up and down, and the same while aiming with a
// zoomed view
extern uint32_t sensitivity;        // mouse_sensitivity
extern uint32_t sensitivity_y;      // mouse_sensitivity_y
extern uint32_t aim_sensitivity;    // mouse_aim_sensitivity
extern uint32_t aim_sensitivity_y;  // mouse_aim_sensitivity_y
extern bool invert_x;               // mouse_invert_x
extern bool invert_y;               // mouse_invert_y

void Start(void* hwnd);                    // window thread, the game window is up
bool Message(uint32_t msg, intptr_t lp, intptr_t* result);  // window thread; true: taken
void Looked();                             // game thread, the player's look has run this frame: the game is in play
bool InPlay();                             // it ran within the last moments, so not a menu, a movie or a load
void Take(float& dx, float& dy);           // game thread: counts since the last call, right and down positive
void TakeTurn(bool aim, float& right, float& up);  // the same in degrees, by the settings above
void Add(float dx, float dy);              // counts from elsewhere (the input script)

}  // namespace mouse
