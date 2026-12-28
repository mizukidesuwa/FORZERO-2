#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct BloomUpUBO
{
    float4 uTexelBlend;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vUv [[user(locn0)]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant BloomUpUBO& _13 [[buffer(0)]], texture2d<float> uSource [[texture(0)]], texture2d<float> uDetail [[texture(1)]], sampler uSourceSmplr [[sampler(0)]], sampler uDetailSmplr [[sampler(1)]])
{
    main0_out out = {};
    float2 t = _13.uTexelBlend.xy;
    float3 sum = uSource.sample(uSourceSmplr, (in.vUv + float2((-t.x) * 2.0, 0.0))).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + float2(t.x * 2.0, 0.0))).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + float2(0.0, (-t.y) * 2.0))).xyz;
    sum += uSource.sample(uSourceSmplr, (in.vUv + float2(0.0, t.y * 2.0))).xyz;
    sum += (uSource.sample(uSourceSmplr, (in.vUv + float2(-t.x, -t.y))).xyz * 2.0);
    sum += (uSource.sample(uSourceSmplr, (in.vUv + float2(t.x, -t.y))).xyz * 2.0);
    sum += (uSource.sample(uSourceSmplr, (in.vUv + float2(-t.x, t.y))).xyz * 2.0);
    sum += (uSource.sample(uSourceSmplr, (in.vUv + float2(t.x, t.y))).xyz * 2.0);
    float3 base = uDetail.sample(uDetailSmplr, in.vUv).xyz;
    out.outColor = float4(mix(base, sum / float3(12.0), float3(_13.uTexelBlend.z)), 1.0);
    return out;
}

