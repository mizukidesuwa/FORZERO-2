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

struct MapAttributes
{
    float2 attributes[1];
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
    uint aEntry [[attribute(1)]];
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

vertex main0_out main0(main0_in in [[stage_in]], constant VertUBO& _20 [[buffer(0)]], const device MapAttributes& _196 [[buffer(1)]], texture2d<float> uVolume [[texture(0)]], sampler uVolumeSmplr [[sampler(0)]])
{
    main0_out out = {};
    uint offset = (in.aEntry / 20480u) * 3u;
    float2 middle = _196.attributes[offset + 1u];
    float3 aNorm = float3(_196.attributes[offset], middle.x);
    float3 aCol = float3(middle.y, _196.attributes[offset + 2u]);
    float2 aUv = _196.attributes[in.aEntry % 20480u];
    out.vUv = aUv;
    float3 pos = in.aPos;
    if (_20.uVertParams.y > 0.5)
    {
        float sway = sin(((_20.uVertParams.x * 1.85000002384185791015625) + (pos.x * 0.4199999868869781494140625)) + (pos.z * 0.37000000476837158203125)) + (0.449999988079071044921875 * cos(((_20.uVertParams.x * 3.0499999523162841796875) + (pos.x * 1.14999997615814208984375)) - (pos.z * 0.85000002384185791015625)));
        float3 _283 = pos;
        float2 _285 = _283.xz + (_20.uWind.xy * (0.0089999996125698089599609375 + (0.0040000001899898052215576171875 * sway)));
        pos.x = _285.x;
        pos.z = _285.y;
        pos += (float3(0.0280000008642673492431640625, 0.006000000052154064178466796875, 0.017999999225139617919921875) * sway);
    }
    bool _301 = aUv.x == (-25.0);
    bool _307;
    if (_301)
    {
        _307 = aUv.y >= 0.0;
    }
    else
    {
        _307 = _301;
    }
    bool _314;
    if (_307)
    {
        _314 = aUv.y < 5.0;
    }
    else
    {
        _314 = _307;
    }
    bool _320;
    if (_314)
    {
        _320 = _20.uVertParams.y == 0.0;
    }
    else
    {
        _320 = _314;
    }
    if (_320)
    {
        float t = _20.uVertParams.x;
        float phase = floor(aUv.y) * 2.400000095367431640625;
        float weight = fract(aUv.y);
        float bend = smoothstep(0.25, 0.71899998188018798828125, weight);
        float3 _358 = pos;
        float2 _360 = _358.xz + float2(0.097999997437000274658203125 * sin((t * 0.569999992847442626953125) + phase), 0.076999999582767486572265625 * cos((t * 0.4600000083446502685546875) - phase));
        pos.x = _360.x;
        pos.z = _360.y;
        pos.y += ((fast::min(1.0, weight * 4.0) * 0.01600000075995922088623046875) * sin((t * 2.099999904632568359375) + phase));
        float3 _400 = pos;
        float2 _402 = _400.xz + (float2(0.0350000001490116119384765625 * sin((t * 1.36000001430511474609375) + phase), 0.02199999988079071044921875 * cos((t * 1.7000000476837158203125) + phase)) * bend);
        pos.x = _402.x;
        pos.z = _402.y;
        out.vUv = float2(0.0);
    }
    float4 world = _20.uModel * float4(pos, 1.0);
    float3 worldNorm = fast::normalize(float3x3(_20.uModel[0].xyz, _20.uModel[1].xyz, _20.uModel[2].xyz) * aNorm);
    out.vColor = aCol;
    out.vPropInfo = float2(1.0, 0.0);
    float _444;
    if (aUv.y <= (-32.0))
    {
        _444 = mod(floor((((in.aPos.x * aNorm.x) + (in.aPos.z * aNorm.z)) * 0.730000019073486328125) + 0.379000008106231689453125), 256.0);
    }
    else
    {
        _444 = 255.0;
    }
    out.vWallSeed = _444;
    out.vWorld = world.xyz;
    out.vNormal = worldNorm;
    float3 param = world.xyz + (worldNorm * 1.4500000476837158203125);
    float param_1;
    float4 _485 = volumeLight(param, param_1, _20, uVolume, uVolumeSmplr);
    out.vVolumeWeight = param_1;
    out.vIndirect = _485;
    out.vFarShadow = _20.uFarLightVp * float4(world.xyz + (worldNorm * 0.1599999964237213134765625), 1.0);
    out.vNearShadow = _20.uNearLightVp * float4(world.xyz + (worldNorm * 0.064999997615814208984375), 1.0);
    out.gl_Position = _20.uVp * world;
    return out;
}

