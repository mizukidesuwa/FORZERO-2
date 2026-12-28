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

struct FieldGatherUBO
{
    float4 uSun;
    float4 uKey;
    float4 uSky;
};

constant spvUnsafeArray<float2, 8> _88 = spvUnsafeArray<float2, 8>({ float2(1.0, 0.0), float2(0.7070000171661376953125), float2(0.0, 1.0), float2(-0.7070000171661376953125, 0.7070000171661376953125), float2(-1.0, 0.0), float2(-0.7070000171661376953125), float2(0.0, -1.0), float2(0.7070000171661376953125, -0.7070000171661376953125) });

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vUv [[user(locn0)]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant FieldGatherUBO& _45 [[buffer(0)]], texture2d<float> uRoof [[texture(0)]], texture2d<float> uFloor [[texture(1)]], sampler uRoofSmplr [[sampler(0)]], sampler uFloorSmplr [[sampler(1)]])
{
    main0_out out = {};
    float4 ground = uFloor.sample(uFloorSmplr, in.vUv, level(0.0));
    float _29;
    if (ground.w > 0.0)
    {
        _29 = ground.w;
    }
    else
    {
        _29 = 0.375;
    }
    float base = _29;
    float3 bounce = float3(0.0);
    float blocked = 0.0;
    float3 sunDir = _45.uSun.xyz;
    float3 key = _45.uKey.xyz;
    float3 sky = _45.uSky.xyz;
    float _114;
    for (int i = 0; i < 8; i++)
    {
        float2 dir = _88[i];
        float horizon = 0.0;
        float incidence = fast::max(dot(-dir, sunDir.xz), 0.0);
        for (int j = 0; j < 3; j++)
        {
            if (j == 0)
            {
                _114 = 1.5;
            }
            else
            {
                _114 = (j == 1) ? 4.0 : 10.0;
            }
            float r = _114;
            float4 hit = uRoof.sample(uRoofSmplr, (in.vUv + (dir * (r / 256.0))), level(0.0));
            float height = fast::max(0.0, ((hit.w - base) * 128.0) - 0.4799999892711639404296875);
            float slope = height * rsqrt((r * r) + (height * height));
            float cover = slope * slope;
            float visible = fast::max(0.0, cover - horizon);
            float3 incident = (sky * 0.660000026226043701171875) + (key * (0.119999997317790985107421875 + (0.7200000286102294921875 * incidence)));
            bounce += (((hit.xyz * hit.xyz) * incident) * (visible / (1.0 + (r * 0.07999999821186065673828125))));
            horizon = fast::max(horizon, cover);
        }
        blocked += horizon;
    }
    float shade = blocked * 0.125;
    float3 soil = ((ground.xyz * ground.xyz) * (sky + (key * sunDir.y))) * (1.0 - shade);
    out.outColor = float4(sqrt(fast::max(float3(0.0), (bounce * 0.125) + (soil * 0.119999997317790985107421875))), shade);
    return out;
}

