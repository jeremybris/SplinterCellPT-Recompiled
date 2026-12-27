#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "common/mouse.h"
#include "common/port.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

void ScptPadInput(int port, input::Pad& pad);  // pad_input.cpp: keyboard and scripted pad

bool port::skip_intro = true;

static std::atomic<bool> g_wide_seen{false};
static std::atomic<uint32_t> g_wide_view{0};  // the frame the last widened view was drawn in

void port::SawWideView() {
    g_wide_view = hle::FramesShown();
    g_wide_seen = true;
}
// counted in frames, not time: a frame held up half-way still belongs to its view
bool port::WideFrame() { return app::Widescreen() && g_wide_seen && hle::FramesShown() - g_wide_view <= 3; }
float port::FrameAspect() { return WideFrame() ? 16.0f / 9.0f : 4.0f / 3.0f; }

void port::LogLook(const char* what, uint32_t object, uint32_t bytes) {
    static const bool on = std::getenv("SCPT_LOG_LOOK") != nullptr;
    static std::vector<int32_t> last;
    static int n = 0;
    if (!on || ++n % 20) return;
    last.resize(bytes / 4);
    std::string line;
    for (uint32_t i = 0; i < bytes / 4; i++) {
        const int32_t v = kernel::G<int32_t>(object + i * 4);
        if (v != last[i] && v > -400000 && v < 400000 && line.size() < 200) {
            char t[48];
            std::snprintf(t, sizeof(t), " +%X:%d", i * 4, v);
            line += t;
        }
        last[i] = v;
    }
    LOGI("look: %s %08X in play %d%s", what, object, int(mouse::InPlay()), line.c_str());
}

void port::Look(int32_t& pitch, int32_t& yaw, float view, float plain) {
    static float rest_x = 0, rest_y = 0;  // the part of a unit still to turn
    float dx, dy;
    mouse::Take(dx, dy);
    if (dx == 0 && dy == 0) return;
    float scale = 0.04f * 65536.0f / 360.0f * float(mouse::sensitivity) / 100.0f;
    if (view > plain && plain > 0) scale *= plain / view;
    rest_x += dx * scale;
    rest_y += (mouse::invert_y ? dy : -dy) * scale;
    const int32_t x = int32_t(rest_x), y = int32_t(rest_y);
    rest_x -= float(x);
    rest_y -= float(y);
    yaw += x;
    pitch += y;
}

static void DisplayRows() {
    static const char* const kNames[] = {"AUTOMATIC", "ON", "OFF"};
    if (int step = app::panel::OptionRow("WIDESCREEN", kNames[app::g_widescreen < 3 ? app::g_widescreen : 0])) {
        app::g_widescreen = uint32_t(app::panel::Wrap(int(app::g_widescreen), step, 3));
        app::Save();
    }
}

static bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    return app::panel::Message(hwnd, msg, wp, lp, result) || mouse::Message(msg, lp, result);
}

// the panel's rows for this game
static void GameRows() {
    const std::string speed = std::to_string(mouse::sensitivity) + "%";
    if (int step = app::panel::OptionRow("MOUSE SENSITIVITY", speed.c_str())) {
        mouse::sensitivity = uint32_t(std::clamp(int(mouse::sensitivity) + step * 10, 10, 500));
        app::Save();
    }
    if (app::panel::OptionRow("INVERT MOUSE", mouse::invert_y ? "ON" : "OFF")) {
        mouse::invert_y = !mouse::invert_y;
        app::Save();
    }
    if (app::panel::OptionRow("SKIP INTRO VIDEOS", port::skip_intro ? "ON" : "OFF")) {
        port::skip_intro = !port::skip_intro;
        app::Save();
    }
}

static void RestoreGameRows() {
    mouse::sensitivity = 100;
    mouse::invert_y = false;
    port::skip_intro = true;
}

static void Init() {
    app::panel::AddRows({"RESOLUTION", DisplayRows, [] { app::g_widescreen = 0; }});
    app::panel::AddRows({"AUDIO MODE", GameRows, RestoreGameRows});
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Splinter Cell: Pandora Tomorrow",  // window and splash
    .short_title = L"Pandora Tomorrow",           // message boxes
    .name = L"SplinterCellPT",                    // window classes, crash dumps, handover event
    .log = "splintercellpt",                      // log file prefix
    .settings = "settings.toml",                  // settings file beside the exe
    .splash = L"splash",                          // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe, Offline.xbe and Online.xbe "
               L"with the game's folders beside them.",
    // each recompiled xbe and its exe, for title launches
    .images = {{"default.xbe", "SplinterCellPT"}, {"Offline.xbe", "SplinterCellPT_Campaign"}, {"Online.xbe", "SplinterCellPT_Versus"}},
    .options = {{"mouse_sensitivity", nullptr, &mouse::sensitivity}, {"mouse_invert_y", &mouse::invert_y, nullptr},
                {"skip_intro", &port::skip_intro, nullptr},
                {"widescreen", nullptr, &app::g_widescreen}},
    .load = nullptr,
    .save = nullptr,
    .init = Init,
    .loaded = nullptr,
    .window = mouse::Start,
    .message = Message,       // window messages first; true takes one
    .ui = app::panel::Draw,   // ImGui drawing each frame, the settings panel on F10
    .pad = ScptPadInput,      // keyboard as port 0, scripted pad
    .rumble = nullptr,
    .frame_aspect = port::FrameAspect,
};
