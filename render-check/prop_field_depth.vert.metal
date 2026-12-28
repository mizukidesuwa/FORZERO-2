#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct FieldUBO
{
    float4 uDomain;
};

struct main0_out
{
    float4 vValue [[user(locn0)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    float3 aCol [[attribute(2)]];
    float4 aPropPos [[attribute(4)]];
    float4 aPropMeta [[attribute(5)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant FieldUBO& _64 [[buffer(0)]])
{
    main0_out out = {};
    float c = cos(in.aPropMeta.x);
    float s = sin(in.aPropMeta.x);
    float3 localPos = in.aPos * in.aPropPos.w;
    float3 worldPos = in.aPropPos.xyz + float3((localPos.x * c) - (localPos.z * s), localPos.y, (localPos.x * s) + (localPos.z * c));
    float3 p = worldPos - _64.uDomain.xyz;
    float height = fast::clamp((p.y / 128.0) + 0.5, 0.008000000379979610443115234375, 0.99800002574920654296875);
    out.gl_Position = float4((p.x * _64.uDomain.w) * 2.0, ((-p.z) * _64.uDomain.w) * 2.0, 1.0 - height, 1.0);
    out.vValue = float4(in.aCol, height);
    return out;
}

