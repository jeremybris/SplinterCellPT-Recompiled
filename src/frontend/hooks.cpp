// Hooks for default.xbe, the launcher and front end. A strong definition replaces the recompiled function at that address.
#include <cstring>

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

// The menu page whose script calls the native function being entered, if it is of that class; else 0. The function's
// first argument is the script's stack frame, with its object at +8.
static uint32_t Page(X86Context& ctx, const char* wanted) {
    constexpr uint32_t kNames = 0x475388;  // FName's table of entries, the text at +D
    const uint32_t page = kernel::G<uint32_t>(kernel::G<uint32_t>(ctx.esp + 4) + 8);
    const uint32_t type = page ? kernel::G<uint32_t>(page + 0x24) : 0;
    if (!type) return 0;
    const uint32_t name = kernel::G<uint32_t>(kernel::G<uint32_t>(kNames) + kernel::G<uint32_t>(type + 0x20) * 4);
    return name && std::strcmp(&kernel::G<char>(name + 0xD), wanted) == 0 ? page : 0;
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

// The intro page asks the player for its status, opens the next page if the film is over, and then still fades to black
// if a button was pressed meanwhile: the next page would stay black for seconds. With the film skipped that takes only a
// second tap on START, so the press is forgotten first.
void ScptFilmStatus(X86Context& ctx, uint8_t*) {
    if (!port::skip_intro) return;
    constexpr uint32_t kFlags = 0xA0C, kStopRequested = 0x10;
    if (const uint32_t page = Page(ctx, "PandoraLaunchVideoIntroMenu")) kernel::G<uint32_t>(page + kFlags) &= ~kStopRequested;
}
