#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _33
{
    float4 _m0;
};

struct main0_out
{
    float4 m_103 [[color(0)]];
};

struct main0_in
{
    float2 m_148 [[user(locn0)]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant _33& _35 [[buffer(0)]], texture2d<float> _119 [[texture(0)]], texture2d<float> _62 [[texture(1)]], sampler _119Smplr [[sampler(0)]], sampler _62Smplr [[sampler(1)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    do
    {
        int2 _70 = int2(_62.get_width(), _62.get_height()) - int2(1);
        int2 _85 = int2(int(_35._m0.z));
        int2 _89 = clamp(int2(gl_FragCoord.xy) * _85, int2(0), _70);
        float4 _94 = _62.read(uint2(_89), 0);
        float _95 = _94.x;
        if (_95 <= 9.9999997473787516355514526367188e-05)
        {
            out.m_103 = float4(1.0);
            break;
        }
        float _242 = _35._m0.x * _35._m0.y;
        float _247 = _35._m0.y - _35._m0.x;
        float _250 = _242 / fma(_95, _247, _35._m0.x);
        if (_250 > 92.0)
        {
            out.m_103 = float4(1.0);
            break;
        }
        float2 _123 = float2(int2(_119.get_width(), _119.get_height()));
        float _192 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(-1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _335 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(0, -1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _385 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(1, -1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _439 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(-1, 0) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _533 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(1, 0) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _590 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(-1, 1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _637 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(0, 1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _684 = exp(abs((_242 / fma(_62.read(uint2(clamp(_89 + (int2(1) * _85), int2(0), _70)), 0).x, _247, _35._m0.x)) - _250) * (-1.39999997615814208984375));
        float _212 = fma(_119.sample(_119Smplr, (in.m_148 + (float2(1.0) / _123))).x, _684, fma(_119.sample(_119Smplr, (in.m_148 + (float2(0.0, 1.0) / _123))).x, _637, fma(_119.sample(_119Smplr, (in.m_148 + (float2(-1.0, 1.0) / _123))).x, _590, fma(_119.sample(_119Smplr, (in.m_148 + (float2(1.0, 0.0) / _123))).x, _533, fma(_119.sample(_119Smplr, in.m_148).x, 1.0, fma(_119.sample(_119Smplr, (in.m_148 + (float2(-1.0, 0.0) / _123))).x, _439, fma(_119.sample(_119Smplr, (in.m_148 + (float2(1.0, -1.0) / _123))).x, _385, fma(_119.sample(_119Smplr, (in.m_148 + (float2(-1.0) / _123))).x, _192, _119.sample(_119Smplr, (in.m_148 + (float2(0.0, -1.0) / _123))).x * _335)))))))) / fast::max((((((((_192 + _335) + _385) + _439) + 1.0) + _533) + _590) + _637) + _684, 9.9999997473787516355514526367188e-05);
        out.m_103 = float4(_212, _212, _212, 1.0);
        break;
    } while(false);
    return out;
}

