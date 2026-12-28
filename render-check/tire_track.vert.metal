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

struct TrackUBO
{
    float4x4 uVp;
    float4 uEyeClock;
};

constant spvUnsafeArray<int, 6> _16 = spvUnsafeArray<int, 6>({ 0, 1, 2, 1, 3, 2 });

struct main0_out
{
    float vAcross [[user(locn0)]];
    float vStrength [[user(locn1)]];
    float vWet [[user(locn2)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float4 aStart [[attribute(0)]];
    float4 aEnd [[attribute(1)]];
    float4 aStyle [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant TrackUBO& _100 [[buffer(0)]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    int cid = _16[spvSMod(int(gl_VertexIndex), 6)];
    float along = float(cid >> 1);
    out.vAcross = (float(cid & 1) * 2.0) - 1.0;
    float3 p = mix(in.aStart.xyz, in.aEnd.xyz, float3(along));
    float2 delta = in.aEnd.xz - in.aStart.xz;
    float dlen = fast::max(length(delta), 9.9999997473787516355514526367188e-05);
    float2 side = float2(-delta.y, delta.x) / float2(dlen);
    float3 _88 = p;
    float2 _90 = _88.xz + (side * (out.vAcross * in.aStyle.x));
    p.x = _90.x;
    p.z = _90.y;
    float age = _100.uEyeClock.w - in.aStart.w;
    float fade = 1.0 - smoothstep(2.7999999523162841796875, 7.0, age);
    out.vStrength = (fade * in.aEnd.w) * (1.0 - smoothstep(22.0, 45.0, length(p - _100.uEyeClock.xyz)));
    out.vWet = in.aStyle.y;
    float4 _143;
    if (fade > 0.0)
    {
        _143 = _100.uVp * float4(p, 1.0);
    }
    else
    {
        _143 = float4(2.0, 2.0, 2.0, 1.0);
    }
    out.gl_Position = _143;
    return out;
}

