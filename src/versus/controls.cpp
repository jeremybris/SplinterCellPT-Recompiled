// Keyboard and mouse in Versus: what the player is doing, for common/keys.h, the mouse in the menus, which goes the way
// the engine's own PC mouse went, and key names where the game shows a controller's buttons.
//
// After SCDA-XBERecomp (TGP482, Joshhhuaaa, MIT): the walking speeds and the wheel of src/core/input.cpp, the focus that
// follows the pointer of src/versus/mouse.cpp, the keys in the texts of src/versus/prompts.cpp.
#include "versus/controls.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include "common/keys.h"
#include "xdk/hle.h"

using kernel::G;

namespace {

// ---- The engine's objects ------------------------------------------------------------------------------------------
constexpr uint32_t kOuter = 0x18, kName = 0x20, kClass = 0x24, kSuper = 0x28;

// a name's text, from the engine's table of pointers to entries; the names used here are plain and short
std::string NameText(uint32_t number) {
    constexpr uint32_t kNames = 0x3846AC, kEntryText = 0xC, kLongest = 64;
    const uint32_t names = G<uint32_t>(kNames), entry = names ? G<uint32_t>(names + number * 4) : 0;
    std::string text;
    if (!entry) return text;
    while (const uint16_t c = text.size() < kLongest ? G<uint16_t>(entry + kEntryText + uint32_t(text.size()) * 2) : 0) text += char(c);
    return text;
}
std::string NameOf(uint32_t object) { return object ? NameText(G<uint32_t>(object + kName)) : std::string(); }

bool IsA(uint32_t object, std::string_view name) {
    uint32_t type = object ? G<uint32_t>(object + kClass) : 0;
    for (int depth = 0; type && depth < 16; depth++, type = G<uint32_t>(type + kSuper))
        if (NameOf(type) == name) return true;
    return false;
}

// Calls a function of the object's script with one argument at most. Its name's number is the same in every run; were it
// not, nothing is called.
void CallScript(X86Context& ctx, uint32_t object, uint32_t number, std::string_view name, uint32_t argument = 0) {
    constexpr uint32_t kFindFunction = 0x24190, kProcessEvent = 0x10, kArguments = 32;
    if (!object || NameText(number) != name) return;
    const X86Context before = ctx;
    const uint32_t arguments = ctx.esp -= kArguments;  // room for what it returns too
    std::memset(&G<uint8_t>(arguments), 0, kArguments);
    G<uint32_t>(arguments) = argument;
    ctx.ecx = object;
    if (const uint32_t function = kernel::CallGuest(ctx, kFindFunction, {number, 0})) {
        ctx.ecx = object;
        kernel::CallGuest(ctx, G<uint32_t>(G<uint32_t>(object) + kProcessEvent), {function, arguments, 0});
    }
    ctx = before;
}

// ---- Buttons -------------------------------------------------------------------------------------------------------
constexpr uint16_t kUp = 1, kDown = 2;  // input::Pad::buttons
constexpr int kNoAnalog = -1, kA = 0, kB = 1, kX = 2, kY = 3;

void TapNotches(int notches) {
    for (; notches > 0; notches--) keys::Tap(kUp, kNoAnalog);
    for (; notches < 0; notches++) keys::Tap(kDown, kNoAnalog);
}

// ---- Playing -------------------------------------------------------------------------------------------------------
constexpr uint32_t kViewportPlayer = 0x30, kViewportWaiting = 0x78, kViewportGui = 0x64;

std::string StateOf(uint32_t object) {
    const uint32_t frame = G<uint32_t>(object + 0xC);
    return frame ? NameOf(G<uint32_t>(frame + 0x18)) : std::string();
}

// in a map other than Entry, the one the menus run in: an object's outermost outer is its map's package
bool InMap(uint32_t player) {
    constexpr uint32_t kEntry = 0xD9;
    if (!player) return false;
    uint32_t top = player;
    for (int i = 0; i < 8 && G<uint32_t>(top + kOuter); i++) top = G<uint32_t>(top + kOuter);
    return G<uint32_t>(top + kName) != kEntry;
}

void Play(X86Context& ctx, uint32_t player) {
    constexpr uint32_t kPawn = 0x728, kKind = 0x734, kChoosing = 0xB09, kFlags = 0xB28;
    constexpr uint32_t kBinoculars = 0x200000, kChoiceOver = 0x20000000;
    constexpr uint8_t kMercenary = 1;
    constexpr float kDeadZone = 0.2f;  // of the bindings' axes for the left stick
    const int notches = keys::TakeWheel();
    if (!IsA(player, "SPlayerController")) return keys::SetWalking(false, 0);
    const std::string state = StateOf(player);
    // ledges, ladders and pipes, aiming a camera or choosing by the stick are all the way
    const bool walking = state.starts_with("s_PlayerWalking");
    keys::SetWalking(walking, kDeadZone);

    const uint32_t flags = G<uint32_t>(player + kFlags);
    const bool choosing = G<uint8_t>(player + kChoosing) != 0;
    if (choosing) {
        // the names of the pawn's own functions; the controller's for a wheel do no more than these checks
        constexpr uint32_t kNextGadget = 0x8F037, kPrevGadget = 0x8F106;
        for (int i = std::abs(notches); i > 0 && !(flags & kChoiceOver); i--)
            CallScript(ctx, G<uint32_t>(player + kPawn), notches > 0 ? kPrevGadget : kNextGadget, notches > 0 ? "PrevGadget" : "NextGadget");
    } else if (flags & kBinoculars || state.starts_with("s_UseObject_StickyCam") || state == "s_MenuInteraction" ||
               state == "s_PutMineOnWall_InteractionMenu") {
        TapNotches(notches);  // zoom, or the row of a list
    } else {
        keys::StepSpeed(notches);
    }

    // X let go within a quarter of a second reloads the mercenary's weapon, held longer it changes the rate of fire. The
    // spy's puts the weapon away, and with the gadgets shown it takes one.
    constexpr int kChangeRateMs = 400;
    const bool reload = keys::TakePress(keys::Action::kReload), rate = keys::TakePress(keys::Action::kFireMode);
    if (choosing || G<uint8_t>(player + kKind) != kMercenary) return;
    if (reload) keys::Tap(0, kX);
    else if (rate) keys::Tap(0, kX, kChangeRateMs);
}

// ---- The menus' bottom line ----------------------------------------------------------------------------------------
using versus::LineButton;
struct Caption {
    uint32_t text, shown;  // in the page: the string, and its bit in the flags
    int button;            // what a click on it presses
    const char* key;       // as keys.cpp has them in a menu
    float u, v;            // its picture's place in the page's texture
};
constexpr Caption kLine[] = {{0x1AC, 2, kA, "ENTER", 0, 0}, {0x1B8, 4, kB, "ESC", 32, 0}, {0x1D0, 0x10, kX, "Q", 0, 32}, {0x1C4, 8, kY, "R", 32, 32}};
constexpr uint32_t kLineFlags = 0x1DC;

struct Spot {
    float left, right, top;
};
Spot g_spots[4];            // where the page's texts were last drawn, by LineButton
uint32_t g_spots_page = 0;

// ---- The mouse in a menu -------------------------------------------------------------------------------------------
constexpr uint32_t kPage = 0x74, kMouseX = 0xC0, kMouseY = 0xC4, kHovered = 0x108;  // the GUI controller's
constexpr uint32_t kMenuState = 0x30, kFlags = 0x5C, kNeverFocus = 0x80, kTabStop = 0x88;  // a control's

// the engine's event for a key; 1 is the left mouse button, which in play fires
void MouseButton(X86Context& ctx, uint32_t viewport, bool down) {
    constexpr uint32_t kClient = 0x18, kEngine = 0x28, kInputEvent = 0x7C, kLeftMouse = 1, kPress = 1, kRelease = 3, kOne = 0x3F800000;
    const uint32_t client = G<uint32_t>(viewport + kClient), engine = client ? G<uint32_t>(client + kEngine) : 0;
    if (!engine) return;
    const X86Context before = ctx;
    ctx.ecx = engine;
    kernel::CallGuest(ctx, G<uint32_t>(G<uint32_t>(engine) + kInputEvent), {viewport, kLeftMouse, down ? kPress : kRelease, down ? kOne : 0});
    ctx = before;
}

// The row of a list under the pointer, -1 for none, as the engine has it for its lists that follow the mouse. This
// game's do not, and their click takes the row the controller is on.
int RowUnder(uint32_t gui, uint32_t list) {
    constexpr uint32_t kClientTop = 0xB4, kTop = 0x194, kPerPage = 0x1A0, kHeight = 0x1A4, kCount = 0x1AC;
    const int height = G<int32_t>(list + kHeight);
    const float down = float(G<int32_t>(gui + kMouseY)) - G<float>(list + kClientTop);
    if (height <= 0 || down < 0) return -1;
    const int line = int(down) / height, row = line + G<int32_t>(list + kTop);
    return line < G<int32_t>(list + kPerPage) && row < G<int32_t>(list + kCount) ? row : -1;
}
bool IsList(uint32_t control) { return IsA(control, "GUIVertList") && !IsA(control, "GUIScrollText"); }

// the control under the pointer lights up by the engine's own function; the focus, which a controller moves, goes there too
void Hover(X86Context& ctx, uint32_t gui, float x, float y) {
    constexpr uint32_t kMouseMoved = 0x149F40, kSetFocus = 0xABAA, kSetIndex = 0x901EE, kIndex = 0x198;
    constexpr uint8_t kWatched = 1;
    G<int32_t>(gui + kMouseX) = int32_t(x);
    G<int32_t>(gui + kMouseY) = int32_t(y);
    const X86Context before = ctx;
    ctx.ecx = gui;
    kernel::CallGuest(ctx, kMouseMoved, {0, 0});
    ctx = before;
    uint32_t control = G<uint32_t>(gui + kHovered);
    if (!control || control == G<uint32_t>(gui + kPage)) return;
    if (G<uint8_t>(control + kMenuState) == kWatched && G<uint32_t>(control + kTabStop) & 1 && !(G<uint32_t>(control + kFlags) & kNeverFocus))
        CallScript(ctx, control, kSetFocus, "SetFocus");
    control = G<uint32_t>(gui + kHovered);
    if (!IsList(control)) return;
    const int row = RowUnder(gui, control);
    if (row >= 0 && row != G<int32_t>(control + kIndex)) CallScript(ctx, control, kSetIndex, "SetIndex", uint32_t(row));
}

void Click(X86Context& ctx, uint32_t viewport, uint32_t gui, float x, float y) {
    constexpr float kAround = 4, kLineHeight = 20;
    const uint32_t page = G<uint32_t>(gui + kPage);
    // a question has no line of its own, its answers are in the line of the page under it
    constexpr uint32_t kParentPage = 0x1EC;
    if (g_spots_page && (page == g_spots_page || (IsA(page, "GUIYesNoPage") && G<uint32_t>(page + kParentPage) == g_spots_page))) {
        for (size_t i = 0; i < std::size(kLine); i++) {
            const Spot& at = g_spots[i];
            if (!(G<uint32_t>(g_spots_page + kLineFlags) & kLine[i].shown) || at.left >= at.right) continue;
            if (x < at.left - kAround || x > at.right + kAround || y < at.top - kAround || y > at.top + kLineHeight + kAround) continue;
            return keys::Tap(0, kLine[i].button);
        }
    }
    // a page may see to a row's A itself, before the list does
    const uint32_t control = G<uint32_t>(gui + kHovered);
    if (!IsList(control)) MouseButton(ctx, viewport, true);
    else if (RowUnder(gui, control) >= 0) keys::Tap(0, kA);
}

void Menu(X86Context& ctx, uint32_t viewport) {
    TapNotches(keys::TakeWheel());
    const bool moved = keys::PointerMoved(), clicked = keys::Clicked(), released = keys::Released();
    if (keys::RightClicked()) keys::Tap(0, kB);
    // calls may close the page, so it is looked for again each time
    auto open = [&] {
        const uint32_t gui = G<uint32_t>(viewport + kViewportGui);
        return gui && G<uint32_t>(gui + kPage) ? gui : 0;
    };
    // until it knows which controller is the player's the GUI takes nothing
    if (!open() || G<int32_t>(viewport + kViewportWaiting) >= 0) return;
    float x, y;
    if ((moved || clicked) && keys::Pointer(x, y)) {
        constexpr float kLarger = 1.1f;  // the canvas is shown this much larger about its middle, see ScptTile
        x = 320 + (x - 320) / kLarger;
        y = 240 + (y - 240) / kLarger;
        Hover(ctx, open(), x, y);
        if (const uint32_t gui = open(); gui && clicked) Click(ctx, viewport, gui, x, y);
    }
    if (released && open()) MouseButton(ctx, viewport, false);
}

// ---- Keys in texts -------------------------------------------------------------------------------------------------
std::u16string Wide(std::string_view utf8) {  // Latin-1 at most
    std::u16string text;
    for (size_t i = 0; i < utf8.size(); i++) {
        const uint8_t c = uint8_t(utf8[i]);
        text += c >= 0xC0 && i + 1 < utf8.size() ? char16_t((c & 0x1F) << 6 | (uint8_t(utf8[++i]) & 0x3F)) : char16_t(c);
    }
    return text;
}

// The game's texts have a controller's buttons as a backslash and a character. Others than these are symbols.
std::string KeyFor(char16_t code) {
    using keys::Action;
    const bool menu = keys::GetMode() != keys::Mode::kPlay;
    auto key = [&](Action action, const char* in_menu) { return menu ? std::string(in_menu) : keys::Name(action); };
    switch (code) {
        case u'1': case u'P': return key(Action::kAltFire, "");  // the left trigger, P and M in Italian
        case u'3': case u'M': return key(Action::kFire, "");
        case u'2': return key(Action::kInteract, "ENTER");
        case u'6': return key(Action::kCrouch, "ESC");
        case u'4': return key(Action::kUse, "Q");
        case u'8': return key(Action::kJump, "R");
        case u'7': return key(Action::kInventory, "");  // white, black
        case u'9': return key(Action::kWhistle, "");
        case u'U': return key(Action::kPadUp, "UP");
        case u'D': return key(Action::kPadDown, "DOWN");
        case u'Q': return key(Action::kNight, "LEFT");
        case u'S': return key(Action::kThermal, "RIGHT");
        default: return {};
    }
}

// a function of the canvas is about to measure, wrap or draw this text: it gets one with the keys instead
void WithKeys(uint32_t& text) {
    constexpr uint32_t kMost = 2048;
    if (!text || !keys::KeyboardActive()) return;
    std::u16string keyed;
    uint32_t taken = 0, i = 0;  // so far in keyed, looked at
    for (; const uint16_t c = i < kMost ? G<uint16_t>(text + i * 2) : 0; i++) {
        if (c != u'\\') continue;
        const std::string key = KeyFor(G<uint16_t>(text + i * 2 + 2));
        if (key.empty()) continue;
        for (; taken < i; taken++) keyed += char16_t(G<uint16_t>(text + taken * 2));
        keyed += u'(' + Wide(key) + u')';
        taken = ++i + 1;
    }
    if (!taken) return;
    for (; taken < i; taken++) keyed += char16_t(G<uint16_t>(text + taken * 2));
    if (i == kMost || keyed.size() >= kMost) return;
    static const uint32_t copy = [] {
        mem::LeaveOut(kMost * 2);
        return mem::AllocSystem(kMost * 2);
    }();
    if (!copy) return;
    std::memcpy(&G<uint8_t>(copy), keyed.c_str(), (keyed.size() + 1) * 2);
    text = copy;
}

// the engine's assignment to a string of its own
void Assign(X86Context& ctx, uint32_t string, const std::u16string& text) {
    constexpr uint32_t kAssign = 0x11260;
    const uint32_t bytes = uint32_t(text.size() + 1) * 2;
    const X86Context before = ctx;
    ctx.esp -= (bytes + 3) & ~3u;
    std::memcpy(&G<uint8_t>(ctx.esp), text.c_str(), bytes);
    ctx.ecx = string;
    kernel::CallGuest(ctx, kAssign, {ctx.esp});
    ctx = before;
}

}  // namespace

