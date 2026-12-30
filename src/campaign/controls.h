#pragma once
#include <cstdint>
#include <string>

struct X86Context;

// The keyboard and mouse in the campaign (controls.cpp), as far as hooks.cpp has a part in it.
namespace controls {
// The player's tick, on entry, with its time step. True: a camera or a lock has the mouse, the view must not turn too.
bool Tick(X86Context& ctx, uint32_t player, float step);
bool IsQuickSave(const std::string& file);  // not a checkpoint: it is loaded with its own key

// from hooks.cpp
bool MenuMap();  // the map behind the main menu
void Command(X86Context& ctx, uint32_t player, const char* text);  // the engine's Exec
}  // namespace controls
