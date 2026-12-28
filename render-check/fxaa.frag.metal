#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct FxaaUBO
{
    float4 uParams;
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float2 vUv [[user(locn0)]];
};

static inline __attribute__((always_inline))
float edgeLuma(thread const float2& uv, texture2d<float> uTone, sampler uToneSmplr)
{
    float4 s = uTone.sample(uToneSmplr, uv, level(0.0));
    return s.w;
}

static inline __attribute__((always_inline))
float2 endpoint(thread const float2& uv, thread const float2& stepUV, thread const float& mid, thread const float& limit, thread const float4& steps, texture2d<float> uTone, sampler uToneSmplr)
{
    float2 param = uv + (stepUV * steps.x);
    float2 param_1 = uv + (stepUV * steps.y);
    float2 param_2 = uv + (stepUV * steps.z);
    float3 delta = float3(edgeLuma(param, uTone, uToneSmplr), edgeLuma(param_1, uTone, uToneSmplr), edgeLuma(param_2, uTone, uToneSmplr)) - float3(mid);
    bool3 hit = abs(delta) >= float3(limit);
    float2 _85;
    if (hit.x)
    {
        _85 = float2(steps.x, delta.x);
    }
    else
    {
        float2 _96;
        if (hit.y)
        {
            _96 = float2(steps.y, delta.y);
        }
        else
        {
            float2 _107;
            if (hit.z)
            {
                _107 = float2(steps.z, delta.z);
            }
            else
            {
                _107 = float2(steps.w, 0.0);
            }
            _96 = _107;
        }
        _85 = _96;
    }
    return _85;
}