std::string versus::LineKey(LineButton button) {
    return keys::KeyboardActive() ? "(" + std::string(kLine[size_t(button)].key) + ") " : std::string();
}

void versus::MenuLine(X86Context& ctx, uint32_t page) {
    constexpr uint32_t kMost = 256;
    // a line of four has no room for all their keys: Enter and Esc, the same in every menu, go without
    const uint32_t flags = G<uint32_t>(page + kLineFlags);
    const bool four = std::ranges::all_of(kLine, [&](const Caption& caption) { return (flags & caption.shown) != 0; });
    for (const Caption& caption : kLine) {
        const bool keyed = keys::KeyboardActive() && !(four && (caption.button == kA || caption.button == kB));
        const uint32_t now = G<uint32_t>(page + caption.text), size = G<uint32_t>(page + caption.text + 4);
        // size counts the end; the game's scripts give new texts at any time, without the key
        if (!(flags & caption.shown) || !now || size < 2 || size > kMost) continue;
        std::u16string text(size - 1, u'\0');
        std::memcpy(text.data(), &G<uint8_t>(now), text.size() * 2);
        const std::u16string key = u'(' + Wide(caption.key) + u") ";
        if (text.starts_with(key) == keyed) continue;
        Assign(ctx, page + caption.text, keyed ? key + text : text.substr(key.size()));
    }
}

