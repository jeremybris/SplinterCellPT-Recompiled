// The keyboard and mouse in the campaign: what the wheel and the extra keys do, the mouse in the menus, typed names, and
// key names in place of the controller's buttons. The keys themselves are src/common/keys.cpp.
//
// After SCDA-XBERecomp's src/game (TGP482, Joshhhuaaa, MIT): the full push for lists while walking slowly, hovering that
// moves the focus, the quick save, the keypad, the typed name and the wording of the prompts are its ideas, done anew for
// this game's addresses and menus.
#include "campaign/controls.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string_view>
#include <system_error>

#include "common/keys.h"
#include "common/mouse.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace menu {
bool QuitPage(uint32_t page);  // hooks.cpp
}

namespace {

using kernel::CallGuest;
using kernel::G;
using keys::Action;

// ---- The engine's objects ------------------------------------------------------------------------------------------
constexpr uint32_t kNames = 0x4D4F54, kNameCount = 0x4D4F58, kNameText = 0xC;
constexpr uint32_t kStateFrame = 0xC, kStateNode = 0x1C;
constexpr uint32_t kName = 0x20, kClass = 0x24, kSuper = 0x2C, kNext = 0x30, kChildren = 0x3C, kOffset = 0x44;

uint32_t& Field(uint32_t object, uint32_t at) { return G<uint32_t>(object + at); }
float& Real(uint32_t object, uint32_t at) { return G<float>(object + at); }

// Names have no case: the table keeps the spelling that was loaded first.
bool Same(std::string_view a, std::string_view b) {
    auto small = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return small(x) == small(y); });
}
const char* NameOf(uint32_t object) {
    const uint32_t entry = object ? Field(Field(kNames, 0), Field(object, kName) * 4) : 0;
    return entry ? &G<char>(entry + kNameText) : "";
}
bool Named(uint32_t object, const char* name) { return Same(NameOf(object), name); }

bool IsA(uint32_t object, const char* name) {
    if (!object) return false;
    for (uint32_t type = Field(object, kClass); type; type = Field(type, kSuper))
        if (Named(type, name)) return true;
    return false;
}

const char* StateOf(uint32_t object) {
    const uint32_t frame = object ? Field(object, kStateFrame) : 0;
    return frame ? NameOf(Field(frame, kStateNode)) : "";
}
bool InState(uint32_t object, const char* name) { return Same(StateOf(object), name); }

// where a class has that variable, by its name: for classes no memory capture had loaded. 0 without it
uint32_t Variable(uint32_t object, const char* name) {
    if (!object) return 0;
    for (uint32_t type = Field(object, kClass); type; type = Field(type, kSuper))
        for (uint32_t field = Field(type, kChildren); field; field = Field(field, kNext))
            if (Named(field, name)) return Field(field, kOffset);
    return 0;
}
uint32_t Member(uint32_t object, const char* name) {
    const uint32_t at = Variable(object, name);
    return at ? Field(object, at) : 0;
}

int NameIndex(const char* name) {
    const uint32_t list = Field(kNames, 0), count = Field(kNameCount, 0);
    for (uint32_t i = 0; i < count; i++)
        if (const uint32_t entry = Field(list, i * 4); entry && Same(&G<char>(entry + kNameText), name)) return int(i);
    return -1;
}

// Runs a script function, or a state's own version of it, with at most one argument that is not 0. What it returns when
// it takes none.
uint32_t Run(X86Context& ctx, uint32_t object, const char* name, uint32_t argument = 0) {
    constexpr uint32_t kFindFunction = 0x4E0F0, kProcessEvent = 0x10, kRoom = 0x40;
    const int index = object ? NameIndex(name) : -1;
    if (index < 0) return 0;
    const X86Context saved = ctx;
    ctx.esp = (ctx.esp - 0x100) & ~15u;
    const uint32_t values = ctx.esp;
    std::memset(&G<uint8_t>(values), 0, kRoom);
    G<uint32_t>(values) = argument;
    ctx.ecx = object;
    if (const uint32_t function = CallGuest(ctx, kFindFunction, {uint32_t(index), 0})) {
        ctx.ecx = object;
        CallGuest(ctx, Field(Field(object, 0), kProcessEvent), {function, values, 0});
    }
    const uint32_t result = G<uint32_t>(values);
    ctx = saved;
    return result;
}

std::string String(uint32_t string) {
    std::string s;
    const uint32_t data = Field(string, 0), size = Field(string, 4);
    for (uint32_t i = 0; data && i + 1 < size && i < 400; i++) s += char(G<uint16_t>(data + i * 2));
    return s;
}

// ---- The game's window and player --------------------------------------------------------------------------------------
constexpr uint32_t kViewClient = 0x18, kViewPlayer = 0x34, kViewMenus = 0x5C, kClientEngine = 0x2C, kInputEvent = 0x80;
constexpr uint32_t kActivePage = 0x5C, kFocused = 0xF8, kMenusFlags = 0x2C, kMenusActive = 1;  // of the menus' controller

constexpr uint32_t kLevelInfo = 0xB8, kLevelGameOver = 0xAB4;  // the map's settings, an actor
constexpr uint32_t kLevel = 0xBC, kLevelMap = 0xB8, kGameOver = 2, kHealth = 0x3EC;
// EPlayerController
constexpr uint32_t kInteraction = 0x2F0, kMouseX = 0x4C4, kMouseY = 0x4C8, kForward = 0x4CC, kStrafe = 0x4D0, kFlags = 0x498,
                   kStopInput = 0x40, kViewTarget = 0x51C, kHud = 0x52C, kPlayerInput = 0x53C, kAirCamera = 0x54C, kPawn = 0x550,
                   kInTransition = 0x558, kGun = 0x5C4, kChoice = 0x5DC, kInCinematic = 0x7C8, kProfile = 0x94C, kOpticCable = 0xAA0;
