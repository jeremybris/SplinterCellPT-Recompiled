// Hooks for Offline.xbe, the campaign. A strong definition replaces the recompiled function at that address.
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "app/app.h"
#include "app/panel.h"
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

// ---- Recomp Settings in the Options menu ---------------------------------------------------------------------------
// The pause menu's Options page has the tabs SOUND and VIDEO. A fourth row of a tab's kind already exists: the button of
// an effects volume the game never shows, last but four in the sound box. It trades places with a label the video box
// never shows either, so no list grows, and becomes the video box's last row. Texts are changed inside buffers the page
// owns itself. The page is kept, and each time it opens its script lists the controls as they were: they trade again.
namespace menu {
constexpr uint32_t kNames = 0x4D4F54;  // the engine's names: pointers to entries with the text at +C
constexpr uint32_t kName = 0x20, kClass = 0x24, kOwner = 0x30, kFlags = 0x68, kHint = 0x70, kPlace = 0x80;
constexpr uint32_t kCaption = 0x3C4, kFont = 0x3D4, kNavigate = 0x3F8, kControls = 0x400;
constexpr uint32_t kSoundBox = 0x49C, kVideoBox = 0x4A0, kSoundSlider = 0x4AC, kButton = 0x4BC, kLabel = 0x4E4, kPosition = 0x4F4;
constexpr uint32_t kPrompts = 0x3E8, kMessage = 0x44C, kLocalized = 0x104, kPromptText = 0x3C4;
constexpr uint32_t kVisible = 8;

uint32_t& Field(uint32_t object, uint32_t at) { return kernel::G<uint32_t>(object + at); }

bool Named(uint32_t object, const char* name) {
    if (!object) return false;
    const uint32_t entry = Field(Field(kNames, 0), Field(object, kName) * 4);
    return entry && !std::strcmp(&kernel::G<char>(entry + 12), name);
}

// where a box lists that control, 0 if it does not
// the pages with Quit Game: the campaign's first menu and the pause menu, unless a question is open over them
bool QuitPage(uint32_t page) {
    if (!page) return false;
    const uint32_t type = Field(page, kClass);
    return (Named(type, "MenuMainMenu") || Named(type, "DemoMenuInGamePause")) && !Field(page, kMessage);
}

uint32_t Slot(uint32_t box, uint32_t control) {
    const uint32_t list = Field(box, kControls), count = Field(box, kControls + 4);
    for (uint32_t i = 0; i < count; i++)
        if (Field(list, i * 4) == control) return list + i * 4;
    return 0;
}

// gives a string the buffer of a longer one that is not shown, and that text
bool SetText(uint32_t object, uint32_t string, uint32_t spare, const char* text) {
    const uint32_t size = uint32_t(std::strlen(text)) + 1;
    if (Field(spare, 8) < size || !Field(spare, 0)) return false;
    for (uint32_t i = 0; i < 12; i += 4) std::swap(Field(object, string + i), Field(spare, i));
    for (uint32_t i = 0; i < size; i++) kernel::G<uint16_t>(Field(object, string) + i * 2) = uint8_t(text[i]);
    Field(object, string + 4) = size;
    return true;
}

bool IsRow(uint32_t control) { return Named(control, "btnSFX") && Named(Field(control, kOwner), "boxVideo"); }
}  // namespace menu

// a page of the menus is drawn, on entry: ecx is the page
void ScptMenuPage(X86Context& ctx, uint8_t*) {
    using namespace menu;
    const uint32_t page = ctx.ecx;
    if (!Named(Field(page, kClass), "MenuOptions")) return;
    const uint32_t button = Field(page, kButton), label = Field(page, kLabel), position = Field(page, kPosition);
    const uint32_t sound = Field(page, kSoundBox), video = Field(page, kVideoBox), slider = Field(page, kSoundSlider);
    if (!Named(button, "btnSFX") || !Named(sound, "boxSound")) return;
    if (!Named(video, "boxVideo") || !Named(label, "theTextScreenBrightness_xbox") || !Named(position, "btnPosition_xbox") ||
        !Named(slider, "theSliderSFX")) return;
    const uint32_t from = Slot(sound, button), to = Slot(video, label);
    if (!from || !to) return;  // done
    uint8_t& localized = kernel::G<uint8_t>(button + 0x104);  // the caption is the key of a text in the game's language files
    if ((localized & 1) && (!SetText(button, kCaption, button + kHint, "RECOMP SETTINGS") || !SetText(button, kFont, slider + kHint, "GUITitleFont"))) return;
    localized &= ~1;

    // last in the box, since the list is also the way from row to row
    const uint32_t last = Field(video, kControls) + (Field(video, kControls + 4) - 1) * 4;
    for (uint32_t at = to; at < last; at += 4) Field(at, 0) = Field(at, 4);
    Field(last, 0) = button;
    Field(from, 0) = label;
    Field(button, kOwner) = video;
    Field(label, kOwner) = sound;

    for (uint32_t i = 0; i < 16; i += 4) Field(button, kPlace + i) = Field(position, kPlace + i);  // top, left, width, height
    kernel::G<float>(button + kPlace) += 30;                                                      // the rows' distance
    Field(button, kNavigate) = Field(button, kNavigate + 4) = 0;  // left and right no longer turn the volume
    Field(button, kFlags) |= kVisible;
    LOGI("campaign: Recomp Settings added to the Options menu");
}

