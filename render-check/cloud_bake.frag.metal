#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct CloudBakeUBO
{
    float4 uDomain;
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
float hash(thread const float2& p)
{
    float3 q = fract(float3(p.xyx) * 0.103100001811981201171875);
    q += float3(dot(q, q.yzx + float3(33.3300018310546875)));
    return fract((q.x + q.y) * q.z);
}

static inline __attribute__((always_inline))
float _noise(thread const float2& p)
{
    float2 i = floor(p);
    float2 f = fract(p);
    float2 s = (f * f) * (float2(3.0) - (f * 2.0));
    float2 param = i;
    float2 param_1 = i + float2(1.0, 0.0);
    float2 param_2 = i + float2(0.0, 1.0);
    float2 param_3 = i + float2(1.0);
    return mix(mix(hash(param), hash(param_1), s.x), mix(hash(param_2), hash(param_3), s.x), s.y);
}

static inline __attribute__((always_inline))
float cloudDensity(thread const float2& cloud)
{
    float2 param = cloud;
    float2 param_1 = cloud * 2.38000011444091796875;
    float2 param_2 = cloud * 5.13000011444091796875;
    float2 param_3 = cloud * 11.770000457763671875;
    return (((_noise(param) * 0.589999973773956298828125) + (_noise(param_1) * 0.2599999904632568359375)) + (_noise(param_2) * 0.104999996721744537353515625)) + (_noise(param_3) * 0.04500000178813934326171875);
}

fragment main0_out main0(main0_in in [[stage_in]], constant CloudBakeUBO& _140 [[buffer(0)]])
{
    main0_out out = {};
    float2 param = _140.uDomain.xy + (in.vUv * _140.uDomain.zw);
    float d = cloudDensity(param);
    out.outColor = float4(d, 0.0, 0.0, 1.0);
    return out;
}

