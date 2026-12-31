// Hooks for Offline.xbe, the campaign. A strong definition replaces the recompiled function at that address.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include "app/app.h"
#include "app/panel.h"
#include "campaign/controls.h"
#include "common/hdr.h"
#include "common/mouse.h"
#include "common/port.h"
#include "common/shadows.h"
#include "core/log.h"
#include "kernel/crypto.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

const port::Program port::kProgram = port::Program::kCampaign;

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

// ---- The game's console ------------------------------------------------------------------------------------------------
// Runs a command as the game's scripts do: the engine's Exec, with the text and the game's log. player is its controller.
void controls::Command(X86Context& ctx, uint32_t player, const char* text) {
    constexpr uint32_t kLevel = 0xBC, kEngine = 0x90, kExec = 0x2C, kLog = 0x42BAB4;
    const X86Context saved = ctx;
    const uint32_t size = uint32_t(std::strlen(text)) + 1;
    ctx.esp = (ctx.esp - 0x100 - size * 2) & ~15u;  // the text goes on the game's stack
    const uint32_t string = ctx.esp;
    for (uint32_t i = 0; i < size; i++) kernel::G<uint16_t>(string + i * 2) = uint8_t(text[i]);
    ctx.ecx = kernel::G<uint32_t>(kernel::G<uint32_t>(player + kLevel) + kEngine) + kExec;
    kernel::CallGuest(ctx, kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.ecx)), {string, kernel::G<uint32_t>(kLog)});
    ctx = saved;
}
using controls::Command;

// Closes all pages of the menus: the script event CloseAll of their controller.
static void CloseMenus(X86Context& ctx, uint32_t controller) {
    constexpr uint32_t kCloseAll = 0x4E9804, kFindFunction = 0x4E0F0, kProcessEvent = 0x10;
    const X86Context saved = ctx;
    ctx.esp = (ctx.esp - 0x100) & ~15u;
    const uint32_t cancel = ctx.esp;  // its parameter: closed for good, not cancelled
    kernel::G<uint32_t>(cancel) = 0;
    ctx.ecx = controller;
    if (const uint32_t function = kernel::CallGuest(ctx, kFindFunction, {kernel::G<uint32_t>(kCloseAll), 0})) {
        ctx.ecx = controller;
        kernel::CallGuest(ctx, kernel::G<uint32_t>(kernel::G<uint32_t>(controller) + kProcessEvent), {function, cancel, 0});
    }
    ctx = saved;
}

namespace checkpoint { void Tick(X86Context& ctx, uint32_t player); }

// ---- Mouse look ----------------------------------------------------------------------------------------------------
static bool g_menu_map = false;  // the map behind the main menu, where the player's tick runs too
bool controls::MenuMap() { return g_menu_map; }

static float g_view = 0;  // the x scale of the last player's view drawn, before it is widened

// Unreal's PlayerTick event, this in ecx: only while the game is not paused, so not in the pause menu, a pop-up or a
// load. The mouse turns the controller itself (Rotation, pitch at +158 and yaw at +15C): the stick's axis goes through a
// curve and stops at 27000 units a second, too slow for a hand. The game's camera follows and keeps its own limits.
void ScptPlayerTick(X86Context& ctx, uint8_t*) {
    if (g_menu_map) return;
    checkpoint::Tick(ctx, ctx.ecx);
    mouse::Looked();
    if (controls::Tick(ctx, ctx.ecx, kernel::G<float>(ctx.esp + 4))) return;
    constexpr float kPlainView = 1.3033f;
    port::Look(kernel::G<int32_t>(ctx.ecx + 0x158), kernel::G<int32_t>(ctx.ecx + 0x15C), g_view, kPlainView);
    port::LogLook("campaign", ctx.ecx, 0x600);
    if (static const bool log = std::getenv("SCPT_LOG_LOOK") != nullptr; log) {
        static float last = 0;
        if (g_view != last) LOGI("look: view scale %.4f", last = g_view);
    }
}

// ---- The engine's objects ------------------------------------------------------------------------------------------
constexpr uint32_t kNames = 0x4D4F54;  // the engine's names: pointers to entries with the text at +C
constexpr uint32_t kName = 0x20, kClass = 0x24, kSuper = 0x2C;

