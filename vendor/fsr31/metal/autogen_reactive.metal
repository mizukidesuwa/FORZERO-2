#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct cbGenerateReactive_t
{
    float gen_reactive_scale;
    float gen_reactive_threshold;
    float gen_reactive_binaryValue;
    uint gen_reactive_flags;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

kernel void main0(constant cbGenerateReactive_t& cbGenerateReactive [[buffer(5)]], texture2d<float> r_input_opaque_only [[texture(0)]], texture2d<float> r_input_color_jittered [[texture(1)]], texture2d<float, access::write> rw_output_autoreactive [[texture(2)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint3 gl_LocalInvocationID [[thread_position_in_threadgroup]])
{
    int2 _169 = int2((gl_WorkGroupID.xy * uint2(8u)) + gl_LocalInvocationID.xy);
    float4 _278 = r_input_opaque_only.read(uint2(_169), 0);
    float3 _279 = _278.xyz;
    float4 _284 = r_input_color_jittered.read(uint2(_169), 0);
    float3 _285 = _284.xyz;
    float3 _474;
    float3 _475;
    if ((cbGenerateReactive.gen_reactive_flags & 1u) != 0u)
    {
        _475 = _285 / float3(fast::max(fast::max(0.0, _284.x), fast::max(_284.y, _284.z)) + 1.0);
        _474 = _279 / float3(fast::max(fast::max(0.0, _278.x), fast::max(_278.y, _278.z)) + 1.0);
    }
    else
    {
        _475 = _285;
        _474 = _279;
    }
    float3 _476;
    float3 _477;
    if ((cbGenerateReactive.gen_reactive_flags & 2u) != 0u)
    {
        _477 = _474 / float3(fast::max(6.099999882280826568603515625e-05, 1.0 - fast::max(_474.x, fast::max(_474.y, _474.z))));
        _476 = _475 / float3(fast::max(6.099999882280826568603515625e-05, 1.0 - fast::max(_475.x, fast::max(_475.y, _475.z))));
    }
    else
    {
        _477 = _474;
        _476 = _475;
    }
    float3 _205 = abs(_476 - _477);
    float _478;
    if ((cbGenerateReactive.gen_reactive_flags & 8u) != 0u)
    {
        _478 = fast::max(_205.x, fast::max(_205.y, _205.z));
    }
    else
    {
        _478 = length(_205);
    }
    float _226 = _478 * cbGenerateReactive.gen_reactive_scale;
    float _480;
    if ((cbGenerateReactive.gen_reactive_flags & 4u) != 0u)
    {
        float _479;
        if (_226 < cbGenerateReactive.gen_reactive_threshold)
        {
            _479 = 0.0;
        }
        else
        {
            _479 = cbGenerateReactive.gen_reactive_binaryValue;
        }
        _480 = _479;
    }
    else
    {
        _480 = _226;
    }
    rw_output_autoreactive.write(float4(_480, 0.0, 0.0, 0.0), uint2(_169));
}

