// The port's additions to the renderer, all in the one object it takes: shadow maps of another size, soft shadows,
// ambient occlusion, HDR rendering. With every row at its default the draws and shaders are the console path's own.
#include <memory>
#include <string>

#include "common/ambient_occlusion.h"
#include "common/hdr.h"
#include "common/port.h"
#include "common/shadows.h"
#include "gpu/render_hooks.h"
#include "gpu/texture.h"

namespace {

enum : uint32_t { kHdrShader = 1, kSoftShader = 2 };  // PixelVariant, bits

bool ReadsDepth(const gpu::State& s) {
    for (int i = 0; i < 4; i++) {
        gpu::TextureDesc d;
        if (gpu::DescribeStage(s, i, d) && gpu::Format(d.format).depth) return true;
    }
    return false;
}

class Shaders final : public gpu::ShaderHooks {
public:
    explicit Shaders(const port::Hdr& hdr) : hdr_(hdr) {}
    uint32_t PixelVariant(const gpu::State& s) const override {
        return (hdr_.Variant() ? kHdrShader : 0) | (port::shadow_filter && ReadsDepth(s) ? kSoftShader : 0);
    }
    std::string Pixel(std::string hlsl, uint32_t variant) const override {
        if (variant & kHdrShader) hlsl = port::Hdr::Pixel(std::move(hlsl));
        if (variant & kSoftShader) hlsl = port::SoftShadows(std::move(hlsl));
        return hlsl;
    }
    std::string Fetched(const gpu::TexInfo& t, int stage) const override { return port::Hdr::Fetched(t, stage); }

private:
    const port::Hdr& hdr_;
};

class Hooks final : public gpu::RenderHooks {
public:
    const gpu::ShaderHooks* Shaders() const override { return &shaders_; }
    bool Settings() override {
        const uint32_t size = port::Times(port::shadow_resolution, true);
        const bool shadows = size != shadow_size_;
        shadow_size_ = size;
        return hdr_.Settings() || shadows;
    }
    void Reset(gpu::RenderContext& ctx) override {
        occlusion_.Reset();
        hdr_.Reset(ctx);
    }
    // The colour beside a shadow map is never read. Bound with it at another size, it would cost the map its place.
    bool TargetKey(const gpu::Surface& s, bool depth, uint64_t&) override {
        return depth || !shadow_size_ || !port::IsShadowColour(s);
    }
    void MakeTarget(const gpu::Surface& s, bool depth, uint32_t gw, uint32_t gh, float& scale, uint32_t&,
                    DXGI_FORMAT& fmt) override {
        if (depth && shadow_size_ && port::IsShadowDepth(s, gw, gh)) scale = float(shadow_size_);
        hdr_.MakeTarget(s, depth, gw, gh, fmt);
    }
    bool Bound(gpu::RenderContext& ctx, const gpu::State& s, gpu::TargetBase* rt, gpu::TargetBase* ds, bool pre) override {
        return hdr_.Bound(ctx, s, rt, ds, pre);
    }
    void Sampled(const gpu::TextureDesc& d, const gpu::TargetBase* t, uint8_t, gpu::TexInfo& info) override {
        hdr_.Sampled(d, t, info);
    }
    void Pipeline(const gpu::State&, gpu::PsoKey& k, uint32_t&) override { hdr_.Pipeline(k); }
    void BlendFactor(float (&color)[4]) override { hdr_.BlendFactor(color); }
    void Constants(float (*)[4], gpu::DrawConstants& c, const gpu::TargetBase* rt, uint32_t src_blend) override {
        hdr_.Constants(c, rt, src_blend);
    }
    void Resolve(gpu::RenderContext& ctx, gpu::TargetBase& t) override { hdr_.Resolve(ctx, t); }
    void Command(gpu::RenderContext& ctx, const gpu::State& s, uint32_t id, const float* p, uint32_t n) override {
        if (id == port::kOcclusionCommand) occlusion_.Run(ctx, s, p, n);
        if (id == port::kVisionCommand && n == 1) hdr_.Vision(p[0] != 0);
    }

private:
    uint32_t shadow_size_ = 0;  // as latched for the targets there are
    port::Hdr hdr_;
    port::OcclusionPass occlusion_;
    ::Shaders shaders_{hdr_};
};

}  // namespace

void port::InstallRenderHooks() { gpu::SetRenderHooks(std::make_unique<Hooks>()); }
