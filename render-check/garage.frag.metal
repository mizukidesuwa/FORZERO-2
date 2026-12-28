#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float3 studioNormal [[user(locn0)]];
    float3 base [[user(locn1)]];
    float2 surface [[user(locn2)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    float3 n = in.studioNormal * rsqrt(fast::max(dot(in.studioNormal, in.studioNormal), 9.9999999747524270787835121154785e-07));
    float3 eye = float3(-0.1993814408779144287109375, 0.11962886154651641845703125, 0.972592413425445556640625);
    if (dot(n, eye) < 0.0)
    {
        n = -n;
    }
    float3 key = float3(-0.4907390177249908447265625, 0.71380221843719482421875, 0.4996615350246429443359375);
    float edge = 1.0 - fast::max(dot(n, eye), 0.0);
    float light = (0.699999988079071044921875 + (0.119999997317790985107421875 * n.y)) + (0.37999999523162841796875 * fast::max(dot(n, key), 0.0));
    float metal = in.surface.x;
    float tyre = in.surface.y;
    float shine = powr(fast::max(dot(n, fast::normalize(eye + key)), 0.0), (56.0 + (30.0 * metal)) - (48.0 * tyre));
    float amount = (0.189999997615814208984375 + (0.23999999463558197021484375 * metal)) - (0.1599999964237213134765625 * tyre);
    float3 reflected = (float3(0.87999999523162841796875, 0.939999997615814208984375, 1.0) * amount) * (shine + ((0.4799999892711639404296875 * edge) * edge));
    out.outColor = float4((in.base * light) + reflected, 1.0);
    return out;
}