static uint32_t& Field(uint32_t object, uint32_t at) { return kernel::G<uint32_t>(object + at); }

static bool Named(uint32_t object, const char* name) {
    if (!object) return false;
    const uint32_t entry = Field(Field(kNames, 0), Field(object, kName) * 4);
    return entry && !std::strcmp(&kernel::G<char>(entry + 12), name);
}

// ---- Widescreen ----------------------------------------------------------------------------------------------------
// The game draws 4:3 only. Its projection matrices take a horizontal field of view; dividing the x scale shows more to
// the sides and leaves the height as it was. Culling is worked out from the same matrix after this.
static bool PlayerView(uint32_t scene, uint32_t matrix) {
    const uint32_t target = kernel::G<uint32_t>(scene + 4);
    return kernel::G<uint32_t>(target + 0x80) >= 640  // not a picture within the picture
        && kernel::G<float>(matrix + 0x2C) == 1.0f && kernel::G<float>(matrix + 0x3C) == 0.0f;  // nor a flat one
}

// The player's ordinary view, the one the FIELD OF VIEW row is for: not a scope, a goggle's zoom, the optic cable, a sticky
// camera or a cutscene, which have angles of their own, nor the lock and the keypad held up to the camera.
static bool PlainView(uint32_t player) {
    constexpr uint32_t kPawn = 0x360, kFovAngle = 0x368, kViewTarget = 0x51C, kDesiredFov = 0x520, kUsingAirCamera = 0x54C, kInCinematic = 0x7C8;
    if (g_menu_map || !player) return false;
    if (std::fabs(kernel::G<float>(player + kFovAngle) - kernel::G<float>(player + kDesiredFov)) > 0.01f) return false;
    if ((Field(player, kInCinematic) & 1) || (Field(player, kUsingAirCamera) & 1)) return false;
    if (Field(player, kViewTarget) != Field(player, kPawn)) return false;
    const uint32_t frame = Field(player, 0xC), state = frame ? Field(frame, 0x1C) : 0;
    return !Named(state, "s_PickLock") && !Named(state, "s_KeyPadInteract") && !Named(state, "s_LaserMicTargeting");
}

// a camera of the scene is made, on entry: the viewport at esp+4, the angle at esp+24. The main view, a mirror's and a
// second drawing of the main one; the canvas's pictures keep theirs.
void ScptScene(X86Context& ctx, uint8_t*) {
    const uint32_t from = kernel::G<uint32_t>(ctx.esp);
    if (from != 0x97992 && from != 0x97FC4 && from != 0x9870B) return;
    if (!PlainView(Field(kernel::G<uint32_t>(ctx.esp + 4), 0x34))) return;
    float& angle = kernel::G<float>(ctx.esp + 0x24);
    angle = port::Widened(angle, port::FovScale());
}

// a scene's projection is stored at +8C, whichever way it was made. The mouse goes by the view at the game's own angle.
void ScptProjection(X86Context& ctx, uint8_t*) {
    const uint32_t matrix = ctx.ebx + 0x8C;
    if (!PlayerView(ctx.ebx, matrix)) return;
    const uint32_t player = Field(Field(ctx.ebx, 4), 0x34);
    g_view = kernel::G<float>(matrix);
    if (player) g_view *= port::Tangent(kernel::G<float>(ctx.ebx + 0x214)) / port::Tangent(kernel::G<float>(player + 0x368));
    if (!app::Widescreen()) return;
    kernel::G<float>(matrix) /= port::kWiden;
    port::SawWideView();
}

// the same camera made again for near and far slices of the scene
void ScptSliceProjection(X86Context& ctx, uint8_t*) {
    if (app::Widescreen() && PlayerView(ctx.ebx, ctx.eax)) kernel::G<float>(ctx.eax) /= port::kWiden;
}

// ---- Ambient occlusion and shadows ---------------------------------------------------------------------------------
// The player's scene is drawn, its sorted translucent surfaces are next. eax is the scene, the zone's fog is at esp+1C.
void ScptOcclusion(X86Context& ctx, uint8_t*) {
    if (!port::ambient_occlusion || !PlayerView(ctx.eax, ctx.eax + 0x8C)) return;
    const uint32_t zone = kernel::G<uint32_t>(ctx.esp + 0x1C);
    port::Occlusion(&kernel::G<float>(ctx.eax + 0x8C), (Field(zone, 0x368) & 4) != 0, kernel::G<float>(zone + 0x3A8), kernel::G<float>(zone + 0x3AC));
}

