#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/port.h"
#include "common/shadows.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

void ScptPadInput(int port, input::Pad& pad);  // pad_input.cpp: keyboard and scripted pad

bool port::skip_intro = true;
bool port::resume_checkpoint = true;

constexpr uint32_t kGameFov = 75, kLeastFov = 45, kMostFov = 140;
uint32_t port::fov = kGameFov;
uint32_t port::shadow_resolution = 0;
uint32_t port::shadow_distance = 1;
uint32_t port::shadow_filter = 0;
uint32_t port::ambient_occlusion = 0;
uint32_t port::shader_model = 1;

float port::Tangent(float degrees) { return std::tan(degrees * 3.14159265f / 360); }
float port::FovScale() {
    return fov == kGameFov ? 1.0f : Tangent(float(std::clamp(fov, kLeastFov, kMostFov))) / Tangent(float(kGameFov));
}
// The engine draws less, or nothing, for a view narrower than 45 degrees or wider than 170.
float port::Widened(float degrees, float scale) {
    if (scale == 1) return degrees;
    return std::clamp(std::atan(Tangent(degrees) * scale) * 360 / 3.14159265f, 45.0f, 150.0f);
}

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
    const bool aim = plain > 0 && view > plain * 1.01f;
    float right, up;
    mouse::TakeTurn(aim, right, up);
    if (right == 0 && up == 0) return;
    const float scale = 65536.0f / 360.0f * (aim ? plain / view : 1.0f);
    rest_x += right * scale;
    rest_y += up * scale;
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
    const std::string angle = port::fov == kGameFov ? "75 (DEFAULT)" : std::to_string(port::fov);
    if (int step = app::panel::OptionRow("FIELD OF VIEW", angle.c_str())) {
        port::fov = uint32_t(std::clamp(int(port::fov) + step * 5, int(kLeastFov), int(kMostFov)));
        app::Save();
    }
}

// a row whose setting is one of a few values, each with its name
struct Choice {
    uint32_t value;
    const char* name;
};
template <int N>
static void ChoiceRow(const char* label, uint32_t& setting, const Choice (&choices)[N]) {
    int at = 0;
    for (int i = 0; i < N; i++)
        if (setting >= choices[i].value) at = i;  // one written into the file by hand counts as the next lower one
    if (int step = app::panel::OptionRow(label, choices[at].name)) {
        setting = choices[app::panel::Wrap(at, step, N)].value;
        app::Save();
    }
}

static void PictureRows() {
    static constexpr Choice kSizes[] = {{0, "AUTOMATIC"}, {1, "CONSOLE"}, {2, "2x"}, {4, "4x"}, {8, "8x"}};
    static constexpr Choice kDistances[] = {{1, "1x (DEFAULT)"}, {2, "2x"}, {4, "4x"}, {8, "8x"}};
    static constexpr Choice kFilters[] = {{0, "CONSOLE"}, {1, "SOFT"}};
    static constexpr Choice kOcclusions[] = {{0, "OFF"}, {1, "SSAO"}, {2, "GTAO"}};
    static constexpr Choice kModels[] = {{1, "1.1 (DEFAULT)"}, {3, "3.0"}};
    ChoiceRow("SHADOW RESOLUTION", port::shadow_resolution, kSizes);
    if (port::kProgram != port::Program::kVersus) ChoiceRow("SHADOW DISTANCE", port::shadow_distance, kDistances);
    ChoiceRow("SHADOW FILTER", port::shadow_filter, kFilters);
    ChoiceRow("AMBIENT OCCLUSION", port::ambient_occlusion, kOcclusions);
    ChoiceRow("SHADER MODEL", port::shader_model, kModels);
}

static void RestorePictureRows() {
    port::shadow_resolution = 0;
    port::shadow_distance = 1;
    port::shadow_filter = 0;
    port::ambient_occlusion = 0;
    port::shader_model = 1;
}

static bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    // the keys first: an Escape that ends the wait for a new key must not close the panel
    return keys::Message(hwnd, msg, wp, lp, result) || app::panel::Message(hwnd, msg, wp, lp, result) || mouse::Message(msg, lp, result);
}

// a controller that lies aside does not rumble; the keyboard is on the first one's port
static void Rumble(int port, uint16_t& left, uint16_t& right) {
    if (port == 0 && keys::KeyboardActive()) left = right = 0;
}

// the panel's rows for this game
static void GameRows() {
    if (app::panel::OptionRow("SKIP INTRO VIDEOS", port::skip_intro ? "ON" : "OFF")) {
        port::skip_intro = !port::skip_intro;
        app::Save();
    }
}

static void CampaignRows() {
    if (app::panel::OptionRow("START AT LAST CHECKPOINT", port::resume_checkpoint ? "ON" : "OFF")) {
        port::resume_checkpoint = !port::resume_checkpoint;
        app::Save();
    }
}

static void RestoreGameRows() {
    port::skip_intro = true;
}

static void Init() {
    keys::Init();
    app::panel::AddRows({"RESOLUTION", DisplayRows, [] {
        app::g_widescreen = 0;
        port::fov = kGameFov;
    }});
    app::panel::AddRows({"ANISOTROPIC FILTERING", PictureRows, RestorePictureRows});
    if (port::kProgram != port::Program::kFrontEnd) port::InstallRenderHooks();
    app::panel::AddRows({"AUDIO MODE", GameRows, RestoreGameRows});
    app::panel::AddRows({"AUDIO MODE", CampaignRows, [] { port::resume_checkpoint = true; }});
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
                {"resume_checkpoint", &port::resume_checkpoint, nullptr},
                {"skip_intro", &port::skip_intro, nullptr},
                {"widescreen", nullptr, &app::g_widescreen},
                {"fov", nullptr, &port::fov},
                {"shadow_resolution", nullptr, &port::shadow_resolution},
                {"shadow_distance", nullptr, &port::shadow_distance},
                {"shadow_filter", nullptr, &port::shadow_filter},
                {"ambient_occlusion", nullptr, &port::ambient_occlusion},
                {"shader_model", nullptr, &port::shader_model}},
    .load = keys::Load,
    .save = keys::Save,
    .init = Init,
    .loaded = nullptr,
    .window = mouse::Start,
    .message = Message,       // window messages first; true takes one
    .ui = app::panel::Draw,   // ImGui drawing each frame, the settings panel on F10
    .pad = ScptPadInput,      // keyboard as port 0, scripted pad
    .rumble = Rumble,
    .frame_aspect = port::FrameAspect,
    .cursor = keys::Cursor,
    .high_fps_warning = "Going higher than 60 f.p.s. may break the physics and A.I.",
};
