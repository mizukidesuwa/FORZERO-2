#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

template <typename T>
static inline depth2d<T> spvDepthCast(texture2d<T> t)
{
    return reinterpret_cast<thread const depth2d<T> &>(t);
}

template <typename T>
static inline depth2d_array<T> spvDepthCast(texture2d_array<T> t)
{
    return reinterpret_cast<thread const depth2d_array<T> &>(t);
}

template <typename T>
static inline depthcube<T> spvDepthCast(texturecube<T> t)
{
    return reinterpret_cast<thread const depthcube<T> &>(t);
}

template <typename T>
static inline depthcube_array<T> spvDepthCast(texturecube_array<T> t)
{
    return reinterpret_cast<thread const depthcube_array<T> &>(t);
}

struct BloomDownUBO
{
    float4 uTexel;
    float4 uEye;
    float4 uForward;
    float4 uRight;
    float4 uUp;
    float4 uSun;
    float4 uScatter;
    float4x4 uLightVP;
};

struct main0_out
{
    float4 outColor [[color(0)]];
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

static inline __attribute__((always_inline))
float3 sunShafts(thread float2& vUv, constant BloomDownUBO& _57, texture2d<float> uDepth, sampler uDepthSmplr, thread float4& gl_FragCoord, texture2d<float> uSunShadow, sampler uSunShadowSmplr)
{
    float2 ndc = float2((2.0 * vUv.x) - 1.0, 1.0 - (2.0 * vUv.y));
    float3 ray = (_57.uForward.xyz + (_57.uRight.xyz * ndc.x)) + (_57.uUp.xyz * ndc.y);
    float cosine = dot(fast::normalize(ray), _57.uSun.xyz);
    if (cosine < 0.2199999988079071044921875)
    {
        return float3(0.0);
    }
    float d = uDepth.sample(uDepthSmplr, vUv, level(0.0)).x;
    float n = _57.uTexel.z;
    float f = _57.uTexel.w;
    float param = d;
    float param_1 = n;
    float param_2 = f;
    float distanceToSurface = sceneDistance(param, param_1, param_2);
    float extent = fast::min(distanceToSurface, 48.0);
    float3 start = (_57.uLightVP * float4(_57.uEye.xyz, 1.0)).xyz;
    float3 delta = (_57.uLightVP * float4(ray, 0.0)).xyz * extent;
    float3 _155 = start;
    float2 _162 = (_155.xy * float2(0.5, -0.5)) + float2(0.5);
    start.x = _162.x;
    start.y = _162.y;
    float3 _167 = delta;
    float2 _169 = _167.xy * float2(0.5, -0.5);
    delta.x = _169.x;
    delta.y = _169.y;
    float offset = fract(52.981998443603515625 * fract(dot(gl_FragCoord.xy, float2(0.067110560834407806396484375, 0.005837149918079376220703125))));
    float lit = 0.0;
    for (int i = 0; i < 12; i++)
    {
        float t = (float(i) + offset) / 12.0;
        float3 p = start + (delta * t);
        lit += (spvDepthCast(uSunShadow).sample_compare(uSunShadowSmplr, p.xy, p.z, level(0.0)) * (1.0 - (0.60000002384185791015625 * t)));
    }
    float phase = smoothstep(0.2199999988079071044921875, 0.980000019073486328125, cosine) * (0.3499999940395355224609375 + (0.64999997615814208984375 * exp2(6.0 * (cosine - 1.0))));
    return _57.uScatter.xyz * ((((_57.uSun.w * phase) * lit) * extent) / 403.20001220703125);
}

fragment main0_out main0(main0_in in [[stage_in]], constant BloomDownUBO& _57 [[buffer(0)]], texture2d<float> uSource [[texture(0)]], texture2d<float> uDepth [[texture(1)]], texture2d<float> uSunShadow [[texture(2)]], sampler uSourceSmplr [[sampler(0)]], sampler uDepthSmplr [[sampler(1)]], sampler uSunShadowSmplr [[sampler(2)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    float2 t = _57.uTexel.xy;
    float3 sum = uSource.sample(uSourceSmplr, in.vUv).xyz * 4.0;
    sum += uSource.sample(uSourceSmplr, (in.vUv - t)).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + t)).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + float2(t.x, -t.y))).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + float2(-t.x, t.y))).xyz;
    float3 color = sum * 0.125;
    if (_57.uSun.w > 0.001000000047497451305389404296875)
    {
        color += sunShafts(in.vUv, _57, uDepth, uDepthSmplr, gl_FragCoord, uSunShadow, uSunShadowSmplr);
    }
    out.outColor = float4(color, 1.0);
    return out;
}

