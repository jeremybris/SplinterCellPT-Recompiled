// Hooks for Online.xbe, Versus. A strong definition replaces the recompiled function at that address.
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

#include "app/app.h"
#include "app/panel.h"
#include "common/mouse.h"
#include "common/port.h"
#include "common/shadows.h"
#include "core/log.h"
#include "versus/controls.h"
#include "xdk/hle.h"

const port::Program port::kProgram = port::Program::kVersus;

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
static bool g_map = false;     // in such a map, menu or not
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
    g_map = name != kEntry;
    g_in_map = g_map && !MenuOpen(ctx.ecx);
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

// ---- The engine's objects ------------------------------------------------------------------------------------------
// is the object's name (+20), a number in the engine's table of pointers to entries with the text at +C, this one?
static bool Named(uint32_t object, const char* name) {
    constexpr uint32_t kNames = 0x3846AC;
    const uint32_t entry = object ? kernel::G<uint32_t>(kernel::G<uint32_t>(kNames) + kernel::G<uint32_t>(object + 0x20) * 4) : 0;
    if (!entry) return false;
    for (uint32_t i = 0;; i++) {
        if (kernel::G<uint16_t>(entry + 12 + i * 2) != uint8_t(name[i])) return false;
        if (!name[i]) return true;
    }
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// As in the campaign: the player's camera, its projection just stored at +94 and not yet inverted, shows more to the
// sides, and the canvas's tiles are squeezed towards the middle or an edge, which the wider picture undoes.

// The HUD's own cameras, made to find where on the canvas something in the world is, for its marker or to aim at it.
// They keep the 4:3 view: what is drawn there is squeezed like the rest and so gets to its place.
static uint32_t g_hud_camera = 0;

// The player's ordinary view, for the FIELD OF VIEW row: binoculars and scopes have other angles than the player's own,
// 75 degrees for the spy and 95 for the mercenary; a sticky camera's passes through these.
static bool PlainView(uint32_t player) {
    constexpr uint32_t kFovAngle = 0x308, kDefaultFov = 0x4F4;
    if (!g_map || !player) return false;
    if (std::fabs(kernel::G<float>(player + kFovAngle) - kernel::G<float>(player + kDefaultFov)) > 0.01f) return false;
    const uint32_t frame = kernel::G<uint32_t>(player + 0xC), state = frame ? kernel::G<uint32_t>(frame + 0x18) : 0;
    return !Named(state, "s_UseObject_StickyCam") && !Named(state, "s_UseObject_StickyCam_SmoothToPosition") && !Named(state, "s_Cinematic");
}

void ScptCamera(X86Context& ctx, uint8_t*) {
    g_hud_camera = 0;
    for (uint32_t back : {0xAA5BDu, 0x15C990u, 0x15FBA9u, 0x17D280u, 0x19E492u, 0x1AB912u})
        if (kernel::G<uint32_t>(ctx.esp) == back) g_hud_camera = ctx.ecx;
    // the main view, and an actor drawn again over it, known by the return address one call farther out
    const uint32_t from = kernel::G<uint32_t>(ctx.esp);
    const bool main = from == 0x11FAA8 || (from == 0x11FB58 && kernel::G<uint32_t>(ctx.esp + 0x20) == 0xDC1C8);
    if ((!main && !g_hud_camera) || !PlainView(kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.esp + 4) + 0x30))) return;
    float& angle = kernel::G<float>(ctx.esp + 0x18);
    angle = port::Widened(angle, port::FovScale());
}

void ScptProjection(X86Context& ctx, uint8_t*) {
    if (std::exchange(g_hud_camera, 0) == ctx.ebx) return;
    if (!g_in_map || kernel::G<float>(ctx.esp + 0x34) < 640) return;  // a picture within the picture
    const uint32_t player = kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.ebx + 4) + 0x30);
    g_view = kernel::G<float>(ctx.ebx + 0x94);  // for the mouse, at the game's own angle
    if (player) g_view *= port::Tangent(kernel::G<float>(ctx.ebx + 0x1E4)) / port::Tangent(kernel::G<float>(player + 0x308));
    if (!app::Widescreen()) return;
    kernel::G<float>(ctx.ebx + 0x94) /= port::kWiden;
    port::SawWideView();
}

