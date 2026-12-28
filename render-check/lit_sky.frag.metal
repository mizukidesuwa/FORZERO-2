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

struct SkyUBO
{
    float4 uForward;
    float4 uRight;
    float4 uUp;
    float4 uSun;
    float4 uSkyLow;
    float4 uSkyHigh;
    float4 uCloudColor;
    float4 uSunGlow;
    float4 uParams;
    float4 uParams2;
    float4 uCloudDomain;
    float4 uDeck;
    float4 uObserver;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vRay [[user(locn0)]];
};

static inline __attribute__((always_inline))
float3 starlight(thread const float3& ray, thread const float& altitude)
{
    float2 p = ray.xz * (88.0 / (1.0 + altitude));
    float2 cell = floor(p);
    float3 h = fract(cell.xyx * float3(0.103100001811981201171875, 0.113689996302127838134765625, 0.13786999881267547607421875));
    h += float3(dot(h, h.yzx + float3(19.1900005340576171875)));
    h = fract((h.xxy + h.yzz) * h.zyx);
    float2 q = (fract(p) - float2(0.20000000298023223876953125)) - (h.xy * 0.60000002384185791015625);
    float radius = fast::max(0.0719999969005584716796875, length(fwidth(p)) * 0.4199999868869781494140625);
    float light = exp2(((-2.0) * dot(q, q)) / (radius * radius)) * (0.006000000052154064178466796875 / (radius * radius));
    return mix(float3(0.62000000476837158203125, 0.810000002384185791015625, 1.0), float3(1.0, 0.85000002384185791015625, 0.62000000476837158203125), float3(h.x)) * ((light * smoothstep(0.916999995708465576171875, 1.0, h.z)) * smoothstep(0.02999999932944774627685546875, 0.2199999988079071044921875, altitude));
}

static inline __attribute__((always_inline))
float2 cloudDeckUv(thread const float3& origin, thread const float3& direction, thread const float4& projection)
{
    float2 p = origin.xz + (direction.xz * (fast::max(200.0 - origin.y, 0.0) / fast::max(direction.y, 0.0500000007450580596923828125)));
    return float2(1.0) - abs(mod((p * projection.xy) + projection.zw, float2(2.0)) - float2(1.0));
}

static inline __attribute__((always_inline))
float cloudDeckMask(thread const float& density, thread const float& threshold)
{
    return smoothstep(threshold, threshold + 0.1270000040531158447265625, density);
}

