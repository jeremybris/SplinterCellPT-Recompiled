// Pause on focus loss: the title's thread waits while the window is in the background or minimized, its sound and
// clocks stopped with it. A window that is in front only for a moment, a notice or another program's start, does not stop
// it: that was a freeze in the middle of play
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

#include <chrono>
#include <thread>

#include "app/app.h"
#include "audio/audio.h"
#include "core/log.h"
#include "kernel/kernel.h"

namespace xnet {
bool InSession();  // xdk/xnet.cpp
}  // namespace xnet

namespace app {

namespace {

constexpr auto kPoll = std::chrono::milliseconds(20);
constexpr auto kGrace = std::chrono::milliseconds(2000);

bool Minimized() {
#ifdef _WIN32
    return IsIconic(static_cast<HWND>(Window()));
#else
    auto* window = static_cast<SDL_Window*>(Window());
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
#endif
}

bool ShouldPause() {
    // the other consoles in a network game would time out
    if (Quiet() || !Get().pause_on_focus_loss || xnet::InSession()) return false;
#ifdef _WIN32
    // a window still hidden is opened by this same thread
    HWND hwnd = static_cast<HWND>(Window());
    if (!hwnd || !IsWindowVisible(hwnd)) return false;
    return GetForegroundWindow() != hwnd || IsIconic(hwnd);
#else
    return WindowInBackground();
#endif
}

}  // namespace

void WaitForFocus() {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point away{};  // since when another window is in front; only the title's thread comes here
    if (!ShouldPause()) {
        away = {};
        return;
    }
    const auto from = Clock::now();
    if (away == Clock::time_point{}) away = from;
    if (!Minimized() && from - away < kGrace) return;
    audio::SetPaused(true);
    kernel::HoldGuestTime(true);
    while (ShouldPause()) std::this_thread::sleep_for(kPoll);
    kernel::HoldGuestTime(false);
    audio::SetPaused(false);
    away = {};
    LOGR("paused: %.0f ms with the window in the background", std::chrono::duration<double, std::milli>(Clock::now() - from).count());
}

}  // namespace app
