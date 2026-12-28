#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct BloomPrefilterUBO
{
    float4 uTexel;
    float4 uParams;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vUv [[user(locn0)]];
};

static inline __attribute__((always_inline))
float3 safeSample(thread const float2& uv, texture2d<float> uSource, sampler uSourceSmplr, constant BloomPrefilterUBO& _23)
{
    return fast::min(uSource.sample(uSourceSmplr, fast::clamp(uv, _23.uTexel.xy * 0.5, float2(1.0) - (_23.uTexel.xy * 0.5))).xyz, float3(10.0));
}

fragment main0_out main0(main0_in in [[stage_in]], constant BloomPrefilterUBO& _23 [[buffer(0)]], texture2d<float> uSource [[texture(0)]], sampler uSourceSmplr [[sampler(0)]])
{
    main0_out out = {};
    float2 param = in.vUv;
    float2 param_1 = in.vUv + (float2(-1.0) * _23.uTexel.xy);
    float2 param_2 = in.vUv + (float2(1.0, -1.0) * _23.uTexel.xy);
    float2 param_3 = in.vUv + (float2(-1.0, 1.0) * _23.uTexel.xy);
    float2 param_4 = in.vUv + (float2(1.0) * _23.uTexel.xy);
    float3 c = (safeSample(param, uSource, uSourceSmplr, _23) * 0.5) + ((((safeSample(param_1, uSource, uSourceSmplr, _23) + safeSample(param_2, uSource, uSourceSmplr, _23)) + safeSample(param_3, uSource, uSourceSmplr, _23)) + safeSample(param_4, uSource, uSourceSmplr, _23)) * 0.125);
    float br = fast::max(fast::max(c.x, c.y), c.z);
    float threshold = _23.uParams.x;
    float knee = _23.uParams.y;
    float soft = fast::clamp((br - threshold) + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / ((4.0 * knee) + 9.9999997473787516355514526367188e-05);
    float contrib = fast::max(soft, br - threshold) / fast::max(br, 9.9999997473787516355514526367188e-05);
    out.outColor = float4(c * fast::max(contrib, 0.0), 1.0);
    return out;
}