// ---- Hooks ---------------------------------------------------------------------------------------------------------
// The game reads its controllers, ecx the viewport.
void ScptPoll(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kPushed = 0x7C;
    const uint32_t viewport = ctx.ecx;
    // The sticks do nothing up to 18000 of 32767 until they were beyond it once in a direction, a bit each here: slower
    // steps would stand still. A controller gets this back, it hides a stick that does not rest in its middle.
    static bool was_keyboard = false;
    const bool keyboard = keys::KeyboardActive();
    if (keyboard) G<uint8_t>(viewport + kPushed) = 0xFF;
    else if (was_keyboard) G<uint8_t>(viewport + kPushed) = 0;
    was_keyboard = keyboard;

    const uint32_t gui = G<uint32_t>(viewport + kViewportGui), player = G<uint32_t>(viewport + kViewportPlayer);
    if ((gui && G<uint32_t>(gui + kPage)) || !InMap(player)) {
        keys::SetMode(keys::Mode::kMenu);
        keys::SetWalking(false, 0);
        Menu(ctx, viewport);
    } else {
        keys::SetMode(keys::Mode::kPlay);
        Play(ctx, player);
    }
}

// A script has the canvas, edi, draw a tile of the material eax, esi the script's frame. True, not drawn, for a button's
// picture in a page's bottom line, whose key stands in the text; where that is, for the mouse, is known here.
bool ScptMenuPicture(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kFunction = 4, kObject = 8, kTexture = 0x198, kMeasure = 0xD71D0, kOne = 0x3F800000;
    constexpr uint32_t kFont = 0x28, kOriginX = 0x2C, kOriginY = 0x30, kAtX = 0x3C, kAtY = 0x40;  // the canvas's
    if (!keys::KeyboardActive() || NameOf(G<uint32_t>(ctx.esi + kFunction)) != "MyDrawPage") return false;
    const uint32_t page = G<uint32_t>(ctx.esi + kObject);
    if (!page || G<uint32_t>(page + kTexture) != ctx.eax) return false;
    const float u = G<float>(ctx.esp + 0x1C), v = G<float>(ctx.esp + 0x18);
    for (size_t i = 0; i < std::size(kLine); i++) {
        if (kLine[i].u != u || kLine[i].v != v) continue;
        if (std::exchange(g_spots_page, page) != page) std::fill(std::begin(g_spots), std::end(g_spots), Spot{});
        const uint32_t text = G<uint32_t>(page + kLine[i].text);
        if (!text) break;
        const X86Context before = ctx;
        const uint32_t size = ctx.esp -= 8;  // width, height
        ctx.ecx = ctx.edi;
        kernel::CallGuest(ctx, kMeasure, {G<uint32_t>(ctx.edi + kFont), kOne, kOne, size, size + 4, text});
        const float width = float(G<int32_t>(size));
        ctx = before;
        const float right = G<float>(ctx.edi + kOriginX) + G<float>(ctx.edi + kAtX);  // the text ends where the picture starts
        g_spots[i] = {right - width, right, G<float>(ctx.edi + kOriginY) + G<float>(ctx.edi + kAtY)};
        break;
    }
    return true;
}

// The canvas's functions for text, on entry, by where their text is on the stack
void ScptTextAt4(X86Context& ctx, uint8_t*) { WithKeys(G<uint32_t>(ctx.esp + 0x4)); }
void ScptTextAt18(X86Context& ctx, uint8_t*) { WithKeys(G<uint32_t>(ctx.esp + 0x18)); }
void ScptTextAt1C(X86Context& ctx, uint8_t*) { WithKeys(G<uint32_t>(ctx.esp + 0x1C)); }
void ScptTextAt20(X86Context& ctx, uint8_t*) { WithKeys(G<uint32_t>(ctx.esp + 0x20)); }