// The scene is about to be drawn and its vision mode is known: thermal in edx, night vision in a global. Both show more
// than the eye would see, so HDR rendering leaves their colours as they are.
void ScptVision(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kNightVision = 0x4F33B0;
    port::SpecialVision(ctx.edx || kernel::G<uint32_t>(kNightVision));
}

// The three shadow maps, 1024x512, 512x512 and 512x256, are one D24 surface over a texture the engine keeps at 5029EC.
// The colour surfaces beside them have no memory at all.
static uint32_t SurfaceFormat(const gpu::Surface& s) { return (s.format >> 8) & 0xFF; }

bool port::IsShadowDepth(const gpu::Surface& s, uint32_t width, uint32_t height) {
    const uint32_t texture = kernel::G<uint32_t>(0x5029EC);
    if (!texture || SurfaceFormat(s) != 0x2E || ((s.data ^ Field(texture, 4)) & 0x0FFFFFFF)) return false;
    return (width == 1024 && height == 512) || (width == 512 && (height == 512 || height == 256));
}

bool port::IsShadowColour(const gpu::Surface& s) { return s.header && !(s.data & 0x0FFFFFFF) && SurfaceFormat(s) == 0x12; }

// How far a light is, just measured, before it is compared with the distance the light goes out at. A nearer one stands
// for a light that reaches farther, its fade included, and nothing in the map or a save changes.
static void Nearer(float& distance) { distance /= float(port::Times(port::shadow_distance)); }
void ScptLightDistance(X86Context& ctx, uint8_t*) { Nearer(kernel::G<float>(ctx.esp + 0x1C)); }
void ScptLightDistance2(X86Context& ctx, uint8_t*) { Nearer(kernel::G<float>(ctx.esp + 0xC)); }

// ---- The HUD in a wide view ----------------------------------------------------------------------------------------
// The HUD is drawn by scripts through functions of the canvas, this file's ScptCanvas on entry. They have the script's
// frame as their first argument: its function at +4, the object that runs it at +8. The parts of the HUD place
// themselves from the left or the right edge, each in functions of its own, and go to that edge of a wide view too. What
// belongs to the middle or to a spot in the world, crosshairs, scopes and messages, stays there.
namespace hud {
using port::Side;
static uint32_t g_call = 0, g_return = 0;  // the canvas's function that runs: its esp on entry and the return address there
static Side g_side = Side::kMiddle;
static bool g_view = false;  // it draws a scope or a camera's picture, not the HUD
static bool g_ring = false;  // it draws the ring one looks through: the rifle's scope, the optic cable, the binoculars
static bool g_covering = false;  // Blacken's own tile, already in its place

static bool IsA(uint32_t object, const char* name) {
    for (uint32_t type = Field(object, kClass); type; type = Field(type, kSuper))
        if (Named(type, name)) return true;
    return false;
}

static Side Of(uint32_t object, uint32_t function) {
    if (!object || !function) return Side::kMiddle;
    if (IsA(object, "Canvas")) return g_side;  // a helper of its own: for whoever drew last
    if (IsA(object, "EQInvHUD") || IsA(object, "ETurretController")) return Side::kRight;  // gun, goal, inventory; a turret's panel
    if (IsA(object, "ECommunicationBox")) return Named(function, "DrawMenuSpeech") ? Side::kRight : Side::kLeft;
    if (IsA(object, "ETimer")) return Side::kLeft;
    if (!IsA(object, "EchelonMainHUD")) return Side::kMiddle;
    if (Named(function, "ItDrawBox") || Named(function, "ResetClipZone")) return g_side;  // for the function that placed it
    for (const char* name : {"ItDrawLifeBar", "DrawAlarmBox", "DrawAlarmIcon", "HisDisplayInteractIcons", "HisDrawInteractionOptionBox", "DisplayInteractBox"})
        if (Named(function, name)) return Side::kRight;
    return Named(function, "DrawTrainingBox") ? Side::kLeft : Side::kMiddle;
}

// is a tile drawn at that esp inside that function? The menus' own come from outside of them
static bool Within(uint32_t esp) { return esp < g_call && kernel::G<uint32_t>(g_call) == g_return; }
}  // namespace hud

