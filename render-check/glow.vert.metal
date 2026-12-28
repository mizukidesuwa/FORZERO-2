#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

template<typename T, uint Num>
struct spvUnsafeArray
{
    T elements[Num ? Num : 1];
    
    thread T& operator [] (size_t pos) thread
    {
        return elements[pos];
    }
    constexpr const thread T& operator [] (size_t pos) const thread
    {
        return elements[pos];
    }
    
    device T& operator [] (size_t pos) device
    {
        return elements[pos];
    }
    constexpr const device T& operator [] (size_t pos) const device
    {
        return elements[pos];
    }
    
    constexpr const constant T& operator [] (size_t pos) const constant
    {
        return elements[pos];
    }
    
    threadgroup T& operator [] (size_t pos) threadgroup
    {
        return elements[pos];
    }
    constexpr const threadgroup T& operator [] (size_t pos) const threadgroup
    {
        return elements[pos];
    }
};

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct GlowUBO
{
    float4x4 uVp;
    float4 uEye;
    float4 uRight;
    float4 uUp;
    float4 uLightSite[6];
    float4 uLightRgb[6];
    float4 uLightLens[6];
};

constant spvUnsafeArray<float2, 6> _86 = spvUnsafeArray<float2, 6>({ float2(-1.0), float2(1.0, -1.0), float2(1.0), float2(-1.0), float2(1.0), float2(-1.0, 1.0) });

struct main0_out
{
    float2 vCorner [[user(locn0)]];
    float3 vRadiance [[user(locn1)]];
    float4 gl_Position [[position]];
};

vertex main0_out main0(constant GlowUBO& _25 [[buffer(0)]], uint gl_InstanceIndex [[instance_id]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    int slot = int(gl_InstanceIndex);
    float3 center = _25.uLightSite[slot].xyz;
    float4 lens = _25.uLightLens[slot];
    float3 toEye = _25.uEye.xyz - center;
    float distanceToEye = fast::max(length(toEye), 0.00999999977648258209228515625);
    toEye /= float3(distanceToEye);
    float _64;
    if (dot(lens.xyz, lens.xyz) > 0.0)
    {
        _64 = smoothstep(-0.0500000007450580596923828125, 0.550000011920928955078125, dot(toEye, lens.xyz));
    }
    else
    {
        _64 = 1.0;
    }
    float facing = _64;
    out.vCorner = _86[spvSMod(int(gl_VertexIndex), 6)];
    float radius = lens.w + fast::min(distanceToEye * 0.001599999959580600261688232421875, 0.054999999701976776123046875);
    float3 point = (center + (toEye * lens.w)) + (((_25.uRight.xyz * out.vCorner.x) + (_25.uUp.xyz * out.vCorner.y)) * radius);
    out.gl_Position = _25.uVp * float4(point, 1.0);
    out.vRadiance = (_25.uLightRgb[slot].xyz * facing) * (1.0 - smoothstep(32.0, 75.0, distanceToEye));
    return out;
}

