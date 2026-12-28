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

// Implementation of the GLSL mod() function, which is slightly different than Metal fmod()
template<typename Tx, typename Ty>
inline Tx mod(Tx x, Ty y)
{
    return x - y * floor(x / y);
}

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct MoteUBO
{
    float4x4 uVp;
    float4 uEyeTime;
    float4 uRight;
    float4 uUp;
};

constant spvUnsafeArray<float2, 6> _189 = spvUnsafeArray<float2, 6>({ float2(-1.0), float2(1.0, -1.0), float2(1.0), float2(-1.0), float2(1.0), float2(-1.0, 1.0) });

struct main0_out
{
    float2 vCorner [[user(locn0)]];
    float vAlpha [[user(locn1)]];
    float vWarm [[user(locn2)]];
    float4 gl_Position [[position]];
};

static inline __attribute__((always_inline))
float hash1(thread const float& n)
{
    return fract(sin(n) * 43758.546875);
}

vertex main0_out main0(constant MoteUBO& _35 [[buffer(0)]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    int id = int(gl_VertexIndex) / 6;
    float fi = float(id);
    float t = _35.uEyeTime.w;
    float3 eye = _35.uEyeTime.xyz;
    float3 span = float3(32.0, 7.5, 32.0);
    float param = fi * 1.37000000476837158203125;
    float param_1 = fi * 3.190000057220458984375;
    float param_2 = fi * 5.71000003814697265625;
    float3 seed = float3(hash1(param), hash1(param_1), hash1(param_2));
    float3 drift = float3(t * (0.550000011920928955078125 + (seed.x * 0.3499999940395355224609375)), (sin((t * 0.89999997615814208984375) + fi) * 0.3499999940395355224609375) + (t * 0.119999997317790985107421875), t * (0.37999999523162841796875 + (seed.z * 0.25)));
    float3 local = mod((seed * span) + drift, span);
    float3 center = float3((eye.x + mod(local.x - (span.x * 0.5), span.x)) - (span.x * 0.5), fast::max(0.25, (eye.y - 2.2000000476837158203125) + local.y), (eye.z + mod(local.z - (span.z * 0.5), span.z)) - (span.z * 0.5));
    float dist = length(center - eye);
    out.vAlpha = ((1.0 - smoothstep(14.0, 22.0, dist)) * smoothstep(2.0, 5.0, dist)) * 0.4199999868869781494140625;
    float param_3 = fi * 7.13000011444091796875;
    out.vWarm = hash1(param_3);
    out.vCorner = _189[spvSMod(int(gl_VertexIndex), 6)];
    float pointPx = fast::clamp(18.0 / fast::max(dist, 2.0), 1.5, 4.19999980926513671875);
    float halfSize = (pointPx * dist) * fast::max(_35.uRight.w, 9.9999997473787516355514526367188e-06);
    float3 pos = center + (((_35.uRight.xyz * out.vCorner.x) + (_35.uUp.xyz * out.vCorner.y)) * halfSize);
    out.gl_Position = _35.uVp * float4(pos, 1.0);
    return out;
}

