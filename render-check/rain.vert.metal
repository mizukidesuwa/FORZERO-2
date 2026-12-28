#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

// Implementation of the GLSL mod() function, which is slightly different than Metal fmod()
template<typename Tx, typename Ty>
inline Tx mod(Tx x, Ty y)
{
    return x - y * floor(x / y);
}

struct RainUBO
{
    float4x4 uVp;
    float4 uEyeTime;
    float4 uWind;
};

struct main0_out
{
    float vAlpha [[user(locn0)]];
    float4 gl_Position [[position]];
};

static inline __attribute__((always_inline))
float hash1(thread const float& n)
{
    return fract(sin(n) * 43758.546875);
}

vertex main0_out main0(constant RainUBO& _77 [[buffer(0)]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    int id = int(gl_VertexIndex) >> 1;
    int end = int(gl_VertexIndex) & 1;
    float fi = float(id);
    float3 span = float3(28.0, 14.0, 28.0);
    float param = fi * 1.16999995708465576171875;
    float param_1 = fi * 2.730000019073486328125;
    float param_2 = fi * 4.309999942779541015625;
    float3 seed = float3(hash1(param), hash1(param_1), hash1(param_2));
    float3 drift = float3(-2.2000000476837158203125, (-14.6000003814697265625) - (seed.z * 3.5), 1.2000000476837158203125);
    float3 relative = mod(((seed * span) + (drift * _77.uEyeTime.w)) - _77.uEyeTime.xyz, span) - (span * 0.5);
    float3 _102 = drift;
    float2 _104 = _102.xz + (_77.uWind.xy * 0.680000007152557373046875);
    drift.x = _104.x;
    drift.z = _104.y;
    float _115 = relative.y;
    float3 _121 = relative;
    float2 _123 = _121.xz + ((_77.uWind.xy * (_115 / drift.y)) * 0.680000007152557373046875);
    relative.x = _123.x;
    relative.z = _123.y;
    float3 _128 = relative;
    float2 _140 = mod(_128.xz + (span.xz * 0.5), span.xz) - (span.xz * 0.5);
    relative.x = _140.x;
    relative.z = _140.y;
    float3 _154;
    if (end == 1)
    {
        _154 = drift * (0.01400000043213367462158203125 + (0.01200000010430812835693359375 * seed.y));
    }
    else
    {
        _154 = float3(0.0);
    }
    float3 pos = (_77.uEyeTime.xyz + relative) + _154;
    float d = length(relative);
    out.vAlpha = (((1.0 - smoothstep(9.0, 13.0, d)) * smoothstep(1.60000002384185791015625, 3.7000000476837158203125, d)) * (0.078000001609325408935546875 + (0.0949999988079071044921875 * seed.x))) * ((end == 1) ? 1.0 : 0.23999999463558197021484375);
    out.gl_Position = _77.uVp * float4(pos, 1.0);
    return out;
}

