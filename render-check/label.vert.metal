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
    float4 vLabel [[user(locn9)]];
    float vVolumeWeight [[user(locn10)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 aPos [[attribute(0)]];
    float3 aNorm [[attribute(1)]];
    float3 aCol [[attribute(2)]];
    float2 aUv [[attribute(3)]];
    float4 aLabel [[attribute(4)]];
};

static inline __attribute__((always_inline))
float4 volumeLight(thread const float3& p, thread float& sampleWeight, constant VertUBO& _20, texture2d<float> uVolume, sampler uVolumeSmplr)
{
    sampleWeight = 0.0;
    if (_20.uGrid.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 q = (p - _20.uGrid.xyz) / float3(4.0);
    float3 d = fast::min(q, float3(64.0, 16.0, 64.0) - q);
    if (_20.uWind.z > 0.0)
    {
        d = fast::min(d, _20.uWind.zwz - (abs(p - _20.uEye.xyz) / float3(4.0)));
    }
    float fade = smoothstep(0.60000002384185791015625, 3.0, fast::min(fast::min(d.x, d.z), d.y)) * _20.uGrid.w;
    if (fade <= 0.0)
    {
        return float4(0.0);
    }
    if (_20.uWind.z > 0.0)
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

vertex main0_out main0(main0_in in [[stage_in]], constant VertUBO& _20 [[buffer(0)]], texture2d<float> uVolume [[texture(0)]], sampler uVolumeSmplr [[sampler(0)]])
{
    main0_out out = {};
    out.vUv = in.aUv;
    float3 pos = in.aPos;
    if (_20.uVertParams.y > 0.5)
    {
        float sway = sin(((_20.uVertParams.x * 1.85000002384185791015625) + (pos.x * 0.4199999868869781494140625)) + (pos.z * 0.37000000476837158203125)) + (0.449999988079071044921875 * cos(((_20.uVertParams.x * 3.0499999523162841796875) + (pos.x * 1.14999997615814208984375)) - (pos.z * 0.85000002384185791015625)));
        float3 _242 = pos;
        float2 _244 = _242.xz + (_20.uWind.xy * (0.0089999996125698089599609375 + (0.0040000001899898052215576171875 * sway)));
        pos.x = _244.x;
        pos.z = _244.y;
        pos += (float3(0.0280000008642673492431640625, 0.006000000052154064178466796875, 0.017999999225139617919921875) * sway);
    }
    float4 world = _20.uModel * float4(pos, 1.0);
    float3 worldNorm = fast::normalize(float3x3(_20.uModel[0].xyz, _20.uModel[1].xyz, _20.uModel[2].xyz) * in.aNorm);
    out.vColor = in.aCol;
    out.vPropInfo = float2(1.0, 0.0);
    float _296;
    if (in.aUv.y <= (-32.0))
    {
        _296 = mod(floor((((in.aPos.x * in.aNorm.x) + (in.aPos.z * in.aNorm.z)) * 0.730000019073486328125) + 0.379000008106231689453125), 256.0);
    }
    else
    {
        _296 = 255.0;
    }
    out.vWallSeed = _296;
    out.vLabel = in.aLabel;
    out.vWorld = world.xyz;
    out.vNormal = worldNorm;
    float3 param = world.xyz + (worldNorm * 1.4500000476837158203125);
    float param_1;
    float4 _340 = volumeLight(param, param_1, _20, uVolume, uVolumeSmplr);
    out.vVolumeWeight = param_1;
    out.vIndirect = _340;
    out.vFarShadow = _20.uFarLightVp * float4(world.xyz + (worldNorm * 0.1599999964237213134765625), 1.0);
    out.vNearShadow = _20.uNearLightVp * float4(world.xyz + (worldNorm * 0.064999997615814208984375), 1.0);
    out.gl_Position = _20.uVp * world;
    return out;
}

