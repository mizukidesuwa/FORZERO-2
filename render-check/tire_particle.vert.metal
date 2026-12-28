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

struct ParticleUBO
{
    float4x4 uVp;
    float4 uRight;
    float4 uUp;
    float4 uEye;
};

constant spvUnsafeArray<int, 6> _16 = spvUnsafeArray<int, 6>({ 0, 1, 2, 1, 3, 2 });

struct main0_out
{
    float2 vCorner [[user(locn0)]];
    float vFade [[user(locn1)]];
    float vKind [[user(locn2)]];
    float vSeed [[user(locn3)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float4 aPosition [[attribute(0)]];
    float4 aVelocity [[attribute(1)]];
    float4 aStyle [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant ParticleUBO& _79 [[buffer(0)]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    int cid = _16[spvSMod(int(gl_VertexIndex), 6)];
    float t = in.aPosition.w / fast::max(in.aVelocity.w, 0.001000000047497451305389404296875);
    out.vCorner = (float2(float(cid & 1), float(cid >> 1)) * 2.0) - float2(1.0);
    out.vKind = in.aStyle.x;
    out.vSeed = in.aStyle.w;
    out.vFade = (1.0 - smoothstep(0.4199999868869781494140625, 1.0, t)) * (1.0 - smoothstep(18.0, 38.0, distance(in.aPosition.xyz, _79.uEye.xyz)));
    if (t >= 1.0)
    {
        out.gl_Position = float4(2.0, 2.0, 2.0, 1.0);
        return out;
    }
    float dust = 1.0 - step(1.5, out.vKind);
    float mist = step(1.5, out.vKind) * (1.0 - step(2.5, out.vKind));
    float drop = step(3.5, out.vKind);
    float r = in.aStyle.z * (1.0 + (t * ((dust * 1.4500000476837158203125) + (mist * 0.550000011920928955078125))));
    out.vFade *= (1.0 - ((mist + drop) * (0.62000000476837158203125 + (0.37999999523162841796875 * smoothstep(0.14000000059604644775390625, 0.579999983310699462890625, t)))));
    r *= (1.0 - (0.23000000417232513427734375 * mist));
    float height = r * (1.0 + (drop * 0.25));
    float3 world = (in.aPosition.xyz + (_79.uRight.xyz * (out.vCorner.x * r))) + (_79.uUp.xyz * (out.vCorner.y * height));
    out.gl_Position = _79.uVp * float4(world, 1.0);
    return out;
}

