// Hooks for default.xbe, the launcher and front end. A strong definition replaces the recompiled function at that address.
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

// ---- Skip Intro Video ----------------------------------------------------------------------------------------------
// The logo movie is open and its loop is about to show a frame: true goes to the end of it, where it is closed.
bool ScptSkipLogo(X86Context&, uint8_t*) { return port::skip_intro; }
