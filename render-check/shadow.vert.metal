#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct ShadowUBO
{
    float4x4 uLightVp;
    float4x4 uModel;
    float4 uTyre;
};

struct main0_out
{
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
};

static inline __attribute__((always_inline))
float3 tyreContact(thread float3& p, thread const float4& tyre)
{
    if (tyre.w > 0.0)
    {
        float height = dot(p.xy, tyre.xy) + tyre.z;
        float lift = fast::max(tyre.w - height, 0.0);
        float3 _47 = p;
        float2 _49 = _47.xy + (tyre.xy * lift);
        p.x = _49.x;
        p.y = _49.y;
        p.z *= (1.0 + ((0.1599999964237213134765625 * (1.0 - smoothstep(0.0, 0.0350000001490116119384765625, height))) * fast::min(tyre.w / 0.01200000010430812835693359375, 1.0)));
    }
    return p;
}

vertex main0_out main0(main0_in in [[stage_in]], constant ShadowUBO& _86 [[buffer(0)]])
{
    main0_out out = {};
    float3 param = in.aPos;
    float4 param_1 = _86.uTyre;
    float3 _103 = tyreContact(param, param_1);
    out.gl_Position = (_86.uLightVp * _86.uModel) * float4(_103, 1.0);
    return out;
}

