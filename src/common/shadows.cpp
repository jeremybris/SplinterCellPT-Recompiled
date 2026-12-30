// Shadow filter SOFT: 16 compares over a disc in place of the console's four neighbours. The size is in the console's
// texels, so shadows are as soft at any shadow resolution.
#include "common/shadows.h"

#include "core/log.h"
#include "gpu/shaders.h"

uint32_t port::Times(uint32_t setting, bool zero) {
    if (zero && !setting) return 0;
    return setting >= 8 ? 8 : setting >= 4 ? 4 : setting >= 2 ? 2 : 1;
}

std::string port::SoftShadows(std::string hlsl) {
    const size_t from = hlsl.find("    return t.SampleCmpLevelZero("), to = from == hlsl.npos ? from : hlsl.find('\n', from);
    if (to == hlsl.npos) {
        LOGW("shadows: a shader's shadow function is not as expected, it keeps the console's filter");
        return hlsl;
    }
    const std::string ref = gpu::g_reversed_depth ? "1 - clamp(z, 0, mx) / mx" : "clamp(z, 0, mx) / mx";
    hlsl.replace(from, to - from, R"(    float r = )" + ref + R"(;
    float turn = 6.2831853 * frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))), sum = 0;
    [unroll] for (int i = 0; i < 16; i++) {
        float a = turn + i * 2.3999632;
        sum += t.SampleCmpLevelZero(s, uv + sqrt((i + 0.5) / 16) * 1.75 * float2(cos(a), sin(a)) / size, r);
    }
    return (sum / 16).xxxx;)");
    return hlsl;
}
