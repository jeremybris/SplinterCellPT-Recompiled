// The kinds of draw this program was seen to make, so their shaders are built while it starts: sdk/runtime/gpu/shader_list.h.
// shader_list.inc is written by tools/shader_list.sh and has none of the game's shaders in it, only hashes of them.
#include "gpu/shader_list.h"

namespace {

constexpr const char* kLines[] = {
    #include "shader_list.inc"
    nullptr};

const bool g_set = [] {
    gpu::shader_list::g_lines = std::span(kLines).first(std::size(kLines) - 1);
    return true;
}();

}  // namespace
