#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float vAcross [[user(locn0)]];
    float vStrength [[user(locn1)]];
    float vWet [[user(locn2)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    float edge = 1.0 - smoothstep(0.430000007152557373046875, 1.0, abs(in.vAcross));
    float3 color = mix(float3(0.04500000178813934326171875, 0.032999999821186065673828125, 0.0240000002086162567138671875), float3(0.05900000035762786865234375, 0.070000000298023223876953125, 0.07500000298023223876953125), float3(in.vWet));
    out.outColor = float4(color, edge * in.vStrength);
    return out;
}

