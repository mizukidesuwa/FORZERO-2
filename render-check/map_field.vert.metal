#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct FieldUBO
{
    float4 uDomain;
};

struct MapAttributes
{
    float2 attributes[1];
};

struct main0_out
{
    float4 vValue [[user(locn0)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    uint aEntry [[attribute(1)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant FieldUBO& _18 [[buffer(0)]], const device MapAttributes& _80 [[buffer(1)]])
{
    main0_out out = {};
    float3 worldPos = in.aPos;
    float3 p = worldPos - _18.uDomain.xyz;
    float height = fast::clamp((p.y / 128.0) + 0.5, 0.008000000379979610443115234375, 0.99800002574920654296875);
    out.gl_Position = float4((p.x * _18.uDomain.w) * 2.0, ((-p.z) * _18.uDomain.w) * 2.0, 1.0 - height, 1.0);
    uint offset = (in.aEntry / 20480u) * 3u;
    float3 aCol = float3(((device float*)&_80.attributes[offset + 1u])[1u], _80.attributes[offset + 2u]);
    out.vValue = float4(aCol, height);
    return out;
}

