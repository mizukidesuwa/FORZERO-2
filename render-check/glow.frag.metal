#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vCorner [[user(locn0)]];
    float3 vRadiance [[user(locn1)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    float d = dot(in.vCorner, in.vCorner);
    float edge = 1.0 - smoothstep(0.0, 1.0, d);
    float lens = edge * (0.2800000011920928955078125 + (0.7200000286102294921875 * (1.0 - smoothstep(0.0500000007450580596923828125, 0.300000011920928955078125, d))));
    out.outColor = float4(in.vRadiance, lens);
    return out;
}

