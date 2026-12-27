#pragma once
#include <cstdint>

// Settings of this port, in settings.toml and on the settings panel. All three programs read the same file.
namespace port {
// Testing, with SCPT_LOG_LOOK set: which of an object's whole numbers of a rotation's size have changed lately
void LogLook(const char* what, uint32_t object, uint32_t bytes);

// The mouse's counts since the last call, added to a player controller's pitch and yaw (65536 a circle). view is the x
// scale of the projection being drawn: a zoomed view turns slower, in step with what it shows; plain is the scale of
// the game's normal view. Game thread, before the player's tick, which then puts the view inside its limits.
void Look(int32_t& pitch, int32_t& yaw, float view, float plain);

extern bool skip_intro;  // leave out the logo and the intro films of the title screen and of Versus

// The game knows only 4:3. A program that widens its camera says so for each view it draws; from then on for a moment
// the frame is shown 16:9 with the 2D pictures kept in shape. Menus, briefings and movies have no such view: 4:3.
void SawWideView();     // game thread
bool WideFrame();       // any thread
float FrameAspect();    // any thread, GameInfo::frame_aspect
constexpr float kWiden = (16.0f / 9.0f) / (4.0f / 3.0f);

// The menus' button that ends the program. A second press within a few seconds does, so that no progress is lost to one
// press by mistake. Game thread.
const char* QuitText();  // what stands beside the button now
void QuitPressed();

bool HeldB();  // any controller, as the game was last told
}
