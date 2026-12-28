#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct PuddleFragUBO
{
    float4 uEye;
    float4 uSun;
    float4 uFillLow;
    float4 uFillHigh;
    float4 uFogColor;
    float4 uSunScatter;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float3 vWorld [[user(locn0)]];
    float3 vNormal [[user(locn1)]];
    float3 vColor [[user(locn2)]];
    float2 vUv [[user(locn3)]];
};

static inline __attribute__((always_inline))
float hash(thread const float2& p)
{
    float3 q = fract(float3(p.xyx) * 0.103100001811981201171875);
    q += float3(dot(q, q.yzx + float3(33.3300018310546875)));
    return fract((q.x + q.y) * q.z);
}

fragment main0_out main0(main0_in in [[stage_in]], constant PuddleFragUBO& _55 [[buffer(0)]])
{
    main0_out out = {};
    float retreat = _55.uSunScatter.w * (1.0 - smoothstep(0.100000001490116119384765625, 0.959999978542327880859375, _55.uFillHigh.w));
    float radial = length(in.vUv) * (1.0 + (0.550000011920928955078125 * retreat));
    float edgeWave = 0.5 + ((0.5 * sin((in.vWorld.x * 2.2999999523162841796875) + (in.vWorld.z * 1.7000000476837158203125))) * cos((in.vWorld.x * 1.10000002384185791015625) - (in.vWorld.z * 2.900000095367431640625)));
    float outerFade = 1.0 - smoothstep(0.7400000095367431640625, 1.08000004291534423828125, radial);
    if (outerFade <= 0.00200000009499490261077880859375)
    {
        discard_fragment();
    }
    float coreRadial = radial + (0.119999997317790985107421875 * (edgeWave - 0.5));
    float3 n = fast::normalize(in.vNormal);
    float3 viewDir = fast::normalize(_55.uEye.xyz - in.vWorld);
    float dist = length(in.vWorld - _55.uEye.xyz);
    float ringSignal = 0.0;
    float timeSec = _55.uEye.w;
    if ((_55.uSun.w > 0.001000000047497451305389404296875) && (dist < 36.0))
    {
        float2 cell = floor(in.vWorld.xz * 2.5);
        float2 local = fract(in.vWorld.xz * 2.5) - float2(0.5);
        float2 param = cell;
        float phase = fract((timeSec * 1.4500000476837158203125) + hash(param));
        float d = length(local);
        float ring = ((sin((d - (phase * 0.4199999868869781494140625)) * 38.0) * exp((-d) * 9.5)) * (1.0 - phase)) * (1.0 - smoothstep(18.0, 36.0, dist));
        float waterMask = 1.0 - smoothstep(0.699999988079071044921875, 0.959999978542327880859375, radial);
        ringSignal = (ring * waterMask) * _55.uSun.w;
        n = fast::normalize(n + float3((local.x * ringSignal) * 0.14000000059604644775390625, 0.0, (local.y * ringSignal) * 0.14000000059604644775390625));
    }
    float NdotV = fast::max(dot(n, viewDir), 0.0);
    float fresnel = 0.14000000059604644775390625 + (0.4799999892711639404296875 * powr(1.0 - NdotV, 3.2000000476837158203125));
    float3 skyRefl = mix(_55.uFillLow.xyz * 0.920000016689300537109375, _55.uFillHigh.xyz * 1.14999997615814208984375, float3(smoothstep(0.100000001490116119384765625, 0.85000002384185791015625, 1.0 - NdotV)));
    float dampRim = smoothstep(0.439999997615814208984375, 0.7400000095367431640625, radial);
    float3 dampColor = float3(0.02500000037252902984619140625, 0.02899999916553497314453125, 0.0320000015199184417724609375);
    float3 dampSurface = mix(dampColor, skyRefl * (0.5 + (0.25 * edgeWave)), float3(fresnel * 0.550000011920928955078125));
    float waterCore = 1.0 - smoothstep(0.4799999892711639404296875, 0.7799999713897705078125, coreRadial);
    float3 puddleTint = powr(fast::max(in.vColor, float3(0.0)), float3(2.2000000476837158203125)) * mix(0.2800000011920928955078125, 0.4199999868869781494140625, waterCore);
    float3 surface = mix(puddleTint, skyRefl, float3(fresnel)) + (float3(0.0599999986588954925537109375, 0.07500000298023223876953125, 0.085000000894069671630859375) * fast::max(ringSignal, 0.0));
    float3 finalRgb = mix(dampSurface, surface, float3(waterCore));
    float dXZ = length(in.vWorld.xz - _55.uEye.xz) + (abs(in.vWorld.y - _55.uEye.y) * 0.20000000298023223876953125);
    float haze = fast::clamp(1.0 - exp((-fast::max(0.0, dXZ - 22.0)) * _55.uFillLow.w), 0.0, 0.949999988079071044921875);
    float sunAlign = powr(fast::max(dot(fast::normalize(in.vWorld - _55.uEye.xyz), fast::normalize(_55.uSun.xyz)), 0.0), 5.0);
    float3 fogCol = mix(_55.uFogColor.xyz, _55.uSunScatter.xyz, float3(sunAlign * 0.4799999892711639404296875));
    finalRgb = mix(finalRgb, fogCol, float3(haze));
    float alpha = (fast::clamp((waterCore * (0.14000000059604644775390625 + (fresnel * 0.2199999988079071044921875))) + (dampRim * 0.1599999964237213134765625), 0.0, 0.319999992847442626953125) * outerFade) * (1.0 - (haze * 0.64999997615814208984375));
    out.outColor = float4(finalRgb, alpha * smoothstep(0.100000001490116119384765625, 0.7599999904632568359375, _55.uFillHigh.w));
    return out;
}

