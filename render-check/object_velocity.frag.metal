#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float2 m_46 [[color(0)]];
};

struct main0_in
{
    float3 m_21 [[user(locn0)]];
    float3 m_10 [[user(locn1)]];
    float2 m_54 [[user(locn2), flat]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    bool _17 = in.m_10.z <= 0.0;
    bool _25;
    if (!_17)
    {
        _25 = in.m_21.z <= 0.0;
    }
    else
    {
        _25 = _17;
    }
    if (_25)
    {
        discard_fragment();
    }
    out.m_46 = fast::clamp((in.m_10.xy / float2(in.m_10.z)) - (in.m_21.xy / float2(in.m_21.z)), float2(-2.0), float2(2.0)) * in.m_54;
    return out;
}

