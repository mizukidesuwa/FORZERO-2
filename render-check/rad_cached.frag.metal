#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct RadInjectUBO
{
    float4 uSun;
    float4 uKey;
    float4 uSky;
    float4 uParams;
};

struct main0_out
{
    float4 outDirect [[color(0)]];
    float4 outDiffuse [[color(1)]];
};

static inline __attribute__((always_inline))
int3 probe(thread float4& gl_FragCoord)
{
    int2 xy = int2(gl_FragCoord.xy);
    return int3(spvSMod(xy.x, 64), (xy.x / 64) + ((xy.y / 64) * 4), spvSMod(xy.y, 64));
}

static inline __attribute__((always_inline))
int2 atlasPixel(thread const int3& p)
{
    return p.xz + (int2(spvSMod(p.y, 4), p.y / 4) * int2(64));
}

static inline __attribute__((always_inline))
float4 readCell(texture2d<float> tex, sampler texSmplr, thread const int3& p)
{
    bool _78 = any(p < int3(0));
    bool _87;
    if (!_78)
    {
        _87 = any(p >= int3(64, 16, 64));
    }
    else
    {
        _87 = _78;
    }
    if (_87)
    {
        return float4(0.0);
    }
    int3 param = p;
    return tex.read(uint2(atlasPixel(param)), 0);
}

fragment main0_out main0(constant RadInjectUBO& _132 [[buffer(0)]], texture2d<float> uGrid [[texture(0)]], texture2d<float> uGround [[texture(1)]], texture2d<float> uVisibility [[texture(2)]], sampler uGridSmplr [[sampler(0)]], sampler uGroundSmplr [[sampler(1)]], sampler uVisibilitySmplr [[sampler(2)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    int3 p = probe(gl_FragCoord);
    int3 param = p;
    float4 surface = readCell(uGrid, uGridSmplr, param);
    float4 soil = uGround.sample(uGroundSmplr, ((float2(p.xz) + float2(0.5)) / float2(64.0)), level(0.0));
    float height = ((soil.w - 0.5) * 128.0) + _132.uParams.x;
    bool _142 = soil.w > 0.0;
    bool _153;
    if (_142)
    {
        _153 = int(floor(height / 4.0)) == p.y;
    }
    else
    {
        _153 = _142;
    }
    bool road = _153;
    if ((surface.w == 0.0) && (!road))
    {
        out.outDirect = float4(0.0);
        out.outDiffuse = float4(0.0);
        return out;
    }
    bool lamp = surface.w > 0.949999988079071044921875;
    float _175;
    if (surface.w == 0.0)
    {
        _175 = 1.0;
    }
    else
    {
        float _181;
        if (lamp)
        {
            _181 = 0.119999997317790985107421875;
        }
        else
        {
            _181 = (surface.w < 0.4199999868869781494140625) ? 0.4199999868869781494140625 : 0.910000026226043701171875;
        }
        _175 = _181;
    }
    float alpha = _175;
    float3 _200;
    if (surface.w == 0.0)
    {
        _200 = soil.xyz;
    }
    else
    {
        _200 = surface.xyz;
    }
    float3 color = _200;
    float3 albedo = color * color;
    float3 sunDir = _132.uSun.xyz;
    float shade = 1.0;
    float _247;
    for (int i = 1; i <= 5; i++)
    {
        int3 q = p + int3(round((sunDir * float(i)) * 1.39999997615814208984375));
        int3 param_1 = q;
        float k = readCell(uGrid, uGridSmplr, param_1).w;
        if (k > 0.4199999868869781494140625)
        {
            _247 = 0.189999997615814208984375;
        }
        else
        {
            _247 = (k > 0.0) ? 0.7400000095367431640625 : 1.0;
        }
        shade *= _247;
    }
    int3 param_2 = p + int3(0, 1, 0);
    float open = 1.0 - (0.7599999904632568359375 * step(0.4199999868869781494140625, readCell(uGrid, uGridSmplr, param_2).w));
    int3 param_3 = p;
    float4 _packed = readCell(uVisibility, uVisibilitySmplr, param_3);
    if (all(_packed > float4(0.0)))
    {
        float4 visibility = fast::clamp(((_packed * 255.0) - float4(1.0)) / float4(254.0), float4(0.0), float4(1.0));
        float4 dir = fast::max(float4(sunDir.x, -sunDir.x, sunDir.z, -sunDir.z), float4(0.0));
        float light = dot(visibility, dir) / fast::max(0.001000000047497451305389404296875, dot(dir, float4(1.0)));
        float horizon = 1.0 - fast::clamp(sunDir.y, 0.0, 1.0);
        shade *= mix(1.0, light, 0.7599999904632568359375 * horizon);
        float side = dot(visibility, float4(0.25));
        open *= mix(1.0, side, 0.540000021457672119140625 * (1.0 - smoothstep(0.180000007152557373046875, 0.75, side)));
    }
    float _349;
    if (road)
    {
        _349 = sunDir.y;
    }
    else
    {
        _349 = 0.189999997615814208984375 + (0.449999988079071044921875 * length(sunDir.xz));
    }
    float facing = _349;
    float3 reflected = albedo * ((_132.uSky.xyz * (0.2199999988079071044921875 + (0.589999973773956298828125 * open))) + ((_132.uKey.xyz * shade) * facing));
    float _388;
    if (surface.w > 0.7200000286102294921875)
    {
        float _397;
        if (surface.w > 0.85000002384185791015625)
        {
            _397 = 1.0 - _132.uParams.w;
        }
        else
        {
            _397 = 1.0;
        }
        _388 = _132.uParams.y * _397;
    }
    else
    {
        _388 = 0.0;
    }
    float room = _388;
    float3 _410;
    if (lamp)
    {
        _410 = float3(1.0, 0.519999980926513671875, 0.180000007152557373046875) * _132.uParams.z;
    }
    else
    {
        _410 = float3(0.4799999892711639404296875, 0.23000000417232513427734375, 0.07999999821186065673828125) * room;
    }
    float3 emission = _410;
    out.outDirect = float4(sqrt(fast::clamp((reflected + emission) * 0.5, float3(0.0), float3(1.0))), alpha);
    out.outDiffuse = float4(color, alpha);
    return out;
}