constexpr uint32_t kInvertMouse = 0x2C, kChoosing = 0x40, kProfileFolder = 0x4AC;

// the controller's buttons as the game's key numbers
enum Key : uint32_t {
    kKeyY = 0xC8, kKeyB = 0xC9, kKeyA = 0xCA, kKeyX = 0xCB, kKeyUp = 0xD4, kKeyRight = 0xD5, kKeyDown = 0xD6, kKeyLeft = 0xD7
};
enum : uint16_t { kPadUp = 1, kPadDown = 2, kPadLeft = 4, kPadRight = 8 };  // for keys::Tap

// The page of the menus the player is in, 0 for none. Closing all of them at once, as after a checkpoint is saved or
// loaded, leaves the last one in its place: whether there are any is the controller's bActive.
uint32_t PageOf(uint32_t menus) { return menus && (Field(menus, kMenusFlags) & kMenusActive) ? Field(menus, kActivePage) : 0; }

// Presses and lets go of a button, as the game does itself when it reads the controller. The page may be gone after it.
void Press(X86Context& ctx, uint32_t view, Key key) {
    constexpr uint32_t kPressed = 1, kReleased = 3;
    for (const uint32_t what : {kPressed, kReleased}) {
        const uint32_t client = Field(view, kViewClient), engine = client ? Field(client, kClientEngine) : 0;
        if (!engine) return;
        const X86Context saved = ctx;
        ctx.ecx = engine;
        CallGuest(ctx, Field(Field(engine, 0), kInputEvent), {view, key, what, what == kPressed ? 0x3F800000u : 0u});
        ctx = saved;
    }
}

// ---- Menus: what is on a page --------------------------------------------------------------------------------------------
constexpr uint32_t kOwner = 0x30, kMenuState = 0x34, kLook = 0x68, kTop = 0x80, kLeft = 0x84, kWidth = 0x88, kHeight = 0x8C, kTabStop = 0x94;
constexpr uint32_t kBound = 1, kScaled = 2, kVisible = 8, kNeverFocus = 0x80;  // kLook
constexpr uint8_t kDisabled = 4;                                               // kMenuState
constexpr uint32_t kPrompts = 0x3E8, kControls = 0x400, kMessage = 0x44C;      // of a page
constexpr uint32_t kPromptPicture = 0x3F0, kPromptTextFirst = 0x3EC, kPromptColor = 0x3E4, kPromptButton = 0x408;
constexpr uint32_t kLetters = 0x490, kLetter = 0x49C, kTyped = 0x4A8, kLetterTag = 0x408, kTypedText = 0x3C4, kTypedMost = 0x3E8;  // the name page
constexpr uint32_t kLetterDelete = 37, kLetterDone = 38;
constexpr uint32_t kSlider = 0x3F0;
constexpr float kScreenW = 640, kScreenH = 480;

uint8_t StateByte(uint32_t control) { return G<uint8_t>(control + kMenuState); }

struct Box {
    float left, top, width, height;
    bool Has(float x, float y) const { return x >= left && x < left + width && y >= top && y < top + height; }
};

// A control's place as the game works it out: up to 1 it is a share of the owner's or the screen's, above that pixels.
Box BoxOf(uint32_t control, int depth = 0) {
    constexpr Box kScreen{0, 0, kScreenW, kScreenH};
    constexpr int kDeepest = 8;
    const uint32_t owner = Field(control, kOwner), look = Field(control, kLook);
    const Box parent = owner && depth < kDeepest ? BoxOf(owner, depth + 1) : kScreen;
    const Box& size = look & kScaled ? parent : kScreen;
    const Box& place = look & kBound ? parent : kScreen;
    auto length = [](float v, float whole) { return v <= 1 ? v * whole : v; };
    return {place.left + length(Real(control, kLeft), place.width), place.top + length(Real(control, kTop), place.height),
            length(Real(control, kWidth), size.width), length(Real(control, kHeight), size.height)};
}

// the control of the same box with that name
uint32_t Beside(uint32_t control, const std::string& name) {
    const uint32_t box = Field(control, kOwner);
    if (!IsA(box, "GUIMultiComponent")) return 0;
    const uint32_t list = Field(box, kControls), count = Field(box, kControls + 4);
    for (uint32_t i = 0; i < count; i++)
        if (Named(Field(list, i * 4), name.c_str())) return Field(list, i * 4);
    return 0;
}

// A slider and a check box take no focus: the button in their row has it, "btnVoice" for "theSliderVoice".
uint32_t RowOf(uint32_t control) {
    const std::string_view name = NameOf(control);
    for (const std::string_view kind : {"theSlider", "check"})
        if (name.starts_with(kind))
            if (const uint32_t row = Beside(control, "btn" + std::string(name.substr(kind.size())))) return row;
    return control;
}

