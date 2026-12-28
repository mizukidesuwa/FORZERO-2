#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

fragment main0_out main0()
{
    main0_out out = {};
    out.outColor = float4(0.790000021457672119140625, 0.949999988079071044921875, 1.0, 0.449999988079071044921875);
    return out;
}

