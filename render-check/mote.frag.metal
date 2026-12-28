#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vCorner [[user(locn0)]];
    float vAlpha [[user(locn1)]];
    float vWarm [[user(locn2)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    float mask = smoothstep(1.0, 0.23999999463558197021484375, length(in.vCorner));
    float3 col = mix(float3(1.14999997615814208984375, 0.980000019073486328125, 0.680000007152557373046875), float3(1.10000002384185791015625, 0.839999973773956298828125, 0.87999999523162841796875), float3(step(0.800000011920928955078125, in.vWarm)));
    out.outColor = float4(col, in.vAlpha * mask);
    return out;
}

