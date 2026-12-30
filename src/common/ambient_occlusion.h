#pragma once
#include <cstdint>

#include "gpu/render_hooks.h"

namespace port {

constexpr uint32_t kOcclusionCommand = 1;  // what Occlusion sends the renderer, among the draws

// render thread
class OcclusionPass {
public:
    void Reset() { ao_[0] = ao_[1] = nullptr; }  // the renderer has dropped its pictures
    void Run(gpu::RenderContext& ctx, const gpu::State& s, const float* p, uint32_t n);

private:
    gpu::Picture* ao_[2] = {};
};

}  // namespace port
