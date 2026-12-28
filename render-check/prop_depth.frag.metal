#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_in
{
    float2 m_61 [[user(locn8), flat]];
};

fragment void main0(main0_in in [[stage_in]], float4 gl_FragCoord [[position]])
{
    bool _122;
    do
    {
        if (in.m_61.x >= 1.0)
        {
            _122 = true;
            break;
        }
        float _120 = fract(52.98291778564453125 * fract(dot(gl_FragCoord.xy, float2(0.067110560834407806396484375, 0.005837149918079376220703125))));
        bool _121;
        if (in.m_61.x < 0.0)
        {
            _121 = _120 >= (1.0 + in.m_61.x);
        }
        else
        {
            _121 = _120 < in.m_61.x;
        }
        _122 = _121;
        break;
    } while(false);
    if (!_122)
    {
        discard_fragment();
    }
}