// what is under the cursor and can be used, 0 for nothing. The last one is drawn on top.
uint32_t Under(uint32_t box, float x, float y, int depth = 0) {
    constexpr int kDeepest = 8;
    uint32_t found = 0;
    const uint32_t list = Field(box, kControls), count = Field(box, kControls + 4);
    for (uint32_t i = 0; list && i < count; i++) {
        const uint32_t control = Field(list, i * 4);
        if (!control || !(Field(control, kLook) & kVisible) || StateByte(control) == kDisabled) continue;
        if (IsA(control, "GUIMultiComponent")) {
            if (depth < kDeepest)
                if (const uint32_t inside = Under(control, x, y, depth + 1)) found = inside;
            continue;
        }
        const bool focusable = (Field(control, kTabStop) & 1) && !(Field(control, kLook) & kNeverFocus);
        if ((focusable || IsA(control, "GUISlidderSC1") || IsA(control, "GUICheckBoxSC1")) && BoxOf(control).Has(x, y)) found = control;
    }
    return found;
}

// the button whose prompt at the bottom is under the cursor, 0 for none
uint32_t PromptUnder(uint32_t page, float x, float y) {
    constexpr Key kButtons[] = {kKeyA, kKeyB, kKeyY, kKeyX};  // kPromptButton counts from 1
    const uint32_t list = Field(page, kPrompts), count = Field(page, kPrompts + 4);
    for (uint32_t i = 0; list && i < count; i++) {
        const uint32_t prompt = Field(list, i * 4);
        if (!prompt) continue;
        const uint32_t button = G<uint8_t>(prompt + kPromptButton);
        if (button < 1 || button > std::size(kButtons)) continue;
        const Key key = kButtons[button - 1];
        Box box = BoxOf(prompt);
        if (!(Field(prompt, kLook) & kVisible)) {
            // Quit Game is there only while it is drawn, at a place of its own: ScptMenuPrompt in hooks.cpp
            if (key != kKeyY || !menu::QuitPage(page)) continue;
            box.left = 286;
            box.width = 160;
        }
        if (box.Has(x, y)) return key;
    }
    return 0;
}

// ---- Menus: the mouse ----------------------------------------------------------------------------------------------------
constexpr float kRow = 22;  // every row of text is that high

// the variables of a list that scrolls
struct List {
    uint32_t gap, row, shown;
};
const List* ListOf(uint32_t control) {
    static constexpr List kButtonList{0x400, 0x410, 0x418}, kCheckList{0x418, 0x41C, 0x424};
    return IsA(control, "GUIButtonListSC2") ? &kButtonList : IsA(control, "GUICheckBoxListSC1") ? &kCheckList : nullptr;
}

// Picks the row of a list under the cursor. It is stepped onto from the row beside it, so that the page hears of it.
void PickRow(X86Context& ctx, uint32_t view, uint32_t control, float y) {
    const List* list = ListOf(control);
    if (!list) return;
    const float pitch = kRow + float(G<int32_t>(control + list->gap)), at = y - BoxOf(control).top;
    const int row = pitch > 0 && at >= 0 ? int(at / pitch) : -1, shown = G<int32_t>(control + list->shown);
    int32_t& picked = G<int32_t>(control + list->row);
    if (row < 0 || row >= shown || row == picked || shown < 2) return;
    picked = row ? row - 1 : 1;
    Press(ctx, view, row ? kKeyDown : kKeyUp);
}

void Focus(X86Context& ctx, uint32_t page, uint32_t control) {
    if (Named(Field(page, kClass), "MenuPlayerName")) {  // it goes by a number, not by the focus
        const uint32_t letters = Field(page, kLetters), count = Field(page, kLetters + 4);
        for (uint32_t i = 0; letters && i < count; i++)
            if (Field(letters, i * 4) == control) Field(page, kLetter) = i;
    }
    Run(ctx, control, "SetFocus");
}

// steps a slider to where it was clicked, with the keys, since its page is what gives the value its meaning
void MoveSlider(X86Context& ctx, uint32_t view, uint32_t slider, float x) {
    constexpr int kMost = 100, kSteps = 10, kLongest = 50;
    const Box box = BoxOf(slider);
    if (box.width <= 0) return;
    const int wanted = int(std::lround((x - box.left) / box.width * kSteps)) * (kMost / kSteps);
    for (int i = 0; i < kLongest; i++) {
        const int value = G<int32_t>(slider + kSlider);
        const bool up = value < wanted;
        // each step brings it nearer, or the last one was the nearest
        if (value == wanted) return;
        Press(ctx, view, up ? kKeyRight : kKeyLeft);
        const int now = G<int32_t>(slider + kSlider);
        if (now == value || (up ? now >= wanted : now <= wanted)) return;
    }
}

// A click on its way: the tabs on a page and the box of the tab that is open are two levels, and the page is told of a
// change from one to the other only by the A and the B button.
struct Goal {
    uint32_t page = 0, control = 0;
    float x = 0, y = 0;
    bool changed_level = false;
};
Goal g_goal;

void Approach(X86Context& ctx, uint32_t view, uint32_t menus, uint32_t page) {
    const Goal goal = g_goal;
    if (goal.page != page) {
        g_goal = {};
        return;
    }
    const uint32_t row = RowOf(goal.control), focused = Field(menus, kFocused);
    if (focused && Field(focused, kOwner) != Field(row, kOwner)) {
        const bool out = Field(row, kOwner) == page;
        // the box of the volumes keeps them with A and takes them back with B
        const Key leave = Named(Field(focused, kOwner), "boxSound") ? kKeyA : kKeyB;
        if (goal.changed_level) g_goal = {};
        else {
            g_goal.changed_level = true;
            Press(ctx, view, out ? leave : kKeyA);
        }
        return;
    }
    g_goal = {};
    if ((Field(row, kTabStop) & 1)) Focus(ctx, page, row);
    if (IsA(goal.control, "GUISlidderSC1")) return MoveSlider(ctx, view, goal.control, goal.x);
    PickRow(ctx, view, row, goal.y);
    Press(ctx, view, kKeyA);
}