// ---- Ambient occlusion and shadows ---------------------------------------------------------------------------------
// The player's scene and the sky are drawn, light shafts and translucent surfaces are next: esi is the scene's context,
// ebp the renderer with its fog.
void ScptOcclusion(X86Context& ctx, uint8_t*) {
    if (!port::ambient_occlusion) return;
    const uint32_t scene = kernel::G<uint32_t>(ctx.esi), state = kernel::G<uint32_t>(ctx.ebp + 0x2AB08);
    port::Occlusion(&kernel::G<float>(scene + 0x94), kernel::G<uint32_t>(state + 0x518) != 0, kernel::G<float>(state + 0x51C), kernel::G<float>(state + 0x520));
}

// A light's shadow map is about to be drawn into: eax the colour surface, over a back buffer's memory, esi the depth.
static std::atomic<uint32_t> g_shadow_colour{0}, g_shadow_depth{0};
void ScptShadowTargets(X86Context& ctx, uint8_t*) {
    if (!ctx.eax || !ctx.esi) return;
    g_shadow_colour = kernel::G<uint32_t>(ctx.eax + 4) & 0x0FFFFFFF;
    g_shadow_depth = kernel::G<uint32_t>(ctx.esi + 4) & 0x0FFFFFFF;
}
static bool Is(const gpu::Surface& s, uint32_t format, uint32_t data) { return data && ((s.format >> 8) & 0xFF) == format && (s.data & 0x0FFFFFFF) == data; }
bool port::IsShadowDepth(const gpu::Surface& s, uint32_t, uint32_t) { return Is(s, 0x30, g_shadow_depth); }
bool port::IsShadowColour(const gpu::Surface& s) { return Is(s, 0x11, g_shadow_colour); }

// ---- The HUD in a wide view ----------------------------------------------------------------------------------------
// The HUD is drawn by functions of the game, here on entry, one within another at times, and after their return. A part
// of the HUD goes to the edge of a wide view it belongs to, the others stay in the middle: crosshairs, markers, the
// choice of gadgets, messages. The spy's and the mercenary's HUDs are each other's mirror image.
namespace hud {
enum class Place { kMiddle, kLeft, kRight, kSpot };  // kSpot: each tile by where it is
struct Part { uint32_t esp, back; Place place; };    // esp on entry and what is there, the return address
static Part g_parts[8];
static int g_count = 0;

static void Leave(uint32_t esp) {  // the parts that are over once the stack is back at esp
    while (g_count && (g_parts[g_count - 1].esp <= esp || kernel::G<uint32_t>(g_parts[g_count - 1].esp) != g_parts[g_count - 1].back)) g_count--;
}
static void Enter(uint32_t esp, Place place) {
    Leave(esp);
    if (g_count < 8) g_parts[g_count++] = {esp, kernel::G<uint32_t>(esp), place};
}
static void Now(uint32_t esp, Place place) {  // the function goes on with something else
    Leave(esp);
    if (g_count) g_parts[g_count - 1].place = place;
}
static bool Spy(uint32_t hud) {  // the player's pawn (+610), its kind (+A6F)
    const uint32_t pawn = kernel::G<uint32_t>(hud + 0x610);
    return pawn && !kernel::G<uint8_t>(pawn + 0xA6F);
}
}  // namespace hud

void ScptHudSpot(X86Context& ctx, uint8_t*) { hud::Enter(ctx.esp, hud::Place::kSpot); }
void ScptHudLeft(X86Context& ctx, uint8_t*) { hud::Enter(ctx.esp, hud::Place::kLeft); }
void ScptHudMiddle(X86Context& ctx, uint8_t*) { hud::Enter(ctx.esp, hud::Place::kMiddle); }
void ScptHudNowSpot(X86Context& ctx, uint8_t*) { hud::Now(ctx.esp, hud::Place::kSpot); }
void ScptHudNowMiddle(X86Context& ctx, uint8_t*) { hud::Now(ctx.esp, hud::Place::kMiddle); }
void ScptHudDone(X86Context& ctx, uint8_t*) { hud::Leave(ctx.esp); }
// the line of messages, beside the mercenary's gadget; ecx is the HUD
void ScptHudMessage(X86Context& ctx, uint8_t*) { hud::Enter(ctx.esp, hud::Spy(ctx.ecx) ? hud::Place::kLeft : hud::Place::kMiddle); }
// what to do with a mine on the wall; ecx is the HUD
void ScptHudMine(X86Context& ctx, uint8_t*) { hud::Enter(ctx.esp, hud::Spy(ctx.ecx) ? hud::Place::kRight : hud::Place::kMiddle); }

