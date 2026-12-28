#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct Studio
{
    float4x4 projection;
    float4 mount;
    float4 paint;
    float4 rotation;
};

struct main0_out
{
    float3 studioNormal [[user(locn0)]];
    float3 base [[user(locn1)]];
    float2 surface [[user(locn2)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float3 color [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant Studio& _19 [[buffer(0)]])
{
    main0_out out = {};
    out.gl_Position = _19.projection * float4(in.position + _19.mount.xyz, 1.0);
    out.studioNormal = float3((_19.rotation.x * in.normal.x) - (_19.rotation.y * in.normal.z), in.normal.y, (_19.rotation.y * in.normal.x) + (_19.rotation.x * in.normal.z));
    out.base = in.color;
    if ((_19.paint.w * _19.rotation.w) > 0.5)
    {
        float mask = 1.0 - smoothstep(0.14000000059604644775390625, 0.319999992847442626953125, distance(in.color, float3(0.16099999845027923583984375, 0.4550000131130218505859375, 0.426999986171722412109375)));
        out.base = mix(in.color, _19.paint.xyz * fast::clamp(dot(in.color, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625)) / 0.3639020025730133056640625, 0.64999997615814208984375, 1.35000002384185791015625), float3(mask));
    }
    float _125;
    if (_19.mount.w > 1.5)
    {
        _125 = smoothstep(0.810000002384185791015625, 0.910000026226043701171875, length(in.position.xy) / _19.rotation.z);
    }
    else
    {
        _125 = 0.0;
    }
    float tyre = _125;
    out.surface = float2(fast::min(_19.mount.w, 1.0) * (1.0 - tyre), tyre);
    return out;
}

