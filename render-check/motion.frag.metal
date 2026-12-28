#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct FxaaUBO
{
    float4 uParams;
    float4 uFilters;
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
float4 sampleTone(thread const float2& uv, texture2d<float> uTone, sampler uToneSmplr, constant FxaaUBO& _38)
{
    float4 s = uTone.sample(uToneSmplr, uv);
    if (_38.uFilters.x > 0.5)
    {
        s.w = dot(s.xyz, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625));
    }
    return s;
}

static inline __attribute__((always_inline))
float edgeLuma(thread const float2& uv, texture2d<float> uTone, sampler uToneSmplr, constant FxaaUBO& _38)
{
    float4 s = uTone.sample(uToneSmplr, uv, level(0.0));
    if (_38.uFilters.x > 0.5)
    {
        return dot(s.xyz, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625));
    }
    return s.w;
}

static inline __attribute__((always_inline))
float2 endpoint(thread const float2& uv, thread const float2& stepUV, thread const float& mid, thread const float& limit, thread const float4& steps, texture2d<float> uTone, sampler uToneSmplr, constant FxaaUBO& _38)
{
    float2 param = uv + (stepUV * steps.x);
    float2 param_1 = uv + (stepUV * steps.y);
    float2 param_2 = uv + (stepUV * steps.z);
    float3 delta = float3(edgeLuma(param, uTone, uToneSmplr, _38), edgeLuma(param_1, uTone, uToneSmplr, _38), edgeLuma(param_2, uTone, uToneSmplr, _38)) - float3(mid);
    bool3 hit = abs(delta) >= float3(limit);
    float2 _125;
    if (hit.x)
    {
        _125 = float2(steps.x, delta.x);
    }
    else
    {
        float2 _136;
        if (hit.y)
        {
            _136 = float2(steps.y, delta.y);
        }
        else
        {
            float2 _147;
            if (hit.z)
            {
                _147 = float2(steps.z, delta.z);
            }
            else
            {
                _147 = float2(steps.w, 0.0);
            }
            _136 = _147;
        }
        _125 = _136;
    }
    return _125;
}

