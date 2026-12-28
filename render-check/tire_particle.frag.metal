#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct ParticleFragUBO
{
    float4 uFill;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vCorner [[user(locn0)]];
    float vFade [[user(locn1)]];
    float vKind [[user(locn2), flat]];
    float vSeed [[user(locn3), flat]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant ParticleFragUBO& _27 [[buffer(0)]])
{
    main0_out out = {};
    float d2 = dot(in.vCorner, in.vCorner);
    float rim = 1.0 - smoothstep(0.23999999463558197021484375, 1.0, d2);
    float3 fill = _27.uFill.xyz;
    if (in.vKind < 1.5)
    {
        float soft = 0.62000000476837158203125 + (0.37999999523162841796875 * sqrt(fast::max(0.0, 1.0 - d2)));
        float facet = smoothstep(-0.64999997615814208984375, 0.699999988079071044921875, in.vCorner.y + (0.37999999523162841796875 * in.vCorner.x));
        float3 dirt = mix(float3(0.300000011920928955078125, 0.189999997615814208984375, 0.104999996721744537353515625), float3(0.699999988079071044921875, 0.5099999904632568359375, 0.2899999916553497314453125), float3(facet));
        out.outColor = float4((dirt * fill) * soft, (rim * in.vFade) * (0.189999997615814208984375 + (in.vSeed * 0.180000007152557373046875)));
    }
    else
    {
        if (in.vKind < 2.5)
        {
            float mist = exp((-d2) * 3.099999904632568359375) * rim;
            out.outColor = float4(fill * float3(0.7599999904632568359375, 0.810000002384185791015625, 0.85000002384185791015625), (mist * in.vFade) * (0.1599999964237213134765625 + (in.vSeed * 0.0900000035762786865234375)));
        }
        else
        {
            if (in.vKind < 3.5)
            {
                float angular = 1.0 - smoothstep(0.550000011920928955078125, 0.730000019073486328125, fast::max(abs(in.vCorner.x + (in.vCorner.y * 0.37000000476837158203125)), abs(in.vCorner.y)));
                out.outColor = float4(mix(float3(0.2199999988079071044921875, 0.1500000059604644775390625, 0.100000001490116119384765625), float3(0.63999998569488525390625, 0.5099999904632568359375, 0.37999999523162841796875), float3(step(-0.180000007152557373046875, in.vCorner.y))) * fill, (angular * in.vFade) * 0.819999992847442626953125);
            }
            else
            {
                out.outColor = float4(fill * float3(0.86000001430511474609375, 0.910000026226043701171875, 0.949999988079071044921875), (rim * in.vFade) * 0.4799999892711639404296875);
            }
        }
    }
    return out;
}