fragment main0_out main0(main0_in in [[stage_in]], constant SkyUBO& _179 [[buffer(0)]], texture2d<float> uCloudDensity [[texture(0)]], sampler uCloudDensitySmplr [[sampler(0)]])
{
    main0_out out = {};
    float3 ray = fast::normalize((_179.uForward.xyz + ((_179.uRight.xyz * in.vRay.x) * _179.uParams.x)) + ((_179.uUp.xyz * in.vRay.y) * _179.uParams.y));
    if (_179.uForward.w > 0.5)
    {
        ray.y = -ray.y;
    }
    float above = fast::max(ray.y, 0.0);
    float3 sunDir = fast::normalize(_179.uSun.xyz);
    float sun = fast::clamp(dot(ray, sunDir), 0.0, 1.0);
    float storm = _179.uParams.z;
    float time = _179.uParams.w;
    float noon = _179.uParams2.y;
    float night = smoothstep(0.62999999523162841796875, 1.0, _179.uParams2.w) * (1.0 - storm);
    float edge = 1.0 - sun;
    float broad = exp2((-edge) * 10.1000003814697265625);
    float crown = exp2((-edge) * 81.0);
    float3 sky = mix(_179.uSkyLow.xyz, _179.uSkyHigh.xyz, float3(mix(powr(above, 0.3849999904632568359375), 1.0 - exp2((-above) * 12.3999996185302734375), noon)));
    float3 aura = _179.uSunGlow.xyz * ((mix(0.910000026226043701171875, 0.4799999892711639404296875, noon) * broad) + (mix(0.689999997615814208984375, 1.17999994754791259765625, noon) * crown));
    float core = 1.0 - smoothstep(0.00019000000611413270235061645507812, 0.00031000000308267772197723388671875, edge);
    sky += (aura + (_179.uSunGlow.xyz * ((2.2000000476837158203125 * exp2((-edge) * 610.0)) + (core * 8.0))));
    if (night > 0.001000000047497451305389404296875)
    {
        float3 param = ray;
        float param_1 = above;
        sky += ((starlight(param, param_1) + ((float3(0.87000000476837158203125, 0.939999997615814208984375, 1.0) * core) * 1.5)) * night);
    }
    float2 p = ray.xz / float2(above + 0.115000002086162567138671875);
    float2 drift = float2(0.829999983310699462890625 * sin(time * 0.01400000043213367462158203125), 0.680000007152557373046875 * sin(time * 0.0089999996125698089599609375));
    float2 uv = ((((p * float2(1.61000001430511474609375, 2.2400000095367431640625)) + float2(8.8999996185302734375, 3.099999904632568359375)) + drift) - _179.uCloudDomain.xy) / _179.uCloudDomain.zw;
    if (_179.uDeck.x > 0.0)
    {
        float3 param_2 = _179.uObserver.xyz;
        float3 param_3 = ray;
        float4 param_4 = _179.uDeck;
        uv = cloudDeckUv(param_2, param_3, param_4);
    }
    float d = uCloudDensity.sample(uCloudDensitySmplr, uv, level(0.0)).x;
    float toward = uCloudDensity.sample(uCloudDensitySmplr, (uv + (sunDir.xz * (float2(0.1599999964237213134765625) / _179.uCloudDomain.zw))), level(0.0)).x;
    float2 highUv = (float2(0.5099999904632568359375, 0.4699999988079071044921875) + (float2x2(float2(0.0419999994337558746337890625, 0.017999999225139617919921875), float2(-0.02300000004470348358154296875, 0.0430000014603137969970703125)) * p)) + (drift.yx * 0.037000000476837158203125);
    float high = uCloudDensity.sample(uCloudDensitySmplr, highUv, level(0.0)).x;
    float deckDensity = d;
    d += ((high - 0.5) * 0.119999997317790985107421875);
    float height = smoothstep(0.017999999225139617919921875, 0.12999999523162841796875, above);
    float threshold = (0.53299999237060546875 + (0.0309999994933605194091796875 * noon)) - (0.23499999940395355224609375 * storm);
    if (_179.uDeck.x > 0.0)
    {
        threshold = _179.uObserver.w;
    }
    float param_5 = (_179.uDeck.x > 0.0) ? deckDensity : d;
    float param_6 = threshold;
    float mask = cloudDeckMask(param_5, param_6) * height;
    float silver = fast::clamp(0.439999997615814208984375 + (5.599999904632568359375 * (d - toward)), 0.0, 1.0);
    float wisp = (smoothstep(0.540000021457672119140625, 0.800000011920928955078125, high) * 0.23999999463558197021484375) * height;
    float lit = smoothstep(0.07999999821186065673828125, 0.920000016689300537109375, silver);
    float shadeBand = mask * (1.0 - lit);
    float3 top = _179.uCloudColor.xyz * mix(0.949999988079071044921875, 1.17999994754791259765625, lit);
    float3 coolShadow = mix(_179.uSkyLow.xyz * 0.560000002384185791015625, _179.uSkyHigh.xyz * 0.62000000476837158203125, float3(0.3499999940395355224609375 * (1.0 - storm)));
    float3 under = mix(coolShadow, _179.uCloudColor.xyz * 0.519999980926513671875, float3(0.2199999988079071044921875 + (0.519999980926513671875 * storm)));
    float topMix = fast::clamp(((0.2800000011920928955078125 + (0.7799999713897705078125 * lit)) - (0.23999999463558197021484375 * shadeBand)) + (0.07999999821186065673828125 * (high - 0.5)), 0.0, 1.0);
    float3 cloud = mix(under, top, float3(topMix));
    cloud += (_179.uSunGlow.xyz * ((broad * (0.14000000059604644775390625 + ((0.62000000476837158203125 * lit) * lit))) + ((crown * (1.0 - mask)) * 1.5)));
    if (_179.uDeck.x > 0.0)
    {
        float lowSun = ((1.0 - smoothstep(0.3499999940395355224609375, 0.7799999713897705078125, sunDir.y)) * (1.0 - night)) * (1.0 - storm);
        float rim = (4.0 * mask) * (1.0 - mask);
        float3 shade = mix(_179.uSkyHigh.xyz, _179.uCloudColor.xyz, float3(0.310000002384185791015625));
        cloud = mix(cloud, shade, float3((0.23999999463558197021484375 * lowSun) * (1.0 - lit)));
        cloud += (_179.uSunGlow.xyz * (((0.36000001430511474609375 * lowSun) * rim) * (0.23000000417232513427734375 + broad)));
        sky = mix(sky, _179.uSkyHigh.xyz, float3(((0.1599999964237213134765625 * lowSun) * smoothstep(0.070000000298023223876953125, 0.560000002384185791015625, above)) * (1.0 - broad)));
    }
    float opacity = _179.uParams2.x * mix(0.910000026226043701171875, 0.560000002384185791015625, noon);
    sky = mix(sky, cloud, float3(fast::clamp((mask + wisp) * opacity, 0.0, 1.0)));
    if (storm > 0.001000000047497451305389404296875)
    {
        float deck = ((above + (0.01400000043213367462158203125 * sin(time * 0.032999999821186065673828125))) + (0.0529999993741512298583984375 * ray.x)) - (0.0309999994933605194091796875 * ray.z);
        float3 horizon = mix(_179.uSkyLow.xyz, _179.uCloudColor.xyz, float3(smoothstep(0.0, 0.11200000345706939697265625, above)));
        float3 ceiling = mix(_179.uCloudColor.xyz * 0.709999978542327880859375, _179.uSkyHigh.xyz, float3(smoothstep(0.04500000178813934326171875, 0.4600000083446502685546875, above)));
        float3 overcast = mix(horizon, ceiling, float3(smoothstep(0.0350000001490116119384765625, 0.162000000476837158203125, deck)));
        overcast *= (1.0 + (((0.560000002384185791015625 - d) * 0.519999980926513671875) * height));
        overcast += (_179.uSunGlow.xyz * ((0.3499999940395355224609375 * broad) + (0.119999997317790985107421875 * exp2((-abs(deck - 0.0599999986588954925537109375)) * 25.0))));
        sky = mix(sky, overcast, float3(storm));
    }
    out.outColor = float4(sky, 1.0);
    return out;
}