void ScptCanvas(X86Context& ctx, uint8_t*) {
    if (!port::WideFrame()) return;
    hud::g_call = ctx.esp;
    hud::g_return = kernel::G<uint32_t>(ctx.esp);
    const uint32_t frame = kernel::G<uint32_t>(ctx.esp + 4);
    const uint32_t object = Field(frame, 8);
    hud::g_side = hud::Of(object, Field(frame, 4));
    hud::g_view = object && hud::IsA(object, "EObjectHud");
    hud::g_ring = hud::g_view && (Named(Field(frame, 4), "DrawGreenRing") || Named(Field(frame, 4), "DrawDoubleGreenRing"));
}

// A ring is four tiles, one in each corner of the 4:3 picture, black outside of the ring. Beside each the wide view would
// show on: that part, from x1 to x2, is covered in black, with the outermost column of the tile, u, as its picture.
static void Blacken(X86Context& ctx, float x1, float x2, float u) {
    constexpr uint32_t kTile = 0xE0F60;
    uint32_t tile[12];  // X1, Y1, X2, Y2, U1, V1, U2, V2, Z, material, colour, ?
    for (uint32_t i = 0; i < 12; i++) tile[i] = kernel::G<uint32_t>(ctx.esp + 4 + i * 4);
    const auto set = [&tile](int i, float value) { std::memcpy(&tile[i], &value, sizeof value); };
    set(0, x1), set(2, x2), set(4, u), set(6, u);
    tile[10] &= 0xFF000000;
    hud::g_covering = true;
    for (int i = 0; i < 3; i++) kernel::CallGuest(ctx, kTile, tile, 12);  // the cable's ring lets a little light through
    hud::g_covering = false;
}

// The canvas's tile: X1, Y1, X2, Y2 in pixels of a canvas as wide as [this+18]. Text is drawn with it too. Over a wide
// view each tile is squeezed towards the middle, or towards the edge its part of the HUD belongs to, which the wider
// picture undoes. One across the whole width, a fade or a goggles' effect, still covers it all.
void ScptTile(X86Context& ctx, uint8_t*) {
    if (hud::g_covering || !port::WideFrame()) return;
    const float width = float(kernel::G<int32_t>(ctx.ecx + 0x18));
    float& x1 = kernel::G<float>(ctx.esp + 4);
    float& x2 = kernel::G<float>(ctx.esp + 12);
    const bool within = hud::Within(ctx.esp);
    if (width < 640 || (x1 <= 1 && x2 >= width - 1 && !(within && hud::g_view))) return;  // a scope's compass is that wide too
    const bool left = x1 <= 1, right = x2 >= width - 1;
    port::Squeeze(x1, x2, 0, width, within ? hud::g_side : port::Side::kMiddle);
    if (!within || !hud::g_ring || left == right) return;
    // a little under the ring's own tile, which is drawn next, so that no line shows between them
    constexpr float kUnder = 1.0f;
    const float u1 = kernel::G<float>(ctx.esp + 20), u2 = kernel::G<float>(ctx.esp + 28);
    const float half = u2 > u1 ? 0.5f : -0.5f;  // of a texel: the middle of the column
    if (left) Blacken(ctx, 0, x1 + kUnder, u1 + half);
    else Blacken(ctx, x2 - kUnder, width, u2 - half);
}

