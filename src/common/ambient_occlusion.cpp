// Ambient occlusion on the player's view, between its opaque surfaces and its translucent ones. The shaders and the way in
// are SCDA-XBERecomp's (TGP482, Joshhhuaaa, MIT: src/gpu/pass_hlsl.h, src/game/ambient_occlusion.cpp); here the depth is
// stored reversed and the sky lies at its far end.
#include "common/ambient_occlusion.h"

#include <algorithm>

#include "common/port.h"
#include "xdk/d3d8.h"

namespace {

// an occlusion pass, then a blur across and one down that multiplies it into the colour
constexpr const char* kAoHlsl = R"(
cbuffer A : register(b1) { float4 proj; float4 zp; float4 vp; float4 opt; float4 fog; };
Texture2D<float> depth : register(t0);
float Raw(int2 p) { return depth.Load(int3(p, 0)); }
Texture2D<float2> ao : register(t1);
float4 vs(uint id : SV_VertexID) : SV_Position { return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1); }
// view space position of a pixel. proj: 1 / scale xy, centre xy; zp: z = x / (depth - y); vp: viewport in pixels
float3 View(float2 px) {
    int2 p = clamp(int2(px), int2(vp.xy), int2(vp.xy + vp.zw) - 1);
    float z = zp.x / (Raw(p) - zp.y);
    float2 ndc = (p + 0.5 - vp.xy) / vp.zw * float2(2, -2) + float2(-1, 1);
    return float3((ndc - proj.zw) * proj.xy * z, z);
}
static const float kDither[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
// normal from the nearer neighbour each way: no bend over depth edges
float3 Normal(float2 px, float3 c) {
    float3 l = View(px - float2(1, 0)), r = View(px + float2(1, 0));
    float3 u = View(px - float2(0, 1)), d = View(px + float2(0, 1));
    float3 dx = abs(r.z - c.z) < abs(c.z - l.z) ? r - c : c - l;
    float3 dy = abs(d.z - c.z) < abs(c.z - u.z) ? d - c : c - u;
    return normalize(cross(dx, dy));
}
// opt: world radius, most pixels it may span; out: occlusion, view z
float2 occlusion(float4 pos : SV_Position) : SV_Target {
    float3 c = View(pos.xy);
    float2 rad = opt.x * 0.5 * vp.zw / (proj.xy * c.z);
    float span = max(rad.x, rad.y);
    if (span < 1) return float2(1, c.z);
    float3 n = Normal(pos.xy, c);
    float k = min(1, opt.y / span), R = opt.x * k;
    int2 cell = int2(pos.xy) & 3;
    float turn = kDither[cell.y * 4 + cell.x] * (6.2831853 / 16), a = 0;
    for (int i = 0; i < 16; i++) {
        float f = (i + 0.5) / 16, t = i * 2.3999632 + turn;
        float3 v = (View(pos.xy + float2(cos(t), sin(t)) * rad * (k * f)) - c) / R;
        float vv = dot(v, v), w = max(1 - vv, 0);
        a += w * w * w * max((dot(v, n) - 0.05) / (vv + 0.01), 0);
    }
    return float2(max(1 - a * 0.25, 0), c.z);
}
static const float kHalfPi = 1.5707963;
// GTAO (Jimenez 2016) at XeGTAO's high preset: 3 slices, 3 steps a side, squared step spread, falloff over the outer
// 61.5% of the radius, power 2.2. Per slice the highest horizon each side, the visible arc between integrated against
// the normal projected into the slice
float2 gtao(float4 pos : SV_Position) : SV_Target {
    float3 c = View(pos.xy);
    float2 rad = opt.x * 0.5 * vp.zw / (proj.xy * c.z);
    float span = max(rad.x, rad.y);
    if (span < 1) return float2(1, c.z);
    float3 n = Normal(pos.xy, c);
    float3 v = normalize(-c);
    float k = min(1, opt.y / span), R = opt.x * k;
    int2 cell = int2(pos.xy) & 3;
    float slice_noise = kDither[cell.y * 4 + cell.x] / 16;
    float step_noise = kDither[cell.x * 4 + cell.y] / 16;
    float vis = 0;
    for (int s = 0; s < 3; s++) {
        float phi = (s + slice_noise) * (kHalfPi * 2 / 3);
        float3 dir = float3(cos(phi), sin(phi), 0);
        // in pixels; screen y runs down, view y up
        float2 omega = float2(dir.x, -dir.y) * rad * k;
        float3 ortho = dir - dot(dir, v) * v;
        float3 axis = normalize(cross(ortho, v));
        float3 pn = n - axis * dot(n, axis);
        float pn_len = max(length(pn), 1e-4);
        float cos_n = saturate(dot(pn, v) / pn_len);
        float an = sign(dot(ortho, pn)) * acos(cos_n);
        // x: the +omega side, y: the -omega side; lowest is flat along the slice's tangent
        float2 low = float2(cos(an + kHalfPi), cos(an - kHalfPi));
        float2 hc = low;
        for (int j = 0; j < 3; j++) {
            float f = (j + step_noise) / 3;
            // at least 1.3 pixels out, off the centre pixel
            float2 off = omega * (f * f + 1.3 / length(omega));
            float3 d0 = View(pos.xy + off) - c;
            float3 d1 = View(pos.xy - off) - c;
            float2 len = max(float2(length(d0), length(d1)), 1e-4);
            float2 w = saturate((R - len) / (R * 0.615));
            float2 sc = float2(dot(d0, v), dot(d1, v)) / len;
            hc = max(hc, lerp(low, sc, w));
        }
        float h0 = an + clamp(-acos(hc.y) - an, -kHalfPi, kHalfPi);
        float h1 = an + clamp(acos(hc.x) - an, -kHalfPi, kHalfPi);
        float sin_n = sin(an);
        float arc0 = (cos_n + 2 * h0 * sin_n - cos(2 * h0 - an)) / 4;
        float arc1 = (cos_n + 2 * h1 * sin_n - cos(2 * h1 - an)) / 4;
        vis += pn_len * (arc0 + arc1);
    }
    return float2(pow(saturate(vis / 3), 2.2), c.z);
}
// opt.zw: step; 5 taps average the 4 pixel dither, depth edges left out
float Smooth(float2 pos, out float z) {
    int2 p = int2(pos), lo = int2(vp.xy), hi = int2(vp.xy + vp.zw) - 1;
    z = ao.Load(int3(p, 0)).y;
    float sum = 0, n = 0;
    for (int i = -2; i <= 2; i++) {
        float2 s = ao.Load(int3(clamp(p + i * int2(opt.zw), lo, hi), 0));
        float w = (abs(i) == 2 ? 0.5 : 1) * saturate(2 - abs(s.y - z) / (z * 0.02));
        sum += s.x * w;
        n += w;
    }
    return sum / n;
}
float2 occlusion_blur(float4 pos : SV_Position) : SV_Target {
    float z, a = Smooth(pos.xy, z);
    return float2(a, z);
}
// fog: the game's, already blended over the scene, fades the occlusion out as it thickens
float4 occlusion_apply(float4 pos : SV_Position) : SV_Target {
    float z, a = Smooth(pos.xy, z);
    float fogged = fog.z * saturate(fog.x * z + fog.y);
    return float4(lerp(a, 1, fogged).xxx, 1);
}
)";