// the row of a question's answers under the cursor, -1 for none
int AnswerUnder(uint32_t box, float x, float y) {
    constexpr uint32_t kAnswers = 0x414, kX = 0x418, kY = 0x41C, kBoxWidth = 0x420, kLines = 0x428, kBorder = 0x434, kLine = 0x43C, kMargin = 0x440, kAnswerWidth = 0x45C;
    auto number = [&](uint32_t at) { return G<int32_t>(box + at); };
    const float top = float(number(kY) + number(kBorder) + number(kMargin) + (number(kLines) + 1) * number(kLine));
    const float left = float(number(kX)) + float(number(kBoxWidth) - number(kAnswerWidth)) / 2;
    const int row = int(std::floor((y - top) / kRow));
    return x >= left && x < left + float(number(kAnswerWidth)) && row >= 0 && row < number(kAnswers) ? row : -1;
}

void Point(X86Context& ctx, uint32_t view, uint32_t menus, uint32_t page, bool moved, bool clicked) {
    float x, y;
    if (!keys::Pointer(x, y)) return;
    if (const uint32_t box = Field(page, kMessage)) {
        constexpr uint32_t kAnswer = 0x44C;
        g_goal = {};
        const int row = IsA(box, "GUIMessageButtonsBoxSC1") ? AnswerUnder(box, x, y) : -1;
        if (row < 0 || !(moved || clicked)) return;
        Field(box, kAnswer) = uint32_t(row);
        if (clicked) Press(ctx, view, kKeyA);
        return;
    }
    const uint32_t control = moved || clicked ? Under(page, x, y) : 0;
    if (clicked) {
        g_goal = {};
        if (const uint32_t button = PromptUnder(page, x, y)) return Press(ctx, view, Key(button));
        const uint32_t kind = Field(page, kClass);
        if (control) g_goal = {.page = page, .control = control, .x = x, .y = y};
        else if (Named(kind, "DemoMenuMissionComplete") || Named(kind, "DemoMenuMissionFailure")) return Press(ctx, view, kKeyA);
        // a plan's rooms: the one before and the one after
        else if (Named(kind, "MenuReconDetails")) return Press(ctx, view, x < kScreenW / 2 ? kKeyLeft : kKeyRight);
    }
    if (g_goal.control) return Approach(ctx, view, menus, page);
    if (!control) return;
    const uint32_t row = RowOf(control), focused = Field(menus, kFocused);
    if (!(Field(row, kTabStop) & 1) || (focused && Field(focused, kOwner) != Field(row, kOwner))) return;
    if (row != focused) Focus(ctx, page, row);
    PickRow(ctx, view, row, y);
}

// ---- Menus: a typed name ---------------------------------------------------------------------------------------------------
void Type(X86Context& ctx, uint32_t page) {
    const std::u16string typed = keys::TakeText();
    const uint32_t letters = Field(page, kLetters), count = Field(page, kLetters + 4), name = Field(page, kTyped);
    if (!letters || !name || count <= kLetterDone) return;
    for (const char16_t c : typed) {
        const uint32_t size = Field(name, kTypedText + 4), length = size ? size - 1 : 0;
        if (c == u'\r') {  // the same key is the A button, let go of a moment later: on DONE
            if (length) Focus(ctx, page, Field(letters, kLetterDone * 4));
            continue;
        }
        uint32_t letter = count;
        if (c == u'\b') {
            if (length) letter = kLetterDelete;
        } else if (length < Field(name, kTypedMost)) {  // one more would take the last one's place
            const char16_t capital = c >= u'a' && c <= u'z' ? char16_t(c - 32) : c;
            for (uint32_t i = 0; i < kLetterDelete && letter == count; i++)
                if (const uint32_t button = Field(letters, i * 4); button && G<uint8_t>(button + kLetterTag) == capital) letter = i;
        }
        if (letter == count) continue;
        const uint32_t was = Field(page, kLetter);
        Field(page, kLetter) = letter;
        Run(ctx, page, "OnClickHandle");
        Field(page, kLetter) = was;
    }
}

void Menu(X86Context& ctx, uint32_t view, uint32_t menus, uint32_t page) {
    const bool typing = Named(Field(page, kClass), "MenuPlayerName") && !Field(page, kMessage);
    keys::SetMode(typing ? keys::Mode::kText : keys::Mode::kMenu);
    keys::SetWalking(false, 0);
    keys::WantDigits(false);
    if (typing) Type(ctx, page);
    auto same = [&] { return PageOf(menus) == page; };
    for (int notches = keys::TakeWheel(); notches && same(); notches += notches > 0 ? -1 : 1) Press(ctx, view, notches > 0 ? kKeyUp : kKeyDown);
    const bool moved = keys::PointerMoved(), clicked = keys::Clicked(), back = keys::RightClicked();
    if (!same()) return;
    if (back) return Press(ctx, view, kKeyB);
    Point(ctx, view, menus, page, moved, clicked);
}

// ---- In play -----------------------------------------------------------------------------------------------------------------
constexpr float kDeadZone = 0.3f;  // the game's, on the left stick

