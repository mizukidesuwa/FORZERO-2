#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

// Implementation of the GLSL mod() function, which is slightly different than Metal fmod()
template<typename Tx, typename Ty>
inline Tx mod(Tx x, Ty y)
{
    return x - y * floor(x / y);
}

struct VertUBO
{
    float4x4 uVp;
    float4x4 uModel;
    float4x4 uFarLightVp;
    float4x4 uNearLightVp;
    float4 uVertParams;
    float4 uGrid;
    float4 uEye;
    float4 uWind;
    float4 uTyre;
};

struct main0_out
{
    float3 vWorld [[user(locn0)]];
    float3 vNormal [[user(locn1)]];
    float3 vColor [[user(locn2)]];
    float2 vUv [[user(locn3)]];
    float4 vFarShadow [[user(locn4)]];
    float4 vNearShadow [[user(locn5)]];
    float4 vIndirect [[user(locn6)]];
    float vWallSeed [[user(locn7)]];
    float2 vPropInfo [[user(locn8)]];
    float vVolumeWeight [[user(locn10)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    float3 aNorm [[attribute(1)]];
    float3 aCol [[attribute(2)]];
    float2 aUv [[attribute(3)]];
    float4 aPropPos [[attribute(4)]];
    float4 aPropMeta [[attribute(5)]];
};

static inline __attribute__((always_inline))
float2 crownBend(thread const float3& pos, thread const float& scale, thread const float4& meta, thread const float2& wind)
{
    bool _32 = meta.w != 3.0;
    bool _41;
    if (!_32)
    {
        _41 = meta.y == 0.0;
    }
    else
    {
        _41 = _32;
    }
    if (_41)
    {
        return float2(0.0);
    }
    float weight = smoothstep(2.400000095367431640625, 11.80000019073486328125, pos.y);
    float2 push = fast::clamp(wind, float2(-10.0), float2(10.0)) * 0.0040000001899898052215576171875;
    return (float2(0.054999999701976776123046875, 0.0280000008642673492431640625) + push) * ((weight * meta.y) * scale);
}

static inline __attribute__((always_inline))
float4 volumeLight(thread const float3& p, thread float& sampleWeight, constant VertUBO& _78, texture2d<float> uVolume, sampler uVolumeSmplr)
{
    sampleWeight = 0.0;
    if (_78.uGrid.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 q = (p - _78.uGrid.xyz) / float3(4.0);
    float3 d = fast::min(q, float3(64.0, 16.0, 64.0) - q);
    if (_78.uWind.z > 0.0)
    {
        d = fast::min(d, _78.uWind.zwz - (abs(p - _78.uEye.xyz) / float3(4.0)));
    }
    float fade = smoothstep(0.60000002384185791015625, 3.0, fast::min(fast::min(d.x, d.z), d.y)) * _78.uGrid.w;
    if (fade <= 0.0)
    {
        return float4(0.0);
    }
    if (_78.uWind.z > 0.0)
    {
        sampleWeight = fade;
    }
    float y = fast::clamp(floor(q.y - 0.5), 0.0, 14.0);
    float2 a = float2(mod(y, 4.0), floor(y / 4.0));
    float2 b = float2(mod(y + 1.0, 4.0), floor((y + 1.0) / 4.0));
    float4 lo = uVolume.sample(uVolumeSmplr, ((a + (q.xz / float2(64.0))) / float2(4.0)), level(0.0));
    float4 hi = uVolume.sample(uVolumeSmplr, ((b + (q.xz / float2(64.0))) / float2(4.0)), level(0.0));
    float4 e = mix(lo, hi, float4(fast::clamp(fract(q.y - 0.5), 0.0, 1.0)));
    return float4((e.xyz * 2.0) * e.xyz, e.w) * fade;
}

vertex main0_out main0(main0_in in [[stage_in]], constant VertUBO& _78 [[buffer(0)]], texture2d<float> uVolume [[texture(0)]], sampler uVolumeSmplr [[sampler(0)]])
{
    main0_out out = {};
    out.vUv = in.aUv;
    float c = cos(in.aPropMeta.x);
    float s = sin(in.aPropMeta.x);
    float3 localPos = in.aPos * in.aPropPos.w;
    float kind = in.aPropMeta.w;
    float2 bend = float2(0.0);
    if (kind == 1.0)
    {
        float gust = sin(((_78.uVertParams.x * 2.099999904632568359375) + in.aPropMeta.y) + (in.aPropPos.x * 0.310000002384185791015625)) + (0.4000000059604644775390625 * cos((_78.uVertParams.x * 3.599999904632568359375) + (in.aPropMeta.y * 1.7000000476837158203125)));
        float hWeight = fast::clamp(in.aPos.y * 1.39999997615814208984375, 0.0, 1.0);
        bend = ((_78.uWind.xy * (0.008000000379979610443115234375 + (gust * 0.0030000000260770320892333984375))) * hWeight) * in.aPropPos.w;
        localPos.x += (((gust * 0.02999999932944774627685546875) * hWeight) * in.aPropPos.w);
        localPos.z += (((gust * 0.017999999225139617919921875) * hWeight) * in.aPropPos.w);
    }
    float3 rotatedPos = float3((localPos.x * c) - (localPos.z * s), localPos.y, (localPos.x * s) + (localPos.z * c));
    float4 world = float4(in.aPropPos.xyz + rotatedPos, 1.0);
    float3 param = in.aPos;
    float param_1 = in.aPropPos.w;
    float4 param_2 = in.aPropMeta;
    float2 param_3 = _78.uWind.xy;
    float4 _383 = world;
    float2 _385 = _383.xz + (bend + crownBend(param, param_1, param_2, param_3));
    world.x = _385.x;
    world.z = _385.y;
    float3 worldNorm = fast::normalize(float3((in.aNorm.x * c) - (in.aNorm.z * s), in.aNorm.y, (in.aNorm.x * s) + (in.aNorm.z * c)));
    float dProp = length(in.aPropPos.xz - _78.uEye.xz);
    float coverage = 1.0;
    if (kind <= 1.0)
    {
        coverage = 1.0 - smoothstep(_78.uVertParams.z, _78.uVertParams.w, dProp);
    }
    if (kind == 2.0)
    {
        coverage = 1.0 - smoothstep(324.0, 434.0, dProp);
    }
    if ((kind == 3.0) || (kind == 4.0))
    {
        float tFade = smoothstep(324.0, 412.0, dProp);
        float _456;
        if (kind == 3.0)
        {
            _456 = 1.0 - tFade;
        }
        else
        {
            _456 = -tFade;
        }
        coverage = _456;
    }
    out.vColor = in.aCol * in.aPropMeta.z;
    bool _475 = kind == 1.0;
    bool _492;
    if (!_475)
    {
        bool _483 = (kind == 3.0) || (kind == 4.0);
        bool _491;
        if (_483)
        {
            _491 = in.aCol.y > in.aCol.x;
        }
        else
        {
            _491 = _483;
        }
        _492 = _491;
    }
    else
    {
        _492 = _475;
    }
    out.vPropInfo = float2(coverage, float(_492));
    out.vWallSeed = 255.0;
    out.vWorld = world.xyz;
    out.vNormal = worldNorm;
    float3 param_4 = world.xyz + (worldNorm * 1.4500000476837158203125);
    float param_5;
    float4 _514 = volumeLight(param_4, param_5, _78, uVolume, uVolumeSmplr);
    out.vVolumeWeight = param_5;
    out.vIndirect = _514;
    out.vFarShadow = _78.uFarLightVp * float4(world.xyz + (worldNorm * 0.1599999964237213134765625), 1.0);
    out.vNearShadow = _78.uNearLightVp * float4(world.xyz + (worldNorm * 0.064999997615814208984375), 1.0);
    out.gl_Position = _78.uVp * world;
    return out;
}

