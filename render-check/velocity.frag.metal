#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _28
{
    float4x4 _m0;
    float2 _m1;
    float _m2;
    float _m3;
};

struct main0_out
{
    float2 m_90 [[color(0)]];
};

fragment main0_out main0(constant _28& _30 [[buffer(0)]], texture2d<float> _13 [[texture(0)]], sampler _13Smplr [[sampler(0)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    float2 _20 = float2(int2(_13.get_width(), _13.get_height()));
    float2 _37 = (gl_FragCoord.xy - _30._m1) / _20;
    float4 _54 = _13.read(uint2(int2(gl_FragCoord.xy)), 0);
    float _57 = _54.x;
    float _121;
    if (_57 > 0.0)
    {
        _121 = mix(_30._m3, _30._m2, _57);
    }
    else
    {
        _121 = 0.0;
    }
    float4 _88 = _30._m0 * float4((_37 - float2(0.5)) * float2(2.0, -2.0), 1.0, _121);
    out.m_90 = float2(0.0);
    float _94 = _88.w;
    if (_94 > 0.0)
    {
        out.m_90 = fast::clamp((fma(_88.xy / float2(_94), float2(0.5, -0.5), float2(0.5)) - _37) * _20, -_20, _20);
    }
    return out;
}

