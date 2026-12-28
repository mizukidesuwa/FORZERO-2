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
};

static inline __attribute__((always_inline))
float3 tyreContact(thread float3& p, thread const float4& tyre)
{
    if (tyre.w > 0.0)
    {
        float height = dot(p.xy, tyre.xy) + tyre.z;
        float lift = fast::max(tyre.w - height, 0.0);
        float3 _52 = p;
        float2 _54 = _52.xy + (tyre.xy * lift);
        p.x = _54.x;
        p.y = _54.y;
        p.z *= (1.0 + ((0.1599999964237213134765625 * (1.0 - smoothstep(0.0, 0.0350000001490116119384765625, height))) * fast::min(tyre.w / 0.01200000010430812835693359375, 1.0)));
    }
    return p;
}

static inline __attribute__((always_inline))
float4 volumeLight(thread const float3& p, thread float& sampleWeight, constant VertUBO& _85, texture2d<float> uVolume, sampler uVolumeSmplr)
{
    sampleWeight = 0.0;
    if (_85.uGrid.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 q = (p - _85.uGrid.xyz) / float3(4.0);
    float3 d = fast::min(q, float3(64.0, 16.0, 64.0) - q);
    if (_85.uWind.z > 0.0)
    {
        d = fast::min(d, _85.uWind.zwz - (abs(p - _85.uEye.xyz) / float3(4.0)));
    }
    float fade = smoothstep(0.60000002384185791015625, 3.0, fast::min(fast::min(d.x, d.z), d.y)) * _85.uGrid.w;
    if (fade <= 0.0)
    {
        return float4(0.0);
    }
    if (_85.uWind.z > 0.0)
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

vertex main0_out main0(main0_in in [[stage_in]], constant VertUBO& _85 [[buffer(0)]], texture2d<float> uVolume [[texture(0)]], sampler uVolumeSmplr [[sampler(0)]])
{
    main0_out out = {};
    out.vUv = in.aUv;
    float3 pos = in.aPos;
    float3 param = pos;
    float4 param_1 = _85.uTyre;
    float3 _255 = tyreContact(param, param_1);
    pos = _255;
    if (_85.uVertParams.y > 0.5)
    {
        float sway = sin(((_85.uVertParams.x * 1.85000002384185791015625) + (pos.x * 0.4199999868869781494140625)) + (pos.z * 0.37000000476837158203125)) + (0.449999988079071044921875 * cos(((_85.uVertParams.x * 3.0499999523162841796875) + (pos.x * 1.14999997615814208984375)) - (pos.z * 0.85000002384185791015625)));
        float3 _305 = pos;
        float2 _307 = _305.xz + (_85.uWind.xy * (0.0089999996125698089599609375 + (0.0040000001899898052215576171875 * sway)));
        pos.x = _307.x;
        pos.z = _307.y;
        pos += (float3(0.0280000008642673492431640625, 0.006000000052154064178466796875, 0.017999999225139617919921875) * sway);
    }
    bool _324 = in.aUv.x == (-25.0);
    bool _330;
    if (_324)
    {
        _330 = in.aUv.y >= 0.0;
    }
    else
    {
        _330 = _324;
    }
    bool _337;
    if (_330)
    {
        _337 = in.aUv.y < 5.0;
    }
    else
    {
        _337 = _330;
    }
    bool _343;
    if (_337)
    {
        _343 = _85.uVertParams.y == 0.0;
    }
    else
    {
        _343 = _337;
    }
    if (_343)
    {
        float t = _85.uVertParams.x;
        float phase = floor(in.aUv.y) * 2.400000095367431640625;
        float weight = fract(in.aUv.y);
        float bend = smoothstep(0.25, 0.71899998188018798828125, weight);
        float3 _381 = pos;
        float2 _383 = _381.xz + float2(0.097999997437000274658203125 * sin((t * 0.569999992847442626953125) + phase), 0.076999999582767486572265625 * cos((t * 0.4600000083446502685546875) - phase));
        pos.x = _383.x;
        pos.z = _383.y;
        pos.y += ((fast::min(1.0, weight * 4.0) * 0.01600000075995922088623046875) * sin((t * 2.099999904632568359375) + phase));
        float3 _422 = pos;
        float2 _424 = _422.xz + (float2(0.0350000001490116119384765625 * sin((t * 1.36000001430511474609375) + phase), 0.02199999988079071044921875 * cos((t * 1.7000000476837158203125) + phase)) * bend);
        pos.x = _424.x;
        pos.z = _424.y;
        out.vUv = float2(0.0);
    }
    float4 world = _85.uModel * float4(pos, 1.0);
    float3 worldNorm = fast::normalize(float3x3(_85.uModel[0].xyz, _85.uModel[1].xyz, _85.uModel[2].xyz) * in.aNorm);
    bool _459 = _85.uVertParams.y < (-0.5);
    bool _466;
    if (_459)
    {
        _466 = in.aUv.x > (-1.5);
    }
    else
    {
        _466 = _459;
    }
    bool _473;
    if (_466)
    {
        _473 = dot(in.aUv, in.aUv) > 0.0;
    }
    else
    {
        _473 = _466;
    }
    if (_473)
    {
        float2 delta = (world.xz - in.aUv) - _85.uEye.xz;
        float d = length(delta);
        float2 view = delta / float2(fast::max(1.0, d));
        float side = 1.0 - abs(dot(in.aNorm.xz, view));
        float tilt = mix(0.2700000107288360595703125, 0.540000021457672119140625, side) * smoothstep(18.0, 54.0, d);
        world.y += (tilt * (1.10000002384185791015625 + dot(in.aUv, view)));
        out.vUv = float2(smoothstep(86.0, 112.0, fast::max(d, in.aNorm.y)), 0.0);
        worldNorm = float3(0.0, 1.0, 0.0);
    }
    out.vColor = in.aCol;
    out.vPropInfo = float2(1.0, 0.0);
    float _543;
    if (in.aUv.y <= (-32.0))
    {
        _543 = mod(floor((((in.aPos.x * in.aNorm.x) + (in.aPos.z * in.aNorm.z)) * 0.730000019073486328125) + 0.379000008106231689453125), 256.0);
    }
    else
    {
        _543 = 255.0;
    }
    out.vWallSeed = _543;
    out.vWorld = world.xyz;
    out.vNormal = worldNorm;
    float3 param_2 = world.xyz + (worldNorm * 1.4500000476837158203125);
    float param_3;
    float4 _583 = volumeLight(param_2, param_3, _85, uVolume, uVolumeSmplr);
    out.vVolumeWeight = param_3;
    out.vIndirect = _583;
    out.vFarShadow = _85.uFarLightVp * float4(world.xyz + (worldNorm * 0.1599999964237213134765625), 1.0);
    out.vNearShadow = _85.uNearLightVp * float4(world.xyz + (worldNorm * 0.064999997615814208984375), 1.0);
    out.gl_Position = _85.uVp * world;
    return out;
}

