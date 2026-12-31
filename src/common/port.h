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

extern bool resume_checkpoint;  // a campaign profile goes on from its last checkpoint, also after the game was closed
extern bool skip_intro;  // leave out the logo and the intro films of the title screen and of Versus

// The game knows only 4:3. A program that widens its camera says so for each view it draws; from then on for a moment
// the frame is shown 16:9 with the 2D pictures kept in shape. Menus, briefings and movies have no such view: 4:3.
void SawWideView();     // game thread
bool WideFrame();       // any thread
float FrameAspect();    // any thread, GameInfo::frame_aspect
constexpr float kWiden = (16.0f / 9.0f) / (4.0f / 3.0f);
// what is drawn over a wide view, kept in proportion: x1 to x2 on a canvas seen from left to right, squeezed towards the
// middle or an edge
enum class Side { kMiddle, kLeft, kRight };
inline void Squeeze(float& x1, float& x2, float left, float right, Side side) {
    const float still = side == Side::kLeft ? left : side == Side::kRight ? right : (left + right) / 2;
    x1 = still + (x1 - still) / kWiden;
    x2 = still + (x2 - still) / kWiden;
}

// Which of the disc's three programs this is; each src/<name>/hooks.cpp defines it.
enum class Program : uint8_t { kFrontEnd, kCampaign, kVersus };
extern const Program kProgram;

// ---- Picture, on the settings panel. After SCDA-XBERecomp (TGP482, Joshhhuaaa, MIT)
extern uint32_t fov;                // degrees across a 4:3 picture, 75 is the game's own, 45 to 140
extern uint32_t shadow_resolution;  // times the console's shadow maps, 1, 2, 4 or 8; 0 follows the render resolution
extern uint32_t shadow_distance;    // lights and their shadows go out this many times farther away, 1, 2, 4 or 8 (campaign)
extern uint32_t shadow_filter;      // 0 the console's, 1 soft
extern uint32_t ambient_occlusion;  // 0 off, 1 SSAO, 2 GTAO
extern uint32_t shader_model;       // 1 the console's look, 3 HDR rendering and tone mapping
float Tangent(float degrees);              // of half the angle
float FovScale();                          // tan(fov/2) over that of 75 degrees
float Widened(float degrees, float scale); // an angle seen that much wider
// The player's opaque scene is drawn, translucent surfaces are next: the point for ambient occlusion. m is the view's
// camera to screen matrix. Game thread.
void Occlusion(const float* m, bool fog, float fog_start, float fog_end);
void InstallRenderHooks();                 // from init, the campaign and Versus

// The menus' button that ends the program. A second press within a few seconds does, so that no progress is lost to one
// press by mistake. Game thread.
const char* QuitText();  // what stands beside the button now
void QuitPressed();

bool HeldB();  // any controller, as the game was last told
}
