// HDR rendering and tone mapping, the shader model row's 3.0. The design and the exposure, bloom and blur passes are
// SCDA-XBERecomp's (TGP482, Joshhhuaaa, MIT: src/gpu/pass_hlsl.h, src/gpu/d3d12.cpp). The strengths are this port's: the
// game lives by its darkness and adds a glow of its own.
#include "common/hdr.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "common/port.h"
#include "gpu/backend_common.h"
#include "core/log.h"
#include "xdk/d3d8.h"

namespace {

// Colour is held divided by this, so lights add up past white. Not a float format: there added alpha would pass 1 as well.
constexpr float kRange = 8;
constexpr DXGI_FORMAT kHdrFormat = DXGI_FORMAT_R16G16B16A16_UNORM;

constexpr uint8_t kReadsHdr = 1;  // TexInfo::flags: the stage reads a target that holds its colour divided

constexpr uint32_t kBlendZero = 0;
constexpr uint32_t kBlendDestColor = 0x306;

constexpr uint32_t kGlowShrink = 4;      // the glow's size to the console's picture, whatever the render resolution
constexpr float kGlowStrength = 0.25f;
constexpr float kAdaptationTime = 0.75f;  // seconds

constexpr const char* kPostHlsl = R"(
cbuffer P : register(b1) { float4 p0; float4 p1; float4 p2; };
Texture2D src : register(t0);
Texture2D other : register(t1);
Texture2D expo : register(t2);
SamplerState ls : register(s0);
struct O { float4 p : SV_Position; float2 uv : TEXCOORD0; };
O vs(uint id : SV_VertexID) {
    O o;
    float2 t = float2((id << 1) & 2, id & 2);
    o.p = float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = t;
    return o;
}
// p0.x: into the range or out of it
float4 scaled(O i) : SV_Target {
    float4 s = src.Load(int3(i.p.xy, 0));
    return float4(saturate(s.rgb * p0.x), s.a);
}
// p0: range, taps each way; p1: a pixel of this small picture. What passes white, in alpha how lit the place is
float4 bright(O i) : SV_Target {
    int n = (int)p0.y;
    float3 c = 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) c += src.SampleLevel(ls, i.uv + p1.xy * ((float2(x, y) + 0.5) / n - 0.5), 0).rgb;
    c *= p0.x / (n * n);
    float3 over = max(c - 1, 0);
    return float4(over / (1 + over), dot(min(c, 2), float3(0.3, 0.59, 0.11)));
}
// the eye's adaptation, from the last exposure in other. p0.x: how far it goes; p1: dark end, normal start, normal end,
// bright start; p2: the dark, normal and bright exposure
float4 adapt(O i) : SV_Target {
    float l = 0;
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 32; x++) l += src.SampleLevel(ls, (float2(x, y) + 0.5) / float2(32, 24), 0).a;
    l /= 32 * 24;
    float e = l < p1.z ? lerp(p2.x, p2.y, saturate((l - p1.x) / (p1.y - p1.x)))
                       : lerp(p2.y, p2.z, saturate((l - p1.z) / (p1.w - p1.z)));
    return lerp(other.Load(int3(0, 0, 0)).r, e, p0.x);
}
// p1: step; 9 gaussian taps in 5 bilinear reads
float4 blur(O i) : SV_Target {
    float3 c = src.SampleLevel(ls, i.uv, 0).rgb * 0.227027;
    c += (src.SampleLevel(ls, i.uv + p1.xy * 1.384615, 0).rgb + src.SampleLevel(ls, i.uv - p1.xy * 1.384615, 0).rgb) * 0.316216;
    c += (src.SampleLevel(ls, i.uv + p1.xy * 3.230769, 0).rgb + src.SampleLevel(ls, i.uv - p1.xy * 3.230769, 0).rgb) * 0.070270;
    return float4(c, 1);
}
// as it is up to the knee, then ever slower towards white
static const float kKnee = 0.85;
float3 shoulder(float3 c) { return lerp(c, 1 - (1 - kKnee) * exp((kKnee - c) / (1 - kKnee)), step(kKnee, c)); }
// p0: range, glow strength. Half way between clipping each channel, which bleaches lights, and keeping their hue
float4 tone(O i) : SV_Target {
    float4 s = src.Load(int3(i.p.xy, 0));
    float3 c = (s.rgb * p0.x + other.SampleLevel(ls, i.uv, 0).rgb * p0.y) * expo.Load(int3(0, 0, 0)).r;
    float most = max(max(c.r, c.g), max(c.b, 1e-4));
    return float4(saturate(lerp(shoulder(c), c * (shoulder(most.xxx) / most), 0.5)), s.a);
}
)";

struct PassConstants {
    float p0[4] = {};
    float p1[4] = {};
    float p2[4] = {};
};

