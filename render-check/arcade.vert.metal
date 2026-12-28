#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct Camera
{
    float4x4 vp;
};

struct main0_out
{
    float3 normal [[user(locn0)]];
    float3 base [[user(locn1)]];
    float3 world [[user(locn2)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 position [[attribute(0)]];
    float3 n [[attribute(1)]];
    float3 color [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant Camera& _32 [[buffer(0)]])
{
    main0_out out = {};
    out.world = in.position;
    out.normal = fast::normalize(in.n);
    out.base = in.color;
    out.gl_Position = _32.vp * float4(out.world, 1.0);
    return out;
}

