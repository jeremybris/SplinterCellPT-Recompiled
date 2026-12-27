// Hooks for Online.xbe, Versus. A strong definition replaces the recompiled function at that address.
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "app/panel.h"
#include "common/mouse.h"
#include "common/port.h"
#include "core/log.h"
#include "xdk/hle.h"

// ---- Startup -------------------------------------------------------------------------------------------------------
// The XAPI's look at the DVD drive: it asks for the pressed disc's signed control data, which no PC drive or disc image
// has. The game runs from the player's own disc image, so the answer is STATUS_SUCCESS. A failure here would leave for
// the dashboard before the save drive U: is mounted.
X86_FUNC(sub_0001CED8) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// ---- Mouse look ----------------------------------------------------------------------------------------------------
static bool g_in_map = false;  // playing: in a map other than Entry, the one the menus run in, and no menu is open
static float g_view = 0;       // the x scale of the last player's view drawn, before it is widened

// The in-game menu does not pause the map, which goes on being drawn behind it. PlayerController.Player (+480), its
// GUIController (+64) and that one's ActivePage (+74), empty without a menu
static bool MenuOpen(uint32_t controller) {
    const uint32_t player = kernel::G<uint32_t>(controller + 0x480);
    const uint32_t gui = player ? kernel::G<uint32_t>(player + 0x64) : 0;
    return gui && kernel::G<uint32_t>(gui + 0x74);
}

// Unreal's PlayerTick event, this in ecx: not while the game is paused, but in the menus' map too. An object's outermost
// outer (+18) is its map's package, and names (+20) have fixed numbers in the engine: D9 is Entry. The mouse turns the
// controller itself, pitch at +E0 and yaw at +E4, as in the campaign.
void ScptPlayerTick(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kEntry = 0xD9;
    uint32_t top = ctx.ecx;
    for (int i = 0; i < 8 && kernel::G<uint32_t>(top + 0x18); i++) top = kernel::G<uint32_t>(top + 0x18);
    const uint32_t name = kernel::G<uint32_t>(top + 0x20);
    g_in_map = name != kEntry && !MenuOpen(ctx.ecx);
    if (static const bool log = std::getenv("SCPT_LOG_LOOK") != nullptr; log) {
        static uint32_t last = 0;
        static float last_view = 0;
        static int last_menu = -1;
        if (const int menu = MenuOpen(ctx.ecx); menu != last_menu) LOGI("look: menu %d", last_menu = menu);
        if (name != last) LOGI("look: map name %X", last = name);
        if (g_view != last_view) LOGI("look: view scale %.4f", last_view = g_view);
    }
    if (!g_in_map) return;
    mouse::Looked();
    constexpr float kPlainView = 1.4335f;
    port::Look(kernel::G<int32_t>(ctx.ecx + 0xE0), kernel::G<int32_t>(ctx.ecx + 0xE4), g_view, kPlainView);
    port::LogLook("versus", ctx.ecx, 0x200);
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// As in the campaign: the player's camera, its projection just stored at +94 and not yet inverted, shows more to the
// sides, and the canvas's tiles are squeezed towards the middle, which the wider picture undoes.
void ScptProjection(X86Context& ctx, uint8_t*) {
    if (!g_in_map || kernel::G<float>(ctx.esp + 0x34) < 640) return;  // a picture within the picture
    g_view = kernel::G<float>(ctx.ebx + 0x94);
    if (!app::Widescreen()) return;
    kernel::G<float>(ctx.ebx + 0x94) /= port::kWiden;
    port::SawWideView();
}

void ScptTile(X86Context& ctx, uint8_t*) {
    if (!port::WideFrame()) return;
    float& x1 = kernel::G<float>(ctx.esp + 4);
    float& x2 = kernel::G<float>(ctx.esp + 12);
    if (x1 <= 1 && x2 >= 639) return;
    x1 = 320 + (x1 - 320) / port::kWiden;
    x2 = 320 + (x2 - 320) / port::kWiden;
}

// ---- Recomp Settings and Quit Game in the menus --------------------------------------------------------------------
// The rows of the pages are made by the game's scripts. What every page has besides is the line of buttons at the
// bottom, with a Y that these do not use: on the Options pages, the profile's and the one within a match, it is Recomp
// Settings, on the Multiplayer menu and the menu within a match Quit Game.
enum class Extra { kNone, kSettings, kQuit };

static Extra ExtraButton(uint32_t page) {
    constexpr uint32_t kNames = 0x3846AC;  // the engine's names: pointers to entries with the text at +C
    const uint32_t type = kernel::G<uint32_t>(page + 0x24);
    const uint32_t entry = type ? kernel::G<uint32_t>(kernel::G<uint32_t>(kNames) + kernel::G<uint32_t>(type + 0x20) * 4) : 0;
    if (!entry) return Extra::kNone;
    auto is = [&](const char* name) {
        for (uint32_t i = 0;; i++) {
            if (kernel::G<uint16_t>(entry + 12 + i * 2) != uint8_t(name[i])) return false;
            if (!name[i]) return true;
        }
    };
    if (is("New_Profile_M") || is("All_Settings")) return Extra::kSettings;
    return is("Menu_Multi") || is("SSMenu_LANMainPage") || is("Start_Menu") ? Extra::kQuit : Extra::kNone;
}

// a page of the menus is drawn, on entry: ecx is the page. Its text for Y is given by the engine's own assignment.
void ScptMenuPage(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kButtonY = 0x1C4, kShown = 0x1DC, kY = 8, kAssign = 0x11260;
    const uint32_t page = ctx.ecx;
    const Extra extra = ExtraButton(page);
    if (extra == Extra::kNone) return;
    const char* text = extra == Extra::kQuit ? port::QuitText() : "Recomp Settings";
    const uint32_t size = uint32_t(std::strlen(text)) + 1, now = kernel::G<uint32_t>(page + kButtonY);
    bool same = now && kernel::G<uint32_t>(page + kButtonY + 4) == size;
    for (uint32_t i = 0; same && i < size; i++) same = kernel::G<uint16_t>(now + i * 2) == uint8_t(text[i]);
    if (same && (kernel::G<uint32_t>(page + kShown) & kY)) return;
    const X86Context before = ctx;
    ctx.esp -= (size * 2 + 3) & ~3u;
    for (uint32_t i = 0; i < size; i++) kernel::G<uint16_t>(ctx.esp + i * 2) = uint8_t(text[i]);
    ctx.ecx = page + kButtonY;
    kernel::CallGuest(ctx, kAssign, {ctx.esp});
    ctx = before;
    kernel::G<uint32_t>(page + kShown) |= kY;
}

// a page, esi, has a key, [edi], before its rows do: [ebx] is what happened to it, ecx the page's flags with the button
// that lights up, not yet stored. True, handled, for Y on the pages above.
bool ScptMenuKey(X86Context& ctx, uint8_t*) {
    constexpr uint8_t kY = 0xCB, kReleased = 3;
    if (kernel::G<uint8_t>(ctx.edi) != kY) return false;
    const Extra extra = ExtraButton(ctx.esi);
    if (extra == Extra::kNone) return false;
    kernel::G<uint32_t>(ctx.esi + 0x1DC) = ctx.ecx;
    if (kernel::G<uint8_t>(ctx.ebx) != kReleased) return true;
    if (extra == Extra::kQuit) port::QuitPressed();
    else app::panel::Open();
    return true;
}
