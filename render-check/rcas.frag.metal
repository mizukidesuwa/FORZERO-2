#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _136
{
    float2 _m0;
    float _m1;
};

struct main0_out
{
    float4 m_708 [[color(0)]];
};

fragment main0_out main0(constant _136& _138 [[buffer(0)]], texture2d<float> _128 [[texture(0)]], sampler _128Smplr [[sampler(0)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    int2 _865 = int2(uint2(gl_FragCoord.xy));
    float4 _1240 = _128.sample(_128Smplr, ((float2(_865 + int2(0, -1)) + float2(0.5)) * _138._m0), level(0.0));
    float4 _1251 = _128.sample(_128Smplr, ((float2(_865 + int2(-1, 0)) + float2(0.5)) * _138._m0), level(0.0));
    float4 _1262 = _128.sample(_128Smplr, ((float2(_865) + float2(0.5)) * _138._m0), level(0.0));
    float4 _1273 = _128.sample(_128Smplr, ((float2(_865 + int2(1, 0)) + float2(0.5)) * _138._m0), level(0.0));
    float4 _1284 = _128.sample(_128Smplr, ((float2(_865 + int2(0, 1)) + float2(0.5)) * _138._m0), level(0.0));
    float _886 = _1240.x;
    float _888 = _1240.y;
    float _890 = _1240.z;
    float _892 = _1251.x;
    float _894 = _1251.y;
    float _896 = _1251.z;
    float _898 = _1262.x;
    float _900 = _1262.y;
    float _902 = _1262.z;
    float _904 = _1273.x;
    float _906 = _1273.y;
    float _908 = _1273.z;
    float _910 = _1284.x;
    float _912 = _1284.y;
    float _914 = _1284.z;
    float _958 = fma(_890, 0.5, fma(_886, 0.5, _888));
    float _967 = fma(_896, 0.5, fma(_892, 0.5, _894));
    float _976 = fma(_902, 0.5, fma(_898, 0.5, _900));
    float _985 = fma(_908, 0.5, fma(_904, 0.5, _906));
    float _994 = fma(_914, 0.5, fma(_910, 0.5, _912));
    float _1028 = fast::max(fast::max(_958, fast::max(_967, _976)), fast::max(_985, _994)) - fast::min(fast::min(_958, fast::min(_967, _976)), fast::min(_985, _994));
    float _1369 = as_type<float>(2129764351u - as_type<uint>(_1028));
    float _1042 = fast::min(fast::min(_886, fast::min(_892, _904)), _910);
    float _1048 = fast::min(fast::min(_888, fast::min(_894, _906)), _912);
    float _1054 = fast::min(fast::min(_890, fast::min(_896, _908)), _914);
    float _1060 = fast::max(fast::max(_886, fast::max(_892, _904)), _910);
    float _1066 = fast::max(fast::max(_888, fast::max(_894, _906)), _912);
    float _1072 = fast::max(fast::max(_890, fast::max(_896, _908)), _914);
    float _1165 = (fast::max(-0.1875, fast::min(fast::max(fast::max(-(fast::min(_1042, _898) * (0.25 / _1060)), (1.0 - fast::max(_1060, _898)) * (1.0 / fma(4.0, _1042, -4.0))), fast::max(fast::max(-(fast::min(_1048, _900) * (0.25 / _1066)), (1.0 - fast::max(_1066, _900)) * (1.0 / fma(4.0, _1048, -4.0))), fast::max(-(fast::min(_1054, _902) * (0.25 / _1072)), (1.0 - fast::max(_1072, _902)) * (1.0 / fma(4.0, _1054, -4.0))))), 0.0)) * as_type<float>(as_type<uint>(exp2(-_138._m1)))) * fma(-0.5, fast::clamp(abs(fma(0.25, ((_958 + _967) + _985) + _994, -_976)) * (_1369 * fma(-_1369, _1028, 2.0)), 0.0, 1.0), 1.0);
    float _1170 = fma(4.0, _1165, 1.0);
    float _1546 = as_type<float>(2129764351u - as_type<uint>(_1170));
    float _1554 = _1546 * fma(-_1546, _1170, 2.0);
    out.m_708 = float4(fma(_1165, ((_886 + _892) + _910) + _904, _898) * _1554, fma(_1165, ((_888 + _894) + _912) + _906, _900) * _1554, fma(_1165, ((_890 + _896) + _914) + _908, _902) * _1554, 1.0);
    return out;
}