// ---- Recomp Settings in the Options menu ---------------------------------------------------------------------------
// The pause menu's Options page has the tabs SOUND and VIDEO. A fourth row of a tab's kind already exists: the button of
// an effects volume the game never shows, last but four in the sound box. It trades places with a label the video box
// never shows either, so no list grows, and becomes the video box's last row. Texts are changed inside buffers the page
// owns itself. The page is kept, and each time it opens its script lists the controls as they were: they trade again.
namespace menu {
constexpr uint32_t kOwner = 0x30, kFlags = 0x68, kHint = 0x70, kPlace = 0x80;
constexpr uint32_t kCaption = 0x3C4, kFont = 0x3D4, kNavigate = 0x3F8, kControls = 0x400;
constexpr uint32_t kSoundBox = 0x49C, kVideoBox = 0x4A0, kSoundSlider = 0x4AC, kButton = 0x4BC, kLabel = 0x4E4, kPosition = 0x4F4;
constexpr uint32_t kPrompts = 0x3E8, kMessage = 0x44C, kLocalized = 0x104, kPromptText = 0x3C4;
constexpr uint32_t kVisible = 8;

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

namespace checkpoint { void Page(X86Context& ctx, uint32_t page, uint32_t kind); }

// a page of the menus is drawn, on entry: ecx is the page
void ScptMenuPage(X86Context& ctx, uint8_t*) {
    using namespace menu;
    hud::g_call = 0;
    const uint32_t page = ctx.ecx;
    checkpoint::Page(ctx, page, Field(page, kClass));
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
    if (kernel::G<uint8_t>(ctx.edi) == kY && menu::QuitPage(Field(ctx.esi, menu::kOwner))) {
        if (kernel::G<uint8_t>(ctx.ebx) == kReleased) port::QuitPressed();
        return true;
    }
    if (kernel::G<uint8_t>(ctx.edi) != kA || !menu::IsRow(ctx.esi)) return false;
    if (kernel::G<uint8_t>(ctx.ebx) == kReleased) app::panel::Open();
    return true;
}

// ---- Checkpoints that outlast the program ---------------------------------------------------------------------------
// The game saves some checkpoints to z:\TempSave.sav and asks "Save Checkpoint?" at others: YES writes one of the profile's
// three saves, NO nothing. The saves can only be loaded from the pause menu of the opening scene. So whatever the answer,
// each checkpoint is also kept in the profile's folder, one per profile, its map in its name, and choosing the profile in
// the menu goes on from there.
namespace checkpoint {
namespace fs = std::filesystem;
constexpr char kPrefix[] = "checkpoint-", kSuffix[] = ".sav", kTemp[] = "z:\\TempSave.sav";
constexpr uintmax_t kSize = 2500000;  // every save has this size
// the menu tells the program it starts for a map what the player chose: "1" the profile, "list" a save or a level
constexpr char kFromMenu[] = "SCPT_FROM_MENU";
constexpr uint32_t kStartFrames = 300;  // a map's start is saved, or asked about, within so many frames

bool g_travelled = false;  // this map follows another one, the player did not pick it
bool g_started = false;    // the save of the map's start is behind, or there is none
bool g_asked = false;      // the game's question is or was on the screen, and nothing has been saved since
bool g_temp = false;       // z:\TempSave.sav is the player's newest checkpoint
int g_failed = 0;          // ticks left in which MISSION FAILED counts as just shown; the player's tick goes on behind it
bool g_opening = false;    // the game asked at the map's start
uint32_t g_player = 0;     // the player's controller at its last tick
uint32_t g_close = 0;      // the menus' controller, to close its pages once the checkpoint is loaded

uint32_t Frame() { return kernel::G<uint32_t>(0x42BD50); }  // of the map so far

std::string Text(uint32_t string) {
    std::string s;
    const uint32_t data = kernel::G<uint32_t>(string), size = kernel::G<uint32_t>(string + 4);
    for (uint32_t i = 0; data && i + 1 < size && i < 400; i++) s += char(kernel::G<uint16_t>(data + i * 2));
    return s;
}

void SetEnv(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

// the map a file is a checkpoint of, empty for any other file
std::string MapOf(const fs::path& file) {
    const std::string name = file.filename().string();
    const size_t prefix = sizeof kPrefix - 1, suffix = sizeof kSuffix - 1;
    if (name.size() <= prefix + suffix || name.compare(0, prefix, kPrefix) || name.compare(name.size() - suffix, suffix, kSuffix)) return "";
    return name.substr(prefix, name.size() - prefix - suffix);
}

// a profile folder's newest checkpoint, empty if there is none
fs::path Find(const fs::path& folder) {
    fs::path best;
    fs::file_time_type when{};
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code bad;
        if (MapOf(it->path()).empty() || it->file_size(bad) != kSize || bad) continue;
        const auto time = it->last_write_time(bad);
        if (bad || (!best.empty() && time <= when)) continue;
        best = it->path();
        when = time;
    }
    return best;
}

// The new one is complete before it takes the old one's place, so there is always a whole one.
void Keep(const fs::path& from, const fs::path& folder, const std::string& map) {
    std::error_code ec;
    if (fs::file_size(from, ec) != kSize || ec) return;
    const fs::path to = folder / (kPrefix + map + kSuffix), part = folder / "checkpoint.new";
    if (fs::copy_file(from, part, fs::copy_options::overwrite_existing, ec); !ec) {
        fs::last_write_time(part, fs::file_time_type::clock::now(), ec);
        fs::rename(part, to, ec);
    }
    if (ec) {
        LOGW("campaign: the checkpoint could not be kept: %s", ec.message().c_str());
        return;
    }
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code bad;
        if (it->path() != to && !MapOf(it->path()).empty()) fs::remove(it->path(), bad);
    }
    LOGI("campaign: checkpoint in %s kept", map.c_str());
}

// The menu starts a profile in the opening scene or, once that is played, in the first mission. With a checkpoint kept,
// that line becomes the one the game itself makes to load a save, and the save is also where a death goes back to.
std::string Resume(const std::string& line) {
    constexpr char kMap[] = "MAPNAME=", kPlayer[] = "PLAYERNAME=";
    const size_t at = line.find(kPlayer);
    if (!port::resume_checkpoint || line.compare(0, sizeof kMap - 1, kMap) || line.find("SAVEGAME=") != std::string::npos ||
        at == std::string::npos) return "";
    const size_t name = at + sizeof kPlayer - 1, end = line.find(" TRAVELDATA=", name);
    const std::string player = line.substr(name, end == std::string::npos ? end : end - name);
    std::error_code ec;
    for (fs::directory_iterator it(kernel::ResolvePath("U:\\", 0), ec), last; !ec && it != last; it.increment(ec)) {
        std::error_code bad;
        if (!fs::exists(it->path() / (player + ".sg1"), bad)) continue;  // another profile's folder
        const fs::path save = Find(it->path());
        if (save.empty()) return "";
        fs::copy_file(save, kernel::ResolvePath(kTemp, 0), fs::copy_options::overwrite_existing, bad);
        if (bad) LOGW("campaign: %s could not be written: %s", kTemp, bad.message().c_str());
        g_temp = !bad;
        return "MAPNAME=" + MapOf(save) + " SAVEGAME=U:\\" + it->path().filename().string() + "\\" + save.filename().string() + " " +
               line.substr(at);
    }
    return "";
}

// The pages of the main menu. A profile with saves or finished missions gets the Load Game page and no map. With a
// checkpoint kept the start goes on from there by itself. What is picked on that page otherwise is what the player wants;
// it stays reachable from the pause menu, or here without persistent checkpoints.
void MenuPage(X86Context& ctx, uint32_t page, uint32_t kind) {
    constexpr uint32_t kController = 0x2C, kPlayer = 0x140, kProfile = 0x94C, kFolder = 0x4AC, kCompleted = 0x3D8;
    // the maps in the order of the story: the profile holds the place of the last one finished, from 1
    static constexpr const char* kStory[] = {"0_0_1", "1_1_1", "1_1_2", "2_1_1", "2_1_2", "2_2_1", "3_1_1", "3_1_2", "3_1_3",
                                             "4_1_1", "4_1_2", "4_1_3", "4_2_1", "4_2_2", "4_3_1", "4_3_2", "5_1_1", "5_1_2"};
    static uint32_t drawn = 0;  // the frame Load Game was last drawn in
    static bool leaving = false;
    if (leaving) return;
    if (Named(kind, "MenuProfiles") && Frame() > drawn + 2) SetEnv(kFromMenu, "1");
    if (!Named(kind, "MenuLoadGame")) return;
    const bool opened = !drawn || Frame() > drawn + 2;
    drawn = Frame();
    if (!opened) return;
    SetEnv(kFromMenu, "list");
    if (!port::resume_checkpoint) return;
    const uint32_t controller = Field(page, kController), player = controller ? Field(controller, kPlayer) : 0;
    const uint32_t profile = player ? Field(player, kProfile) : 0;
    const std::string folder = profile ? Text(profile + kFolder) : "";
    const std::string at = folder.empty() ? "" : kernel::ResolvePath(folder, 0), map = at.empty() ? "" : MapOf(Find(at));
    LOGI("campaign: Load Game for '%s', checkpoint in '%s'", folder.c_str(), map.c_str());
    if (map.empty()) return;
    // a checkpoint of the map just finished leads nowhere: the page has the next one, or all once the story is over
    const uint32_t done = Field(profile, kCompleted);
    if (done && done <= std::size(kStory) && !map.compare(0, 5, kStory[done - 1])) return;
    leaving = true;
    SetEnv(kFromMenu, "1");
    Command(ctx, player, ("TRAVEL MAPNAME=" + map).c_str());
}

// A page of the menus is drawn. After MISSION FAILED the game shows the three saves to pick from. A newest checkpoint that
// is in none of them is loaded in their place, as the game itself does in the first map's training.
void Page(X86Context& ctx, uint32_t page, uint32_t kind) {
    if (g_menu_map) return MenuPage(ctx, page, kind);
    if (Named(kind, "MenuSaveGameMessageBox") && !std::exchange(g_asked, true)) g_opening = !g_started && Frame() < kStartFrames;
    if (Named(kind, "DemoMenuMissionFailure")) g_failed = 30;
    if (!g_failed || !g_temp || !g_player || !Named(kind, "MenuLoadGame")) return;
    g_failed = 0;
    g_close = kernel::G<uint32_t>(page + 0x2C);
    LOGI("campaign: back to the last checkpoint");
    Command(ctx, g_player, "LOADGAME FILENAME=TEMP");
}

// The player's tick, only while the game goes on. The question was answered with NO: the save is made as the game makes
// its own at other checkpoints. A moment later, since a save the player asked for is only written then.
void Tick(X86Context& ctx, uint32_t player) {
    if (g_close) CloseMenus(ctx, std::exchange(g_close, 0));
    if (g_failed) g_failed--;
    g_player = player;
    constexpr int kWait = 10;
    static int waited = 0;
    if (!g_asked) waited = 0;
    else if (++waited > kWait) {
        g_asked = false;
        g_started = true;
        Command(ctx, player, "SAVEGAME FILENAME=TEMP");
    }
    // Testing: SCPT_COMMAND=<ticks>:<command> runs that console command after so many ticks of a map
    static const char* const command = std::getenv("SCPT_COMMAND");
    static int ticks = 0;
    if (command && std::strchr(command, ':') && ++ticks == std::atoi(command)) {
        LOGI("campaign: command '%s'", std::strchr(command, ':') + 1);
        Command(ctx, player, std::strchr(command, ':') + 1);
    }
}
}  // namespace checkpoint