// The digit keys press a keypad's buttons as the A button does: the script event of the keypad's own interaction.
void Keypad(X86Context& ctx, uint32_t player) {
    const uint32_t interaction = Field(player, kInteraction);
    const int digit = keys::TakeDigit();
    if (digit < 0 || !IsA(interaction, "EKeyPadInteraction")) return;
    const uint32_t pad = Member(interaction, "MyKeyPad"), selected = Variable(pad, "SelectedButton");
    if (!selected || !InState(pad, "s_Use")) return;
    static constexpr uint32_t kButtons[] = {10, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11};  // 0 to 9, the star, #
    Field(pad, selected) = kButtons[digit];
    Run(ctx, pad, "KeyPushed");
    Run(ctx, pad, "GlowSelected");
}

constexpr char kQuickSave[] = "quicksave-";

// One for each map, beside the profile's other saves: the game loads a save only in the map it was made in.
std::string QuickSaveFile(uint32_t player) {
    const uint32_t profile = Field(player, kProfile), level = Field(player, kLevel);
    const std::string folder = profile ? String(profile + kProfileFolder) : "", map = level ? String(level + kLevelMap) : "";
    if (folder.empty() || map.empty()) return "";
    const std::string file = folder + "\\" + kQuickSave + map + ".sav";
    return file.find(' ') == std::string::npos ? file : "";  // the command's end
}

// Only while the player walks about, the weapon drawn or not: in a jump, a grip, a cinematic or on the way into a crouch the game would have to go
// on from the middle of a movement. Nor while a checkpoint waits to be written or loaded: the engine keeps one file name.
bool Safe(uint32_t player) {
    constexpr uint32_t kEngine = 0x90, kSaveAsked = 0xCC, kLoadAsked = 0xD0;
    const uint32_t pawn = Field(player, kPawn), level = Field(player, kLevel), engine = level ? Field(level, kEngine) : 0, info = Field(player, kLevelInfo);
    return pawn && engine && info && !Field(engine, kSaveAsked) && !Field(engine, kLoadAsked) && (InState(player, "s_PlayerWalking") || InState(player, "s_FirstPersonTargeting")) && G<int32_t>(pawn + kHealth) > 0 && !(Field(player, kFlags) & kStopInput) &&
           !(Field(player, kInTransition) & 1) && !(Field(player, kInCinematic) & 1) && !(Field(info, kLevelGameOver) & kGameOver) &&
           !Field(player, kInteraction);
}

void QuickSaves(X86Context& ctx, uint32_t player, bool save, bool load) {
    if (!(save || load) || !Safe(player)) return;
    const std::string file = QuickSaveFile(player);
    if (file.empty()) return;
    std::error_code ec;
    if (!save && !std::filesystem::exists(kernel::ResolvePath(file, 0), ec)) return;
    LOGI("campaign: quick %s, %s", save ? "save" : "load", file.c_str());
    controls::Command(ctx, player, ((save ? "SAVEGAME FILENAME=" : "LOADGAME FILENAME=") + file).c_str());
}

void Wheel(X86Context& ctx, uint32_t player, bool choosing) {
    const int notches = keys::TakeWheel();
    if (!notches) return;
    const bool up = notches > 0;
    auto tap = [&](uint16_t more, uint16_t less) {
        for (int i = 0; i < std::abs(notches); i++) keys::Tap(up ? more : less, -1);
    };
    const uint32_t hud = Field(player, kHud);
    if (choosing) tap(kPadUp, kPadDown);
    else if (InState(Member(hud, "QuickInvAndCurrentItems"), "s_QDisplay")) tap(kPadLeft, kPadRight);
    else if (std::string_view(StateOf(player)).ends_with("Sniping")) Run(ctx, player, up ? "SnipeZoomIn" : "SnipeZoomOut");
    else if (Field(player, kAirCamera) & 1) tap(kPadUp, kPadDown);  // its zoom goes on for as long as they are held
    else keys::StepSpeed(notches);
}

void Play(X86Context& ctx, uint32_t player) {
    keys::SetMode(keys::Mode::kPlay);
    g_goal = {};
    const uint32_t choice = Field(player, kChoice);
    const bool choosing = choice && (Field(choice, kChoosing) & 1);  // the list of what can be done here, the game stands
    // Ledges, ladders, lists and the rest ask for a full push of the stick, or half of one
    keys::SetWalking(!choosing && InState(player, "s_PlayerWalking"), kDeadZone);
    const bool keypad = InState(player, "s_KeyPadInteract");
    keys::WantDigits(keypad);
    Wheel(ctx, player, choosing);
    const bool reload = keys::TakePress(Action::kReload), mode = keys::TakePress(Action::kFireMode);
    const bool save = keys::TakePress(Action::kQuickSave), load = keys::TakePress(Action::kQuickLoad);
    if (choosing || !mouse::InPlay()) return;
    if (keypad) Keypad(ctx, player);
    if (reload && !(Field(player, kFlags) & kStopInput) && (Run(ctx, player, "MayReload") & 1)) Run(ctx, Field(player, kGun), "Reload");
    if (mode) Run(ctx, player, "SwitchROF");
    QuickSaves(ctx, player, save, load);
}

// ---- Prompts: the names of the keys ------------------------------------------------------------------------------------------
std::u16string Wide(const std::string& utf8) {  // Latin-1 at most, see keys::Name
    std::u16string s;
    for (size_t i = 0; i < utf8.size(); i++) {
        const uint8_t c = uint8_t(utf8[i]);
        if (c >= 0xC0 && i + 1 < utf8.size()) s += char16_t((c & 0x1F) << 6 | (uint8_t(utf8[++i]) & 0x3F));
        else s += char16_t(c);
    }
    return s;
}

