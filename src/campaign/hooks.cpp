// Hooks for Offline.xbe, the campaign. A strong definition replaces the recompiled function at that address.
#include <cstdlib>
#include <cstring>
#include <string>

#include "app/app.h"
#include "common/mouse.h"
#include "common/port.h"
#include "core/log.h"
#include "kernel/crypto.h"
#include "xdk/hle.h"

// ---- Startup -------------------------------------------------------------------------------------------------------
// The XAPI's look at the DVD drive: it asks for the pressed disc's signed control data, which no PC drive or disc image
// has. The game runs from the player's own disc image, so the answer is STATUS_SUCCESS. A failure here would leave for
// the dashboard before the save drive U: is mounted.
X86_FUNC(sub_00213E12) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// ---- The Versus profile --------------------------------------------------------------------------------------------
// Making a profile here also writes online.prf for Versus: a fixed text with its signature, both constants in this
// program. The signature was made with a real console's key, which this port does not have (its XboxSignatureKey is all
// zeros), so Versus would call the profile damaged. It is signed again with the port's own key before it is written.
// The function's third argument is the file, its fourth the size: 20 bytes of signature, the text's size, the text.
void ScptOnlineProfile(X86Context& ctx, uint8_t*) {
    const uint32_t file = kernel::G<uint32_t>(ctx.esp + 12);
    const uint32_t size = kernel::G<uint32_t>(ctx.esp + 16);
    if (size < 24 || kernel::G<uint32_t>(file + 20) != size - 24) {
        LOGW("campaign: online.prf has an unknown layout, %u bytes", size);
        return;
    }
    const uint8_t key[16] = {};
    crypto::Hmac(key, sizeof key, &kernel::G<uint8_t>(file + 20), size - 20, nullptr, 0, &kernel::G<uint8_t>(file));
}

// ---- Mouse look ----------------------------------------------------------------------------------------------------
static bool g_menu_map = false;  // the map behind the main menu, where the player's tick runs too

static float g_view = 0;  // the x scale of the last player's view drawn, before it is widened

// Unreal's PlayerTick event, this in ecx: only while the game is not paused, so not in the pause menu, a pop-up or a
// load. The mouse turns the controller itself (Rotation, pitch at +158 and yaw at +15C): the stick's axis goes through a
// curve and stops at 27000 units a second, too slow for a hand. The game's camera follows and keeps its own limits.
void ScptPlayerTick(X86Context& ctx, uint8_t*) {
    if (g_menu_map) return;
    mouse::Looked();
    constexpr float kPlainView = 1.3033f;
    port::Look(kernel::G<int32_t>(ctx.ecx + 0x158), kernel::G<int32_t>(ctx.ecx + 0x15C), g_view, kPlainView);
    port::LogLook("campaign", ctx.ecx, 0x600);
    if (static const bool log = std::getenv("SCPT_LOG_LOOK") != nullptr; log) {
        static float last = 0;
        if (g_view != last) LOGI("look: view scale %.4f", last = g_view);
    }
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// The game draws 4:3 only. Its projection matrices take a horizontal field of view; dividing the x scale shows more to
// the sides and leaves the height as it was. Culling is worked out from the same matrix after this.
static bool PlayerView(uint32_t scene, uint32_t matrix) {
    const uint32_t target = kernel::G<uint32_t>(scene + 4);
    return kernel::G<uint32_t>(target + 0x80) >= 640  // not a picture within the picture
        && kernel::G<float>(matrix + 0x2C) == 1.0f && kernel::G<float>(matrix + 0x3C) == 0.0f;  // nor a flat one
}

// a scene's projection is stored at +8C, whichever way it was made
void ScptProjection(X86Context& ctx, uint8_t*) {
    const uint32_t matrix = ctx.ebx + 0x8C;
    if (!PlayerView(ctx.ebx, matrix)) return;
    g_view = kernel::G<float>(matrix);
    if (!app::Widescreen()) return;
    kernel::G<float>(matrix) /= port::kWiden;
    port::SawWideView();
}

// the same camera made again for near and far slices of the scene
void ScptSliceProjection(X86Context& ctx, uint8_t*) {
    if (app::Widescreen() && PlayerView(ctx.ebx, ctx.eax)) kernel::G<float>(ctx.eax) /= port::kWiden;
}

// The canvas's tile: X1, Y1, X2, Y2 in pixels of a canvas as wide as [this+18]. Text is drawn with it too. Over a wide
// view each tile is squeezed towards the middle, which the wider picture undoes. One across the whole width, a fade or
// a goggles' effect, still covers it all.
void ScptTile(X86Context& ctx, uint8_t*) {
    if (!port::WideFrame()) return;
    const float width = float(kernel::G<int32_t>(ctx.ecx + 0x18));
    float& x1 = kernel::G<float>(ctx.esp + 4);
    float& x2 = kernel::G<float>(ctx.esp + 12);
    if (width < 640 || (x1 <= 1 && x2 >= width - 1)) return;
    x1 = width / 2 + (x1 - width / 2) / port::kWiden;
    x2 = width / 2 + (x2 - width / 2) / port::kWiden;
}

// ---- Testing -------------------------------------------------------------------------------------------------------
// SCPT_LEVEL=<map>, such as 1_1_1_EMBASSY, starts in that map in place of what the launch data names. Once: the game
// starts this program again for each map, and those starts go where the game sends them. SCPT_LEVEL=+<map> leaves the
// menu alone and takes the place of the map that is started from there.
void ScptCommandLine(X86Context& ctx, uint8_t*) {
    std::string map;
    auto note = [&] {
        map.clear();
        for (uint32_t i = 0; i < 380; i++) {
            uint16_t c = kernel::G<uint16_t>(ctx.ebp - 0x310 + i * 2);
            if (!c) break;
            map += char(c);
        }
        g_menu_map = map.find("MAPNAME=") == std::string::npos || map.find("0_0_0_MENU") != std::string::npos;
        LOGI("campaign: command line '%s'", map.c_str());
    };
    note();
    const char* level = std::getenv("SCPT_LEVEL");
    if (!level || !*level) return;
    if (*level == '+') {  // "+<map>": in place of the first map a profile starts, so with that profile
        if (g_menu_map) return;
        level++;
    }
    const size_t rest = map.find(' ');  // the profile's own settings follow the map
    std::string line = std::string("MAPNAME=") + level + (rest == std::string::npos ? "" : map.substr(rest));
    if (line.size() > 380) return;  // the buffer runs to ebp
    for (size_t i = 0; i <= line.size(); i++) kernel::G<uint16_t>(ctx.ebp - 0x310 + uint32_t(i) * 2) = uint8_t(line.c_str()[i]);
    note();
#ifdef _WIN32
    _putenv_s("SCPT_LEVEL", "");
#else
    unsetenv("SCPT_LEVEL");
#endif
}
