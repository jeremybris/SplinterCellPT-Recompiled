// Quit Game, a button of the three programs' menus
#include <chrono>

#include "app/app.h"
#include "common/port.h"

namespace port {
using Clock = std::chrono::steady_clock;
static bool g_asked = false;
static Clock::time_point g_when;

static bool Asked() { return g_asked && Clock::now() - g_when < std::chrono::seconds(4); }

const char* QuitText() { return Asked() ? "Quit? Press Again" : "Quit Game"; }

void QuitPressed() {
    if (Asked()) return app::Quit();
    g_asked = true;
    g_when = Clock::now();
}
}  // namespace port