constexpr float kRadius = 80;        // of the search, in the game's units, about a metre
constexpr float kLargest = 0.15f;    // and on the screen, of the view's height
constexpr uint32_t kValues = 10;     // what Occlusion sends

}  // namespace

void port::Occlusion(const float* m, bool fog, float fog_start, float fog_end) {
    if (!ambient_occlusion || m[11] != 1 || m[15] != 0 || !m[0] || !m[5]) return;  // off, or not a perspective view
    const float slope = fog && fog_end > fog_start ? 1 / (fog_end - fog_start) : 0;
    const float p[kValues] = {1 / m[0], 1 / m[5], m[8], m[9], m[14], m[10], slope, -fog_start * slope,
                              slope ? 1.0f : 0.0f, ambient_occlusion >= 2 ? 1.0f : 0.0f};
    d3d::Post(kOcclusionCommand, p, kValues);
}

void port::OcclusionPass::Run(gpu::RenderContext& ctx, const gpu::State& s, const float* p, uint32_t n) {
    if (n != kValues) return;
    gpu::TargetBase* rt = ctx.FindTarget(s.rt, false);
    gpu::TargetBase* ds = ctx.FindTarget(s.zs, true);
    uint32_t gw, gh;
    ctx.GuestSize(gw, gh);
    if (!rt || !ds || rt->gw != gw || rt->gh != gh || rt->w != ds->w || rt->h != ds->h) return;
    const gpu::Viewport& v = s.viewport;
    const float range = v.max_z - v.min_z;
    if (v.w < gw || range <= 0) return;  // a picture within the picture; a letterboxed one is only lower

    const float scale = float(rt->w) / float(rt->gw);
    const auto clamped = [scale](uint32_t at, uint32_t most) { return std::min(int32_t(float(at) * scale), int32_t(most)); };
    const int32_t left = clamped(v.x, rt->w), top = clamped(v.y, rt->h);
    const int32_t right = clamped(v.x + v.w, rt->w), bottom = clamped(v.y + v.h, rt->h);
    if (right <= left || bottom <= top) return;

    for (gpu::Picture*& ao : ao_) {
        if (ao && ao->w == rt->w && ao->h == rt->h) continue;
        if (ao) ctx.ReleasePicture(ao);
        ao = ctx.MakePicture(rt->w, rt->h, DXGI_FORMAT_R16G16_FLOAT);
        if (!ao) return;
    }
    gpu::Picture* depth = ctx.ReadTarget(*ds);
    if (!depth) return;

    // the shader's constants: proj, zp, vp, opt, fog. A depth d is a view z of zp.x / (d - zp.y)
    const float height = float(bottom - top);
    float c[20] = {p[0], p[1], p[2], p[3], -p[4] * range, 1 - v.min_z - range * p[5], 0, 0,
                   float(left), float(top), float(right - left), height, kRadius, kLargest * height, 0, 0,
                   p[6], p[7], p[8], 0};
    float* const step = c + 14;
    gpu::PassInfo pass;
    pass.hlsl = kAoHlsl;
    pass.constants = c;
    pass.bytes = sizeof(c);
    pass.rect[0] = left, pass.rect[1] = top, pass.rect[2] = right, pass.rect[3] = bottom;
    pass.ps = p[9] != 0 ? "gtao" : "occlusion";
    pass.in[0] = depth;
    if (!ctx.RunPass(pass, *ao_[0])) return;
    pass.ps = "occlusion_blur";
    pass.in[0] = nullptr;
    pass.in[1] = ao_[0];
    step[0] = 1;
    if (!ctx.RunPass(pass, *ao_[1])) return;
    pass.ps = "occlusion_apply";
    pass.in[1] = ao_[1];
    step[0] = 0, step[1] = 1;
    pass.blend = gpu::PassBlend::Multiply;
    ctx.RunPass(pass, *rt);
}