fragment main0_out main0(main0_in in [[stage_in]], constant FxaaUBO& _38 [[buffer(0)]], texture2d<float> uTone [[texture(0)]], sampler uToneSmplr [[sampler(0)]])
{
    main0_out out = {};
    float2 param = in.vUv;
    float4 center = sampleTone(param, uTone, uToneSmplr, _38);
    bool _173 = _38.uParams.z < 0.5;
    bool _179;
    if (_173)
    {
        _179 = _38.uParams.w == 0.0;
    }
    else
    {
        _179 = _173;
    }
    bool _185;
    if (_179)
    {
        _185 = _38.uFilters.y == 0.0;
    }
    else
    {
        _185 = _179;
    }
    if (_185)
    {
        out.outColor = float4(center.xyz, 1.0);
        return out;
    }
    float2 d = _38.uParams.xy;
    float2 param_1 = in.vUv - d;
    float4 nw = sampleTone(param_1, uTone, uToneSmplr, _38);
    float2 param_2 = in.vUv + float2(d.x, -d.y);
    float4 ne = sampleTone(param_2, uTone, uToneSmplr, _38);
    float2 param_3 = in.vUv + float2(-d.x, d.y);
    float4 sw = sampleTone(param_3, uTone, uToneSmplr, _38);
    float2 param_4 = in.vUv + d;
    float4 se = sampleTone(param_4, uTone, uToneSmplr, _38);
    float lo = fast::min(center.w, fast::min(fast::min(nw.w, ne.w), fast::min(sw.w, se.w)));
    float hi = fast::max(center.w, fast::max(fast::max(nw.w, ne.w), fast::max(sw.w, se.w)));
    float contrast = hi - lo;
    float4 mean = (((nw + ne) + sw) + se) * 0.25;
    float3 detail = center.xyz - mean.xyz;
    float3 value = center.xyz;
    bool refine = _38.uParams.z >= 2.5;
    float _297;
    if (refine)
    {
        _297 = fast::max(0.01400000043213367462158203125, 0.07500000298023223876953125 * hi);
    }
    else
    {
        _297 = fast::max(0.0240000002086162567138671875, 0.115000002086162567138671875 * hi);
    }
    float threshold = _297;
    if ((_38.uParams.z > 1.5) && (contrast > threshold))
    {
        float2 tangent = float2(((nw.w + ne.w) - sw.w) - se.w, ((ne.w + se.w) - nw.w) - sw.w);
        float2 magnitude = abs(tangent);
        float softness = fast::max(0.01200000010430812835693359375, mean.w * 0.056000001728534698486328125);
        float2 span = tangent / float2(fast::min(magnitude.x, magnitude.y) + softness);
        bool ultra = _38.uParams.z > 3.5;
        float2 offset = (fast::clamp(span, float2(-5.0), float2(5.0)) * d) * (ultra ? 0.17000000178813934326171875 : 0.2700000107288360595703125);
        float3 along = (uTone.sample(uToneSmplr, (in.vUv - offset), level(0.0)).xyz + uTone.sample(uToneSmplr, (in.vUv + offset), level(0.0)).xyz) * 0.5;
        if (ultra)
        {
            float2 outer = (fast::clamp(span, float2(-5.0), float2(5.0)) * d) * 0.38999998569488525390625;
            float3 wide = (uTone.sample(uToneSmplr, (in.vUv - outer), level(0.0)).xyz + uTone.sample(uToneSmplr, (in.vUv + outer), level(0.0)).xyz) * 0.5;
            along = mix(along, wide, float3(0.4600000083446502685546875));
        }
        float edge = smoothstep(0.0500000007450580596923828125, 0.85000002384185791015625, fast::max(magnitude.x, magnitude.y) / contrast);
        float _444;
        if (ultra)
        {
            _444 = 0.829999983310699462890625 - (0.2899999916553497314453125 * _38.uParams.w);
        }
        else
        {
            _444 = 0.689999997615814208984375 - (0.12999999523162841796875 * _38.uParams.w);
        }
        float strength = _444;
        value = mix(center.xyz - (detail * ((ultra ? 0.37999999523162841796875 : 0.310000002384185791015625) * (1.0 - edge))), along, float3(edge * strength));
    }
    else
    {
        bool _482 = _38.uParams.z > 0.5;
        bool _488;
        if (_482)
        {
            _488 = _38.uParams.z < 1.5;
        }
        else
        {
            _488 = _482;
        }
        bool _498;
        if (_488)
        {
            _498 = contrast > fast::max(0.0350000001490116119384765625, 0.1500000059604644775390625 * hi);
        }
        else
        {
            _498 = _488;
        }
        if (_498)
        {
            float axis = fast::max(abs(((nw.w + ne.w) - sw.w) - se.w), abs(((ne.w + se.w) - nw.w) - sw.w));
            value -= (detail * ((0.2599999904632568359375 - (0.119999997317790985107421875 * _38.uParams.w)) * (1.0 - (0.75 * smoothstep(1.0, 2.0, axis / contrast)))));
        }
    }
    if (refine && (contrast > threshold))
    {
        bool ultra_1 = _38.uParams.z > 3.5;
        float2 param_5 = in.vUv - float2(0.0, d.y);
        float n = edgeLuma(param_5, uTone, uToneSmplr, _38);
        float2 param_6 = in.vUv + float2(0.0, d.y);
        float s = edgeLuma(param_6, uTone, uToneSmplr, _38);
        float2 param_7 = in.vUv - float2(d.x, 0.0);
        float w = edgeLuma(param_7, uTone, uToneSmplr, _38);
        float2 param_8 = in.vUv + float2(d.x, 0.0);
        float e = edgeLuma(param_8, uTone, uToneSmplr, _38);
        float h = (abs((nw.w + sw.w) - (2.0 * w)) + (2.0 * abs((n + s) - (2.0 * center.w)))) + abs((ne.w + se.w) - (2.0 * e));
        float v = (abs((nw.w + ne.w) - (2.0 * n)) + (2.0 * abs((w + e) - (2.0 * center.w)))) + abs((sw.w + se.w) - (2.0 * s));
        bool horizontal = h >= v;
        float2 _655;
        if (horizontal)
        {
            _655 = float2(n, s);
        }
        else
        {
            _655 = float2(w, e);
        }
        float2 pair = _655 - float2(center.w);
        bool negative = abs(pair.x) >= abs(pair.y);
        float _680;
        if (negative)
        {
            _680 = pair.x;
        }
        else
        {
            _680 = pair.y;
        }
        float gradient = _680;
        float2 _691;
        if (horizontal)
        {
            _691 = float2(0.0, d.y);
        }
        else
        {
            _691 = float2(d.x, 0.0);
        }
        float2 normal = _691 * (negative ? (-1.0) : 1.0);
        float2 _708;
        if (horizontal)
        {
            _708 = float2(d.x, 0.0);
        }
        else
        {
            _708 = float2(0.0, d.y);
        }
        float2 tangent_1 = _708;
        float shift = 0.0;
        if (abs(gradient) > (0.1500000059604644775390625 * contrast))
        {
            float2 origin = in.vUv + (normal * 0.5);
            float mid = center.w + (0.5 * gradient);
            float limit = 0.25 * abs(gradient);
            float2 param_9 = origin;
            float2 param_10 = -tangent_1;
            float param_11 = mid;
            float param_12 = limit;
            float4 param_13 = float4(1.0, 2.0, 3.5, 5.5);
            float2 a = endpoint(param_9, param_10, param_11, param_12, param_13, uTone, uToneSmplr, _38);
            float2 param_14 = origin;
            float2 param_15 = tangent_1;
            float param_16 = mid;
            float param_17 = limit;
            float4 param_18 = float4(1.0, 2.0, 3.5, 5.5);
            float2 b = endpoint(param_14, param_15, param_16, param_17, param_18, uTone, uToneSmplr, _38);
            if (ultra_1)
            {
                if (a.x == 5.5)
                {
                    float2 param_19 = origin;
                    float2 param_20 = -tangent_1;
                    float param_21 = mid;
                    float param_22 = limit;
                    float4 param_23 = float4(5.5, 8.5, 13.0, 17.0);
                    a = endpoint(param_19, param_20, param_21, param_22, param_23, uTone, uToneSmplr, _38);
                }
                if (b.x == 5.5)
                {
                    float2 param_24 = origin;
                    float2 param_25 = tangent_1;
                    float param_26 = mid;
                    float param_27 = limit;
                    float4 param_28 = float4(5.5, 8.5, 13.0, 17.0);
                    b = endpoint(param_24, param_25, param_26, param_27, param_28, uTone, uToneSmplr, _38);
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
        shift = fast::max(shift, 0.3499999940395355224609375 * coverage) * (1.0 - (0.5 * _38.uParams.w));
        float3 boundary = uTone.sample(uToneSmplr, (in.vUv + (normal * shift)), level(0.0)).xyz;
        value = mix(value, boundary, float3((ultra_1 ? 0.4199999868869781494140625 : 0.23000000417232513427734375) * (1.0 - (0.579999983310699462890625 * _38.uParams.w))));
    }
    value += fast::clamp(detail * (0.100000001490116119384765625 * _38.uParams.w), float3(-0.02700000070035457611083984375), float3(0.02700000070035457611083984375));
    if (_38.uFilters.y > 0.0)
    {
        float2 second = abs(float2(nw.w + se.w, ne.w + sw.w) - float2(2.0 * center.w));
        float impulse = smoothstep(0.070000000298023223876953125, 0.449999988079071044921875, fast::min(second.x, second.y));
        value = mix(value, mean.xyz, float3((0.23999999463558197021484375 * _38.uFilters.y) * impulse));
    }
    out.outColor = float4(value, 1.0);
    return out;
}