// dark views are lifted a little, glaring ones held back a little
constexpr float kLevels[4] = {0.05f, 0.2f, 0.6f, 1.2f};
constexpr float kExposures[3] = {1.1f, 1.0f, 0.9f};

gpu::PassInfo Pass(const char* ps, const PassConstants& c) {
    gpu::PassInfo p;
    p.hlsl = kPostHlsl;
    p.ps = ps;
    p.constants = &c;
    p.bytes = sizeof(c);
    return p;
}

// a target's colour times mul, its alpha kept
bool Scale(gpu::RenderContext& ctx, gpu::TargetBase& t, float mul) {
    const PassConstants c{.p0 = {mul}};
    gpu::PassInfo p = Pass("scaled", c);
    p.in[0] = ctx.CopyTarget(t);
    return p.in[0] && ctx.RunPass(p, t);
}

bool Made(gpu::RenderContext& ctx, gpu::Picture*& p, uint32_t w, uint32_t h, DXGI_FORMAT fmt) {
    if (!p) p = ctx.MakePicture(w, h, fmt);
    return p;
}

}  // namespace

void port::SpecialVision(bool on) {
    if (shader_model < 3) return;
    const float v = on;
    d3d::Post(kVisionCommand, &v, 1);
}

bool port::Hdr::Settings() {
    const bool was = std::exchange(on_, shader_model >= 3);
    return was != on_;
}

void port::Hdr::Reset(gpu::RenderContext& ctx) {
    ctx.GuestSize(guest_w_, guest_h_);
    for (View& v : views_) {
        const bool special = v.special;  // the game says so once a frame
        v = {};
        v.special = special;
    }
    glow_[0] = glow_[1] = nullptr;
    scaled_ = false;
}

void port::Hdr::MakeTarget(const gpu::Surface&, bool depth, uint32_t gw, uint32_t gh, DXGI_FORMAT& fmt) {
    if (on_ && !depth && gw == guest_w_ && gh == guest_h_) fmt = kHdrFormat;
}

// A frame's first solid draw into a screen sized target opens the scene. Menus and films blend, or test no depth.
bool port::Hdr::Enter(gpu::RenderContext& ctx, const gpu::State& s, gpu::TargetBase& rt, View& v) {
    if (rt.fmt != kHdrFormat || v.entered == gpu::g_title_frames) return false;
    if (!s.rs[gpu::kRsZEnable] || !s.simple[gpu::kMZWriteEnable >> 2] || s.simple[gpu::kMBlendEnable >> 2]) return false;
    const bool draws = rt.range == 1;  // otherwise it was left open by a frame that never came to its end
    if (draws) {
        if (!Scale(ctx, rt, 1 / kRange)) return false;
        rt.range = kRange;
    }
    v.scene = rt.data;
    v.entered = gpu::g_title_frames;
    v.open = true;
    return draws;
}

// The first draw without a depth surface that reads the scene ends it: the game's glow, or a special view. Shadow maps
// are drawn without one in mid-scene but don't read it, and Versus' glass reads it with one (Sampled).
bool port::Hdr::Leave(gpu::RenderContext& ctx, const gpu::State& s, const gpu::TargetBase* rt, View& v) {
    int reads = 0;
    gpu::Surface scene;
    for (int i = 0; i < 4; i++) {
        gpu::TextureDesc d;
        if (!gpu::DescribeStage(s, i, d) || d.data != v.scene) continue;
        reads++;
        scene.header = s.textures[size_t(i)];
        scene.data = d.data;
    }
    if (!reads) return false;
    v.open = false;
    gpu::TargetBase* t = ctx.FindTarget(scene, false);
    if (!t || t->range == 1) return false;
    // thermal views read it four times over and scopes copy it at its own size: their colours carry a meaning
    const bool plain = v.special || reads > 1 || !rt || rt->gw == t->gw;
    if (plain) {
        Resolve(ctx, *t);
    } else {
        ctx.Capture(*t, "hdr", kRange);
        if (!Tone(ctx, *t, v) && Scale(ctx, *t, kRange)) t->range = 1;
    }
    return true;
}

bool port::Hdr::Bound(gpu::RenderContext& ctx, const gpu::State& s, gpu::TargetBase* rt, gpu::TargetBase* ds, bool pre) {
    bool used = false;
    if (on_) {
        View& v = views_[gpu::g_view];
        if (v.open && !ds) used = Leave(ctx, s, rt, v);
        else if (rt && ds && !pre) used = Enter(ctx, s, *rt, v);
    }
    scaled_ = rt && rt->range != 1;
    return used;
}

void port::Hdr::Sampled(const gpu::TextureDesc&, const gpu::TargetBase* t, gpu::TexInfo& info) {
    if (t && !t->depth && t->range != 1) info.flags |= kReadsHdr;
}

