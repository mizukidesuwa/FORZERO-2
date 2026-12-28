#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 m_9 [[color(0)]];
};

struct main0_in
{
    float m_15 [[user(locn0)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    out.m_9 = float4(1.0, 0.0, 0.0, fast::min(0.89999997615814208984375, 8.0 * in.m_15));
    return out;
}