// The engine, ebp, has written a save, [ebp+BC] is its file and eax whether it went well.
void ScptSaved(X86Context& ctx, uint8_t*) {
    using namespace checkpoint;
    constexpr uint32_t kSaveName = 0xBC, kProfile = 0x94C, kLevel = 0xBC, kLevelMap = 0xB8, kFolder = 0x4AC;
    const auto field = [](uint32_t object, uint32_t at) { return kernel::G<uint32_t>(object + at); };
    const std::string file = Text(ctx.ebp + kSaveName);
    if (controls::IsQuickSave(file)) return;
    const uint32_t player = field(field(field(field(ctx.ebp, 0x48), 0x30), 0), 0x34);
    const uint32_t profile = player ? field(player, kProfile) : 0;
    const std::string folder = profile ? Text(profile + kFolder) : "", map = player ? Text(field(player, kLevel) + kLevelMap) : "";
    // The first save of a map is its start. That is new ground after another part of its mission or a finished one, but
    // not when the player picked the map from the list of levels: a checkpoint further on, by the numbers the maps' names
    // begin with, stays until they reach one there.
    const bool opening = std::exchange(g_opening, false);  // asked, however long the answer took
    const bool start = (!std::exchange(g_started, true) && Frame() < kStartFrames) || opening;
    g_asked = false;
    if (ctx.eax) g_temp = file == kTemp;
    LOGI("campaign: saved %s, result %u, map '%s', profile '%s', start %d, travelled %d, frame %u", file.c_str(), ctx.eax, map.c_str(),
         folder.c_str(), int(start), int(g_travelled), Frame());
    if (!ctx.eax || folder.empty() || map.empty() || !map.compare(0, 4, "0_0_")) return;
    const std::string from = kernel::ResolvePath(file, 0), to = kernel::ResolvePath(folder, 0);
    if (from.empty() || to.empty()) return;
    const std::string kept = MapOf(Find(to));
    if (start && !g_travelled && !kept.empty() && map.compare(0, 5, kept, 0, 5) <= 0) return;
    Keep(from, to, map);
}

