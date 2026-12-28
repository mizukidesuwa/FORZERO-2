#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _90
{
    float4x4 _m0;
    float4x4 _m1;
    float4x4 _m2;
    float4x4 _m3;
    float4x4 _m4;
    float4 _m5;
    float4 _m6;
    float4 _m7;
};

struct main0_out
{
    float3 m_141 [[user(locn0)]];
    float3 m_148 [[user(locn1)]];
    float2 m_156 [[user(locn2)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 m_99 [[attribute(0)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant _90& _92 [[buffer(0)]])
{
    main0_out out = {};
    float3 _293;
    if (_92._m5.w > 0.0)
    {
        float _183 = dot(in.m_99.xy, _92._m5.xy) + _92._m5.z;
        _293 = float3(in.m_99.xy + (_92._m5.xy * fast::max(_92._m5.w - _183, 0.0)), in.m_99.z * fma(0.1599999964237213134765625 * (1.0 - smoothstep(0.0, 0.0350000001490116119384765625, _183)), fast::min(_92._m5.w * 83.33333587646484375, 1.0), 1.0));
    }
    else
    {
        _293 = in.m_99;
    }
    float4 _112 = _92._m3 * float4(_293, 1.0);
    out.gl_Position = _92._m0 * _112;
    float3 _294;
    if (_92._m6.w > 0.0)
    {
        float _238 = dot(in.m_99.xy, _92._m6.xy) + _92._m6.z;
        _294 = float3(in.m_99.xy + (_92._m6.xy * fast::max(_92._m6.w - _238, 0.0)), in.m_99.z * fma(0.1599999964237213134765625 * (1.0 - smoothstep(0.0, 0.0350000001490116119384765625, _238)), fast::min(_92._m6.w * 83.33333587646484375, 1.0), 1.0));
    }
    else
    {
        _294 = in.m_99;
    }
    out.m_141 = (_92._m1 * _112).xyw;
    out.m_148 = (_92._m2 * (_92._m4 * float4(_294, 1.0))).xyw;
    out.m_156 = _92._m7.xy;
    return out;
}