// what is under one of the four buttons here: in a menu the keys are fixed, see kMenu in keys.cpp
std::string ButtonName(char button) {
    const keys::Mode mode = keys::GetMode();
    if (mode == keys::Mode::kPlay) return keys::Name(button == 'A' ? Action::kInteract : button == 'B' ? Action::kCrouch : button == 'X' ? Action::kUse : Action::kJump);
    if (button == 'A') return "ENTER";
    if (button == 'B') return "ESC";
    if (mode == keys::Mode::kText) return "";
    return button == 'X' ? "Q" : "R";
}

// Texts for the game, a few at a time: a text is drawn by a function that measures it with another one.
constexpr uint32_t kTextRoom = 4096;  // letters
uint32_t GuestText(const std::u16string& text) {
    constexpr uint32_t kTexts = 4, kSize = kTexts * kTextRoom * 2;
    static uint32_t room = 0, next = 0;
    if (!room) {
        room = mem::AllocSystem(kSize);
        if (!room) return 0;
        mem::LeaveOut(kSize);
    }
    if (text.size() >= kTextRoom) return 0;
    const uint32_t at = room + next++ % kTexts * kTextRoom * 2;
    std::memcpy(&G<uint8_t>(at), text.c_str(), (text.size() + 1) * 2);
    return at;
}

constexpr uint32_t kFont = 0x48, kPenX = 0x64, kPenY = 0x68, kStyle = 0x70, kLineHeight = 0x74, kColor = 0x78;  // of the canvas

// Draws a key's name where a button's picture of that size belongs, at the pen. side: 0 in its middle, 1 from its left
// edge on, -1 up to its right edge.
bool DrawKey(X86Context& ctx, uint32_t canvas, const std::string& name, float left, float top, float width, float height, int side, uint32_t color) {
    constexpr uint32_t kDrawText = 0xD4, kTextSize = 0xD8, kNormal = 1;
    const uint32_t text = name.empty() || !canvas || !Field(canvas, kFont) ? 0 : GuestText(Wide(name));
    if (!text) return false;
    const X86Context saved = ctx;
    const float x = Real(canvas, kPenX), y = Real(canvas, kPenY), line = Real(canvas, kLineHeight);
    const uint32_t was_color = Field(canvas, kColor);
    const uint8_t style = G<uint8_t>(canvas + kStyle);
    ctx.esp = (ctx.esp - 0x100) & ~15u;
    const uint32_t size = ctx.esp;
    Real(size, 0) = Real(size, 4) = 0;
    ctx.ecx = canvas;
    CallGuest(ctx, Field(Field(canvas, 0), kTextSize), {text, size, size + 4});
    const float w = Real(size, 0), h = Real(size, 4);
    Real(canvas, kPenX) = side > 0 ? left : side < 0 ? left + width - w : left + (width - w) / 2;
    Real(canvas, kPenY) = top + (height - h) / 2;
    Field(canvas, kColor) = color;
    G<uint8_t>(canvas + kStyle) = kNormal;
    ctx.ecx = canvas;
    CallGuest(ctx, Field(Field(canvas, 0), kDrawText), {text, 0});
    Real(canvas, kPenX) = x;
    Real(canvas, kPenY) = y;
    Real(canvas, kLineHeight) = line;
    Field(canvas, kColor) = was_color;
    G<uint8_t>(canvas + kStyle) = style;
    ctx = saved;
    return true;
}

// ---- Prompts: the words in the game's texts ------------------------------------------------------------------------------------
// English only, as the disc's language files have them. Longer ones first where one is within another. A name stands in
// brackets, which also keeps a text that comes by twice from being changed again.
struct Wording {
    std::string_view from;  // small letters stand for both
    std::string_view to;    // <> is a key
};
constexpr Wording kWordings[] = {
    {"move your left thumbstick or directional pad", "use the arrow keys"},
    {"rotate the left thumbstick until it vibrates", "move the mouse in a circle until the pick moves"},
    {"up or down on the directional pad", "<up> or <down>"},
    {"left on the directional pad", "<night>"},
    {"right on the directional pad", "<thermal>"},
    {"the directional pad", "<move>"},
    {"(d-pad) zoom", "(<up> / <down>) zoom"},
    {"(d-pad) left", "(<night> / <thermal>) left"},
    {"(d-pad)", "(<move>)"},
    {"(click left thumbstick)", "(<fire mode>)"},
    {"(left thumbstick)", "(MOUSE)"},
    {"(right thumbstick)", "(MOUSE)"},
    {"(right trigger)", "(<fire>)"},
    {"(left trigger)", "(<alternate fire>)"},
    {"(black button)", "(<inventory>)"},  // so on the disc, though it is the white one
    {"(white button)", "(<reload>)"},
    {"the white button", "<inventory>"},
    {"the black button", "<whistle>"},
    {"the back button", "<opsat>"},
    {"the a button", "<A>"},
    {"pull the right trigger", "press <fire>"},
    {"pulling the right trigger", "pressing <fire>"},
    {"pull the left trigger", "press <alternate fire>"},
    {"pulling the left trigger", "pressing <alternate fire>"},
    {"move the right thumbstick", "move the mouse"},
    {"click the right thumbstick", "press <snipe>"},
    {"click right thumbstick", "press <snipe>"},
    {"the right thumbstick", "<snipe>"},
    {"click the left thumbstick", "press <wall>"},
    {"moving the left thumbstick", "moving with <move>"},
    {"move the left thumbstick", "use <move>"},
    {"the left thumbstick", "<move>"},
    {"press start", "press <start>"},
    {"press back to", "press <start> to"},
};

