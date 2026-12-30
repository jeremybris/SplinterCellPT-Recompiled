#pragma once
#include <cstdint>
#include <string>

#include "gpu/state.h"

namespace port {

// a setting that counts times the console's, as the rows give it: 1, 2, 4 or 8, and 0 where that has a meaning
uint32_t Times(uint32_t setting, bool zero = false);

// A light's shadow map and the colour surface the console needs beside it, never read. Each src/<name> knows its own.
// Any thread.
bool IsShadowDepth(const gpu::Surface& s, uint32_t width, uint32_t height);
bool IsShadowColour(const gpu::Surface& s);

std::string SoftShadows(std::string hlsl);  // a pixel shader with its shadow function reading a wider, softer spot

}  // namespace port