// The canvas's DrawTextJustified for scripts, on entry with the script's frame, its function at +4, and at its call that
// draws the text from the X at esp+8. The hints over a sticky camera's picture are at both edges.
static bool g_hints = false;
void ScptHudText(X86Context& ctx, uint8_t*) {
    g_hints = Named(kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.esp + 4) + 4), "DrawHUD");
    if (g_hints) hud::Enter(ctx.esp, hud::Place::kMiddle);
}
void ScptHudHint(X86Context& ctx, uint8_t*) {
    if (g_hints) hud::Now(ctx.esp, kernel::G<float>(ctx.esp + 8) < 320 ? hud::Place::kLeft : hud::Place::kRight);
}

// The canvas's tile, as in the campaign. This canvas is shown a tenth larger than the screen, about its middle: the x
// scale at [this+54] is 2.2 over its width. Others than the screen's are textures, a shadow's for one.
void ScptTile(X86Context& ctx, uint8_t*) {
    if (!port::WideFrame()) return;
    constexpr float kLarger = 1.1f;
    const float width = 2 * kLarger / kernel::G<float>(ctx.ecx + 0x54);
    float& x1 = kernel::G<float>(ctx.esp + 4);
    float& x2 = kernel::G<float>(ctx.esp + 12);
    if (!(width > 639) || (x1 <= 1 && x2 >= width - 1)) return;
    hud::Leave(ctx.esp);
    port::Side side = port::Side::kMiddle;
    if (hud::g_count) switch (hud::g_parts[hud::g_count - 1].place) {
        case hud::Place::kMiddle: break;
        case hud::Place::kLeft: side = port::Side::kLeft; break;
        case hud::Place::kRight: side = port::Side::kRight; break;
        case hud::Place::kSpot: {
            const float spot = (x1 + x2) / 2 / width;
            side = spot < 0.42f ? port::Side::kLeft : spot > 0.58f ? port::Side::kRight : port::Side::kMiddle;
        }
    }
    const float hidden = width / 2 * (1 - 1 / kLarger);
    port::Squeeze(x1, x2, hidden, width - hidden, side);
}

// ---- Recomp Settings and Quit Game in the menus --------------------------------------------------------------------
// The rows of the pages are made by the game's scripts. What every page has besides is the line of buttons at the
// bottom, with a Y that these do not use: on the Options pages, the profile's and the one within a match, it is Recomp
// Settings, on the Multiplayer menu and the menu within a match Quit Game.
enum class Extra { kNone, kSettings, kQuit };

static Extra ExtraButton(uint32_t page) {
    const uint32_t type = kernel::G<uint32_t>(page + 0x24);
    auto is = [&](const char* name) { return Named(type, name); };
    if (is("New_Profile_M") || is("All_Settings")) return Extra::kSettings;
    return is("Menu_Multi") || is("SSMenu_LANMainPage") || is("Start_Menu") ? Extra::kQuit : Extra::kNone;
}

// a page of the menus is drawn, on entry: ecx is the page. Its text for Y is given by the engine's own assignment.
void ScptMenuPage(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kButtonY = 0x1C4, kShown = 0x1DC, kY = 8, kAssign = 0x11260;
    const uint32_t page = ctx.ecx;
    versus::MenuLine(ctx, page);
    const Extra extra = ExtraButton(page);
    if (extra == Extra::kNone) return;
    const std::string text = versus::LineKey(versus::LineButton::kY) + (extra == Extra::kQuit ? port::QuitText() : "Recomp Settings");
    const uint32_t size = uint32_t(text.size()) + 1, now = kernel::G<uint32_t>(page + kButtonY);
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