// The command LOADGAME has its file's name, [esp+20], and eax says whether that is TEMP, for z:\TempSave.sav. A start at the
// checkpoint comes through here too, with the kept file that z:\TempSave.sav is a copy of.
void ScptLoadGame(X86Context& ctx, uint8_t*) {
    using namespace checkpoint;
    if (ctx.eax) return;
    const std::string file = Text(ctx.esp + 0x20);
    if (file.find(kPrefix) == std::string::npos && !controls::IsQuickSave(file)) g_temp = false;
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
        std::string upper = map;  // back from a level the map is 0_0_0_menu
        for (char& c : upper) c = char(std::toupper(uint8_t(c)));
        g_menu_map = upper.find("MAPNAME=") == std::string::npos || upper.find("0_0_0_MENU") != std::string::npos;
        LOGI("campaign: command line '%s'", map.c_str());
    };
    auto change = [&](const std::string& line) {
        if (line.size() > 380) return;  // the buffer runs to ebp
        for (size_t i = 0; i <= line.size(); i++) kernel::G<uint16_t>(ctx.ebp - 0x310 + uint32_t(i) * 2) = uint8_t(line.c_str()[i]);
        note();
    };
    note();
    // only when the profile was chosen: a save or a level picked from the lists is meant
    const char* from_menu = std::getenv(checkpoint::kFromMenu);
    const char* level = std::getenv("SCPT_LEVEL");
    if (!g_menu_map && from_menu && !std::strcmp(from_menu, "1") && (!level || !*level))
        if (const std::string line = checkpoint::Resume(map); !line.empty()) change(line);
    checkpoint::SetEnv(checkpoint::kFromMenu, g_menu_map ? "1" : "");
    checkpoint::g_travelled = map.find("TRAVELDATA=TRUE") != std::string::npos;
    checkpoint::g_started = map.find("SAVEGAME=") != std::string::npos;
    if (!level || !*level) return;
    if (*level == '+') {  // "+<map>": in place of the first map a profile starts, so with that profile
        if (g_menu_map) return;
        level++;
    }
    const size_t rest = map.find(' ');  // the profile's own settings follow the map
    std::string line = std::string("MAPNAME=") + level + (rest == std::string::npos ? "" : map.substr(rest));
    change(line);
    checkpoint::SetEnv("SCPT_LEVEL", "");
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
// the sound engine has had a turn, which it gets every fifth update. The same wait is part of every save
bool ScptSoundFade(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kBegan = 0x10;
    constexpr int kTurns = 5;
    static uint64_t began = 0;
    static int turns = 0;
    if (uint64_t t = kernel::G<uint64_t>(ctx.esp + kBegan); t != began) {
        began = t;
        turns = 0;
    }
    return turns++ >= kTurns;
}

// ---- Vertex programs -----------------------------------------------------------------------------------------------
// The game writes its vertex programs itself, from a few numbers for each. For every map the disc has a list of those
// its makers saw there (System\Shaderlog), made here before the map starts; any other is made when it is first drawn,
// which holds the picture up. So each map gets the numbers of all lists.
void ScptVertexPrograms(X86Context&, uint8_t*) {
    constexpr uint32_t kRows = 0x502A00, kCount = 0x504444, kRoom = 200, kRow = 32;
    static constexpr int32_t kAll[][kRow / 4] = {
        #include "vertex_programs.inc"
    };
    uint32_t& count = kernel::G<uint32_t>(kCount);
    if (g_menu_map) return;
    const uint32_t before = count;
    for (const auto& row : kAll) {
        bool there = false;
        for (uint32_t i = 0; i < count && !there; i++) there = !std::memcmp(&kernel::G<uint8_t>(kRows + i * kRow), row, kRow);
        if (!there && count < kRoom) std::memcpy(&kernel::G<uint8_t>(kRows + count++ * kRow), row, kRow);
    }
    LOGI("campaign: %u vertex programs to make, %u of them from other maps' lists", count, count - before);
}