std::string KeyFor(std::string_view what) {
    if (what.size() == 1) return ButtonName(what[0]);
    if (what == "start") return keys::GetMode() == keys::Mode::kPlay ? keys::Name(Action::kPause) : "ESC";
    if (what == "move") {
        std::string all;
        for (const Action a : {Action::kForward, Action::kLeft, Action::kBack, Action::kRight}) all += (all.empty() ? "" : " ") + keys::Name(a);
        return all;
    }
    static constexpr struct {
        std::string_view name;
        Action action;
    } kActions[] = {{"up", Action::kPadUp}, {"down", Action::kPadDown}, {"night", Action::kNight}, {"thermal", Action::kThermal},
                    {"fire", Action::kFire}, {"alternate fire", Action::kAltFire}, {"fire mode", Action::kFireMode}, {"reload", Action::kReload},
                    {"inventory", Action::kInventory}, {"whistle", Action::kWhistle}, {"opsat", Action::kOpsat}, {"snipe", Action::kSnipe},
                    {"wall", Action::kWall}};
    for (const auto& a : kActions)
        if (a.name == what) return keys::Name(a.action);
    return {};
}

bool Alnum(char16_t c) { return (c >= u'0' && c <= u'9') || ((c | 32) >= u'a' && (c | 32) <= u'z') || c >= 0xC0; }
char16_t Small(char16_t c) { return c >= u'A' && c <= u'Z' ? char16_t(c + 32) : c; }

bool Matches(const char16_t* text, std::string_view from) {
    for (const char c : from) {
        if (*text != char16_t(c) && Small(*text) != char16_t(c)) return false;  // 0 ends the text and no wording
        text++;
    }
    return !Alnum(text[-1]) || !Alnum(*text);
}

// a wording with the keys put in; empty if a key has no name
std::u16string Filled(std::string_view to) {
    std::string s;
    while (!to.empty()) {
        const size_t open = to.find('<');
        s += to.substr(0, open);
        if (open == std::string_view::npos) break;
        const size_t close = to.find('>', open);
        const std::string key = KeyFor(to.substr(open + 1, close - open - 1));
        if (key.empty()) return {};
        s += "[" + key + "]";
        to.remove_prefix(close + 1);
    }
    return Wide(s);
}

// the letter of a button at i, as in "press A", "(X)" and "Press <A>"
bool ButtonLetter(const char16_t* text, size_t i) {
    if ((text[i] != u'A' && text[i] != u'B' && text[i] != u'X' && text[i] != u'Y') || Alnum(text[i + 1])) return false;
    if (i && text[i - 1] == u'(') return text[i + 1] == u')';
    if (i && text[i - 1] == u'<') i--;
    auto after = [&](std::string_view word) { return i >= word.size() && Matches(text + i - word.size(), word); };
    return after("press ") || after("pressing ");
}

// a text of the game's with keys in place of a controller's buttons, 0 if it speaks of none
uint32_t Reworded(uint32_t text) {
    if (!text || !keys::KeyboardActive()) return 0;
    const char16_t* from = &G<char16_t>(text);
    std::u16string to;
    bool changed = false;
    size_t i = 0;
    while (from[i] && i < kTextRoom) {
        // a letter after \n begins a word too
        const bool begins = !i || !Alnum(from[i - 1]) || (i > 1 && from[i - 1] == u'n' && from[i - 2] == u'\\');
        std::u16string put;
        size_t length = 0;
        if (begins && ButtonLetter(from, i)) {
            put = Wide(ButtonName(char(from[i])));
            length = 1;
            if (!put.empty() && i && from[i - 1] == u'<' && from[i + 1] == u'>') {
                to.pop_back();
                length = 2;
            }
            if (!put.empty()) put = u"[" + put + u"]";
        }
        for (size_t w = 0; begins && !length && w < std::size(kWordings); w++) {
            if (!Matches(from + i, kWordings[w].from)) continue;
            put = Filled(kWordings[w].to);
            length = kWordings[w].from.size();
            if (!put.empty() && from[i] != Small(from[i]) && put[0] >= u'a' && put[0] <= u'z') put[0] = char16_t(put[0] - 32);
        }
        if (put.empty()) {
            to += from[i++];
            continue;
        }
        to += put;
        i += length;
        changed = true;
    }
    return changed ? GuestText(to) : 0;
}

void Reword(uint32_t argument) {
    if (const uint32_t text = Reworded(G<uint32_t>(argument))) G<uint32_t>(argument) = text;
}

}  // namespace

bool controls::IsQuickSave(const std::string& file) { return file.find(kQuickSave) != std::string::npos; }