// One plus one less the source is a screen blend: the target is weighed by the source, which must not be divided for it.
// The blend's constant colour divides the part that is added instead.
void port::Hdr::Pipeline(gpu::PsoKey& k) {
    constexpr uint32_t kOne = 1, kInvSrcColor = 0x301, kConstantColor = 0x8001, kMin = 0x8007, kMax = 0x8008;
    screen_ = scaled_ && k.blend && k.src == kOne && k.dst == kInvSrcColor && k.op != kMin && k.op != kMax;
    if (screen_) k.src = kConstantColor;
}

void port::Hdr::BlendFactor(float (&color)[4]) const {
    if (!screen_) return;
    color[0] = color[1] = color[2] = 1 / kRange;
    color[3] = 1;
}

// a source weighed by the target's own colour has the division from there; one weighed by nothing only weighs the target
void port::Hdr::Constants(gpu::DrawConstants& c, const gpu::TargetBase* rt, uint32_t src_blend) {
    const bool divided = !screen_ && rt && rt->range != 1 && src_blend != kBlendZero && src_blend != kBlendDestColor;
    c.ext[0] = divided ? 1 / rt->range : 1;
}

// read, copied or shown before the scene came to its end, or a view to leave alone: clipped at white as the console does
void port::Hdr::Resolve(gpu::RenderContext& ctx, gpu::TargetBase& t) {
    View& v = views_[t.picture];
    if (v.scene == t.data) v.open = false;
    ctx.Capture(t, "hdr", kRange);
    if (Scale(ctx, t, kRange)) t.range = 1;
}

bool port::Hdr::Tone(gpu::RenderContext& ctx, gpu::TargetBase& t, View& v) {
    const uint32_t w = std::max(1u, t.gw / kGlowShrink);
    const uint32_t h = std::max(1u, t.gh / kGlowShrink);
    for (gpu::Picture*& p : glow_) {
        if (!Made(ctx, p, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    }
    for (gpu::Picture*& p : v.exposure) {
        if (!Made(ctx, p, 1, 1, DXGI_FORMAT_R16_FLOAT)) return false;
    }
    gpu::Picture* scene = ctx.CopyTarget(t);
    if (!scene) return false;

    // each tap takes in two texels each way
    const float taps = std::clamp(std::ceil(float(t.h) / float(h) / 2), 1.0f, 8.0f);
    const PassConstants bright{.p0 = {kRange, taps}, .p1 = {1 / float(w), 1 / float(h)}};
    gpu::PassInfo p = Pass("bright", bright);
    p.in[0] = scene;
    if (!ctx.RunPass(p, *glow_[0])) return false;

    // after a cut, a menu or a load the time that went by takes it all the way at once
    const auto now = std::chrono::steady_clock::now();
    const float passed = std::chrono::duration<float>(now - v.adapted).count();
    PassConstants adapt{.p0 = {std::min(passed / kAdaptationTime, 1.0f)}};
    std::copy(std::begin(kLevels), std::end(kLevels), adapt.p1);
    std::copy(std::begin(kExposures), std::end(kExposures), adapt.p2);
    p = Pass("adapt", adapt);
    p.in[0] = glow_[0];
    p.in[1] = v.exposure[0];
    if (!ctx.RunPass(p, *v.exposure[1])) return false;
    std::swap(v.exposure[0], v.exposure[1]);
    v.adapted = now;

    // round on the screen: the picture is stretched to the frame's shape
    const float down = 1 / float(h);
    const PassConstants across{.p1 = {down / FrameAspect(), 0}};
    p = Pass("blur", across);
    p.in[0] = glow_[0];
    if (!ctx.RunPass(p, *glow_[1])) return false;
    const PassConstants along{.p1 = {0, down}};
    p = Pass("blur", along);
    p.in[0] = glow_[1];
    if (!ctx.RunPass(p, *glow_[0])) return false;

    const PassConstants tone{.p0 = {kRange, kGlowStrength}};
    p = Pass("tone", tone);
    p.in[0] = scene;
    p.in[1] = glow_[0];
    p.in[2] = v.exposure[0];
    if (!ctx.RunPass(p, t)) return false;
    t.range = 1;
    return true;
}

std::string port::Hdr::Pixel(std::string hlsl) {
    constexpr const char* kEnd = "outc.rgb = saturate(outc.rgb);\nreturn outc;";
    const size_t at = hlsl.rfind(kEnd);
    if (at == hlsl.npos) {
        LOGW("hdr: a shader's end is not as expected, it draws too bright");
        return hlsl;
    }
    return hlsl.insert(hlsl.find(';', at), " * ext.x");
}

std::string port::Hdr::Fetched(const gpu::TexInfo& t, int stage) {
    if (!(t.flags & kReadsHdr)) return {};
    const std::string c = "t" + std::to_string(stage) + ".rgb";
    return c + " = saturate(" + c + " * " + std::to_string(int(kRange)) + ");\n";
}
