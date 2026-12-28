#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

template<typename T, uint Num>
struct spvUnsafeArray
{
    T elements[Num ? Num : 1];
    
    thread T& operator [] (size_t pos) thread
    {
        return elements[pos];
    }
    constexpr const thread T& operator [] (size_t pos) const thread
    {
        return elements[pos];
    }
    
    device T& operator [] (size_t pos) device
    {
        return elements[pos];
    }
    constexpr const device T& operator [] (size_t pos) const device
    {
        return elements[pos];
    }
    
    constexpr const constant T& operator [] (size_t pos) const constant
    {
        return elements[pos];
    }
    
    threadgroup T& operator [] (size_t pos) threadgroup
    {
        return elements[pos];
    }
    constexpr const threadgroup T& operator [] (size_t pos) const threadgroup
    {
        return elements[pos];
    }
};

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

struct cbFSR3UPSCALER_t
{
    int2 iRenderSize;
    int2 iPreviousFrameRenderSize;
    int2 iUpscaleSize;
    int2 iPreviousFrameUpscaleSize;
    int2 iMaxRenderSize;
    int2 iMaxUpscaleSize;
    float4 fDeviceToViewDepth;
    float2 fJitter;
    float2 fPreviousFrameJitter;
    float2 fMotionVectorScale;
    float2 fDownscaleFactor;
    float2 fMotionVectorJitterCancellation;
    float fTanHalfFOV;
    float fJitterSequenceLength;
    float fDeltaTime;
    float fDeltaPreExposure;
    float fViewSpaceToMetersFactor;
    float fFrameIndex;
    float fVelocityFactor;
    float fReactivenessScale;
    float fShadingChangeScale;
    float fAccumulationAddedPerFrame;
    float fMinDisocclusionAccumulation;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float _7212 = {};
constant float3 _7215 = {};

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(12)]], texture2d<float> r_input_exposure [[texture(0)]], texture2d<float> r_dilated_reactive_masks [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_internal_upscaled_color [[texture(3)]], texture2d<float> r_farthest_depth_mip1 [[texture(5)]], texture2d<float> r_luma_instability [[texture(7)]], texture2d<float> r_input_color_jittered [[texture(8)]], texture2d<float, access::write> rw_internal_upscaled_color [[texture(9)]], texture2d<float, access::write> rw_upscaled_output [[texture(10)]], texture2d<float, access::read_write> rw_new_locks [[texture(11)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _2239 = int2(gl_GlobalInvocationID.xy);
    float2 _2371 = float2(_2239) + float2(0.5);
    float2 _2374 = _2371 / float2(cbFSR3Upscaler.iUpscaleSize);
    float2 _2380 = float2(cbFSR3Upscaler.iRenderSize);
    float2 _2382 = _2374 + (cbFSR3Upscaler.fJitter / _2380);
    float2 _2498 = _2380 - float2(0.5);
    float2 _2504 = float2(cbFSR3Upscaler.iMaxRenderSize);
    float2 _2524 = _2374 * _2380;
    float2 _2537 = r_dilated_motion_vectors.read(uint2(int2(_2524)), 0).xy;
    float _2542 = length(_2537 * float2(3840.0, 2160.0));
    float2 _2549 = _2374 + _2537;
    float _2558 = _2549.x;
    bool _2559 = _2558 >= 0.0;
    bool _2565;
    if (_2559)
    {
        _2565 = _2558 <= 1.0;
    }
    else
    {
        _2565 = _2559;
    }
    bool _2577;
    if (_2565)
    {
        float _2568 = _2549.y;
        bool _2569 = _2568 >= 0.0;
        bool _2575;
        if (_2569)
        {
            _2575 = _2568 <= 1.0;
        }
        else
        {
            _2575 = _2569;
        }
        _2577 = _2575;
    }
    else
    {
        _2577 = _2565;
    }
    float2 _2647 = float2(cbFSR3Upscaler.iRenderSize / int2(2));
    bool _2426;
    if (_2577)
    {
        _2426 = 0.0 == cbFSR3Upscaler.fFrameIndex;
    }
    else
    {
        _2426 = !_2577;
    }
    float4 _2688 = r_dilated_reactive_masks.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2382 * _2380, _2498)) / _2504), level(0.0));
    float _2692 = fast::clamp(_2688.x, 0.0, 1.0);
    float _2696 = fast::clamp(_2688.y, 0.0, 1.0);
    float _2700 = fast::clamp(_2688.z, 0.0, 1.0);
    float _2704 = fast::clamp(_2688.w, 0.0, 1.0);
    float _2455 = _2704 * float(round(_2704 * 100.0) > 1.0);
    bool _2288;
    if (_2577)
    {
        _2288 = !_2426;
    }
    else
    {
        _2288 = _2577;
    }
    float _7264;
    float3 _7266;
    if (_2288)
    {
        float2 _2760 = (_2549 * float2(cbFSR3Upscaler.iPreviousFrameUpscaleSize)) - float2(0.5);
        float2 _2793 = fract(_2760);
        int2 _2783 = int2(floor(float2(fast::max(0.0, fast::min(float(cbFSR3Upscaler.iPreviousFrameUpscaleSize.x - 1), _2760.x)), fast::max(0.0, fast::min(float(cbFSR3Upscaler.iPreviousFrameUpscaleSize.y - 1), _2760.y)))));
        int2 _2975 = _2783 + int2(-1);
        int _2978 = cbFSR3Upscaler.iPreviousFrameUpscaleSize.x - 2;
        int _2986 = cbFSR3Upscaler.iPreviousFrameUpscaleSize.y - 2;
        int2 _3036 = _2783 + int2(0, -1);
        int2 _3097 = _2783 + int2(1, -1);
        int2 _3158 = _2783 + int2(2, -1);
        int2 _3219 = _2783 + int2(-1, 0);
        float4 _3327 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_2783.x, _2978)), max(1, min(_2783.y, _2986)))), 0);
        int2 _3341 = _2783 + int2(1, 0);
        float4 _3388 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3341.x, _2978)), max(1, min(_3341.y, _2986)))), 0);
        int2 _3402 = _2783 + int2(2, 0);
        int2 _3463 = _2783 + int2(-1, 1);
        int2 _3524 = _2783 + int2(0, 1);
        float4 _3571 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3524.x, _2978)), max(1, min(_3524.y, _2986)))), 0);
        int2 _3585 = _2783 + int2(1);
        float4 _3632 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3585.x, _2978)), max(1, min(_3585.y, _2986)))), 0);
        int2 _3646 = _2783 + int2(2, 1);
        int2 _3707 = _2783 + int2(-1, 2);
        int2 _3768 = _2783 + int2(0, 2);
        int2 _3829 = _2783 + int2(1, 2);
        int2 _3890 = _2783 + int2(2);
        float _3987 = _2793.x;
        float _4126 = fast::min(abs((-1.0) - _3987), 2.0);
        bool _4132 = abs(_4126) < 6.099999882280826568603515625e-05;
        float _7237;
        if (_4132)
        {
            _7237 = 1.0;
        }
        else
        {
            float _4136 = 3.1415927410125732421875 * _4126;
            float _4142 = 1.57079637050628662109375 * _4126;
            _7237 = (sin(_4136) / _4136) * (sin(_4142) / _4142);
        }
        float _4164 = fast::min(abs(-_3987), 2.0);
        bool _4170 = abs(_4164) < 6.099999882280826568603515625e-05;
        float _7238;
        if (_4170)
        {
            _7238 = 1.0;
        }
        else
        {
            float _4174 = 3.1415927410125732421875 * _4164;
            float _4180 = 1.57079637050628662109375 * _4164;
            _7238 = (sin(_4174) / _4174) * (sin(_4180) / _4180);
        }
        float _4202 = fast::min(abs(1.0 - _3987), 2.0);
        bool _4208 = abs(_4202) < 6.099999882280826568603515625e-05;
        float _7239;
        if (_4208)
        {
            _7239 = 1.0;
        }
        else
        {
            float _4212 = 3.1415927410125732421875 * _4202;
            float _4218 = 1.57079637050628662109375 * _4202;
            _7239 = (sin(_4212) / _4212) * (sin(_4218) / _4218);
        }
        float _4240 = fast::min(abs(2.0 - _3987), 2.0);
        bool _4246 = abs(_4240) < 6.099999882280826568603515625e-05;
        float _7240;
        if (_4246)
        {
            _7240 = 1.0;
        }
        else
        {
            float _4250 = 3.1415927410125732421875 * _4240;
            float _4256 = 1.57079637050628662109375 * _4240;
            _7240 = (sin(_4250) / _4250) * (sin(_4256) / _4256);
        }
        float _7241;
        if (_4132)
        {
            _7241 = 1.0;
        }
        else
        {
            float _4334 = 3.1415927410125732421875 * _4126;
            float _4340 = 1.57079637050628662109375 * _4126;
            _7241 = (sin(_4334) / _4334) * (sin(_4340) / _4340);
        }
        float _7242;
        if (_4170)
        {
            _7242 = 1.0;
        }
        else
        {
            float _4372 = 3.1415927410125732421875 * _4164;
            float _4378 = 1.57079637050628662109375 * _4164;
            _7242 = (sin(_4372) / _4372) * (sin(_4378) / _4378);
        }
        float _7243;
        if (_4208)
        {
            _7243 = 1.0;
        }
        else
        {
            float _4410 = 3.1415927410125732421875 * _4202;
            float _4416 = 1.57079637050628662109375 * _4202;
            _7243 = (sin(_4410) / _4410) * (sin(_4416) / _4416);
        }
        float _7244;
        if (_4246)
        {
            _7244 = 1.0;
        }
        else
        {
            float _4448 = 3.1415927410125732421875 * _4240;
            float _4454 = 1.57079637050628662109375 * _4240;
            _7244 = (sin(_4448) / _4448) * (sin(_4454) / _4454);
        }
        float _7245;
        if (_4132)
        {
            _7245 = 1.0;
        }
        else
        {
            float _4532 = 3.1415927410125732421875 * _4126;
            float _4538 = 1.57079637050628662109375 * _4126;
            _7245 = (sin(_4532) / _4532) * (sin(_4538) / _4538);
        }
        float _7246;
        if (_4170)
        {
            _7246 = 1.0;
        }
        else
        {
            float _4570 = 3.1415927410125732421875 * _4164;
            float _4576 = 1.57079637050628662109375 * _4164;
            _7246 = (sin(_4570) / _4570) * (sin(_4576) / _4576);
        }
        float _7247;
        if (_4208)
        {
            _7247 = 1.0;
        }
        else
        {
            float _4608 = 3.1415927410125732421875 * _4202;
            float _4614 = 1.57079637050628662109375 * _4202;
            _7247 = (sin(_4608) / _4608) * (sin(_4614) / _4614);
        }
        float _7248;
        if (_4246)
        {
            _7248 = 1.0;
        }
        else
        {
            float _4646 = 3.1415927410125732421875 * _4240;
            float _4652 = 1.57079637050628662109375 * _4240;
            _7248 = (sin(_4646) / _4646) * (sin(_4652) / _4652);
        }
        float _7249;
        if (_4132)
        {
            _7249 = 1.0;
        }
        else
        {
            float _4730 = 3.1415927410125732421875 * _4126;
            float _4736 = 1.57079637050628662109375 * _4126;
            _7249 = (sin(_4730) / _4730) * (sin(_4736) / _4736);
        }
        float _7250;
        if (_4170)
        {
            _7250 = 1.0;
        }
        else
        {
            float _4768 = 3.1415927410125732421875 * _4164;
            float _4774 = 1.57079637050628662109375 * _4164;
            _7250 = (sin(_4768) / _4768) * (sin(_4774) / _4774);
        }
        float _7251;
        if (_4208)
        {
            _7251 = 1.0;
        }
        else
        {
            float _4806 = 3.1415927410125732421875 * _4202;
            float _4812 = 1.57079637050628662109375 * _4202;
            _7251 = (sin(_4806) / _4806) * (sin(_4812) / _4812);
        }
        float _7252;
        if (_4246)
        {
            _7252 = 1.0;
        }
        else
        {
            float _4844 = 3.1415927410125732421875 * _4240;
            float _4850 = 1.57079637050628662109375 * _4240;
            _7252 = (sin(_4844) / _4844) * (sin(_4850) / _4850);
        }
        float _4027 = _2793.y;
        float _4918 = fast::min(abs((-1.0) - _4027), 2.0);
        float _7253;
        if (abs(_4918) < 6.099999882280826568603515625e-05)
        {
            _7253 = 1.0;
        }
        else
        {
            float _4928 = 3.1415927410125732421875 * _4918;
            float _4934 = 1.57079637050628662109375 * _4918;
            _7253 = (sin(_4928) / _4928) * (sin(_4934) / _4934);
        }
        float _4956 = fast::min(abs(-_4027), 2.0);
        float _7254;
        if (abs(_4956) < 6.099999882280826568603515625e-05)
        {
            _7254 = 1.0;
        }
        else
        {
            float _4966 = 3.1415927410125732421875 * _4956;
            float _4972 = 1.57079637050628662109375 * _4956;
            _7254 = (sin(_4966) / _4966) * (sin(_4972) / _4972);
        }
        float _4994 = fast::min(abs(1.0 - _4027), 2.0);
        float _7255;
        if (abs(_4994) < 6.099999882280826568603515625e-05)
        {
            _7255 = 1.0;
        }
        else
        {
            float _5004 = 3.1415927410125732421875 * _4994;
            float _5010 = 1.57079637050628662109375 * _4994;
            _7255 = (sin(_5004) / _5004) * (sin(_5010) / _5010);
        }
        float _5032 = fast::min(abs(2.0 - _4027), 2.0);
        float _7256;
        if (abs(_5032) < 6.099999882280826568603515625e-05)
        {
            _7256 = 1.0;
        }
        else
        {
            float _5042 = 3.1415927410125732421875 * _5032;
            float _5048 = 1.57079637050628662109375 * _5032;
            _7256 = (sin(_5042) / _5042) * (sin(_5048) / _5048);
        }
        float4 _4890 = (((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_2975.x, _2978)), max(1, min(_2975.y, _2986)))), 0) * _7237) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3036.x, _2978)), max(1, min(_3036.y, _2986)))), 0) * _7238)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3097.x, _2978)), max(1, min(_3097.y, _2986)))), 0) * _7239)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3158.x, _2978)), max(1, min(_3158.y, _2986)))), 0) * _7240)) / float4(((_7237 + _7238) + _7239) + _7240)) * _7253) + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3219.x, _2978)), max(1, min(_3219.y, _2986)))), 0) * _7241) + (_3327 * _7242)) + (_3388 * _7243)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3402.x, _2978)), max(1, min(_3402.y, _2986)))), 0) * _7244)) / float4(((_7241 + _7242) + _7243) + _7244)) * _7254)) + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3463.x, _2978)), max(1, min(_3463.y, _2986)))), 0) * _7245) + (_3571 * _7246)) + (_3632 * _7247)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3646.x, _2978)), max(1, min(_3646.y, _2986)))), 0) * _7248)) / float4(((_7245 + _7246) + _7247) + _7248)) * _7255);
        spvUnsafeArray<float4, 4> _4037 = spvUnsafeArray<float4, 4>({ _3327, _3388, _3571, _3632 });
        spvUnsafeArray<float4, 4> _3968 = _4037;
        float4 _7259;
        float4 _7260;
        _7260 = _3968[0];
        _7259 = _3968[0];
        for (int _7257 = 1; _7257 < 4; )
        {
            _7260 = fast::max(_7260, _3968[_7257]);
            _7259 = fast::min(_7259, _3968[_7257]);
            _7257++;
            continue;
        }
        float4 _4064 = fast::clamp((_4890 + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3707.x, _2978)), max(1, min(_3707.y, _2986)))), 0) * _7249) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3768.x, _2978)), max(1, min(_3768.y, _2986)))), 0) * _7250)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3829.x, _2978)), max(1, min(_3829.y, _2986)))), 0) * _7251)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3890.x, _2978)), max(1, min(_3890.y, _2986)))), 0) * _7252)) / float4(((_7249 + _7250) + _7251) + _7252)) * _7256)) / float4(((_7253 + _7254) + _7255) + _7256), _7259, _7260);
        float4 _5074 = r_input_exposure.read(uint2(int2(0)), 0);
        float _5075 = _5074.x;
        float3 _2724 = (_4064.xyz * cbFSR3Upscaler.fDeltaPreExposure) * ((_5075 == 0.0) ? 1.0 : _5075);
        float _5085 = _2724.x;
        float _5089 = 0.5 * _2724.y;
        float _5092 = _2724.z;
        float _5093 = 0.25 * _5092;
        _7266 = float3(((0.25 * _5085) + _5089) + _5093, 0.5 * (_5085 - _5092), (((-0.25) * _5085) + _5089) - _5093);
        _7264 = _4064.w;
    }
    else
    {
        _7266 = float3(0.0);
        _7264 = 0.0;
    }
    float _5225 = fast::max(fast::clamp(_2700, 0.0, 1.0), fast::max(_2692, _2696));
    float _5230 = fast::max(0.0, (_7264 * float(!_2426)) - (_5225 * 2.0));
    spvImageFence(rw_new_locks);
    float2 _5203 = _2374 - _2537;
    float _5272 = _5203.x;
    bool _5273 = _5272 >= 0.0;
    bool _5279;
    if (_5273)
    {
        _5279 = _5272 <= 1.0;
    }
    else
    {
        _5279 = _5273;
    }
    bool _5291;
    if (_5279)
    {
        float _5282 = _5203.y;
        bool _5283 = _5282 >= 0.0;
        bool _5289;
        if (_5283)
        {
            _5289 = _5282 <= 1.0;
        }
        else
        {
            _5289 = _5283;
        }
        _5291 = _5289;
    }
    else
    {
        _5291 = _5279;
    }
    float _5338 = fast::min(_2455, mix(_2455, 0.1500000059604644775390625, fast::clamp(fast::max(0.0, (_2542 * cbFSR3Upscaler.fVelocityFactor) * 2.0), 0.0, 1.0)));
    float2 _5405 = _2371 * cbFSR3Upscaler.fDownscaleFactor;
    int2 _5408 = int2(floor(_5405));
    float2 _5413 = (float2(_5408) + float2(0.5)) - cbFSR3Upscaler.fJitter;
    float2 _5416 = _5413 - _5405;
    bool _5421 = _5413.x > _5405.x;
    bool _5428 = _5413.y > _5405.y;
    int2 _7478 = int2(_5421 ? (-2) : (-1), _5428 ? (-2) : (-1));
    float2 _5442 = float2(_7478);
    bool _5444 = _2455 == 0.0;
    spvUnsafeArray<float3, 9> _5360;
    int _7407;
    for (int _7308 = 0, _7408 = 0; _7308 < 3; _7308++, _7408 = _7407)
    {
        _7407 = _7408;
        int _5485;
        for (int _7400 = 0; _7400 < 3; _7407 = _5485, _7400++)
        {
            int _7402;
            if (_5421)
            {
                _7402 = 3 - _7400;
            }
            else
            {
                _7402 = _7400;
            }
            int _7404;
            if (_5428)
            {
                _7404 = 3 - _7308;
            }
            else
            {
                _7404 = _7308;
            }
            int2 _5476 = (_5408 + _7478) + int2(_7402, _7404);
            float4 _5753 = r_input_exposure.read(uint2(int2(0)), 0);
            float _5754 = _5753.x;
            float3 _5734 = fast::max(float3(0.0), r_input_color_jittered.read(uint2(int2(max(0, min(_5476.x, (cbFSR3Upscaler.iRenderSize.x - 1))), max(0, min(_5476.y, (cbFSR3Upscaler.iRenderSize.y - 1))))), 0).xyz) * ((_5754 == 0.0) ? 1.0 : _5754);
            float _5764 = _5734.x;
            float _5768 = 0.5 * _5734.y;
            float _5771 = _5734.z;
            float _5772 = 0.25 * _5771;
            _5360[_7407] = float3(((0.25 * _5764) + _5768) + _5772, 0.5 * (_5764 - _5771), (((-0.25) * _5764) + _5768) - _5772);
            _5485 = _7407 + 1;
        }
    }
    float _5816 = fast::min(1.9900000095367431640625, 1.0 + ((float2(1.0) / cbFSR3Upscaler.fDownscaleFactor) - float2(1.0)).x);
    float _5841 = mix(fast::max(1.0, (1.0 + _5816) * 0.300000011920928955078125), _5816, fast::min(1.0 - (_2696 * 0.5), fast::min(1.0 - _2700, fast::clamp(_5338 * 5.0, 0.0, 1.0))));
    float _7311;
    float3 _7313;
    float3 _7315;
    float3 _7317;
    float3 _7319;
    float _7325;
    float3 _7328;
    _7328 = float3(0.0);
    _7325 = 0.0;
    _7319 = _7215;
    _7317 = _7215;
    _7315 = _7215;
    _7313 = _7215;
    _7311 = _7212;
    int _7359;
    float3 _7363;
    float _7366;
    float _7376;
    float3 _7380;
    float3 _7384;
    float3 _7388;
    float3 _7392;
    for (int _7310 = 0, _7360 = 0; _7310 < 3; _7328 = _7363, _7325 = _7366, _7319 = _7392, _7317 = _7388, _7315 = _7384, _7313 = _7380, _7311 = _7376, _7310++, _7360 = _7359)
    {
        _7392 = _7319;
        _7388 = _7317;
        _7384 = _7315;
        _7380 = _7313;
        _7376 = _7311;
        _7366 = _7325;
        _7363 = _7328;
        _7359 = _7360;
        int _5606;
        float _7393;
        float3 _7394;
        float3 _7395;
        float3 _7396;
        float3 _7397;
        float3 _7453;
        float _7455;
        for (int _7352 = 0; _7352 < 3; _7392 = _7397, _7388 = _7396, _7384 = _7395, _7380 = _7394, _7376 = _7393, _7366 = _7455, _7363 = _7453, _7359 = _5606, _7352++)
        {
            int _7354;
            if (_5421)
            {
                _7354 = 3 - _7352;
            }
            else
            {
                _7354 = _7352;
            }
            int _7356;
            if (_5428)
            {
                _7356 = 3 - _7310;
            }
            else
            {
                _7356 = _7310;
            }
            int2 _5542 = int2(_7354, _7356);
            float2 _5549 = _5416 + (_5442 + float2(_5542));
            float _5558 = float(all(uint2((_5408 + _7478) + _5542) < uint2(cbFSR3Upscaler.iRenderSize)));
            if (!_5444)
            {
                float2 _5862 = _5549 * float2(_5841);
                float _5881 = fast::min(dot(_5862, _5862), 4.0);
                float _5888 = (0.4000000059604644775390625 * _5881) - 1.0;
                float _5891 = (0.25 * _5881) - 1.0;
                float _5566 = _5558 * ((((1.5625 * _5888) * _5888) - 0.5625) * (_5891 * _5891));
                _7455 = _7366 + _5566;
                _7453 = _7363 + (_5360[_7359] * _5566);
            }
            else
            {
                _7455 = _7366;
                _7453 = _7363;
            }
            float _5589 = exp((-2.2999999523162841796875) * dot(_5549, _5549)) * _5558;
            if ((_7310 == 0) && (_7352 == 0))
            {
                float3 _5943 = _5360[_7359] * _5589;
                _7397 = _5943;
                _7396 = _5360[_7359] * _5943;
                _7395 = _5360[_7359];
                _7394 = _5360[_7359];
                _7393 = _5589;
            }
            else
            {
                float3 _5922 = _5360[_7359] * _5589;
                _7397 = _7392 + _5922;
                _7396 = _7388 + (_5360[_7359] * _5922);
                _7395 = fast::min(_7384, _5360[_7359]);
                _7394 = fast::max(_7380, _5360[_7359]);
                _7393 = _7376 + _5589;
            }
            _5606 = _7359 + 1;
        }
    }
    float3 _5978 = float3((abs(_7311) > 1.1754943508222875079687365372222e-38) ? _7311 : 1.0);
    float3 _5979 = _7319 / _5978;
    float _5626 = _7325 * float(_7325 > 6.099999882280826568603515625e-05);
    float _7336;
    float3 _7338;
    if (_5626 > 6.099999882280826568603515625e-05)
    {
        _7338 = fast::clamp(_7328 / float3(_5626), _7315, _7313);
        _7336 = _5626 * 0.04625000059604644775390625;
    }
    else
    {
        _7338 = _7328;
        _7336 = _5626;
    }
    float _7488 = _5444 ? 1.0 : _7336;
    float _7489 = _5444 ? 0.0 : _5338;
    float3 _6071 = (sqrt(abs((_7317 / _5978) - (_5979 * _5979))) * float3(1.7000000476837158203125, 1.0, 1.0)) * mix(3.0, 1.0, fast::max(fast::clamp(_2542 * 0.0500000007450580596923828125, 0.0, 1.0), fast::max(fast::clamp(0.75 - (r_farthest_depth_mip1.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2382 * _2647, _2647 - float2(0.5))) / float2(int2(r_farthest_depth_mip1.get_width(), r_farthest_depth_mip1.get_height()))), level(0.0)).x * 0.0500000007450580596923828125), 0.0, 1.0), fast::max(1.0 - _2455, fast::max(powr(_2692, 0.5), _2700)))));
    float3 _6080 = (_7266 - _5979) / fast::max(_6071, float3(1.19299997436428384389728307724e-07));
    float3 _7348;
    if (length(_6080) > 1.0)
    {
        _7348 = mix((fast::normalize(_6080) * _6071) + _5979, _7266, float3(fast::clamp((fast::max(r_luma_instability.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2524, _2498)) / _2504), level(0.0)).x, fast::clamp(fast::clamp(_5230 - 1.0, 0.0, 1.0), 0.0, 1.0)) * _2455) * (1.0 - _2696), 0.0, 1.0)));
    }
    else
    {
        _7348 = _7266;
    }
    float3 _6226 = mix(_7348, select(_7338, _5979, bool3(_5444)), float3(fast::clamp(_7488 / fast::max(6.099999882280826568603515625e-05, (_7489 * float(_7489 > 6.099999882280826568603515625e-05)) + _7488), 0.0, 1.0)));
    float4 _6257 = r_input_exposure.read(uint2(int2(0)), 0);
    float _6258 = _6257.x;
    float3 _6268 = fast::max(float3((_6226.x + _6226.y) - _6226.z, _6226.x + _6226.z, (_6226.x - _6226.y) - _6226.z) / float3((_6258 == 0.0) ? 1.0 : _6258), float3(0.0));
    float _2329 = _6268.x;
    rw_internal_upscaled_color.write(float4(_2329, _6268.yz, fast::max(0.0, fast::max(0.0, fast::min(_5230 + (rw_new_locks.read(uint2(_2239)).x * (1.0 - fast::max(0.0, _2692))), 2.0)) - ((0.100000001490116119384765625 / cbFSR3Upscaler.fJitterSequenceLength) * (1.0 - _5225))) * float(_5291)), uint2(_2239));
    rw_upscaled_output.write(float4(_2329, _6268.yz, 1.0), uint2(_2239));
    rw_new_locks.write(float4(0.0), uint2(_2239));
}

