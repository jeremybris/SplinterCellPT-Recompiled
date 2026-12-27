// Hooks for default.xbe, the launcher and front end. A strong definition replaces the recompiled function at that address.
#include <chrono>
#include <cstring>
#include <utility>

#include "common/port.h"
#include "xdk/hle.h"

// ---- Startup -------------------------------------------------------------------------------------------------------
// The XAPI's look at the DVD drive: it asks for the pressed disc's signed control data, which no PC drive or disc image
// has. The game runs from the player's own disc image, so the answer is STATUS_SUCCESS. A failure here would leave for
// the dashboard before the save drive U: is mounted.
X86_FUNC(sub_001E9BF6) {
    (void)base;
    kernel::Return(ctx, 0, 0);
}

// ---- Skip Intro Videos ---------------------------------------------------------------------------------------------
// The logo movie is open and its loop is about to show a frame: true goes to the end of it, where it is closed.
bool ScptSkipLogo(X86Context&, uint8_t*) { return port::skip_intro; }

// The menus' video player. START on the title plays the film "Intro" before the main menu, Multiplayer plays "Multi"
// before Versus starts. Their pages go on once the player has stopped, so the film is stopped the way it ends by itself,
// at its first tick. It must not fail to open: the game takes that for a damaged disc and halts.
static bool g_intro_film = false;

// opening a film: its name, without the path and the ending, is in ebx
void ScptFilmOpened(X86Context& ctx, uint8_t*) {
    const char* name = &kernel::G<char>(ctx.ebx);
    g_intro_film = std::strcmp(name, "Intro") == 0 || std::strcmp(name, "Multi") == 0;
}

// a tick of the open film: true goes to where a film that has reached its end is stopped
bool ScptSkipFilm(X86Context&, uint8_t*) { return port::skip_intro && g_intro_film; }

static bool Named(uint32_t object, const char* wanted) {
    constexpr uint32_t kNames = 0x475388;  // FName's table of entries, the text at +D
    const uint32_t name = kernel::G<uint32_t>(kernel::G<uint32_t>(kNames) + kernel::G<uint32_t>(object + 0x20) * 4);
    return name && std::strcmp(&kernel::G<char>(name + 0xD), wanted) == 0;
}

// The menu page whose script calls the native function being entered, if it is of that class; else 0. The function's
// first argument is the script's stack frame, with its object at +8.
static uint32_t Page(X86Context& ctx, const char* wanted) {
    const uint32_t page = kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.esp + 4) + 8);
    const uint32_t type = page ? kernel::G<uint32_t>(page + 0x24) : 0;
    return type && Named(type, wanted) ? page : 0;
}

// The title page also plays the film by itself after 20 seconds without a button. It counts them from fLastAttractTime,
// which follows fCurrentTime here, so they never pass. This is the native function that draws the title's picture,
// called from the page's Paint.
void ScptTitlePicture(X86Context& ctx, uint8_t*) {
    if (!port::skip_intro) return;
    constexpr uint32_t kLastAttractTime = 0xA2C, kCurrentTime = 0xA30;
    if (const uint32_t page = Page(ctx, "PandoraPressStartMenu"))
        kernel::G<float>(page + kLastAttractTime) = kernel::G<float>(page + kCurrentTime);
}

// ---- Quit Game on the main menu --------------------------------------------------------------------------------------
// Every page can draw a B at the bottom left, but the main menu has no picture for it. It gets the one its base class
// has, and the text. The class's script draws the text 30 lines above the button, which no page of the game shows: the
// number in its code is put right. The main menu asks for its background film's status at each tick, which calls this.
static void QuitButton(uint32_t page) {
    constexpr uint32_t kController = 0x28, kActivePage = 0x54, kTitle = 0xAA0, kPicture = 0xA44, kText = 0xA54;
    constexpr uint32_t kSuper = 0x28, kNext = 0x2C, kChildren = 0x30, kScript = 0x38, kDefaults = 0x90;
    auto field = [](uint32_t object, uint32_t at) -> uint32_t& { return kernel::G<uint32_t>(object + at); };
    static uint32_t ready = 0;
    static bool held = true;
    const uint32_t controller = field(page, kController);
    if (!controller) return;  // made, but not open yet

    // there are no ticks while another page is open: the B that closed it is not one for this page
    using Clock = std::chrono::steady_clock;
    static Clock::time_point last;
    const Clock::time_point time = Clock::now();
    if (time - last > std::chrono::milliseconds(300)) held = true;
    last = time;

    if (ready != page || !field(page, kPicture)) {
        ready = page;
        held = true;
        const uint32_t base = field(field(page, 0x24), kSuper);
        if (!base || !Named(base, "PandoraTCRWindow") || !field(base, kDefaults)) return;
        uint32_t paint = field(base, kChildren);
        while (paint && !Named(paint, "Paint")) paint = field(paint, kNext);
        if (!paint) return;
        const uint8_t from[] = {0x1E, 0, 0, 0xC3, 0x43}, to[] = {0x1E, 0, 0, 0xD2, 0x43};  // a float of the script: 390, 420
        const uint32_t code = field(paint, kScript), size = field(paint, kScript + 4);
        for (uint32_t i = 0; code && i + sizeof from <= size; i++)
            if (!std::memcmp(&kernel::G<uint8_t>(code + i), from, sizeof from)) std::memcpy(&kernel::G<uint8_t>(code + i), to, sizeof to);
        // the page's title is never drawn: its longer string is used for the button
        if (field(page, kTitle + 8) < 24 || !field(page, kTitle)) return;
        for (uint32_t i = 0; i < 12; i += 4) std::swap(field(page, kText + i), field(page, kTitle + i));
        field(page, kPicture) = field(field(base, kDefaults), kPicture);
    }
    if (!field(page, kPicture)) return;
    const char* text = port::QuitText();
    std::strcpy(&kernel::G<char>(field(page, kText)), text);
    field(page, kText + 4) = uint32_t(std::strlen(text)) + 1;

    const bool now = port::HeldB(), active = field(controller, kActivePage) == page;
    if (now && !held && active) port::QuitPressed();
    held = now || !active;
}

// The intro page asks the player for its status, opens the next page if the film is over, and then still fades to black
// if a button was pressed meanwhile: the next page would stay black for seconds. With the film skipped that takes only a
// second tap on START, so the press is forgotten first.
void ScptFilmStatus(X86Context& ctx, uint8_t*) {
    if (const uint32_t page = Page(ctx, "PandoraOfflineOnlineMenu")) return QuitButton(page);
    if (!port::skip_intro) return;
    constexpr uint32_t kFlags = 0xA0C, kStopRequested = 0x10;
    if (const uint32_t page = Page(ctx, "PandoraLaunchVideoIntroMenu")) kernel::G<uint32_t>(page + kFlags) &= ~kStopRequested;
}