fragment main0_out main0(main0_in in [[stage_in]], constant FxaaUBO& _132 [[buffer(0)]], texture2d<float> uTone [[texture(0)]], sampler uToneSmplr [[sampler(0)]])
{
    main0_out out = {};
    float4 center = uTone.sample(uToneSmplr, in.vUv);
    bool _139 = _132.uParams.z < 0.5;
    bool _145;
    if (_139)
    {
        _145 = _132.uParams.w == 0.0;
    }
    else
    {
        _145 = _139;
    }
    if (_145)
    {
        out.outColor = float4(center.xyz, 1.0);
        return out;
    }
    float2 d = _132.uParams.xy;
    float4 nw = uTone.sample(uToneSmplr, (in.vUv - d));
    float4 ne = uTone.sample(uToneSmplr, (in.vUv + float2(d.x, -d.y)));
    float4 sw = uTone.sample(uToneSmplr, (in.vUv + float2(-d.x, d.y)));
    float4 se = uTone.sample(uToneSmplr, (in.vUv + d));
    float lo = fast::min(center.w, fast::min(fast::min(nw.w, ne.w), fast::min(sw.w, se.w)));
    float hi = fast::max(center.w, fast::max(fast::max(nw.w, ne.w), fast::max(sw.w, se.w)));
    float contrast = hi - lo;
    float4 mean = (((nw + ne) + sw) + se) * 0.25;
    float3 detail = center.xyz - mean.xyz;
    float3 value = center.xyz;
    bool refine = _132.uParams.z >= 2.5;
    float _257;
    if (refine)
    {
        _257 = fast::max(0.01400000043213367462158203125, 0.07500000298023223876953125 * hi);
    }
    else
    {
        _257 = fast::max(0.0240000002086162567138671875, 0.115000002086162567138671875 * hi);
    }
    float threshold = _257;
    if ((_132.uParams.z > 1.5) && (contrast > threshold))
    {
        float2 tangent = float2(((nw.w + ne.w) - sw.w) - se.w, ((ne.w + se.w) - nw.w) - sw.w);
        float2 magnitude = abs(tangent);
        float softness = fast::max(0.01200000010430812835693359375, mean.w * 0.056000001728534698486328125);
        float2 span = tangent / float2(fast::min(magnitude.x, magnitude.y) + softness);
        bool ultra = _132.uParams.z > 3.5;
        float2 offset = (fast::clamp(span, float2(-5.0), float2(5.0)) * d) * (ultra ? 0.17000000178813934326171875 : 0.2700000107288360595703125);
        float3 along = (uTone.sample(uToneSmplr, (in.vUv - offset), level(0.0)).xyz + uTone.sample(uToneSmplr, (in.vUv + offset), level(0.0)).xyz) * 0.5;
        if (ultra)
        {
            float2 outer = (fast::clamp(span, float2(-5.0), float2(5.0)) * d) * 0.38999998569488525390625;
            float3 wide = (uTone.sample(uToneSmplr, (in.vUv - outer), level(0.0)).xyz + uTone.sample(uToneSmplr, (in.vUv + outer), level(0.0)).xyz) * 0.5;
            along = mix(along, wide, float3(0.4600000083446502685546875));
        }
        float edge = smoothstep(0.0500000007450580596923828125, 0.85000002384185791015625, fast::max(magnitude.x, magnitude.y) / contrast);
        float _404;
        if (ultra)
        {
            _404 = 0.829999983310699462890625 - (0.2899999916553497314453125 * _132.uParams.w);
        }
        else
        {
            _404 = 0.689999997615814208984375 - (0.12999999523162841796875 * _132.uParams.w);
        }
        float strength = _404;
        value = mix(center.xyz - (detail * ((ultra ? 0.37999999523162841796875 : 0.310000002384185791015625) * (1.0 - edge))), along, float3(edge * strength));
    }
    else
    {
        bool _442 = _132.uParams.z > 0.5;
        bool _448;
        if (_442)
        {
            _448 = _132.uParams.z < 1.5;
        }
        else
        {
            _448 = _442;
        }
        bool _458;
        if (_448)
        {
            _458 = contrast > fast::max(0.0350000001490116119384765625, 0.1500000059604644775390625 * hi);
        }
        else
        {
            _458 = _448;
        }
        if (_458)
        {
            float axis = fast::max(abs(((nw.w + ne.w) - sw.w) - se.w), abs(((ne.w + se.w) - nw.w) - sw.w));
            value -= (detail * ((0.2599999904632568359375 - (0.119999997317790985107421875 * _132.uParams.w)) * (1.0 - (0.75 * smoothstep(1.0, 2.0, axis / contrast)))));
        }
    }
    if (refine && (contrast > threshold))
    {
        bool ultra_1 = _132.uParams.z > 3.5;
        float2 param = in.vUv - float2(0.0, d.y);
        float n = edgeLuma(param, uTone, uToneSmplr);
        float2 param_1 = in.vUv + float2(0.0, d.y);
        float s = edgeLuma(param_1, uTone, uToneSmplr);
        float2 param_2 = in.vUv - float2(d.x, 0.0);
        float w = edgeLuma(param_2, uTone, uToneSmplr);
        float2 param_3 = in.vUv + float2(d.x, 0.0);
        float e = edgeLuma(param_3, uTone, uToneSmplr);
        float h = (abs((nw.w + sw.w) - (2.0 * w)) + (2.0 * abs((n + s) - (2.0 * center.w)))) + abs((ne.w + se.w) - (2.0 * e));
        float v = (abs((nw.w + ne.w) - (2.0 * n)) + (2.0 * abs((w + e) - (2.0 * center.w)))) + abs((sw.w + se.w) - (2.0 * s));
        bool horizontal = h >= v;
        float2 _615;
        if (horizontal)
        {
            _615 = float2(n, s);
        }
        else
        {
            _615 = float2(w, e);
        }
        float2 pair = _615 - float2(center.w);
        bool negative = abs(pair.x) >= abs(pair.y);
        float _640;
        if (negative)
        {
            _640 = pair.x;
        }
        else
        {
            _640 = pair.y;
        }
        float gradient = _640;
        float2 _651;
        if (horizontal)
        {
            _651 = float2(0.0, d.y);
        }
        else
        {
            _651 = float2(d.x, 0.0);
        }
        float2 normal = _651 * (negative ? (-1.0) : 1.0);
        float2 _668;
        if (horizontal)
        {
            _668 = float2(d.x, 0.0);
        }
        else
        {
            _668 = float2(0.0, d.y);
        }
        float2 tangent_1 = _668;
        float shift = 0.0;
        if (abs(gradient) > (0.1500000059604644775390625 * contrast))
        {
            float2 origin = in.vUv + (normal * 0.5);
            float mid = center.w + (0.5 * gradient);
            float limit = 0.25 * abs(gradient);
            float2 param_4 = origin;
            float2 param_5 = -tangent_1;
            float param_6 = mid;
            float param_7 = limit;
            float4 param_8 = float4(1.0, 2.0, 3.5, 5.5);
            float2 a = endpoint(param_4, param_5, param_6, param_7, param_8, uTone, uToneSmplr);
            float2 param_9 = origin;
            float2 param_10 = tangent_1;
            float param_11 = mid;
            float param_12 = limit;
            float4 param_13 = float4(1.0, 2.0, 3.5, 5.5);
            float2 b = endpoint(param_9, param_10, param_11, param_12, param_13, uTone, uToneSmplr);
            if (ultra_1)
            {
                if (a.x == 5.5)
                {
                    float2 param_14 = origin;
                    float2 param_15 = -tangent_1;
                    float param_16 = mid;
                    float param_17 = limit;
                    float4 param_18 = float4(5.5, 8.5, 13.0, 17.0);
                    a = endpoint(param_14, param_15, param_16, param_17, param_18, uTone, uToneSmplr);
                }
                if (b.x == 5.5)
                {
                    float2 param_19 = origin;
                    float2 param_20 = tangent_1;
                    float param_21 = mid;
                    float param_22 = limit;
                    float4 param_23 = float4(5.5, 8.5, 13.0, 17.0);
                    b = endpoint(param_19, param_20, param_21, param_22, param_23, uTone, uToneSmplr);
                }
            }
            float2 nearEnd = select(b, a, bool2(a.x < b.x));
            if ((nearEnd.y * gradient) > 0.0)
            {
                shift = 0.5 - (nearEnd.x / (a.x + b.x));
            }
        }
        float local = ((2.0 * (((n + s) + w) + e)) + (4.0 * mean.w)) / 12.0;
        float coverage = smoothstep(0.0500000007450580596923828125, 0.920000016689300537109375, abs(local - center.w) / contrast);
        shift = fast::max(shift, 0.3499999940395355224609375 * coverage) * (1.0 - (0.5 * _132.uParams.w));
        float3 boundary = uTone.sample(uToneSmplr, (in.vUv + (normal * shift)), level(0.0)).xyz;
        value = mix(value, boundary, float3((ultra_1 ? 0.4199999868869781494140625 : 0.23000000417232513427734375) * (1.0 - (0.579999983310699462890625 * _132.uParams.w))));
    }
    value += fast::clamp(detail * (0.100000001490116119384765625 * _132.uParams.w), float3(-0.02700000070035457611083984375), float3(0.02700000070035457611083984375));
    out.outColor = float4(value, 1.0);
    return out;
}

