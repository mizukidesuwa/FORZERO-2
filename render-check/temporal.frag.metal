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

struct TemporalUBO
{
    float4x4 uPreviousVP;
    float4 uEye;
    float4 uRight;
    float4 uUp;
    float4 uForward;
    uint4 uMoving[5];
};

constant spvUnsafeArray<int2, 4> _459 = spvUnsafeArray<int2, 4>({ int2(1, 0), int2(0, 1), int2(-1, 0), int2(0, -1) });

struct main0_out
{
    float4 result [[color(0)]];
};

struct main0_in
{
    float2 vUv [[user(locn0)]];
};

static inline __attribute__((always_inline))
float sceneDistance(thread const float& depth, thread const float& nearZ, thread const float& farZ)
{
    return (nearZ * farZ) / (nearZ + (depth * (farZ - nearZ)));
}

fragment main0_out main0(main0_in in [[stage_in]], constant TemporalUBO& _81 [[buffer(0)]], texture2d<float> uCurrent [[texture(0)]], texture2d<float> uDepth [[texture(1)]], texture2d<float> uPrevious [[texture(2)]], sampler uCurrentSmplr [[sampler(0)]], sampler uDepthSmplr [[sampler(1)]], sampler uPreviousSmplr [[sampler(2)]])
{
    main0_out out = {};
    int2 size = int2(uCurrent.get_width(), uCurrent.get_height());
    int2 p = clamp(int2(in.vUv * float2(size)), int2(0), size - int2(1));
    float3 color = uCurrent.read(uint2(p), 0).xyz;
    float depth = uDepth.read(uint2(p), 0).x;
    bool probe = _81.uForward.w > 0.5;
    out.result = float4(select(color, float3(0.0), bool3(probe)), -2.0);
    int2 tile = clamp(int2(in.vUv * float2(32.0, 20.0)), int2(0), int2(31, 19));
    uint row = _81.uMoving[tile.y >> 2][tile.y & 3];
    if (depth <= 0.0)
    {
        return out;
    }
    if ((row & (1u << uint(tile.x))) != 0u)
    {
        out.result = float4(select(color, float3(0.0, 0.0, 1.0), bool3(probe)), -1.0);
        return out;
    }
    float n = _81.uRight.w;
    float f = _81.uUp.w;
    float param = depth;
    float param_1 = n;
    float param_2 = f;
    float z = sceneDistance(param, param_1, param_2);
    out.result.w = z;
    if (_81.uEye.w == 0.0)
    {
        return out;
    }
    float2 ndc = (float2(in.vUv.x, 1.0 - in.vUv.y) * 2.0) - float2(1.0);
    float3 ray = (_81.uForward.xyz + (_81.uRight.xyz * ndc.x)) + (_81.uUp.xyz * ndc.y);
    float4 clip = _81.uPreviousVP * float4(_81.uEye.xyz + (ray * z), 1.0);
    if (clip.w <= 0.0)
    {
        return out;
    }
    float2 previous = ((clip.xy / float2(clip.w)) * float2(0.5, -0.5)) + float2(0.5);
    float2 velocity = (previous - in.vUv) * float2(size);
    float2 uvMargin = float2(0.5) / float2(size);
    bool _262 = any(previous < uvMargin);
    bool _272;
    if (!_262)
    {
        _272 = any(previous > (float2(1.0) - uvMargin));
    }
    else
    {
        _272 = _262;
    }
    if (_272)
    {
        return out;
    }
    float speed = length(velocity);
    if ((!probe) && (speed >= 34.0))
    {
        return out;
    }
    float2 coord = fast::clamp((previous * float2(size)) - float2(0.5), float2(0.0), float2(size - int2(1)));
    int2 anchor = int2(floor(coord));
    float4 a = uPrevious.read(uint2(anchor), 0);
    float4 b = uPrevious.read(uint2(min((anchor + int2(1, 0)), (size - int2(1)))), 0);
    float4 c = uPrevious.read(uint2(min((anchor + int2(0, 1)), (size - int2(1)))), 0);
    float4 d = uPrevious.read(uint2(min((anchor + int2(1)), (size - int2(1)))), 0);
    float4 depths = float4(a.w, b.w, c.w, d.w);
    if (probe)
    {
        float3 _365 = select(float3(1.0, 1.0, 0.0), float3(1.0, 0.0, 0.0), bool3(any(depths == float4(-1.0))));
        out.result.x = _365.x;
        out.result.y = _365.y;
        out.result.z = _365.z;
    }
    float4 _distance = abs(depths - float4(clip.w));
    if (any(_distance > float4(0.054999999701976776123046875 + (0.0170000009238719940185546875 * clip.w))))
    {
        return out;
    }
    if (probe)
    {
        out.result.x = 0.0;
        out.result.y = 1.0;
        out.result.z = 0.0;
        return out;
    }
    float2 t = fract(coord);
    float3 old = mix(mix(a.xyz, b.xyz, float3(t.x)), mix(c.xyz, d.xyz, float3(t.x)), float3(t.y));
    float difference = length(old - color);
    if (difference >= 0.300000011920928955078125)
    {
        return out;
    }
    float3 lo = color;
    float3 hi = color;
    for (int i = 0; i < 4; i++)
    {
        float3 v = uCurrent.read(uint2(clamp(p + _459[i], int2(0), size - int2(1))), 0).xyz;
        lo = fast::min(lo, v);
        hi = fast::max(hi, v);
    }
    float weight = (0.5299999713897705078125 * (1.0 - smoothstep(0.064999997615814208984375, 0.300000011920928955078125, difference))) * (1.0 - smoothstep(6.0, 34.0, speed));
    float3 _500 = mix(color, fast::clamp(old, lo, hi), float3(weight));
    out.result.x = _500.x;
    out.result.y = _500.y;
    out.result.z = _500.z;
    return out;
}

