#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct PuddleVertUBO
{
    float4x4 uVp;
};

struct main0_out
{
    float3 vWorld [[user(locn0)]];
    float3 vNormal [[user(locn1)]];
    float3 vColor [[user(locn2)]];
    float2 vUv [[user(locn3)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    float3 aNorm [[attribute(1)]];
    float3 aCol [[attribute(2)]];
    float2 aUv [[attribute(3)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant PuddleVertUBO& _37 [[buffer(0)]])
{
    main0_out out = {};
    out.vWorld = in.aPos;
    out.vNormal = in.aNorm;
    out.vColor = in.aCol;
    out.vUv = in.aUv;
    out.gl_Position = _37.uVp * float4(in.aPos, 1.0);
    return out;
}

