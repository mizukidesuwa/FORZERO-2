#pragma once
#include <bit>
#include <stdint.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>

struct Ffx31Binding {
    const wchar_t* name;
    uint32_t slot;
    bool buffer;
};

struct Ffx31Shader {
    const char* source;
    uint32_t threadsX, threadsY, threadsZ;
    const Ffx31Binding *srv, *uav, *cb;
    uint32_t srvCount, uavCount, cbCount;
};

// Each source is compiled independently, with the entry point main0.
inline const Ffx31Shader* ffx31_shader(uint32_t pass) {
    switch (pass) {

    case FFX_FSR3UPSCALER_PASS_ACCUMULATE: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_exposure", 0, false},
            {L"r_dilated_reactive_masks", 1, false},
            {L"r_dilated_motion_vectors", 2, false},
            {L"r_internal_upscaled_color", 3, false},
            {L"r_farthest_depth_mip1", 5, false},
            {L"r_luma_instability", 7, false},
            {L"r_input_color_jittered", 8, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_internal_upscaled_color", 9, false},
            {L"rw_upscaled_output", 10, false},
            {L"rw_new_locks", 11, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 12, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wmissing-prototypes"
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

)FZMSL",
            8, 8, 1, srv, uav, cb, 7, 3, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_exposure", 0, false},
            {L"r_dilated_reactive_masks", 1, false},
            {L"r_dilated_motion_vectors", 2, false},
            {L"r_internal_upscaled_color", 3, false},
            {L"r_farthest_depth_mip1", 5, false},
            {L"r_luma_instability", 7, false},
            {L"r_input_color_jittered", 8, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_internal_upscaled_color", 9, false},
            {L"rw_new_locks", 11, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 12, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wmissing-prototypes"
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
constant float _7180 = {};
constant float3 _7183 = {};

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(12)]], texture2d<float> r_input_exposure [[texture(0)]], texture2d<float> r_dilated_reactive_masks [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_internal_upscaled_color [[texture(3)]], texture2d<float> r_farthest_depth_mip1 [[texture(5)]], texture2d<float> r_luma_instability [[texture(7)]], texture2d<float> r_input_color_jittered [[texture(8)]], texture2d<float, access::write> rw_internal_upscaled_color [[texture(9)]], texture2d<float, access::read_write> rw_new_locks [[texture(11)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _2218 = int2(gl_GlobalInvocationID.xy);
    float2 _2347 = float2(_2218) + float2(0.5);
    float2 _2350 = _2347 / float2(cbFSR3Upscaler.iUpscaleSize);
    float2 _2356 = float2(cbFSR3Upscaler.iRenderSize);
    float2 _2358 = _2350 + (cbFSR3Upscaler.fJitter / _2356);
    float2 _2474 = _2356 - float2(0.5);
    float2 _2480 = float2(cbFSR3Upscaler.iMaxRenderSize);
    float2 _2500 = _2350 * _2356;
    float2 _2513 = r_dilated_motion_vectors.read(uint2(int2(_2500)), 0).xy;
    float _2518 = length(_2513 * float2(3840.0, 2160.0));
    float2 _2525 = _2350 + _2513;
    float _2534 = _2525.x;
    bool _2535 = _2534 >= 0.0;
    bool _2541;
    if (_2535)
    {
        _2541 = _2534 <= 1.0;
    }
    else
    {
        _2541 = _2535;
    }
    bool _2553;
    if (_2541)
    {
        float _2544 = _2525.y;
        bool _2545 = _2544 >= 0.0;
        bool _2551;
        if (_2545)
        {
            _2551 = _2544 <= 1.0;
        }
        else
        {
            _2551 = _2545;
        }
        _2553 = _2551;
    }
    else
    {
        _2553 = _2541;
    }
    float2 _2623 = float2(cbFSR3Upscaler.iRenderSize / int2(2));
    bool _2402;
    if (_2553)
    {
        _2402 = 0.0 == cbFSR3Upscaler.fFrameIndex;
    }
    else
    {
        _2402 = !_2553;
    }
    float4 _2664 = r_dilated_reactive_masks.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2358 * _2356, _2474)) / _2480), level(0.0));
    float _2668 = fast::clamp(_2664.x, 0.0, 1.0);
    float _2672 = fast::clamp(_2664.y, 0.0, 1.0);
    float _2676 = fast::clamp(_2664.z, 0.0, 1.0);
    float _2680 = fast::clamp(_2664.w, 0.0, 1.0);
    float _2431 = _2680 * float(round(_2680 * 100.0) > 1.0);
    bool _2268;
    if (_2553)
    {
        _2268 = !_2402;
    }
    else
    {
        _2268 = _2553;
    }
    float _7232;
    float3 _7234;
    if (_2268)
    {
        float2 _2736 = (_2525 * float2(cbFSR3Upscaler.iPreviousFrameUpscaleSize)) - float2(0.5);
        float2 _2769 = fract(_2736);
        int2 _2759 = int2(floor(float2(fast::max(0.0, fast::min(float(cbFSR3Upscaler.iPreviousFrameUpscaleSize.x - 1), _2736.x)), fast::max(0.0, fast::min(float(cbFSR3Upscaler.iPreviousFrameUpscaleSize.y - 1), _2736.y)))));
        int2 _2951 = _2759 + int2(-1);
        int _2954 = cbFSR3Upscaler.iPreviousFrameUpscaleSize.x - 2;
        int _2962 = cbFSR3Upscaler.iPreviousFrameUpscaleSize.y - 2;
        int2 _3012 = _2759 + int2(0, -1);
        int2 _3073 = _2759 + int2(1, -1);
        int2 _3134 = _2759 + int2(2, -1);
        int2 _3195 = _2759 + int2(-1, 0);
        float4 _3303 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_2759.x, _2954)), max(1, min(_2759.y, _2962)))), 0);
        int2 _3317 = _2759 + int2(1, 0);
        float4 _3364 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3317.x, _2954)), max(1, min(_3317.y, _2962)))), 0);
        int2 _3378 = _2759 + int2(2, 0);
        int2 _3439 = _2759 + int2(-1, 1);
        int2 _3500 = _2759 + int2(0, 1);
        float4 _3547 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3500.x, _2954)), max(1, min(_3500.y, _2962)))), 0);
        int2 _3561 = _2759 + int2(1);
        float4 _3608 = r_internal_upscaled_color.read(uint2(int2(max(1, min(_3561.x, _2954)), max(1, min(_3561.y, _2962)))), 0);
        int2 _3622 = _2759 + int2(2, 1);
        int2 _3683 = _2759 + int2(-1, 2);
        int2 _3744 = _2759 + int2(0, 2);
        int2 _3805 = _2759 + int2(1, 2);
        int2 _3866 = _2759 + int2(2);
        float _3963 = _2769.x;
        float _4102 = fast::min(abs((-1.0) - _3963), 2.0);
        bool _4108 = abs(_4102) < 6.099999882280826568603515625e-05;
        float _7205;
        if (_4108)
        {
            _7205 = 1.0;
        }
        else
        {
            float _4112 = 3.1415927410125732421875 * _4102;
            float _4118 = 1.57079637050628662109375 * _4102;
            _7205 = (sin(_4112) / _4112) * (sin(_4118) / _4118);
        }
        float _4140 = fast::min(abs(-_3963), 2.0);
        bool _4146 = abs(_4140) < 6.099999882280826568603515625e-05;
        float _7206;
        if (_4146)
        {
            _7206 = 1.0;
        }
        else
        {
            float _4150 = 3.1415927410125732421875 * _4140;
            float _4156 = 1.57079637050628662109375 * _4140;
            _7206 = (sin(_4150) / _4150) * (sin(_4156) / _4156);
        }
        float _4178 = fast::min(abs(1.0 - _3963), 2.0);
        bool _4184 = abs(_4178) < 6.099999882280826568603515625e-05;
        float _7207;
        if (_4184)
        {
            _7207 = 1.0;
        }
        else
        {
            float _4188 = 3.1415927410125732421875 * _4178;
            float _4194 = 1.57079637050628662109375 * _4178;
            _7207 = (sin(_4188) / _4188) * (sin(_4194) / _4194);
        }
        float _4216 = fast::min(abs(2.0 - _3963), 2.0);
        bool _4222 = abs(_4216) < 6.099999882280826568603515625e-05;
        float _7208;
        if (_4222)
        {
            _7208 = 1.0;
        }
        else
        {
            float _4226 = 3.1415927410125732421875 * _4216;
            float _4232 = 1.57079637050628662109375 * _4216;
            _7208 = (sin(_4226) / _4226) * (sin(_4232) / _4232);
        }
        float _7209;
        if (_4108)
        {
            _7209 = 1.0;
        }
        else
        {
            float _4310 = 3.1415927410125732421875 * _4102;
            float _4316 = 1.57079637050628662109375 * _4102;
            _7209 = (sin(_4310) / _4310) * (sin(_4316) / _4316);
        }
        float _7210;
        if (_4146)
        {
            _7210 = 1.0;
        }
        else
        {
            float _4348 = 3.1415927410125732421875 * _4140;
            float _4354 = 1.57079637050628662109375 * _4140;
            _7210 = (sin(_4348) / _4348) * (sin(_4354) / _4354);
        }
        float _7211;
        if (_4184)
        {
            _7211 = 1.0;
        }
        else
        {
            float _4386 = 3.1415927410125732421875 * _4178;
            float _4392 = 1.57079637050628662109375 * _4178;
            _7211 = (sin(_4386) / _4386) * (sin(_4392) / _4392);
        }
        float _7212;
        if (_4222)
        {
            _7212 = 1.0;
        }
        else
        {
            float _4424 = 3.1415927410125732421875 * _4216;
            float _4430 = 1.57079637050628662109375 * _4216;
            _7212 = (sin(_4424) / _4424) * (sin(_4430) / _4430);
        }
        float _7213;
        if (_4108)
        {
            _7213 = 1.0;
        }
        else
        {
            float _4508 = 3.1415927410125732421875 * _4102;
            float _4514 = 1.57079637050628662109375 * _4102;
            _7213 = (sin(_4508) / _4508) * (sin(_4514) / _4514);
        }
        float _7214;
        if (_4146)
        {
            _7214 = 1.0;
        }
        else
        {
            float _4546 = 3.1415927410125732421875 * _4140;
            float _4552 = 1.57079637050628662109375 * _4140;
            _7214 = (sin(_4546) / _4546) * (sin(_4552) / _4552);
        }
        float _7215;
        if (_4184)
        {
            _7215 = 1.0;
        }
        else
        {
            float _4584 = 3.1415927410125732421875 * _4178;
            float _4590 = 1.57079637050628662109375 * _4178;
            _7215 = (sin(_4584) / _4584) * (sin(_4590) / _4590);
        }
        float _7216;
        if (_4222)
        {
            _7216 = 1.0;
        }
        else
        {
            float _4622 = 3.1415927410125732421875 * _4216;
            float _4628 = 1.57079637050628662109375 * _4216;
            _7216 = (sin(_4622) / _4622) * (sin(_4628) / _4628);
        }
        float _7217;
        if (_4108)
        {
            _7217 = 1.0;
        }
        else
        {
            float _4706 = 3.1415927410125732421875 * _4102;
            float _4712 = 1.57079637050628662109375 * _4102;
            _7217 = (sin(_4706) / _4706) * (sin(_4712) / _4712);
        }
        float _7218;
        if (_4146)
        {
            _7218 = 1.0;
        }
        else
        {
            float _4744 = 3.1415927410125732421875 * _4140;
            float _4750 = 1.57079637050628662109375 * _4140;
            _7218 = (sin(_4744) / _4744) * (sin(_4750) / _4750);
        }
        float _7219;
        if (_4184)
        {
            _7219 = 1.0;
        }
        else
        {
            float _4782 = 3.1415927410125732421875 * _4178;
            float _4788 = 1.57079637050628662109375 * _4178;
            _7219 = (sin(_4782) / _4782) * (sin(_4788) / _4788);
        }
        float _7220;
        if (_4222)
        {
            _7220 = 1.0;
        }
        else
        {
            float _4820 = 3.1415927410125732421875 * _4216;
            float _4826 = 1.57079637050628662109375 * _4216;
            _7220 = (sin(_4820) / _4820) * (sin(_4826) / _4826);
        }
        float _4003 = _2769.y;
        float _4894 = fast::min(abs((-1.0) - _4003), 2.0);
        float _7221;
        if (abs(_4894) < 6.099999882280826568603515625e-05)
        {
            _7221 = 1.0;
        }
        else
        {
            float _4904 = 3.1415927410125732421875 * _4894;
            float _4910 = 1.57079637050628662109375 * _4894;
            _7221 = (sin(_4904) / _4904) * (sin(_4910) / _4910);
        }
        float _4932 = fast::min(abs(-_4003), 2.0);
        float _7222;
        if (abs(_4932) < 6.099999882280826568603515625e-05)
        {
            _7222 = 1.0;
        }
        else
        {
            float _4942 = 3.1415927410125732421875 * _4932;
            float _4948 = 1.57079637050628662109375 * _4932;
            _7222 = (sin(_4942) / _4942) * (sin(_4948) / _4948);
        }
        float _4970 = fast::min(abs(1.0 - _4003), 2.0);
        float _7223;
        if (abs(_4970) < 6.099999882280826568603515625e-05)
        {
            _7223 = 1.0;
        }
        else
        {
            float _4980 = 3.1415927410125732421875 * _4970;
            float _4986 = 1.57079637050628662109375 * _4970;
            _7223 = (sin(_4980) / _4980) * (sin(_4986) / _4986);
        }
        float _5008 = fast::min(abs(2.0 - _4003), 2.0);
        float _7224;
        if (abs(_5008) < 6.099999882280826568603515625e-05)
        {
            _7224 = 1.0;
        }
        else
        {
            float _5018 = 3.1415927410125732421875 * _5008;
            float _5024 = 1.57079637050628662109375 * _5008;
            _7224 = (sin(_5018) / _5018) * (sin(_5024) / _5024);
        }
        float4 _4866 = (((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_2951.x, _2954)), max(1, min(_2951.y, _2962)))), 0) * _7205) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3012.x, _2954)), max(1, min(_3012.y, _2962)))), 0) * _7206)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3073.x, _2954)), max(1, min(_3073.y, _2962)))), 0) * _7207)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3134.x, _2954)), max(1, min(_3134.y, _2962)))), 0) * _7208)) / float4(((_7205 + _7206) + _7207) + _7208)) * _7221) + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3195.x, _2954)), max(1, min(_3195.y, _2962)))), 0) * _7209) + (_3303 * _7210)) + (_3364 * _7211)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3378.x, _2954)), max(1, min(_3378.y, _2962)))), 0) * _7212)) / float4(((_7209 + _7210) + _7211) + _7212)) * _7222)) + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3439.x, _2954)), max(1, min(_3439.y, _2962)))), 0) * _7213) + (_3547 * _7214)) + (_3608 * _7215)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3622.x, _2954)), max(1, min(_3622.y, _2962)))), 0) * _7216)) / float4(((_7213 + _7214) + _7215) + _7216)) * _7223);
        spvUnsafeArray<float4, 4> _4013 = spvUnsafeArray<float4, 4>({ _3303, _3364, _3547, _3608 });
        spvUnsafeArray<float4, 4> _3944 = _4013;
        float4 _7227;
        float4 _7228;
        _7228 = _3944[0];
        _7227 = _3944[0];
        for (int _7225 = 1; _7225 < 4; )
        {
            _7228 = fast::max(_7228, _3944[_7225]);
            _7227 = fast::min(_7227, _3944[_7225]);
            _7225++;
            continue;
        }
        float4 _4040 = fast::clamp((_4866 + ((((((r_internal_upscaled_color.read(uint2(int2(max(1, min(_3683.x, _2954)), max(1, min(_3683.y, _2962)))), 0) * _7217) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3744.x, _2954)), max(1, min(_3744.y, _2962)))), 0) * _7218)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3805.x, _2954)), max(1, min(_3805.y, _2962)))), 0) * _7219)) + (r_internal_upscaled_color.read(uint2(int2(max(1, min(_3866.x, _2954)), max(1, min(_3866.y, _2962)))), 0) * _7220)) / float4(((_7217 + _7218) + _7219) + _7220)) * _7224)) / float4(((_7221 + _7222) + _7223) + _7224), _7227, _7228);
        float4 _5050 = r_input_exposure.read(uint2(int2(0)), 0);
        float _5051 = _5050.x;
        float3 _2700 = (_4040.xyz * cbFSR3Upscaler.fDeltaPreExposure) * ((_5051 == 0.0) ? 1.0 : _5051);
        float _5061 = _2700.x;
        float _5065 = 0.5 * _2700.y;
        float _5068 = _2700.z;
        float _5069 = 0.25 * _5068;
        _7234 = float3(((0.25 * _5061) + _5065) + _5069, 0.5 * (_5061 - _5068), (((-0.25) * _5061) + _5065) - _5069);
        _7232 = _4040.w;
    }
    else
    {
        _7234 = float3(0.0);
        _7232 = 0.0;
    }
    float _5201 = fast::max(fast::clamp(_2676, 0.0, 1.0), fast::max(_2668, _2672));
    float _5206 = fast::max(0.0, (_7232 * float(!_2402)) - (_5201 * 2.0));
    spvImageFence(rw_new_locks);
    float2 _5179 = _2350 - _2513;
    float _5248 = _5179.x;
    bool _5249 = _5248 >= 0.0;
    bool _5255;
    if (_5249)
    {
        _5255 = _5248 <= 1.0;
    }
    else
    {
        _5255 = _5249;
    }
    bool _5267;
    if (_5255)
    {
        float _5258 = _5179.y;
        bool _5259 = _5258 >= 0.0;
        bool _5265;
        if (_5259)
        {
            _5265 = _5258 <= 1.0;
        }
        else
        {
            _5265 = _5259;
        }
        _5267 = _5265;
    }
    else
    {
        _5267 = _5255;
    }
    float _5314 = fast::min(_2431, mix(_2431, 0.1500000059604644775390625, fast::clamp(fast::max(0.0, (_2518 * cbFSR3Upscaler.fVelocityFactor) * 2.0), 0.0, 1.0)));
    float2 _5381 = _2347 * cbFSR3Upscaler.fDownscaleFactor;
    int2 _5384 = int2(floor(_5381));
    float2 _5389 = (float2(_5384) + float2(0.5)) - cbFSR3Upscaler.fJitter;
    float2 _5392 = _5389 - _5381;
    bool _5397 = _5389.x > _5381.x;
    bool _5404 = _5389.y > _5381.y;
    int2 _7446 = int2(_5397 ? (-2) : (-1), _5404 ? (-2) : (-1));
    float2 _5418 = float2(_7446);
    bool _5420 = _2431 == 0.0;
    spvUnsafeArray<float3, 9> _5336;
    int _7375;
    for (int _7276 = 0, _7376 = 0; _7276 < 3; _7276++, _7376 = _7375)
    {
        _7375 = _7376;
        int _5461;
        for (int _7368 = 0; _7368 < 3; _7375 = _5461, _7368++)
        {
            int _7370;
            if (_5397)
            {
                _7370 = 3 - _7368;
            }
            else
            {
                _7370 = _7368;
            }
            int _7372;
            if (_5404)
            {
                _7372 = 3 - _7276;
            }
            else
            {
                _7372 = _7276;
            }
            int2 _5452 = (_5384 + _7446) + int2(_7370, _7372);
            float4 _5729 = r_input_exposure.read(uint2(int2(0)), 0);
            float _5730 = _5729.x;
            float3 _5710 = fast::max(float3(0.0), r_input_color_jittered.read(uint2(int2(max(0, min(_5452.x, (cbFSR3Upscaler.iRenderSize.x - 1))), max(0, min(_5452.y, (cbFSR3Upscaler.iRenderSize.y - 1))))), 0).xyz) * ((_5730 == 0.0) ? 1.0 : _5730);
            float _5740 = _5710.x;
            float _5744 = 0.5 * _5710.y;
            float _5747 = _5710.z;
            float _5748 = 0.25 * _5747;
            _5336[_7375] = float3(((0.25 * _5740) + _5744) + _5748, 0.5 * (_5740 - _5747), (((-0.25) * _5740) + _5744) - _5748);
            _5461 = _7375 + 1;
        }
    }
    float _5792 = fast::min(1.9900000095367431640625, 1.0 + ((float2(1.0) / cbFSR3Upscaler.fDownscaleFactor) - float2(1.0)).x);
    float _5817 = mix(fast::max(1.0, (1.0 + _5792) * 0.300000011920928955078125), _5792, fast::min(1.0 - (_2672 * 0.5), fast::min(1.0 - _2676, fast::clamp(_5314 * 5.0, 0.0, 1.0))));
    float _7279;
    float3 _7281;
    float3 _7283;
    float3 _7285;
    float3 _7287;
    float _7293;
    float3 _7296;
    _7296 = float3(0.0);
    _7293 = 0.0;
    _7287 = _7183;
    _7285 = _7183;
    _7283 = _7183;
    _7281 = _7183;
    _7279 = _7180;
    int _7327;
    float3 _7331;
    float _7334;
    float _7344;
    float3 _7348;
    float3 _7352;
    float3 _7356;
    float3 _7360;
    for (int _7278 = 0, _7328 = 0; _7278 < 3; _7296 = _7331, _7293 = _7334, _7287 = _7360, _7285 = _7356, _7283 = _7352, _7281 = _7348, _7279 = _7344, _7278++, _7328 = _7327)
    {
        _7360 = _7287;
        _7356 = _7285;
        _7352 = _7283;
        _7348 = _7281;
        _7344 = _7279;
        _7334 = _7293;
        _7331 = _7296;
        _7327 = _7328;
        int _5582;
        float _7361;
        float3 _7362;
        float3 _7363;
        float3 _7364;
        float3 _7365;
        float3 _7421;
        float _7423;
        for (int _7320 = 0; _7320 < 3; _7360 = _7365, _7356 = _7364, _7352 = _7363, _7348 = _7362, _7344 = _7361, _7334 = _7423, _7331 = _7421, _7327 = _5582, _7320++)
        {
            int _7322;
            if (_5397)
            {
                _7322 = 3 - _7320;
            }
            else
            {
                _7322 = _7320;
            }
            int _7324;
            if (_5404)
            {
                _7324 = 3 - _7278;
            }
            else
            {
                _7324 = _7278;
            }
            int2 _5518 = int2(_7322, _7324);
            float2 _5525 = _5392 + (_5418 + float2(_5518));
            float _5534 = float(all(uint2((_5384 + _7446) + _5518) < uint2(cbFSR3Upscaler.iRenderSize)));
            if (!_5420)
            {
                float2 _5838 = _5525 * float2(_5817);
                float _5857 = fast::min(dot(_5838, _5838), 4.0);
                float _5864 = (0.4000000059604644775390625 * _5857) - 1.0;
                float _5867 = (0.25 * _5857) - 1.0;
                float _5542 = _5534 * ((((1.5625 * _5864) * _5864) - 0.5625) * (_5867 * _5867));
                _7423 = _7334 + _5542;
                _7421 = _7331 + (_5336[_7327] * _5542);
            }
            else
            {
                _7423 = _7334;
                _7421 = _7331;
            }
            float _5565 = exp((-2.2999999523162841796875) * dot(_5525, _5525)) * _5534;
            if ((_7278 == 0) && (_7320 == 0))
            {
                float3 _5919 = _5336[_7327] * _5565;
                _7365 = _5919;
                _7364 = _5336[_7327] * _5919;
                _7363 = _5336[_7327];
                _7362 = _5336[_7327];
                _7361 = _5565;
            }
            else
            {
                float3 _5898 = _5336[_7327] * _5565;
                _7365 = _7360 + _5898;
                _7364 = _7356 + (_5336[_7327] * _5898);
                _7363 = fast::min(_7352, _5336[_7327]);
                _7362 = fast::max(_7348, _5336[_7327]);
                _7361 = _7344 + _5565;
            }
            _5582 = _7327 + 1;
        }
    }
    float3 _5954 = float3((abs(_7279) > 1.1754943508222875079687365372222e-38) ? _7279 : 1.0);
    float3 _5955 = _7287 / _5954;
    float _5602 = _7293 * float(_7293 > 6.099999882280826568603515625e-05);
    float _7304;
    float3 _7306;
    if (_5602 > 6.099999882280826568603515625e-05)
    {
        _7306 = fast::clamp(_7296 / float3(_5602), _7283, _7281);
        _7304 = _5602 * 0.04625000059604644775390625;
    }
    else
    {
        _7306 = _7296;
        _7304 = _5602;
    }
    float _7456 = _5420 ? 1.0 : _7304;
    float _7457 = _5420 ? 0.0 : _5314;
    float3 _6047 = (sqrt(abs((_7285 / _5954) - (_5955 * _5955))) * float3(1.7000000476837158203125, 1.0, 1.0)) * mix(3.0, 1.0, fast::max(fast::clamp(_2518 * 0.0500000007450580596923828125, 0.0, 1.0), fast::max(fast::clamp(0.75 - (r_farthest_depth_mip1.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2358 * _2623, _2623 - float2(0.5))) / float2(int2(r_farthest_depth_mip1.get_width(), r_farthest_depth_mip1.get_height()))), level(0.0)).x * 0.0500000007450580596923828125), 0.0, 1.0), fast::max(1.0 - _2431, fast::max(powr(_2668, 0.5), _2676)))));
    float3 _6056 = (_7234 - _5955) / fast::max(_6047, float3(1.19299997436428384389728307724e-07));
    float3 _7316;
    if (length(_6056) > 1.0)
    {
        _7316 = mix((fast::normalize(_6056) * _6047) + _5955, _7234, float3(fast::clamp((fast::max(r_luma_instability.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2500, _2474)) / _2480), level(0.0)).x, fast::clamp(fast::clamp(_5206 - 1.0, 0.0, 1.0), 0.0, 1.0)) * _2431) * (1.0 - _2672), 0.0, 1.0)));
    }
    else
    {
        _7316 = _7234;
    }
    float3 _6202 = mix(_7316, select(_7306, _5955, bool3(_5420)), float3(fast::clamp(_7456 / fast::max(6.099999882280826568603515625e-05, (_7457 * float(_7457 > 6.099999882280826568603515625e-05)) + _7456), 0.0, 1.0)));
    float4 _6233 = r_input_exposure.read(uint2(int2(0)), 0);
    float _6234 = _6233.x;
    rw_internal_upscaled_color.write(float4(fast::max(float3((_6202.x + _6202.y) - _6202.z, _6202.x + _6202.z, (_6202.x - _6202.y) - _6202.z) / float3((_6234 == 0.0) ? 1.0 : _6234), float3(0.0)), fast::max(0.0, fast::max(0.0, fast::min(_5206 + (rw_new_locks.read(uint2(_2218)).x * (1.0 - fast::max(0.0, _2668))), 2.0)) - ((0.100000001490116119384765625 / cbFSR3Upscaler.fJitterSequenceLength) * (1.0 - _5201))) * float(_5267)), uint2(_2218));
    rw_new_locks.write(float4(0.0), uint2(_2218));
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 7, 2, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_GENERATE_REACTIVE: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_opaque_only", 0, false},
            {L"r_input_color_jittered", 1, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_output_autoreactive", 2, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbGenerateReactive", 5, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#include <metal_stdlib>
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

)FZMSL",
            8, 8, 1, srv, uav, cb, 2, 1, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_DEBUG_VIEW: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_dilated_reactive_masks", 0, false},
            {L"r_dilated_motion_vectors", 1, false},
            {L"r_dilated_depth", 2, false},
            {L"r_internal_upscaled_color", 3, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_upscaled_output", 5, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 6, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wmissing-prototypes"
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

struct FfxDebugViewport
{
    int2 offset;
    int2 size;
};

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

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(6)]], texture2d<float> r_dilated_reactive_masks [[texture(0)]], texture2d<float> r_dilated_motion_vectors [[texture(1)]], texture2d<float> r_dilated_depth [[texture(2)]], texture2d<float> r_internal_upscaled_color [[texture(3)]], texture2d<float, access::write> rw_upscaled_output [[texture(5)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _638 = int2(gl_GlobalInvocationID.xy);
    int2 _690 = int2(float2(cbFSR3Upscaler.iUpscaleSize) * float2(0.3333333432674407958984375));
    int _1735;
    _1735 = 0;
    spvUnsafeArray<spvUnsafeArray<FfxDebugViewport, 3>, 3> _660;
    for (; _1735 < 3; _1735++)
    {
        for (int _1736 = 0; _1736 < 3; )
        {
            _660[_1735][_1736].offset = _690 * int2(_1736, _1735);
            _660[_1735][_1736].size = _690;
            _1736++;
            continue;
        }
    }
    int2 _793 = _660[0][0].offset + _660[0][0].size;
    int _795 = _638.x;
    bool _798 = _795 >= _660[0][0].offset.x;
    bool _806;
    if (_798)
    {
        _806 = _795 < _793.x;
    }
    else
    {
        _806 = _798;
    }
    bool _822;
    if (_806)
    {
        int _809 = _638.y;
        bool _812 = _809 >= _660[0][0].offset.y;
        bool _820;
        if (_812)
        {
            _820 = _809 < _793.y;
        }
        else
        {
            _820 = _812;
        }
        _822 = _820;
    }
    else
    {
        _822 = _806;
    }
    if (_822)
    {
        float2 _883 = float2(cbFSR3Upscaler.iRenderSize);
        rw_upscaled_output.write(float4(float2(0.5) + ((r_dilated_motion_vectors.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(((float2(_638 - _660[0][0].offset) + float2(0.5)) / float2(_660[0][0].size)) * _883, _883 - float2(0.5))) / float2(cbFSR3Upscaler.iMaxRenderSize)), level(0.0)).xy * _883) * 0.5), 0.5, 1.0), uint2(_638));
    }
    int2 _945 = _660[0][1].offset + _660[0][1].size;
    bool _950 = _795 >= _660[0][1].offset.x;
    bool _958;
    if (_950)
    {
        _958 = _795 < _945.x;
    }
    else
    {
        _958 = _950;
    }
    bool _974;
    if (_958)
    {
        int _961 = _638.y;
        bool _964 = _961 >= _660[0][1].offset.y;
        bool _972;
        if (_964)
        {
            _972 = _961 < _945.y;
        }
        else
        {
            _972 = _964;
        }
        _974 = _972;
    }
    else
    {
        _974 = _958;
    }
    if (_974)
    {
        rw_upscaled_output.write(float4(fast::clamp(r_internal_upscaled_color.sample(s_LinearClamp, ((float2(_638 - _660[0][1].offset) + float2(0.5)) / float2(_660[0][1].size)), level(0.0)).w - 1.0, 0.0, 1.0), 0.0, 0.0, 1.0), uint2(_638));
    }
    int2 _1037 = _660[0][2].offset + _660[0][2].size;
    bool _1042 = _795 >= _660[0][2].offset.x;
    bool _1050;
    if (_1042)
    {
        _1050 = _795 < _1037.x;
    }
    else
    {
        _1050 = _1042;
    }
    bool _1066;
    if (_1050)
    {
        int _1053 = _638.y;
        bool _1056 = _1053 >= _660[0][2].offset.y;
        bool _1064;
        if (_1056)
        {
            _1064 = _1053 < _1037.y;
        }
        else
        {
            _1064 = _1056;
        }
        _1066 = _1064;
    }
    else
    {
        _1066 = _1050;
    }
    if (_1066)
    {
        float2 _1133 = float2(cbFSR3Upscaler.iRenderSize);
        rw_upscaled_output.write(float4(fast::clamp(((cbFSR3Upscaler.fDeviceToViewDepth.y / (r_dilated_depth.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(((float2(_638 - _660[0][2].offset) + float2(0.5)) / float2(_660[0][2].size)) * _1133, _1133 - float2(0.5))) / float2(cbFSR3Upscaler.iMaxRenderSize)), level(0.0)).x - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor) * 0.039999999105930328369140625, 0.0, 1.0), 0.0, 0.0, 1.0), uint2(_638));
    }
    int2 _1209 = _660[2][0].offset + _660[2][0].size;
    bool _1214 = _795 >= _660[2][0].offset.x;
    bool _1222;
    if (_1214)
    {
        _1222 = _795 < _1209.x;
    }
    else
    {
        _1222 = _1214;
    }
    bool _1238;
    if (_1222)
    {
        int _1225 = _638.y;
        bool _1228 = _1225 >= _660[2][0].offset.y;
        bool _1236;
        if (_1228)
        {
            _1236 = _1225 < _1209.y;
        }
        else
        {
            _1236 = _1228;
        }
        _1238 = _1236;
    }
    else
    {
        _1238 = _1222;
    }
    if (_1238)
    {
        float2 _1301 = float2(cbFSR3Upscaler.iRenderSize);
        rw_upscaled_output.write(float4(0.0, fast::clamp(r_dilated_reactive_masks.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(((float2(_638 - _660[2][0].offset) + float2(0.5)) / float2(_660[2][0].size)) * _1301, _1301 - float2(0.5))) / float2(cbFSR3Upscaler.iMaxRenderSize)), level(0.0)).y, 0.0, 1.0), 0.0, 1.0), uint2(_638));
    }
    int2 _1350 = _660[2][1].offset + _660[2][1].size;
    bool _1355 = _795 >= _660[2][1].offset.x;
    bool _1363;
    if (_1355)
    {
        _1363 = _795 < _1350.x;
    }
    else
    {
        _1363 = _1355;
    }
    bool _1379;
    if (_1363)
    {
        int _1366 = _638.y;
        bool _1369 = _1366 >= _660[2][1].offset.y;
        bool _1377;
        if (_1369)
        {
            _1377 = _1366 < _1350.y;
        }
        else
        {
            _1377 = _1369;
        }
        _1379 = _1377;
    }
    else
    {
        _1379 = _1363;
    }
    if (_1379)
    {
        float2 _1442 = float2(cbFSR3Upscaler.iRenderSize);
        rw_upscaled_output.write(float4(0.0, fast::clamp(r_dilated_reactive_masks.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(((float2(_638 - _660[2][1].offset) + float2(0.5)) / float2(_660[2][1].size)) * _1442, _1442 - float2(0.5))) / float2(cbFSR3Upscaler.iMaxRenderSize)), level(0.0)).z, 0.0, 1.0), 0.0, 1.0), uint2(_638));
    }
    int2 _1491 = _660[2][2].offset + _660[2][2].size;
    bool _1496 = _795 >= _660[2][2].offset.x;
    bool _1504;
    if (_1496)
    {
        _1504 = _795 < _1491.x;
    }
    else
    {
        _1504 = _1496;
    }
    bool _1520;
    if (_1504)
    {
        int _1507 = _638.y;
        bool _1510 = _1507 >= _660[2][2].offset.y;
        bool _1518;
        if (_1510)
        {
            _1518 = _1507 < _1491.y;
        }
        else
        {
            _1518 = _1510;
        }
        _1520 = _1518;
    }
    else
    {
        _1520 = _1504;
    }
    if (_1520)
    {
        float2 _1583 = float2(cbFSR3Upscaler.iRenderSize);
        rw_upscaled_output.write(float4(0.0, fast::clamp(r_dilated_reactive_masks.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(((float2(_638 - _660[2][2].offset) + float2(0.5)) / float2(_660[2][2].size)) * _1583, _1583 - float2(0.5))) / float2(cbFSR3Upscaler.iMaxRenderSize)), level(0.0)).x, 0.0, 1.0), 0.0, 1.0), uint2(_638));
    }
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 4, 1, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_exposure", 0, false},
            {L"r_dilated_reactive_masks", 1, false},
            {L"r_dilated_motion_vectors", 2, false},
            {L"r_luma_history", 4, false},
            {L"r_current_luma", 6, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_luma_history", 7, false},
            {L"rw_luma_instability", 8, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 9, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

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

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(9)]], texture2d<float> r_input_exposure [[texture(0)]], texture2d<float> r_dilated_reactive_masks [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_luma_history [[texture(4)]], texture2d<float> r_current_luma [[texture(6)]], texture2d<float, access::write> rw_luma_history [[texture(7)]], texture2d<float, access::write> rw_luma_instability [[texture(8)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _627 = int2(gl_GlobalInvocationID.xy);
    float2 _814 = r_dilated_motion_vectors.read(uint2(_627), 0).xy;
    float2 _706 = float2(cbFSR3Upscaler.iRenderSize);
    float2 _707 = (float2(_627) + float2(0.5)) / _706;
    float2 _717 = float2(cbFSR3Upscaler.iPreviousFrameRenderSize);
    float2 _722 = (_707 + (cbFSR3Upscaler.fPreviousFrameJitter / _717)) + _814;
    float _838 = _722.x;
    bool _839 = _838 >= 0.0;
    bool _845;
    if (_839)
    {
        _845 = _838 <= 1.0;
    }
    else
    {
        _845 = _839;
    }
    bool _857;
    if (_845)
    {
        float _848 = _722.y;
        bool _849 = _848 >= 0.0;
        bool _855;
        if (_849)
        {
            _855 = _848 <= 1.0;
        }
        else
        {
            _855 = _849;
        }
        _857 = _855;
    }
    else
    {
        _857 = _845;
    }
    float4 _1318;
    float _1323;
    if (_857)
    {
        float2 _887 = float2(cbFSR3Upscaler.iMaxRenderSize);
        float2 _888 = fast::max(float2(0.5), fast::min((_707 + (cbFSR3Upscaler.fJitter / _706)) * _706, _706 - float2(0.5))) / _887;
        float4 _906 = r_dilated_reactive_masks.sample(s_LinearClamp, _888, level(0.0));
        float4 _1322;
        float _1324;
        if (fast::clamp(_906.w, 0.0, 1.0) > 0.89999997615814208984375)
        {
            float4 _977 = r_input_exposure.read(uint2(int2(0)), 0);
            float _978 = _977.x;
            float _756 = r_current_luma.sample(s_LinearClamp, _888, level(0.0)).x * ((_978 == 0.0) ? 1.0 : _978);
            float4 _1041 = r_input_exposure.read(uint2(int2(0)), 0);
            float _1042 = _1041.x;
            float4 _1277 = (r_luma_history.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_722 * _717, _717 - float2(0.5))) / _887), level(0.0)) * cbFSR3Upscaler.fDeltaPreExposure) * ((_1042 == 0.0) ? 1.0 : _1042);
            float _1112 = _756 - _1277.x;
            float _1202 = fast::max(_756, _1277.x);
            float _1311;
            if (_1202 != 0.0)
            {
                _1311 = fast::min(_756, _1277.x) / _1202;
            }
            else
            {
                _1311 = 1.0;
            }
            float _1316;
            if (_1311 < 1.0)
            {
                float _1313;
                _1313 = _1311;
                float _1329;
                for (int _1312 = 1; _1312 <= 3; _1313 = _1329, _1312++)
                {
                    float _1230 = fast::max(_756, _1277[_1312]);
                    float _1325;
                    if (_1230 != 0.0)
                    {
                        _1325 = fast::min(_756, _1277[_1312]) / _1230;
                    }
                    else
                    {
                        _1325 = 0.0;
                    }
                    if (sign(_1112) == sign(_756 - _1277[_1312]))
                    {
                        _1329 = fast::max(_1313, _1325);
                    }
                    else
                    {
                        _1329 = _1313;
                    }
                }
                _1316 = float(_1313 > _1311);
            }
            else
            {
                _1316 = 0.0;
            }
            _1277.w = _1277.z;
            _1277.z = _1277.y;
            _1277.y = _1277.x;
            _1277.x = _756;
            float4 _1245 = r_input_exposure.read(uint2(int2(0)), 0);
            float _1246 = _1245.x;
            float4 _1168 = _1277;
            float4 _1170 = _1168 / float4((_1246 == 0.0) ? 1.0 : _1246);
            _1277 = _1170;
            _1324 = (_1316 * float(_1277.w != 0.0)) * ((((1.0 - fast::clamp(length(_814 * float2(3840.0, 2160.0)) * 0.0500000007450580596923828125, 0.0, 1.0)) * (1.0 - fast::clamp(_906.y, 0.0, 1.0))) * (1.0 - fast::clamp(_906.x, 0.0, 1.0))) * (1.0 - fast::clamp(_906.z, 0.0, 1.0)));
            _1322 = _1170;
        }
        else
        {
            _1324 = 0.0;
            _1322 = float4(0.0);
        }
        _1323 = _1324;
        _1318 = _1322;
    }
    else
    {
        _1323 = 0.0;
        _1318 = float4(0.0);
    }
    rw_luma_history.write(_1318, uint2(_627));
    rw_luma_instability.write(float4(_1323, 0.0, 0.0, 0.0), uint2(_627));
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 5, 2, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_current_luma", 0, false},
            {L"r_farthest_depth", 1, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_spd_global_atomic", 2, true},
            {L"rw_frame_info", 3, false},
            {L"rw_spd_mip5", 9, false},
            {L"rw_farthest_depth_mip1", 10, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 11, true},
            {L"cbSPD", 12, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>
#include <metal_atomic>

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

template<typename T>
inline T spvQuadSwap(T value, uint dir)
{
    return quad_shuffle_xor(value, dir + 1);
}

template<>
inline bool spvQuadSwap(bool value, uint dir)
{
    return !!quad_shuffle_xor((ushort)value, dir + 1);
}

template<uint N>
inline vec<bool, N> spvQuadSwap(vec<bool, N> value, uint dir)
{
    return (vec<bool, N>)quad_shuffle_xor((vec<ushort, N>)value, dir + 1);
}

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

struct cbSPD_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
    uint2 renderSize;
};

struct rw_spd_global_atomic
{
    uint spdCounterValue;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(volatile device rw_spd_global_atomic& _557 [[buffer(2)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(11)]], constant cbSPD_t& cbSPD [[buffer(12)]], texture2d<float> r_current_luma [[texture(0)]], texture2d<float> r_farthest_depth [[texture(1)]], texture2d<float, access::read_write> rw_frame_info [[texture(3)]], texture2d<float, access::read_write> rw_spd_mip5 [[texture(9)]], texture2d<float, access::write> rw_farthest_depth_mip1 [[texture(10)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _1930 = gl_WorkGroupID.xy + cbSPD.workGroupOffset;
    do
    {
        uint _2171;
        int _2172;
        uint _2174;
        int _2175;
        int2 _2176;
        int2 _2186;
        uint _2948;
        uint _1972 = gl_LocalInvocationIndex % 64u;
        uint _1980 = insert_bits(extract_bits(_1972, uint(2), uint(3)), _1972, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _1986 = insert_bits(extract_bits(_1972, uint(3), uint(3)), extract_bits(_1972, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2169 = int2(_1930 * uint2(64u));
            _2171 = _1980 * 2u;
            _2172 = int(_2171);
            _2174 = _1986 * 2u;
            _2175 = int(_2174);
            _2176 = int2(_2172, _2175);
            int2 _2177 = _2169 + _2176;
            int2 _2181 = int2(_1930 * uint2(32u));
            int _2183 = int(_1980);
            int _2185 = int(_1986);
            _2186 = int2(_2183, _2185);
            int2 _2187 = _2181 + _2186;
            uint2 _2189 = uint2(_2177);
            int2 _2503 = int2(float2(_2177));
            int _2540 = cbFSR3Upscaler.iRenderSize.x - 1;
            int _2548 = cbFSR3Upscaler.iRenderSize.y - 1;
            int2 _11808 = int2(max(0, min(_2503.x, _2540)), max(0, min(_2503.y, _2548)));
            float4 _2579 = r_current_luma.read(uint2(_11808), 0);
            float _2580 = _2579.x;
            float4 _11033 = float4(0.0);
            _11033.x = fast::max(6.099999882280826568603515625e-05, log(_2580));
            _11033.y = _2580;
            _11033.z = r_farthest_depth.read(uint2(_11808), 0).x;
            int2 _2607 = int2(float2(int2(_2189 + uint2(0u, 1u))));
            int2 _11809 = int2(max(0, min(_2607.x, _2540)), max(0, min(_2607.y, _2548)));
            float4 _2683 = r_current_luma.read(uint2(_11809), 0);
            float _2684 = _2683.x;
            float4 _11047 = float4(0.0);
            _11047.x = fast::max(6.099999882280826568603515625e-05, log(_2684));
            _11047.y = _2684;
            _11047.z = r_farthest_depth.read(uint2(_11809), 0).x;
            int2 _2711 = int2(float2(int2(_2189 + uint2(1u, 0u))));
            int2 _11810 = int2(max(0, min(_2711.x, _2540)), max(0, min(_2711.y, _2548)));
            float4 _2787 = r_current_luma.read(uint2(_11810), 0);
            float _2788 = _2787.x;
            float4 _11061 = float4(0.0);
            _11061.x = fast::max(6.099999882280826568603515625e-05, log(_2788));
            _11061.y = _2788;
            _11061.z = r_farthest_depth.read(uint2(_11810), 0).x;
            int2 _2815 = int2(float2(int2(_2189 + uint2(1u))));
            int2 _11811 = int2(max(0, min(_2815.x, _2540)), max(0, min(_2815.y, _2548)));
            float4 _2891 = r_current_luma.read(uint2(_11811), 0);
            float _2892 = _2891.x;
            float4 _11075 = float4(0.0);
            _11075.x = fast::max(6.099999882280826568603515625e-05, log(_2892));
            _11075.y = _2892;
            _11075.z = r_farthest_depth.read(uint2(_11811), 0).x;
            float4 _2913 = (((_11033 + _11047) + _11061) + _11075) * 0.25;
            rw_farthest_depth_mip1.write(float4(_2913.z, 0.0, 0.0, 0.0), uint2(_2187));
            _2948 = cbSPD.mips - 1u;
            bool _2949 = 0u == _2948;
            if (_2949)
            {
                if (all(_2187 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _3062 = rw_frame_info.read(uint2(int2(0)));
                    float _2959 = _3062.y;
                    float _2961 = _2913.x;
                    float _11502;
                    if (_2959 < 10000.0)
                    {
                        _11502 = fast::max(0.0, _2959 + ((_2961 - _2959) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11502 = _2961;
                    }
                    _3062.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11502) * 8.0));
                    _3062.y = _11502;
                    _3062.z = _2913.y;
                    rw_frame_info.write(_3062, uint2(int2(0)));
                }
            }
            int _2205 = int(_2171 + 32u);
            int2 _2210 = _2169 + int2(_2205, _2175);
            int _2217 = int(_1980 + 16u);
            int2 _2221 = _2181 + int2(_2217, _2185);
            uint2 _2223 = uint2(_2210);
            int2 _3172 = int2(float2(_2210));
            int2 _11815 = int2(max(0, min(_3172.x, _2540)), max(0, min(_3172.y, _2548)));
            float4 _3248 = r_current_luma.read(uint2(_11815), 0);
            float _3249 = _3248.x;
            float4 _11099 = float4(0.0);
            _11099.x = fast::max(6.099999882280826568603515625e-05, log(_3249));
            _11099.y = _3249;
            _11099.z = r_farthest_depth.read(uint2(_11815), 0).x;
            int2 _3276 = int2(float2(int2(_2223 + uint2(0u, 1u))));
            int2 _11816 = int2(max(0, min(_3276.x, _2540)), max(0, min(_3276.y, _2548)));
            float4 _3352 = r_current_luma.read(uint2(_11816), 0);
            float _3353 = _3352.x;
            float4 _11113 = float4(0.0);
            _11113.x = fast::max(6.099999882280826568603515625e-05, log(_3353));
            _11113.y = _3353;
            _11113.z = r_farthest_depth.read(uint2(_11816), 0).x;
            int2 _3380 = int2(float2(int2(_2223 + uint2(1u, 0u))));
            int2 _11817 = int2(max(0, min(_3380.x, _2540)), max(0, min(_3380.y, _2548)));
            float4 _3456 = r_current_luma.read(uint2(_11817), 0);
            float _3457 = _3456.x;
            float4 _11127 = float4(0.0);
            _11127.x = fast::max(6.099999882280826568603515625e-05, log(_3457));
            _11127.y = _3457;
            _11127.z = r_farthest_depth.read(uint2(_11817), 0).x;
            int2 _3484 = int2(float2(int2(_2223 + uint2(1u))));
            int2 _11818 = int2(max(0, min(_3484.x, _2540)), max(0, min(_3484.y, _2548)));
            float4 _3560 = r_current_luma.read(uint2(_11818), 0);
            float _3561 = _3560.x;
            float4 _11141 = float4(0.0);
            _11141.x = fast::max(6.099999882280826568603515625e-05, log(_3561));
            _11141.y = _3561;
            _11141.z = r_farthest_depth.read(uint2(_11818), 0).x;
            float4 _3582 = (((_11099 + _11113) + _11127) + _11141) * 0.25;
            rw_farthest_depth_mip1.write(float4(_3582.z, 0.0, 0.0, 0.0), uint2(_2221));
            if (_2949)
            {
                if (all(_2221 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _3731 = rw_frame_info.read(uint2(int2(0)));
                    float _3628 = _3731.y;
                    float _3630 = _3582.x;
                    float _11504;
                    if (_3628 < 10000.0)
                    {
                        _11504 = fast::max(0.0, _3628 + ((_3630 - _3628) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11504 = _3630;
                    }
                    _3731.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11504) * 8.0));
                    _3731.y = _11504;
                    _3731.z = _3582.y;
                    rw_frame_info.write(_3731, uint2(int2(0)));
                }
            }
            int _2242 = int(_2174 + 32u);
            int2 _2244 = _2169 + int2(_2172, _2242);
            int _2253 = int(_1986 + 16u);
            int2 _2255 = _2181 + int2(_2183, _2253);
            uint2 _2257 = uint2(_2244);
            int2 _3841 = int2(float2(_2244));
            int2 _11819 = int2(max(0, min(_3841.x, _2540)), max(0, min(_3841.y, _2548)));
            float4 _3917 = r_current_luma.read(uint2(_11819), 0);
            float _3918 = _3917.x;
            float4 _11165 = float4(0.0);
            _11165.x = fast::max(6.099999882280826568603515625e-05, log(_3918));
            _11165.y = _3918;
            _11165.z = r_farthest_depth.read(uint2(_11819), 0).x;
            int2 _3945 = int2(float2(int2(_2257 + uint2(0u, 1u))));
            int2 _11820 = int2(max(0, min(_3945.x, _2540)), max(0, min(_3945.y, _2548)));
            float4 _4021 = r_current_luma.read(uint2(_11820), 0);
            float _4022 = _4021.x;
            float4 _11179 = float4(0.0);
            _11179.x = fast::max(6.099999882280826568603515625e-05, log(_4022));
            _11179.y = _4022;
            _11179.z = r_farthest_depth.read(uint2(_11820), 0).x;
            int2 _4049 = int2(float2(int2(_2257 + uint2(1u, 0u))));
            int2 _11821 = int2(max(0, min(_4049.x, _2540)), max(0, min(_4049.y, _2548)));
            float4 _4125 = r_current_luma.read(uint2(_11821), 0);
            float _4126 = _4125.x;
            float4 _11193 = float4(0.0);
            _11193.x = fast::max(6.099999882280826568603515625e-05, log(_4126));
            _11193.y = _4126;
            _11193.z = r_farthest_depth.read(uint2(_11821), 0).x;
            int2 _4153 = int2(float2(int2(_2257 + uint2(1u))));
            int2 _11822 = int2(max(0, min(_4153.x, _2540)), max(0, min(_4153.y, _2548)));
            float4 _4229 = r_current_luma.read(uint2(_11822), 0);
            float _4230 = _4229.x;
            float4 _11207 = float4(0.0);
            _11207.x = fast::max(6.099999882280826568603515625e-05, log(_4230));
            _11207.y = _4230;
            _11207.z = r_farthest_depth.read(uint2(_11822), 0).x;
            float4 _4251 = (((_11165 + _11179) + _11193) + _11207) * 0.25;
            rw_farthest_depth_mip1.write(float4(_4251.z, 0.0, 0.0, 0.0), uint2(_2255));
            if (_2949)
            {
                if (all(_2255 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _4400 = rw_frame_info.read(uint2(int2(0)));
                    float _4297 = _4400.y;
                    float _4299 = _4251.x;
                    float _11506;
                    if (_4297 < 10000.0)
                    {
                        _11506 = fast::max(0.0, _4297 + ((_4299 - _4297) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11506 = _4299;
                    }
                    _4400.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11506) * 8.0));
                    _4400.y = _11506;
                    _4400.z = _4251.y;
                    rw_frame_info.write(_4400, uint2(int2(0)));
                }
            }
            int2 _2279 = _2169 + int2(_2205, _2242);
            int2 _2291 = _2181 + int2(_2217, _2253);
            uint2 _2293 = uint2(_2279);
            int2 _4510 = int2(float2(_2279));
            int2 _11823 = int2(max(0, min(_4510.x, _2540)), max(0, min(_4510.y, _2548)));
            float4 _4586 = r_current_luma.read(uint2(_11823), 0);
            float _4587 = _4586.x;
            float4 _11231 = float4(0.0);
            _11231.x = fast::max(6.099999882280826568603515625e-05, log(_4587));
            _11231.y = _4587;
            _11231.z = r_farthest_depth.read(uint2(_11823), 0).x;
            int2 _4614 = int2(float2(int2(_2293 + uint2(0u, 1u))));
            int2 _11824 = int2(max(0, min(_4614.x, _2540)), max(0, min(_4614.y, _2548)));
            float4 _4690 = r_current_luma.read(uint2(_11824), 0);
            float _4691 = _4690.x;
            float4 _11245 = float4(0.0);
            _11245.x = fast::max(6.099999882280826568603515625e-05, log(_4691));
            _11245.y = _4691;
            _11245.z = r_farthest_depth.read(uint2(_11824), 0).x;
            int2 _4718 = int2(float2(int2(_2293 + uint2(1u, 0u))));
            int2 _11825 = int2(max(0, min(_4718.x, _2540)), max(0, min(_4718.y, _2548)));
            float4 _4794 = r_current_luma.read(uint2(_11825), 0);
            float _4795 = _4794.x;
            float4 _11259 = float4(0.0);
            _11259.x = fast::max(6.099999882280826568603515625e-05, log(_4795));
            _11259.y = _4795;
            _11259.z = r_farthest_depth.read(uint2(_11825), 0).x;
            int2 _4822 = int2(float2(int2(_2293 + uint2(1u))));
            int2 _11826 = int2(max(0, min(_4822.x, _2540)), max(0, min(_4822.y, _2548)));
            float4 _4898 = r_current_luma.read(uint2(_11826), 0);
            float _4899 = _4898.x;
            float4 _11273 = float4(0.0);
            _11273.x = fast::max(6.099999882280826568603515625e-05, log(_4899));
            _11273.y = _4899;
            _11273.z = r_farthest_depth.read(uint2(_11826), 0).x;
            float4 _4920 = (((_11231 + _11245) + _11259) + _11273) * 0.25;
            rw_farthest_depth_mip1.write(float4(_4920.z, 0.0, 0.0, 0.0), uint2(_2291));
            if (_2949)
            {
                if (all(_2291 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _5069 = rw_frame_info.read(uint2(int2(0)));
                    float _4966 = _5069.y;
                    float _4968 = _4920.x;
                    float _11508;
                    if (_4966 < 10000.0)
                    {
                        _11508 = fast::max(0.0, _4966 + ((_4968 - _4966) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11508 = _4968;
                    }
                    _5069.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11508) * 8.0));
                    _5069.y = _11508;
                    _5069.z = _4920.y;
                    rw_frame_info.write(_5069, uint2(int2(0)));
                }
            }
            if (cbSPD.mips <= 1u)
            {
                break;
            }
            float4 _5116 = spvQuadSwap(_2913, 0u);
            float4 _5118 = spvQuadSwap(_2913, 1u);
            float4 _5120 = spvQuadSwap(_2913, 2u);
            float4 _5135 = (((_2913 + _5116) + _5118) + _5120) * 0.25;
            float4 _5148 = spvQuadSwap(_3582, 0u);
            float4 _5150 = spvQuadSwap(_3582, 1u);
            float4 _5152 = spvQuadSwap(_3582, 2u);
            float4 _5167 = (((_3582 + _5148) + _5150) + _5152) * 0.25;
            float4 _5180 = spvQuadSwap(_4251, 0u);
            float4 _5182 = spvQuadSwap(_4251, 1u);
            float4 _5184 = spvQuadSwap(_4251, 2u);
            float4 _5199 = (((_4251 + _5180) + _5182) + _5184) * 0.25;
            float4 _5212 = spvQuadSwap(_4920, 0u);
            float4 _5214 = spvQuadSwap(_4920, 1u);
            float4 _5216 = spvQuadSwap(_4920, 2u);
            float4 _5231 = (((_4920 + _5212) + _5214) + _5216) * 0.25;
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2329 = int2(_1930 * uint2(16u));
                uint _2331 = _1980 / 2u;
                int _2332 = int(_2331);
                uint _2334 = _1986 / 2u;
                int _2335 = int(_2334);
                bool _5267 = 1u == _2948;
                if (_5267)
                {
                    if (all((_2329 + int2(_2332, _2335)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5380 = rw_frame_info.read(uint2(int2(0)));
                        float _5277 = _5380.y;
                        float _5279 = _5135.x;
                        float _11620;
                        if (_5277 < 10000.0)
                        {
                            _11620 = fast::max(0.0, _5277 + ((_5279 - _5277) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11620 = _5279;
                        }
                        _5380.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11620) * 8.0));
                        _5380.y = _11620;
                        _5380.z = _5135.y;
                        rw_frame_info.write(_5380, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2331][_2334] = _5135.x;
                spdIntermediateG[_2331][_2334] = _5135.y;
                spdIntermediateB[_2331][_2334] = _5135.z;
                spdIntermediateA[_2331][_2334] = _5135.w;
                uint _2355 = _2331 + 8u;
                int _2356 = int(_2355);
                if (_5267)
                {
                    if (all((_2329 + int2(_2356, _2335)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5584 = rw_frame_info.read(uint2(int2(0)));
                        float _5481 = _5584.y;
                        float _5483 = _5167.x;
                        float _11644;
                        if (_5481 < 10000.0)
                        {
                            _11644 = fast::max(0.0, _5481 + ((_5483 - _5481) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11644 = _5483;
                        }
                        _5584.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11644) * 8.0));
                        _5584.y = _11644;
                        _5584.z = _5167.y;
                        rw_frame_info.write(_5584, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2355][_2334] = _5167.x;
                spdIntermediateG[_2355][_2334] = _5167.y;
                spdIntermediateB[_2355][_2334] = _5167.z;
                spdIntermediateA[_2355][_2334] = _5167.w;
                uint _2383 = _2334 + 8u;
                int _2384 = int(_2383);
                if (_5267)
                {
                    if (all((_2329 + int2(_2332, _2384)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5788 = rw_frame_info.read(uint2(int2(0)));
                        float _5685 = _5788.y;
                        float _5687 = _5199.x;
                        float _11679;
                        if (_5685 < 10000.0)
                        {
                            _11679 = fast::max(0.0, _5685 + ((_5687 - _5685) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11679 = _5687;
                        }
                        _5788.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11679) * 8.0));
                        _5788.y = _11679;
                        _5788.z = _5199.y;
                        rw_frame_info.write(_5788, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2331][_2383] = _5199.x;
                spdIntermediateG[_2331][_2383] = _5199.y;
                spdIntermediateB[_2331][_2383] = _5199.z;
                spdIntermediateA[_2331][_2383] = _5199.w;
                if (_5267)
                {
                    if (all((_2329 + int2(_2356, _2384)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5992 = rw_frame_info.read(uint2(int2(0)));
                        float _5889 = _5992.y;
                        float _5891 = _5231.x;
                        float _11725;
                        if (_5889 < 10000.0)
                        {
                            _11725 = fast::max(0.0, _5889 + ((_5891 - _5889) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11725 = _5891;
                        }
                        _5992.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11725) * 8.0));
                        _5992.y = _11725;
                        _5992.z = _5231.y;
                        rw_frame_info.write(_5992, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2355][_2383] = _5231.x;
                spdIntermediateG[_2355][_2383] = _5231.y;
                spdIntermediateB[_2355][_2383] = _5231.z;
                spdIntermediateA[_2355][_2383] = _5231.w;
            }
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _6182 = spdIntermediateR[_1980][_1986];
            float _6186 = spdIntermediateG[_1980][_1986];
            float _6190 = spdIntermediateB[_1980][_1986];
            float4 _6195 = float4(_6182, _6186, _6190, spdIntermediateA[_1980][_1986]);
            float4 _6208 = spvQuadSwap(_6195, 0u);
            float4 _6210 = spvQuadSwap(_6195, 1u);
            float4 _6212 = spvQuadSwap(_6195, 2u);
            float4 _6227 = (((_6195 + _6208) + _6210) + _6212) * 0.25;
            bool _6150 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_6150)
            {
                uint _6160 = _1986 / 2u;
                if (2u == _2948)
                {
                    if (all((int2(_1930 * uint2(8u)) + int2(int(_1980 / 2u), int(_6160))) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _6376 = rw_frame_info.read(uint2(int2(0)));
                        float _6273 = _6376.y;
                        float _6275 = _6227.x;
                        float _11738;
                        if (_6273 < 10000.0)
                        {
                            _11738 = fast::max(0.0, _6273 + ((_6275 - _6273) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11738 = _6275;
                        }
                        _6376.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11738) * 8.0));
                        _6376.y = _11738;
                        _6376.z = _6227.y;
                        rw_frame_info.write(_6376, uint2(int2(0)));
                    }
                }
                uint _6172 = _1980 + (_6160 % 2u);
                spdIntermediateR[_6172][_1986] = _6227.x;
                spdIntermediateG[_6172][_1986] = _6227.y;
                spdIntermediateB[_6172][_1986] = _6227.z;
                spdIntermediateA[_6172][_1986] = _6227.w;
            }
            if (cbSPD.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _6452 = _2171 + (_1986 % 2u);
                float _6494 = spdIntermediateR[_6452][_2174];
                float _6498 = spdIntermediateG[_6452][_2174];
                float _6502 = spdIntermediateB[_6452][_2174];
                float4 _6507 = float4(_6494, _6498, _6502, spdIntermediateA[_6452][_2174]);
                float4 _6520 = spvQuadSwap(_6507, 0u);
                float4 _6522 = spvQuadSwap(_6507, 1u);
                float4 _6524 = spvQuadSwap(_6507, 2u);
                float4 _6539 = (((_6507 + _6520) + _6522) + _6524) * 0.25;
                if (_6150)
                {
                    uint _6470 = _1986 / 2u;
                    if (3u == _2948)
                    {
                        if (all((int2(_1930 * uint2(4u)) + int2(int(_1980 / 2u), int(_6470))) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _6688 = rw_frame_info.read(uint2(int2(0)));
                            float _6585 = _6688.y;
                            float _6587 = _6539.x;
                            float _11740;
                            if (_6585 < 10000.0)
                            {
                                _11740 = fast::max(0.0, _6585 + ((_6587 - _6585) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11740 = _6587;
                            }
                            _6688.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11740) * 8.0));
                            _6688.y = _11740;
                            _6688.z = _6539.y;
                            rw_frame_info.write(_6688, uint2(int2(0)));
                        }
                    }
                    uint _6482 = _2171 + _6470;
                    spdIntermediateR[_6482][_2174] = _6539.x;
                    spdIntermediateG[_6482][_2174] = _6539.y;
                    spdIntermediateB[_6482][_2174] = _6539.z;
                    spdIntermediateA[_6482][_2174] = _6539.w;
                }
            }
            if (cbSPD.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _6763 = (_1980 * 4u) + _1986;
                uint _6765 = _1986 * 4u;
                float _6802 = spdIntermediateR[_6763][_6765];
                float _6806 = spdIntermediateG[_6763][_6765];
                float _6810 = spdIntermediateB[_6763][_6765];
                float4 _6815 = float4(_6802, _6806, _6810, spdIntermediateA[_6763][_6765]);
                float4 _6828 = spvQuadSwap(_6815, 0u);
                float4 _6830 = spvQuadSwap(_6815, 1u);
                float4 _6832 = spvQuadSwap(_6815, 2u);
                float4 _6847 = (((_6815 + _6828) + _6830) + _6832) * 0.25;
                if (_6150)
                {
                    uint _6778 = _1980 / 2u;
                    if (4u == _2948)
                    {
                        if (all((int2(_1930 * uint2(2u)) + int2(int(_6778), int(_1986 / 2u))) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _6996 = rw_frame_info.read(uint2(int2(0)));
                            float _6893 = _6996.y;
                            float _6895 = _6847.x;
                            float _11742;
                            if (_6893 < 10000.0)
                            {
                                _11742 = fast::max(0.0, _6893 + ((_6895 - _6893) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11742 = _6895;
                            }
                            _6996.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11742) * 8.0));
                            _6996.y = _11742;
                            _6996.z = _6847.y;
                            rw_frame_info.write(_6996, uint2(int2(0)));
                        }
                    }
                    uint _6792 = _6778 + _1986;
                    spdIntermediateR[_6792][0u] = _6847.x;
                    spdIntermediateG[_6792][0u] = _6847.y;
                    spdIntermediateB[_6792][0u] = _6847.z;
                    spdIntermediateA[_6792][0u] = _6847.w;
                }
            }
            if (cbSPD.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _7099 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _7112 = spvQuadSwap(_7099, 0u);
                float4 _7114 = spvQuadSwap(_7099, 1u);
                float4 _7116 = spvQuadSwap(_7099, 2u);
                float4 _7131 = (((_7099 + _7112) + _7114) + _7116) * 0.25;
                if (_6150)
                {
                    int2 _7074 = int2(_1930);
                    float _7264 = _7131.x;
                    rw_spd_mip5.write(float4(_7264, _7131.y, 0.0, 0.0), uint2(_7074));
                    if (5u == _2948)
                    {
                        if (all(_7074 == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _7280 = rw_frame_info.read(uint2(int2(0)));
                            float _7177 = _7280.y;
                            float _11744;
                            if (_7177 < 10000.0)
                            {
                                _11744 = fast::max(0.0, _7177 + ((_7264 - _7177) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11744 = _7264;
                            }
                            _7280.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11744) * 8.0));
                            _7280.y = _11744;
                            _7280.z = _7131.y;
                            rw_frame_info.write(_7280, uint2(int2(0)));
                        }
                    }
                }
            }
            break;
        } while(false);
        if (cbSPD.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _7336 = atomic_fetch_add_explicit((volatile device atomic_uint*)&_557.spdCounterValue, 1u, memory_order_relaxed);
            spdCounter = _7336;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbSPD.numWorkGroups - 1u))
        {
            break;
        }
        uint _7392;
        uint _7396;
        uint _7345 = atomic_exchange_explicit((volatile device atomic_uint*)&_557.spdCounterValue, 0u, memory_order_relaxed);
        do
        {
            _7392 = _1980 * 4u;
            int _7394 = int(_7392);
            _7396 = _1986 * 4u;
            int _7398 = int(_7396);
            int2 _7399 = int2(_7394, _7398);
            uint2 _7410 = uint2(_7399);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _7838 = (((float4(rw_spd_mip5.read(uint2(_7399)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            bool _7874 = 6u == _2948;
            if (_7874)
            {
                if (all(_2176 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _7987 = rw_frame_info.read(uint2(int2(0)));
                    float _7884 = _7987.y;
                    float _7886 = _7838.x;
                    float _11754;
                    if (_7884 < 10000.0)
                    {
                        _11754 = fast::max(0.0, _7884 + ((_7886 - _7884) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11754 = _7886;
                    }
                    _7987.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11754) * 8.0));
                    _7987.y = _11754;
                    _7987.z = _7838.y;
                    rw_frame_info.write(_7987, uint2(int2(0)));
                }
            }
            int _7420 = int(_7392 + 2u);
            int2 _7425 = int2(_7420, _7398);
            int _7429 = int(_2171 + 1u);
            uint2 _7436 = uint2(_7425);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _8343 = (((float4(rw_spd_mip5.read(uint2(_7425)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_7429, _2175) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _8492 = rw_frame_info.read(uint2(int2(0)));
                    float _8389 = _8492.y;
                    float _8391 = _8343.x;
                    float _11764;
                    if (_8389 < 10000.0)
                    {
                        _11764 = fast::max(0.0, _8389 + ((_8391 - _8389) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11764 = _8391;
                    }
                    _8492.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11764) * 8.0));
                    _8492.y = _11764;
                    _8492.z = _8343.y;
                    rw_frame_info.write(_8492, uint2(int2(0)));
                }
            }
            int _7450 = int(_7396 + 2u);
            int2 _7451 = int2(_7394, _7450);
            int _7459 = int(_2174 + 1u);
            uint2 _7462 = uint2(_7451);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _8848 = (((float4(rw_spd_mip5.read(uint2(_7451)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_2172, _7459) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _8997 = rw_frame_info.read(uint2(int2(0)));
                    float _8894 = _8997.y;
                    float _8896 = _8848.x;
                    float _11774;
                    if (_8894 < 10000.0)
                    {
                        _11774 = fast::max(0.0, _8894 + ((_8896 - _8894) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11774 = _8896;
                    }
                    _8997.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11774) * 8.0));
                    _8997.y = _11774;
                    _8997.z = _8848.y;
                    rw_frame_info.write(_8997, uint2(int2(0)));
                }
            }
            int2 _7477 = int2(_7420, _7450);
            uint2 _7488 = uint2(_7477);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _9353 = (((float4(rw_spd_mip5.read(uint2(_7477)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_7429, _7459) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _9502 = rw_frame_info.read(uint2(int2(0)));
                    float _9399 = _9502.y;
                    float _9401 = _9353.x;
                    float _11784;
                    if (_9399 < 10000.0)
                    {
                        _11784 = fast::max(0.0, _9399 + ((_9401 - _9399) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11784 = _9401;
                    }
                    _9502.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11784) * 8.0));
                    _9502.y = _11784;
                    _9502.z = _9353.y;
                    rw_frame_info.write(_9502, uint2(int2(0)));
                }
            }
            if (cbSPD.mips <= 7u)
            {
                break;
            }
            float4 _9546 = (((_7838 + _8343) + _8848) + _9353) * 0.25;
            if (7u == _2948)
            {
                if (all(_2186 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _9695 = rw_frame_info.read(uint2(int2(0)));
                    float _9592 = _9695.y;
                    float _9594 = _9546.x;
                    float _11786;
                    if (_9592 < 10000.0)
                    {
                        _11786 = fast::max(0.0, _9592 + ((_9594 - _9592) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11786 = _9594;
                    }
                    _9695.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11786) * 8.0));
                    _9695.y = _11786;
                    _9695.z = _9546.y;
                    rw_frame_info.write(_9695, uint2(int2(0)));
                }
            }
            spdIntermediateR[_1980][_1986] = _9546.x;
            spdIntermediateG[_1980][_1986] = _9546.y;
            spdIntermediateB[_1980][_1986] = _9546.z;
            spdIntermediateA[_1980][_1986] = _9546.w;
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _9885 = spdIntermediateR[_1980][_1986];
            float _9889 = spdIntermediateG[_1980][_1986];
            float _9893 = spdIntermediateB[_1980][_1986];
            float4 _9898 = float4(_9885, _9889, _9893, spdIntermediateA[_1980][_1986]);
            float4 _9911 = spvQuadSwap(_9898, 0u);
            float4 _9913 = spvQuadSwap(_9898, 1u);
            float4 _9915 = spvQuadSwap(_9898, 2u);
            float4 _9930 = (((_9898 + _9911) + _9913) + _9915) * 0.25;
            bool _9853 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_9853)
            {
                uint _9863 = _1986 / 2u;
                if (8u == _2948)
                {
                    if (all(int2(int(_1980 / 2u), int(_9863)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _10079 = rw_frame_info.read(uint2(int2(0)));
                        float _9976 = _10079.y;
                        float _9978 = _9930.x;
                        float _11788;
                        if (_9976 < 10000.0)
                        {
                            _11788 = fast::max(0.0, _9976 + ((_9978 - _9976) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11788 = _9978;
                        }
                        _10079.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11788) * 8.0));
                        _10079.y = _11788;
                        _10079.z = _9930.y;
                        rw_frame_info.write(_10079, uint2(int2(0)));
                    }
                }
                uint _9875 = _1980 + (_9863 % 2u);
                spdIntermediateR[_9875][_1986] = _9930.x;
                spdIntermediateG[_9875][_1986] = _9930.y;
                spdIntermediateB[_9875][_1986] = _9930.z;
                spdIntermediateA[_9875][_1986] = _9930.w;
            }
            if (cbSPD.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _10155 = _2171 + (_1986 % 2u);
                float _10197 = spdIntermediateR[_10155][_2174];
                float _10201 = spdIntermediateG[_10155][_2174];
                float _10205 = spdIntermediateB[_10155][_2174];
                float4 _10210 = float4(_10197, _10201, _10205, spdIntermediateA[_10155][_2174]);
                float4 _10223 = spvQuadSwap(_10210, 0u);
                float4 _10225 = spvQuadSwap(_10210, 1u);
                float4 _10227 = spvQuadSwap(_10210, 2u);
                float4 _10242 = (((_10210 + _10223) + _10225) + _10227) * 0.25;
                if (_9853)
                {
                    uint _10173 = _1986 / 2u;
                    if (9u == _2948)
                    {
                        if (all(int2(int(_1980 / 2u), int(_10173)) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10391 = rw_frame_info.read(uint2(int2(0)));
                            float _10288 = _10391.y;
                            float _10290 = _10242.x;
                            float _11790;
                            if (_10288 < 10000.0)
                            {
                                _11790 = fast::max(0.0, _10288 + ((_10290 - _10288) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11790 = _10290;
                            }
                            _10391.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11790) * 8.0));
                            _10391.y = _11790;
                            _10391.z = _10242.y;
                            rw_frame_info.write(_10391, uint2(int2(0)));
                        }
                    }
                    uint _10185 = _2171 + _10173;
                    spdIntermediateR[_10185][_2174] = _10242.x;
                    spdIntermediateG[_10185][_2174] = _10242.y;
                    spdIntermediateB[_10185][_2174] = _10242.z;
                    spdIntermediateA[_10185][_2174] = _10242.w;
                }
            }
            if (cbSPD.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _10466 = _7392 + _1986;
                float _10505 = spdIntermediateR[_10466][_7396];
                float _10509 = spdIntermediateG[_10466][_7396];
                float _10513 = spdIntermediateB[_10466][_7396];
                float4 _10518 = float4(_10505, _10509, _10513, spdIntermediateA[_10466][_7396]);
                float4 _10531 = spvQuadSwap(_10518, 0u);
                float4 _10533 = spvQuadSwap(_10518, 1u);
                float4 _10535 = spvQuadSwap(_10518, 2u);
                float4 _10550 = (((_10518 + _10531) + _10533) + _10535) * 0.25;
                if (_9853)
                {
                    uint _10481 = _1980 / 2u;
                    if (10u == _2948)
                    {
                        if (all(int2(int(_10481), int(_1986 / 2u)) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10699 = rw_frame_info.read(uint2(int2(0)));
                            float _10596 = _10699.y;
                            float _10598 = _10550.x;
                            float _11792;
                            if (_10596 < 10000.0)
                            {
                                _11792 = fast::max(0.0, _10596 + ((_10598 - _10596) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11792 = _10598;
                            }
                            _10699.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11792) * 8.0));
                            _10699.y = _11792;
                            _10699.z = _10550.y;
                            rw_frame_info.write(_10699, uint2(int2(0)));
                        }
                    }
                    uint _10495 = _10481 + _1986;
                    spdIntermediateR[_10495][0u] = _10550.x;
                    spdIntermediateG[_10495][0u] = _10550.y;
                    spdIntermediateB[_10495][0u] = _10550.z;
                    spdIntermediateA[_10495][0u] = _10550.w;
                }
            }
            if (cbSPD.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _10802 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _10815 = spvQuadSwap(_10802, 0u);
                float4 _10817 = spvQuadSwap(_10802, 1u);
                float4 _10819 = spvQuadSwap(_10802, 2u);
                float4 _10834 = (((_10802 + _10815) + _10817) + _10819) * 0.25;
                if (_9853)
                {
                    if (11u == _2948)
                    {
                        if (all(bool2(true)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10983 = rw_frame_info.read(uint2(int2(0)));
                            float _10880 = _10983.y;
                            float _10882 = _10834.x;
                            float _11794;
                            if (_10880 < 10000.0)
                            {
                                _11794 = fast::max(0.0, _10880 + ((_10882 - _10880) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11794 = _10882;
                            }
                            _10983.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11794) * 8.0));
                            _10983.y = _11794;
                            _10983.z = _10834.y;
                            rw_frame_info.write(_10983, uint2(int2(0)));
                        }
                    }
                }
            }
            break;
        } while(false);
        break;
    } while(false);
}

)FZMSL",
            256, 1, 1, srv, uav, cb, 2, 4, 2
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_motion_vectors", 0, false},
            {L"r_input_depth", 1, false},
            {L"r_input_color_jittered", 2, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_dilated_motion_vectors", 3, false},
            {L"rw_dilated_depth", 4, false},
            {L"rw_reconstructed_previous_nearest_depth", 5, true},
            {L"rw_farthest_depth", 6, false},
            {L"rw_current_luma", 7, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 8, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>
#include <metal_atomic>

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

struct rw_reconstructed_previous_nearest_depth
{
    uint nextDepth[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 9> _510 = spvUnsafeArray<int2, 9>({ int2(0), int2(1, 0), int2(0, 1), int2(0, -1), int2(-1, 0), int2(-1, 1), int2(1), int2(-1), int2(1, -1) });
constant spvUnsafeArray<int2, 4> _1296 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_previous_nearest_depth& _266 [[buffer(5)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(8)]], texture2d<float> r_input_motion_vectors [[texture(0)]], depth2d<float, access::read> r_input_depth [[texture(1)]], texture2d<float> r_input_color_jittered [[texture(2)]], texture2d<float, access::write> rw_dilated_motion_vectors [[texture(3)]], texture2d<float, access::write> rw_dilated_depth [[texture(4)]], texture2d<float, access::write> rw_farthest_depth [[texture(6)]], texture2d<float, access::write> rw_current_luma [[texture(7)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _666 = uint2(cbFSR3Upscaler.iRenderSize);
        if (any(gl_GlobalInvocationID.xy >= _666))
        {
            break;
        }
        int2 _674 = int2(gl_GlobalInvocationID.xy);
        spvUnsafeArray<float, 9> _759;
        for (int _1277 = 0; _1277 < 9; )
        {
            _759[_1277] = r_input_depth.read(uint2((_674 + _510[_1277])), 0);
            _1277++;
            continue;
        }
        float _1279;
        int2 _1280;
        float _1281;
        _1281 = _759[0];
        _1280 = _674;
        _1279 = _759[0];
        float _1288;
        int2 _1290;
        float _1292;
        for (int _1278 = 1; _1278 < 9; _1281 = _1292, _1280 = _1290, _1279 = _1288, _1278++)
        {
            int2 _806 = _674 + _510[_1278];
            if (all(uint2(_806) < _666))
            {
                bool _817 = _759[_1278] > _1281;
                float _1289;
                if (_817)
                {
                    _1289 = fast::min(_1279, _759[_1278]);
                }
                else
                {
                    _1289 = _1279;
                }
                _1292 = _817 ? _759[_1278] : _1281;
                _1290 = select(_1280, _806, bool2(_817));
                _1288 = _1289;
            }
            else
            {
                _1292 = _1281;
                _1290 = _1280;
                _1288 = _1279;
            }
        }
        float2 _879 = r_input_motion_vectors.read(uint2(_1280), 0).xy * cbFSR3Upscaler.fMotionVectorScale;
        float2 _923 = float2(cbFSR3Upscaler.iRenderSize);
        float2 _1036 = ((((float2(_674) + float2(0.5)) / _923) + (_879 * float(length(_879 * float2(3840.0, 2160.0)) > mix(0.25, 0.75, fast::clamp(fast::min((cbFSR3Upscaler.fDeviceToViewDepth.y / (_1281 - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor, 65504.0) * 0.00999999977648258209228515625, 0.0, 1.0))))) * _923) - float2(0.5);
        int2 _1039 = int2(floor(_1036));
        float2 _1079 = fract(_1036);
        float _1048 = _1079.x;
        float _1049 = 1.0 - _1048;
        float _1051 = _1079.y;
        float _1052 = 1.0 - _1051;
        spvUnsafeArray<float, 4> _1262 = spvUnsafeArray<float, 4>({ _1049 * _1052, _1048 * _1052, _1049 * _1051, _1048 * _1051 });
        spvUnsafeArray<float, 4> _1226 = _1262;
        for (int _1282 = 0; _1282 < 4; _1282++)
        {
            if (_1226[_1282] > 0.0006099999882280826568603515625)
            {
                int2 _948 = _1039 + _1296[_1282];
                uint2 _1087 = uint2(_948);
                if (all(_1087 < _666))
                {
                    do
                    {
                        if (any(_1087 >= _666))
                        {
                            break;
                        }
                        uint _1116 = atomic_fetch_max_explicit((device atomic_uint*)&_266.nextDepth[(_948.y * cbFSR3Upscaler.iRenderSize.x) + _948.x], as_type<uint>(_1281), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        rw_dilated_motion_vectors.write(float4(_879, 0.0, 0.0), uint2(_674));
        rw_dilated_depth.write(float4(_1281, 0.0, 0.0, 0.0), uint2(_674));
        rw_farthest_depth.write(float4(fast::min((cbFSR3Upscaler.fDeviceToViewDepth.y / (_1279 - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor, 65504.0), 0.0, 0.0, 0.0), uint2(_674));
        rw_current_luma.write(float4(dot(fast::max(float3(0.0), r_input_color_jittered.read(uint2(_674), 0).xyz), float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875)), 0.0, 0.0, 0.0), uint2(_674));
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 3, 5, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_reconstructed_previous_nearest_depth", 0, true},
            {L"r_dilated_motion_vectors", 1, false},
            {L"r_dilated_depth", 2, false},
            {L"r_reactive_mask", 3, false},
            {L"r_transparency_and_composition_mask", 4, false},
            {L"r_accumulation", 5, false},
            {L"r_shading_change", 6, false},
            {L"r_current_luma", 7, false},
            {L"r_input_exposure", 8, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_dilated_reactive_masks", 9, false},
            {L"rw_new_locks", 10, false},
            {L"rw_accumulation", 11, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 12, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wmissing-prototypes"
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

struct r_reconstructed_previous_nearest_depth
{
    uint previousDepth[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float _2976 = {};

constant spvUnsafeArray<int2, 9> _975 = spvUnsafeArray<int2, 9>({ int2(0), int2(-1), int2(0, -1), int2(1, -1), int2(-1, 0), int2(1, 0), int2(-1, 1), int2(0, 1), int2(1) });
constant spvUnsafeArray<uint, 4> _1100 = spvUnsafeArray<uint, 4>({ 23u, 45u, 209u, 417u });
constant spvUnsafeArray<int2, 4> _3024 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_reconstructed_previous_nearest_depth& _414 [[buffer(0)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(12)]], texture2d<float> r_dilated_motion_vectors [[texture(1)]], texture2d<float> r_dilated_depth [[texture(2)]], texture2d<float> r_reactive_mask [[texture(3)]], texture2d<float> r_transparency_and_composition_mask [[texture(4)]], texture2d<float> r_accumulation [[texture(5)]], texture2d<float> r_shading_change [[texture(6)]], texture2d<float> r_current_luma [[texture(7)]], texture2d<float> r_input_exposure [[texture(8)]], texture2d<float, access::write> rw_dilated_reactive_masks [[texture(9)]], texture2d<float, access::write> rw_new_locks [[texture(10)]], texture2d<float, access::write> rw_accumulation [[texture(11)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _1330 = uint2(cbFSR3Upscaler.iRenderSize);
        if (any(gl_GlobalInvocationID.xy >= _1330))
        {
            break;
        }
        int2 _1338 = int2(gl_GlobalInvocationID.xy);
        float2 _1419 = float2(_1338) + float2(0.5);
        float2 _1421 = float2(cbFSR3Upscaler.iRenderSize);
        float2 _1422 = _1419 / _1421;
        float2 _1491 = r_dilated_motion_vectors.read(uint2(_1338), 0).xy;
        float _1539 = cbFSR3Upscaler.fDeviceToViewDepth.y / (r_dilated_depth.read(uint2(_1338), 0).x - cbFSR3Upscaler.fDeviceToViewDepth.x);
        float _1582 = _1539 * cbFSR3Upscaler.fViewSpaceToMetersFactor;
        float _1712 = length(_1491 * float2(3840.0, 2160.0));
        float2 _1727 = ((_1422 + (_1491 * float(_1712 > mix(0.25, 0.75, fast::clamp(fast::min(_1582, 65504.0) * 0.00999999977648258209228515625, 0.0, 1.0))))) * _1421) - float2(0.5);
        int2 _1730 = int2(floor(_1727));
        float2 _1770 = fract(_1727);
        float _1739 = _1770.x;
        float _1740 = 1.0 - _1739;
        float _1742 = _1770.y;
        float _1743 = 1.0 - _1742;
        spvUnsafeArray<float, 4> _2864 = spvUnsafeArray<float, 4>({ _1740 * _1743, _1739 * _1743, _1740 * _1742, _1739 * _1742 });
        spvUnsafeArray<float, 4> _2840 = _2864;
        bool _2920;
        float _2921;
        float _2922;
        _2922 = 0.0;
        _2921 = 0.0;
        _2920 = true;
        bool _2996;
        float _2999;
        float _3002;
        for (int _2919 = 0; (_2919 < 4) && _2920; _2922 = _3002, _2921 = _2999, _2920 = _2996, _2919++)
        {
            int2 _1788 = _1730 + _3024[_2919];
            int _1815 = max(0, min(_1788.x, (cbFSR3Upscaler.iRenderSize.x - 1)));
            int _1825 = max(0, min(_1788.y, (cbFSR3Upscaler.iRenderSize.y - 1)));
            uint2 _1833 = uint2(int2(_1815, _1825));
            if (all(_1833 < _1330))
            {
                bool _2997;
                float _3000;
                float _3003;
                if (_2840[_2919] > 0.0006099999882280826568603515625)
                {
                    float _2988;
                    do
                    {
                        if (any(_1833 >= _1330))
                        {
                            _2988 = 0.0;
                            break;
                        }
                        _2988 = as_type<float>(_414.previousDepth[(_1825 * cbFSR3Upscaler.iRenderSize.x) + _1815]);
                        break;
                    } while(false);
                    float _1882 = cbFSR3Upscaler.fDeviceToViewDepth.y / (_2988 - cbFSR3Upscaler.fDeviceToViewDepth.x);
                    float _1629 = _1539 - _1882;
                    bool _1633 = _2920 && (_1629 > 1.1754943508222875079687365372222e-38);
                    float _3001;
                    float _3004;
                    if (_1633)
                    {
                        _3004 = _2922 + (fast::clamp(((1.3699999726668465882539749145508e-05 * length(_1421 * 0.5)) * fast::max(_1539, _1882)) / _1629, 0.0, 1.0) * _2840[_2919]);
                        _3001 = _2921 + _2840[_2919];
                    }
                    else
                    {
                        _3004 = _2922;
                        _3001 = _2921;
                    }
                    _3003 = _3004;
                    _3000 = _3001;
                    _2997 = _1633;
                }
                else
                {
                    _3003 = _2922;
                    _3000 = _2921;
                    _2997 = _2920;
                }
                _3002 = _3003;
                _2999 = _3000;
                _2996 = _2997;
            }
            else
            {
                _3002 = _2922;
                _2999 = _2921;
                _2996 = _2920;
            }
        }
        float _2923;
        if (_2920 && (_2921 > 0.0))
        {
            _2923 = fast::clamp(1.0 - (_2922 / _2921), 0.0, 1.0);
        }
        else
        {
            _2923 = 0.0;
        }
        int _2924;
        float _2925;
        _2925 = 0.0;
        _2924 = -1;
        float _2987;
        for (; _2924 <= 1; _2925 = _2987, _2924++)
        {
            _2987 = _2925;
            for (int _2985 = -1; _2985 <= 1; )
            {
                int2 _1962 = _1338 + int2(_2985, _2924);
                _2987 = fast::max(_2987, r_reactive_mask.read(uint2(int2(max(0, min(_1962.x, (cbFSR3Upscaler.iRenderSize.x - 1))), max(0, min(_1962.y, (cbFSR3Upscaler.iRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fReactivenessScale);
                _2985++;
                continue;
            }
        }
        float2 _2057 = float2(cbFSR3Upscaler.iMaxRenderSize);
        float2 _2075 = float2(int2(_1421 * 0.5));
        float _2117 = fast::max(_2925, fast::clamp(r_shading_change.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min((_1422 - (cbFSR3Upscaler.fJitter / _1421)) * _2075, _2075 - float2(0.5))) / float2(int2(_2057 * 0.5))), level(0.0)).x * cbFSR3Upscaler.fShadingChangeScale, 0.0, 1.0));
        float2 _2141 = _1422 + _1491;
        int2 _2145 = int2(_2141 * _1421);
        float _2211 = (cbFSR3Upscaler.fDeviceToViewDepth.y / (r_dilated_depth.read(uint2(_2145), 0).x - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor;
        float _2279 = fast::max(_2211, _1582);
        float _2926;
        if (_2279 != 0.0)
        {
            _2926 = fast::min(_2211, _1582) / _2279;
        }
        else
        {
            _2926 = 0.0;
        }
        float _2429 = _2141.x;
        bool _2430 = _2429 >= 0.0;
        bool _2436;
        if (_2430)
        {
            _2436 = _2429 <= 1.0;
        }
        else
        {
            _2436 = _2430;
        }
        bool _2448;
        if (_2436)
        {
            float _2439 = _2141.y;
            bool _2440 = _2439 >= 0.0;
            bool _2446;
            if (_2440)
            {
                _2446 = _2439 <= 1.0;
            }
            else
            {
                _2446 = _2440;
            }
            _2448 = _2446;
        }
        else
        {
            _2448 = _2436;
        }
        float _2927;
        if (_2448)
        {
            float2 _2468 = float2(cbFSR3Upscaler.iPreviousFrameRenderSize);
            _2927 = fast::clamp(r_accumulation.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_2141 * _2468, _2468 - float2(0.5))) / _2057), level(0.0)).x, 0.0, 1.0);
        }
        else
        {
            _2927 = 0.0;
        }
        float _2512 = mix(_2927, 0.0, _2117);
        float _2527 = mix(_2512, fast::min(cbFSR3Upscaler.fMinDisocclusionAccumulation, _2512), _2923);
        float _2417 = _2527 * float(round(_2527 * 100.0) > 1.0);
        rw_accumulation.write(float4(fast::clamp(_2417 + cbFSR3Upscaler.fAccumulationAddedPerFrame, 0.0, 1.0), 0.0, 0.0, 0.0), uint2(_1338));
        rw_dilated_reactive_masks.write(float4(fast::max(((1.0 - fast::clamp(length(r_dilated_motion_vectors.read(uint2(_2145), 0).xy * float2(3840.0, 2160.0)) / _1712, 0.0, 1.0)) * _2926) * fast::clamp(_1712 * 0.100000001490116119384765625, 0.0, 1.0), r_transparency_and_composition_mask.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_1419, _1421 - float2(0.5))) / float2(int2(r_transparency_and_composition_mask.get_width(), r_transparency_and_composition_mask.get_height()))), level(0.0)).x), _2923, _2117, _2417), uint2(_1338));
        float _2963;
        do
        {
            float _2957;
            float _2962;
            _2962 = 1.1754943508222875079687365372222e-38;
            _2957 = 3.4028234663852885981170418348452e+38;
            spvUnsafeArray<float, 9> _2551;
            for (int _2940 = 0; _2940 < 9; )
            {
                int2 _2708 = _1338 + _975[_2940];
                float4 _2756 = r_input_exposure.read(uint2(int2(0)), 0);
                float _2757 = _2756.x;
                _2551[_2940] = r_current_luma.read(uint2(int2(max(0, min(_2708.x, (cbFSR3Upscaler.iRenderSize.x - 1))), max(0, min(_2708.y, (cbFSR3Upscaler.iRenderSize.y - 1))))), 0).x * ((_2757 == 0.0) ? 1.0 : _2757);
                _2962 = fast::max(_2962, _2551[_2940]);
                _2957 = fast::min(_2957, _2551[_2940]);
                _2940++;
                continue;
            }
            float _2942;
            float _2943;
            uint _2947;
            _2947 = 1u;
            _2943 = 3.4028234663852885981170418348452e+38;
            _2942 = 0.0;
            float _3010;
            float _3011;
            uint _3012;
            for (int _2941 = 1, _2978 = 1; _2941 < 9; _2978++, _2947 = _3012, _2943 = _3011, _2942 = _3010, _2941++)
            {
                if ((abs(_2551[_2941] - _2551[0]) / (_2962 - _2957)) < 0.89999997615814208984375)
                {
                    _3012 = _2947 | (1u << uint(_2978));
                    _3011 = _2943;
                    _3010 = _2942;
                }
                else
                {
                    _3012 = _2947;
                    _3011 = fast::min(_2943, _2551[_2941]);
                    _3010 = fast::max(_2942, _2551[_2941]);
                }
            }
            bool _2649 = _2551[0] > _2942;
            bool _2657;
            if (!_2649)
            {
                _2657 = _2551[0] < _2943;
            }
            else
            {
                _2657 = _2649;
            }
            if (!_2657)
            {
                _2963 = 0.0;
                break;
            }
            bool _2948;
            float _2964;
            int _2944 = 0;
            for (;;)
            {
                if (uint(_2944) < 4u)
                {
                    if ((_2947 & _1100[_2944]) == _1100[_2944])
                    {
                        _2964 = 0.0;
                        _2948 = true;
                        break;
                    }
                    _2944++;
                    continue;
                }
                else
                {
                    _2964 = _2976;
                    _2948 = false;
                    break;
                }
            }
            if (_2948)
            {
                _2963 = _2964;
                break;
            }
            _2963 = 1.0 - (_2957 / _2962);
            break;
        } while(false);
        if (_2963 > 0.00999999977648258209228515625)
        {
            rw_new_locks.write(float4(_2963, 0.0, 0.0, 0.0), uint2(int2(floor(((_1419 - cbFSR3Upscaler.fJitter) / _1421) * float2(cbFSR3Upscaler.iUpscaleSize)))));
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 9, 3, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_RCAS: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_exposure", 0, false},
            {L"r_rcas_input", 1, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_upscaled_output", 2, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbRCAS", 4, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct cbRCAS_t
{
    uint4 rcasConfig;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(64u, 1u, 1u);

kernel void main0(constant cbRCAS_t& cbRCAS [[buffer(4)]], texture2d<float> r_input_exposure [[texture(0)]], texture2d<float> r_rcas_input [[texture(1)]], texture2d<float, access::write> rw_upscaled_output [[texture(2)]], uint3 gl_LocalInvocationID [[thread_position_in_threadgroup]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]])
{
    uint2 _858 = uint2(extract_bits(gl_LocalInvocationID.x, uint(1), uint(3)), insert_bits(extract_bits(gl_LocalInvocationID.x, uint(3), uint(3)), gl_LocalInvocationID.x, uint(0), uint(1))) + uint2(gl_WorkGroupID.x << 4u, gl_WorkGroupID.y << 4u);
    int2 _1067 = int2(_858);
    float4 _1419 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1420 = _1419.x;
    float3 _1402 = r_rcas_input.read(uint2((_1067 + int2(0, -1))), 0).xyz * ((_1420 == 0.0) ? 1.0 : _1420);
    float _1404 = _1402.x;
    float _1406 = _1402.y;
    float _1408 = _1402.z;
    float4 _1452 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1453 = _1452.x;
    float3 _1435 = r_rcas_input.read(uint2((_1067 + int2(-1, 0))), 0).xyz * ((_1453 == 0.0) ? 1.0 : _1453);
    float _1437 = _1435.x;
    float _1439 = _1435.y;
    float _1441 = _1435.z;
    float4 _1485 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1486 = _1485.x;
    float3 _1468 = r_rcas_input.read(uint2(_1067), 0).xyz * ((_1486 == 0.0) ? 1.0 : _1486);
    float _1470 = _1468.x;
    float _1472 = _1468.y;
    float _1474 = _1468.z;
    float4 _1518 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1519 = _1518.x;
    float3 _1501 = r_rcas_input.read(uint2((_1067 + int2(1, 0))), 0).xyz * ((_1519 == 0.0) ? 1.0 : _1519);
    float _1503 = _1501.x;
    float _1505 = _1501.y;
    float _1507 = _1501.z;
    float4 _1551 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1552 = _1551.x;
    float3 _1534 = r_rcas_input.read(uint2((_1067 + int2(0, 1))), 0).xyz * ((_1552 == 0.0) ? 1.0 : _1552);
    float _1536 = _1534.x;
    float _1538 = _1534.y;
    float _1540 = _1534.z;
    float _1158 = (_1408 * 0.5) + ((_1404 * 0.5) + _1406);
    float _1165 = (_1441 * 0.5) + ((_1437 * 0.5) + _1439);
    float _1172 = (_1474 * 0.5) + ((_1470 * 0.5) + _1472);
    float _1179 = (_1507 * 0.5) + ((_1503 * 0.5) + _1505);
    float _1186 = (_1540 * 0.5) + ((_1536 * 0.5) + _1538);
    float _1216 = fast::max(fast::max(_1158, fast::max(_1165, _1172)), fast::max(_1179, _1186)) - fast::min(fast::min(_1158, fast::min(_1165, _1172)), fast::min(_1179, _1186));
    float _1614 = as_type<float>(2129764351u - as_type<uint>(_1216));
    float _1630 = fast::min(fast::min(_1404, fast::min(_1437, _1503)), _1536);
    float _1642 = fast::min(fast::min(_1406, fast::min(_1439, _1505)), _1538);
    float _1654 = fast::min(fast::min(_1408, fast::min(_1441, _1507)), _1540);
    float _1246 = fast::max(fast::max(_1404, fast::max(_1437, _1503)), _1536);
    float _1252 = fast::max(fast::max(_1406, fast::max(_1439, _1505)), _1538);
    float _1258 = fast::max(fast::max(_1408, fast::max(_1441, _1507)), _1540);
    float _1715 = as_type<float>(cbRCAS.rcasConfig.x);
    float _1331 = (fast::max(-0.1875, fast::min(fast::max(fast::max(-(_1630 * (0.25 / _1246)), (1.0 - _1246) * (1.0 / ((4.0 * _1630) + (-4.0)))), fast::max(fast::max(-(_1642 * (0.25 / _1252)), (1.0 - _1252) * (1.0 / ((4.0 * _1642) + (-4.0)))), fast::max(-(_1654 * (0.25 / _1258)), (1.0 - _1258) * (1.0 / ((4.0 * _1654) + (-4.0)))))), 0.0)) * _1715) * (((-0.5) * fast::clamp(abs((0.25 * (((_1158 + _1165) + _1179) + _1186)) - _1172) * (_1614 * (((-_1614) * _1216) + 2.0)), 0.0, 1.0)) + 1.0);
    float _1334 = (4.0 * _1331) + 1.0;
    float _1739 = as_type<float>(2129764351u - as_type<uint>(_1334));
    float _1731 = _1739 * (((-_1739) * _1334) + 2.0);
    float4 _1744 = r_input_exposure.read(uint2(int2(0)), 0);
    float _1745 = _1744.x;
    rw_upscaled_output.write(float4(float3(((_1331 * (((_1404 + _1437) + _1536) + _1503)) + _1470) * _1731, ((_1331 * (((_1406 + _1439) + _1538) + _1505)) + _1472) * _1731, ((_1331 * (((_1408 + _1441) + _1540) + _1507)) + _1474) * _1731) / float3((_1745 == 0.0) ? 1.0 : _1745), 1.0), uint2(_1067));
    uint _862 = _858.x;
    uint _863 = _862 + 8u;
    uint2 _4367 = _858;
    _4367.x = _863;
    int2 _1913 = int2(_4367);
    float4 _2265 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2266 = _2265.x;
    float3 _2248 = r_rcas_input.read(uint2((_1913 + int2(0, -1))), 0).xyz * ((_2266 == 0.0) ? 1.0 : _2266);
    float _2250 = _2248.x;
    float _2252 = _2248.y;
    float _2254 = _2248.z;
    float4 _2298 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2299 = _2298.x;
    float3 _2281 = r_rcas_input.read(uint2((_1913 + int2(-1, 0))), 0).xyz * ((_2299 == 0.0) ? 1.0 : _2299);
    float _2283 = _2281.x;
    float _2285 = _2281.y;
    float _2287 = _2281.z;
    float4 _2331 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2332 = _2331.x;
    float3 _2314 = r_rcas_input.read(uint2(_1913), 0).xyz * ((_2332 == 0.0) ? 1.0 : _2332);
    float _2316 = _2314.x;
    float _2318 = _2314.y;
    float _2320 = _2314.z;
    float4 _2364 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2365 = _2364.x;
    float3 _2347 = r_rcas_input.read(uint2((_1913 + int2(1, 0))), 0).xyz * ((_2365 == 0.0) ? 1.0 : _2365);
    float _2349 = _2347.x;
    float _2351 = _2347.y;
    float _2353 = _2347.z;
    float4 _2397 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2398 = _2397.x;
    float3 _2380 = r_rcas_input.read(uint2((_1913 + int2(0, 1))), 0).xyz * ((_2398 == 0.0) ? 1.0 : _2398);
    float _2382 = _2380.x;
    float _2384 = _2380.y;
    float _2386 = _2380.z;
    float _2004 = (_2254 * 0.5) + ((_2250 * 0.5) + _2252);
    float _2011 = (_2287 * 0.5) + ((_2283 * 0.5) + _2285);
    float _2018 = (_2320 * 0.5) + ((_2316 * 0.5) + _2318);
    float _2025 = (_2353 * 0.5) + ((_2349 * 0.5) + _2351);
    float _2032 = (_2386 * 0.5) + ((_2382 * 0.5) + _2384);
    float _2062 = fast::max(fast::max(_2004, fast::max(_2011, _2018)), fast::max(_2025, _2032)) - fast::min(fast::min(_2004, fast::min(_2011, _2018)), fast::min(_2025, _2032));
    float _2460 = as_type<float>(2129764351u - as_type<uint>(_2062));
    float _2476 = fast::min(fast::min(_2250, fast::min(_2283, _2349)), _2382);
    float _2488 = fast::min(fast::min(_2252, fast::min(_2285, _2351)), _2384);
    float _2500 = fast::min(fast::min(_2254, fast::min(_2287, _2353)), _2386);
    float _2092 = fast::max(fast::max(_2250, fast::max(_2283, _2349)), _2382);
    float _2098 = fast::max(fast::max(_2252, fast::max(_2285, _2351)), _2384);
    float _2104 = fast::max(fast::max(_2254, fast::max(_2287, _2353)), _2386);
    float _2177 = (fast::max(-0.1875, fast::min(fast::max(fast::max(-(_2476 * (0.25 / _2092)), (1.0 - _2092) * (1.0 / ((4.0 * _2476) + (-4.0)))), fast::max(fast::max(-(_2488 * (0.25 / _2098)), (1.0 - _2098) * (1.0 / ((4.0 * _2488) + (-4.0)))), fast::max(-(_2500 * (0.25 / _2104)), (1.0 - _2104) * (1.0 / ((4.0 * _2500) + (-4.0)))))), 0.0)) * _1715) * (((-0.5) * fast::clamp(abs((0.25 * (((_2004 + _2011) + _2025) + _2032)) - _2018) * (_2460 * (((-_2460) * _2062) + 2.0)), 0.0, 1.0)) + 1.0);
    float _2180 = (4.0 * _2177) + 1.0;
    float _2585 = as_type<float>(2129764351u - as_type<uint>(_2180));
    float _2577 = _2585 * (((-_2585) * _2180) + 2.0);
    float4 _2590 = r_input_exposure.read(uint2(int2(0)), 0);
    float _2591 = _2590.x;
    rw_upscaled_output.write(float4(float3(((_2177 * (((_2250 + _2283) + _2382) + _2349)) + _2316) * _2577, ((_2177 * (((_2252 + _2285) + _2384) + _2351)) + _2318) * _2577, ((_2177 * (((_2254 + _2287) + _2386) + _2353)) + _2320) * _2577) / float3((_2591 == 0.0) ? 1.0 : _2591), 1.0), uint2(_1913));
    uint2 _4698 = uint2(_863, _858.y + 8u);
    int2 _2759 = int2(_4698);
    float4 _3111 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3112 = _3111.x;
    float3 _3094 = r_rcas_input.read(uint2((_2759 + int2(0, -1))), 0).xyz * ((_3112 == 0.0) ? 1.0 : _3112);
    float _3096 = _3094.x;
    float _3098 = _3094.y;
    float _3100 = _3094.z;
    float4 _3144 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3145 = _3144.x;
    float3 _3127 = r_rcas_input.read(uint2((_2759 + int2(-1, 0))), 0).xyz * ((_3145 == 0.0) ? 1.0 : _3145);
    float _3129 = _3127.x;
    float _3131 = _3127.y;
    float _3133 = _3127.z;
    float4 _3177 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3178 = _3177.x;
    float3 _3160 = r_rcas_input.read(uint2(_2759), 0).xyz * ((_3178 == 0.0) ? 1.0 : _3178);
    float _3162 = _3160.x;
    float _3164 = _3160.y;
    float _3166 = _3160.z;
    float4 _3210 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3211 = _3210.x;
    float3 _3193 = r_rcas_input.read(uint2((_2759 + int2(1, 0))), 0).xyz * ((_3211 == 0.0) ? 1.0 : _3211);
    float _3195 = _3193.x;
    float _3197 = _3193.y;
    float _3199 = _3193.z;
    float4 _3243 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3244 = _3243.x;
    float3 _3226 = r_rcas_input.read(uint2((_2759 + int2(0, 1))), 0).xyz * ((_3244 == 0.0) ? 1.0 : _3244);
    float _3228 = _3226.x;
    float _3230 = _3226.y;
    float _3232 = _3226.z;
    float _2850 = (_3100 * 0.5) + ((_3096 * 0.5) + _3098);
    float _2857 = (_3133 * 0.5) + ((_3129 * 0.5) + _3131);
    float _2864 = (_3166 * 0.5) + ((_3162 * 0.5) + _3164);
    float _2871 = (_3199 * 0.5) + ((_3195 * 0.5) + _3197);
    float _2878 = (_3232 * 0.5) + ((_3228 * 0.5) + _3230);
    float _2908 = fast::max(fast::max(_2850, fast::max(_2857, _2864)), fast::max(_2871, _2878)) - fast::min(fast::min(_2850, fast::min(_2857, _2864)), fast::min(_2871, _2878));
    float _3306 = as_type<float>(2129764351u - as_type<uint>(_2908));
    float _3322 = fast::min(fast::min(_3096, fast::min(_3129, _3195)), _3228);
    float _3334 = fast::min(fast::min(_3098, fast::min(_3131, _3197)), _3230);
    float _3346 = fast::min(fast::min(_3100, fast::min(_3133, _3199)), _3232);
    float _2938 = fast::max(fast::max(_3096, fast::max(_3129, _3195)), _3228);
    float _2944 = fast::max(fast::max(_3098, fast::max(_3131, _3197)), _3230);
    float _2950 = fast::max(fast::max(_3100, fast::max(_3133, _3199)), _3232);
    float _3023 = (fast::max(-0.1875, fast::min(fast::max(fast::max(-(_3322 * (0.25 / _2938)), (1.0 - _2938) * (1.0 / ((4.0 * _3322) + (-4.0)))), fast::max(fast::max(-(_3334 * (0.25 / _2944)), (1.0 - _2944) * (1.0 / ((4.0 * _3334) + (-4.0)))), fast::max(-(_3346 * (0.25 / _2950)), (1.0 - _2950) * (1.0 / ((4.0 * _3346) + (-4.0)))))), 0.0)) * _1715) * (((-0.5) * fast::clamp(abs((0.25 * (((_2850 + _2857) + _2871) + _2878)) - _2864) * (_3306 * (((-_3306) * _2908) + 2.0)), 0.0, 1.0)) + 1.0);
    float _3026 = (4.0 * _3023) + 1.0;
    float _3431 = as_type<float>(2129764351u - as_type<uint>(_3026));
    float _3423 = _3431 * (((-_3431) * _3026) + 2.0);
    float4 _3436 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3437 = _3436.x;
    rw_upscaled_output.write(float4(float3(((_3023 * (((_3096 + _3129) + _3228) + _3195)) + _3162) * _3423, ((_3023 * (((_3098 + _3131) + _3230) + _3197)) + _3164) * _3423, ((_3023 * (((_3100 + _3133) + _3232) + _3199)) + _3166) * _3423) / float3((_3437 == 0.0) ? 1.0 : _3437), 1.0), uint2(_2759));
    _4698.x = _862;
    int2 _3605 = int2(_4698);
    float4 _3957 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3958 = _3957.x;
    float3 _3940 = r_rcas_input.read(uint2((_3605 + int2(0, -1))), 0).xyz * ((_3958 == 0.0) ? 1.0 : _3958);
    float _3942 = _3940.x;
    float _3944 = _3940.y;
    float _3946 = _3940.z;
    float4 _3990 = r_input_exposure.read(uint2(int2(0)), 0);
    float _3991 = _3990.x;
    float3 _3973 = r_rcas_input.read(uint2((_3605 + int2(-1, 0))), 0).xyz * ((_3991 == 0.0) ? 1.0 : _3991);
    float _3975 = _3973.x;
    float _3977 = _3973.y;
    float _3979 = _3973.z;
    float4 _4023 = r_input_exposure.read(uint2(int2(0)), 0);
    float _4024 = _4023.x;
    float3 _4006 = r_rcas_input.read(uint2(_3605), 0).xyz * ((_4024 == 0.0) ? 1.0 : _4024);
    float _4008 = _4006.x;
    float _4010 = _4006.y;
    float _4012 = _4006.z;
    float4 _4056 = r_input_exposure.read(uint2(int2(0)), 0);
    float _4057 = _4056.x;
    float3 _4039 = r_rcas_input.read(uint2((_3605 + int2(1, 0))), 0).xyz * ((_4057 == 0.0) ? 1.0 : _4057);
    float _4041 = _4039.x;
    float _4043 = _4039.y;
    float _4045 = _4039.z;
    float4 _4089 = r_input_exposure.read(uint2(int2(0)), 0);
    float _4090 = _4089.x;
    float3 _4072 = r_rcas_input.read(uint2((_3605 + int2(0, 1))), 0).xyz * ((_4090 == 0.0) ? 1.0 : _4090);
    float _4074 = _4072.x;
    float _4076 = _4072.y;
    float _4078 = _4072.z;
    float _3696 = (_3946 * 0.5) + ((_3942 * 0.5) + _3944);
    float _3703 = (_3979 * 0.5) + ((_3975 * 0.5) + _3977);
    float _3710 = (_4012 * 0.5) + ((_4008 * 0.5) + _4010);
    float _3717 = (_4045 * 0.5) + ((_4041 * 0.5) + _4043);
    float _3724 = (_4078 * 0.5) + ((_4074 * 0.5) + _4076);
    float _3754 = fast::max(fast::max(_3696, fast::max(_3703, _3710)), fast::max(_3717, _3724)) - fast::min(fast::min(_3696, fast::min(_3703, _3710)), fast::min(_3717, _3724));
    float _4152 = as_type<float>(2129764351u - as_type<uint>(_3754));
    float _4168 = fast::min(fast::min(_3942, fast::min(_3975, _4041)), _4074);
    float _4180 = fast::min(fast::min(_3944, fast::min(_3977, _4043)), _4076);
    float _4192 = fast::min(fast::min(_3946, fast::min(_3979, _4045)), _4078);
    float _3784 = fast::max(fast::max(_3942, fast::max(_3975, _4041)), _4074);
    float _3790 = fast::max(fast::max(_3944, fast::max(_3977, _4043)), _4076);
    float _3796 = fast::max(fast::max(_3946, fast::max(_3979, _4045)), _4078);
    float _3869 = (fast::max(-0.1875, fast::min(fast::max(fast::max(-(_4168 * (0.25 / _3784)), (1.0 - _3784) * (1.0 / ((4.0 * _4168) + (-4.0)))), fast::max(fast::max(-(_4180 * (0.25 / _3790)), (1.0 - _3790) * (1.0 / ((4.0 * _4180) + (-4.0)))), fast::max(-(_4192 * (0.25 / _3796)), (1.0 - _3796) * (1.0 / ((4.0 * _4192) + (-4.0)))))), 0.0)) * _1715) * (((-0.5) * fast::clamp(abs((0.25 * (((_3696 + _3703) + _3717) + _3724)) - _3710) * (_4152 * (((-_4152) * _3754) + 2.0)), 0.0, 1.0)) + 1.0);
    float _3872 = (4.0 * _3869) + 1.0;
    float _4277 = as_type<float>(2129764351u - as_type<uint>(_3872));
    float _4269 = _4277 * (((-_4277) * _3872) + 2.0);
    float4 _4282 = r_input_exposure.read(uint2(int2(0)), 0);
    float _4283 = _4282.x;
    rw_upscaled_output.write(float4(float3(((_3869 * (((_3942 + _3975) + _4074) + _4041)) + _4008) * _4269, ((_3869 * (((_3944 + _3977) + _4076) + _4043)) + _4010) * _4269, ((_3869 * (((_3946 + _3979) + _4078) + _4045)) + _4012) * _4269) / float3((_4283 == 0.0) ? 1.0 : _4283), 1.0), uint2(_3605));
}

)FZMSL",
            64, 1, 1, srv, uav, cb, 2, 1, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_spd_mips", 0, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_shading_change", 1, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 2, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wmissing-prototypes"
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

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(2)]], texture2d<float> r_spd_mips [[texture(0)]], texture2d<float, access::write> rw_shading_change [[texture(1)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _310 = int2(gl_GlobalInvocationID.xy);
    float2 _393 = float2(cbFSR3Upscaler.iRenderSize);
    int2 _395 = int2(_393 * 0.5);
    if (all(gl_GlobalInvocationID.xy < uint2(_395)))
    {
        float2 _352 = float2(_395);
        float2 _513 = fast::max(float2(0.5), fast::min((((float2(_310) + float2(0.5)) / _352) + (cbFSR3Upscaler.fJitter / _393)) * _352, _352 - float2(0.5))) / float2(int2(r_spd_mips.get_width(), r_spd_mips.get_height()));
        spvUnsafeArray<float, 3> _550;
        for (int _560 = 0; _560 < 3; )
        {
            float4 _533 = r_spd_mips.sample(s_LinearClamp, _513, level(float(uint(_560))));
            _550[_560] = abs(_533.x * _533.y);
            _560++;
            continue;
        }
        spvUnsafeArray<float, 3> _554 = _550;
        float _562;
        _562 = 0.0;
        float _564;
        for (int _561 = 0; _561 < 3; _562 = _564, _561++)
        {
            if (_554[_561] > 0.0)
            {
                _564 = fast::max(_562, _554[_561]);
            }
            else
            {
                _564 = _562;
            }
        }
        rw_shading_change.write(float4(fast::clamp(_562, 0.0, 1.0), 0.0, 0.0, 0.0), uint2(_310));
    }
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 1, 1, 1
        };
        return &shader;
    }
    case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_current_luma", 0, false},
            {L"r_previous_luma", 1, false},
            {L"r_dilated_motion_vectors", 2, false},
            {L"r_input_exposure", 3, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_spd_global_atomic", 4, true},
            {L"rw_spd_mip0", 5, false},
            {L"rw_spd_mip1", 6, false},
            {L"rw_spd_mip2", 7, false},
            {L"rw_spd_mip3", 8, false},
            {L"rw_spd_mip4", 9, false},
            {L"rw_spd_mip5", 10, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFSR3Upscaler", 11, true},
            {L"cbSPD", 12, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>
#include <metal_atomic>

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

template<typename T>
inline T spvQuadSwap(T value, uint dir)
{
    return quad_shuffle_xor(value, dir + 1);
}

template<>
inline bool spvQuadSwap(bool value, uint dir)
{
    return !!quad_shuffle_xor((ushort)value, dir + 1);
}

template<uint N>
inline vec<bool, N> spvQuadSwap(vec<bool, N> value, uint dir)
{
    return (vec<bool, N>)quad_shuffle_xor((vec<ushort, N>)value, dir + 1);
}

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

struct cbSPD_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
    uint2 renderSize;
};

struct rw_spd_global_atomic
{
    uint spdCounterValue;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

constant spvUnsafeArray<int2, 5> _1002 = spvUnsafeArray<int2, 5>({ int2(0), int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) });

kernel void main0(volatile device rw_spd_global_atomic& _620 [[buffer(4)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(11)]], constant cbSPD_t& cbSPD [[buffer(12)]], texture2d<float> r_current_luma [[texture(0)]], texture2d<float> r_previous_luma [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_input_exposure [[texture(3)]], texture2d<float, access::write> rw_spd_mip0 [[texture(5)]], texture2d<float, access::write> rw_spd_mip1 [[texture(6)]], texture2d<float, access::write> rw_spd_mip2 [[texture(7)]], texture2d<float, access::write> rw_spd_mip3 [[texture(8)]], texture2d<float, access::write> rw_spd_mip4 [[texture(9)]], texture2d<float, access::read_write> rw_spd_mip5 [[texture(10)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _2397 = gl_WorkGroupID.xy + cbSPD.workGroupOffset;
    do
    {
        uint _2638;
        uint _2641;
        uint _2439 = gl_LocalInvocationIndex % 64u;
        uint _2447 = insert_bits(extract_bits(_2439, uint(2), uint(3)), _2439, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _2453 = insert_bits(extract_bits(_2439, uint(3), uint(3)), extract_bits(_2439, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2636 = int2(_2397 * uint2(64u));
            _2638 = _2447 * 2u;
            int _2639 = int(_2638);
            _2641 = _2453 * 2u;
            int _2642 = int(_2641);
            int2 _2644 = _2636 + int2(_2639, _2642);
            int2 _2648 = int2(_2397 * uint2(32u));
            int _2650 = int(_2447);
            int _2652 = int(_2453);
            uint2 _2656 = uint2(_2644);
            int2 _2971 = int2(float2(_2644));
            int _3020 = cbFSR3Upscaler.iRenderSize.x - 1;
            int _3028 = cbFSR3Upscaler.iRenderSize.y - 1;
            int2 _30745 = int2(max(0, min(_2971.x, _3020)), max(0, min(_2971.y, _3028)));
            float2 _2981 = float2(cbFSR3Upscaler.iRenderSize);
            float2 _2982 = (float2(_30745) + float2(0.5)) / _2981;
            float2 _3111 = cbFSR3Upscaler.fJitter / _2981;
            int2 _3118 = int2(floor((_2982 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27923;
            for (int _29503 = 0; _29503 < 5; )
            {
                int2 _3182 = _3118 + _1002[_29503];
                float4 _3230 = r_input_exposure.read(uint2(int2(0)), 0);
                float _3231 = _3230.x;
                _27923[_29503] = r_current_luma.read(uint2(int2(max(0, min(_3182.x, _3020)), max(0, min(_3182.y, _3028)))), 0).x * ((_3231 == 0.0) ? 1.0 : _3231);
                _27923[_29503] = powr(_27923[_29503], 1.0);
                _27923[_29503] = fast::max(_27923[_29503], 6.099999882280826568603515625e-05);
                _29503++;
                continue;
            }
            float2 _3268 = float2(cbFSR3Upscaler.iPreviousFrameRenderSize);
            float2 _3269 = cbFSR3Upscaler.fPreviousFrameJitter / _3268;
            float2 _3273 = (_2982 + _3269) + r_dilated_motion_vectors.read(uint2(_30745), 0).xy;
            float _3334 = _3273.x;
            bool _3335 = _3334 >= 0.0;
            bool _3341;
            if (_3335)
            {
                _3341 = _3334 <= 1.0;
            }
            else
            {
                _3341 = _3335;
            }
            bool _3353;
            if (_3341)
            {
                float _3344 = _3273.y;
                bool _3345 = _3344 >= 0.0;
                bool _3351;
                if (_3345)
                {
                    _3351 = _3344 <= 1.0;
                }
                else
                {
                    _3351 = _3345;
                }
                _3353 = _3351;
            }
            else
            {
                _3353 = _3341;
            }
            spvUnsafeArray<float, 5> _28645;
            if (_3353)
            {
                int2 _3285 = int2(floor(_3273 * _3268));
                for (int _29504 = 0; _29504 < 5; )
                {
                    int2 _3375 = _3285 + _1002[_29504];
                    float4 _3427 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _3428 = _3427.x;
                    _28645[_29504] = (r_previous_luma.read(uint2(int2(max(0, min(_3375.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_3375.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_3428 == 0.0) ? 1.0 : _3428);
                    _28645[_29504] = powr(_28645[_29504], 1.0);
                    _28645[_29504] = fast::max(_28645[_29504], 6.099999882280826568603515625e-05);
                    _29504++;
                    continue;
                }
            }
            float _29508;
            if (_3353)
            {
                float _3707 = fast::min(_27923[0], _27923[3]);
                float _3712 = fast::max(_27923[0], _27923[3]);
                float _3717 = fast::min(_27923[1], _27923[4]);
                float _3722 = fast::max(_27923[1], _27923[4]);
                float _3727 = fast::min(_3707, _27923[2]);
                float _3732 = fast::max(_3707, _27923[2]);
                float _3737 = fast::min(_3717, _3712);
                float _3742 = fast::max(_3717, _3712);
                float _3752 = fast::max(_3727, _3737);
                float _3757 = fast::min(_3732, _3722);
                float _3762 = fast::max(_3732, _3722);
                float _3772 = fast::max(_3752, _3757);
                float _3777 = fast::min(_3742, _3762);
                spvUnsafeArray<float, 5> _28628 = spvUnsafeArray<float, 5>({ fast::min(_3727, _3737), fast::min(_3752, _3757), fast::min(_3772, _3777), fast::max(_3772, _3777), fast::max(_3742, _3762) });
                spvUnsafeArray<float, 5> _27935 = _28628;
                float _3960 = fast::min(_28645[0], _28645[3]);
                float _3965 = fast::max(_28645[0], _28645[3]);
                float _3970 = fast::min(_28645[1], _28645[4]);
                float _3975 = fast::max(_28645[1], _28645[4]);
                float _3980 = fast::min(_3960, _28645[2]);
                float _3985 = fast::max(_3960, _28645[2]);
                float _3990 = fast::min(_3970, _3965);
                float _3995 = fast::max(_3970, _3965);
                float _4005 = fast::max(_3980, _3990);
                float _4010 = fast::min(_3985, _3975);
                float _4015 = fast::max(_3985, _3975);
                float _4025 = fast::max(_4005, _4010);
                float _4030 = fast::min(_3995, _4015);
                spvUnsafeArray<float, 5> _28644 = spvUnsafeArray<float, 5>({ fast::min(_3980, _3990), fast::min(_4005, _4010), fast::min(_4025, _4030), fast::max(_4025, _4030), fast::max(_3995, _4015) });
                spvUnsafeArray<float, 5> _27942 = _28644;
                float _29507;
                if (fast::min(_27935[4], _27942[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29506;
                    _29506 = 65503.0;
                    float _30491;
                    int _30729;
                    int _30730;
                    for (int _29505 = 0, _30479 = 0, _30480 = 0; (_29505 < 5) && (_29506 < 65504.0); _30480 = _30730, _30479 = _30729, _29506 = _30491, _29505++)
                    {
                        float _3484 = _27935[_30479] - _27942[_30480];
                        if (abs(_3484) > 6.099999882280826568603515625e-05)
                        {
                            float _4073 = fast::max(_27935[_30479], _27942[_30480]);
                            float _30481;
                            if (_4073 != 0.0)
                            {
                                _30481 = fast::min(_27935[_30479], _27942[_30480]) / _4073;
                            }
                            else
                            {
                                _30481 = 0.0;
                            }
                            float _3499 = sign(_3484) * (1.0 - _30481);
                            int _3517 = _30479 + int(_27935[_30479] < _27942[_30480]);
                            _30730 = _30480 + int(_27935[_3517] >= _27942[_30480]);
                            _30729 = _3517;
                            _30491 = (abs(_3499) < abs(_29506)) ? _3499 : _29506;
                        }
                        else
                        {
                            _30730 = _30480;
                            _30729 = _30479;
                            _30491 = 65504.0;
                        }
                    }
                    _29507 = _29506;
                }
                else
                {
                    _29507 = 65503.0;
                }
                _29508 = _29507 * float(_29507 < 65503.0);
            }
            else
            {
                _29508 = 0.0;
            }
            float4 _28944 = float4(0.0);
            _28944.x = _29508;
            float _29515;
            if (_29508 != 0.0)
            {
                _29515 = sign(_29508);
            }
            else
            {
                _29515 = 0.0;
            }
            _28944.y = _29515;
            _28944.z = 1.0;
            int2 _4095 = int2(float2(int2(_2656 + uint2(0u, 1u))));
            int2 _30746 = int2(max(0, min(_4095.x, _3020)), max(0, min(_4095.y, _3028)));
            float2 _4106 = (float2(_30746) + float2(0.5)) / _2981;
            int2 _4242 = int2(floor((_4106 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27771;
            for (int _29517 = 0; _29517 < 5; )
            {
                int2 _4306 = _4242 + _1002[_29517];
                float4 _4354 = r_input_exposure.read(uint2(int2(0)), 0);
                float _4355 = _4354.x;
                _27771[_29517] = r_current_luma.read(uint2(int2(max(0, min(_4306.x, _3020)), max(0, min(_4306.y, _3028)))), 0).x * ((_4355 == 0.0) ? 1.0 : _4355);
                _27771[_29517] = powr(_27771[_29517], 1.0);
                _27771[_29517] = fast::max(_27771[_29517], 6.099999882280826568603515625e-05);
                _29517++;
                continue;
            }
            float2 _4397 = (_4106 + _3269) + r_dilated_motion_vectors.read(uint2(_30746), 0).xy;
            float _4458 = _4397.x;
            bool _4459 = _4458 >= 0.0;
            bool _4465;
            if (_4459)
            {
                _4465 = _4458 <= 1.0;
            }
            else
            {
                _4465 = _4459;
            }
            bool _4477;
            if (_4465)
            {
                float _4468 = _4397.y;
                bool _4469 = _4468 >= 0.0;
                bool _4475;
                if (_4469)
                {
                    _4475 = _4468 <= 1.0;
                }
                else
                {
                    _4475 = _4469;
                }
                _4477 = _4475;
            }
            else
            {
                _4477 = _4465;
            }
            spvUnsafeArray<float, 5> _28601;
            if (_4477)
            {
                int2 _4409 = int2(floor(_4397 * _3268));
                for (int _29518 = 0; _29518 < 5; )
                {
                    int2 _4499 = _4409 + _1002[_29518];
                    float4 _4551 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _4552 = _4551.x;
                    _28601[_29518] = (r_previous_luma.read(uint2(int2(max(0, min(_4499.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_4499.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_4552 == 0.0) ? 1.0 : _4552);
                    _28601[_29518] = powr(_28601[_29518], 1.0);
                    _28601[_29518] = fast::max(_28601[_29518], 6.099999882280826568603515625e-05);
                    _29518++;
                    continue;
                }
            }
            float _29522;
            if (_4477)
            {
                float _4831 = fast::min(_27771[0], _27771[3]);
                float _4836 = fast::max(_27771[0], _27771[3]);
                float _4841 = fast::min(_27771[1], _27771[4]);
                float _4846 = fast::max(_27771[1], _27771[4]);
                float _4851 = fast::min(_4831, _27771[2]);
                float _4856 = fast::max(_4831, _27771[2]);
                float _4861 = fast::min(_4841, _4836);
                float _4866 = fast::max(_4841, _4836);
                float _4876 = fast::max(_4851, _4861);
                float _4881 = fast::min(_4856, _4846);
                float _4886 = fast::max(_4856, _4846);
                float _4896 = fast::max(_4876, _4881);
                float _4901 = fast::min(_4866, _4886);
                spvUnsafeArray<float, 5> _28584 = spvUnsafeArray<float, 5>({ fast::min(_4851, _4861), fast::min(_4876, _4881), fast::min(_4896, _4901), fast::max(_4896, _4901), fast::max(_4866, _4886) });
                spvUnsafeArray<float, 5> _27783 = _28584;
                float _5084 = fast::min(_28601[0], _28601[3]);
                float _5089 = fast::max(_28601[0], _28601[3]);
                float _5094 = fast::min(_28601[1], _28601[4]);
                float _5099 = fast::max(_28601[1], _28601[4]);
                float _5104 = fast::min(_5084, _28601[2]);
                float _5109 = fast::max(_5084, _28601[2]);
                float _5114 = fast::min(_5094, _5089);
                float _5119 = fast::max(_5094, _5089);
                float _5129 = fast::max(_5104, _5114);
                float _5134 = fast::min(_5109, _5099);
                float _5139 = fast::max(_5109, _5099);
                float _5149 = fast::max(_5129, _5134);
                float _5154 = fast::min(_5119, _5139);
                spvUnsafeArray<float, 5> _28600 = spvUnsafeArray<float, 5>({ fast::min(_5104, _5114), fast::min(_5129, _5134), fast::min(_5149, _5154), fast::max(_5149, _5154), fast::max(_5119, _5139) });
                spvUnsafeArray<float, 5> _27790 = _28600;
                float _29521;
                if (fast::min(_27783[4], _27790[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29520;
                    _29520 = 65503.0;
                    float _30494;
                    int _30727;
                    int _30728;
                    for (int _29519 = 0, _30467 = 0, _30468 = 0; (_29519 < 5) && (_29520 < 65504.0); _30468 = _30728, _30467 = _30727, _29520 = _30494, _29519++)
                    {
                        float _4608 = _27783[_30467] - _27790[_30468];
                        if (abs(_4608) > 6.099999882280826568603515625e-05)
                        {
                            float _5197 = fast::max(_27783[_30467], _27790[_30468]);
                            float _30469;
                            if (_5197 != 0.0)
                            {
                                _30469 = fast::min(_27783[_30467], _27790[_30468]) / _5197;
                            }
                            else
                            {
                                _30469 = 0.0;
                            }
                            float _4623 = sign(_4608) * (1.0 - _30469);
                            int _4641 = _30467 + int(_27783[_30467] < _27790[_30468]);
                            _30728 = _30468 + int(_27783[_4641] >= _27790[_30468]);
                            _30727 = _4641;
                            _30494 = (abs(_4623) < abs(_29520)) ? _4623 : _29520;
                        }
                        else
                        {
                            _30728 = _30468;
                            _30727 = _30467;
                            _30494 = 65504.0;
                        }
                    }
                    _29521 = _29520;
                }
                else
                {
                    _29521 = 65503.0;
                }
                _29522 = _29521 * float(_29521 < 65503.0);
            }
            else
            {
                _29522 = 0.0;
            }
            float4 _28978 = float4(0.0);
            _28978.x = _29522;
            float _29529;
            if (_29522 != 0.0)
            {
                _29529 = sign(_29522);
            }
            else
            {
                _29529 = 0.0;
            }
            _28978.y = _29529;
            _28978.z = 1.0;
            int2 _5219 = int2(float2(int2(_2656 + uint2(1u, 0u))));
            int2 _30747 = int2(max(0, min(_5219.x, _3020)), max(0, min(_5219.y, _3028)));
            float2 _5230 = (float2(_30747) + float2(0.5)) / _2981;
            int2 _5366 = int2(floor((_5230 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27619;
            for (int _29531 = 0; _29531 < 5; )
            {
                int2 _5430 = _5366 + _1002[_29531];
                float4 _5478 = r_input_exposure.read(uint2(int2(0)), 0);
                float _5479 = _5478.x;
                _27619[_29531] = r_current_luma.read(uint2(int2(max(0, min(_5430.x, _3020)), max(0, min(_5430.y, _3028)))), 0).x * ((_5479 == 0.0) ? 1.0 : _5479);
                _27619[_29531] = powr(_27619[_29531], 1.0);
                _27619[_29531] = fast::max(_27619[_29531], 6.099999882280826568603515625e-05);
                _29531++;
                continue;
            }
            float2 _5521 = (_5230 + _3269) + r_dilated_motion_vectors.read(uint2(_30747), 0).xy;
            float _5582 = _5521.x;
            bool _5583 = _5582 >= 0.0;
            bool _5589;
            if (_5583)
            {
                _5589 = _5582 <= 1.0;
            }
            else
            {
                _5589 = _5583;
            }
            bool _5601;
            if (_5589)
            {
                float _5592 = _5521.y;
                bool _5593 = _5592 >= 0.0;
                bool _5599;
                if (_5593)
                {
                    _5599 = _5592 <= 1.0;
                }
                else
                {
                    _5599 = _5593;
                }
                _5601 = _5599;
            }
            else
            {
                _5601 = _5589;
            }
            spvUnsafeArray<float, 5> _28557;
            if (_5601)
            {
                int2 _5533 = int2(floor(_5521 * _3268));
                for (int _29532 = 0; _29532 < 5; )
                {
                    int2 _5623 = _5533 + _1002[_29532];
                    float4 _5675 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _5676 = _5675.x;
                    _28557[_29532] = (r_previous_luma.read(uint2(int2(max(0, min(_5623.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_5623.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_5676 == 0.0) ? 1.0 : _5676);
                    _28557[_29532] = powr(_28557[_29532], 1.0);
                    _28557[_29532] = fast::max(_28557[_29532], 6.099999882280826568603515625e-05);
                    _29532++;
                    continue;
                }
            }
            float _29536;
            if (_5601)
            {
                float _5955 = fast::min(_27619[0], _27619[3]);
                float _5960 = fast::max(_27619[0], _27619[3]);
                float _5965 = fast::min(_27619[1], _27619[4]);
                float _5970 = fast::max(_27619[1], _27619[4]);
                float _5975 = fast::min(_5955, _27619[2]);
                float _5980 = fast::max(_5955, _27619[2]);
                float _5985 = fast::min(_5965, _5960);
                float _5990 = fast::max(_5965, _5960);
                float _6000 = fast::max(_5975, _5985);
                float _6005 = fast::min(_5980, _5970);
                float _6010 = fast::max(_5980, _5970);
                float _6020 = fast::max(_6000, _6005);
                float _6025 = fast::min(_5990, _6010);
                spvUnsafeArray<float, 5> _28540 = spvUnsafeArray<float, 5>({ fast::min(_5975, _5985), fast::min(_6000, _6005), fast::min(_6020, _6025), fast::max(_6020, _6025), fast::max(_5990, _6010) });
                spvUnsafeArray<float, 5> _27631 = _28540;
                float _6208 = fast::min(_28557[0], _28557[3]);
                float _6213 = fast::max(_28557[0], _28557[3]);
                float _6218 = fast::min(_28557[1], _28557[4]);
                float _6223 = fast::max(_28557[1], _28557[4]);
                float _6228 = fast::min(_6208, _28557[2]);
                float _6233 = fast::max(_6208, _28557[2]);
                float _6238 = fast::min(_6218, _6213);
                float _6243 = fast::max(_6218, _6213);
                float _6253 = fast::max(_6228, _6238);
                float _6258 = fast::min(_6233, _6223);
                float _6263 = fast::max(_6233, _6223);
                float _6273 = fast::max(_6253, _6258);
                float _6278 = fast::min(_6243, _6263);
                spvUnsafeArray<float, 5> _28556 = spvUnsafeArray<float, 5>({ fast::min(_6228, _6238), fast::min(_6253, _6258), fast::min(_6273, _6278), fast::max(_6273, _6278), fast::max(_6243, _6263) });
                spvUnsafeArray<float, 5> _27638 = _28556;
                float _29535;
                if (fast::min(_27631[4], _27638[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29534;
                    _29534 = 65503.0;
                    float _30497;
                    int _30725;
                    int _30726;
                    for (int _29533 = 0, _30455 = 0, _30456 = 0; (_29533 < 5) && (_29534 < 65504.0); _30456 = _30726, _30455 = _30725, _29534 = _30497, _29533++)
                    {
                        float _5732 = _27631[_30455] - _27638[_30456];
                        if (abs(_5732) > 6.099999882280826568603515625e-05)
                        {
                            float _6321 = fast::max(_27631[_30455], _27638[_30456]);
                            float _30457;
                            if (_6321 != 0.0)
                            {
                                _30457 = fast::min(_27631[_30455], _27638[_30456]) / _6321;
                            }
                            else
                            {
                                _30457 = 0.0;
                            }
                            float _5747 = sign(_5732) * (1.0 - _30457);
                            int _5765 = _30455 + int(_27631[_30455] < _27638[_30456]);
                            _30726 = _30456 + int(_27631[_5765] >= _27638[_30456]);
                            _30725 = _5765;
                            _30497 = (abs(_5747) < abs(_29534)) ? _5747 : _29534;
                        }
                        else
                        {
                            _30726 = _30456;
                            _30725 = _30455;
                            _30497 = 65504.0;
                        }
                    }
                    _29535 = _29534;
                }
                else
                {
                    _29535 = 65503.0;
                }
                _29536 = _29535 * float(_29535 < 65503.0);
            }
            else
            {
                _29536 = 0.0;
            }
            float4 _29012 = float4(0.0);
            _29012.x = _29536;
            float _29543;
            if (_29536 != 0.0)
            {
                _29543 = sign(_29536);
            }
            else
            {
                _29543 = 0.0;
            }
            _29012.y = _29543;
            _29012.z = 1.0;
            int2 _6343 = int2(float2(int2(_2656 + uint2(1u))));
            int2 _30748 = int2(max(0, min(_6343.x, _3020)), max(0, min(_6343.y, _3028)));
            float2 _6354 = (float2(_30748) + float2(0.5)) / _2981;
            int2 _6490 = int2(floor((_6354 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27467;
            for (int _29545 = 0; _29545 < 5; )
            {
                int2 _6554 = _6490 + _1002[_29545];
                float4 _6602 = r_input_exposure.read(uint2(int2(0)), 0);
                float _6603 = _6602.x;
                _27467[_29545] = r_current_luma.read(uint2(int2(max(0, min(_6554.x, _3020)), max(0, min(_6554.y, _3028)))), 0).x * ((_6603 == 0.0) ? 1.0 : _6603);
                _27467[_29545] = powr(_27467[_29545], 1.0);
                _27467[_29545] = fast::max(_27467[_29545], 6.099999882280826568603515625e-05);
                _29545++;
                continue;
            }
            float2 _6645 = (_6354 + _3269) + r_dilated_motion_vectors.read(uint2(_30748), 0).xy;
            float _6706 = _6645.x;
            bool _6707 = _6706 >= 0.0;
            bool _6713;
            if (_6707)
            {
                _6713 = _6706 <= 1.0;
            }
            else
            {
                _6713 = _6707;
            }
            bool _6725;
            if (_6713)
            {
                float _6716 = _6645.y;
                bool _6717 = _6716 >= 0.0;
                bool _6723;
                if (_6717)
                {
                    _6723 = _6716 <= 1.0;
                }
                else
                {
                    _6723 = _6717;
                }
                _6725 = _6723;
            }
            else
            {
                _6725 = _6713;
            }
            spvUnsafeArray<float, 5> _28513;
            if (_6725)
            {
                int2 _6657 = int2(floor(_6645 * _3268));
                for (int _29546 = 0; _29546 < 5; )
                {
                    int2 _6747 = _6657 + _1002[_29546];
                    float4 _6799 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _6800 = _6799.x;
                    _28513[_29546] = (r_previous_luma.read(uint2(int2(max(0, min(_6747.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_6747.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_6800 == 0.0) ? 1.0 : _6800);
                    _28513[_29546] = powr(_28513[_29546], 1.0);
                    _28513[_29546] = fast::max(_28513[_29546], 6.099999882280826568603515625e-05);
                    _29546++;
                    continue;
                }
            }
            float _29550;
            if (_6725)
            {
                float _7079 = fast::min(_27467[0], _27467[3]);
                float _7084 = fast::max(_27467[0], _27467[3]);
                float _7089 = fast::min(_27467[1], _27467[4]);
                float _7094 = fast::max(_27467[1], _27467[4]);
                float _7099 = fast::min(_7079, _27467[2]);
                float _7104 = fast::max(_7079, _27467[2]);
                float _7109 = fast::min(_7089, _7084);
                float _7114 = fast::max(_7089, _7084);
                float _7124 = fast::max(_7099, _7109);
                float _7129 = fast::min(_7104, _7094);
                float _7134 = fast::max(_7104, _7094);
                float _7144 = fast::max(_7124, _7129);
                float _7149 = fast::min(_7114, _7134);
                spvUnsafeArray<float, 5> _28496 = spvUnsafeArray<float, 5>({ fast::min(_7099, _7109), fast::min(_7124, _7129), fast::min(_7144, _7149), fast::max(_7144, _7149), fast::max(_7114, _7134) });
                spvUnsafeArray<float, 5> _27479 = _28496;
                float _7332 = fast::min(_28513[0], _28513[3]);
                float _7337 = fast::max(_28513[0], _28513[3]);
                float _7342 = fast::min(_28513[1], _28513[4]);
                float _7347 = fast::max(_28513[1], _28513[4]);
                float _7352 = fast::min(_7332, _28513[2]);
                float _7357 = fast::max(_7332, _28513[2]);
                float _7362 = fast::min(_7342, _7337);
                float _7367 = fast::max(_7342, _7337);
                float _7377 = fast::max(_7352, _7362);
                float _7382 = fast::min(_7357, _7347);
                float _7387 = fast::max(_7357, _7347);
                float _7397 = fast::max(_7377, _7382);
                float _7402 = fast::min(_7367, _7387);
                spvUnsafeArray<float, 5> _28512 = spvUnsafeArray<float, 5>({ fast::min(_7352, _7362), fast::min(_7377, _7382), fast::min(_7397, _7402), fast::max(_7397, _7402), fast::max(_7367, _7387) });
                spvUnsafeArray<float, 5> _27486 = _28512;
                float _29549;
                if (fast::min(_27479[4], _27486[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29548;
                    _29548 = 65503.0;
                    float _30500;
                    int _30723;
                    int _30724;
                    for (int _29547 = 0, _30443 = 0, _30444 = 0; (_29547 < 5) && (_29548 < 65504.0); _30444 = _30724, _30443 = _30723, _29548 = _30500, _29547++)
                    {
                        float _6856 = _27479[_30443] - _27486[_30444];
                        if (abs(_6856) > 6.099999882280826568603515625e-05)
                        {
                            float _7445 = fast::max(_27479[_30443], _27486[_30444]);
                            float _30445;
                            if (_7445 != 0.0)
                            {
                                _30445 = fast::min(_27479[_30443], _27486[_30444]) / _7445;
                            }
                            else
                            {
                                _30445 = 0.0;
                            }
                            float _6871 = sign(_6856) * (1.0 - _30445);
                            int _6889 = _30443 + int(_27479[_30443] < _27486[_30444]);
                            _30724 = _30444 + int(_27479[_6889] >= _27486[_30444]);
                            _30723 = _6889;
                            _30500 = (abs(_6871) < abs(_29548)) ? _6871 : _29548;
                        }
                        else
                        {
                            _30724 = _30444;
                            _30723 = _30443;
                            _30500 = 65504.0;
                        }
                    }
                    _29549 = _29548;
                }
                else
                {
                    _29549 = 65503.0;
                }
                _29550 = _29549 * float(_29549 < 65503.0);
            }
            else
            {
                _29550 = 0.0;
            }
            float4 _29046 = float4(0.0);
            _29046.x = _29550;
            float _29557;
            if (_29550 != 0.0)
            {
                _29557 = sign(_29550);
            }
            else
            {
                _29557 = 0.0;
            }
            _29046.y = _29557;
            _29046.z = 1.0;
            float4 _7460 = (((_28944 + _28978) + _29012) + _29046) * 0.25;
            rw_spd_mip0.write(float4(_7460.xy, 0.0, 0.0), uint2((_2648 + int2(_2650, _2652))));
            int _2672 = int(_2638 + 32u);
            int2 _2677 = _2636 + int2(_2672, _2642);
            int _2684 = int(_2447 + 16u);
            uint2 _2690 = uint2(_2677);
            int2 _7611 = int2(float2(_2677));
            int2 _30749 = int2(max(0, min(_7611.x, _3020)), max(0, min(_7611.y, _3028)));
            float2 _7622 = (float2(_30749) + float2(0.5)) / _2981;
            int2 _7758 = int2(floor((_7622 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27315;
            for (int _29599 = 0; _29599 < 5; )
            {
                int2 _7822 = _7758 + _1002[_29599];
                float4 _7870 = r_input_exposure.read(uint2(int2(0)), 0);
                float _7871 = _7870.x;
                _27315[_29599] = r_current_luma.read(uint2(int2(max(0, min(_7822.x, _3020)), max(0, min(_7822.y, _3028)))), 0).x * ((_7871 == 0.0) ? 1.0 : _7871);
                _27315[_29599] = powr(_27315[_29599], 1.0);
                _27315[_29599] = fast::max(_27315[_29599], 6.099999882280826568603515625e-05);
                _29599++;
                continue;
            }
            float2 _7913 = (_7622 + _3269) + r_dilated_motion_vectors.read(uint2(_30749), 0).xy;
            float _7974 = _7913.x;
            bool _7975 = _7974 >= 0.0;
            bool _7981;
            if (_7975)
            {
                _7981 = _7974 <= 1.0;
            }
            else
            {
                _7981 = _7975;
            }
            bool _7993;
            if (_7981)
            {
                float _7984 = _7913.y;
                bool _7985 = _7984 >= 0.0;
                bool _7991;
                if (_7985)
                {
                    _7991 = _7984 <= 1.0;
                }
                else
                {
                    _7991 = _7985;
                }
                _7993 = _7991;
            }
            else
            {
                _7993 = _7981;
            }
            spvUnsafeArray<float, 5> _28469;
            if (_7993)
            {
                int2 _7925 = int2(floor(_7913 * _3268));
                for (int _29600 = 0; _29600 < 5; )
                {
                    int2 _8015 = _7925 + _1002[_29600];
                    float4 _8067 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _8068 = _8067.x;
                    _28469[_29600] = (r_previous_luma.read(uint2(int2(max(0, min(_8015.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_8015.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_8068 == 0.0) ? 1.0 : _8068);
                    _28469[_29600] = powr(_28469[_29600], 1.0);
                    _28469[_29600] = fast::max(_28469[_29600], 6.099999882280826568603515625e-05);
                    _29600++;
                    continue;
                }
            }
            float _29604;
            if (_7993)
            {
                float _8347 = fast::min(_27315[0], _27315[3]);
                float _8352 = fast::max(_27315[0], _27315[3]);
                float _8357 = fast::min(_27315[1], _27315[4]);
                float _8362 = fast::max(_27315[1], _27315[4]);
                float _8367 = fast::min(_8347, _27315[2]);
                float _8372 = fast::max(_8347, _27315[2]);
                float _8377 = fast::min(_8357, _8352);
                float _8382 = fast::max(_8357, _8352);
                float _8392 = fast::max(_8367, _8377);
                float _8397 = fast::min(_8372, _8362);
                float _8402 = fast::max(_8372, _8362);
                float _8412 = fast::max(_8392, _8397);
                float _8417 = fast::min(_8382, _8402);
                spvUnsafeArray<float, 5> _28452 = spvUnsafeArray<float, 5>({ fast::min(_8367, _8377), fast::min(_8392, _8397), fast::min(_8412, _8417), fast::max(_8412, _8417), fast::max(_8382, _8402) });
                spvUnsafeArray<float, 5> _27327 = _28452;
                float _8600 = fast::min(_28469[0], _28469[3]);
                float _8605 = fast::max(_28469[0], _28469[3]);
                float _8610 = fast::min(_28469[1], _28469[4]);
                float _8615 = fast::max(_28469[1], _28469[4]);
                float _8620 = fast::min(_8600, _28469[2]);
                float _8625 = fast::max(_8600, _28469[2]);
                float _8630 = fast::min(_8610, _8605);
                float _8635 = fast::max(_8610, _8605);
                float _8645 = fast::max(_8620, _8630);
                float _8650 = fast::min(_8625, _8615);
                float _8655 = fast::max(_8625, _8615);
                float _8665 = fast::max(_8645, _8650);
                float _8670 = fast::min(_8635, _8655);
                spvUnsafeArray<float, 5> _28468 = spvUnsafeArray<float, 5>({ fast::min(_8620, _8630), fast::min(_8645, _8650), fast::min(_8665, _8670), fast::max(_8665, _8670), fast::max(_8635, _8655) });
                spvUnsafeArray<float, 5> _27334 = _28468;
                float _29603;
                if (fast::min(_27327[4], _27334[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29602;
                    _29602 = 65503.0;
                    float _30519;
                    int _30721;
                    int _30722;
                    for (int _29601 = 0, _30431 = 0, _30432 = 0; (_29601 < 5) && (_29602 < 65504.0); _30432 = _30722, _30431 = _30721, _29602 = _30519, _29601++)
                    {
                        float _8124 = _27327[_30431] - _27334[_30432];
                        if (abs(_8124) > 6.099999882280826568603515625e-05)
                        {
                            float _8713 = fast::max(_27327[_30431], _27334[_30432]);
                            float _30433;
                            if (_8713 != 0.0)
                            {
                                _30433 = fast::min(_27327[_30431], _27334[_30432]) / _8713;
                            }
                            else
                            {
                                _30433 = 0.0;
                            }
                            float _8139 = sign(_8124) * (1.0 - _30433);
                            int _8157 = _30431 + int(_27327[_30431] < _27334[_30432]);
                            _30722 = _30432 + int(_27327[_8157] >= _27334[_30432]);
                            _30721 = _8157;
                            _30519 = (abs(_8139) < abs(_29602)) ? _8139 : _29602;
                        }
                        else
                        {
                            _30722 = _30432;
                            _30721 = _30431;
                            _30519 = 65504.0;
                        }
                    }
                    _29603 = _29602;
                }
                else
                {
                    _29603 = 65503.0;
                }
                _29604 = _29603 * float(_29603 < 65503.0);
            }
            else
            {
                _29604 = 0.0;
            }
            float4 _29080 = float4(0.0);
            _29080.x = _29604;
            float _29611;
            if (_29604 != 0.0)
            {
                _29611 = sign(_29604);
            }
            else
            {
                _29611 = 0.0;
            }
            _29080.y = _29611;
            _29080.z = 1.0;
            int2 _8735 = int2(float2(int2(_2690 + uint2(0u, 1u))));
            int2 _30750 = int2(max(0, min(_8735.x, _3020)), max(0, min(_8735.y, _3028)));
            float2 _8746 = (float2(_30750) + float2(0.5)) / _2981;
            int2 _8882 = int2(floor((_8746 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27163;
            for (int _29613 = 0; _29613 < 5; )
            {
                int2 _8946 = _8882 + _1002[_29613];
                float4 _8994 = r_input_exposure.read(uint2(int2(0)), 0);
                float _8995 = _8994.x;
                _27163[_29613] = r_current_luma.read(uint2(int2(max(0, min(_8946.x, _3020)), max(0, min(_8946.y, _3028)))), 0).x * ((_8995 == 0.0) ? 1.0 : _8995);
                _27163[_29613] = powr(_27163[_29613], 1.0);
                _27163[_29613] = fast::max(_27163[_29613], 6.099999882280826568603515625e-05);
                _29613++;
                continue;
            }
            float2 _9037 = (_8746 + _3269) + r_dilated_motion_vectors.read(uint2(_30750), 0).xy;
            float _9098 = _9037.x;
            bool _9099 = _9098 >= 0.0;
            bool _9105;
            if (_9099)
            {
                _9105 = _9098 <= 1.0;
            }
            else
            {
                _9105 = _9099;
            }
            bool _9117;
            if (_9105)
            {
                float _9108 = _9037.y;
                bool _9109 = _9108 >= 0.0;
                bool _9115;
                if (_9109)
                {
                    _9115 = _9108 <= 1.0;
                }
                else
                {
                    _9115 = _9109;
                }
                _9117 = _9115;
            }
            else
            {
                _9117 = _9105;
            }
            spvUnsafeArray<float, 5> _28425;
            if (_9117)
            {
                int2 _9049 = int2(floor(_9037 * _3268));
                for (int _29614 = 0; _29614 < 5; )
                {
                    int2 _9139 = _9049 + _1002[_29614];
                    float4 _9191 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _9192 = _9191.x;
                    _28425[_29614] = (r_previous_luma.read(uint2(int2(max(0, min(_9139.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_9139.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_9192 == 0.0) ? 1.0 : _9192);
                    _28425[_29614] = powr(_28425[_29614], 1.0);
                    _28425[_29614] = fast::max(_28425[_29614], 6.099999882280826568603515625e-05);
                    _29614++;
                    continue;
                }
            }
            float _29618;
            if (_9117)
            {
                float _9471 = fast::min(_27163[0], _27163[3]);
                float _9476 = fast::max(_27163[0], _27163[3]);
                float _9481 = fast::min(_27163[1], _27163[4]);
                float _9486 = fast::max(_27163[1], _27163[4]);
                float _9491 = fast::min(_9471, _27163[2]);
                float _9496 = fast::max(_9471, _27163[2]);
                float _9501 = fast::min(_9481, _9476);
                float _9506 = fast::max(_9481, _9476);
                float _9516 = fast::max(_9491, _9501);
                float _9521 = fast::min(_9496, _9486);
                float _9526 = fast::max(_9496, _9486);
                float _9536 = fast::max(_9516, _9521);
                float _9541 = fast::min(_9506, _9526);
                spvUnsafeArray<float, 5> _28408 = spvUnsafeArray<float, 5>({ fast::min(_9491, _9501), fast::min(_9516, _9521), fast::min(_9536, _9541), fast::max(_9536, _9541), fast::max(_9506, _9526) });
                spvUnsafeArray<float, 5> _27175 = _28408;
                float _9724 = fast::min(_28425[0], _28425[3]);
                float _9729 = fast::max(_28425[0], _28425[3]);
                float _9734 = fast::min(_28425[1], _28425[4]);
                float _9739 = fast::max(_28425[1], _28425[4]);
                float _9744 = fast::min(_9724, _28425[2]);
                float _9749 = fast::max(_9724, _28425[2]);
                float _9754 = fast::min(_9734, _9729);
                float _9759 = fast::max(_9734, _9729);
                float _9769 = fast::max(_9744, _9754);
                float _9774 = fast::min(_9749, _9739);
                float _9779 = fast::max(_9749, _9739);
                float _9789 = fast::max(_9769, _9774);
                float _9794 = fast::min(_9759, _9779);
                spvUnsafeArray<float, 5> _28424 = spvUnsafeArray<float, 5>({ fast::min(_9744, _9754), fast::min(_9769, _9774), fast::min(_9789, _9794), fast::max(_9789, _9794), fast::max(_9759, _9779) });
                spvUnsafeArray<float, 5> _27182 = _28424;
                float _29617;
                if (fast::min(_27175[4], _27182[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29616;
                    _29616 = 65503.0;
                    float _30522;
                    int _30719;
                    int _30720;
                    for (int _29615 = 0, _30419 = 0, _30420 = 0; (_29615 < 5) && (_29616 < 65504.0); _30420 = _30720, _30419 = _30719, _29616 = _30522, _29615++)
                    {
                        float _9248 = _27175[_30419] - _27182[_30420];
                        if (abs(_9248) > 6.099999882280826568603515625e-05)
                        {
                            float _9837 = fast::max(_27175[_30419], _27182[_30420]);
                            float _30421;
                            if (_9837 != 0.0)
                            {
                                _30421 = fast::min(_27175[_30419], _27182[_30420]) / _9837;
                            }
                            else
                            {
                                _30421 = 0.0;
                            }
                            float _9263 = sign(_9248) * (1.0 - _30421);
                            int _9281 = _30419 + int(_27175[_30419] < _27182[_30420]);
                            _30720 = _30420 + int(_27175[_9281] >= _27182[_30420]);
                            _30719 = _9281;
                            _30522 = (abs(_9263) < abs(_29616)) ? _9263 : _29616;
                        }
                        else
                        {
                            _30720 = _30420;
                            _30719 = _30419;
                            _30522 = 65504.0;
                        }
                    }
                    _29617 = _29616;
                }
                else
                {
                    _29617 = 65503.0;
                }
                _29618 = _29617 * float(_29617 < 65503.0);
            }
            else
            {
                _29618 = 0.0;
            }
            float4 _29114 = float4(0.0);
            _29114.x = _29618;
            float _29625;
            if (_29618 != 0.0)
            {
                _29625 = sign(_29618);
            }
            else
            {
                _29625 = 0.0;
            }
            _29114.y = _29625;
            _29114.z = 1.0;
            int2 _9859 = int2(float2(int2(_2690 + uint2(1u, 0u))));
            int2 _30751 = int2(max(0, min(_9859.x, _3020)), max(0, min(_9859.y, _3028)));
            float2 _9870 = (float2(_30751) + float2(0.5)) / _2981;
            int2 _10006 = int2(floor((_9870 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27011;
            for (int _29627 = 0; _29627 < 5; )
            {
                int2 _10070 = _10006 + _1002[_29627];
                float4 _10118 = r_input_exposure.read(uint2(int2(0)), 0);
                float _10119 = _10118.x;
                _27011[_29627] = r_current_luma.read(uint2(int2(max(0, min(_10070.x, _3020)), max(0, min(_10070.y, _3028)))), 0).x * ((_10119 == 0.0) ? 1.0 : _10119);
                _27011[_29627] = powr(_27011[_29627], 1.0);
                _27011[_29627] = fast::max(_27011[_29627], 6.099999882280826568603515625e-05);
                _29627++;
                continue;
            }
            float2 _10161 = (_9870 + _3269) + r_dilated_motion_vectors.read(uint2(_30751), 0).xy;
            float _10222 = _10161.x;
            bool _10223 = _10222 >= 0.0;
            bool _10229;
            if (_10223)
            {
                _10229 = _10222 <= 1.0;
            }
            else
            {
                _10229 = _10223;
            }
            bool _10241;
            if (_10229)
            {
                float _10232 = _10161.y;
                bool _10233 = _10232 >= 0.0;
                bool _10239;
                if (_10233)
                {
                    _10239 = _10232 <= 1.0;
                }
                else
                {
                    _10239 = _10233;
                }
                _10241 = _10239;
            }
            else
            {
                _10241 = _10229;
            }
            spvUnsafeArray<float, 5> _28381;
            if (_10241)
            {
                int2 _10173 = int2(floor(_10161 * _3268));
                for (int _29628 = 0; _29628 < 5; )
                {
                    int2 _10263 = _10173 + _1002[_29628];
                    float4 _10315 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _10316 = _10315.x;
                    _28381[_29628] = (r_previous_luma.read(uint2(int2(max(0, min(_10263.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_10263.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_10316 == 0.0) ? 1.0 : _10316);
                    _28381[_29628] = powr(_28381[_29628], 1.0);
                    _28381[_29628] = fast::max(_28381[_29628], 6.099999882280826568603515625e-05);
                    _29628++;
                    continue;
                }
            }
            float _29632;
            if (_10241)
            {
                float _10595 = fast::min(_27011[0], _27011[3]);
                float _10600 = fast::max(_27011[0], _27011[3]);
                float _10605 = fast::min(_27011[1], _27011[4]);
                float _10610 = fast::max(_27011[1], _27011[4]);
                float _10615 = fast::min(_10595, _27011[2]);
                float _10620 = fast::max(_10595, _27011[2]);
                float _10625 = fast::min(_10605, _10600);
                float _10630 = fast::max(_10605, _10600);
                float _10640 = fast::max(_10615, _10625);
                float _10645 = fast::min(_10620, _10610);
                float _10650 = fast::max(_10620, _10610);
                float _10660 = fast::max(_10640, _10645);
                float _10665 = fast::min(_10630, _10650);
                spvUnsafeArray<float, 5> _28364 = spvUnsafeArray<float, 5>({ fast::min(_10615, _10625), fast::min(_10640, _10645), fast::min(_10660, _10665), fast::max(_10660, _10665), fast::max(_10630, _10650) });
                spvUnsafeArray<float, 5> _27023 = _28364;
                float _10848 = fast::min(_28381[0], _28381[3]);
                float _10853 = fast::max(_28381[0], _28381[3]);
                float _10858 = fast::min(_28381[1], _28381[4]);
                float _10863 = fast::max(_28381[1], _28381[4]);
                float _10868 = fast::min(_10848, _28381[2]);
                float _10873 = fast::max(_10848, _28381[2]);
                float _10878 = fast::min(_10858, _10853);
                float _10883 = fast::max(_10858, _10853);
                float _10893 = fast::max(_10868, _10878);
                float _10898 = fast::min(_10873, _10863);
                float _10903 = fast::max(_10873, _10863);
                float _10913 = fast::max(_10893, _10898);
                float _10918 = fast::min(_10883, _10903);
                spvUnsafeArray<float, 5> _28380 = spvUnsafeArray<float, 5>({ fast::min(_10868, _10878), fast::min(_10893, _10898), fast::min(_10913, _10918), fast::max(_10913, _10918), fast::max(_10883, _10903) });
                spvUnsafeArray<float, 5> _27030 = _28380;
                float _29631;
                if (fast::min(_27023[4], _27030[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29630;
                    _29630 = 65503.0;
                    float _30525;
                    int _30717;
                    int _30718;
                    for (int _29629 = 0, _30407 = 0, _30408 = 0; (_29629 < 5) && (_29630 < 65504.0); _30408 = _30718, _30407 = _30717, _29630 = _30525, _29629++)
                    {
                        float _10372 = _27023[_30407] - _27030[_30408];
                        if (abs(_10372) > 6.099999882280826568603515625e-05)
                        {
                            float _10961 = fast::max(_27023[_30407], _27030[_30408]);
                            float _30409;
                            if (_10961 != 0.0)
                            {
                                _30409 = fast::min(_27023[_30407], _27030[_30408]) / _10961;
                            }
                            else
                            {
                                _30409 = 0.0;
                            }
                            float _10387 = sign(_10372) * (1.0 - _30409);
                            int _10405 = _30407 + int(_27023[_30407] < _27030[_30408]);
                            _30718 = _30408 + int(_27023[_10405] >= _27030[_30408]);
                            _30717 = _10405;
                            _30525 = (abs(_10387) < abs(_29630)) ? _10387 : _29630;
                        }
                        else
                        {
                            _30718 = _30408;
                            _30717 = _30407;
                            _30525 = 65504.0;
                        }
                    }
                    _29631 = _29630;
                }
                else
                {
                    _29631 = 65503.0;
                }
                _29632 = _29631 * float(_29631 < 65503.0);
            }
            else
            {
                _29632 = 0.0;
            }
            float4 _29148 = float4(0.0);
            _29148.x = _29632;
            float _29639;
            if (_29632 != 0.0)
            {
                _29639 = sign(_29632);
            }
            else
            {
                _29639 = 0.0;
            }
            _29148.y = _29639;
            _29148.z = 1.0;
            int2 _10983 = int2(float2(int2(_2690 + uint2(1u))));
            int2 _30752 = int2(max(0, min(_10983.x, _3020)), max(0, min(_10983.y, _3028)));
            float2 _10994 = (float2(_30752) + float2(0.5)) / _2981;
            int2 _11130 = int2(floor((_10994 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26859;
            for (int _29641 = 0; _29641 < 5; )
            {
                int2 _11194 = _11130 + _1002[_29641];
                float4 _11242 = r_input_exposure.read(uint2(int2(0)), 0);
                float _11243 = _11242.x;
                _26859[_29641] = r_current_luma.read(uint2(int2(max(0, min(_11194.x, _3020)), max(0, min(_11194.y, _3028)))), 0).x * ((_11243 == 0.0) ? 1.0 : _11243);
                _26859[_29641] = powr(_26859[_29641], 1.0);
                _26859[_29641] = fast::max(_26859[_29641], 6.099999882280826568603515625e-05);
                _29641++;
                continue;
            }
            float2 _11285 = (_10994 + _3269) + r_dilated_motion_vectors.read(uint2(_30752), 0).xy;
            float _11346 = _11285.x;
            bool _11347 = _11346 >= 0.0;
            bool _11353;
            if (_11347)
            {
                _11353 = _11346 <= 1.0;
            }
            else
            {
                _11353 = _11347;
            }
            bool _11365;
            if (_11353)
            {
                float _11356 = _11285.y;
                bool _11357 = _11356 >= 0.0;
                bool _11363;
                if (_11357)
                {
                    _11363 = _11356 <= 1.0;
                }
                else
                {
                    _11363 = _11357;
                }
                _11365 = _11363;
            }
            else
            {
                _11365 = _11353;
            }
            spvUnsafeArray<float, 5> _28337;
            if (_11365)
            {
                int2 _11297 = int2(floor(_11285 * _3268));
                for (int _29642 = 0; _29642 < 5; )
                {
                    int2 _11387 = _11297 + _1002[_29642];
                    float4 _11439 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _11440 = _11439.x;
                    _28337[_29642] = (r_previous_luma.read(uint2(int2(max(0, min(_11387.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_11387.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_11440 == 0.0) ? 1.0 : _11440);
                    _28337[_29642] = powr(_28337[_29642], 1.0);
                    _28337[_29642] = fast::max(_28337[_29642], 6.099999882280826568603515625e-05);
                    _29642++;
                    continue;
                }
            }
            float _29646;
            if (_11365)
            {
                float _11719 = fast::min(_26859[0], _26859[3]);
                float _11724 = fast::max(_26859[0], _26859[3]);
                float _11729 = fast::min(_26859[1], _26859[4]);
                float _11734 = fast::max(_26859[1], _26859[4]);
                float _11739 = fast::min(_11719, _26859[2]);
                float _11744 = fast::max(_11719, _26859[2]);
                float _11749 = fast::min(_11729, _11724);
                float _11754 = fast::max(_11729, _11724);
                float _11764 = fast::max(_11739, _11749);
                float _11769 = fast::min(_11744, _11734);
                float _11774 = fast::max(_11744, _11734);
                float _11784 = fast::max(_11764, _11769);
                float _11789 = fast::min(_11754, _11774);
                spvUnsafeArray<float, 5> _28320 = spvUnsafeArray<float, 5>({ fast::min(_11739, _11749), fast::min(_11764, _11769), fast::min(_11784, _11789), fast::max(_11784, _11789), fast::max(_11754, _11774) });
                spvUnsafeArray<float, 5> _26871 = _28320;
                float _11972 = fast::min(_28337[0], _28337[3]);
                float _11977 = fast::max(_28337[0], _28337[3]);
                float _11982 = fast::min(_28337[1], _28337[4]);
                float _11987 = fast::max(_28337[1], _28337[4]);
                float _11992 = fast::min(_11972, _28337[2]);
                float _11997 = fast::max(_11972, _28337[2]);
                float _12002 = fast::min(_11982, _11977);
                float _12007 = fast::max(_11982, _11977);
                float _12017 = fast::max(_11992, _12002);
                float _12022 = fast::min(_11997, _11987);
                float _12027 = fast::max(_11997, _11987);
                float _12037 = fast::max(_12017, _12022);
                float _12042 = fast::min(_12007, _12027);
                spvUnsafeArray<float, 5> _28336 = spvUnsafeArray<float, 5>({ fast::min(_11992, _12002), fast::min(_12017, _12022), fast::min(_12037, _12042), fast::max(_12037, _12042), fast::max(_12007, _12027) });
                spvUnsafeArray<float, 5> _26878 = _28336;
                float _29645;
                if (fast::min(_26871[4], _26878[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29644;
                    _29644 = 65503.0;
                    float _30528;
                    int _30715;
                    int _30716;
                    for (int _29643 = 0, _30395 = 0, _30396 = 0; (_29643 < 5) && (_29644 < 65504.0); _30396 = _30716, _30395 = _30715, _29644 = _30528, _29643++)
                    {
                        float _11496 = _26871[_30395] - _26878[_30396];
                        if (abs(_11496) > 6.099999882280826568603515625e-05)
                        {
                            float _12085 = fast::max(_26871[_30395], _26878[_30396]);
                            float _30397;
                            if (_12085 != 0.0)
                            {
                                _30397 = fast::min(_26871[_30395], _26878[_30396]) / _12085;
                            }
                            else
                            {
                                _30397 = 0.0;
                            }
                            float _11511 = sign(_11496) * (1.0 - _30397);
                            int _11529 = _30395 + int(_26871[_30395] < _26878[_30396]);
                            _30716 = _30396 + int(_26871[_11529] >= _26878[_30396]);
                            _30715 = _11529;
                            _30528 = (abs(_11511) < abs(_29644)) ? _11511 : _29644;
                        }
                        else
                        {
                            _30716 = _30396;
                            _30715 = _30395;
                            _30528 = 65504.0;
                        }
                    }
                    _29645 = _29644;
                }
                else
                {
                    _29645 = 65503.0;
                }
                _29646 = _29645 * float(_29645 < 65503.0);
            }
            else
            {
                _29646 = 0.0;
            }
            float4 _29182 = float4(0.0);
            _29182.x = _29646;
            float _29653;
            if (_29646 != 0.0)
            {
                _29653 = sign(_29646);
            }
            else
            {
                _29653 = 0.0;
            }
            _29182.y = _29653;
            _29182.z = 1.0;
            float4 _12100 = (((_29080 + _29114) + _29148) + _29182) * 0.25;
            rw_spd_mip0.write(float4(_12100.xy, 0.0, 0.0), uint2((_2648 + int2(_2684, _2652))));
            int _2709 = int(_2641 + 32u);
            int2 _2711 = _2636 + int2(_2639, _2709);
            int _2720 = int(_2453 + 16u);
            uint2 _2724 = uint2(_2711);
            int2 _12251 = int2(float2(_2711));
            int2 _30753 = int2(max(0, min(_12251.x, _3020)), max(0, min(_12251.y, _3028)));
            float2 _12262 = (float2(_30753) + float2(0.5)) / _2981;
            int2 _12398 = int2(floor((_12262 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26707;
            for (int _29695 = 0; _29695 < 5; )
            {
                int2 _12462 = _12398 + _1002[_29695];
                float4 _12510 = r_input_exposure.read(uint2(int2(0)), 0);
                float _12511 = _12510.x;
                _26707[_29695] = r_current_luma.read(uint2(int2(max(0, min(_12462.x, _3020)), max(0, min(_12462.y, _3028)))), 0).x * ((_12511 == 0.0) ? 1.0 : _12511);
                _26707[_29695] = powr(_26707[_29695], 1.0);
                _26707[_29695] = fast::max(_26707[_29695], 6.099999882280826568603515625e-05);
                _29695++;
                continue;
            }
            float2 _12553 = (_12262 + _3269) + r_dilated_motion_vectors.read(uint2(_30753), 0).xy;
            float _12614 = _12553.x;
            bool _12615 = _12614 >= 0.0;
            bool _12621;
            if (_12615)
            {
                _12621 = _12614 <= 1.0;
            }
            else
            {
                _12621 = _12615;
            }
            bool _12633;
            if (_12621)
            {
                float _12624 = _12553.y;
                bool _12625 = _12624 >= 0.0;
                bool _12631;
                if (_12625)
                {
                    _12631 = _12624 <= 1.0;
                }
                else
                {
                    _12631 = _12625;
                }
                _12633 = _12631;
            }
            else
            {
                _12633 = _12621;
            }
            spvUnsafeArray<float, 5> _28293;
            if (_12633)
            {
                int2 _12565 = int2(floor(_12553 * _3268));
                for (int _29696 = 0; _29696 < 5; )
                {
                    int2 _12655 = _12565 + _1002[_29696];
                    float4 _12707 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _12708 = _12707.x;
                    _28293[_29696] = (r_previous_luma.read(uint2(int2(max(0, min(_12655.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_12655.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_12708 == 0.0) ? 1.0 : _12708);
                    _28293[_29696] = powr(_28293[_29696], 1.0);
                    _28293[_29696] = fast::max(_28293[_29696], 6.099999882280826568603515625e-05);
                    _29696++;
                    continue;
                }
            }
            float _29700;
            if (_12633)
            {
                float _12987 = fast::min(_26707[0], _26707[3]);
                float _12992 = fast::max(_26707[0], _26707[3]);
                float _12997 = fast::min(_26707[1], _26707[4]);
                float _13002 = fast::max(_26707[1], _26707[4]);
                float _13007 = fast::min(_12987, _26707[2]);
                float _13012 = fast::max(_12987, _26707[2]);
                float _13017 = fast::min(_12997, _12992);
                float _13022 = fast::max(_12997, _12992);
                float _13032 = fast::max(_13007, _13017);
                float _13037 = fast::min(_13012, _13002);
                float _13042 = fast::max(_13012, _13002);
                float _13052 = fast::max(_13032, _13037);
                float _13057 = fast::min(_13022, _13042);
                spvUnsafeArray<float, 5> _28276 = spvUnsafeArray<float, 5>({ fast::min(_13007, _13017), fast::min(_13032, _13037), fast::min(_13052, _13057), fast::max(_13052, _13057), fast::max(_13022, _13042) });
                spvUnsafeArray<float, 5> _26719 = _28276;
                float _13240 = fast::min(_28293[0], _28293[3]);
                float _13245 = fast::max(_28293[0], _28293[3]);
                float _13250 = fast::min(_28293[1], _28293[4]);
                float _13255 = fast::max(_28293[1], _28293[4]);
                float _13260 = fast::min(_13240, _28293[2]);
                float _13265 = fast::max(_13240, _28293[2]);
                float _13270 = fast::min(_13250, _13245);
                float _13275 = fast::max(_13250, _13245);
                float _13285 = fast::max(_13260, _13270);
                float _13290 = fast::min(_13265, _13255);
                float _13295 = fast::max(_13265, _13255);
                float _13305 = fast::max(_13285, _13290);
                float _13310 = fast::min(_13275, _13295);
                spvUnsafeArray<float, 5> _28292 = spvUnsafeArray<float, 5>({ fast::min(_13260, _13270), fast::min(_13285, _13290), fast::min(_13305, _13310), fast::max(_13305, _13310), fast::max(_13275, _13295) });
                spvUnsafeArray<float, 5> _26726 = _28292;
                float _29699;
                if (fast::min(_26719[4], _26726[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29698;
                    _29698 = 65503.0;
                    float _30547;
                    int _30713;
                    int _30714;
                    for (int _29697 = 0, _30383 = 0, _30384 = 0; (_29697 < 5) && (_29698 < 65504.0); _30384 = _30714, _30383 = _30713, _29698 = _30547, _29697++)
                    {
                        float _12764 = _26719[_30383] - _26726[_30384];
                        if (abs(_12764) > 6.099999882280826568603515625e-05)
                        {
                            float _13353 = fast::max(_26719[_30383], _26726[_30384]);
                            float _30385;
                            if (_13353 != 0.0)
                            {
                                _30385 = fast::min(_26719[_30383], _26726[_30384]) / _13353;
                            }
                            else
                            {
                                _30385 = 0.0;
                            }
                            float _12779 = sign(_12764) * (1.0 - _30385);
                            int _12797 = _30383 + int(_26719[_30383] < _26726[_30384]);
                            _30714 = _30384 + int(_26719[_12797] >= _26726[_30384]);
                            _30713 = _12797;
                            _30547 = (abs(_12779) < abs(_29698)) ? _12779 : _29698;
                        }
                        else
                        {
                            _30714 = _30384;
                            _30713 = _30383;
                            _30547 = 65504.0;
                        }
                    }
                    _29699 = _29698;
                }
                else
                {
                    _29699 = 65503.0;
                }
                _29700 = _29699 * float(_29699 < 65503.0);
            }
            else
            {
                _29700 = 0.0;
            }
            float4 _29216 = float4(0.0);
            _29216.x = _29700;
            float _29707;
            if (_29700 != 0.0)
            {
                _29707 = sign(_29700);
            }
            else
            {
                _29707 = 0.0;
            }
            _29216.y = _29707;
            _29216.z = 1.0;
            int2 _13375 = int2(float2(int2(_2724 + uint2(0u, 1u))));
            int2 _30754 = int2(max(0, min(_13375.x, _3020)), max(0, min(_13375.y, _3028)));
            float2 _13386 = (float2(_30754) + float2(0.5)) / _2981;
            int2 _13522 = int2(floor((_13386 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26555;
            for (int _29709 = 0; _29709 < 5; )
            {
                int2 _13586 = _13522 + _1002[_29709];
                float4 _13634 = r_input_exposure.read(uint2(int2(0)), 0);
                float _13635 = _13634.x;
                _26555[_29709] = r_current_luma.read(uint2(int2(max(0, min(_13586.x, _3020)), max(0, min(_13586.y, _3028)))), 0).x * ((_13635 == 0.0) ? 1.0 : _13635);
                _26555[_29709] = powr(_26555[_29709], 1.0);
                _26555[_29709] = fast::max(_26555[_29709], 6.099999882280826568603515625e-05);
                _29709++;
                continue;
            }
            float2 _13677 = (_13386 + _3269) + r_dilated_motion_vectors.read(uint2(_30754), 0).xy;
            float _13738 = _13677.x;
            bool _13739 = _13738 >= 0.0;
            bool _13745;
            if (_13739)
            {
                _13745 = _13738 <= 1.0;
            }
            else
            {
                _13745 = _13739;
            }
            bool _13757;
            if (_13745)
            {
                float _13748 = _13677.y;
                bool _13749 = _13748 >= 0.0;
                bool _13755;
                if (_13749)
                {
                    _13755 = _13748 <= 1.0;
                }
                else
                {
                    _13755 = _13749;
                }
                _13757 = _13755;
            }
            else
            {
                _13757 = _13745;
            }
            spvUnsafeArray<float, 5> _28249;
            if (_13757)
            {
                int2 _13689 = int2(floor(_13677 * _3268));
                for (int _29710 = 0; _29710 < 5; )
                {
                    int2 _13779 = _13689 + _1002[_29710];
                    float4 _13831 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _13832 = _13831.x;
                    _28249[_29710] = (r_previous_luma.read(uint2(int2(max(0, min(_13779.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_13779.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_13832 == 0.0) ? 1.0 : _13832);
                    _28249[_29710] = powr(_28249[_29710], 1.0);
                    _28249[_29710] = fast::max(_28249[_29710], 6.099999882280826568603515625e-05);
                    _29710++;
                    continue;
                }
            }
            float _29714;
            if (_13757)
            {
                float _14111 = fast::min(_26555[0], _26555[3]);
                float _14116 = fast::max(_26555[0], _26555[3]);
                float _14121 = fast::min(_26555[1], _26555[4]);
                float _14126 = fast::max(_26555[1], _26555[4]);
                float _14131 = fast::min(_14111, _26555[2]);
                float _14136 = fast::max(_14111, _26555[2]);
                float _14141 = fast::min(_14121, _14116);
                float _14146 = fast::max(_14121, _14116);
                float _14156 = fast::max(_14131, _14141);
                float _14161 = fast::min(_14136, _14126);
                float _14166 = fast::max(_14136, _14126);
                float _14176 = fast::max(_14156, _14161);
                float _14181 = fast::min(_14146, _14166);
                spvUnsafeArray<float, 5> _28232 = spvUnsafeArray<float, 5>({ fast::min(_14131, _14141), fast::min(_14156, _14161), fast::min(_14176, _14181), fast::max(_14176, _14181), fast::max(_14146, _14166) });
                spvUnsafeArray<float, 5> _26567 = _28232;
                float _14364 = fast::min(_28249[0], _28249[3]);
                float _14369 = fast::max(_28249[0], _28249[3]);
                float _14374 = fast::min(_28249[1], _28249[4]);
                float _14379 = fast::max(_28249[1], _28249[4]);
                float _14384 = fast::min(_14364, _28249[2]);
                float _14389 = fast::max(_14364, _28249[2]);
                float _14394 = fast::min(_14374, _14369);
                float _14399 = fast::max(_14374, _14369);
                float _14409 = fast::max(_14384, _14394);
                float _14414 = fast::min(_14389, _14379);
                float _14419 = fast::max(_14389, _14379);
                float _14429 = fast::max(_14409, _14414);
                float _14434 = fast::min(_14399, _14419);
                spvUnsafeArray<float, 5> _28248 = spvUnsafeArray<float, 5>({ fast::min(_14384, _14394), fast::min(_14409, _14414), fast::min(_14429, _14434), fast::max(_14429, _14434), fast::max(_14399, _14419) });
                spvUnsafeArray<float, 5> _26574 = _28248;
                float _29713;
                if (fast::min(_26567[4], _26574[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29712;
                    _29712 = 65503.0;
                    float _30550;
                    int _30711;
                    int _30712;
                    for (int _29711 = 0, _30371 = 0, _30372 = 0; (_29711 < 5) && (_29712 < 65504.0); _30372 = _30712, _30371 = _30711, _29712 = _30550, _29711++)
                    {
                        float _13888 = _26567[_30371] - _26574[_30372];
                        if (abs(_13888) > 6.099999882280826568603515625e-05)
                        {
                            float _14477 = fast::max(_26567[_30371], _26574[_30372]);
                            float _30373;
                            if (_14477 != 0.0)
                            {
                                _30373 = fast::min(_26567[_30371], _26574[_30372]) / _14477;
                            }
                            else
                            {
                                _30373 = 0.0;
                            }
                            float _13903 = sign(_13888) * (1.0 - _30373);
                            int _13921 = _30371 + int(_26567[_30371] < _26574[_30372]);
                            _30712 = _30372 + int(_26567[_13921] >= _26574[_30372]);
                            _30711 = _13921;
                            _30550 = (abs(_13903) < abs(_29712)) ? _13903 : _29712;
                        }
                        else
                        {
                            _30712 = _30372;
                            _30711 = _30371;
                            _30550 = 65504.0;
                        }
                    }
                    _29713 = _29712;
                }
                else
                {
                    _29713 = 65503.0;
                }
                _29714 = _29713 * float(_29713 < 65503.0);
            }
            else
            {
                _29714 = 0.0;
            }
            float4 _29250 = float4(0.0);
            _29250.x = _29714;
            float _29721;
            if (_29714 != 0.0)
            {
                _29721 = sign(_29714);
            }
            else
            {
                _29721 = 0.0;
            }
            _29250.y = _29721;
            _29250.z = 1.0;
            int2 _14499 = int2(float2(int2(_2724 + uint2(1u, 0u))));
            int2 _30755 = int2(max(0, min(_14499.x, _3020)), max(0, min(_14499.y, _3028)));
            float2 _14510 = (float2(_30755) + float2(0.5)) / _2981;
            int2 _14646 = int2(floor((_14510 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26403;
            for (int _29723 = 0; _29723 < 5; )
            {
                int2 _14710 = _14646 + _1002[_29723];
                float4 _14758 = r_input_exposure.read(uint2(int2(0)), 0);
                float _14759 = _14758.x;
                _26403[_29723] = r_current_luma.read(uint2(int2(max(0, min(_14710.x, _3020)), max(0, min(_14710.y, _3028)))), 0).x * ((_14759 == 0.0) ? 1.0 : _14759);
                _26403[_29723] = powr(_26403[_29723], 1.0);
                _26403[_29723] = fast::max(_26403[_29723], 6.099999882280826568603515625e-05);
                _29723++;
                continue;
            }
            float2 _14801 = (_14510 + _3269) + r_dilated_motion_vectors.read(uint2(_30755), 0).xy;
            float _14862 = _14801.x;
            bool _14863 = _14862 >= 0.0;
            bool _14869;
            if (_14863)
            {
                _14869 = _14862 <= 1.0;
            }
            else
            {
                _14869 = _14863;
            }
            bool _14881;
            if (_14869)
            {
                float _14872 = _14801.y;
                bool _14873 = _14872 >= 0.0;
                bool _14879;
                if (_14873)
                {
                    _14879 = _14872 <= 1.0;
                }
                else
                {
                    _14879 = _14873;
                }
                _14881 = _14879;
            }
            else
            {
                _14881 = _14869;
            }
            spvUnsafeArray<float, 5> _28205;
            if (_14881)
            {
                int2 _14813 = int2(floor(_14801 * _3268));
                for (int _29724 = 0; _29724 < 5; )
                {
                    int2 _14903 = _14813 + _1002[_29724];
                    float4 _14955 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _14956 = _14955.x;
                    _28205[_29724] = (r_previous_luma.read(uint2(int2(max(0, min(_14903.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_14903.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_14956 == 0.0) ? 1.0 : _14956);
                    _28205[_29724] = powr(_28205[_29724], 1.0);
                    _28205[_29724] = fast::max(_28205[_29724], 6.099999882280826568603515625e-05);
                    _29724++;
                    continue;
                }
            }
            float _29728;
            if (_14881)
            {
                float _15235 = fast::min(_26403[0], _26403[3]);
                float _15240 = fast::max(_26403[0], _26403[3]);
                float _15245 = fast::min(_26403[1], _26403[4]);
                float _15250 = fast::max(_26403[1], _26403[4]);
                float _15255 = fast::min(_15235, _26403[2]);
                float _15260 = fast::max(_15235, _26403[2]);
                float _15265 = fast::min(_15245, _15240);
                float _15270 = fast::max(_15245, _15240);
                float _15280 = fast::max(_15255, _15265);
                float _15285 = fast::min(_15260, _15250);
                float _15290 = fast::max(_15260, _15250);
                float _15300 = fast::max(_15280, _15285);
                float _15305 = fast::min(_15270, _15290);
                spvUnsafeArray<float, 5> _28188 = spvUnsafeArray<float, 5>({ fast::min(_15255, _15265), fast::min(_15280, _15285), fast::min(_15300, _15305), fast::max(_15300, _15305), fast::max(_15270, _15290) });
                spvUnsafeArray<float, 5> _26415 = _28188;
                float _15488 = fast::min(_28205[0], _28205[3]);
                float _15493 = fast::max(_28205[0], _28205[3]);
                float _15498 = fast::min(_28205[1], _28205[4]);
                float _15503 = fast::max(_28205[1], _28205[4]);
                float _15508 = fast::min(_15488, _28205[2]);
                float _15513 = fast::max(_15488, _28205[2]);
                float _15518 = fast::min(_15498, _15493);
                float _15523 = fast::max(_15498, _15493);
                float _15533 = fast::max(_15508, _15518);
                float _15538 = fast::min(_15513, _15503);
                float _15543 = fast::max(_15513, _15503);
                float _15553 = fast::max(_15533, _15538);
                float _15558 = fast::min(_15523, _15543);
                spvUnsafeArray<float, 5> _28204 = spvUnsafeArray<float, 5>({ fast::min(_15508, _15518), fast::min(_15533, _15538), fast::min(_15553, _15558), fast::max(_15553, _15558), fast::max(_15523, _15543) });
                spvUnsafeArray<float, 5> _26422 = _28204;
                float _29727;
                if (fast::min(_26415[4], _26422[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29726;
                    _29726 = 65503.0;
                    float _30553;
                    int _30709;
                    int _30710;
                    for (int _29725 = 0, _30359 = 0, _30360 = 0; (_29725 < 5) && (_29726 < 65504.0); _30360 = _30710, _30359 = _30709, _29726 = _30553, _29725++)
                    {
                        float _15012 = _26415[_30359] - _26422[_30360];
                        if (abs(_15012) > 6.099999882280826568603515625e-05)
                        {
                            float _15601 = fast::max(_26415[_30359], _26422[_30360]);
                            float _30361;
                            if (_15601 != 0.0)
                            {
                                _30361 = fast::min(_26415[_30359], _26422[_30360]) / _15601;
                            }
                            else
                            {
                                _30361 = 0.0;
                            }
                            float _15027 = sign(_15012) * (1.0 - _30361);
                            int _15045 = _30359 + int(_26415[_30359] < _26422[_30360]);
                            _30710 = _30360 + int(_26415[_15045] >= _26422[_30360]);
                            _30709 = _15045;
                            _30553 = (abs(_15027) < abs(_29726)) ? _15027 : _29726;
                        }
                        else
                        {
                            _30710 = _30360;
                            _30709 = _30359;
                            _30553 = 65504.0;
                        }
                    }
                    _29727 = _29726;
                }
                else
                {
                    _29727 = 65503.0;
                }
                _29728 = _29727 * float(_29727 < 65503.0);
            }
            else
            {
                _29728 = 0.0;
            }
            float4 _29284 = float4(0.0);
            _29284.x = _29728;
            float _29735;
            if (_29728 != 0.0)
            {
                _29735 = sign(_29728);
            }
            else
            {
                _29735 = 0.0;
            }
            _29284.y = _29735;
            _29284.z = 1.0;
            int2 _15623 = int2(float2(int2(_2724 + uint2(1u))));
            int2 _30756 = int2(max(0, min(_15623.x, _3020)), max(0, min(_15623.y, _3028)));
            float2 _15634 = (float2(_30756) + float2(0.5)) / _2981;
            int2 _15770 = int2(floor((_15634 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26251;
            for (int _29737 = 0; _29737 < 5; )
            {
                int2 _15834 = _15770 + _1002[_29737];
                float4 _15882 = r_input_exposure.read(uint2(int2(0)), 0);
                float _15883 = _15882.x;
                _26251[_29737] = r_current_luma.read(uint2(int2(max(0, min(_15834.x, _3020)), max(0, min(_15834.y, _3028)))), 0).x * ((_15883 == 0.0) ? 1.0 : _15883);
                _26251[_29737] = powr(_26251[_29737], 1.0);
                _26251[_29737] = fast::max(_26251[_29737], 6.099999882280826568603515625e-05);
                _29737++;
                continue;
            }
            float2 _15925 = (_15634 + _3269) + r_dilated_motion_vectors.read(uint2(_30756), 0).xy;
            float _15986 = _15925.x;
            bool _15987 = _15986 >= 0.0;
            bool _15993;
            if (_15987)
            {
                _15993 = _15986 <= 1.0;
            }
            else
            {
                _15993 = _15987;
            }
            bool _16005;
            if (_15993)
            {
                float _15996 = _15925.y;
                bool _15997 = _15996 >= 0.0;
                bool _16003;
                if (_15997)
                {
                    _16003 = _15996 <= 1.0;
                }
                else
                {
                    _16003 = _15997;
                }
                _16005 = _16003;
            }
            else
            {
                _16005 = _15993;
            }
            spvUnsafeArray<float, 5> _28161;
            if (_16005)
            {
                int2 _15937 = int2(floor(_15925 * _3268));
                for (int _29738 = 0; _29738 < 5; )
                {
                    int2 _16027 = _15937 + _1002[_29738];
                    float4 _16079 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _16080 = _16079.x;
                    _28161[_29738] = (r_previous_luma.read(uint2(int2(max(0, min(_16027.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_16027.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_16080 == 0.0) ? 1.0 : _16080);
                    _28161[_29738] = powr(_28161[_29738], 1.0);
                    _28161[_29738] = fast::max(_28161[_29738], 6.099999882280826568603515625e-05);
                    _29738++;
                    continue;
                }
            }
            float _29742;
            if (_16005)
            {
                float _16359 = fast::min(_26251[0], _26251[3]);
                float _16364 = fast::max(_26251[0], _26251[3]);
                float _16369 = fast::min(_26251[1], _26251[4]);
                float _16374 = fast::max(_26251[1], _26251[4]);
                float _16379 = fast::min(_16359, _26251[2]);
                float _16384 = fast::max(_16359, _26251[2]);
                float _16389 = fast::min(_16369, _16364);
                float _16394 = fast::max(_16369, _16364);
                float _16404 = fast::max(_16379, _16389);
                float _16409 = fast::min(_16384, _16374);
                float _16414 = fast::max(_16384, _16374);
                float _16424 = fast::max(_16404, _16409);
                float _16429 = fast::min(_16394, _16414);
                spvUnsafeArray<float, 5> _28144 = spvUnsafeArray<float, 5>({ fast::min(_16379, _16389), fast::min(_16404, _16409), fast::min(_16424, _16429), fast::max(_16424, _16429), fast::max(_16394, _16414) });
                spvUnsafeArray<float, 5> _26263 = _28144;
                float _16612 = fast::min(_28161[0], _28161[3]);
                float _16617 = fast::max(_28161[0], _28161[3]);
                float _16622 = fast::min(_28161[1], _28161[4]);
                float _16627 = fast::max(_28161[1], _28161[4]);
                float _16632 = fast::min(_16612, _28161[2]);
                float _16637 = fast::max(_16612, _28161[2]);
                float _16642 = fast::min(_16622, _16617);
                float _16647 = fast::max(_16622, _16617);
                float _16657 = fast::max(_16632, _16642);
                float _16662 = fast::min(_16637, _16627);
                float _16667 = fast::max(_16637, _16627);
                float _16677 = fast::max(_16657, _16662);
                float _16682 = fast::min(_16647, _16667);
                spvUnsafeArray<float, 5> _28160 = spvUnsafeArray<float, 5>({ fast::min(_16632, _16642), fast::min(_16657, _16662), fast::min(_16677, _16682), fast::max(_16677, _16682), fast::max(_16647, _16667) });
                spvUnsafeArray<float, 5> _26270 = _28160;
                float _29741;
                if (fast::min(_26263[4], _26270[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29740;
                    _29740 = 65503.0;
                    float _30556;
                    int _30707;
                    int _30708;
                    for (int _29739 = 0, _30347 = 0, _30348 = 0; (_29739 < 5) && (_29740 < 65504.0); _30348 = _30708, _30347 = _30707, _29740 = _30556, _29739++)
                    {
                        float _16136 = _26263[_30347] - _26270[_30348];
                        if (abs(_16136) > 6.099999882280826568603515625e-05)
                        {
                            float _16725 = fast::max(_26263[_30347], _26270[_30348]);
                            float _30349;
                            if (_16725 != 0.0)
                            {
                                _30349 = fast::min(_26263[_30347], _26270[_30348]) / _16725;
                            }
                            else
                            {
                                _30349 = 0.0;
                            }
                            float _16151 = sign(_16136) * (1.0 - _30349);
                            int _16169 = _30347 + int(_26263[_30347] < _26270[_30348]);
                            _30708 = _30348 + int(_26263[_16169] >= _26270[_30348]);
                            _30707 = _16169;
                            _30556 = (abs(_16151) < abs(_29740)) ? _16151 : _29740;
                        }
                        else
                        {
                            _30708 = _30348;
                            _30707 = _30347;
                            _30556 = 65504.0;
                        }
                    }
                    _29741 = _29740;
                }
                else
                {
                    _29741 = 65503.0;
                }
                _29742 = _29741 * float(_29741 < 65503.0);
            }
            else
            {
                _29742 = 0.0;
            }
            float4 _29318 = float4(0.0);
            _29318.x = _29742;
            float _29749;
            if (_29742 != 0.0)
            {
                _29749 = sign(_29742);
            }
            else
            {
                _29749 = 0.0;
            }
            _29318.y = _29749;
            _29318.z = 1.0;
            float4 _16740 = (((_29216 + _29250) + _29284) + _29318) * 0.25;
            rw_spd_mip0.write(float4(_16740.xy, 0.0, 0.0), uint2((_2648 + int2(_2650, _2720))));
            int2 _2746 = _2636 + int2(_2672, _2709);
            uint2 _2760 = uint2(_2746);
            int2 _16891 = int2(float2(_2746));
            int2 _30757 = int2(max(0, min(_16891.x, _3020)), max(0, min(_16891.y, _3028)));
            float2 _16902 = (float2(_30757) + float2(0.5)) / _2981;
            int2 _17038 = int2(floor((_16902 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26099;
            for (int _29791 = 0; _29791 < 5; )
            {
                int2 _17102 = _17038 + _1002[_29791];
                float4 _17150 = r_input_exposure.read(uint2(int2(0)), 0);
                float _17151 = _17150.x;
                _26099[_29791] = r_current_luma.read(uint2(int2(max(0, min(_17102.x, _3020)), max(0, min(_17102.y, _3028)))), 0).x * ((_17151 == 0.0) ? 1.0 : _17151);
                _26099[_29791] = powr(_26099[_29791], 1.0);
                _26099[_29791] = fast::max(_26099[_29791], 6.099999882280826568603515625e-05);
                _29791++;
                continue;
            }
            float2 _17193 = (_16902 + _3269) + r_dilated_motion_vectors.read(uint2(_30757), 0).xy;
            float _17254 = _17193.x;
            bool _17255 = _17254 >= 0.0;
            bool _17261;
            if (_17255)
            {
                _17261 = _17254 <= 1.0;
            }
            else
            {
                _17261 = _17255;
            }
            bool _17273;
            if (_17261)
            {
                float _17264 = _17193.y;
                bool _17265 = _17264 >= 0.0;
                bool _17271;
                if (_17265)
                {
                    _17271 = _17264 <= 1.0;
                }
                else
                {
                    _17271 = _17265;
                }
                _17273 = _17271;
            }
            else
            {
                _17273 = _17261;
            }
            spvUnsafeArray<float, 5> _28117;
            if (_17273)
            {
                int2 _17205 = int2(floor(_17193 * _3268));
                for (int _29792 = 0; _29792 < 5; )
                {
                    int2 _17295 = _17205 + _1002[_29792];
                    float4 _17347 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _17348 = _17347.x;
                    _28117[_29792] = (r_previous_luma.read(uint2(int2(max(0, min(_17295.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_17295.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_17348 == 0.0) ? 1.0 : _17348);
                    _28117[_29792] = powr(_28117[_29792], 1.0);
                    _28117[_29792] = fast::max(_28117[_29792], 6.099999882280826568603515625e-05);
                    _29792++;
                    continue;
                }
            }
            float _29796;
            if (_17273)
            {
                float _17627 = fast::min(_26099[0], _26099[3]);
                float _17632 = fast::max(_26099[0], _26099[3]);
                float _17637 = fast::min(_26099[1], _26099[4]);
                float _17642 = fast::max(_26099[1], _26099[4]);
                float _17647 = fast::min(_17627, _26099[2]);
                float _17652 = fast::max(_17627, _26099[2]);
                float _17657 = fast::min(_17637, _17632);
                float _17662 = fast::max(_17637, _17632);
                float _17672 = fast::max(_17647, _17657);
                float _17677 = fast::min(_17652, _17642);
                float _17682 = fast::max(_17652, _17642);
                float _17692 = fast::max(_17672, _17677);
                float _17697 = fast::min(_17662, _17682);
                spvUnsafeArray<float, 5> _28100 = spvUnsafeArray<float, 5>({ fast::min(_17647, _17657), fast::min(_17672, _17677), fast::min(_17692, _17697), fast::max(_17692, _17697), fast::max(_17662, _17682) });
                spvUnsafeArray<float, 5> _26111 = _28100;
                float _17880 = fast::min(_28117[0], _28117[3]);
                float _17885 = fast::max(_28117[0], _28117[3]);
                float _17890 = fast::min(_28117[1], _28117[4]);
                float _17895 = fast::max(_28117[1], _28117[4]);
                float _17900 = fast::min(_17880, _28117[2]);
                float _17905 = fast::max(_17880, _28117[2]);
                float _17910 = fast::min(_17890, _17885);
                float _17915 = fast::max(_17890, _17885);
                float _17925 = fast::max(_17900, _17910);
                float _17930 = fast::min(_17905, _17895);
                float _17935 = fast::max(_17905, _17895);
                float _17945 = fast::max(_17925, _17930);
                float _17950 = fast::min(_17915, _17935);
                spvUnsafeArray<float, 5> _28116 = spvUnsafeArray<float, 5>({ fast::min(_17900, _17910), fast::min(_17925, _17930), fast::min(_17945, _17950), fast::max(_17945, _17950), fast::max(_17915, _17935) });
                spvUnsafeArray<float, 5> _26118 = _28116;
                float _29795;
                if (fast::min(_26111[4], _26118[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29794;
                    _29794 = 65503.0;
                    float _30575;
                    int _30705;
                    int _30706;
                    for (int _29793 = 0, _30335 = 0, _30336 = 0; (_29793 < 5) && (_29794 < 65504.0); _30336 = _30706, _30335 = _30705, _29794 = _30575, _29793++)
                    {
                        float _17404 = _26111[_30335] - _26118[_30336];
                        if (abs(_17404) > 6.099999882280826568603515625e-05)
                        {
                            float _17993 = fast::max(_26111[_30335], _26118[_30336]);
                            float _30337;
                            if (_17993 != 0.0)
                            {
                                _30337 = fast::min(_26111[_30335], _26118[_30336]) / _17993;
                            }
                            else
                            {
                                _30337 = 0.0;
                            }
                            float _17419 = sign(_17404) * (1.0 - _30337);
                            int _17437 = _30335 + int(_26111[_30335] < _26118[_30336]);
                            _30706 = _30336 + int(_26111[_17437] >= _26118[_30336]);
                            _30705 = _17437;
                            _30575 = (abs(_17419) < abs(_29794)) ? _17419 : _29794;
                        }
                        else
                        {
                            _30706 = _30336;
                            _30705 = _30335;
                            _30575 = 65504.0;
                        }
                    }
                    _29795 = _29794;
                }
                else
                {
                    _29795 = 65503.0;
                }
                _29796 = _29795 * float(_29795 < 65503.0);
            }
            else
            {
                _29796 = 0.0;
            }
            float4 _29352 = float4(0.0);
            _29352.x = _29796;
            float _29803;
            if (_29796 != 0.0)
            {
                _29803 = sign(_29796);
            }
            else
            {
                _29803 = 0.0;
            }
            _29352.y = _29803;
            _29352.z = 1.0;
            int2 _18015 = int2(float2(int2(_2760 + uint2(0u, 1u))));
            int2 _30758 = int2(max(0, min(_18015.x, _3020)), max(0, min(_18015.y, _3028)));
            float2 _18026 = (float2(_30758) + float2(0.5)) / _2981;
            int2 _18162 = int2(floor((_18026 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25947;
            for (int _29805 = 0; _29805 < 5; )
            {
                int2 _18226 = _18162 + _1002[_29805];
                float4 _18274 = r_input_exposure.read(uint2(int2(0)), 0);
                float _18275 = _18274.x;
                _25947[_29805] = r_current_luma.read(uint2(int2(max(0, min(_18226.x, _3020)), max(0, min(_18226.y, _3028)))), 0).x * ((_18275 == 0.0) ? 1.0 : _18275);
                _25947[_29805] = powr(_25947[_29805], 1.0);
                _25947[_29805] = fast::max(_25947[_29805], 6.099999882280826568603515625e-05);
                _29805++;
                continue;
            }
            float2 _18317 = (_18026 + _3269) + r_dilated_motion_vectors.read(uint2(_30758), 0).xy;
            float _18378 = _18317.x;
            bool _18379 = _18378 >= 0.0;
            bool _18385;
            if (_18379)
            {
                _18385 = _18378 <= 1.0;
            }
            else
            {
                _18385 = _18379;
            }
            bool _18397;
            if (_18385)
            {
                float _18388 = _18317.y;
                bool _18389 = _18388 >= 0.0;
                bool _18395;
                if (_18389)
                {
                    _18395 = _18388 <= 1.0;
                }
                else
                {
                    _18395 = _18389;
                }
                _18397 = _18395;
            }
            else
            {
                _18397 = _18385;
            }
            spvUnsafeArray<float, 5> _28073;
            if (_18397)
            {
                int2 _18329 = int2(floor(_18317 * _3268));
                for (int _29806 = 0; _29806 < 5; )
                {
                    int2 _18419 = _18329 + _1002[_29806];
                    float4 _18471 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _18472 = _18471.x;
                    _28073[_29806] = (r_previous_luma.read(uint2(int2(max(0, min(_18419.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_18419.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_18472 == 0.0) ? 1.0 : _18472);
                    _28073[_29806] = powr(_28073[_29806], 1.0);
                    _28073[_29806] = fast::max(_28073[_29806], 6.099999882280826568603515625e-05);
                    _29806++;
                    continue;
                }
            }
            float _29810;
            if (_18397)
            {
                float _18751 = fast::min(_25947[0], _25947[3]);
                float _18756 = fast::max(_25947[0], _25947[3]);
                float _18761 = fast::min(_25947[1], _25947[4]);
                float _18766 = fast::max(_25947[1], _25947[4]);
                float _18771 = fast::min(_18751, _25947[2]);
                float _18776 = fast::max(_18751, _25947[2]);
                float _18781 = fast::min(_18761, _18756);
                float _18786 = fast::max(_18761, _18756);
                float _18796 = fast::max(_18771, _18781);
                float _18801 = fast::min(_18776, _18766);
                float _18806 = fast::max(_18776, _18766);
                float _18816 = fast::max(_18796, _18801);
                float _18821 = fast::min(_18786, _18806);
                spvUnsafeArray<float, 5> _28056 = spvUnsafeArray<float, 5>({ fast::min(_18771, _18781), fast::min(_18796, _18801), fast::min(_18816, _18821), fast::max(_18816, _18821), fast::max(_18786, _18806) });
                spvUnsafeArray<float, 5> _25959 = _28056;
                float _19004 = fast::min(_28073[0], _28073[3]);
                float _19009 = fast::max(_28073[0], _28073[3]);
                float _19014 = fast::min(_28073[1], _28073[4]);
                float _19019 = fast::max(_28073[1], _28073[4]);
                float _19024 = fast::min(_19004, _28073[2]);
                float _19029 = fast::max(_19004, _28073[2]);
                float _19034 = fast::min(_19014, _19009);
                float _19039 = fast::max(_19014, _19009);
                float _19049 = fast::max(_19024, _19034);
                float _19054 = fast::min(_19029, _19019);
                float _19059 = fast::max(_19029, _19019);
                float _19069 = fast::max(_19049, _19054);
                float _19074 = fast::min(_19039, _19059);
                spvUnsafeArray<float, 5> _28072 = spvUnsafeArray<float, 5>({ fast::min(_19024, _19034), fast::min(_19049, _19054), fast::min(_19069, _19074), fast::max(_19069, _19074), fast::max(_19039, _19059) });
                spvUnsafeArray<float, 5> _25966 = _28072;
                float _29809;
                if (fast::min(_25959[4], _25966[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29808;
                    _29808 = 65503.0;
                    float _30578;
                    int _30703;
                    int _30704;
                    for (int _29807 = 0, _30323 = 0, _30324 = 0; (_29807 < 5) && (_29808 < 65504.0); _30324 = _30704, _30323 = _30703, _29808 = _30578, _29807++)
                    {
                        float _18528 = _25959[_30323] - _25966[_30324];
                        if (abs(_18528) > 6.099999882280826568603515625e-05)
                        {
                            float _19117 = fast::max(_25959[_30323], _25966[_30324]);
                            float _30325;
                            if (_19117 != 0.0)
                            {
                                _30325 = fast::min(_25959[_30323], _25966[_30324]) / _19117;
                            }
                            else
                            {
                                _30325 = 0.0;
                            }
                            float _18543 = sign(_18528) * (1.0 - _30325);
                            int _18561 = _30323 + int(_25959[_30323] < _25966[_30324]);
                            _30704 = _30324 + int(_25959[_18561] >= _25966[_30324]);
                            _30703 = _18561;
                            _30578 = (abs(_18543) < abs(_29808)) ? _18543 : _29808;
                        }
                        else
                        {
                            _30704 = _30324;
                            _30703 = _30323;
                            _30578 = 65504.0;
                        }
                    }
                    _29809 = _29808;
                }
                else
                {
                    _29809 = 65503.0;
                }
                _29810 = _29809 * float(_29809 < 65503.0);
            }
            else
            {
                _29810 = 0.0;
            }
            float4 _29386 = float4(0.0);
            _29386.x = _29810;
            float _29817;
            if (_29810 != 0.0)
            {
                _29817 = sign(_29810);
            }
            else
            {
                _29817 = 0.0;
            }
            _29386.y = _29817;
            _29386.z = 1.0;
            int2 _19139 = int2(float2(int2(_2760 + uint2(1u, 0u))));
            int2 _30759 = int2(max(0, min(_19139.x, _3020)), max(0, min(_19139.y, _3028)));
            float2 _19150 = (float2(_30759) + float2(0.5)) / _2981;
            int2 _19286 = int2(floor((_19150 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25795;
            for (int _29819 = 0; _29819 < 5; )
            {
                int2 _19350 = _19286 + _1002[_29819];
                float4 _19398 = r_input_exposure.read(uint2(int2(0)), 0);
                float _19399 = _19398.x;
                _25795[_29819] = r_current_luma.read(uint2(int2(max(0, min(_19350.x, _3020)), max(0, min(_19350.y, _3028)))), 0).x * ((_19399 == 0.0) ? 1.0 : _19399);
                _25795[_29819] = powr(_25795[_29819], 1.0);
                _25795[_29819] = fast::max(_25795[_29819], 6.099999882280826568603515625e-05);
                _29819++;
                continue;
            }
            float2 _19441 = (_19150 + _3269) + r_dilated_motion_vectors.read(uint2(_30759), 0).xy;
            float _19502 = _19441.x;
            bool _19503 = _19502 >= 0.0;
            bool _19509;
            if (_19503)
            {
                _19509 = _19502 <= 1.0;
            }
            else
            {
                _19509 = _19503;
            }
            bool _19521;
            if (_19509)
            {
                float _19512 = _19441.y;
                bool _19513 = _19512 >= 0.0;
                bool _19519;
                if (_19513)
                {
                    _19519 = _19512 <= 1.0;
                }
                else
                {
                    _19519 = _19513;
                }
                _19521 = _19519;
            }
            else
            {
                _19521 = _19509;
            }
            spvUnsafeArray<float, 5> _28029;
            if (_19521)
            {
                int2 _19453 = int2(floor(_19441 * _3268));
                for (int _29820 = 0; _29820 < 5; )
                {
                    int2 _19543 = _19453 + _1002[_29820];
                    float4 _19595 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _19596 = _19595.x;
                    _28029[_29820] = (r_previous_luma.read(uint2(int2(max(0, min(_19543.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_19543.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_19596 == 0.0) ? 1.0 : _19596);
                    _28029[_29820] = powr(_28029[_29820], 1.0);
                    _28029[_29820] = fast::max(_28029[_29820], 6.099999882280826568603515625e-05);
                    _29820++;
                    continue;
                }
            }
            float _29824;
            if (_19521)
            {
                float _19875 = fast::min(_25795[0], _25795[3]);
                float _19880 = fast::max(_25795[0], _25795[3]);
                float _19885 = fast::min(_25795[1], _25795[4]);
                float _19890 = fast::max(_25795[1], _25795[4]);
                float _19895 = fast::min(_19875, _25795[2]);
                float _19900 = fast::max(_19875, _25795[2]);
                float _19905 = fast::min(_19885, _19880);
                float _19910 = fast::max(_19885, _19880);
                float _19920 = fast::max(_19895, _19905);
                float _19925 = fast::min(_19900, _19890);
                float _19930 = fast::max(_19900, _19890);
                float _19940 = fast::max(_19920, _19925);
                float _19945 = fast::min(_19910, _19930);
                spvUnsafeArray<float, 5> _28012 = spvUnsafeArray<float, 5>({ fast::min(_19895, _19905), fast::min(_19920, _19925), fast::min(_19940, _19945), fast::max(_19940, _19945), fast::max(_19910, _19930) });
                spvUnsafeArray<float, 5> _25807 = _28012;
                float _20128 = fast::min(_28029[0], _28029[3]);
                float _20133 = fast::max(_28029[0], _28029[3]);
                float _20138 = fast::min(_28029[1], _28029[4]);
                float _20143 = fast::max(_28029[1], _28029[4]);
                float _20148 = fast::min(_20128, _28029[2]);
                float _20153 = fast::max(_20128, _28029[2]);
                float _20158 = fast::min(_20138, _20133);
                float _20163 = fast::max(_20138, _20133);
                float _20173 = fast::max(_20148, _20158);
                float _20178 = fast::min(_20153, _20143);
                float _20183 = fast::max(_20153, _20143);
                float _20193 = fast::max(_20173, _20178);
                float _20198 = fast::min(_20163, _20183);
                spvUnsafeArray<float, 5> _28028 = spvUnsafeArray<float, 5>({ fast::min(_20148, _20158), fast::min(_20173, _20178), fast::min(_20193, _20198), fast::max(_20193, _20198), fast::max(_20163, _20183) });
                spvUnsafeArray<float, 5> _25814 = _28028;
                float _29823;
                if (fast::min(_25807[4], _25814[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29822;
                    _29822 = 65503.0;
                    float _30581;
                    int _30701;
                    int _30702;
                    for (int _29821 = 0, _30311 = 0, _30312 = 0; (_29821 < 5) && (_29822 < 65504.0); _30312 = _30702, _30311 = _30701, _29822 = _30581, _29821++)
                    {
                        float _19652 = _25807[_30311] - _25814[_30312];
                        if (abs(_19652) > 6.099999882280826568603515625e-05)
                        {
                            float _20241 = fast::max(_25807[_30311], _25814[_30312]);
                            float _30313;
                            if (_20241 != 0.0)
                            {
                                _30313 = fast::min(_25807[_30311], _25814[_30312]) / _20241;
                            }
                            else
                            {
                                _30313 = 0.0;
                            }
                            float _19667 = sign(_19652) * (1.0 - _30313);
                            int _19685 = _30311 + int(_25807[_30311] < _25814[_30312]);
                            _30702 = _30312 + int(_25807[_19685] >= _25814[_30312]);
                            _30701 = _19685;
                            _30581 = (abs(_19667) < abs(_29822)) ? _19667 : _29822;
                        }
                        else
                        {
                            _30702 = _30312;
                            _30701 = _30311;
                            _30581 = 65504.0;
                        }
                    }
                    _29823 = _29822;
                }
                else
                {
                    _29823 = 65503.0;
                }
                _29824 = _29823 * float(_29823 < 65503.0);
            }
            else
            {
                _29824 = 0.0;
            }
            float4 _29420 = float4(0.0);
            _29420.x = _29824;
            float _29831;
            if (_29824 != 0.0)
            {
                _29831 = sign(_29824);
            }
            else
            {
                _29831 = 0.0;
            }
            _29420.y = _29831;
            _29420.z = 1.0;
            int2 _20263 = int2(float2(int2(_2760 + uint2(1u))));
            int2 _30760 = int2(max(0, min(_20263.x, _3020)), max(0, min(_20263.y, _3028)));
            float2 _20274 = (float2(_30760) + float2(0.5)) / _2981;
            int2 _20410 = int2(floor((_20274 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25643;
            for (int _29833 = 0; _29833 < 5; )
            {
                int2 _20474 = _20410 + _1002[_29833];
                float4 _20522 = r_input_exposure.read(uint2(int2(0)), 0);
                float _20523 = _20522.x;
                _25643[_29833] = r_current_luma.read(uint2(int2(max(0, min(_20474.x, _3020)), max(0, min(_20474.y, _3028)))), 0).x * ((_20523 == 0.0) ? 1.0 : _20523);
                _25643[_29833] = powr(_25643[_29833], 1.0);
                _25643[_29833] = fast::max(_25643[_29833], 6.099999882280826568603515625e-05);
                _29833++;
                continue;
            }
            float2 _20565 = (_20274 + _3269) + r_dilated_motion_vectors.read(uint2(_30760), 0).xy;
            float _20626 = _20565.x;
            bool _20627 = _20626 >= 0.0;
            bool _20633;
            if (_20627)
            {
                _20633 = _20626 <= 1.0;
            }
            else
            {
                _20633 = _20627;
            }
            bool _20645;
            if (_20633)
            {
                float _20636 = _20565.y;
                bool _20637 = _20636 >= 0.0;
                bool _20643;
                if (_20637)
                {
                    _20643 = _20636 <= 1.0;
                }
                else
                {
                    _20643 = _20637;
                }
                _20645 = _20643;
            }
            else
            {
                _20645 = _20633;
            }
            spvUnsafeArray<float, 5> _27985;
            if (_20645)
            {
                int2 _20577 = int2(floor(_20565 * _3268));
                for (int _29834 = 0; _29834 < 5; )
                {
                    int2 _20667 = _20577 + _1002[_29834];
                    float4 _20719 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _20720 = _20719.x;
                    _27985[_29834] = (r_previous_luma.read(uint2(int2(max(0, min(_20667.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_20667.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_20720 == 0.0) ? 1.0 : _20720);
                    _27985[_29834] = powr(_27985[_29834], 1.0);
                    _27985[_29834] = fast::max(_27985[_29834], 6.099999882280826568603515625e-05);
                    _29834++;
                    continue;
                }
            }
            float _29838;
            if (_20645)
            {
                float _20999 = fast::min(_25643[0], _25643[3]);
                float _21004 = fast::max(_25643[0], _25643[3]);
                float _21009 = fast::min(_25643[1], _25643[4]);
                float _21014 = fast::max(_25643[1], _25643[4]);
                float _21019 = fast::min(_20999, _25643[2]);
                float _21024 = fast::max(_20999, _25643[2]);
                float _21029 = fast::min(_21009, _21004);
                float _21034 = fast::max(_21009, _21004);
                float _21044 = fast::max(_21019, _21029);
                float _21049 = fast::min(_21024, _21014);
                float _21054 = fast::max(_21024, _21014);
                float _21064 = fast::max(_21044, _21049);
                float _21069 = fast::min(_21034, _21054);
                spvUnsafeArray<float, 5> _27968 = spvUnsafeArray<float, 5>({ fast::min(_21019, _21029), fast::min(_21044, _21049), fast::min(_21064, _21069), fast::max(_21064, _21069), fast::max(_21034, _21054) });
                spvUnsafeArray<float, 5> _25655 = _27968;
                float _21252 = fast::min(_27985[0], _27985[3]);
                float _21257 = fast::max(_27985[0], _27985[3]);
                float _21262 = fast::min(_27985[1], _27985[4]);
                float _21267 = fast::max(_27985[1], _27985[4]);
                float _21272 = fast::min(_21252, _27985[2]);
                float _21277 = fast::max(_21252, _27985[2]);
                float _21282 = fast::min(_21262, _21257);
                float _21287 = fast::max(_21262, _21257);
                float _21297 = fast::max(_21272, _21282);
                float _21302 = fast::min(_21277, _21267);
                float _21307 = fast::max(_21277, _21267);
                float _21317 = fast::max(_21297, _21302);
                float _21322 = fast::min(_21287, _21307);
                spvUnsafeArray<float, 5> _27984 = spvUnsafeArray<float, 5>({ fast::min(_21272, _21282), fast::min(_21297, _21302), fast::min(_21317, _21322), fast::max(_21317, _21322), fast::max(_21287, _21307) });
                spvUnsafeArray<float, 5> _25662 = _27984;
                float _29837;
                if (fast::min(_25655[4], _25662[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29836;
                    _29836 = 65503.0;
                    float _30584;
                    int _30699;
                    int _30700;
                    for (int _29835 = 0, _30299 = 0, _30300 = 0; (_29835 < 5) && (_29836 < 65504.0); _30300 = _30700, _30299 = _30699, _29836 = _30584, _29835++)
                    {
                        float _20776 = _25655[_30299] - _25662[_30300];
                        if (abs(_20776) > 6.099999882280826568603515625e-05)
                        {
                            float _21365 = fast::max(_25655[_30299], _25662[_30300]);
                            float _30301;
                            if (_21365 != 0.0)
                            {
                                _30301 = fast::min(_25655[_30299], _25662[_30300]) / _21365;
                            }
                            else
                            {
                                _30301 = 0.0;
                            }
                            float _20791 = sign(_20776) * (1.0 - _30301);
                            int _20809 = _30299 + int(_25655[_30299] < _25662[_30300]);
                            _30700 = _30300 + int(_25655[_20809] >= _25662[_30300]);
                            _30699 = _20809;
                            _30584 = (abs(_20791) < abs(_29836)) ? _20791 : _29836;
                        }
                        else
                        {
                            _30700 = _30300;
                            _30699 = _30299;
                            _30584 = 65504.0;
                        }
                    }
                    _29837 = _29836;
                }
                else
                {
                    _29837 = 65503.0;
                }
                _29838 = _29837 * float(_29837 < 65503.0);
            }
            else
            {
                _29838 = 0.0;
            }
            float4 _29454 = float4(0.0);
            _29454.x = _29838;
            float _29845;
            if (_29838 != 0.0)
            {
                _29845 = sign(_29838);
            }
            else
            {
                _29845 = 0.0;
            }
            _29454.y = _29845;
            _29454.z = 1.0;
            float4 _21380 = (((_29352 + _29386) + _29420) + _29454) * 0.25;
            rw_spd_mip0.write(float4(_21380.xy, 0.0, 0.0), uint2((_2648 + int2(_2684, _2720))));
            if (cbSPD.mips <= 1u)
            {
                break;
            }
            float4 _21467 = spvQuadSwap(_7460, 0u);
            float4 _21469 = spvQuadSwap(_7460, 1u);
            float4 _21471 = spvQuadSwap(_7460, 2u);
            float4 _21486 = (((_7460 + _21467) + _21469) + _21471) * 0.25;
            float4 _21499 = spvQuadSwap(_12100, 0u);
            float4 _21501 = spvQuadSwap(_12100, 1u);
            float4 _21503 = spvQuadSwap(_12100, 2u);
            float4 _21518 = (((_12100 + _21499) + _21501) + _21503) * 0.25;
            float4 _21531 = spvQuadSwap(_16740, 0u);
            float4 _21533 = spvQuadSwap(_16740, 1u);
            float4 _21535 = spvQuadSwap(_16740, 2u);
            float4 _21550 = (((_16740 + _21531) + _21533) + _21535) * 0.25;
            float4 _21563 = spvQuadSwap(_21380, 0u);
            float4 _21565 = spvQuadSwap(_21380, 1u);
            float4 _21567 = spvQuadSwap(_21380, 2u);
            float4 _21582 = (((_21380 + _21563) + _21565) + _21567) * 0.25;
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2796 = int2(_2397 * uint2(16u));
                uint _2798 = _2447 / 2u;
                int _2799 = int(_2798);
                uint _2801 = _2453 / 2u;
                int _2802 = int(_2801);
                float _21613 = _21486.x;
                rw_spd_mip1.write(float4(_21613, _21486.y, 0.0, 0.0), uint2((_2796 + int2(_2799, _2802))));
                spdIntermediateR[_2798][_2801] = _21613;
                spdIntermediateG[_2798][_2801] = _21486.y;
                spdIntermediateB[_2798][_2801] = _21486.z;
                spdIntermediateA[_2798][_2801] = _21486.w;
                uint _2822 = _2798 + 8u;
                int _2823 = int(_2822);
                float _21708 = _21518.x;
                rw_spd_mip1.write(float4(_21708, _21518.y, 0.0, 0.0), uint2((_2796 + int2(_2823, _2802))));
                spdIntermediateR[_2822][_2801] = _21708;
                spdIntermediateG[_2822][_2801] = _21518.y;
                spdIntermediateB[_2822][_2801] = _21518.z;
                spdIntermediateA[_2822][_2801] = _21518.w;
                uint _2850 = _2801 + 8u;
                int _2851 = int(_2850);
                float _21803 = _21550.x;
                rw_spd_mip1.write(float4(_21803, _21550.y, 0.0, 0.0), uint2((_2796 + int2(_2799, _2851))));
                spdIntermediateR[_2798][_2850] = _21803;
                spdIntermediateG[_2798][_2850] = _21550.y;
                spdIntermediateB[_2798][_2850] = _21550.z;
                spdIntermediateA[_2798][_2850] = _21550.w;
                float _21898 = _21582.x;
                rw_spd_mip1.write(float4(_21898, _21582.y, 0.0, 0.0), uint2((_2796 + int2(_2823, _2851))));
                spdIntermediateR[_2822][_2850] = _21898;
                spdIntermediateG[_2822][_2850] = _21582.y;
                spdIntermediateB[_2822][_2850] = _21582.z;
                spdIntermediateA[_2822][_2850] = _21582.w;
            }
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _22097 = spdIntermediateR[_2447][_2453];
            float _22101 = spdIntermediateG[_2447][_2453];
            float _22105 = spdIntermediateB[_2447][_2453];
            float4 _22110 = float4(_22097, _22101, _22105, spdIntermediateA[_2447][_2453]);
            float4 _22123 = spvQuadSwap(_22110, 0u);
            float4 _22125 = spvQuadSwap(_22110, 1u);
            float4 _22127 = spvQuadSwap(_22110, 2u);
            float4 _22142 = (((_22110 + _22123) + _22125) + _22127) * 0.25;
            bool _22065 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_22065)
            {
                uint _22075 = _2453 / 2u;
                float _22183 = _22142.x;
                rw_spd_mip2.write(float4(_22183, _22142.y, 0.0, 0.0), uint2((int2(_2397 * uint2(8u)) + int2(int(_2447 / 2u), int(_22075)))));
                uint _22087 = _2447 + (_22075 % 2u);
                spdIntermediateR[_22087][_2453] = _22183;
                spdIntermediateG[_22087][_2453] = _22142.y;
                spdIntermediateB[_22087][_2453] = _22142.z;
                spdIntermediateA[_22087][_2453] = _22142.w;
            }
            if (cbSPD.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _22258 = _2638 + (_2453 % 2u);
                float _22300 = spdIntermediateR[_22258][_2641];
                float _22304 = spdIntermediateG[_22258][_2641];
                float _22308 = spdIntermediateB[_22258][_2641];
                float4 _22313 = float4(_22300, _22304, _22308, spdIntermediateA[_22258][_2641]);
                float4 _22326 = spvQuadSwap(_22313, 0u);
                float4 _22328 = spvQuadSwap(_22313, 1u);
                float4 _22330 = spvQuadSwap(_22313, 2u);
                float4 _22345 = (((_22313 + _22326) + _22328) + _22330) * 0.25;
                if (_22065)
                {
                    uint _22276 = _2453 / 2u;
                    float _22396 = _22345.x;
                    rw_spd_mip3.write(float4(_22396, _22345.y, 0.0, 0.0), uint2((int2(_2397 * uint2(4u)) + int2(int(_2447 / 2u), int(_22276)))));
                    uint _22288 = _2638 + _22276;
                    spdIntermediateR[_22288][_2641] = _22396;
                    spdIntermediateG[_22288][_2641] = _22345.y;
                    spdIntermediateB[_22288][_2641] = _22345.z;
                    spdIntermediateA[_22288][_2641] = _22345.w;
                }
            }
            if (cbSPD.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _22460 = (_2447 * 4u) + _2453;
                uint _22462 = _2453 * 4u;
                float _22499 = spdIntermediateR[_22460][_22462];
                float _22503 = spdIntermediateG[_22460][_22462];
                float _22507 = spdIntermediateB[_22460][_22462];
                float4 _22512 = float4(_22499, _22503, _22507, spdIntermediateA[_22460][_22462]);
                float4 _22525 = spvQuadSwap(_22512, 0u);
                float4 _22527 = spvQuadSwap(_22512, 1u);
                float4 _22529 = spvQuadSwap(_22512, 2u);
                float4 _22544 = (((_22512 + _22525) + _22527) + _22529) * 0.25;
                if (_22065)
                {
                    uint _22475 = _2447 / 2u;
                    float _22605 = _22544.x;
                    rw_spd_mip4.write(float4(_22605, _22544.y, 0.0, 0.0), uint2((int2(_2397 * uint2(2u)) + int2(int(_22475), int(_2453 / 2u)))));
                    uint _22489 = _22475 + _2453;
                    spdIntermediateR[_22489][0u] = _22605;
                    spdIntermediateG[_22489][0u] = _22544.y;
                    spdIntermediateB[_22489][0u] = _22544.z;
                    spdIntermediateA[_22489][0u] = _22544.w;
                }
            }
            if (cbSPD.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _22687 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _22700 = spvQuadSwap(_22687, 0u);
                float4 _22702 = spvQuadSwap(_22687, 1u);
                float4 _22704 = spvQuadSwap(_22687, 2u);
                if (_22065)
                {
                    rw_spd_mip5.write(float4(((((_22687 + _22700) + _22702) + _22704) * 0.25).xy, 0.0, 0.0), uint2(int2(_2397)));
                }
            }
            break;
        } while(false);
        if (cbSPD.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _22815 = atomic_fetch_add_explicit((volatile device atomic_uint*)&_620.spdCounterValue, 1u, memory_order_relaxed);
            spdCounter = _22815;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbSPD.numWorkGroups - 1u))
        {
            break;
        }
        uint _22871;
        uint _22875;
        uint _22824 = atomic_exchange_explicit((volatile device atomic_uint*)&_620.spdCounterValue, 0u, memory_order_relaxed);
        do
        {
            _22871 = _2447 * 4u;
            int _22873 = int(_22871);
            _22875 = _2453 * 4u;
            int _22877 = int(_22875);
            int2 _22878 = int2(_22873, _22877);
            uint2 _22889 = uint2(_22878);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int _22899 = int(_22871 + 2u);
            int2 _22904 = int2(_22899, _22877);
            uint2 _22915 = uint2(_22904);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int _22929 = int(_22875 + 2u);
            int2 _22930 = int2(_22873, _22929);
            uint2 _22941 = uint2(_22930);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int2 _22956 = int2(_22899, _22929);
            uint2 _22967 = uint2(_22956);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            if (cbSPD.mips <= 7u)
            {
                break;
            }
            float4 _24588 = ((((((float4(rw_spd_mip5.read(uint2(_22878)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25) + ((((float4(rw_spd_mip5.read(uint2(_22904)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25)) + ((((float4(rw_spd_mip5.read(uint2(_22930)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25)) + ((((float4(rw_spd_mip5.read(uint2(_22956)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25);
            float4 _24589 = _24588 * 0.25;
            spdIntermediateR[_2447][_2453] = _24589.x;
            spdIntermediateG[_2447][_2453] = _24589.y;
            spdIntermediateB[_2447][_2453] = _24589.z;
            spdIntermediateA[_2447][_2453] = _24589.w;
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _24819 = spdIntermediateR[_2447][_2453];
            float _24823 = spdIntermediateG[_2447][_2453];
            float _24827 = spdIntermediateB[_2447][_2453];
            float4 _24832 = float4(_24819, _24823, _24827, spdIntermediateA[_2447][_2453]);
            float4 _24845 = spvQuadSwap(_24832, 0u);
            float4 _24847 = spvQuadSwap(_24832, 1u);
            float4 _24849 = spvQuadSwap(_24832, 2u);
            float4 _24864 = (((_24832 + _24845) + _24847) + _24849) * 0.25;
            bool _24787 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_24787)
            {
                uint _24809 = _2447 + ((_2453 / 2u) % 2u);
                spdIntermediateR[_24809][_2453] = _24864.x;
                spdIntermediateG[_24809][_2453] = _24864.y;
                spdIntermediateB[_24809][_2453] = _24864.z;
                spdIntermediateA[_24809][_2453] = _24864.w;
            }
            if (cbSPD.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _24980 = _2638 + (_2453 % 2u);
                float _25022 = spdIntermediateR[_24980][_2641];
                float _25026 = spdIntermediateG[_24980][_2641];
                float _25030 = spdIntermediateB[_24980][_2641];
                float4 _25035 = float4(_25022, _25026, _25030, spdIntermediateA[_24980][_2641]);
                float4 _25048 = spvQuadSwap(_25035, 0u);
                float4 _25050 = spvQuadSwap(_25035, 1u);
                float4 _25052 = spvQuadSwap(_25035, 2u);
                float4 _25067 = (((_25035 + _25048) + _25050) + _25052) * 0.25;
                if (_24787)
                {
                    uint _25010 = _2638 + (_2453 / 2u);
                    spdIntermediateR[_25010][_2641] = _25067.x;
                    spdIntermediateG[_25010][_2641] = _25067.y;
                    spdIntermediateB[_25010][_2641] = _25067.z;
                    spdIntermediateA[_25010][_2641] = _25067.w;
                }
            }
            if (cbSPD.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _25182 = _22871 + _2453;
                float _25221 = spdIntermediateR[_25182][_22875];
                float _25225 = spdIntermediateG[_25182][_22875];
                float _25229 = spdIntermediateB[_25182][_22875];
                float4 _25234 = float4(_25221, _25225, _25229, spdIntermediateA[_25182][_22875]);
                float4 _25247 = spvQuadSwap(_25234, 0u);
                float4 _25249 = spvQuadSwap(_25234, 1u);
                float4 _25251 = spvQuadSwap(_25234, 2u);
                float4 _25266 = (((_25234 + _25247) + _25249) + _25251) * 0.25;
                if (_24787)
                {
                    uint _25211 = (_2447 / 2u) + _2453;
                    spdIntermediateR[_25211][0u] = _25266.x;
                    spdIntermediateG[_25211][0u] = _25266.y;
                    spdIntermediateB[_25211][0u] = _25266.z;
                    spdIntermediateA[_25211][0u] = _25266.w;
                }
            }
            if (cbSPD.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _25409 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
            }
            break;
        } while(false);
        break;
    } while(false);
}

)FZMSL",
            256, 1, 1, srv, uav, cb, 4, 7, 2
        };
        return &shader;
    }
    default: return nullptr;
    }
}
