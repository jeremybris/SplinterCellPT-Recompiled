#include "common/mouse.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "app/app.h"
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

#include "app/panel.h"
#include "common/keys.h"

namespace mouse {

uint32_t sensitivity = 100, sensitivity_y = 100;
uint32_t aim_sensitivity = 100, aim_sensitivity_y = 100;
bool invert_x = false, invert_y = false;

namespace {

constexpr int64_t kPlayMs = 250;  // a menu or a load has begun when the look has not run for this long
std::atomic<int64_t> g_looked{-10000};
std::mutex g_lock;
float g_dx = 0, g_dy = 0;

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// the look has the mouse, not the settings or a menu
bool Playing() { return !app::panel::IsOpen() && keys::GetMode() == keys::Mode::kPlay; }

// the player moved the mouse in play: nothing piles up while the look does not run, in a movie or a load
void Moved(float dx, float dy) {
    if (InPlay()) Add(dx, dy);
    // meant, and not a knock on the desk of someone who plays with a controller
    constexpr float kMeant = 60;
    constexpr int64_t kWithinMs = 250;
    static int64_t since = 0;
    static float sum = 0;
    if (const int64_t now = NowMs(); now - since > kWithinMs) {
        since = now;
        sum = 0;
    }
    sum += std::fabs(dx) + std::fabs(dy);
    if (sum <= kMeant) return;
    sum = 0;
    keys::Used();
}

#ifdef _WIN32
HWND g_hwnd = nullptr;
bool g_held = false;  // window thread: the cursor is hidden and kept in the window

bool Wanted() { return g_hwnd && GetForegroundWindow() == g_hwnd && Playing(); }

HCURSOR Arrow() { return LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); }  // IDC_ARROW

void Hold(bool on) {
    if (on) {
        RECT r, cur;
        GetClientRect(g_hwnd, &r);
        MapWindowPoints(g_hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        if (!GetClipCursor(&cur) || !EqualRect(&r, &cur)) ClipCursor(&r);
    }
    if (on == g_held) return;
    g_held = on;
    if (!on) ClipCursor(nullptr);
    // Windows asks for the cursor only as the mouse moves
    if (on) SetCursor(nullptr);
    else if (keys::Cursor()) SetCursor(Arrow());
}
#endif

}  // namespace

void Looked() { g_looked = NowMs(); }
bool InPlay() { return NowMs() - g_looked < kPlayMs; }

void Add(float dx, float dy) {
    std::lock_guard lock(g_lock);
    g_dx += dx;
    g_dy += dy;
}

void Take(float& dx, float& dy) {
    std::lock_guard lock(g_lock);
    dx = g_dx;
    dy = g_dy;
    g_dx = g_dy = 0;
}

void TakeTurn(bool aim, float& right, float& up) {
    constexpr float kDegrees = 0.04f / 100;  // a count at one percent
    Take(right, up);
    right *= kDegrees * float(aim ? aim_sensitivity : sensitivity) * (invert_x ? -1.0f : 1.0f);
    up *= kDegrees * float(aim ? aim_sensitivity_y : sensitivity_y) * (invert_y ? 1.0f : -1.0f);
}

#ifdef _WIN32
void Start(void* hwnd) {
    g_hwnd = static_cast<HWND>(hwnd);
    RAWINPUTDEVICE d{1, 2, 0, g_hwnd};  // generic desktop page, mouse
    RegisterRawInputDevices(&d, 1, sizeof(d));
    SetTimer(g_hwnd, 0x6E5, 100, nullptr);  // the cursor goes free in a menu even when the mouse rests
}

bool Message(uint32_t msg, intptr_t lp, intptr_t* result) {
    if (!g_hwnd) return false;
    if (msg == WM_TIMER || msg == WM_KILLFOCUS) Hold(msg == WM_TIMER && Wanted());
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT && (g_held || keys::Cursor())) {
        SetCursor(g_held ? nullptr : Arrow());
        *result = TRUE;
        return true;
    }
    if (msg != WM_INPUT) return false;
    RAWINPUT ri;
    UINT size = sizeof(ri);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) return false;
    if (ri.header.dwType != RIM_TYPEMOUSE) return false;
    bool on = Wanted();
    Hold(on);
    if (on && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) Moved(float(ri.data.mouse.lLastX), float(ri.data.mouse.lLastY));
    return false;
}
#else
void Start(void*) {
    app::SetMouseLook({.wanted = Playing, .motion = Moved});
}
bool Message(uint32_t, intptr_t, intptr_t*) { return false; }
#endif

}  // namespace mouse