// a control of the menus, esi, has a key for its script: [edi] is the key, [ebx] what happened to it. A on the row above
// is handled here, true, since its page would take it for a volume.
bool ScptMenuKey(X86Context& ctx, uint8_t*) {
    constexpr uint8_t kA = 0xCA, kY = 0xC8, kReleased = 3;
    if (kernel::G<uint8_t>(ctx.edi) == kY && menu::QuitPage(menu::Field(ctx.esi, menu::kOwner))) {
        if (kernel::G<uint8_t>(ctx.ebx) == kReleased) port::QuitPressed();
        return true;
    }
    if (kernel::G<uint8_t>(ctx.edi) != kA || !menu::IsRow(ctx.esi)) return false;
    if (kernel::G<uint8_t>(ctx.ebx) == kReleased) app::panel::Open();
    return true;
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

// ---- Quit Game in the menus ----------------------------------------------------------------------------------------
// All pages share the four button prompts at the bottom. The first menu and the pause menu do not use the Y: it is
// Quit Game while they are drawn, and what it was before right after. The text stands in the prompt's Hint, never shown.
static uint32_t g_prompt = 0;  // the prompt while it is changed
static uint32_t g_was[4];      // its place
static uint32_t g_was_flags;
static uint8_t g_was_localized;

// a page, esi, is about to draw what is on it
void ScptMenuPrompt(X86Context& ctx, uint8_t*) {
    using namespace menu;
    g_prompt = 0;
    if (!QuitPage(ctx.esi) || Field(ctx.esi, kPrompts + 4) < 4) return;
    const uint32_t prompt = Field(Field(ctx.esi, kPrompts), 3 * 4);
    if (!Named(prompt, "GUI_BTN_Square_XBox") || (Field(prompt, kFlags) & kVisible)) return;
    if (!SetText(prompt, kPromptText, prompt + kHint, port::QuitText())) return;
    g_prompt = prompt;
    for (uint32_t i = 0; i < 4; i++) g_was[i] = Field(prompt, kPlace + i * 4);
    g_was_flags = Field(prompt, kFlags);
    g_was_localized = kernel::G<uint8_t>(prompt + kLocalized);
    kernel::G<float>(prompt + kPlace + 4) = 286;  // left and width, between the B and the A
    kernel::G<float>(prompt + kPlace + 8) = 160;
    kernel::G<uint8_t>(prompt + kLocalized) &= ~1;
    Field(prompt, kFlags) |= kVisible;
}

// it has been drawn
void ScptMenuPromptDone(X86Context&, uint8_t*) {
    using namespace menu;
    if (!g_prompt) return;
    for (uint32_t i = 0; i < 12; i += 4) std::swap(Field(g_prompt, kPromptText + i), Field(g_prompt, kHint + i));
    for (uint32_t i = 0; i < 4; i++) Field(g_prompt, kPlace + i * 4) = g_was[i];
    Field(g_prompt, kFlags) = g_was_flags;
    kernel::G<uint8_t>(g_prompt + kLocalized) = g_was_localized;
    g_prompt = 0;
}

// The pause menu opening and closing: the game has told its sounds to fade out or in, then only updates them for 0.2 s,
// which stood the picture still. Every frame updates them too, so the fade goes on without that: true ends the wait once
// the sound engine has had a turn, which it gets every fifth update. A map's start keeps the wait, under its loading screen
bool ScptSoundFade(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kBegan = 0x10, kReturn = 0x18, kMapStart = 0x9CBE0;
    constexpr int kTurns = 5;
    static uint64_t began = 0;
    static int turns = 0;
    if (kernel::G<uint32_t>(ctx.esp + kReturn) == kMapStart) return false;
    if (uint64_t t = kernel::G<uint64_t>(ctx.esp + kBegan); t != began) {
        began = t;
        turns = 0;
    }
    return turns++ >= kTurns;
}
