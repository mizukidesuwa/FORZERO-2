#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct WakeUBO
{
    float4x4 uVp;
};

struct main0_out
{
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant WakeUBO& _19 [[buffer(0)]])
{
    main0_out out = {};
    out.gl_Position = _19.uVp * float4(in.aPos, 1.0);
    return out;
}

