#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct ToneUBO
{
    float4 uParams;
    float4 uAoParams;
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
float linearize(thread const float& d, constant ToneUBO& _90)
{
    float n = _90.uParams.z;
    float f = _90.uParams.w;
    float param = d;
    float param_1 = n;
    float param_2 = f;
    return sceneDistance(param, param_1, param_2);
}

static inline __attribute__((always_inline))
float3 focusFar(thread const float2& uv, thread const float3& center, constant ToneUBO& _90, texture2d<float> uSource, sampler uSourceSmplr, texture2d<float> uDepth, sampler uDepthSmplr)
{
    if (_90.uAoParams.y <= 0.001000000047497451305389404296875)
    {
        return center;
    }
    int2 sz = int2(uSource.get_width(), uSource.get_height());
    int2 dsz = int2(uDepth.get_width(), uDepth.get_height());
    int2 dpx = clamp(int2(uv * float2(dsz)), int2(0), dsz - int2(1));
    float depth = uDepth.read(uint2(dpx), 0).x;
    if (depth <= 0.0)
    {
        return center;
    }
    float param = depth;
    float z = linearize(param, _90);
    float amount = _90.uAoParams.y * smoothstep(38.0, 148.0, z);
    if (amount < 0.00999999977648258209228515625)
    {
        return center;
    }
    float2 scale = float2(1.0 / float(max(sz.x, 1)), 1.0 / float(max(sz.y, 1)));
    float2 radius = (scale * ((1.4500000476837158203125 * amount) / 900.0)) / float2(scale.y);
    float3 sum = center;
    float weight = 1.0;
    float2 dir = float2(1.0, 0.0);
    for (int i = 0; i < 8; i++)
    {
        float2 p = fast::clamp(uv + (radius * dir), float2(0.0), float2(1.0));
        int2 spx = clamp(int2(p * float2(dsz)), int2(0), dsz - int2(1));
        float param_1 = uDepth.read(uint2(spx), 0).x;
        float farWeight = smoothstep(23.0, 42.0, linearize(param_1, _90));
        sum += (uSource.sample(uSourceSmplr, p, level(0.0)).xyz * farWeight);
        weight += farWeight;
        dir = float2x2(float2(0.707107007503509521484375), float2(-0.707107007503509521484375, 0.707107007503509521484375)) * dir;
    }
    return sum / float3(weight);
}

static inline __attribute__((always_inline))
float3 agxContrast(thread const float3& x)
{
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return (((((((x4 * 15.5) * x2) - ((x4 * 40.1399993896484375) * x)) + (x4 * 31.95999908447265625)) - ((x2 * 6.868000030517578125) * x)) + (x2 * 0.4298000037670135498046875)) + (x * 0.119099996984004974365234375)) - float3(0.002319999970495700836181640625);
}

fragment main0_out main0(main0_in in [[stage_in]], constant ToneUBO& _90 [[buffer(0)]], texture2d<float> uSource [[texture(0)]], texture2d<float> uAo [[texture(1)]], texture2d<float> uBloom [[texture(2)]], texture2d<float> uDepth [[texture(3)]], sampler uSourceSmplr [[sampler(0)]], sampler uAoSmplr [[sampler(1)]], sampler uBloomSmplr [[sampler(2)]], sampler uDepthSmplr [[sampler(3)]])
{
    main0_out out = {};
    float3 hdr = uSource.sample(uSourceSmplr, in.vUv, level(0.0)).xyz;
    float2 param = in.vUv;
    float3 param_1 = hdr;
    hdr = focusFar(param, param_1, _90, uSource, uSourceSmplr, uDepth, uDepthSmplr);
    float _293;
    if (_90.uAoParams.x > 0.0)
    {
        _293 = uAo.sample(uAoSmplr, in.vUv, level(0.0)).x;
    }
    else
    {
        _293 = 1.0;
    }
    float ao = _293;
    float lumaHdr = dot(hdr, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
    float aoMix = mix(1.0, ao, _90.uAoParams.x * (1.0 - (0.3499999940395355224609375 * fast::clamp(lumaHdr, 0.0, 1.0))));
    hdr = (hdr * aoMix) + (uBloom.sample(uBloomSmplr, in.vUv).xyz * _90.uParams.y);
    hdr *= _90.uParams.x;
    float3 val = float3x3(float3(0.842479050159454345703125, 0.0423282422125339508056640625, 0.0423756539821624755859375), float3(0.0784336030483245849609375, 0.87846863269805908203125, 0.0784336030483245849609375), float3(0.079223744571208953857421875, 0.07916612923145294189453125, 0.8791429996490478515625)) * fast::max(hdr, float3(9.9999999747524270787835121154785e-07));
    val = fast::clamp(log2(val), float3(-12.47393035888671875), float3(4.026069164276123046875));
    val = (val + float3(12.47393035888671875)) / float3(16.5);
    float3 param_2 = val;
    float3 display = fast::clamp(float3x3(float3(1.19687902927398681640625, -0.0528968535363674163818359375, -0.0529716350138187408447265625), float3(-0.0980208814144134521484375, 1.1519031524658203125, -0.098043449223041534423828125), float3(-0.099029742181301116943359375, -0.098961174488067626953125, 1.1510736942291259765625)) * agxContrast(param_2), float3(0.0), float3(1.0));
    float lumaVal = dot(display, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
    float3 grade = ((display - float3(0.4799999892711639404296875)) * 0.37999999523162841796875) + ((display - float3(lumaVal)) * 0.23999999463558197021484375);
    float3 finalRgb = fast::clamp(display + ((display * (float3(1.0) - display)) * grade), float3(0.0), float3(1.0));
    float fxaaLuma = dot(finalRgb, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625));
    out.outColor = float4(finalRgb, fxaaLuma);
    return out;
}

