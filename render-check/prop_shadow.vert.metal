#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct ShadowUBO
{
    float4x4 uLightVp;
    float4 uWind;
};

struct main0_out
{
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    float4 aPropPos [[attribute(4)]];
    float4 aPropMeta [[attribute(5)]];
};

static inline __attribute__((always_inline))
float2 crownBend(thread const float3& pos, thread const float& scale, thread const float4& meta, thread const float2& wind)
{
    bool _27 = meta.w != 3.0;
    bool _36;
    if (!_27)
    {
        _36 = meta.y == 0.0;
    }
    else
    {
        _36 = _27;
    }
    if (_36)
    {
        return float2(0.0);
    }
    float weight = smoothstep(2.400000095367431640625, 11.80000019073486328125, pos.y);
    float2 push = fast::clamp(wind, float2(-10.0), float2(10.0)) * 0.0040000001899898052215576171875;
    return (float2(0.054999999701976776123046875, 0.0280000008642673492431640625) + push) * ((weight * meta.y) * scale);
}

vertex main0_out main0(main0_in in [[stage_in]], constant ShadowUBO& _119 [[buffer(0)]])
{
    main0_out out = {};
    float c = cos(in.aPropMeta.x);
    float s = sin(in.aPropMeta.x);
    float3 localPos = in.aPos * in.aPropPos.w;
    float3 pos = in.aPropPos.xyz + float3((localPos.x * c) - (localPos.z * s), localPos.y, (localPos.x * s) + (localPos.z * c));
    float3 param = in.aPos;
    float param_1 = in.aPropPos.w;
    float4 param_2 = in.aPropMeta;
    float2 param_3 = _119.uWind.xy;
    float3 _135 = pos;
    float2 _137 = _135.xz + crownBend(param, param_1, param_2, param_3);
    pos.x = _137.x;
    pos.z = _137.y;
    out.gl_Position = _119.uLightVp * float4(pos, 1.0);
    return out;
}

