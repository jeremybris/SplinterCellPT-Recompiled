#pragma once
#include <cstdint>
#include <string>

struct X86Context;

// Keyboard and mouse in Versus (controls.cpp), for hooks.cpp's own button in the menus' bottom line.
namespace versus {

enum class LineButton : uint8_t { kA, kB, kX, kY };
// What stands before a button's text there, "(ENTER) "; empty while a controller is used, whose picture stands behind it
std::string LineKey(LineButton button);
// A page is about to be drawn: its texts get their keys, or lose them again. Game thread.
void MenuLine(X86Context& ctx, uint32_t page);

}  // namespace versus
