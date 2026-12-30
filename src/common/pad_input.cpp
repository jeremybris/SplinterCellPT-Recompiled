// The controller in port 0: a real one, the keyboard and the mouse's buttons (keys.cpp), and a script for unattended
// testing, merged.
//
// Script: set SCPT_INPUT_SCRIPT to a text file of lines "<from seconds> <to seconds> <NAME>", times counted from the
// first poll, or from SCPT_INPUT_T0 (Unix time in milliseconds) when that is set: so a
// script carries on across a restart of the process. Lines starting with # are skipped. It works without the window focus.
// Names:
//   UP DOWN LEFT RIGHT START BACK LTHUMB RTHUMB A B X Y BLACK WHITE LT RT LS_UP LS_DOWN LS_LEFT LS_RIGHT RS_UP RS_DOWN
//   RS_LEFT RS_RIGHT  the controller's
//   MOUSE:<x>:<y>     counts spread over the step
//   KEY+<key>         a key goes down, and comes up at the second time if that is later than the first; KEY-<key> lets
//                     go of it. The names are those in settings.toml: W, SPACE, SHIFT, F5, NUM1, LMB
//   WHEEL:<notches>, POINTER:<x>:<y> on the 640x480 picture, CLICK, RCLICK, TEXT:<letters>  once, at the first time
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "app/panel.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/port.h"
#include "core/input.h"
#include "core/log.h"

namespace {

enum : uint16_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStart = 16, kBack = 32, kLThumb = 64, kRThumb = 128 };
enum { kA, kB, kX, kY, kBlack, kWhite, kLT, kRT };

struct Step {
    double from, to;
    uint16_t buttons;
    int analog;  // index, -1 none
    int lx, ly;  // -1, 0, 1
    int rx = 0, ry = 0;
    float mx = 0, my = 0;  // mouse counts still to give
};

struct Event {
    double at;
    std::string what;  // for keys::Script, empty once given
};

std::vector<Step> g_script;
std::vector<Event> g_events;
bool g_script_loaded = false;
std::chrono::steady_clock::time_point g_start;

void LoadScript() {
    g_script_loaded = true;
    g_start = std::chrono::steady_clock::now();
    if (const char* t0 = std::getenv("SCPT_INPUT_T0"); t0 && *t0) {
        using namespace std::chrono;
        auto since = system_clock::now().time_since_epoch() - milliseconds(std::atoll(t0));
        g_start -= duration_cast<steady_clock::duration>(since);
    }
    const char* path = std::getenv("SCPT_INPUT_SCRIPT");
    if (!path || !*path) return;
    FILE* f = std::fopen(path, "r");
    if (!f) {
        LOGE("input script: cannot open %s", path);
        return;
    }
    static const struct {
        const char* name;
        uint16_t buttons;
        int analog, lx, ly;
    } kNames[] = {{"UP", kUp, -1, 0, 0},        {"DOWN", kDown, -1, 0, 0},     {"LEFT", kLeft, -1, 0, 0},
                  {"RIGHT", kRight, -1, 0, 0},  {"START", kStart, -1, 0, 0},   {"BACK", kBack, -1, 0, 0},
                  {"LTHUMB", kLThumb, -1, 0, 0}, {"RTHUMB", kRThumb, -1, 0, 0}, {"A", 0, kA, 0, 0},
                  {"B", 0, kB, 0, 0},           {"X", 0, kX, 0, 0},            {"Y", 0, kY, 0, 0},
                  {"BLACK", 0, kBlack, 0, 0},   {"WHITE", 0, kWhite, 0, 0},    {"LT", 0, kLT, 0, 0},
                  {"RT", 0, kRT, 0, 0},         {"LS_UP", 0, -1, 0, 1},        {"LS_DOWN", 0, -1, 0, -1},
                  {"LS_LEFT", 0, -1, -1, 0},    {"LS_RIGHT", 0, -1, 1, 0}};
    static const struct {
        const char* name;
        int rx, ry;
    } kRight[] = {{"RS_UP", 0, 1}, {"RS_DOWN", 0, -1}, {"RS_LEFT", -1, 0}, {"RS_RIGHT", 1, 0}};
    // those due before a restart have been given
    const double begun = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    auto event = [&](double at, const std::string& what) {
        if (at >= begun) g_events.push_back({at, what});
    };
    char line[128], name[64];
    while (std::fgets(line, sizeof(line), f)) {
        double from, to;
        if (line[0] == '#' || std::sscanf(line, "%lf %lf %63s", &from, &to, name) != 3) continue;
        const std::string what = name;
        for (const char* kind : {"KEY+", "KEY-", "WHEEL:", "POINTER:", "CLICK", "RCLICK", "TEXT:"})
            if (what.starts_with(kind)) event(from, what);
        if (what.starts_with("KEY+") && to > from) event(to, "KEY-" + what.substr(4));
        if (float mx, my; std::sscanf(name, "MOUSE:%f:%f", &mx, &my) == 2) g_script.push_back({from, to, 0, -1, 0, 0, 0, 0, mx, my});
        for (auto& n : kNames)
            if (!std::strcmp(n.name, name)) g_script.push_back({from, to, n.buttons, n.analog, n.lx, n.ly});
        for (auto& n : kRight)
            if (!std::strcmp(n.name, name)) g_script.push_back({from, to, 0, -1, 0, 0, n.rx, n.ry});
    }
    std::fclose(f);
    LOGR("input script: %zu steps from %s", g_script.size() + g_events.size(), path);
}

int16_t Axis(int dir, int16_t current) { return dir > 0 ? 32767 : dir < 0 ? -32768 : current; }

}  // namespace

static void ReadPad(int port, input::Pad& p) {
    if (port != 0) {
        if (app::panel::Steer(port, p)) p = input::Pad{.connected = p.connected};
        return;
    }
    if (!g_script_loaded) LoadScript();

    if (!g_script.empty() || !g_events.empty()) {
        double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
        for (Event& e : g_events)
            if (!e.what.empty() && t >= e.at) keys::Script(std::exchange(e.what, {}).c_str());
        for (Step& s : g_script) {
            if ((s.mx != 0 || s.my != 0) && t >= s.from) {  // the share due by now
                float part = t >= s.to ? 1.0f : float((t - s.from) / (s.to - s.from));
                mouse::Add(s.mx * part, s.my * part);
                s.mx -= s.mx * part;
                s.my -= s.my * part;
                s.from = t;
            }
            if (t < s.from || t >= s.to) continue;
            p.buttons |= s.buttons;
            if (s.analog >= 0) p.analog[s.analog] = 0xFF;
            p.lx = Axis(s.lx, p.lx);
            p.ly = Axis(s.ly, p.ly);
            p.rx = Axis(s.rx, p.rx);
            p.ry = Axis(s.ry, p.ry);
        }
    }

    // the settings have the controller: the game sees an idle pad
    if (app::panel::Steer(port, p)) p = input::Pad{.connected = p.connected};
    keys::Fill(p);
}

static std::atomic<uint32_t> g_held_b{0};  // a bit for each port

void ScptPadInput(int port, input::Pad& p) {
    ReadPad(port, p);
    const uint32_t bit = 1u << port;
    if (p.connected && p.analog[kB] > 0x20) g_held_b |= bit;
    else g_held_b &= ~bit;
}

bool port::HeldB() { return g_held_b != 0; }
