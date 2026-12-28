#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float vAlpha [[user(locn0)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    out.outColor = float4(0.7400000095367431640625, 0.819999992847442626953125, 0.87999999523162841796875, in.vAlpha);
    return out;
}

