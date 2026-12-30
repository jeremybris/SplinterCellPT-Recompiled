#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include "gpu/interpolate.h"
#include "gpu/render_hooks.h"

namespace port {

constexpr uint32_t kVisionCommand = 2;  // what SpecialVision sends the renderer, among the draws

// The player's view is about to be drawn, through night or thermal vision or plainly. Game thread.
void SpecialVision(bool on);

// SHADER MODEL 3.0: the scene is drawn with room above white, then taken back to the screen's range by exposure, light
// bloom and a soft shoulder. At 1.1 nothing here touches a draw. Render thread, but for Variant.
class Hdr {
public:
    bool Settings();  // latches the row; true when it changed
    void Reset(gpu::RenderContext& ctx);  // the renderer has dropped its pictures and targets
    void MakeTarget(const gpu::Surface& s, bool depth, uint32_t gw, uint32_t gh, DXGI_FORMAT& fmt);
    void Vision(bool special) { views_[gpu::g_view].special = special; }  // kVisionCommand
    // every draw, before its textures and shaders; true when it used the context
    bool Bound(gpu::RenderContext& ctx, const gpu::State& s, gpu::TargetBase* rt, gpu::TargetBase* ds, bool pre);
    void Sampled(const gpu::TextureDesc& d, const gpu::TargetBase* t, gpu::TexInfo& info);
    void Pipeline(gpu::PsoKey& k);  // each draw, in this order
    void BlendFactor(float (&color)[4]) const;
    void Constants(gpu::DrawConstants& c, const gpu::TargetBase* rt, uint32_t src_blend);
    void Resolve(gpu::RenderContext& ctx, gpu::TargetBase& t);
    uint32_t Variant() const { return scaled_ ? 1 : 0; }  // 1: the draw's shader is Pixel's
    static std::string Pixel(std::string hlsl);
    static std::string Fetched(const gpu::TexInfo& t, int stage);

private:
    // Pictures between the title's frames have targets of their own, so each has its scene and its exposure. The scene is
    // known by its address: its target may be made again at any time.
    struct View {
        uint32_t scene = 0;
        uint64_t entered = ~0ull;  // gpu::g_title_frames then
        bool open = false;         // the scene is being drawn with room above white
        bool special = false;
        gpu::Picture* exposure[2] = {};  // one texel each, the last one first
        std::chrono::steady_clock::time_point adapted;
    };

    bool Enter(gpu::RenderContext& ctx, const gpu::State& s, gpu::TargetBase& rt, View& v);
    bool Leave(gpu::RenderContext& ctx, const gpu::State& s, const gpu::TargetBase* rt, View& v);
    bool Tone(gpu::RenderContext& ctx, gpu::TargetBase& t, View& v);

    bool on_ = false;
    std::atomic<bool> scaled_{false};  // the bound target holds its colour divided; shaders built ahead ask as well
    bool screen_ = false;  // the draw is a screen blend, see Pipeline
    uint32_t guest_w_ = 0;
    uint32_t guest_h_ = 0;
    View views_[gpu::kMaxViews];
    gpu::Picture* glow_[2] = {};
};

}  // namespace port