// The controller's stick reaches these through scripts that take the mouse's two axes as well, or only the left stick. The
// axes are in the controller already, the scripts have yet to run, and the engine clears the mouse's after it.
bool controls::Tick(X86Context&, uint32_t player, float step) {
    constexpr float kUnits = 65536.0f / 360;
    static float lock_x = 0, lock_y = 0;
    if (InState(player, "s_PickLock") || InState(player, "s_HandCuff")) {
        // The pick is pushed around with a stick that keeps its place: a hand's circle with the mouse moves it in one
        constexpr float kFull = 8;  // degrees of turning are a full push
        float right, up;
        mouse::TakeTurn(false, right, up);
        lock_x += right / kFull;
        lock_y += up / kFull;
        if (const float length = std::hypot(lock_x, lock_y); length > 1) {
            lock_x /= length;
            lock_y /= length;
        }
        if (Real(player, kForward) == 0 && Real(player, kStrafe) == 0) {
            Real(player, kForward) = lock_y;
            Real(player, kStrafe) = lock_x;
        }
        return true;
    }
    lock_x = lock_y = 0;

    // The scripts turn by the axis times a Damping, the optic cable under a hatch by more
    float damping = 0, more_x = 1, more_y = 1;
    if (Field(player, kAirCamera) & 1) {
        const uint32_t camera = Field(player, kViewTarget), at = Variable(camera, "Damping");
        if (at) damping = Real(camera, at);
    } else if (InState(player, "s_OpticCable")) {
        constexpr uint32_t kDamping = 0x4F0, kTrap = 0x518;
        const uint32_t cable = Field(player, kOpticCable);
        if (!cable) return false;
        damping = Real(cable, kDamping);
        if (Field(cable, kTrap)) {
            more_x = 2;
            more_y = 1.5f;
        }
    } else {
        return false;
    }
    float right, up;
    mouse::TakeTurn(false, right, up);
    if (damping == 0) return true;
    const uint32_t input = Field(player, kPlayerInput);
    if (input && (Field(input, kInvertMouse) & 1)) up = -up;  // the controller's setting, the mouse has its own
    Real(player, kMouseX) = right * kUnits / (damping * more_x) * step;
    Real(player, kMouseY) = up * kUnits / (damping * more_y) * step;
    return true;
}

// The game reads the controller, on entry: the window in ecx, its argument is 1 when it only looks for one.
void ScptPoll(X86Context& ctx, uint8_t*) {
    if (G<uint32_t>(ctx.esp + 4) == 1) return;
    const uint32_t view = ctx.ecx, menus = Field(view, kViewMenus), player = Field(view, kViewPlayer);
    if (const uint32_t page = PageOf(menus)) return Menu(ctx, view, menus, page);
    if (player && Field(player, kPawn) && !controls::MenuMap()) return Play(ctx, player);
    keys::SetMode(keys::Mode::kMenu);
    keys::SetWalking(false, 0);
    keys::WantDigits(false);
}

// The left stick is also four keys, ebx, for lists and the like, pressed while it is far enough, edi. A move key counts as
// far enough at every walking speed.
void ScptStickKey(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kStickUp = 0xC4;  // then down, left, right
    const uint32_t direction = ctx.ebx - kStickUp;
    if (direction < 4 && (keys::MoveKeys() >> direction & 1)) ctx.edi = 1;
}

// A button's picture is about to be drawn by a script: eax is its number among the pictures of edi. True: a key's name
// stands there instead.
bool ScptButtonPicture(X86Context& ctx, uint8_t*) {
    constexpr uint32_t kFirst = 0x64C;  // A, B, X, Y, down, up, left, right, right trigger
    static constexpr Action kActions[] = {Action::kInteract, Action::kCrouch, Action::kUse, Action::kJump, Action::kPadDown, Action::kPadUp, Action::kNight, Action::kThermal, Action::kFire};
    if (!keys::KeyboardActive() || int32_t(ctx.eax) < 0 || !Named(Field(ctx.edi, kClass), "ETICON_XBOX")) return false;
    for (size_t i = 0; i < std::size(kActions); i++) {
        if (Field(ctx.edi, kFirst + uint32_t(i) * 4) != ctx.eax) continue;
        const uint32_t canvas = G<uint32_t>(ctx.esp + 0x20);
        const float width = G<float>(ctx.esp + 0x1C), height = G<float>(ctx.esp + 0x18);
        if (!canvas || !DrawKey(ctx, canvas, keys::Name(kActions[i]), Real(canvas, kPenX), Real(canvas, kPenY), width, height, 0, Field(canvas, kColor))) return false;
        Real(canvas, kPenX) += width;  // as after a picture
        return true;
    }
    return false;
}

// The same for a prompt at the bottom of a menu, esi, on the canvas edi: its picture is a square at one end of it.
bool ScptPromptPicture(X86Context& ctx, uint8_t*) {
    constexpr char kButtons[] = {'A', 'B', 'Y', 'X'};  // kPromptButton counts from 1
    const uint32_t button = G<uint8_t>(ctx.esi + kPromptButton);
    if (!keys::KeyboardActive() || !Field(ctx.esi, kPromptPicture) || button < 1 || button > std::size(kButtons)) return false;
    constexpr float kGap = 4;
    const bool text_first = Field(ctx.esi, kPromptTextFirst) & 1;
    const Box box = BoxOf(ctx.esi);
    const float side = std::min(box.width, box.height), left = text_first ? box.left + box.width - side + kGap : box.left - kGap;
    return DrawKey(ctx, ctx.edi, ButtonName(kButtons[button - 1]), left, box.top, side, side, text_first ? 1 : -1, Field(ctx.esi, kPromptColor));
}

// A text is about to be drawn or measured, on entry: the canvas's own print has it as its last argument, the functions that
// break it into lines, count them or measure one have it first.
void ScptText(X86Context& ctx, uint8_t*) { Reword(ctx.esp + 0x1C); }
void ScptTextFirst(X86Context& ctx, uint8_t*) { Reword(ctx.esp + 4); }
// one line of a text: its first argument is where the line goes
void ScptTextLine(X86Context& ctx, uint8_t*) { Reword(ctx.esp + 8); }
