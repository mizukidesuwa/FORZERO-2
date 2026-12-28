#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 vColor [[user(locn0)]];
    float2 texcoord [[user(locn1)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float2 inPosNdc [[attribute(0)]];
    float4 inColor [[attribute(1)]];
    float2 uv [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    out.gl_Position = float4(in.inPosNdc, 0.0, 1.0);
    out.vColor = in.inColor;
    out.texcoord = in.uv;
    return out;
}

