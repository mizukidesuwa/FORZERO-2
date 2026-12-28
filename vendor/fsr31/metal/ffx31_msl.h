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
    const Ffx31Binding *srvBuffer, *uavBuffer;
    uint32_t srvBufferCount, uavBufferCount;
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
            8, 8, 1, srv, uav, cb, 7, 3, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 7, 2, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 2, 1, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 4, 1, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 5, 2, 1, nullptr, nullptr, 0, 0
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
            256, 1, 1, srv, uav, cb, 2, 4, 2, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 3, 5, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 9, 3, 1, nullptr, nullptr, 0, 0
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
            64, 1, 1, srv, uav, cb, 2, 1, 1, nullptr, nullptr, 0, 0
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
            8, 8, 1, srv, uav, cb, 1, 1, 1, nullptr, nullptr, 0, 0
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
            256, 1, 1, srv, uav, cb, 4, 7, 2, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    default: return nullptr;
    }
}

#include <FidelityFX/host/ffx_opticalflow.h>
#include <FidelityFX/host/ffx_frameinterpolation.h>
inline const Ffx31Shader* ffx31_shader(uint32_t effect, uint32_t pass) {
    if (effect == FFX_EFFECT_FSR3UPSCALER) return ffx31_shader(pass);
    if (effect == FFX_EFFECT_OPTICALFLOW) switch (pass) {
    case FFX_OPTICALFLOW_PASS_PREPARE_LUMA: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_color", 0, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_input", 1, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbOF", 2, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(16u, 16u, 1u);

kernel void main0(constant cbOF_t& cbOF [[buffer(2)]], texture2d<float> r_input_color [[texture(0)]], texture2d<uint, access::write> rw_optical_flow_input [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _376 = int2(gl_GlobalInvocationID.xy);
    for (int _712 = 0; _712 < 2; _712++)
    {
        for (int _713 = 0; _713 < 2; _713++)
        {
            int2 _423 = (_376 * int2(2)) + int2(_713, _712);
            float4 _479 = r_input_color.read(uint2(_423), 0);
            float3 _428 = _479.xyz;
            float _717;
            if (cbOF.backbufferTransferFunction == 0u)
            {
                _717 = ((0.2125999927520751953125 * _479.x) + (0.715200006961822509765625 * _479.y)) + (0.072200000286102294921875 * _479.z);
            }
            else
            {
                float _718;
                if (cbOF.backbufferTransferFunction == 1u)
                {
                    float3 _527 = powr(_428, float3(0.01268330030143260955810546875));
                    float3 _513 = powr(fast::clamp(_527 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _527)), float3(6.277390003204345703125)) * (10000.0 / cbOF.minMaxLuminance.y);
                    float _589 = ((0.2626999914646148681640625 * _513.x) + (0.677999973297119140625 * _513.y)) + (0.0593000017106533050537109375 * _513.z);
                    float _716;
                    if (_589 <= 0.008856452070176601409912109375)
                    {
                        _716 = _589 * 903.29632568359375;
                    }
                    else
                    {
                        _716 = (powr(_589, 0.3333333432674407958984375) * 116.0) - 16.0;
                    }
                    _718 = _716 * 0.00999999977648258209228515625;
                }
                else
                {
                    float _719;
                    if (cbOF.backbufferTransferFunction == 2u)
                    {
                        float3 _651 = (_428 - float3(cbOF.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbOF.minMaxLuminance.y - cbOF.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        float _673 = ((0.2125999927520751953125 * _651.x) + (0.715200006961822509765625 * _651.y)) + (0.072200000286102294921875 * _651.z);
                        float _715;
                        if (_673 <= 0.008856452070176601409912109375)
                        {
                            _715 = _673 * 903.29632568359375;
                        }
                        else
                        {
                            _715 = (powr(_673, 0.3333333432674407958984375) * 116.0) - 16.0;
                        }
                        _719 = _715 * 0.00999999977648258209228515625;
                    }
                    else
                    {
                        _719 = 0.0;
                    }
                    _718 = _719;
                }
                _717 = _718;
            }
            rw_optical_flow_input.write(uint4(uint(_717 * 255.0), 0u, 0u, 0u), uint2(_423));
        }
    }
}

)FZMSL",
            16, 16, 1, srv, uav, cb, 1, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_GENERATE_OPTICAL_FLOW_INPUT_PYRAMID: {
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_input", 0, false},
            {L"rw_optical_flow_input_level_1", 1, false},
            {L"rw_optical_flow_input_level_2", 2, false},
            {L"rw_optical_flow_input_level_3", 3, false},
            {L"rw_optical_flow_input_level_4", 4, false},
            {L"rw_optical_flow_input_level_5", 5, false},
            {L"rw_optical_flow_input_level_6", 6, false},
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

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(texture2d<uint> rw_optical_flow_input [[texture(0)]], texture2d<uint, access::write> rw_optical_flow_input_level_1 [[texture(1)]], texture2d<uint, access::write> rw_optical_flow_input_level_2 [[texture(2)]], texture2d<uint, access::write> rw_optical_flow_input_level_3 [[texture(3)]], texture2d<uint, access::write> rw_optical_flow_input_level_4 [[texture(4)]], texture2d<uint, access::write> rw_optical_flow_input_level_5 [[texture(5)]], texture2d<uint, access::write> rw_optical_flow_input_level_6 [[texture(6)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint _1535 = gl_LocalInvocationIndex % 64u;
    uint _1543 = insert_bits(extract_bits(_1535, uint(2), uint(3)), _1535, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
    uint _1549 = insert_bits(extract_bits(_1535, uint(3), uint(3)), extract_bits(_1535, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
    int2 _1732 = int2(gl_WorkGroupID.xy * uint2(64u));
    uint _1734 = _1543 * 2u;
    int _1735 = int(_1734);
    uint _1737 = _1549 * 2u;
    int _1738 = int(_1737);
    int2 _1740 = _1732 + int2(_1735, _1738);
    int2 _1744 = int2(gl_WorkGroupID.xy * uint2(32u));
    int _1746 = int(_1543);
    int _1748 = int(_1549);
    uint2 _1752 = uint2(_1740);
    float4 _2124 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1740)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2124.x), 0u, 0u, 0u), uint2((_1744 + int2(_1746, _1748))));
    int _1768 = int(_1734 + 32u);
    int2 _1773 = _1732 + int2(_1768, _1738);
    int _1780 = int(_1543 + 16u);
    uint2 _1786 = uint2(_1773);
    float4 _2298 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1773)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2298.x), 0u, 0u, 0u), uint2((_1744 + int2(_1780, _1748))));
    int _1805 = int(_1737 + 32u);
    int2 _1807 = _1732 + int2(_1735, _1805);
    int _1816 = int(_1549 + 16u);
    uint2 _1820 = uint2(_1807);
    float4 _2472 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1807)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2472.x), 0u, 0u, 0u), uint2((_1744 + int2(_1746, _1816))));
    int2 _1842 = _1732 + int2(_1768, _1805);
    uint2 _1856 = uint2(_1842);
    float4 _2646 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1842)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2646.x), 0u, 0u, 0u), uint2((_1744 + int2(_1780, _1816))));
    float4 _2699 = spvQuadSwap(_2124, 0u);
    float4 _2701 = spvQuadSwap(_2124, 1u);
    float4 _2703 = spvQuadSwap(_2124, 2u);
    float4 _2718 = (((_2124 + _2699) + _2701) + _2703) * 0.25;
    float4 _2731 = spvQuadSwap(_2298, 0u);
    float4 _2733 = spvQuadSwap(_2298, 1u);
    float4 _2735 = spvQuadSwap(_2298, 2u);
    float4 _2750 = (((_2298 + _2731) + _2733) + _2735) * 0.25;
    float4 _2763 = spvQuadSwap(_2472, 0u);
    float4 _2765 = spvQuadSwap(_2472, 1u);
    float4 _2767 = spvQuadSwap(_2472, 2u);
    float4 _2782 = (((_2472 + _2763) + _2765) + _2767) * 0.25;
    float4 _2814 = (((_2646 + spvQuadSwap(_2646, 0u)) + spvQuadSwap(_2646, 1u)) + spvQuadSwap(_2646, 2u)) * 0.25;
    bool _1887 = (gl_LocalInvocationIndex % 4u) == 0u;
    if (_1887)
    {
        int2 _1892 = int2(gl_WorkGroupID.xy * uint2(16u));
        uint _1894 = _1543 / 2u;
        int _1895 = int(_1894);
        uint _1897 = _1549 / 2u;
        int _1898 = int(_1897);
        float _2822 = _2718.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2822), 0u, 0u, 0u), uint2((_1892 + int2(_1895, _1898))));
        spdIntermediateR[_1894][_1897] = _2822;
        spdIntermediateG[_1894][_1897] = _2718.y;
        spdIntermediateB[_1894][_1897] = _2718.z;
        spdIntermediateA[_1894][_1897] = _2718.w;
        uint _1918 = _1894 + 8u;
        int _1919 = int(_1918);
        float _2883 = _2750.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2883), 0u, 0u, 0u), uint2((_1892 + int2(_1919, _1898))));
        spdIntermediateR[_1918][_1897] = _2883;
        spdIntermediateG[_1918][_1897] = _2750.y;
        spdIntermediateB[_1918][_1897] = _2750.z;
        spdIntermediateA[_1918][_1897] = _2750.w;
        uint _1946 = _1897 + 8u;
        int _1947 = int(_1946);
        float _2944 = _2782.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2944), 0u, 0u, 0u), uint2((_1892 + int2(_1895, _1947))));
        spdIntermediateR[_1894][_1946] = _2944;
        spdIntermediateG[_1894][_1946] = _2782.y;
        spdIntermediateB[_1894][_1946] = _2782.z;
        spdIntermediateA[_1894][_1946] = _2782.w;
        float _3005 = _2814.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_3005), 0u, 0u, 0u), uint2((_1892 + int2(_1919, _1947))));
        spdIntermediateR[_1918][_1946] = _3005;
        spdIntermediateG[_1918][_1946] = _2814.y;
        spdIntermediateB[_1918][_1946] = _2814.z;
        spdIntermediateA[_1918][_1946] = _2814.w;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    float _3193 = spdIntermediateR[_1543][_1549];
    float _3197 = spdIntermediateG[_1543][_1549];
    float _3201 = spdIntermediateB[_1543][_1549];
    float4 _3206 = float4(_3193, _3197, _3201, spdIntermediateA[_1543][_1549]);
    float4 _3219 = spvQuadSwap(_3206, 0u);
    float4 _3221 = spvQuadSwap(_3206, 1u);
    float4 _3223 = spvQuadSwap(_3206, 2u);
    float4 _3238 = (((_3206 + _3219) + _3221) + _3223) * 0.25;
    if (_1887)
    {
        uint _3171 = _1549 / 2u;
        float _3246 = _3238.x;
        rw_optical_flow_input_level_3.write(uint4(uint(_3246), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(8u)) + int2(int(_1543 / 2u), int(_3171)))));
        uint _3183 = _1543 + (_3171 % 2u);
        spdIntermediateR[_3183][_1549] = _3246;
        spdIntermediateG[_3183][_1549] = _3238.y;
        spdIntermediateB[_3183][_1549] = _3238.z;
        spdIntermediateA[_3183][_1549] = _3238.w;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 64u)
    {
        uint _3320 = _1734 + (_1549 % 2u);
        float _3362 = spdIntermediateR[_3320][_1737];
        float _3366 = spdIntermediateG[_3320][_1737];
        float _3370 = spdIntermediateB[_3320][_1737];
        float4 _3375 = float4(_3362, _3366, _3370, spdIntermediateA[_3320][_1737]);
        float4 _3388 = spvQuadSwap(_3375, 0u);
        float4 _3390 = spvQuadSwap(_3375, 1u);
        float4 _3392 = spvQuadSwap(_3375, 2u);
        float4 _3407 = (((_3375 + _3388) + _3390) + _3392) * 0.25;
        if (_1887)
        {
            uint _3338 = _1549 / 2u;
            float _3415 = _3407.x;
            rw_optical_flow_input_level_4.write(uint4(uint(_3415), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(4u)) + int2(int(_1543 / 2u), int(_3338)))));
            uint _3350 = _1734 + _3338;
            spdIntermediateR[_3350][_1737] = _3415;
            spdIntermediateG[_3350][_1737] = _3407.y;
            spdIntermediateB[_3350][_1737] = _3407.z;
            spdIntermediateA[_3350][_1737] = _3407.w;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 16u)
    {
        uint _3488 = (_1543 * 4u) + _1549;
        uint _3490 = _1549 * 4u;
        float _3527 = spdIntermediateR[_3488][_3490];
        float _3531 = spdIntermediateG[_3488][_3490];
        float _3535 = spdIntermediateB[_3488][_3490];
        float4 _3540 = float4(_3527, _3531, _3535, spdIntermediateA[_3488][_3490]);
        float4 _3553 = spvQuadSwap(_3540, 0u);
        float4 _3555 = spvQuadSwap(_3540, 1u);
        float4 _3557 = spvQuadSwap(_3540, 2u);
        float4 _3572 = (((_3540 + _3553) + _3555) + _3557) * 0.25;
        if (_1887)
        {
            uint _3503 = _1543 / 2u;
            float _3580 = _3572.x;
            rw_optical_flow_input_level_5.write(uint4(uint(_3580), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(2u)) + int2(int(_3503), int(_1549 / 2u)))));
            uint _3517 = _3503 + _1549;
            spdIntermediateR[_3517][0u] = _3580;
            spdIntermediateG[_3517][0u] = _3572.y;
            spdIntermediateB[_3517][0u] = _3572.z;
            spdIntermediateA[_3517][0u] = _3572.w;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 4u)
    {
        float4 _3681 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
        float4 _3694 = spvQuadSwap(_3681, 0u);
        float4 _3696 = spvQuadSwap(_3681, 1u);
        float4 _3698 = spvQuadSwap(_3681, 2u);
        if (_1887)
        {
            rw_optical_flow_input_level_6.write(uint4(uint(((((_3681 + _3694) + _3696) + _3698) * 0.25).x), 0u, 0u, 0u), uint2(int2(gl_WorkGroupID.xy)));
        }
    }
}

)FZMSL",
            256, 1, 1, nullptr, uav, nullptr, 0, 7, 0, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_GENERATE_SCD_HISTOGRAM: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_input", 0, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_scd_histogram", 1, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbOF", 2, true},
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

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

struct rw_optical_flow_scd_histogram
{
    uint rw_optical_flow_scd_histogram_data[2304];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(32u, 8u, 1u);

kernel void main0(device rw_optical_flow_scd_histogram& _78 [[buffer(1)]], constant cbOF_t& cbOF [[buffer(2)]], texture2d<uint> r_optical_flow_input [[texture(0)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<uint, 2560> scdBuffer;
    int3 _315 = int3(gl_GlobalInvocationID);
    int _323 = int(gl_LocalInvocationIndex);
    uint _375 = uint(cbOF.iInputLumaResolution.x) / 3u;
    uint _379 = uint(cbOF.iInputLumaResolution.y) / 3u;
    int _381 = _315.z;
    uint _382 = uint(_381);
    uint _390 = _375 * (_382 % 3u);
    uint _393 = _379 * (_382 / 3u);
    uint _399 = _393 + _379;
    uint _402 = uint(_323 * 10);
    for (int _607 = 0; _607 < 10; )
    {
        scdBuffer[_402 + uint(_607)] = 0u;
        _607++;
        continue;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    uint _422 = _390 + uint(4 * _315.x);
    if (_422 < (_390 + _375))
    {
        int2 _608;
        _608 = int2(int(_422), int(_393 + uint(_315.y)));
        for (; uint(_608.y) < _399; )
        {
            uint4 _460 = uint4(r_optical_flow_input.read(uint2(_608), 0).x, r_optical_flow_input.read(uint2((_608 + int2(1, 0))), 0).x, r_optical_flow_input.read(uint2((_608 + int2(2, 0))), 0).x, r_optical_flow_input.read(uint2((_608 + int2(3, 0))), 0).x) * uint4(10u);
            uint _463 = uint(spvSMod(_323, 10));
            uint _469 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.x + _463], 1u, memory_order_relaxed);
            uint _475 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.y + _463], 1u, memory_order_relaxed);
            uint _481 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.z + _463], 1u, memory_order_relaxed);
            uint _487 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.w + _463], 1u, memory_order_relaxed);
            int2 _601 = _608;
            _601.y = _608.y + 128;
            _608 = _601;
            continue;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    uint _610;
    _610 = 0u;
    for (int _609 = 0; _609 < 10; )
    {
        _610 += scdBuffer[_402 + uint(_609)];
        _609++;
        continue;
    }
    int _525 = int(uint(256 * _381) + gl_LocalInvocationIndex);
    do
    {
        if (any(uint2(int2(_525, 0)) >= uint2(2304u, 1u)))
        {
            break;
        }
        uint _586 = atomic_fetch_add_explicit((device atomic_uint*)&_78.rw_optical_flow_scd_histogram_data[_525], _610, memory_order_relaxed);
        break;
    } while(false);
}

)FZMSL",
            32, 8, 1, srv, uav, cb, 1, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_COMPUTE_SCD_DIVERGENCE: {
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_scd_histogram", 0, true},
            {L"rw_optical_flow_scd_previous_histogram", 1, false},
            {L"rw_optical_flow_scd_temp", 2, true},
            {L"rw_optical_flow_scd_output", 3, true},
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

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

struct rw_optical_flow_scd_histogram
{
    uint rw_optical_flow_scd_histogram_data[2304];
};

struct rw_optical_flow_scd_temp
{
    uint rw_optical_flow_scd_temp_data[3];
};

struct rw_optical_flow_scd_output
{
    uint rw_optical_flow_scd_output_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(device rw_optical_flow_scd_histogram& _168 [[buffer(0)]], device rw_optical_flow_scd_temp& _212 [[buffer(2)]], device rw_optical_flow_scd_output& _270 [[buffer(3)]], texture2d<float, access::read_write> rw_optical_flow_scd_previous_histogram [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<float, 256> sourceHistogram;
    threadgroup spvUnsafeArray<float, 256> filteredHistogram;
    threadgroup spvUnsafeArray<float, 256> tempBuffer;
    threadgroup spvUnsafeArray<float2, 256> tempBuffer2;
    bool _1581;
    int3 _967 = int3(gl_GlobalInvocationID);
    int _975 = int(gl_LocalInvocationIndex);
    int _1123 = _967.x;
    int2 _1571 = int2(_1123, 0);
    uint _2133;
    do
    {
        _1581 = any(uint2(_1571) >= uint2(2304u, 1u));
        if (_1581)
        {
            _2133 = 0u;
            break;
        }
        _2133 = _168.rw_optical_flow_scd_histogram_data[_1123];
        break;
    } while(false);
    sourceHistogram[_975] = float(_2133);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    int _1184 = _975 + 1;
    int _1193 = _975 + 2;
    int _1211 = _975 + 4;
    float _1227 = ((((((((((0.008812229149043560028076171875 * sourceHistogram[max(0, min(255, (_975 + (-5))))]) + (0.02714357711374759674072265625 * sourceHistogram[max(0, min(255, (_975 + (-4))))])) + (0.065114058554172515869140625 * sourceHistogram[max(0, min(255, (_975 + (-3))))])) + (0.12164907157421112060546875 * sourceHistogram[max(0, min(255, (_975 + (-2))))])) + (0.1769983470439910888671875 * sourceHistogram[max(0, min(255, (_975 + (-1))))])) + (0.20056541264057159423828125 * sourceHistogram[max(0, min(255, _975))])) + (0.1769983470439910888671875 * sourceHistogram[max(0, min(255, _1184))])) + (0.12164907157421112060546875 * sourceHistogram[max(0, min(255, _1193))])) + (0.065114058554172515869140625 * sourceHistogram[max(0, min(255, (_975 + 3)))])) + (0.02714357711374759674072265625 * sourceHistogram[max(0, min(255, _1211))])) + (0.008812229149043560028076171875 * sourceHistogram[max(0, min(255, (_975 + 5)))]);
    float _1229 = _1227 + 1.0;
    int _1231 = _967.y;
    if (_1231 == 0)
    {
        if (_975 == 0)
        {
            filteredHistogram[255] = 1.0;
        }
        else
        {
            filteredHistogram[_975 - 1] = _1229;
        }
    }
    else
    {
        if (_1231 == 1)
        {
            filteredHistogram[_975] = _1229;
        }
        else
        {
            if (_1231 == 2)
            {
                if (_975 == 255)
                {
                    filteredHistogram[0] = 1.0;
                }
                else
                {
                    filteredHistogram[_1184] = _1229;
                }
            }
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    tempBuffer[_975] = filteredHistogram[_975];
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1276 = _975 < 128;
    if (_1276)
    {
        tempBuffer[_975] += tempBuffer[_975 + 128];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1289 = _975 < 64;
    if (_1289)
    {
        tempBuffer[_975] += tempBuffer[_975 + 64];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1302 = _975 < 32;
    if (_1302)
    {
        tempBuffer[_975] += tempBuffer[_975 + 32];
    }
    bool _1315 = _975 < 16;
    if (_1315)
    {
        tempBuffer[_975] += tempBuffer[_975 + 16];
    }
    bool _1328 = _975 < 8;
    if (_1328)
    {
        tempBuffer[_975] += tempBuffer[_975 + 8];
    }
    bool _1341 = _975 < 4;
    if (_1341)
    {
        tempBuffer[_975] += tempBuffer[_1211];
    }
    bool _1354 = _975 < 2;
    if (_1354)
    {
        tempBuffer[_975] += tempBuffer[_1193];
    }
    if (_975 < 1)
    {
        tempBuffer[_975] += tempBuffer[_1184];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    filteredHistogram[_975] /= tempBuffer[0];
    float _1388 = filteredHistogram[_975];
    spvImageFence(rw_optical_flow_scd_previous_histogram);
    float4 _1709 = rw_optical_flow_scd_previous_histogram.read(uint2(_1571));
    float _1710 = _1709.x;
    tempBuffer2[_975] = float2(_1388 * log(_1388 / _1710), _1710 * log(_1710 / _1388));
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1276)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 128];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1289)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 64];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1302)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 32];
    }
    if (_1315)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 16];
    }
    if (_1328)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 8];
    }
    if (_1341)
    {
        tempBuffer2[_975] += tempBuffer2[_1211];
    }
    if (_1354)
    {
        tempBuffer2[_975] += tempBuffer2[_1193];
    }
    if (_975 == 0)
    {
        float2 _1505 = tempBuffer2[0] + tempBuffer2[1];
        do
        {
            if (any(uint2(int2(_1231, 0)) >= uint2(3u, 1u)))
            {
                break;
            }
            uint _1737 = atomic_fetch_add_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[_1231], uint((1.0 - exp(-(abs(_1505.x) + abs(_1505.y)))) * 111111.109375), memory_order_relaxed);
            break;
        } while(false);
        bool _1756;
        uint _2134;
        do
        {
            _1756 = any(bool2(false));
            if (_1756)
            {
                _2134 = 0u;
                break;
            }
            uint _1767 = atomic_fetch_add_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[2], 1u, memory_order_relaxed);
            _2134 = _1767;
            break;
        } while(false);
        if (_2134 == 26u)
        {
            uint _2135;
            do
            {
                if (_1756)
                {
                    _2135 = 0u;
                    break;
                }
                _2135 = _212.rw_optical_flow_scd_temp_data[0];
                break;
            } while(false);
            uint _2136;
            do
            {
                if (_1756)
                {
                    _2136 = 0u;
                    break;
                }
                _2136 = _212.rw_optical_flow_scd_temp_data[1];
                break;
            } while(false);
            uint _2137;
            do
            {
                if (_1756)
                {
                    _2137 = 0u;
                    break;
                }
                _2137 = _212.rw_optical_flow_scd_temp_data[2];
                break;
            } while(false);
            float _1537 = float(min(_2135, min(_2136, _2137))) * 9.9999999747524270787835121154785e-07;
            uint _2138;
            do
            {
                if (_1756)
                {
                    _2138 = 0u;
                    break;
                }
                _2138 = _270.rw_optical_flow_scd_output_data[1];
                break;
            } while(false);
            uint _1539 = _2138 << uint(1);
            uint _2140;
            if (_1537 > 0.449999988079071044921875)
            {
                _2140 = _1539 | 1u;
            }
            else
            {
                _2140 = _1539;
            }
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1922 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[0], as_type<uint>(_1537), memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1951 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[1], _2140, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1980 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[2], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2012 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[0], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2034 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[1], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2056 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[2], 0u, memory_order_relaxed);
                break;
            } while(false);
        }
    }
    if (_1231 == 1)
    {
        rw_optical_flow_scd_previous_histogram.write(float4(_1388, 0.0, 0.0, 0.0), uint2(_1571));
        do
        {
            if (_1581)
            {
                break;
            }
            uint _2091 = atomic_exchange_explicit((device atomic_uint*)&_168.rw_optical_flow_scd_histogram_data[_1123], 0u, memory_order_relaxed);
            break;
        } while(false);
    }
}

)FZMSL",
            256, 1, 1, nullptr, uav, nullptr, 0, 4, 0, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_COMPUTE_OPTICAL_FLOW_ADVANCED_V5: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_input", 0, false},
            {L"r_optical_flow_previous_input", 1, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow", 2, false},
            {L"rw_optical_flow_scd_output", 3, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbOF", 4, true},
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

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

struct rw_optical_flow_scd_output
{
    uint rw_optical_flow_scd_output_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(64u, 1u, 1u);
constant int2 _3415 = {};

kernel void main0(const device rw_optical_flow_scd_output& _445 [[buffer(3)]], constant cbOF_t& cbOF [[buffer(4)]], texture2d<uint> r_optical_flow_input [[texture(0)]], texture2d<uint> r_optical_flow_previous_input [[texture(1)]], texture2d<int, access::read_write> rw_optical_flow [[texture(2)]], uint gl_SubgroupSize [[thread_execution_width]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<uint, 2> sWaveSad;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 5>, 16>, 4> sadMapBuffer;
    threadgroup spvUnsafeArray<uint, 2> sWaveMin;
    threadgroup spvUnsafeArray<spvUnsafeArray<uint, 144>, 1> searchBuffer;
    threadgroup spvUnsafeArray<spvUnsafeArray<uint, 2>, 8> pixels;
    int2 _1260 = int2(gl_WorkGroupID.xy);
    int _1263 = int(gl_LocalInvocationIndex);
    do
    {
        int _1493 = int(gl_LocalInvocationIndex & 3u);
        int _1497 = int((gl_LocalInvocationIndex >> 2u) & 15u);
        int _1507 = int(((gl_LocalInvocationIndex >> 1u) & 1u) | (((gl_LocalInvocationIndex >> 5u) & 1u) << 1u));
        int2 _1510 = _1260 << int2(uint2(4u));
        int2 _1513 = _1510 + (int2(_1493, _1497) * int2(4, 1));
        bool _3389;
        do
        {
            if (cbOF.iFrameIndex <= 5u)
            {
                _3389 = true;
                break;
            }
            else
            {
                uint _3388;
                do
                {
                    if (any(bool2(false)))
                    {
                        _3388 = 0u;
                        break;
                    }
                    _3388 = _445.rw_optical_flow_scd_output_data[1];
                    break;
                } while(false);
                _3389 = (_3388 & 15u) != 0u;
                break;
            }
            break; // unreachable workaround
        } while(false);
        if (_3389)
        {
            bool _1348 = (_1497 & 7) == 0;
            bool _1355;
            if (_1348)
            {
                _1355 = (_1493 & 1) == 0;
            }
            else
            {
                _1355 = _1348;
            }
            if (_1355)
            {
                rw_optical_flow.write(int4(0), uint2((_1513 >> int2(uint2(3u)))));
            }
            break;
        }
        uint _1363 = cbOF.uOpticalFlowPyramidLevelCount - 1u;
        int _1650 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
        int _1656 = _1650 - 4;
        int _1658 = _1513.x;
        int _1662 = (cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1;
        int2 _1667 = int2(max(0, min(_1656, _1658)), max(0, min(_1662, _1513.y)));
        int2 _1672 = _1667 + int2(1, 0);
        int2 _1675 = _1667 + int2(2, 0);
        int2 _1678 = _1667 + int2(3, 0);
        uint _1762 = ((r_optical_flow_input.read(uint2(_1667), 0).x | (r_optical_flow_input.read(uint2(_1672), 0).x << uint(8))) | (r_optical_flow_input.read(uint2(_1675), 0).x << uint(16))) | (r_optical_flow_input.read(uint2(_1678), 0).x << uint(24));
        bool _1764 = _1658 < 0;
        uint _3394;
        if (_1764)
        {
            uint _1767 = _1762 & 255u;
            uint _3392;
            if (_1658 <= (-1))
            {
                _3392 = (_1762 << uint(8)) | _1767;
            }
            else
            {
                _3392 = _1762;
            }
            uint _3393;
            if (_1658 <= (-2))
            {
                _3393 = (_3392 << uint(8)) | _1767;
            }
            else
            {
                _3393 = _3392;
            }
            uint _3395;
            if (_1658 <= (-3))
            {
                _3395 = (_3393 << uint(8)) | _1767;
            }
            else
            {
                _3395 = _3393;
            }
            _3394 = _3395;
        }
        else
        {
            uint _3396;
            if (_1658 > _1656)
            {
                uint _1799 = _1762 & 4278190080u;
                uint _3390;
                if (_1658 >= (_1650 - 3))
                {
                    _3390 = (_1762 >> uint(8)) | _1799;
                }
                else
                {
                    _3390 = _1762;
                }
                uint _3391;
                if (_1658 >= (_1650 - 2))
                {
                    _3391 = (_3390 >> uint(8)) | _1799;
                }
                else
                {
                    _3391 = _3390;
                }
                uint _3397;
                if (_1658 >= (_1650 - 1))
                {
                    _3397 = (_3391 >> uint(8)) | _1799;
                }
                else
                {
                    _3397 = _3391;
                }
                _3396 = _3397;
            }
            else
            {
                _3396 = _1762;
            }
            _3394 = _3396;
        }
        uint _1975 = ((r_optical_flow_previous_input.read(uint2(_1667), 0).x | (r_optical_flow_previous_input.read(uint2(_1672), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2(_1675), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2(_1678), 0).x << uint(24));
        uint _3402;
        if (_1764)
        {
            uint _1980 = _1975 & 255u;
            uint _3400;
            if (_1658 <= (-1))
            {
                _3400 = (_1975 << uint(8)) | _1980;
            }
            else
            {
                _3400 = _1975;
            }
            uint _3401;
            if (_1658 <= (-2))
            {
                _3401 = (_3400 << uint(8)) | _1980;
            }
            else
            {
                _3401 = _3400;
            }
            uint _3403;
            if (_1658 <= (-3))
            {
                _3403 = (_3401 << uint(8)) | _1980;
            }
            else
            {
                _3403 = _3401;
            }
            _3402 = _3403;
        }
        else
        {
            uint _3404;
            if (_1658 > _1656)
            {
                uint _2012 = _1975 & 4278190080u;
                uint _3398;
                if (_1658 >= (_1650 - 3))
                {
                    _3398 = (_1975 >> uint(8)) | _2012;
                }
                else
                {
                    _3398 = _1975;
                }
                uint _3399;
                if (_1658 >= (_1650 - 2))
                {
                    _3399 = (_3398 >> uint(8)) | _2012;
                }
                else
                {
                    _3399 = _3398;
                }
                uint _3405;
                if (_1658 >= (_1650 - 1))
                {
                    _3405 = (_3399 >> uint(8)) | _2012;
                }
                else
                {
                    _3405 = _3399;
                }
                _3404 = _3405;
            }
            else
            {
                _3404 = _1975;
            }
            _3402 = _3404;
        }
        uint _2050 = _3394 & 255u;
        uint _2054 = _3402 & 255u;
        uint _2059 = _3394 >> uint(8);
        uint _2063 = _3402 >> uint(8);
        uint _2070 = _3394 >> uint(16);
        uint _2074 = _3402 >> uint(16);
        uint _2081 = _3394 >> uint(24);
        uint _2085 = _3402 >> uint(24);
        uint _2091 = uint(((abs(int(_2050) - int(_2054)) + abs(int(_2059 & 255u) - int(_2063 & 255u))) + abs(int(_2070 & 255u) - int(_2074 & 255u))) + abs(int(_2081 & 255u) - int(_2085 & 255u)));
        int2 _1374 = _1260 << int2(uint2(1u));
        int2 _3302;
        _3302.y = 0;
        int2 _3425;
        _3425 = _3302;
        int2 _3387;
        int2 _3426;
        for (; _3425.y < 2; _3387 = _3426, _3387.y = _3426.y + 1, _3425 = _3387)
        {
            int2 _3305 = _3425;
            _3305.x = 0;
            _3426 = _3305;
            int2 _3384;
            int _1389;
            for (;;)
            {
                _1389 = _3426.x;
                if (_1389 < 2)
                {
                    int2 _1394 = _1374 + _3426;
                    spvImageFence(rw_optical_flow);
                    int2 _3582 = select(rw_optical_flow.read(uint2(_1394)).xy, int2(0), bool2(cbOF.uOpticalFlowPyramidLevel == _1363));
                    int _1402 = _3426.y;
                    int _1406 = (_1402 * 2) + _1389;
                    if (_1507 == _1406)
                    {
                        pixels[_1497 & 7][_1493 & 1] = _3394;
                    }
                    int2 _1424 = (_1510 + (_3426 * int2(8))) + _3582;
                    int _2109 = _1424.x - 8;
                    int _2112 = _1424.y - 8;
                    for (int _3431 = _1263; _3431 < 144; _3431 += 64)
                    {
                        int _2126 = _2109 + (spvSMod(_3431, 6) * 4);
                        int2 _2187 = int2(max(0, min(_1656, _2126)), max(0, min(_1662, (_2112 + (_3431 / 6)))));
                        uint _2282 = ((r_optical_flow_previous_input.read(uint2(_2187), 0).x | (r_optical_flow_previous_input.read(uint2((_2187 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2((_2187 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2((_2187 + int2(3, 0))), 0).x << uint(24));
                        uint _3524;
                        if (_2126 < 0)
                        {
                            uint _2287 = _2282 & 255u;
                            uint _3522;
                            if (_2126 <= (-1))
                            {
                                _3522 = (_2282 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3522 = _2282;
                            }
                            uint _3523;
                            if (_2126 <= (-2))
                            {
                                _3523 = (_3522 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3523 = _3522;
                            }
                            uint _3525;
                            if (_2126 <= (-3))
                            {
                                _3525 = (_3523 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3525 = _3523;
                            }
                            _3524 = _3525;
                        }
                        else
                        {
                            uint _3526;
                            if (_2126 > _1656)
                            {
                                uint _2319 = _2282 & 4278190080u;
                                uint _3520;
                                if (_2126 >= (_1650 - 3))
                                {
                                    _3520 = (_2282 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3520 = _2282;
                                }
                                uint _3521;
                                if (_2126 >= (_1650 - 2))
                                {
                                    _3521 = (_3520 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3521 = _3520;
                                }
                                uint _3527;
                                if (_2126 >= (_1650 - 1))
                                {
                                    _3527 = (_3521 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3527 = _3521;
                                }
                                _3526 = _3527;
                            }
                            else
                            {
                                _3526 = _2282;
                            }
                            _3524 = _3526;
                        }
                        searchBuffer[0][_3431] = _3524;
                    }
                    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                    uint4 _3433;
                    _3433 = uint4(0u);
                    for (int _3432 = 0; _3432 < 8; )
                    {
                        int _2382 = ((_1497 + _3432) * 6) + _1493;
                        int _2389 = _2382 + 1;
                        int _2396 = _2382 + 2;
                        int _2483 = int(pixels[_3432][0] & 255u);
                        uint _2487 = searchBuffer[0][_2382] >> uint(8);
                        int _2493 = int((pixels[_3432][0] >> uint(8)) & 255u);
                        int _2504 = int((pixels[_3432][0] >> uint(16)) & 255u);
                        int _2515 = int((pixels[_3432][0] >> uint(24)) & 255u);
                        uint _2442 = searchBuffer[0][_2389] & 255u;
                        uint _2444 = _2487 | (_2442 << uint(24));
                        uint _2446 = searchBuffer[0][_2389] >> uint(8);
                        uint _2533 = _2444 >> uint(8);
                        uint _2454 = _2446 & 255u;
                        uint _2456 = _2533 | (_2454 << uint(24));
                        uint _2579 = _2456 >> uint(8);
                        uint _2468 = _2579 | (((_2446 >> uint(8)) & 255u) << uint(24));
                        uint4 _2406 = _3433 + uint4(uint(((abs(int(searchBuffer[0][_2382] & 255u) - _2483) + abs(int(_2487 & 255u) - _2493)) + abs(int((searchBuffer[0][_2382] >> uint(16)) & 255u) - _2504)) + abs(int((searchBuffer[0][_2382] >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2444 & 255u) - _2483) + abs(int(_2533 & 255u) - _2493)) + abs(int((_2444 >> uint(16)) & 255u) - _2504)) + abs(int((_2444 >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2456 & 255u) - _2483) + abs(int(_2579 & 255u) - _2493)) + abs(int((_2456 >> uint(16)) & 255u) - _2504)) + abs(int((_2456 >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2468 & 255u) - _2483) + abs(int((_2468 >> uint(8)) & 255u) - _2493)) + abs(int((_2468 >> uint(16)) & 255u) - _2504)) + abs(int((_2468 >> uint(24)) & 255u) - _2515)));
                        int _2717 = int(pixels[_3432][1] & 255u);
                        int _2727 = int((pixels[_3432][1] >> uint(8)) & 255u);
                        int _2738 = int((pixels[_3432][1] >> uint(16)) & 255u);
                        int _2749 = int((pixels[_3432][1] >> uint(24)) & 255u);
                        uint _2678 = _2446 | ((searchBuffer[0][_2396] & 255u) << uint(24));
                        uint _2680 = searchBuffer[0][_2396] >> uint(8);
                        uint _2767 = _2678 >> uint(8);
                        uint _2690 = _2767 | ((_2680 & 255u) << uint(24));
                        uint _2813 = _2690 >> uint(8);
                        uint _2702 = _2813 | (((_2680 >> uint(8)) & 255u) << uint(24));
                        uint4 _2414 = _2406 + uint4(uint(((abs(int(_2442) - _2717) + abs(int(_2454) - _2727)) + abs(int((searchBuffer[0][_2389] >> uint(16)) & 255u) - _2738)) + abs(int((searchBuffer[0][_2389] >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2678 & 255u) - _2717) + abs(int(_2767 & 255u) - _2727)) + abs(int((_2678 >> uint(16)) & 255u) - _2738)) + abs(int((_2678 >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2690 & 255u) - _2717) + abs(int(_2813 & 255u) - _2727)) + abs(int((_2690 >> uint(16)) & 255u) - _2738)) + abs(int((_2690 >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2702 & 255u) - _2717) + abs(int((_2702 >> uint(8)) & 255u) - _2727)) + abs(int((_2702 >> uint(16)) & 255u) - _2738)) + abs(int((_2702 >> uint(24)) & 255u) - _2749)));
                        _3433 = _2414;
                        _3432++;
                        continue;
                    }
                    int _2906 = _1493 * 4;
                    int2 _2971 = int2(_2906, _1497) - int2(8);
                    int2 _2997 = _2971 >> int2(31);
                    uint2 _3003 = uint2((_2971 + _2997) ^ _2997);
                    uint _2983 = uint(_1497 << 4);
                    sadMapBuffer[0][_1497][_1493] = (_3433.x << uint(16)) | ((((_3003.y << uint(12)) | (_3003.x << uint(8))) | _2983) | uint(_2906));
                    int _2924 = _2906 + 1;
                    int2 _3011 = int2(_2924, _1497) - int2(8);
                    int2 _3037 = _3011 >> int2(31);
                    uint2 _3043 = uint2((_3011 + _3037) ^ _3037);
                    sadMapBuffer[1][_1497][_1493] = (_3433.y << uint(16)) | ((((_3043.y << uint(12)) | (_3043.x << uint(8))) | _2983) | uint(_2924));
                    int _2941 = _2906 + 2;
                    int2 _3051 = int2(_2941, _1497) - int2(8);
                    int2 _3077 = _3051 >> int2(31);
                    uint2 _3083 = uint2((_3051 + _3077) ^ _3077);
                    sadMapBuffer[2][_1497][_1493] = (_3433.z << uint(16)) | ((((_3083.y << uint(12)) | (_3083.x << uint(8))) | _2983) | uint(_2941));
                    int _2958 = _2906 + 3;
                    int2 _3091 = int2(_2958, _1497) - int2(8);
                    int2 _3117 = _3091 >> int2(31);
                    uint2 _3123 = uint2((_3091 + _3117) ^ _3117);
                    sadMapBuffer[3][_1497][_1493] = (_3433.w << uint(16)) | ((((_3123.y << uint(12)) | (_3123.x << uint(8))) | _2983) | uint(_2958));
                    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                    uint _3149 = sadMapBuffer[0][_1497][_1493];
                    uint _3151 = sadMapBuffer[1][_1497][_1493];
                    uint _3162 = sadMapBuffer[2][_1497][_1493];
                    uint _3164 = sadMapBuffer[3][_1497][_1493];
                    uint _3208 = simd_min(min(min(_3149, _3151), min(_3162, _3164)));
                    bool _3172 = gl_SubgroupSize == 32u;
                    uint _3435;
                    if (_3172)
                    {
                        int _3175 = _1263 >> int(5u);
                        bool _3216 = simd_is_first();
                        if (_3216)
                        {
                            sWaveMin[_3175] = _3208;
                        }
                        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                        _3435 = min(_3208, sWaveMin[_3175 ^ 1]);
                    }
                    else
                    {
                        _3435 = _3208;
                    }
                    uint _3227 = _3435 & 15u;
                    uint _3231 = _3435 >> uint(4);
                    uint _3271 = simd_sum((_1507 != _1406) ? 0u : _2091);
                    uint _3446;
                    if (_3172)
                    {
                        int _3253 = _1263 >> int(5u);
                        bool _3279 = simd_is_first();
                        if (_3279)
                        {
                            sWaveSad[_3253] = _3271;
                        }
                        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                        _3446 = _3271 + sWaveSad[_3253 ^ 1];
                    }
                    else
                    {
                        _3446 = _3271;
                    }
                    bool _1451 = cbOF.uOpticalFlowPyramidLevel == 0u;
                    bool _1458;
                    if (_1451)
                    {
                        _1458 = _3446 <= (_3435 >> 16u);
                    }
                    else
                    {
                        _1458 = _1451;
                    }
                    rw_optical_flow.write(int4(select(_3582 + int2(int(_3227) - 8, int(_3231 & 15u) - 8), int2(0), bool2(_1458)), 0, 0), uint2(_1394));
                    _3384 = _3426;
                    _3384.x = _1389 + 1;
                    _3426 = _3384;
                    continue;
                }
                else
                {
                    break;
                }
            }
        }
        break;
    } while(false);
}

)FZMSL",
            64, 1, 1, srv, uav, cb, 2, 2, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_FILTER_OPTICAL_FLOW_V5: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_previous", 0, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow", 1, false},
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

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(16u, 4u, 1u);

kernel void main0(texture2d<int> r_optical_flow_previous [[texture(0)]], texture2d<int, access::write> rw_optical_flow [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _173 = int2(gl_GlobalInvocationID.xy);
    int _315;
    _315 = -1;
    spvUnsafeArray<int2, 9> _205;
    int _324;
    for (int _325 = 0; _315 < 2; _315++, _325 = _324)
    {
        _324 = _325;
        for (int _322 = -1; _322 < 2; )
        {
            _205[_324] = r_optical_flow_previous.read(uint2((_173 + int2(_315, _322))), 0).xy;
            _324++;
            _322++;
            continue;
        }
    }
    int _316;
    uint _317;
    _317 = 4294967295u;
    _316 = 0;
    uint _286;
    for (; _316 < 9; _317 = _286, _316++)
    {
        uint _319;
        _319 = 0u;
        for (int _318 = 0; _318 < 9; )
        {
            int2 _260 = _205[_316] - _205[_318];
            int _262 = _260.x;
            int _268 = _260.y;
            _319 = uint(_262 * _262) + (uint(_268 * _268) + _319);
            _318++;
            continue;
        }
        _286 = min(((_319 << uint(4)) | uint(_316)), _317);
    }
    rw_optical_flow.write(int4(_205[_317 & 15u], 0, 0), uint2(_173));
}

)FZMSL",
            16, 4, 1, srv, uav, nullptr, 1, 1, 0, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_OPTICALFLOW_PASS_SCALE_OPTICAL_FLOW_ADVANCED_V5: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_input", 0, false},
            {L"r_optical_flow_previous_input", 1, false},
            {L"r_optical_flow", 2, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_next_level", 3, false},
            {L"rw_optical_flow_scd_output", 4, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbOF", 5, true},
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

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

struct rw_optical_flow_scd_output
{
    uint rw_optical_flow_scd_output_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(4u);

kernel void main0(const device rw_optical_flow_scd_output& _283 [[buffer(4)]], constant cbOF_t& cbOF [[buffer(5)]], texture2d<uint> r_optical_flow_input [[texture(0)]], texture2d<uint> r_optical_flow_previous_input [[texture(1)]], texture2d<int> r_optical_flow [[texture(2)]], texture2d<int, access::write> rw_optical_flow_next_level [[texture(3)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint3 gl_LocalInvocationID [[thread_position_in_threadgroup]])
{
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<int2, 4>, 4>, 4> nearestVectors;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 4>, 4>, 4> localRegion;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 4>, 4>, 4> sads;
    int3 _704 = int3(gl_GlobalInvocationID);
    int3 _707 = int3(gl_LocalInvocationID);
    do
    {
        bool _1499;
        do
        {
            if (cbOF.iFrameIndex <= 5u)
            {
                _1499 = true;
                break;
            }
            else
            {
                uint _1498;
                do
                {
                    if (any(bool2(false)))
                    {
                        _1498 = 0u;
                        break;
                    }
                    _1498 = _283.rw_optical_flow_scd_output_data[1];
                    break;
                } while(false);
                _1499 = (_1498 & 15u) != 0u;
                break;
            }
            break; // unreachable workaround
        } while(false);
        if (_1499)
        {
            rw_optical_flow_next_level.write(int4(0), uint2(_704.xy));
            break;
        }
        int _765 = _707.z;
        int _769 = _704.x;
        int _777 = _704.y;
        int2 _982 = r_optical_flow.read(uint2(int2((_769 / 2) + ((spvSMod(_765, 2) - 1) + spvSMod(_769, 2)), (_777 / 2) + (((_765 / 2) - 1) + spvSMod(_777, 2)))), 0).xy;
        int _796 = _707.y;
        int _798 = _707.x;
        nearestVectors[_765][_796][_798] = _982 * int2(2);
        for (int _1500 = _765; _1500 < 4; _1500 += 4)
        {
            int _813 = _769 * 4;
            int _1013 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
            int _1019 = _1013 - 4;
            int2 _1030 = int2(max(0, min(_1019, _813)), max(0, min(((cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1), ((_777 * 4) + _1500))));
            uint _1125 = ((r_optical_flow_input.read(uint2(_1030), 0).x | (r_optical_flow_input.read(uint2((_1030 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_input.read(uint2((_1030 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_input.read(uint2((_1030 + int2(3, 0))), 0).x << uint(24));
            uint _1535;
            if (_813 < 0)
            {
                uint _1130 = _1125 & 255u;
                uint _1533;
                if (_813 <= (-1))
                {
                    _1533 = (_1125 << uint(8)) | _1130;
                }
                else
                {
                    _1533 = _1125;
                }
                uint _1534;
                if (_813 <= (-2))
                {
                    _1534 = (_1533 << uint(8)) | _1130;
                }
                else
                {
                    _1534 = _1533;
                }
                uint _1536;
                if (_813 <= (-3))
                {
                    _1536 = (_1534 << uint(8)) | _1130;
                }
                else
                {
                    _1536 = _1534;
                }
                _1535 = _1536;
            }
            else
            {
                uint _1537;
                if (_813 > _1019)
                {
                    uint _1162 = _1125 & 4278190080u;
                    uint _1531;
                    if (_813 >= (_1013 - 3))
                    {
                        _1531 = (_1125 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1531 = _1125;
                    }
                    uint _1532;
                    if (_813 >= (_1013 - 2))
                    {
                        _1532 = (_1531 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1532 = _1531;
                    }
                    uint _1538;
                    if (_813 >= (_1013 - 1))
                    {
                        _1538 = (_1532 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1538 = _1532;
                    }
                    _1537 = _1538;
                }
                else
                {
                    _1537 = _1125;
                }
                _1535 = _1537;
            }
            localRegion[_1500][_796][_798] = _1535;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        uint _1502;
        _1502 = 0u;
        uint _864;
        for (int _1501 = 0; _1501 < 4; _1502 = _864, _1501++)
        {
            int2 _851 = int2(_769 * 4, (_777 * 4) + _1501) + _982;
            int _1226 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
            int _1232 = _1226 - 4;
            int _1234 = _851.x;
            int2 _1243 = int2(max(0, min(_1232, _1234)), max(0, min(((cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1), _851.y)));
            uint _1338 = ((r_optical_flow_previous_input.read(uint2(_1243), 0).x | (r_optical_flow_previous_input.read(uint2((_1243 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2((_1243 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2((_1243 + int2(3, 0))), 0).x << uint(24));
            uint _1511;
            if (_1234 < 0)
            {
                uint _1343 = _1338 & 255u;
                uint _1509;
                if (_1234 <= (-1))
                {
                    _1509 = (_1338 << uint(8)) | _1343;
                }
                else
                {
                    _1509 = _1338;
                }
                uint _1510;
                if (_1234 <= (-2))
                {
                    _1510 = (_1509 << uint(8)) | _1343;
                }
                else
                {
                    _1510 = _1509;
                }
                uint _1512;
                if (_1234 <= (-3))
                {
                    _1512 = (_1510 << uint(8)) | _1343;
                }
                else
                {
                    _1512 = _1510;
                }
                _1511 = _1512;
            }
            else
            {
                uint _1513;
                if (_1234 > _1232)
                {
                    uint _1375 = _1338 & 4278190080u;
                    uint _1507;
                    if (_1234 >= (_1226 - 3))
                    {
                        _1507 = (_1338 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1507 = _1338;
                    }
                    uint _1508;
                    if (_1234 >= (_1226 - 2))
                    {
                        _1508 = (_1507 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1508 = _1507;
                    }
                    uint _1514;
                    if (_1234 >= (_1226 - 1))
                    {
                        _1514 = (_1508 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1514 = _1508;
                    }
                    _1513 = _1514;
                }
                else
                {
                    _1513 = _1338;
                }
                _1511 = _1513;
            }
            _864 = _1502 + uint(((abs(int(localRegion[_1501][_796][_798] & 255u) - int(_1511 & 255u)) + abs(int((localRegion[_1501][_796][_798] >> uint(8)) & 255u) - int((_1511 >> uint(8)) & 255u))) + abs(int((localRegion[_1501][_796][_798] >> uint(16)) & 255u) - int((_1511 >> uint(16)) & 255u))) + abs(int((localRegion[_1501][_796][_798] >> uint(24)) & 255u) - int((_1511 >> uint(24)) & 255u)));
        }
        sads[_765][_796][_798] = _1502;
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (_765 == 0)
        {
            uint _1504;
            _1504 = 0u;
            uint _1548;
            uint _1549;
            int _1503 = 0;
            uint _1505 = 4294967295u;
            for (; _1503 < 4; _1505 = _1549, _1504 = _1548, _1503++)
            {
                if (sads[_1503][_796][_798] < _1505)
                {
                    _1549 = sads[_1503][_796][_798];
                    _1548 = uint(_1503);
                }
                else
                {
                    _1549 = _1505;
                    _1548 = _1504;
                }
            }
            rw_optical_flow_next_level.write(int4(nearestVectors[_1504][_796][_798], 0, 0), uint2(_704.xy));
        }
        break;
    } while(false);
}

)FZMSL",
            4, 4, 4, srv, uav, cb, 3, 2, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    default: return nullptr;
    }
    if (effect == FFX_EFFECT_FRAMEINTERPOLATION) switch (pass) {
    case FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_input_motion_vectors", 0, false},
            {L"r_input_depth", 1, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_reconstructed_depth_previous_frame", 2, true},
            {L"rw_dilated_motion_vectors", 3, false},
            {L"rw_dilated_depth", 4, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 5, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct rw_reconstructed_depth_previous_frame
{
    uint rw_reconstructed_depth_previous_frame_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 9> _368 = spvUnsafeArray<int2, 9>({ int2(0), int2(1, 0), int2(0, 1), int2(0, -1), int2(-1, 0), int2(-1, 1), int2(1), int2(-1), int2(1, -1) });
constant spvUnsafeArray<int2, 4> _914 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_depth_previous_frame& _186 [[buffer(2)]], constant cbFI_t& cbFI [[buffer(5)]], texture2d<float> r_input_motion_vectors [[texture(0)]], depth2d<float, access::read> r_input_depth [[texture(1)]], texture2d<float, access::write> rw_dilated_motion_vectors [[texture(3)]], texture2d<float, access::write> rw_dilated_depth [[texture(4)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _466 = uint2(cbFI.renderSize);
        if (any(gl_GlobalInvocationID.xy >= _466))
        {
            break;
        }
        int2 _474 = int2(gl_GlobalInvocationID.xy);
        spvUnsafeArray<float, 9> _556;
        for (int _898 = 0; _898 < 9; )
        {
            _556[_898] = r_input_depth.read(uint2((_474 + _368[_898])), 0);
            _898++;
            continue;
        }
        float _900;
        int2 _901;
        _901 = _474;
        _900 = _556[0];
        float _908;
        int2 _910;
        for (int _899 = 1; _899 < 9; _901 = _910, _900 = _908, _899++)
        {
            int2 _594 = _474 + _368[_899];
            if (all(uint2(_594) < _466))
            {
                bool _604 = _556[_899] > _900;
                _910 = select(_901, _594, bool2(_604));
                _908 = _604 ? _556[_899] : _900;
            }
            else
            {
                _910 = _901;
                _908 = _900;
            }
        }
        float2 _638 = r_input_motion_vectors.read(uint2(_901), 0).xy * cbFI.fMotionVectorScale;
        rw_dilated_depth.write(float4(_900, 0.0, 0.0, 0.0), uint2(_474));
        rw_dilated_motion_vectors.write(float4(_638, 0.0, 0.0), uint2(_474));
        float2 _688 = float2(cbFI.renderSize);
        float2 _745 = ((((float2(_474) + float2(0.5)) / _688) + (_638 * float(length(_638 * float2(cbFI.displaySize)) > 0.100000001490116119384765625))) * _688) - float2(0.5);
        int2 _748 = int2(floor(_745));
        float2 _788 = fract(_745);
        float _757 = _788.x;
        float _758 = 1.0 - _757;
        float _760 = _788.y;
        float _761 = 1.0 - _760;
        spvUnsafeArray<float, 4> _887 = spvUnsafeArray<float, 4>({ _758 * _761, _757 * _761, _758 * _760, _757 * _760 });
        spvUnsafeArray<float, 4> _863 = _887;
        for (int _902 = 0; _902 < 4; _902++)
        {
            if (_863[_902] > 0.001000000047497451305389404296875)
            {
                int2 _713 = _748 + _914[_902];
                uint2 _792 = uint2(_713);
                if (all(_792 < _466))
                {
                    do
                    {
                        if (any(_792 >= _466))
                        {
                            break;
                        }
                        uint _834 = atomic_fetch_max_explicit((device atomic_uint*)&_186.rw_reconstructed_depth_previous_frame_data[(_713.y * cbFI.renderSize.x) + _713.x], as_type<uint>(_900), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 2, 3, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_SETUP: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_scd", 0, true},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_game_motion_vector_field_x", 1, true},
            {L"rw_game_motion_vector_field_y", 2, true},
            {L"rw_optical_flow_motion_vector_field_x", 3, true},
            {L"rw_optical_flow_motion_vector_field_y", 4, true},
            {L"rw_disocclusion_mask", 5, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 7, true},
        };
        static constexpr Ffx31Binding uavBuffer[] = {
            {L"rw_counters", 6, true},
        };
        static constexpr Ffx31Shader shader = {
R"FZMSL(#pragma clang diagnostic ignored "-Wunused-variable"

#include <metal_stdlib>
#include <simd/simd.h>
#include <metal_atomic>

using namespace metal;

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct r_optical_flow_scd
{
    uint r_optical_flow_scd_data[3];
};

struct rw_game_motion_vector_field_x
{
    uint rw_game_motion_vector_field_x_data[1];
};

struct rw_game_motion_vector_field_y
{
    uint rw_game_motion_vector_field_y_data[1];
};

struct rw_optical_flow_motion_vector_field_x
{
    uint rw_optical_flow_motion_vector_field_x_data[1];
};

struct rw_optical_flow_motion_vector_field_y
{
    uint rw_optical_flow_motion_vector_field_y_data[1];
};

struct FrameInterpolationRWCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

kernel void main0(device r_optical_flow_scd& _126 [[buffer(0)]], device rw_game_motion_vector_field_x& _169 [[buffer(1)]], device rw_game_motion_vector_field_y& _195 [[buffer(2)]], device rw_optical_flow_motion_vector_field_x& _231 [[buffer(3)]], device rw_optical_flow_motion_vector_field_y& _257 [[buffer(4)]], volatile device FrameInterpolationRWCounters_t& rw_counters [[buffer(6)]], constant cbFI_t& cbFI [[buffer(7)]], texture2d<float, access::write> rw_disocclusion_mask [[texture(5)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        bool _369 = any(gl_GlobalInvocationID.xy >= uint2(cbFI.renderSize));
        if (_369)
        {
            break;
        }
        int2 _375 = int2(gl_GlobalInvocationID.xy);
        bool _458 = all(_375 == int2(0));
        if (_458)
        {
            uint _499 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[0], 0u, memory_order_relaxed);
        }
        if (_458)
        {
            bool _505 = cbFI.reset == 1;
            bool _471;
            if (!_505)
            {
                uint _745;
                do
                {
                    if (any(bool2(false)))
                    {
                        _745 = 0u;
                        break;
                    }
                    _745 = _126.r_optical_flow_scd_data[1];
                    break;
                } while(false);
                _471 = (_745 & 15u) != 0u;
            }
            else
            {
                _471 = _505;
            }
            if (_471)
            {
                uint _541 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[1], 0u, memory_order_relaxed);
            }
            else
            {
                uint _566 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[1], rw_counters.data[1] + 1u, memory_order_relaxed);
            }
        }
        do
        {
            if (_369)
            {
                break;
            }
            uint _597 = atomic_exchange_explicit((device atomic_uint*)&_169.rw_game_motion_vector_field_x_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _637 = atomic_exchange_explicit((device atomic_uint*)&_195.rw_game_motion_vector_field_y_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _677 = atomic_exchange_explicit((device atomic_uint*)&_231.rw_optical_flow_motion_vector_field_x_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _717 = atomic_exchange_explicit((device atomic_uint*)&_257.rw_optical_flow_motion_vector_field_y_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        rw_disocclusion_mask.write(float4(0.0), uint2(_375));
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 1, 5, 1, nullptr, uavBuffer, 0, 1
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_PREV_DEPTH: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_dilated_motion_vectors", 0, false},
            {L"r_dilated_depth", 1, false},
            {L"r_input_distortion_field", 3, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_reconstructed_depth_interpolated_frame", 4, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 5, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct rw_reconstructed_depth_interpolated_frame
{
    uint rw_reconstructed_depth_interpolated_frame_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 4> _704 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_depth_interpolated_frame& _149 [[buffer(4)]], constant cbFI_t& cbFI [[buffer(5)]], texture2d<float> r_dilated_motion_vectors [[texture(0)]], texture2d<float> r_dilated_depth [[texture(1)]], texture2d<float> r_input_distortion_field [[texture(3)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _352 = uint2(cbFI.renderSize);
        if (any(gl_GlobalInvocationID.xy >= _352))
        {
            break;
        }
        int2 _360 = int2(gl_GlobalInvocationID.xy);
        float2 _413 = float2(cbFI.renderSize);
        float2 _414 = (float2(_360) + float2(0.5)) / _413;
        int2 _424 = _360 + int2(r_input_distortion_field.sample(s_LinearClamp, _414, level(0.0)).xy * _413);
        float4 _462 = r_dilated_depth.read(uint2(_424), 0);
        float _463 = _462.x;
        float2 _542 = ((_414 + (r_dilated_motion_vectors.read(uint2(_424), 0).xy * 0.5)) * _413) - float2(0.5);
        int2 _545 = int2(floor(_542));
        float2 _585 = fract(_542);
        float _554 = _585.x;
        float _555 = 1.0 - _554;
        float _557 = _585.y;
        float _558 = 1.0 - _557;
        spvUnsafeArray<float, 4> _688 = spvUnsafeArray<float, 4>({ _555 * _558, _554 * _558, _555 * _557, _554 * _557 });
        spvUnsafeArray<float, 4> _664 = _688;
        for (int _699 = 0; _699 < 4; _699++)
        {
            int2 _504 = _545 + _704[_699];
            if (_664[_699] > 0.001000000047497451305389404296875)
            {
                uint2 _593 = uint2(_504);
                if (all(_593 < _352))
                {
                    do
                    {
                        if (any(_593 >= _352))
                        {
                            break;
                        }
                        uint _635 = atomic_fetch_max_explicit((device atomic_uint*)&_149.rw_reconstructed_depth_interpolated_frame_data[(_504.y * cbFI.renderSize.x) + _504.x], as_type<uint>(_463), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 3, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_GAME_MOTION_VECTOR_FIELD: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_dilated_motion_vectors", 0, false},
            {L"r_dilated_depth", 1, false},
            {L"r_previous_interpolation_source", 2, false},
            {L"r_current_interpolation_source", 3, false},
            {L"r_input_distortion_field", 4, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_game_motion_vector_field_x", 5, true},
            {L"rw_game_motion_vector_field_y", 6, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 7, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct rw_game_motion_vector_field_x
{
    uint rw_game_motion_vector_field_x_data[1];
};

struct rw_game_motion_vector_field_y
{
    uint rw_game_motion_vector_field_y_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float3 _3459 = {};

constant spvUnsafeArray<int2, 4> _3520 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_game_motion_vector_field_x& _458 [[buffer(5)]], device rw_game_motion_vector_field_y& _486 [[buffer(6)]], constant cbFI_t& cbFI [[buffer(7)]], texture2d<float> r_dilated_motion_vectors [[texture(0)]], texture2d<float> r_dilated_depth [[texture(1)]], texture2d<float> r_previous_interpolation_source [[texture(2)]], texture2d<float> r_current_interpolation_source [[texture(3)]], texture2d<float> r_input_distortion_field [[texture(4)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _1112 = uint2(cbFI.renderSize);
        if (any(gl_GlobalInvocationID.xy >= _1112))
        {
            break;
        }
        int2 _1120 = int2(gl_GlobalInvocationID.xy);
        float2 _1234 = float2(cbFI.renderSize);
        float2 _1235 = (float2(_1120) + float2(0.5)) / _1234;
        float2 _1246 = float2(cbFI.displaySize);
        float2 _1252 = float2(cbFI.interpolationRectSize) / _1246;
        float2 _1257 = (float2(cbFI.interpolationRectBase) / _1246) + (_1235 * _1252);
        int2 _1260 = _1120 + int2(r_input_distortion_field.sample(s_LinearClamp, _1235, level(0.0)).xy * _1234);
        float2 _1473 = r_dilated_motion_vectors.read(uint2(_1260), 0).xy;
        float2 _1267 = _1473 * 0.5;
        float2 _1270 = _1235 + _1267;
        float _1512 = powr(cbFI.fDeviceToViewDepth.y / (r_dilated_depth.read(uint2(_1260), 0).x - cbFI.fDeviceToViewDepth.x), 0.3300000131130218505859375);
        uint _1517 = max(1u, uint((1.0 - (_1512 * (1.0 / (1.0 + _1512)))) * 1023.0));
        float2 _1279 = _1257 + (_1473 * _1252);
        float3 _1525 = r_previous_interpolation_source.sample(s_LinearClamp, _1279, level(0.0)).xyz;
        float3 _1533 = r_current_interpolation_source.sample(s_LinearClamp, _1257, level(0.0)).xyz;
        float _3462;
        switch (cbFI.backBufferTransferFunction)
        {
            case 0u:
            {
                float3 _3461;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1644 = fast::clamp((_1525 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1617 = powr((_1525 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3461 = (_1644 * (_1525 * float3(0.077399380505084991455078125))) + (((-_1644) * _1617) + _1617);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1678 = powr(_1525, float3(0.01268330030143260955810546875));
                        _3461 = powr(fast::clamp(_1678 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1678)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3461 = (_1525 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3461 = _3459;
                        break;
                    }
                }
                _3462 = dot(_3461, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            case 1u:
            {
                float3 _3460;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1850 = fast::clamp((_1525 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1823 = powr((_1525 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3460 = (_1850 * (_1525 * float3(0.077399380505084991455078125))) + (((-_1850) * _1823) + _1823);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1884 = powr(_1525, float3(0.01268330030143260955810546875));
                        _3460 = powr(fast::clamp(_1884 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1884)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3460 = (_1525 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3460 = _3459;
                        break;
                    }
                }
                _3462 = ((0.2626999914646148681640625 * _3460.x) + (0.677999973297119140625 * _3460.y)) + (0.0593000017106533050537109375 * _3460.z);
                break;
            }
            case 2u:
            {
                float3 _3458;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2067 = fast::clamp((_1525 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2040 = powr((_1525 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3458 = (_2067 * (_1525 * float3(0.077399380505084991455078125))) + (((-_2067) * _2040) + _2040);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2101 = powr(_1525, float3(0.01268330030143260955810546875));
                        _3458 = powr(fast::clamp(_2101 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2101)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3458 = (_1525 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3458 = _3459;
                        break;
                    }
                }
                _3462 = dot(_3458, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            default:
            {
                _3462 = 0.0;
                break;
            }
        }
        float _1285 = 0.001000000047497451305389404296875 + _3462;
        float _3478;
        switch (cbFI.backBufferTransferFunction)
        {
            case 0u:
            {
                float3 _3473;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2301 = fast::clamp((_1533 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2274 = powr((_1533 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3473 = (_2301 * (_1533 * float3(0.077399380505084991455078125))) + (((-_2301) * _2274) + _2274);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2335 = powr(_1533, float3(0.01268330030143260955810546875));
                        _3473 = powr(fast::clamp(_2335 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2335)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3473 = (_1533 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3473 = _3459;
                        break;
                    }
                }
                _3478 = dot(_3473, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            case 1u:
            {
                float3 _3468;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2507 = fast::clamp((_1533 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2480 = powr((_1533 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3468 = (_2507 * (_1533 * float3(0.077399380505084991455078125))) + (((-_2507) * _2480) + _2480);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2541 = powr(_1533, float3(0.01268330030143260955810546875));
                        _3468 = powr(fast::clamp(_2541 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2541)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3468 = (_1533 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3468 = _3459;
                        break;
                    }
                }
                _3478 = ((0.2626999914646148681640625 * _3468.x) + (0.677999973297119140625 * _3468.y)) + (0.0593000017106533050537109375 * _3468.z);
                break;
            }
            case 2u:
            {
                float3 _3463;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2724 = fast::clamp((_1533 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2697 = powr((_1533 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3463 = (_2724 * (_1533 * float3(0.077399380505084991455078125))) + (((-_2724) * _2697) + _2697);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2758 = powr(_1533, float3(0.01268330030143260955810546875));
                        _3463 = powr(fast::clamp(_2758 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2758)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3463 = (_1533 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3463 = _3459;
                        break;
                    }
                }
                _3478 = dot(_3463, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            default:
            {
                _3478 = 0.0;
                break;
            }
        }
        float _1288 = 0.001000000047497451305389404296875 + _3478;
        float _2870 = fast::max(_1285, _1288);
        float _3479;
        if (_2870 != 0.0)
        {
            _3479 = fast::min(_1285, _1288) / _2870;
        }
        else
        {
            _3479 = 0.0;
        }
        float _2888 = _1279.x;
        bool _2889 = _2888 > 0.0;
        bool _2895;
        if (_2889)
        {
            _2895 = _2888 < 1.0;
        }
        else
        {
            _2895 = _2889;
        }
        bool _2907;
        if (_2895)
        {
            float _2898 = _1279.y;
            bool _2899 = _2898 > 0.0;
            bool _2905;
            if (_2899)
            {
                _2905 = _2898 < 1.0;
            }
            else
            {
                _2905 = _2899;
            }
            _2907 = _2905;
        }
        else
        {
            _2907 = _2895;
        }
        uint _2925 = (2147483648u | ((_1517 & 1023u) << 21u)) | (((uint(rint(powr(_3479, 1.0) * 31.0)) * uint(_2907)) & 31u) << 16u);
        uint _2943 = as_type<uint>(half2(float2(_1267.x, 0.0)));
        uint _2930 = _2925 | _2943;
        uint _2948 = as_type<uint>(half2(float2(_1267.y, 0.0)));
        uint _2935 = _2925 | _2948;
        int2 _2966 = int2(floor((_1270 * _1234) - float2(0.5)));
        for (int _3480 = 0; _3480 < 4; _3480++)
        {
            int2 _1322 = _2966 + _3520[_3480];
            uint2 _3014 = uint2(_1322);
            if (all(_3014 < _1112))
            {
                bool _3042;
                do
                {
                    _3042 = any(_3014 >= _1112);
                    if (_3042)
                    {
                        break;
                    }
                    uint _3055 = atomic_fetch_max_explicit((device atomic_uint*)&_458.rw_game_motion_vector_field_x_data[(_1322.y * cbFI.renderSize.x) + _1322.x], _2930, memory_order_relaxed);
                    break;
                } while(false);
                do
                {
                    if (_3042)
                    {
                        break;
                    }
                    uint _3089 = atomic_fetch_max_explicit((device atomic_uint*)&_486.rw_game_motion_vector_field_y_data[(_1322.y * cbFI.renderSize.x) + _1322.x], _2935, memory_order_relaxed);
                    break;
                } while(false);
            }
        }
        if (length(_1267 * _1234) > 0.001000000047497451305389404296875)
        {
            float _1347 = length(float2(1.0) / _1234);
            float2 _1349 = fast::normalize(_1473);
            float _3112 = fast::min(length(_1267), 0.707106769084930419921875);
            bool _3485;
            uint _3491;
            float _3481 = _1347;
            bool _3482 = true;
            uint _3492 = 0u;
            for (; (_3481 <= _3112) && _3482; _3482 = _3485, _3481 += _1347, _3492 = _3491)
            {
                float2 _1366 = _1270 - (_1349 * _3481);
                int2 _3130 = int2(floor((_1366 * _1234) - float2(0.5)));
                uint _3198 = ((max(1u, (1023u - _1517)) & 1023u) << 21u) | ((uint(fast::max(0.0, dot(fast::normalize(float2(0.5) - _1366), _1349)) * 31.0) & 31u) << 16u);
                uint _3203 = _3198 | _2943;
                uint _3208 = _3198 | _2948;
                _3491 = _3492;
                _3485 = _3482;
                bool _3506;
                uint _3507;
                for (int _3483 = 0; _3483 < 1; _3491 = _3507, _3485 = _3506, _3483++)
                {
                    int2 _1397 = _3130 + _3520[_3483];
                    bool _1404;
                    if (_3485)
                    {
                        _1404 = all(uint2(_1397) < _1112);
                    }
                    else
                    {
                        _1404 = _3485;
                    }
                    if (_1404)
                    {
                        bool _3267;
                        uint _3486;
                        do
                        {
                            _3267 = any(uint2(_1397) >= _1112);
                            if (_3267)
                            {
                                _3486 = 0u;
                                break;
                            }
                            uint _3280 = atomic_fetch_max_explicit((device atomic_uint*)&_458.rw_game_motion_vector_field_x_data[(_1397.y * cbFI.renderSize.x) + _1397.x], _3203, memory_order_relaxed);
                            _3486 = _3280;
                            break;
                        } while(false);
                        uint _3487;
                        do
                        {
                            if (_3267)
                            {
                                _3487 = 0u;
                                break;
                            }
                            uint _3314 = atomic_fetch_max_explicit((device atomic_uint*)&_486.rw_game_motion_vector_field_y_data[(_1397.y * cbFI.renderSize.x) + _1397.x], _3208, memory_order_relaxed);
                            _3487 = _3314;
                            break;
                        } while(false);
                        uint _1414 = _3491 + uint((max(_3486, _3487) & 2147483648u) != 0u);
                        _3507 = _1414;
                        _3506 = _1404 && (_1414 <= 3u);
                    }
                    else
                    {
                        _3507 = _3491;
                        _3506 = _1404;
                    }
                }
            }
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 5, 2, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_OPTICAL_FLOW_VECTOR_FIELD: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow", 0, false},
            {L"r_previous_interpolation_source", 3, false},
            {L"r_current_interpolation_source", 4, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_optical_flow_motion_vector_field_x", 6, true},
            {L"rw_optical_flow_motion_vector_field_y", 7, true},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 8, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct rw_optical_flow_motion_vector_field_x
{
    uint rw_optical_flow_motion_vector_field_x_data[1];
};

struct rw_optical_flow_motion_vector_field_y
{
    uint rw_optical_flow_motion_vector_field_y_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float3 _3212 = {};

constant spvUnsafeArray<int2, 4> _3290 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_optical_flow_motion_vector_field_x& _455 [[buffer(6)]], device rw_optical_flow_motion_vector_field_y& _483 [[buffer(7)]], constant cbFI_t& cbFI [[buffer(8)]], texture2d<int> r_optical_flow [[texture(0)]], texture2d<float> r_previous_interpolation_source [[texture(3)]], texture2d<float> r_current_interpolation_source [[texture(4)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        int2 _1103 = int2((float2(1.0) / cbFI.opticalFlowScale) / float2(int2(cbFI.opticalFlowBlockSize))) * int2(1);
        uint2 _1063 = uint2(_1103);
        if (any(gl_GlobalInvocationID.xy >= _1063))
        {
            break;
        }
        int2 _1071 = int2(gl_GlobalInvocationID.xy);
        int _3200;
        float _3201;
        float2 _3202;
        _3202 = float2(0.0);
        _3201 = 0.0;
        _3200 = -1;
        float2 _3260;
        float _3261;
        for (; _3200 <= 1; _3202 = _3260, _3201 = _3261, _3200++)
        {
            _3261 = _3201;
            _3260 = _3202;
            for (int _3258 = -1; _3258 <= 1; )
            {
                float2 _1297 = float2(r_optical_flow.read(uint2((_1071 + int2(_3258, _3200))), 0).xy) * cbFI.opticalFlowScale;
                float _1187 = length(_1297 * float2(cbFI.interpolationRectSize));
                float _1194 = fast::max(0.0, 512.0 - _1187) * float(_1187 > 1.0);
                _3261 += _1194;
                _3260 += (_1297 * _1194);
                _3258++;
                continue;
            }
        }
        float2 _1215 = _3202 / float2(_3201);
        int _3203;
        float _3204;
        float2 _3205;
        _3205 = float2(0.0);
        _3204 = 0.0;
        _3203 = -1;
        float2 _3256;
        float _3257;
        for (; _3203 <= 1; _3205 = _3256, _3204 = _3257, _3203++)
        {
            _3257 = _3204;
            _3256 = _3205;
            for (int _3252 = -1; _3252 <= 1; )
            {
                float2 _1331 = float2(r_optical_flow.read(uint2((_1071 + int2(_3252, _3203))), 0).xy) * cbFI.opticalFlowScale;
                float _1246 = length(_1331 * float2(cbFI.interpolationRectSize));
                float _1260 = fast::max(0.0, powr(dot(_1215, _1331), 1.25)) * (fast::max(0.0, 512.0 - _1246) * float(_1246 > 1.0));
                _3257 += _1260;
                _3256 += (_1331 * _1260);
                _3252++;
                continue;
            }
        }
        float2 _3207;
        if (_3204 > 0.001000000047497451305389404296875)
        {
            _3207 = _3205 / float2(_3204);
        }
        else
        {
            _3207 = _3205;
        }
        float2 _1406 = float2(_1103);
        float2 _1407 = (float2(gl_GlobalInvocationID.xy) + float2(0.5)) / _1406;
        float2 _1409 = _3207 * 0.5;
        float2 _1412 = _1407 + _3207;
        float3 _1516 = r_previous_interpolation_source.sample(s_LinearClamp, _1412, level(0.0)).xyz;
        float3 _1524 = r_current_interpolation_source.sample(s_LinearClamp, _1407, level(0.0)).xyz;
        float _3221;
        switch (cbFI.backBufferTransferFunction)
        {
            case 0u:
            {
                float3 _3217;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1635 = fast::clamp((_1516 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1608 = powr((_1516 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3217 = (_1635 * (_1516 * float3(0.077399380505084991455078125))) + (((-_1635) * _1608) + _1608);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1669 = powr(_1516, float3(0.01268330030143260955810546875));
                        _3217 = powr(fast::clamp(_1669 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1669)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3217 = (_1516 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3217 = _3212;
                        break;
                    }
                }
                _3221 = dot(_3217, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            case 1u:
            {
                float3 _3213;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1841 = fast::clamp((_1516 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1814 = powr((_1516 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3213 = (_1841 * (_1516 * float3(0.077399380505084991455078125))) + (((-_1841) * _1814) + _1814);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1875 = powr(_1516, float3(0.01268330030143260955810546875));
                        _3213 = powr(fast::clamp(_1875 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1875)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3213 = (_1516 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3213 = _3212;
                        break;
                    }
                }
                _3221 = ((0.2626999914646148681640625 * _3213.x) + (0.677999973297119140625 * _3213.y)) + (0.0593000017106533050537109375 * _3213.z);
                break;
            }
            case 2u:
            {
                float3 _3208;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2058 = fast::clamp((_1516 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2031 = powr((_1516 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3208 = (_2058 * (_1516 * float3(0.077399380505084991455078125))) + (((-_2058) * _2031) + _2031);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2092 = powr(_1516, float3(0.01268330030143260955810546875));
                        _3208 = powr(fast::clamp(_2092 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2092)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3208 = (_1516 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3208 = _3212;
                        break;
                    }
                }
                _3221 = dot(_3208, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            default:
            {
                _3221 = 0.0;
                break;
            }
        }
        float _1418 = 0.001000000047497451305389404296875 + _3221;
        float _3246;
        switch (cbFI.backBufferTransferFunction)
        {
            case 0u:
            {
                float3 _3238;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2292 = fast::clamp((_1524 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2265 = powr((_1524 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3238 = (_2292 * (_1524 * float3(0.077399380505084991455078125))) + (((-_2292) * _2265) + _2265);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2326 = powr(_1524, float3(0.01268330030143260955810546875));
                        _3238 = powr(fast::clamp(_2326 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2326)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3238 = (_1524 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3238 = _3212;
                        break;
                    }
                }
                _3246 = dot(_3238, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            case 1u:
            {
                float3 _3230;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2498 = fast::clamp((_1524 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2471 = powr((_1524 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3230 = (_2498 * (_1524 * float3(0.077399380505084991455078125))) + (((-_2498) * _2471) + _2471);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2532 = powr(_1524, float3(0.01268330030143260955810546875));
                        _3230 = powr(fast::clamp(_2532 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2532)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3230 = (_1524 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3230 = _3212;
                        break;
                    }
                }
                _3246 = ((0.2626999914646148681640625 * _3230.x) + (0.677999973297119140625 * _3230.y)) + (0.0593000017106533050537109375 * _3230.z);
                break;
            }
            case 2u:
            {
                float3 _3222;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _2715 = fast::clamp((_1524 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _2688 = powr((_1524 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _3222 = (_2715 * (_1524 * float3(0.077399380505084991455078125))) + (((-_2715) * _2688) + _2688);
                        break;
                    }
                    case 1u:
                    {
                        float3 _2749 = powr(_1524, float3(0.01268330030143260955810546875));
                        _3222 = powr(fast::clamp(_2749 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _2749)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _3222 = (_1524 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _3222 = _3212;
                        break;
                    }
                }
                _3246 = dot(_3222, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
                break;
            }
            default:
            {
                _3246 = 0.0;
                break;
            }
        }
        float _1421 = 0.001000000047497451305389404296875 + _3246;
        float2 _1424 = float2(cbFI.interpolationRectSize);
        float _1426 = length(_3207 * _1424);
        uint _1439 = uint(_1426 > 1.0) * uint(fast::clamp(_1426 / length(_1424 * 0.0500000007450580596923828125), 0.0, 1.0) * 1023.0);
        if (_1439 > 0u)
        {
            float _2873 = fast::max(_1418, _1421);
            float _3247;
            if (_2873 != 0.0)
            {
                _3247 = fast::min(_1418, _1421) / _2873;
            }
            else
            {
                _3247 = 0.0;
            }
            float _2891 = _1412.x;
            bool _2892 = _2891 > 0.0;
            bool _2898;
            if (_2892)
            {
                _2898 = _2891 < 1.0;
            }
            else
            {
                _2898 = _2892;
            }
            bool _2910;
            if (_2898)
            {
                float _2901 = _1412.y;
                bool _2902 = _2901 > 0.0;
                bool _2908;
                if (_2902)
                {
                    _2908 = _2901 < 1.0;
                }
                else
                {
                    _2908 = _2902;
                }
                _2910 = _2908;
            }
            else
            {
                _2910 = _2898;
            }
            uint _2928 = (2147483648u | ((_1439 & 1023u) << 21u)) | (((uint(rint(powr(_3247, 1.0) * 31.0)) * uint(_2910)) & 31u) << 16u);
            uint _2933 = _2928 | as_type<uint>(half2(float2(_1409.x, 0.0)));
            uint _2938 = _2928 | as_type<uint>(half2(float2(_1409.y, 0.0)));
            int2 _2984 = int2(floor(((_1407 + _1409) * _1406) - float2(0.5)));
            for (int _3248 = 0; _3248 < 4; _3248++)
            {
                int2 _1476 = _2984 + _3290[_3248];
                uint2 _3047 = uint2(_1476);
                if (all(_3047 < _1063))
                {
                    bool _3075;
                    int2 _3094;
                    do
                    {
                        _3094 = cbFI.renderSize;
                        _3075 = any(_3047 >= uint2(_3094));
                        if (_3075)
                        {
                            break;
                        }
                        uint _3088 = atomic_fetch_max_explicit((device atomic_uint*)&_455.rw_optical_flow_motion_vector_field_x_data[(_1476.y * _3094.x) + _1476.x], _2933, memory_order_relaxed);
                        break;
                    } while(false);
                    do
                    {
                        if (_3075)
                        {
                            break;
                        }
                        uint _3122 = atomic_fetch_max_explicit((device atomic_uint*)&_483.rw_optical_flow_motion_vector_field_y_data[(_1476.y * _3094.x) + _1476.x], _2938, memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 3, 2, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_DISOCCLUSION_MASK: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_game_motion_vector_field_x", 0, true},
            {L"r_game_motion_vector_field_y", 1, true},
            {L"r_reconstructed_depth_previous_frame", 2, true},
            {L"r_dilated_depth", 3, false},
            {L"r_reconstructed_depth_interpolated_frame", 4, true},
            {L"r_inpainting_pyramid", 5, false},
            {L"r_input_distortion_field", 6, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_disocclusion_mask", 7, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 8, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct r_reconstructed_depth_previous_frame
{
    uint r_reconstructed_depth_previous_frame_data[1];
};

struct r_reconstructed_depth_interpolated_frame
{
    uint r_reconstructed_depth_interpolated_frame_data[1];
};

struct r_game_motion_vector_field_x
{
    uint r_game_motion_vector_field_x_data[1];
};

struct r_game_motion_vector_field_y
{
    uint r_game_motion_vector_field_y_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 4> _3226 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_game_motion_vector_field_x& _315 [[buffer(0)]], const device r_game_motion_vector_field_y& _340 [[buffer(1)]], const device r_reconstructed_depth_previous_frame& _249 [[buffer(2)]], const device r_reconstructed_depth_interpolated_frame& _283 [[buffer(4)]], constant cbFI_t& cbFI [[buffer(8)]], texture2d<float> r_dilated_depth [[texture(3)]], texture2d<float> r_inpainting_pyramid [[texture(5)]], texture2d<float> r_input_distortion_field [[texture(6)]], texture2d<float, access::write> rw_disocclusion_mask [[texture(7)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _1084 = uint2(cbFI.renderSize);
        bool _1086 = any(gl_GlobalInvocationID.xy >= _1084);
        if (_1086)
        {
            break;
        }
        int2 _1092 = int2(gl_GlobalInvocationID.xy);
        uint _3109;
        do
        {
            if (_1086)
            {
                _3109 = 0u;
                break;
            }
            _3109 = _283.r_reconstructed_depth_interpolated_frame_data[(_1092.y * cbFI.renderSize.x) + _1092.x];
            break;
        } while(false);
        bool _1410;
        float _1285 = as_type<float>(_3109);
        float2 _1172 = float2(_1092) + float2(0.5);
        float2 _1174 = float2(cbFI.renderSize);
        float2 _1175 = _1172 / _1174;
        int2 _1321 = int2(_1172);
        uint _3110;
        do
        {
            _1410 = any(uint2(_1321) >= _1084);
            if (_1410)
            {
                _3110 = 0u;
                break;
            }
            _3110 = _315.r_game_motion_vector_field_x_data[(_1321.y * cbFI.renderSize.x) + _1321.x];
            break;
        } while(false);
        uint _3111;
        do
        {
            if (_1410)
            {
                _3111 = 0u;
                break;
            }
            _3111 = _340.r_game_motion_vector_field_y_data[(_1321.y * cbFI.renderSize.x) + _1321.x];
            break;
        } while(false);
        float _1475 = float((_3110 >> 21u) & 1023u) * 0.000977517105638980865478515625;
        float2 _3140;
        if ((isunordered(_1475, 0.0) || _1475 <= 0.0))
        {
            float4 _3138;
            int2 _3202;
            _3202 = cbFI.renderSize;
            _3138 = float4(0.0);
            int2 _1345;
            float4 _1608;
            int _3137 = 0;
            for (;;)
            {
                bool _1335 = _3137 < 11;
                bool _1341;
                if (_1335)
                {
                    _1341 = _3138.w == 0.0;
                }
                else
                {
                    _1341 = _1335;
                }
                if (_1341)
                {
                    _1345 = _3202 / int2(2);
                    float2 _1620 = (_1175 * float2(_1345)) - float2(0.5);
                    int2 _1623 = int2(floor(_1620));
                    float2 _1663 = fract(_1620);
                    float _1632 = _1663.x;
                    float _1633 = 1.0 - _1632;
                    float _1635 = _1663.y;
                    float _1636 = 1.0 - _1635;
                    spvUnsafeArray<float, 4> _3012 = spvUnsafeArray<float, 4>({ _1633 * _1636, _1632 * _1636, _1633 * _1635, _1632 * _1635 });
                    spvUnsafeArray<float, 4> _2900 = _3012;
                    float _3205;
                    float4 _3206;
                    _3206 = float4(0.0);
                    _3205 = 0.0;
                    float _3223;
                    float4 _3224;
                    for (int _3204 = 0; _3204 < 4; _3206 = _3224, _3205 = _3223, _3204++)
                    {
                        int2 _1569 = _1623 + _3226[_3204];
                        if (all(uint2(_1569) < uint2(_1345)))
                        {
                            float4 _1678 = r_inpainting_pyramid.read(uint2(_1569), _3137);
                            float _1577 = _1678.z;
                            float _1588 = (_2900[_3204] * float(_1577 > 0.0)) * _1577;
                            _3224 = _3206 + (_1678 * _1588);
                            _3223 = _3205 + _1588;
                        }
                        else
                        {
                            _3224 = _3206;
                            _3223 = _3205;
                        }
                    }
                    _1608 = _3206 / float4((_3205 > 0.0) ? _3205 : 1.0);
                    _3202 = _1345;
                    _3138 = _1608;
                    _3137++;
                    continue;
                }
                else
                {
                    break;
                }
            }
            _3140 = _3138.xy;
        }
        else
        {
            _3140 = float2(float2(as_type<half2>(_3110)).x, float2(as_type<half2>(_3111)).x);
        }
        float _1887 = cbFI.fDeviceToViewDepth.y / (_1285 - cbFI.fDeviceToViewDepth.x);
        float2 _1906 = ((_1175 + _3140) * _1174) - float2(0.5);
        int2 _1909 = int2(floor(_1906));
        float2 _1949 = fract(_1906);
        float _1918 = _1949.x;
        float _1919 = 1.0 - _1918;
        float _1921 = _1949.y;
        float _1922 = 1.0 - _1921;
        spvUnsafeArray<float, 4> _2994 = spvUnsafeArray<float, 4>({ _1919 * _1922, _1918 * _1922, _1919 * _1921, _1918 * _1921 });
        spvUnsafeArray<float, 4> _2877 = _2994;
        float _3172;
        float _3173;
        _3173 = 0.0;
        _3172 = 0.0;
        float _3209;
        float _3212;
        for (int _3171 = 0; _3171 < 4; _3173 = _3212, _3172 = _3209, _3171++)
        {
            int2 _1788 = _1909 + _3226[_3171];
            if (all(uint2(_1788) < _1084))
            {
                float _3210;
                float _3213;
                if (_2877[_3171] > 0.001000000047497451305389404296875)
                {
                    int2 _1992 = _1788 + int2(r_input_distortion_field.sample(s_LinearClamp, ((float2(_1788) + float2(0.5)) / _1174), level(0.0)).xy * _1174);
                    uint _3190;
                    do
                    {
                        if (any(uint2(_1992) >= _1084))
                        {
                            _3190 = 0u;
                            break;
                        }
                        _3190 = _249.r_reconstructed_depth_previous_frame_data[(_1992.y * cbFI.renderSize.x) + _1992.x];
                        break;
                    } while(false);
                    float _2065 = as_type<float>(_3190);
                    float _2082 = cbFI.fDeviceToViewDepth.y / (_2065 - cbFI.fDeviceToViewDepth.x);
                    float _1806 = _1887 - _2082;
                    float _3211;
                    float _3214;
                    if (_1806 > 0.0)
                    {
                        float _2149 = cbFI.fDeviceToViewDepth.y / (fast::min(_2065, _1285) - cbFI.fDeviceToViewDepth.x);
                        float2 _2161 = ((float2(int2(_1174 * 0.5)) / _1174) * float2(2.0, -2.0)) + float2(-1.0, 1.0);
                        _3214 = _3173 + (float(((((1.3699999726668465882539749145508e-05 * (length(float3((cbFI.fDeviceToViewDepth.z * (-1.0)) * _2149, cbFI.fDeviceToViewDepth.w * _2149, _2149)) / length(float3((cbFI.fDeviceToViewDepth.z * _2161.x) * _2149, (cbFI.fDeviceToViewDepth.w * _2161.y) * _2149, _2149)))) * length(_1174)) * fast::min(_1887, _2082)) / _1806) >= 1.0) * _2877[_3171]);
                        _3211 = _3172 + _2877[_3171];
                    }
                    else
                    {
                        _3214 = _3173;
                        _3211 = _3172;
                    }
                    _3213 = _3214;
                    _3210 = _3211;
                }
                else
                {
                    _3213 = _3173;
                    _3210 = _3172;
                }
                _3212 = _3213;
                _3209 = _3210;
            }
            else
            {
                _3212 = _3173;
                _3209 = _3172;
            }
        }
        float _3174;
        if (_3172 > 0.0)
        {
            _3174 = fast::clamp(1.0 - (_3173 / _3172), 0.0, 1.0);
        }
        else
        {
            _3174 = 0.0;
        }
        float2 _2436 = ((_1175 - _3140) * _1174) - float2(0.5);
        int2 _2439 = int2(floor(_2436));
        float2 _2479 = fract(_2436);
        float _2448 = _2479.x;
        float _2449 = 1.0 - _2448;
        float _2451 = _2479.y;
        float _2452 = 1.0 - _2451;
        spvUnsafeArray<float, 4> _2976 = spvUnsafeArray<float, 4>({ _2449 * _2452, _2448 * _2452, _2449 * _2451, _2448 * _2451 });
        spvUnsafeArray<float, 4> _2854 = _2976;
        float _3176;
        float _3177;
        _3177 = 0.0;
        _3176 = 0.0;
        float _3215;
        float _3218;
        for (int _3175 = 0; _3175 < 4; _3177 = _3218, _3176 = _3215, _3175++)
        {
            int2 _2318 = _2439 + _3226[_3175];
            if (all(uint2(_2318) < _1084))
            {
                float _3216;
                float _3219;
                if (_2854[_3175] > 0.001000000047497451305389404296875)
                {
                    float4 _2600 = r_dilated_depth.read(uint2((_2318 + int2(r_input_distortion_field.sample(s_LinearClamp, ((float2(_2318) + float2(0.5)) / _1174), level(0.0)).xy * _1174))), 0);
                    float _2601 = _2600.x;
                    float _2612 = cbFI.fDeviceToViewDepth.y / (_2601 - cbFI.fDeviceToViewDepth.x);
                    float _2336 = _1887 - _2612;
                    float _3217;
                    float _3220;
                    if (_2336 > 0.0)
                    {
                        float _2679 = cbFI.fDeviceToViewDepth.y / (fast::min(_2601, _1285) - cbFI.fDeviceToViewDepth.x);
                        float2 _2691 = ((float2(int2(_1174 * 0.5)) / _1174) * float2(2.0, -2.0)) + float2(-1.0, 1.0);
                        _3220 = _3177 + (float(((((1.3699999726668465882539749145508e-05 * (length(float3((cbFI.fDeviceToViewDepth.z * (-1.0)) * _2679, cbFI.fDeviceToViewDepth.w * _2679, _2679)) / length(float3((cbFI.fDeviceToViewDepth.z * _2691.x) * _2679, (cbFI.fDeviceToViewDepth.w * _2691.y) * _2679, _2679)))) * length(_1174)) * fast::min(_1887, _2612)) / _2336) >= 1.0) * _2854[_3175]);
                        _3217 = _3176 + _2854[_3175];
                    }
                    else
                    {
                        _3220 = _3177;
                        _3217 = _3176;
                    }
                    _3219 = _3220;
                    _3216 = _3217;
                }
                else
                {
                    _3219 = _3177;
                    _3216 = _3176;
                }
                _3218 = _3219;
                _3215 = _3216;
            }
            else
            {
                _3218 = _3177;
                _3215 = _3176;
            }
        }
        float _3178;
        if (_3176 > 0.0)
        {
            _3178 = fast::clamp(1.0 - (_3177 / _3176), 0.0, 1.0);
        }
        else
        {
            _3178 = 0.0;
        }
        float2 _1201 = float2(float2(1.0 - _3174, 1.0 - _3178) >= float2(0.001000000047497451305389404296875));
        float2 _1204 = _3140 * 2.0;
        rw_disocclusion_mask.write(float4(fast::clamp(_1201.x + float(!all(uint2(int2((_1175 + _1204) * _1174)) < _1084)), 0.0, 1.0), fast::clamp(_1201.y + float(!all(uint2(int2((_1175 - _1204) * _1174)) < _1084)), 0.0, 1.0), 0.0, 0.0), uint2(_1092));
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 7, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INTERPOLATION: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_game_motion_vector_field_x", 0, true},
            {L"r_game_motion_vector_field_y", 1, true},
            {L"r_optical_flow_motion_vector_field_x", 2, true},
            {L"r_optical_flow_motion_vector_field_y", 3, true},
            {L"r_previous_interpolation_source", 4, false},
            {L"r_current_interpolation_source", 5, false},
            {L"r_disocclusion_mask", 6, false},
            {L"r_inpainting_pyramid", 7, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_output", 9, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 10, true},
        };
        static constexpr Ffx31Binding srvBuffer[] = {
            {L"r_counters", 8, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct r_game_motion_vector_field_x
{
    uint r_game_motion_vector_field_x_data[1];
};

struct r_game_motion_vector_field_y
{
    uint r_game_motion_vector_field_y_data[1];
};

struct r_optical_flow_motion_vector_field_x
{
    uint r_optical_flow_motion_vector_field_x_data[1];
};

struct r_optical_flow_motion_vector_field_y
{
    uint r_optical_flow_motion_vector_field_y_data[1];
};

struct FrameInterpolationCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 4> _6087 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_game_motion_vector_field_x& _539 [[buffer(0)]], const device r_game_motion_vector_field_y& _565 [[buffer(1)]], const device r_optical_flow_motion_vector_field_x& _603 [[buffer(2)]], const device r_optical_flow_motion_vector_field_y& _628 [[buffer(3)]], const device FrameInterpolationCounters_t& r_counters [[buffer(8)]], constant cbFI_t& cbFI [[buffer(10)]], texture2d<float> r_previous_interpolation_source [[texture(4)]], texture2d<float> r_current_interpolation_source [[texture(5)]], texture2d<float> r_disocclusion_mask [[texture(6)]], texture2d<float> r_inpainting_pyramid [[texture(7)]], texture2d<float, access::write> rw_output [[texture(9)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        if (any(gl_GlobalInvocationID.xy >= uint2(cbFI.displaySize)))
        {
            break;
        }
        int2 _1686 = int2(gl_GlobalInvocationID.xy);
        int _1783 = _1686.x;
        bool _1786 = _1783 >= cbFI.interpolationRectBase.x;
        bool _1797;
        if (_1786)
        {
            _1797 = _1783 < (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
        }
        else
        {
            _1797 = _1786;
        }
        bool _1805;
        if (_1797)
        {
            _1805 = _1686.y >= cbFI.interpolationRectBase.y;
        }
        else
        {
            _1805 = _1797;
        }
        bool _1816;
        if (_1805)
        {
            _1816 = _1686.y < (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
        }
        else
        {
            _1816 = _1805;
        }
        bool _1752;
        if (_1816)
        {
            _1752 = r_counters.data[1] == 0u;
        }
        else
        {
            _1752 = !_1816;
        }
        float3 _5936;
        float _5937;
        if (_1752)
        {
            _5937 = 0.0;
            _5936 = r_current_interpolation_source.read(uint2(_1686), 0).xyz;
        }
        else
        {
            uint2 _2247;
            bool _2249;
            float2 _1922 = float2(cbFI.interpolationRectSize);
            float2 _1923 = (float2(gl_GlobalInvocationID.xy - uint2(cbFI.interpolationRectBase)) + float2(0.5)) / _1922;
            float2 _1929 = float2(cbFI.displaySize);
            float2 _1930 = (float2(gl_GlobalInvocationID.xy) + float2(0.5)) / _1929;
            float2 _1933 = float2(cbFI.renderSize);
            float2 _1942 = _1922 / _1929;
            int2 _2160 = int2(_1923 * _1933);
            uint _5492;
            do
            {
                _2247 = uint2(cbFI.renderSize);
                _2249 = any(uint2(_2160) >= _2247);
                if (_2249)
                {
                    _5492 = 0u;
                    break;
                }
                _5492 = _539.r_game_motion_vector_field_x_data[(_2160.y * cbFI.renderSize.x) + _2160.x];
                break;
            } while(false);
            uint _5493;
            do
            {
                if (_2249)
                {
                    _5493 = 0u;
                    break;
                }
                _5493 = _565.r_game_motion_vector_field_y_data[(_2160.y * cbFI.renderSize.x) + _2160.x];
                break;
            } while(false);
            float _2314 = float((_5492 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            float2 _5538;
            if ((isunordered(_2314, 0.0) || _2314 <= 0.0))
            {
                float4 _5536;
                int2 _5929;
                _5929 = cbFI.renderSize;
                _5536 = float4(0.0);
                int2 _2184;
                float4 _2447;
                int _5535 = 0;
                for (;;)
                {
                    bool _2174 = _5535 < 11;
                    bool _2180;
                    if (_2174)
                    {
                        _2180 = _5536.w == 0.0;
                    }
                    else
                    {
                        _2180 = _2174;
                    }
                    if (_2180)
                    {
                        _2184 = _5929 / int2(2);
                        float2 _2459 = (_1923 * float2(_2184)) - float2(0.5);
                        int2 _2462 = int2(floor(_2459));
                        float2 _2502 = fract(_2459);
                        float _2471 = _2502.x;
                        float _2472 = 1.0 - _2471;
                        float _2474 = _2502.y;
                        float _2475 = 1.0 - _2474;
                        spvUnsafeArray<float, 4> _5328 = spvUnsafeArray<float, 4>({ _2472 * _2475, _2471 * _2475, _2472 * _2474, _2471 * _2474 });
                        spvUnsafeArray<float, 4> _5122 = _5328;
                        float _5932;
                        float4 _5933;
                        _5933 = float4(0.0);
                        _5932 = 0.0;
                        float _6084;
                        float4 _6085;
                        for (int _5931 = 0; _5931 < 4; _5933 = _6085, _5932 = _6084, _5931++)
                        {
                            int2 _2408 = _2462 + _6087[_5931];
                            if (all(uint2(_2408) < uint2(_2184)))
                            {
                                float4 _2517 = r_inpainting_pyramid.read(uint2(_2408), _5535);
                                float _2416 = _2517.z;
                                float _2427 = (_5122[_5931] * float(_2416 > 0.0)) * _2416;
                                _6085 = _5933 + (_2517 * _2427);
                                _6084 = _5932 + _2427;
                            }
                            else
                            {
                                _6085 = _5933;
                                _6084 = _5932;
                            }
                        }
                        _2447 = _5933 / float4((_5932 > 0.0) ? _5932 : 1.0);
                        _5929 = _2184;
                        _5536 = _2447;
                        _5535++;
                        continue;
                    }
                    else
                    {
                        break;
                    }
                }
                _5538 = _5536.xy;
            }
            else
            {
                _5538 = float2(float2(as_type<half2>(_5492)).x, float2(as_type<half2>(_5493)).x);
            }
            float2 _2207 = _1923 - _5538;
            float _2521 = _2207.x;
            bool _2522 = _2521 > 0.0;
            bool _2528;
            if (_2522)
            {
                _2528 = _2521 < 1.0;
            }
            else
            {
                _2528 = _2522;
            }
            bool _2540;
            if (_2528)
            {
                float _2531 = _2207.y;
                bool _2532 = _2531 > 0.0;
                bool _2538;
                if (_2532)
                {
                    _2538 = _2531 < 1.0;
                }
                else
                {
                    _2538 = _2532;
                }
                _2540 = _2538;
            }
            else
            {
                _2540 = _2528;
            }
            float2 _2214 = _1923 + _5538;
            float _2544 = _2214.x;
            bool _2545 = _2544 > 0.0;
            bool _2551;
            if (_2545)
            {
                _2551 = _2544 < 1.0;
            }
            else
            {
                _2551 = _2545;
            }
            bool _2563;
            if (_2551)
            {
                float _2554 = _2214.y;
                bool _2555 = _2554 > 0.0;
                bool _2561;
                if (_2555)
                {
                    _2561 = _2554 < 1.0;
                }
                else
                {
                    _2561 = _2555;
                }
                _2563 = _2561;
            }
            else
            {
                _2563 = _2551;
            }
            int2 _2585 = int2(float2(int2((float2(1.0) / cbFI.opticalFlowScale) / float2(int2(cbFI.opticalFlowBlockSize))) * int2(1)) * 1.0);
            float2 _2718 = (_1930 * float2(_2585)) - float2(0.5);
            int2 _2721 = int2(floor(_2718));
            float2 _2761 = fract(_2718);
            float _2730 = _2761.x;
            float _2731 = 1.0 - _2730;
            float _2733 = _2761.y;
            float _2734 = 1.0 - _2733;
            spvUnsafeArray<float, 4> _5310 = spvUnsafeArray<float, 4>({ _2731 * _2734, _2730 * _2734, _2731 * _2733, _2730 * _2733 });
            spvUnsafeArray<float, 4> _5071 = _5310;
            float _5570;
            float2 _5571;
            _5571 = float2(0.0);
            _5570 = 0.0;
            float _5938;
            float2 _5939;
            for (int _5569 = 0; _5569 < 4; _5571 = _5939, _5570 = _5938, _5569++)
            {
                int2 _2600 = _2721 + _6087[_5569];
                uint2 _2798 = uint2(_2600);
                if (all(_2798 < uint2(_2585)))
                {
                    bool _2840;
                    uint _5880;
                    do
                    {
                        _2840 = any(_2798 >= _2247);
                        if (_2840)
                        {
                            _5880 = 0u;
                            break;
                        }
                        _5880 = _603.r_optical_flow_motion_vector_field_x_data[(_2600.y * cbFI.renderSize.x) + _2600.x];
                        break;
                    } while(false);
                    uint _5881;
                    do
                    {
                        if (_2840)
                        {
                            _5881 = 0u;
                            break;
                        }
                        _5881 = _628.r_optical_flow_motion_vector_field_y_data[(_2600.y * cbFI.renderSize.x) + _2600.x];
                        break;
                    } while(false);
                    _5939 = _5571 + (float2(float2(as_type<half2>(_5880)).x, float2(as_type<half2>(_5881)).x) * _5071[_5569]);
                    _5938 = _5570 + _5071[_5569];
                }
                else
                {
                    _5939 = _5571;
                    _5938 = _5570;
                }
            }
            float2 _5574;
            if (_5570 > 0.0)
            {
                _5574 = _5571 / float2(_5570);
            }
            else
            {
                _5574 = _5571;
            }
            float2 _1954 = float2(fast::clamp(r_disocclusion_mask.sample(s_LinearClamp, (_1923 * (_1933 / float2(cbFI.maxRenderSize))), level(0.0)).xy, float2(0.0), float2(1.0)) == float2(1.0));
            float2 _3142 = ((_1930 + (_5538 * _1942)) * _1929) - float2(0.5);
            int2 _3145 = int2(floor(_3142));
            float2 _3185 = fract(_3142);
            float _3154 = _3185.x;
            float _3155 = 1.0 - _3154;
            float _3157 = _3185.y;
            float _3158 = 1.0 - _3157;
            spvUnsafeArray<float, 4> _5292 = spvUnsafeArray<float, 4>({ _3155 * _3158, _3154 * _3158, _3155 * _3157, _3154 * _3157 });
            spvUnsafeArray<float, 4> _5006 = _5292;
            float _5599;
            float3 _5600;
            _5600 = float3(0.0);
            _5599 = 0.0;
            float _5942;
            float3 _5943;
            for (int _5598 = 0; _5598 < 4; _5600 = _5943, _5599 = _5942, _5598++)
            {
                int2 _3074 = _3145 + _6087[_5598];
                int _3197 = _3074.x;
                bool _3200 = _3197 >= cbFI.interpolationRectBase.x;
                bool _3211;
                if (_3200)
                {
                    _3211 = _3197 < (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
                }
                else
                {
                    _3211 = _3200;
                }
                bool _3219;
                if (_3211)
                {
                    _3219 = _3074.y >= cbFI.interpolationRectBase.y;
                }
                else
                {
                    _3219 = _3211;
                }
                bool _3230;
                if (_3219)
                {
                    _3230 = _3074.y < (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
                }
                else
                {
                    _3230 = _3219;
                }
                if (_3230)
                {
                    _5943 = _5600 + (r_previous_interpolation_source.read(uint2(_3074), 0).xyz * _5006[_5598]);
                    _5942 = _5599 + _5006[_5598];
                }
                else
                {
                    _5943 = _5600;
                    _5942 = _5599;
                }
            }
            float3 _5601;
            if (_5599 != 0.0)
            {
                _5601 = _5600 / float3(_5599);
            }
            else
            {
                _5601 = float3(0.0);
            }
            float2 _3555 = ((_1930 + ((-_5538) * _1942)) * _1929) - float2(0.5);
            int2 _3558 = int2(floor(_3555));
            float2 _3598 = fract(_3555);
            float _3567 = _3598.x;
            float _3568 = 1.0 - _3567;
            float _3570 = _3598.y;
            float _3571 = 1.0 - _3570;
            spvUnsafeArray<float, 4> _5274 = spvUnsafeArray<float, 4>({ _3568 * _3571, _3567 * _3571, _3568 * _3570, _3567 * _3570 });
            spvUnsafeArray<float, 4> _4966 = _5274;
            float _5636;
            float3 _5637;
            _5637 = float3(0.0);
            _5636 = 0.0;
            float _5957;
            float3 _5958;
            for (int _5635 = 0; _5635 < 4; _5637 = _5958, _5636 = _5957, _5635++)
            {
                int2 _3487 = _3558 + _6087[_5635];
                int _3610 = _3487.x;
                bool _3613 = _3610 >= cbFI.interpolationRectBase.x;
                bool _3624;
                if (_3613)
                {
                    _3624 = _3610 < (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
                }
                else
                {
                    _3624 = _3613;
                }
                bool _3632;
                if (_3624)
                {
                    _3632 = _3487.y >= cbFI.interpolationRectBase.y;
                }
                else
                {
                    _3632 = _3624;
                }
                bool _3643;
                if (_3632)
                {
                    _3643 = _3487.y < (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
                }
                else
                {
                    _3643 = _3632;
                }
                if (_3643)
                {
                    _5958 = _5637 + (r_current_interpolation_source.read(uint2(_3487), 0).xyz * _4966[_5635]);
                    _5957 = _5636 + _4966[_5635];
                }
                else
                {
                    _5958 = _5637;
                    _5957 = _5636;
                }
            }
            float3 _5638;
            if (_5636 != 0.0)
            {
                _5638 = _5637 / float3(_5636);
            }
            else
            {
                _5638 = float3(0.0);
            }
            float2 _3968 = ((_1930 + (_5574 * _1942)) * _1929) - float2(0.5);
            int2 _3971 = int2(floor(_3968));
            float2 _4011 = fract(_3968);
            float _3980 = _4011.x;
            float _3981 = 1.0 - _3980;
            float _3983 = _4011.y;
            float _3984 = 1.0 - _3983;
            spvUnsafeArray<float, 4> _5256 = spvUnsafeArray<float, 4>({ _3981 * _3984, _3980 * _3984, _3981 * _3983, _3980 * _3983 });
            spvUnsafeArray<float, 4> _4926 = _5256;
            float _5675;
            float3 _5676;
            _5676 = float3(0.0);
            _5675 = 0.0;
            float _5977;
            float3 _5978;
            for (int _5674 = 0; _5674 < 4; _5676 = _5978, _5675 = _5977, _5674++)
            {
                int2 _3900 = _3971 + _6087[_5674];
                int _4023 = _3900.x;
                bool _4026 = _4023 >= cbFI.interpolationRectBase.x;
                bool _4037;
                if (_4026)
                {
                    _4037 = _4023 < (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
                }
                else
                {
                    _4037 = _4026;
                }
                bool _4045;
                if (_4037)
                {
                    _4045 = _3900.y >= cbFI.interpolationRectBase.y;
                }
                else
                {
                    _4045 = _4037;
                }
                bool _4056;
                if (_4045)
                {
                    _4056 = _3900.y < (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
                }
                else
                {
                    _4056 = _4045;
                }
                if (_4056)
                {
                    _5978 = _5676 + (r_previous_interpolation_source.read(uint2(_3900), 0).xyz * _4926[_5674]);
                    _5977 = _5675 + _4926[_5674];
                }
                else
                {
                    _5978 = _5676;
                    _5977 = _5675;
                }
            }
            float3 _5677;
            if (_5675 != 0.0)
            {
                _5677 = _5676 / float3(_5675);
            }
            else
            {
                _5677 = float3(0.0);
            }
            float2 _4381 = ((_1930 + ((-_5574) * _1942)) * _1929) - float2(0.5);
            int2 _4384 = int2(floor(_4381));
            float2 _4424 = fract(_4381);
            float _4393 = _4424.x;
            float _4394 = 1.0 - _4393;
            float _4396 = _4424.y;
            float _4397 = 1.0 - _4396;
            spvUnsafeArray<float, 4> _5238 = spvUnsafeArray<float, 4>({ _4394 * _4397, _4393 * _4397, _4394 * _4396, _4393 * _4396 });
            spvUnsafeArray<float, 4> _4886 = _5238;
            float _5717;
            float3 _5718;
            _5718 = float3(0.0);
            _5717 = 0.0;
            float _6002;
            float3 _6003;
            for (int _5716 = 0; _5716 < 4; _5718 = _6003, _5717 = _6002, _5716++)
            {
                int2 _4313 = _4384 + _6087[_5716];
                int _4436 = _4313.x;
                bool _4439 = _4436 >= cbFI.interpolationRectBase.x;
                bool _4450;
                if (_4439)
                {
                    _4450 = _4436 < (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
                }
                else
                {
                    _4450 = _4439;
                }
                bool _4458;
                if (_4450)
                {
                    _4458 = _4313.y >= cbFI.interpolationRectBase.y;
                }
                else
                {
                    _4458 = _4450;
                }
                bool _4469;
                if (_4458)
                {
                    _4469 = _4313.y < (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
                }
                else
                {
                    _4469 = _4458;
                }
                if (_4469)
                {
                    _6003 = _5718 + (r_current_interpolation_source.read(uint2(_4313), 0).xyz * _4886[_5716]);
                    _6002 = _5717 + _4886[_5716];
                }
                else
                {
                    _6003 = _5718;
                    _6002 = _5717;
                }
            }
            float3 _5719;
            if (_5717 != 0.0)
            {
                _5719 = _5718 / float3(_5717);
            }
            else
            {
                _5719 = float3(0.0);
            }
            float _1991 = _1954.x * float(_2563);
            float _1999 = _1954.y * float(_2540);
            bool _2036 = _5599 == 0.0;
            float3 _5819;
            if (_2036)
            {
                _5819 = _5638;
            }
            else
            {
                _5819 = select(mix(_5601, _5638, float3(fast::clamp((0.5 + (0.5 * (1.0 - _1991))) - (0.5 * (1.0 - _1999)), 0.0, 1.0))), _5601, bool3(_5636 == 0.0));
            }
            bool _2057;
            if (_2036)
            {
                _2057 = _5636 == 0.0;
            }
            else
            {
                _2057 = _2036;
            }
            bool _2062 = _5675 > 0.0;
            bool _2068;
            if (_2062)
            {
                _2068 = _5717 > 0.0;
            }
            else
            {
                _2068 = _2062;
            }
            float _5806;
            if (_2068)
            {
                _5806 = 0.5;
            }
            else
            {
                _5806 = _2062 ? 0.0 : 1.0;
            }
            float _4754 = fast::max(length(_5677), length(_5719));
            float _5808;
            if (_4754 > 0.0)
            {
                float3 _4741 = float3(_4754);
                _5808 = dot(_5677 / _4741, _5719 / _4741);
            }
            else
            {
                _5808 = 1.0;
            }
            float _4781 = fast::max(length(_5601), length(_5638));
            float _5809;
            if (_4781 > 0.0)
            {
                float3 _4768 = float3(_4781);
                _5809 = dot(_5601 / _4768, _5638 / _4768);
            }
            else
            {
                _5809 = 1.0;
            }
            _5937 = _2057 ? 1.0 : fast::clamp(fast::max(0.0, float(length(float2(_1991, _1999)) <= 0.001000000047497451305389404296875)), 0.0, 1.0);
            _5936 = mix(mix(_5677, _5719, float3(_5806)), _5819, float3(fast::clamp(mix(powr(fast::clamp(mix(fast::max(0.001000000047497451305389404296875, _5809), 1.0, fast::clamp(fast::clamp(1.0 - fast::min(_1991, _1999), 0.0, 1.0), 0.0, 1.0)) / fast::max(0.001000000047497451305389404296875, _5808), 0.0, 1.0), 1.0), 1.0, float(r_counters.data[1] < 10u)), 0.0, 1.0)));
        }
        rw_output.write(float4(_5936, _5937), uint2(_1686));
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 8, 1, 1, srvBuffer, nullptr, 1, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INPAINTING_PYRAMID: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_output", 0, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_inpainting_pyramid0", 2, false},
            {L"rw_inpainting_pyramid1", 3, false},
            {L"rw_inpainting_pyramid2", 4, false},
            {L"rw_inpainting_pyramid3", 5, false},
            {L"rw_inpainting_pyramid4", 6, false},
            {L"rw_inpainting_pyramid5", 7, false},
            {L"rw_inpainting_pyramid6", 8, false},
            {L"rw_inpainting_pyramid7", 9, false},
            {L"rw_inpainting_pyramid8", 10, false},
            {L"rw_inpainting_pyramid9", 11, false},
            {L"rw_inpainting_pyramid10", 12, false},
            {L"rw_inpainting_pyramid11", 13, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 15, true},
            {L"cbInpaintingPyramid", 16, true},
        };
        static constexpr Ffx31Binding uavBuffer[] = {
            {L"rw_counters", 1, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct cbInpaintingPyramid_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
};

struct FrameInterpolationRWCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(volatile device FrameInterpolationRWCounters_t& rw_counters [[buffer(1)]], constant cbFI_t& cbFI [[buffer(15)]], constant cbInpaintingPyramid_t& cbInpaintingPyramid [[buffer(16)]], texture2d<float> r_output [[texture(0)]], texture2d<float, access::write> rw_inpainting_pyramid0 [[texture(2)]], texture2d<float, access::write> rw_inpainting_pyramid1 [[texture(3)]], texture2d<float, access::write> rw_inpainting_pyramid2 [[texture(4)]], texture2d<float, access::write> rw_inpainting_pyramid3 [[texture(5)]], texture2d<float, access::write> rw_inpainting_pyramid4 [[texture(6)]], texture2d<float, access::read_write> rw_inpainting_pyramid5 [[texture(7)]], texture2d<float, access::write> rw_inpainting_pyramid6 [[texture(8)]], texture2d<float, access::write> rw_inpainting_pyramid7 [[texture(9)]], texture2d<float, access::write> rw_inpainting_pyramid8 [[texture(10)]], texture2d<float, access::write> rw_inpainting_pyramid9 [[texture(11)]], texture2d<float, access::write> rw_inpainting_pyramid10 [[texture(12)]], texture2d<float, access::write> rw_inpainting_pyramid11 [[texture(13)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _1920 = uint2(int3(gl_WorkGroupID).xy) + cbInpaintingPyramid.workGroupOffset;
    do
    {
        uint _2161;
        int _2162;
        uint _2164;
        int _2165;
        int2 _2166;
        int2 _2176;
        uint _1962 = gl_LocalInvocationIndex % 64u;
        uint _1970 = insert_bits(extract_bits(_1962, uint(2), uint(3)), _1962, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _1976 = insert_bits(extract_bits(_1962, uint(3), uint(3)), extract_bits(_1962, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2159 = int2(_1920 * uint2(64u));
            _2161 = _1970 * 2u;
            _2162 = int(_2161);
            _2164 = _1976 * 2u;
            _2165 = int(_2164);
            _2166 = int2(_2162, _2165);
            int2 _2167 = _2159 + _2166;
            int2 _2171 = int2(_1920 * uint2(32u));
            int _2173 = int(_1970);
            int _2175 = int(_1976);
            _2176 = int2(_2173, _2175);
            uint2 _2179 = uint2(_2167);
            float _2484 = float(cbFI.displaySize.x > 0);
            float4 _2485 = r_output.read(uint2(_2167), 0) * _2484;
            _2485.w = fast::clamp(1.0 - _2485.w, 0.0, 1.0);
            int _2492 = _2167.x;
            bool _2495 = _2492 < cbFI.interpolationRectBase.x;
            bool _2507;
            if (!_2495)
            {
                _2507 = _2492 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2507 = _2495;
            }
            bool _2516;
            if (!_2507)
            {
                _2516 = _2167.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2516 = _2507;
            }
            bool _2528;
            if (!_2516)
            {
                _2528 = _2167.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2528 = _2516;
            }
            float4 _11173;
            if (_2528)
            {
                float4 _10738 = _2485;
                _10738.w = 0.0;
                _11173 = _10738;
            }
            else
            {
                _11173 = _2485;
            }
            int2 _2458 = int2(_2179 + uint2(0u, 1u));
            float4 _2581 = r_output.read(uint2(_2458), 0) * _2484;
            _2581.w = fast::clamp(1.0 - _2581.w, 0.0, 1.0);
            int _2588 = _2458.x;
            bool _2591 = _2588 < cbFI.interpolationRectBase.x;
            bool _2603;
            if (!_2591)
            {
                _2603 = _2588 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2603 = _2591;
            }
            bool _2612;
            if (!_2603)
            {
                _2612 = _2458.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2612 = _2603;
            }
            bool _2624;
            if (!_2612)
            {
                _2624 = _2458.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2624 = _2612;
            }
            float4 _11177;
            if (_2624)
            {
                float4 _10747 = _2581;
                _10747.w = 0.0;
                _11177 = _10747;
            }
            else
            {
                _11177 = _2581;
            }
            int2 _2462 = int2(_2179 + uint2(1u, 0u));
            float4 _2677 = r_output.read(uint2(_2462), 0) * _2484;
            _2677.w = fast::clamp(1.0 - _2677.w, 0.0, 1.0);
            int _2684 = _2462.x;
            bool _2687 = _2684 < cbFI.interpolationRectBase.x;
            bool _2699;
            if (!_2687)
            {
                _2699 = _2684 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2699 = _2687;
            }
            bool _2708;
            if (!_2699)
            {
                _2708 = _2462.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2708 = _2699;
            }
            bool _2720;
            if (!_2708)
            {
                _2720 = _2462.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2720 = _2708;
            }
            float4 _11181;
            if (_2720)
            {
                float4 _10756 = _2677;
                _10756.w = 0.0;
                _11181 = _10756;
            }
            else
            {
                _11181 = _2677;
            }
            int2 _2466 = int2(_2179 + uint2(1u));
            float4 _2773 = r_output.read(uint2(_2466), 0) * _2484;
            _2773.w = fast::clamp(1.0 - _2773.w, 0.0, 1.0);
            int _2780 = _2466.x;
            bool _2783 = _2780 < cbFI.interpolationRectBase.x;
            bool _2795;
            if (!_2783)
            {
                _2795 = _2780 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2795 = _2783;
            }
            bool _2804;
            if (!_2795)
            {
                _2804 = _2466.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2804 = _2795;
            }
            bool _2816;
            if (!_2804)
            {
                _2816 = _2466.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2816 = _2804;
            }
            float4 _11185;
            if (_2816)
            {
                float4 _10765 = _2773;
                _10765.w = 0.0;
                _11185 = _10765;
            }
            else
            {
                _11185 = _2773;
            }
            float4 _11186;
            do
            {
                float _2884 = ((_11173.w + _11177.w) + _11181.w) + _11185.w;
                if (_2884 == 0.0)
                {
                    _11186 = float4(0.0);
                    break;
                }
                _11186 = ((((_11173 * _11173.w) + (_11177 * _11177.w)) + (_11181 * _11181.w)) + (_11185 * _11185.w)) / float4(_2884);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11186, uint2((_2171 + _2176)));
            int _2195 = int(_2161 + 32u);
            int2 _2200 = _2159 + int2(_2195, _2165);
            int _2207 = int(_1970 + 16u);
            uint2 _2213 = uint2(_2200);
            float4 _3080 = r_output.read(uint2(_2200), 0) * _2484;
            _3080.w = fast::clamp(1.0 - _3080.w, 0.0, 1.0);
            int _3087 = _2200.x;
            bool _3090 = _3087 < cbFI.interpolationRectBase.x;
            bool _3102;
            if (!_3090)
            {
                _3102 = _3087 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3102 = _3090;
            }
            bool _3111;
            if (!_3102)
            {
                _3111 = _2200.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3111 = _3102;
            }
            bool _3123;
            if (!_3111)
            {
                _3123 = _2200.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3123 = _3111;
            }
            float4 _11207;
            if (_3123)
            {
                float4 _10786 = _3080;
                _10786.w = 0.0;
                _11207 = _10786;
            }
            else
            {
                _11207 = _3080;
            }
            int2 _3053 = int2(_2213 + uint2(0u, 1u));
            float4 _3176 = r_output.read(uint2(_3053), 0) * _2484;
            _3176.w = fast::clamp(1.0 - _3176.w, 0.0, 1.0);
            int _3183 = _3053.x;
            bool _3186 = _3183 < cbFI.interpolationRectBase.x;
            bool _3198;
            if (!_3186)
            {
                _3198 = _3183 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3198 = _3186;
            }
            bool _3207;
            if (!_3198)
            {
                _3207 = _3053.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3207 = _3198;
            }
            bool _3219;
            if (!_3207)
            {
                _3219 = _3053.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3219 = _3207;
            }
            float4 _11211;
            if (_3219)
            {
                float4 _10795 = _3176;
                _10795.w = 0.0;
                _11211 = _10795;
            }
            else
            {
                _11211 = _3176;
            }
            int2 _3057 = int2(_2213 + uint2(1u, 0u));
            float4 _3272 = r_output.read(uint2(_3057), 0) * _2484;
            _3272.w = fast::clamp(1.0 - _3272.w, 0.0, 1.0);
            int _3279 = _3057.x;
            bool _3282 = _3279 < cbFI.interpolationRectBase.x;
            bool _3294;
            if (!_3282)
            {
                _3294 = _3279 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3294 = _3282;
            }
            bool _3303;
            if (!_3294)
            {
                _3303 = _3057.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3303 = _3294;
            }
            bool _3315;
            if (!_3303)
            {
                _3315 = _3057.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3315 = _3303;
            }
            float4 _11215;
            if (_3315)
            {
                float4 _10804 = _3272;
                _10804.w = 0.0;
                _11215 = _10804;
            }
            else
            {
                _11215 = _3272;
            }
            int2 _3061 = int2(_2213 + uint2(1u));
            float4 _3368 = r_output.read(uint2(_3061), 0) * _2484;
            _3368.w = fast::clamp(1.0 - _3368.w, 0.0, 1.0);
            int _3375 = _3061.x;
            bool _3378 = _3375 < cbFI.interpolationRectBase.x;
            bool _3390;
            if (!_3378)
            {
                _3390 = _3375 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3390 = _3378;
            }
            bool _3399;
            if (!_3390)
            {
                _3399 = _3061.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3399 = _3390;
            }
            bool _3411;
            if (!_3399)
            {
                _3411 = _3061.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3411 = _3399;
            }
            float4 _11219;
            if (_3411)
            {
                float4 _10813 = _3368;
                _10813.w = 0.0;
                _11219 = _10813;
            }
            else
            {
                _11219 = _3368;
            }
            float4 _11220;
            do
            {
                float _3479 = ((_11207.w + _11211.w) + _11215.w) + _11219.w;
                if (_3479 == 0.0)
                {
                    _11220 = float4(0.0);
                    break;
                }
                _11220 = ((((_11207 * _11207.w) + (_11211 * _11211.w)) + (_11215 * _11215.w)) + (_11219 * _11219.w)) / float4(_3479);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11220, uint2((_2171 + int2(_2207, _2175))));
            int _2232 = int(_2164 + 32u);
            int2 _2234 = _2159 + int2(_2162, _2232);
            int _2243 = int(_1976 + 16u);
            uint2 _2247 = uint2(_2234);
            float4 _3675 = r_output.read(uint2(_2234), 0) * _2484;
            _3675.w = fast::clamp(1.0 - _3675.w, 0.0, 1.0);
            int _3682 = _2234.x;
            bool _3685 = _3682 < cbFI.interpolationRectBase.x;
            bool _3697;
            if (!_3685)
            {
                _3697 = _3682 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3697 = _3685;
            }
            bool _3706;
            if (!_3697)
            {
                _3706 = _2234.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3706 = _3697;
            }
            bool _3718;
            if (!_3706)
            {
                _3718 = _2234.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3718 = _3706;
            }
            float4 _11241;
            if (_3718)
            {
                float4 _10834 = _3675;
                _10834.w = 0.0;
                _11241 = _10834;
            }
            else
            {
                _11241 = _3675;
            }
            int2 _3648 = int2(_2247 + uint2(0u, 1u));
            float4 _3771 = r_output.read(uint2(_3648), 0) * _2484;
            _3771.w = fast::clamp(1.0 - _3771.w, 0.0, 1.0);
            int _3778 = _3648.x;
            bool _3781 = _3778 < cbFI.interpolationRectBase.x;
            bool _3793;
            if (!_3781)
            {
                _3793 = _3778 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3793 = _3781;
            }
            bool _3802;
            if (!_3793)
            {
                _3802 = _3648.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3802 = _3793;
            }
            bool _3814;
            if (!_3802)
            {
                _3814 = _3648.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3814 = _3802;
            }
            float4 _11245;
            if (_3814)
            {
                float4 _10843 = _3771;
                _10843.w = 0.0;
                _11245 = _10843;
            }
            else
            {
                _11245 = _3771;
            }
            int2 _3652 = int2(_2247 + uint2(1u, 0u));
            float4 _3867 = r_output.read(uint2(_3652), 0) * _2484;
            _3867.w = fast::clamp(1.0 - _3867.w, 0.0, 1.0);
            int _3874 = _3652.x;
            bool _3877 = _3874 < cbFI.interpolationRectBase.x;
            bool _3889;
            if (!_3877)
            {
                _3889 = _3874 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3889 = _3877;
            }
            bool _3898;
            if (!_3889)
            {
                _3898 = _3652.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3898 = _3889;
            }
            bool _3910;
            if (!_3898)
            {
                _3910 = _3652.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3910 = _3898;
            }
            float4 _11249;
            if (_3910)
            {
                float4 _10852 = _3867;
                _10852.w = 0.0;
                _11249 = _10852;
            }
            else
            {
                _11249 = _3867;
            }
            int2 _3656 = int2(_2247 + uint2(1u));
            float4 _3963 = r_output.read(uint2(_3656), 0) * _2484;
            _3963.w = fast::clamp(1.0 - _3963.w, 0.0, 1.0);
            int _3970 = _3656.x;
            bool _3973 = _3970 < cbFI.interpolationRectBase.x;
            bool _3985;
            if (!_3973)
            {
                _3985 = _3970 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3985 = _3973;
            }
            bool _3994;
            if (!_3985)
            {
                _3994 = _3656.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3994 = _3985;
            }
            bool _4006;
            if (!_3994)
            {
                _4006 = _3656.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4006 = _3994;
            }
            float4 _11253;
            if (_4006)
            {
                float4 _10861 = _3963;
                _10861.w = 0.0;
                _11253 = _10861;
            }
            else
            {
                _11253 = _3963;
            }
            float4 _11254;
            do
            {
                float _4074 = ((_11241.w + _11245.w) + _11249.w) + _11253.w;
                if (_4074 == 0.0)
                {
                    _11254 = float4(0.0);
                    break;
                }
                _11254 = ((((_11241 * _11241.w) + (_11245 * _11245.w)) + (_11249 * _11249.w)) + (_11253 * _11253.w)) / float4(_4074);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11254, uint2((_2171 + int2(_2173, _2243))));
            int2 _2269 = _2159 + int2(_2195, _2232);
            uint2 _2283 = uint2(_2269);
            float4 _4270 = r_output.read(uint2(_2269), 0) * _2484;
            _4270.w = fast::clamp(1.0 - _4270.w, 0.0, 1.0);
            int _4277 = _2269.x;
            bool _4280 = _4277 < cbFI.interpolationRectBase.x;
            bool _4292;
            if (!_4280)
            {
                _4292 = _4277 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4292 = _4280;
            }
            bool _4301;
            if (!_4292)
            {
                _4301 = _2269.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4301 = _4292;
            }
            bool _4313;
            if (!_4301)
            {
                _4313 = _2269.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4313 = _4301;
            }
            float4 _11275;
            if (_4313)
            {
                float4 _10882 = _4270;
                _10882.w = 0.0;
                _11275 = _10882;
            }
            else
            {
                _11275 = _4270;
            }
            int2 _4243 = int2(_2283 + uint2(0u, 1u));
            float4 _4366 = r_output.read(uint2(_4243), 0) * _2484;
            _4366.w = fast::clamp(1.0 - _4366.w, 0.0, 1.0);
            int _4373 = _4243.x;
            bool _4376 = _4373 < cbFI.interpolationRectBase.x;
            bool _4388;
            if (!_4376)
            {
                _4388 = _4373 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4388 = _4376;
            }
            bool _4397;
            if (!_4388)
            {
                _4397 = _4243.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4397 = _4388;
            }
            bool _4409;
            if (!_4397)
            {
                _4409 = _4243.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4409 = _4397;
            }
            float4 _11279;
            if (_4409)
            {
                float4 _10891 = _4366;
                _10891.w = 0.0;
                _11279 = _10891;
            }
            else
            {
                _11279 = _4366;
            }
            int2 _4247 = int2(_2283 + uint2(1u, 0u));
            float4 _4462 = r_output.read(uint2(_4247), 0) * _2484;
            _4462.w = fast::clamp(1.0 - _4462.w, 0.0, 1.0);
            int _4469 = _4247.x;
            bool _4472 = _4469 < cbFI.interpolationRectBase.x;
            bool _4484;
            if (!_4472)
            {
                _4484 = _4469 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4484 = _4472;
            }
            bool _4493;
            if (!_4484)
            {
                _4493 = _4247.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4493 = _4484;
            }
            bool _4505;
            if (!_4493)
            {
                _4505 = _4247.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4505 = _4493;
            }
            float4 _11283;
            if (_4505)
            {
                float4 _10900 = _4462;
                _10900.w = 0.0;
                _11283 = _10900;
            }
            else
            {
                _11283 = _4462;
            }
            int2 _4251 = int2(_2283 + uint2(1u));
            float4 _4558 = r_output.read(uint2(_4251), 0) * _2484;
            _4558.w = fast::clamp(1.0 - _4558.w, 0.0, 1.0);
            int _4565 = _4251.x;
            bool _4568 = _4565 < cbFI.interpolationRectBase.x;
            bool _4580;
            if (!_4568)
            {
                _4580 = _4565 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4580 = _4568;
            }
            bool _4589;
            if (!_4580)
            {
                _4589 = _4251.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4589 = _4580;
            }
            bool _4601;
            if (!_4589)
            {
                _4601 = _4251.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4601 = _4589;
            }
            float4 _11287;
            if (_4601)
            {
                float4 _10909 = _4558;
                _10909.w = 0.0;
                _11287 = _10909;
            }
            else
            {
                _11287 = _4558;
            }
            float4 _11288;
            do
            {
                float _4669 = ((_11275.w + _11279.w) + _11283.w) + _11287.w;
                if (_4669 == 0.0)
                {
                    _11288 = float4(0.0);
                    break;
                }
                _11288 = ((((_11275 * _11275.w) + (_11279 * _11279.w)) + (_11283 * _11283.w)) + (_11287 * _11287.w)) / float4(_4669);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11288, uint2((_2171 + int2(_2207, _2243))));
            if (cbInpaintingPyramid.mips <= 1u)
            {
                break;
            }
            float4 _4810 = spvQuadSwap(_11186, 0u);
            float4 _4812 = spvQuadSwap(_11186, 1u);
            float4 _4814 = spvQuadSwap(_11186, 2u);
            float4 _11409;
            do
            {
                float _4830 = _4810.w;
                float _4832 = _4812.w;
                float _4834 = _4814.w;
                float _4846 = ((_11186.w + _4830) + _4832) + _4834;
                if (_4846 == 0.0)
                {
                    _11409 = float4(0.0);
                    break;
                }
                _11409 = ((((_11186 * _11186.w) + (_4810 * _4830)) + (_4812 * _4832)) + (_4814 * _4834)) / float4(_4846);
                break;
            } while(false);
            float4 _4887 = spvQuadSwap(_11220, 0u);
            float4 _4889 = spvQuadSwap(_11220, 1u);
            float4 _4891 = spvQuadSwap(_11220, 2u);
            float4 _11484;
            do
            {
                float _4907 = _4887.w;
                float _4909 = _4889.w;
                float _4911 = _4891.w;
                float _4923 = ((_11220.w + _4907) + _4909) + _4911;
                if (_4923 == 0.0)
                {
                    _11484 = float4(0.0);
                    break;
                }
                _11484 = ((((_11220 * _11220.w) + (_4887 * _4907)) + (_4889 * _4909)) + (_4891 * _4911)) / float4(_4923);
                break;
            } while(false);
            float4 _4964 = spvQuadSwap(_11254, 0u);
            float4 _4966 = spvQuadSwap(_11254, 1u);
            float4 _4968 = spvQuadSwap(_11254, 2u);
            float4 _11530;
            do
            {
                float _4984 = _4964.w;
                float _4986 = _4966.w;
                float _4988 = _4968.w;
                float _5000 = ((_11254.w + _4984) + _4986) + _4988;
                if (_5000 == 0.0)
                {
                    _11530 = float4(0.0);
                    break;
                }
                _11530 = ((((_11254 * _11254.w) + (_4964 * _4984)) + (_4966 * _4986)) + (_4968 * _4988)) / float4(_5000);
                break;
            } while(false);
            float4 _5041 = spvQuadSwap(_11288, 0u);
            float4 _5043 = spvQuadSwap(_11288, 1u);
            float4 _5045 = spvQuadSwap(_11288, 2u);
            float4 _11547;
            do
            {
                float _5061 = _5041.w;
                float _5063 = _5043.w;
                float _5065 = _5045.w;
                float _5077 = ((_11288.w + _5061) + _5063) + _5065;
                if (_5077 == 0.0)
                {
                    _11547 = float4(0.0);
                    break;
                }
                _11547 = ((((_11288 * _11288.w) + (_5041 * _5061)) + (_5043 * _5063)) + (_5045 * _5065)) / float4(_5077);
                break;
            } while(false);
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2319 = int2(_1920 * uint2(16u));
                uint _2321 = _1970 / 2u;
                int _2322 = int(_2321);
                uint _2324 = _1976 / 2u;
                int _2325 = int(_2324);
                rw_inpainting_pyramid1.write(_11409, uint2((_2319 + int2(_2322, _2325))));
                spdIntermediateR[_2321][_2324] = _11409.x;
                spdIntermediateG[_2321][_2324] = _11409.y;
                spdIntermediateB[_2321][_2324] = _11409.z;
                spdIntermediateA[_2321][_2324] = _11409.w;
                uint _2345 = _2321 + 8u;
                int _2346 = int(_2345);
                rw_inpainting_pyramid1.write(_11484, uint2((_2319 + int2(_2346, _2325))));
                spdIntermediateR[_2345][_2324] = _11484.x;
                spdIntermediateG[_2345][_2324] = _11484.y;
                spdIntermediateB[_2345][_2324] = _11484.z;
                spdIntermediateA[_2345][_2324] = _11484.w;
                uint _2373 = _2324 + 8u;
                int _2374 = int(_2373);
                rw_inpainting_pyramid1.write(_11530, uint2((_2319 + int2(_2322, _2374))));
                spdIntermediateR[_2321][_2373] = _11530.x;
                spdIntermediateG[_2321][_2373] = _11530.y;
                spdIntermediateB[_2321][_2373] = _11530.z;
                spdIntermediateA[_2321][_2373] = _11530.w;
                rw_inpainting_pyramid1.write(_11547, uint2((_2319 + int2(_2346, _2374))));
                spdIntermediateR[_2345][_2373] = _11547.x;
                spdIntermediateG[_2345][_2373] = _11547.y;
                spdIntermediateB[_2345][_2373] = _11547.z;
                spdIntermediateA[_2345][_2373] = _11547.w;
            }
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float4 _5737 = float4(spdIntermediateR[_1970][_1976], spdIntermediateG[_1970][_1976], spdIntermediateB[_1970][_1976], spdIntermediateA[_1970][_1976]);
            float4 _5750 = spvQuadSwap(_5737, 0u);
            float4 _5752 = spvQuadSwap(_5737, 1u);
            float4 _5754 = spvQuadSwap(_5737, 2u);
            float4 _11684;
            do
            {
                float _5770 = _5750.w;
                float _5772 = _5752.w;
                float _5774 = _5754.w;
                float _5786 = ((spdIntermediateA[_1970][_1976] + _5770) + _5772) + _5774;
                if (_5786 == 0.0)
                {
                    _11684 = float4(0.0);
                    break;
                }
                _11684 = ((((_5737 * spdIntermediateA[_1970][_1976]) + (_5750 * _5770)) + (_5752 * _5772)) + (_5754 * _5774)) / float4(_5786);
                break;
            } while(false);
            bool _5692 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_5692)
            {
                uint _5702 = _1976 / 2u;
                rw_inpainting_pyramid2.write(_11684, uint2((int2(_1920 * uint2(8u)) + int2(int(_1970 / 2u), int(_5702)))));
                uint _5714 = _1970 + (_5702 % 2u);
                spdIntermediateR[_5714][_1976] = _11684.x;
                spdIntermediateG[_5714][_1976] = _11684.y;
                spdIntermediateB[_5714][_1976] = _11684.z;
                spdIntermediateA[_5714][_1976] = _11684.w;
            }
            if (cbInpaintingPyramid.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _5956 = _2161 + (_1976 % 2u);
                float4 _6011 = float4(spdIntermediateR[_5956][_2164], spdIntermediateG[_5956][_2164], spdIntermediateB[_5956][_2164], spdIntermediateA[_5956][_2164]);
                float4 _6024 = spvQuadSwap(_6011, 0u);
                float4 _6026 = spvQuadSwap(_6011, 1u);
                float4 _6028 = spvQuadSwap(_6011, 2u);
                float4 _11698;
                do
                {
                    float _6044 = _6024.w;
                    float _6046 = _6026.w;
                    float _6048 = _6028.w;
                    float _6060 = ((spdIntermediateA[_5956][_2164] + _6044) + _6046) + _6048;
                    if (_6060 == 0.0)
                    {
                        _11698 = float4(0.0);
                        break;
                    }
                    _11698 = ((((_6011 * spdIntermediateA[_5956][_2164]) + (_6024 * _6044)) + (_6026 * _6046)) + (_6028 * _6048)) / float4(_6060);
                    break;
                } while(false);
                if (_5692)
                {
                    uint _5974 = _1976 / 2u;
                    rw_inpainting_pyramid3.write(_11698, uint2((int2(_1920 * uint2(4u)) + int2(int(_1970 / 2u), int(_5974)))));
                    uint _5986 = _2161 + _5974;
                    spdIntermediateR[_5986][_2164] = _11698.x;
                    spdIntermediateG[_5986][_2164] = _11698.y;
                    spdIntermediateB[_5986][_2164] = _11698.z;
                    spdIntermediateA[_5986][_2164] = _11698.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _6229 = (_1970 * 4u) + _1976;
                uint _6231 = _1976 * 4u;
                float4 _6281 = float4(spdIntermediateR[_6229][_6231], spdIntermediateG[_6229][_6231], spdIntermediateB[_6229][_6231], spdIntermediateA[_6229][_6231]);
                float4 _6294 = spvQuadSwap(_6281, 0u);
                float4 _6296 = spvQuadSwap(_6281, 1u);
                float4 _6298 = spvQuadSwap(_6281, 2u);
                float4 _11712;
                do
                {
                    float _6314 = _6294.w;
                    float _6316 = _6296.w;
                    float _6318 = _6298.w;
                    float _6330 = ((spdIntermediateA[_6229][_6231] + _6314) + _6316) + _6318;
                    if (_6330 == 0.0)
                    {
                        _11712 = float4(0.0);
                        break;
                    }
                    _11712 = ((((_6281 * spdIntermediateA[_6229][_6231]) + (_6294 * _6314)) + (_6296 * _6316)) + (_6298 * _6318)) / float4(_6330);
                    break;
                } while(false);
                if (_5692)
                {
                    uint _6244 = _1970 / 2u;
                    rw_inpainting_pyramid4.write(_11712, uint2((int2(_1920 * uint2(2u)) + int2(int(_6244), int(_1976 / 2u)))));
                    uint _6258 = _6244 + _1976;
                    spdIntermediateR[_6258][0u] = _11712.x;
                    spdIntermediateG[_6258][0u] = _11712.y;
                    spdIntermediateB[_6258][0u] = _11712.z;
                    spdIntermediateA[_6258][0u] = _11712.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _6527 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _6540 = spvQuadSwap(_6527, 0u);
                float4 _6542 = spvQuadSwap(_6527, 1u);
                float4 _6544 = spvQuadSwap(_6527, 2u);
                float4 _11726;
                do
                {
                    float _6560 = _6540.w;
                    float _6562 = _6542.w;
                    float _6564 = _6544.w;
                    float _6576 = ((spdIntermediateA[gl_LocalInvocationIndex][0u] + _6560) + _6562) + _6564;
                    if (_6576 == 0.0)
                    {
                        _11726 = float4(0.0);
                        break;
                    }
                    _11726 = ((((_6527 * spdIntermediateA[gl_LocalInvocationIndex][0u]) + (_6540 * _6560)) + (_6542 * _6562)) + (_6544 * _6564)) / float4(_6576);
                    break;
                } while(false);
                if (_5692)
                {
                    rw_inpainting_pyramid5.write(_11726, uint2(int2(_1920)));
                }
            }
            break;
        } while(false);
        if (cbInpaintingPyramid.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _6732 = atomic_fetch_add_explicit((volatile device atomic_uint*)&rw_counters.data[0], 1u, memory_order_relaxed);
            spdCounter = _6732;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbInpaintingPyramid.numWorkGroups - 1u))
        {
            break;
        }
        uint _6800;
        uint _6804;
        uint _6752 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[0], 0u, memory_order_relaxed);
        do
        {
            _6800 = _1970 * 4u;
            int _6802 = int(_6800);
            _6804 = _1976 * 4u;
            int _6806 = int(_6804);
            int2 _6807 = int2(_6802, _6806);
            uint2 _6818 = uint2(_6807);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7032 = rw_inpainting_pyramid5.read(uint2(_6807));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7136 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7240 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7344 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(1u))));
            float4 _11732;
            do
            {
                float _7405 = _7032.w;
                float _7407 = _7136.w;
                float _7409 = _7240.w;
                float _7411 = _7344.w;
                float _7423 = ((_7405 + _7407) + _7409) + _7411;
                if (_7423 == 0.0)
                {
                    _11732 = float4(0.0);
                    break;
                }
                _11732 = ((((_7032 * _7405) + (_7136 * _7407)) + (_7240 * _7409)) + (_7344 * _7411)) / float4(_7423);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11732, uint2(_2166));
            int _6828 = int(_6800 + 2u);
            int2 _6833 = int2(_6828, _6806);
            int _6837 = int(_2161 + 1u);
            uint2 _6844 = uint2(_6833);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7659 = rw_inpainting_pyramid5.read(uint2(_6833));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7763 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7867 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7971 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(1u))));
            float4 _11742;
            do
            {
                float _8032 = _7659.w;
                float _8034 = _7763.w;
                float _8036 = _7867.w;
                float _8038 = _7971.w;
                float _8050 = ((_8032 + _8034) + _8036) + _8038;
                if (_8050 == 0.0)
                {
                    _11742 = float4(0.0);
                    break;
                }
                _11742 = ((((_7659 * _8032) + (_7763 * _8034)) + (_7867 * _8036)) + (_7971 * _8038)) / float4(_8050);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11742, uint2(int2(_6837, _2165)));
            int _6858 = int(_6804 + 2u);
            int2 _6859 = int2(_6802, _6858);
            int _6867 = int(_2164 + 1u);
            uint2 _6870 = uint2(_6859);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8286 = rw_inpainting_pyramid5.read(uint2(_6859));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8390 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8494 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8598 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(1u))));
            float4 _11752;
            do
            {
                float _8659 = _8286.w;
                float _8661 = _8390.w;
                float _8663 = _8494.w;
                float _8665 = _8598.w;
                float _8677 = ((_8659 + _8661) + _8663) + _8665;
                if (_8677 == 0.0)
                {
                    _11752 = float4(0.0);
                    break;
                }
                _11752 = ((((_8286 * _8659) + (_8390 * _8661)) + (_8494 * _8663)) + (_8598 * _8665)) / float4(_8677);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11752, uint2(int2(_2162, _6867)));
            int2 _6885 = int2(_6828, _6858);
            uint2 _6896 = uint2(_6885);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8913 = rw_inpainting_pyramid5.read(uint2(_6885));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9017 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9121 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9225 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(1u))));
            float4 _11762;
            do
            {
                float _9286 = _8913.w;
                float _9288 = _9017.w;
                float _9290 = _9121.w;
                float _9292 = _9225.w;
                float _9304 = ((_9286 + _9288) + _9290) + _9292;
                if (_9304 == 0.0)
                {
                    _11762 = float4(0.0);
                    break;
                }
                _11762 = ((((_8913 * _9286) + (_9017 * _9288)) + (_9121 * _9290)) + (_9225 * _9292)) / float4(_9304);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11762, uint2(int2(_6837, _6867)));
            if (cbInpaintingPyramid.mips <= 7u)
            {
                break;
            }
            float4 _11768;
            do
            {
                float _9459 = ((_11732.w + _11742.w) + _11752.w) + _11762.w;
                if (_9459 == 0.0)
                {
                    _11768 = float4(0.0);
                    break;
                }
                _11768 = ((((_11732 * _11732.w) + (_11742 * _11742.w)) + (_11752 * _11752.w)) + (_11762 * _11762.w)) / float4(_9459);
                break;
            } while(false);
            rw_inpainting_pyramid7.write(_11768, uint2(_2176));
            spdIntermediateR[_1970][_1976] = _11768.x;
            spdIntermediateG[_1970][_1976] = _11768.y;
            spdIntermediateB[_1970][_1976] = _11768.z;
            spdIntermediateA[_1970][_1976] = _11768.w;
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float4 _9756 = float4(spdIntermediateR[_1970][_1976], spdIntermediateG[_1970][_1976], spdIntermediateB[_1970][_1976], spdIntermediateA[_1970][_1976]);
            float4 _9769 = spvQuadSwap(_9756, 0u);
            float4 _9771 = spvQuadSwap(_9756, 1u);
            float4 _9773 = spvQuadSwap(_9756, 2u);
            float4 _11769;
            do
            {
                float _9789 = _9769.w;
                float _9791 = _9771.w;
                float _9793 = _9773.w;
                float _9805 = ((spdIntermediateA[_1970][_1976] + _9789) + _9791) + _9793;
                if (_9805 == 0.0)
                {
                    _11769 = float4(0.0);
                    break;
                }
                _11769 = ((((_9756 * spdIntermediateA[_1970][_1976]) + (_9769 * _9789)) + (_9771 * _9791)) + (_9773 * _9793)) / float4(_9805);
                break;
            } while(false);
            bool _9711 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_9711)
            {
                uint _9721 = _1976 / 2u;
                rw_inpainting_pyramid8.write(_11769, uint2(int2(int(_1970 / 2u), int(_9721))));
                uint _9733 = _1970 + (_9721 % 2u);
                spdIntermediateR[_9733][_1976] = _11769.x;
                spdIntermediateG[_9733][_1976] = _11769.y;
                spdIntermediateB[_9733][_1976] = _11769.z;
                spdIntermediateA[_9733][_1976] = _11769.w;
            }
            if (cbInpaintingPyramid.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _9975 = _2161 + (_1976 % 2u);
                float4 _10030 = float4(spdIntermediateR[_9975][_2164], spdIntermediateG[_9975][_2164], spdIntermediateB[_9975][_2164], spdIntermediateA[_9975][_2164]);
                float4 _10043 = spvQuadSwap(_10030, 0u);
                float4 _10045 = spvQuadSwap(_10030, 1u);
                float4 _10047 = spvQuadSwap(_10030, 2u);
                float4 _11783;
                do
                {
                    float _10063 = _10043.w;
                    float _10065 = _10045.w;
                    float _10067 = _10047.w;
                    float _10079 = ((spdIntermediateA[_9975][_2164] + _10063) + _10065) + _10067;
                    if (_10079 == 0.0)
                    {
                        _11783 = float4(0.0);
                        break;
                    }
                    _11783 = ((((_10030 * spdIntermediateA[_9975][_2164]) + (_10043 * _10063)) + (_10045 * _10065)) + (_10047 * _10067)) / float4(_10079);
                    break;
                } while(false);
                if (_9711)
                {
                    uint _9993 = _1976 / 2u;
                    rw_inpainting_pyramid9.write(_11783, uint2(int2(int(_1970 / 2u), int(_9993))));
                    uint _10005 = _2161 + _9993;
                    spdIntermediateR[_10005][_2164] = _11783.x;
                    spdIntermediateG[_10005][_2164] = _11783.y;
                    spdIntermediateB[_10005][_2164] = _11783.z;
                    spdIntermediateA[_10005][_2164] = _11783.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _10248 = _6800 + _1976;
                float4 _10300 = float4(spdIntermediateR[_10248][_6804], spdIntermediateG[_10248][_6804], spdIntermediateB[_10248][_6804], spdIntermediateA[_10248][_6804]);
                float4 _10313 = spvQuadSwap(_10300, 0u);
                float4 _10315 = spvQuadSwap(_10300, 1u);
                float4 _10317 = spvQuadSwap(_10300, 2u);
                float4 _11797;
                do
                {
                    float _10333 = _10313.w;
                    float _10335 = _10315.w;
                    float _10337 = _10317.w;
                    float _10349 = ((spdIntermediateA[_10248][_6804] + _10333) + _10335) + _10337;
                    if (_10349 == 0.0)
                    {
                        _11797 = float4(0.0);
                        break;
                    }
                    _11797 = ((((_10300 * spdIntermediateA[_10248][_6804]) + (_10313 * _10333)) + (_10315 * _10335)) + (_10317 * _10337)) / float4(_10349);
                    break;
                } while(false);
                if (_9711)
                {
                    uint _10263 = _1970 / 2u;
                    rw_inpainting_pyramid10.write(_11797, uint2(int2(int(_10263), int(_1976 / 2u))));
                    uint _10277 = _10263 + _1976;
                    spdIntermediateR[_10277][0u] = _11797.x;
                    spdIntermediateG[_10277][0u] = _11797.y;
                    spdIntermediateB[_10277][0u] = _11797.z;
                    spdIntermediateA[_10277][0u] = _11797.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _10546 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _10559 = spvQuadSwap(_10546, 0u);
                float4 _10561 = spvQuadSwap(_10546, 1u);
                float4 _10563 = spvQuadSwap(_10546, 2u);
                float4 _11811;
                do
                {
                    float _10579 = _10559.w;
                    float _10581 = _10561.w;
                    float _10583 = _10563.w;
                    float _10595 = ((spdIntermediateA[gl_LocalInvocationIndex][0u] + _10579) + _10581) + _10583;
                    if (_10595 == 0.0)
                    {
                        _11811 = float4(0.0);
                        break;
                    }
                    _11811 = ((((_10546 * spdIntermediateA[gl_LocalInvocationIndex][0u]) + (_10559 * _10579)) + (_10561 * _10581)) + (_10563 * _10583)) / float4(_10595);
                    break;
                } while(false);
                if (_9711)
                {
                    rw_inpainting_pyramid11.write(_11811, uint2(int2(0)));
                }
            }
            break;
        } while(false);
        break;
    } while(false);
}

)FZMSL",
            256, 1, 1, srv, uav, cb, 1, 12, 2, nullptr, uavBuffer, 0, 1
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INPAINTING: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_optical_flow_scd", 0, true},
            {L"r_inpainting_pyramid", 1, false},
            {L"r_present_backbuffer", 2, false},
            {L"r_current_interpolation_source", 3, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_output", 7, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 8, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct r_optical_flow_scd
{
    uint r_optical_flow_scd_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float3 _2150 = {};
constant float4 _2247 = {};

constant spvUnsafeArray<int2, 4> _2230 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_optical_flow_scd& _405 [[buffer(0)]], constant cbFI_t& cbFI [[buffer(8)]], texture2d<float> r_inpainting_pyramid [[texture(1)]], texture2d<float> r_present_backbuffer [[texture(2)]], texture2d<float> r_current_interpolation_source [[texture(3)]], texture2d<float, access::read_write> rw_output [[texture(7)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        if (any(gl_GlobalInvocationID.xy >= uint2(cbFI.displaySize)))
        {
            break;
        }
        int2 _964 = int2(gl_GlobalInvocationID.xy);
        spvImageFence(rw_output);
        float4 _1139 = rw_output.read(uint2(_964));
        float _1029 = _1139.w;
        bool _1031 = _1029 > 0.001000000047497451305389404296875;
        float4 _2164;
        if (_1031)
        {
            float2 _1159 = (float2(_964) + float2(0.5)) / float2(cbFI.displaySize);
            float4 _2146;
            int2 _2206;
            _2206 = cbFI.displaySize;
            _2146 = float4(0.0);
            int2 _1168;
            float4 _2213;
            for (int _2145 = 0; _2145 < 10; _2206 = _1168, _2146 = _2213, _2145++)
            {
                _1168 = _2206 / int2(2);
                float2 _1289 = (_1159 * float2(_1168)) - float2(0.5);
                int2 _1292 = int2(floor(_1289));
                float2 _1332 = fract(_1289);
                float _1301 = _1332.x;
                float _1302 = 1.0 - _1301;
                float _1304 = _1332.y;
                float _1305 = 1.0 - _1304;
                spvUnsafeArray<float, 4> _2084 = spvUnsafeArray<float, 4>({ _1302 * _1305, _1301 * _1305, _1302 * _1304, _1301 * _1304 });
                spvUnsafeArray<float, 4> _2060 = _2084;
                float4 _2208;
                _2208 = float4(0.0);
                float4 _2226;
                for (int _2207 = 0; _2207 < 4; _2208 = _2226, _2207++)
                {
                    int2 _1247 = _1292 + _2230[_2207];
                    if (all(uint2(_1247) < uint2(_1168)))
                    {
                        float4 _1347 = r_inpainting_pyramid.read(uint2(_1247), _2145);
                        float _1261 = _2060[_2207] * float(_1347.w > 0.0);
                        _2226 = _2208 + float4(_1347.xyz * _1261, _1261);
                    }
                    else
                    {
                        _2226 = _2208;
                    }
                }
                if (_2208.w > 0.0)
                {
                    _2213 = _2146 + (float4(_2208.xyz / float3(_2208.w), 1.0) * (powr(1.0 - (float(_2145) * 0.100000001490116119384765625), 3.0) * _2208.w));
                }
                else
                {
                    _2213 = _2146;
                }
            }
            float3 _1363 = mix(_1139.xyz, (_2146.xyz / float3(_2146.w)) * float(cbFI.displaySize.x > 0), float3(_1029));
            float4 _2100;
            _2100.x = _1363.x;
            _2100.y = _1363.y;
            _2100.z = _1363.z;
            _2164 = _2100;
        }
        else
        {
            _2164 = _1139;
        }
        float4 _2165;
        bool _2168;
        if (cbFI.HUDLessAttachedFactor == 1)
        {
            float3 _1373 = r_current_interpolation_source.read(uint2(_964), 0).xyz;
            float3 _1058 = r_present_backbuffer.read(uint2(_964), 0).xyz;
            float4 _2166;
            bool _2170;
            if (any(abs(_1373 - _1058) > float3(0.0)))
            {
                float3 _2148;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1461 = fast::clamp((_1373 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1434 = powr((_1373 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _2148 = (_1461 * (_1373 * float3(0.077399380505084991455078125))) + (((-_1461) * _1434) + _1434);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1495 = powr(_1373, float3(0.01268330030143260955810546875));
                        _2148 = powr(fast::clamp(_1495 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1495)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _2148 = (_1373 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _2148 = _2150;
                        break;
                    }
                }
                float3 _2152;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1663 = fast::clamp((_1058 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1636 = powr((_1058 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _2152 = (_1663 * (_1058 * float3(0.077399380505084991455078125))) + (((-_1663) * _1636) + _1636);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1697 = powr(_1058, float3(0.01268330030143260955810546875));
                        _2152 = powr(fast::clamp(_1697 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1697)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _2152 = (_1058 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _2152 = _2150;
                        break;
                    }
                }
                float _1846 = fast::max(_2148.x, _2152.x);
                float _2156;
                if (_1846 != 0.0)
                {
                    _2156 = fast::min(_2148.x, _2152.x) / _1846;
                }
                else
                {
                    _2156 = 0.0;
                }
                float _1878 = fast::max(_2148.y, _2152.y);
                float _2157;
                if (_1878 != 0.0)
                {
                    _2157 = fast::min(_2148.y, _2152.y) / _1878;
                }
                else
                {
                    _2157 = 0.0;
                }
                float _1910 = fast::max(_2148.z, _2152.z);
                float _2158;
                if (_1910 != 0.0)
                {
                    _2158 = fast::min(_2148.z, _2152.z) / _1910;
                }
                else
                {
                    _2158 = 0.0;
                }
                float3 _1927 = fast::clamp(float3(fast::clamp((1.0 - _2156) * 10.0, 0.0, 1.0), fast::clamp((1.0 - _2157) * 10.0, 0.0, 1.0), fast::clamp((1.0 - _2158) * 10.0, 0.0, 1.0)), float3(0.0), float3(1.0));
                float _1823 = fast::max(_1927.x, fast::max(_1927.y, _1927.z));
                bool _1072 = _1823 > 0.001000000047497451305389404296875;
                float4 _2167;
                if (_1072)
                {
                    float3 _1942 = mix(_2164.xyz, _1058, float3(_1823));
                    float4 _2115;
                    _2115.x = _1942.x;
                    _2115.y = _1942.y;
                    _2115.z = _1942.z;
                    _2167 = _2115;
                }
                else
                {
                    _2167 = _2164;
                }
                _2170 = _1072 ? true : _1031;
                _2166 = _2167;
            }
            else
            {
                _2170 = _1031;
                _2166 = _2164;
            }
            _2168 = _2170;
            _2165 = _2166;
        }
        else
        {
            _2168 = _1031;
            _2165 = _2164;
        }
        float4 _2183;
        bool _2184;
        if ((cbFI.dispatchFlags & 1u) != 0u)
        {
            float3 _1094 = _2165.xyz;
            int _1949 = _964.x;
            float3 _2177;
            bool _2181;
            if (_1949 < 16)
            {
                float3 _2122 = _1094;
                _2122.y = 1.0;
                _2181 = true;
                _2177 = _2122;
            }
            else
            {
                bool _1959 = _1949 > (cbFI.displaySize.x - 16);
                float3 _2178;
                if (_1959)
                {
                    _2178 = _1094 + float3(cbFI.debugBarColor);
                }
                else
                {
                    _2178 = _1094;
                }
                _2181 = _1959 ? true : _2168;
                _2177 = _2178;
            }
            float4 _2125;
            _2125.x = _2177.x;
            _2125.y = _2177.y;
            _2125.z = _2177.z;
            _2184 = _2181;
            _2183 = _2125;
        }
        else
        {
            _2184 = _2168;
            _2183 = _2165;
        }
        bool _2204;
        float4 _2205;
        if ((cbFI.dispatchFlags & 2u) != 0u)
        {
            float3 _1112 = _2183.xyz;
            int _1980 = _964.y;
            bool _1981 = _1980 < 32;
            bool _1985;
            if (_1981)
            {
                _1985 = cbFI.reset == 1;
            }
            else
            {
                _1985 = _1981;
            }
            float3 _2190;
            bool _2198;
            if (_1985)
            {
                float3 _2132 = _1112;
                _2132.x = 1.0;
                _2198 = true;
                _2190 = _2132;
            }
            else
            {
                bool _1991 = _1980 > 32;
                bool _1997;
                if (_1991)
                {
                    _1997 = _1980 < 64;
                }
                else
                {
                    _1997 = _1991;
                }
                bool _2001;
                if (_1997)
                {
                    uint _2185;
                    do
                    {
                        if (any(bool2(false)))
                        {
                            _2185 = 0u;
                            break;
                        }
                        _2185 = _405.r_optical_flow_scd_data[1];
                        break;
                    } while(false);
                    _2001 = (_2185 & 15u) != 0u;
                }
                else
                {
                    _2001 = _1997;
                }
                float3 _2191;
                if (_2001)
                {
                    float3 _2138 = _1112;
                    _2138.z = 1.0;
                    _2191 = _2138;
                }
                else
                {
                    _2191 = _1112;
                }
                _2198 = _2001 ? true : _2184;
                _2190 = _2191;
            }
            float4 _2140;
            _2140.x = _2190.x;
            _2140.y = _2190.y;
            _2140.z = _2190.z;
            _2205 = _2140;
            _2204 = _2198;
        }
        else
        {
            _2205 = _2183;
            _2204 = _2184;
        }
        if (_2204)
        {
            rw_output.write(float4(_2205.xyz, 1.0), uint2(_964));
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 4, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_GAME_VECTOR_FIELD_INPAINTING_PYRAMID: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_game_motion_vector_field_x", 0, true},
            {L"r_game_motion_vector_field_y", 1, true},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_inpainting_pyramid0", 3, false},
            {L"rw_inpainting_pyramid1", 4, false},
            {L"rw_inpainting_pyramid2", 5, false},
            {L"rw_inpainting_pyramid3", 6, false},
            {L"rw_inpainting_pyramid4", 7, false},
            {L"rw_inpainting_pyramid5", 8, false},
            {L"rw_inpainting_pyramid6", 9, false},
            {L"rw_inpainting_pyramid7", 10, false},
            {L"rw_inpainting_pyramid8", 11, false},
            {L"rw_inpainting_pyramid9", 12, false},
            {L"rw_inpainting_pyramid10", 13, false},
            {L"rw_inpainting_pyramid11", 14, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 16, true},
            {L"cbInpaintingPyramid", 17, true},
        };
        static constexpr Ffx31Binding uavBuffer[] = {
            {L"rw_counters", 2, true},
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

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct cbInpaintingPyramid_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
};

struct r_game_motion_vector_field_x
{
    uint r_game_motion_vector_field_x_data[1];
};

struct r_game_motion_vector_field_y
{
    uint r_game_motion_vector_field_y_data[1];
};

struct FrameInterpolationRWCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(device r_game_motion_vector_field_x& _368 [[buffer(0)]], device r_game_motion_vector_field_y& _394 [[buffer(1)]], volatile device FrameInterpolationRWCounters_t& rw_counters [[buffer(2)]], constant cbFI_t& cbFI [[buffer(16)]], constant cbInpaintingPyramid_t& cbInpaintingPyramid [[buffer(17)]], texture2d<float, access::write> rw_inpainting_pyramid0 [[texture(3)]], texture2d<float, access::write> rw_inpainting_pyramid1 [[texture(4)]], texture2d<float, access::write> rw_inpainting_pyramid2 [[texture(5)]], texture2d<float, access::write> rw_inpainting_pyramid3 [[texture(6)]], texture2d<float, access::write> rw_inpainting_pyramid4 [[texture(7)]], texture2d<float, access::read_write> rw_inpainting_pyramid5 [[texture(8)]], texture2d<float, access::write> rw_inpainting_pyramid6 [[texture(9)]], texture2d<float, access::write> rw_inpainting_pyramid7 [[texture(10)]], texture2d<float, access::write> rw_inpainting_pyramid8 [[texture(11)]], texture2d<float, access::write> rw_inpainting_pyramid9 [[texture(12)]], texture2d<float, access::write> rw_inpainting_pyramid10 [[texture(13)]], texture2d<float, access::write> rw_inpainting_pyramid11 [[texture(14)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _2034 = uint2(int3(gl_WorkGroupID).xy) + cbInpaintingPyramid.workGroupOffset;
    do
    {
        uint _2275;
        int _2276;
        uint _2278;
        int _2279;
        int2 _2280;
        int2 _2290;
        uint _2076 = gl_LocalInvocationIndex % 64u;
        uint _2084 = insert_bits(extract_bits(_2076, uint(2), uint(3)), _2076, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _2090 = insert_bits(extract_bits(_2076, uint(3), uint(3)), extract_bits(_2076, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            uint2 _2635;
            bool _2637;
            int2 _2655;
            int2 _2273 = int2(_2034 * uint2(64u));
            _2275 = _2084 * 2u;
            _2276 = int(_2275);
            _2278 = _2090 * 2u;
            _2279 = int(_2278);
            _2280 = int2(_2276, _2279);
            int2 _2281 = _2273 + _2280;
            int2 _2285 = int2(_2034 * uint2(32u));
            int _2287 = int(_2084);
            int _2289 = int(_2090);
            _2290 = int2(_2287, _2289);
            uint2 _2293 = uint2(_2281);
            uint2 _2542 = _2293 + uint2(0u, 1u);
            uint2 _2544 = _2293 + uint2(1u, 0u);
            uint2 _2546 = _2293 + uint2(1u);
            uint _13019;
            do
            {
                _2655 = cbFI.renderSize;
                _2635 = uint2(_2655);
                _2637 = any(_2293 >= _2635);
                if (_2637)
                {
                    _13019 = 0u;
                    break;
                }
                _13019 = _368.r_game_motion_vector_field_x_data[(_2281.y * _2655.x) + _2281.x];
                break;
            } while(false);
            uint _13020;
            do
            {
                if (_2637)
                {
                    _13020 = 0u;
                    break;
                }
                _13020 = _394.r_game_motion_vector_field_y_data[(_2281.y * _2655.x) + _2281.x];
                break;
            } while(false);
            float _2702 = float((_13019 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _2717 = _2702 > 0.0;
            bool _2726;
            if (_2717)
            {
                _2726 = (_13019 & 2147483648u) == 0u;
            }
            else
            {
                _2726 = _2717;
            }
            float _13027;
            if (_2726)
            {
                _13027 = 1.0 - _2702;
            }
            else
            {
                _13027 = _2702;
            }
            bool _2813;
            float _2612 = float(cbFI.displaySize.x > 0);
            float4 _2613 = float4(float2(as_type<half2>(_13019)).x, float2(as_type<half2>(_13020)).x, _13027, float((_13019 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _2572 = int2(_2542);
            uint _13028;
            do
            {
                _2813 = any(_2542 >= _2635);
                if (_2813)
                {
                    _13028 = 0u;
                    break;
                }
                _13028 = _368.r_game_motion_vector_field_x_data[(_2572.y * _2655.x) + _2572.x];
                break;
            } while(false);
            uint _13029;
            do
            {
                if (_2813)
                {
                    _13029 = 0u;
                    break;
                }
                _13029 = _394.r_game_motion_vector_field_y_data[(_2572.y * _2655.x) + _2572.x];
                break;
            } while(false);
            float _2878 = float((_13028 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _2893 = _2878 > 0.0;
            bool _2902;
            if (_2893)
            {
                _2902 = (_13028 & 2147483648u) == 0u;
            }
            else
            {
                _2902 = _2893;
            }
            float _13039;
            if (_2902)
            {
                _13039 = 1.0 - _2878;
            }
            else
            {
                _13039 = _2878;
            }
            bool _2989;
            float4 _2789 = float4(float2(as_type<half2>(_13028)).x, float2(as_type<half2>(_13029)).x, _13039, float((_13028 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _2576 = int2(_2544);
            uint _13040;
            do
            {
                _2989 = any(_2544 >= _2635);
                if (_2989)
                {
                    _13040 = 0u;
                    break;
                }
                _13040 = _368.r_game_motion_vector_field_x_data[(_2576.y * _2655.x) + _2576.x];
                break;
            } while(false);
            uint _13041;
            do
            {
                if (_2989)
                {
                    _13041 = 0u;
                    break;
                }
                _13041 = _394.r_game_motion_vector_field_y_data[(_2576.y * _2655.x) + _2576.x];
                break;
            } while(false);
            float _3054 = float((_13040 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _3069 = _3054 > 0.0;
            bool _3078;
            if (_3069)
            {
                _3078 = (_13040 & 2147483648u) == 0u;
            }
            else
            {
                _3078 = _3069;
            }
            float _13055;
            if (_3078)
            {
                _13055 = 1.0 - _3054;
            }
            else
            {
                _13055 = _3054;
            }
            bool _3165;
            float4 _2965 = float4(float2(as_type<half2>(_13040)).x, float2(as_type<half2>(_13041)).x, _13055, float((_13040 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _2580 = int2(_2546);
            uint _13056;
            do
            {
                _3165 = any(_2546 >= _2635);
                if (_3165)
                {
                    _13056 = 0u;
                    break;
                }
                _13056 = _368.r_game_motion_vector_field_x_data[(_2580.y * _2655.x) + _2580.x];
                break;
            } while(false);
            uint _13057;
            do
            {
                if (_3165)
                {
                    _13057 = 0u;
                    break;
                }
                _13057 = _394.r_game_motion_vector_field_y_data[(_2580.y * _2655.x) + _2580.x];
                break;
            } while(false);
            float _3230 = float((_13056 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _3245 = _3230 > 0.0;
            bool _3254;
            if (_3245)
            {
                _3254 = (_13056 & 2147483648u) == 0u;
            }
            else
            {
                _3254 = _3245;
            }
            float _13075;
            if (_3254)
            {
                _13075 = 1.0 - _3230;
            }
            else
            {
                _13075 = _3230;
            }
            bool _3561;
            float4 _3141 = float4(float2(as_type<half2>(_13056)).x, float2(as_type<half2>(_13057)).x, _13075, float((_13056 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            float _3303 = float(_2613.z > 0.0);
            float _3315 = float(_2789.z > 0.0);
            float _3327 = float(_2965.z > 0.0);
            float _3339 = float(_3141.z > 0.0);
            float _3347 = ((_3303 + _3315) + _3327) + _3339;
            float4 _3354 = ((((_2613 * _3303) + (_2789 * _3315)) + (_2965 * _3327)) + (_3141 * _3339)) / float4((_3347 > 0.001000000047497451305389404296875) ? _3347 : 1.0);
            rw_inpainting_pyramid0.write(_3354, uint2((_2285 + _2290)));
            int _2309 = int(_2275 + 32u);
            int2 _2314 = _2273 + int2(_2309, _2279);
            int _2321 = int(_2084 + 16u);
            uint2 _2327 = uint2(_2314);
            uint2 _3466 = _2327 + uint2(0u, 1u);
            uint2 _3468 = _2327 + uint2(1u, 0u);
            uint2 _3470 = _2327 + uint2(1u);
            uint _13092;
            do
            {
                _3561 = any(_2327 >= _2635);
                if (_3561)
                {
                    _13092 = 0u;
                    break;
                }
                _13092 = _368.r_game_motion_vector_field_x_data[(_2314.y * _2655.x) + _2314.x];
                break;
            } while(false);
            uint _13093;
            do
            {
                if (_3561)
                {
                    _13093 = 0u;
                    break;
                }
                _13093 = _394.r_game_motion_vector_field_y_data[(_2314.y * _2655.x) + _2314.x];
                break;
            } while(false);
            float _3626 = float((_13092 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _3641 = _3626 > 0.0;
            bool _3650;
            if (_3641)
            {
                _3650 = (_13092 & 2147483648u) == 0u;
            }
            else
            {
                _3650 = _3641;
            }
            float _13128;
            if (_3650)
            {
                _13128 = 1.0 - _3626;
            }
            else
            {
                _13128 = _3626;
            }
            bool _3737;
            float4 _3537 = float4(float2(as_type<half2>(_13092)).x, float2(as_type<half2>(_13093)).x, _13128, float((_13092 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _3496 = int2(_3466);
            uint _13129;
            do
            {
                _3737 = any(_3466 >= _2635);
                if (_3737)
                {
                    _13129 = 0u;
                    break;
                }
                _13129 = _368.r_game_motion_vector_field_x_data[(_3496.y * _2655.x) + _3496.x];
                break;
            } while(false);
            uint _13130;
            do
            {
                if (_3737)
                {
                    _13130 = 0u;
                    break;
                }
                _13130 = _394.r_game_motion_vector_field_y_data[(_3496.y * _2655.x) + _3496.x];
                break;
            } while(false);
            float _3802 = float((_13129 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _3817 = _3802 > 0.0;
            bool _3826;
            if (_3817)
            {
                _3826 = (_13129 & 2147483648u) == 0u;
            }
            else
            {
                _3826 = _3817;
            }
            float _13169;
            if (_3826)
            {
                _13169 = 1.0 - _3802;
            }
            else
            {
                _13169 = _3802;
            }
            bool _3913;
            float4 _3713 = float4(float2(as_type<half2>(_13129)).x, float2(as_type<half2>(_13130)).x, _13169, float((_13129 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _3500 = int2(_3468);
            uint _13170;
            do
            {
                _3913 = any(_3468 >= _2635);
                if (_3913)
                {
                    _13170 = 0u;
                    break;
                }
                _13170 = _368.r_game_motion_vector_field_x_data[(_3500.y * _2655.x) + _3500.x];
                break;
            } while(false);
            uint _13171;
            do
            {
                if (_3913)
                {
                    _13171 = 0u;
                    break;
                }
                _13171 = _394.r_game_motion_vector_field_y_data[(_3500.y * _2655.x) + _3500.x];
                break;
            } while(false);
            float _3978 = float((_13170 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _3993 = _3978 > 0.0;
            bool _4002;
            if (_3993)
            {
                _4002 = (_13170 & 2147483648u) == 0u;
            }
            else
            {
                _4002 = _3993;
            }
            float _13214;
            if (_4002)
            {
                _13214 = 1.0 - _3978;
            }
            else
            {
                _13214 = _3978;
            }
            bool _4089;
            float4 _3889 = float4(float2(as_type<half2>(_13170)).x, float2(as_type<half2>(_13171)).x, _13214, float((_13170 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _3504 = int2(_3470);
            uint _13215;
            do
            {
                _4089 = any(_3470 >= _2635);
                if (_4089)
                {
                    _13215 = 0u;
                    break;
                }
                _13215 = _368.r_game_motion_vector_field_x_data[(_3504.y * _2655.x) + _3504.x];
                break;
            } while(false);
            uint _13216;
            do
            {
                if (_4089)
                {
                    _13216 = 0u;
                    break;
                }
                _13216 = _394.r_game_motion_vector_field_y_data[(_3504.y * _2655.x) + _3504.x];
                break;
            } while(false);
            float _4154 = float((_13215 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _4169 = _4154 > 0.0;
            bool _4178;
            if (_4169)
            {
                _4178 = (_13215 & 2147483648u) == 0u;
            }
            else
            {
                _4178 = _4169;
            }
            float _13263;
            if (_4178)
            {
                _13263 = 1.0 - _4154;
            }
            else
            {
                _13263 = _4154;
            }
            bool _4485;
            float4 _4065 = float4(float2(as_type<half2>(_13215)).x, float2(as_type<half2>(_13216)).x, _13263, float((_13215 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            float _4227 = float(_3537.z > 0.0);
            float _4239 = float(_3713.z > 0.0);
            float _4251 = float(_3889.z > 0.0);
            float _4263 = float(_4065.z > 0.0);
            float _4271 = ((_4227 + _4239) + _4251) + _4263;
            float4 _4278 = ((((_3537 * _4227) + (_3713 * _4239)) + (_3889 * _4251)) + (_4065 * _4263)) / float4((_4271 > 0.001000000047497451305389404296875) ? _4271 : 1.0);
            rw_inpainting_pyramid0.write(_4278, uint2((_2285 + int2(_2321, _2289))));
            int _2346 = int(_2278 + 32u);
            int2 _2348 = _2273 + int2(_2276, _2346);
            int _2357 = int(_2090 + 16u);
            uint2 _2361 = uint2(_2348);
            uint2 _4390 = _2361 + uint2(0u, 1u);
            uint2 _4392 = _2361 + uint2(1u, 0u);
            uint2 _4394 = _2361 + uint2(1u);
            uint _13280;
            do
            {
                _4485 = any(_2361 >= _2635);
                if (_4485)
                {
                    _13280 = 0u;
                    break;
                }
                _13280 = _368.r_game_motion_vector_field_x_data[(_2348.y * _2655.x) + _2348.x];
                break;
            } while(false);
            uint _13281;
            do
            {
                if (_4485)
                {
                    _13281 = 0u;
                    break;
                }
                _13281 = _394.r_game_motion_vector_field_y_data[(_2348.y * _2655.x) + _2348.x];
                break;
            } while(false);
            float _4550 = float((_13280 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _4565 = _4550 > 0.0;
            bool _4574;
            if (_4565)
            {
                _4574 = (_13280 & 2147483648u) == 0u;
            }
            else
            {
                _4574 = _4565;
            }
            float _13345;
            if (_4574)
            {
                _13345 = 1.0 - _4550;
            }
            else
            {
                _13345 = _4550;
            }
            bool _4661;
            float4 _4461 = float4(float2(as_type<half2>(_13280)).x, float2(as_type<half2>(_13281)).x, _13345, float((_13280 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _4420 = int2(_4390);
            uint _13346;
            do
            {
                _4661 = any(_4390 >= _2635);
                if (_4661)
                {
                    _13346 = 0u;
                    break;
                }
                _13346 = _368.r_game_motion_vector_field_x_data[(_4420.y * _2655.x) + _4420.x];
                break;
            } while(false);
            uint _13347;
            do
            {
                if (_4661)
                {
                    _13347 = 0u;
                    break;
                }
                _13347 = _394.r_game_motion_vector_field_y_data[(_4420.y * _2655.x) + _4420.x];
                break;
            } while(false);
            float _4726 = float((_13346 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _4741 = _4726 > 0.0;
            bool _4750;
            if (_4741)
            {
                _4750 = (_13346 & 2147483648u) == 0u;
            }
            else
            {
                _4750 = _4741;
            }
            float _13415;
            if (_4750)
            {
                _13415 = 1.0 - _4726;
            }
            else
            {
                _13415 = _4726;
            }
            bool _4837;
            float4 _4637 = float4(float2(as_type<half2>(_13346)).x, float2(as_type<half2>(_13347)).x, _13415, float((_13346 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _4424 = int2(_4392);
            uint _13416;
            do
            {
                _4837 = any(_4392 >= _2635);
                if (_4837)
                {
                    _13416 = 0u;
                    break;
                }
                _13416 = _368.r_game_motion_vector_field_x_data[(_4424.y * _2655.x) + _4424.x];
                break;
            } while(false);
            uint _13417;
            do
            {
                if (_4837)
                {
                    _13417 = 0u;
                    break;
                }
                _13417 = _394.r_game_motion_vector_field_y_data[(_4424.y * _2655.x) + _4424.x];
                break;
            } while(false);
            float _4902 = float((_13416 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _4917 = _4902 > 0.0;
            bool _4926;
            if (_4917)
            {
                _4926 = (_13416 & 2147483648u) == 0u;
            }
            else
            {
                _4926 = _4917;
            }
            float _13489;
            if (_4926)
            {
                _13489 = 1.0 - _4902;
            }
            else
            {
                _13489 = _4902;
            }
            bool _5013;
            float4 _4813 = float4(float2(as_type<half2>(_13416)).x, float2(as_type<half2>(_13417)).x, _13489, float((_13416 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _4428 = int2(_4394);
            uint _13490;
            do
            {
                _5013 = any(_4394 >= _2635);
                if (_5013)
                {
                    _13490 = 0u;
                    break;
                }
                _13490 = _368.r_game_motion_vector_field_x_data[(_4428.y * _2655.x) + _4428.x];
                break;
            } while(false);
            uint _13491;
            do
            {
                if (_5013)
                {
                    _13491 = 0u;
                    break;
                }
                _13491 = _394.r_game_motion_vector_field_y_data[(_4428.y * _2655.x) + _4428.x];
                break;
            } while(false);
            float _5078 = float((_13490 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _5093 = _5078 > 0.0;
            bool _5102;
            if (_5093)
            {
                _5102 = (_13490 & 2147483648u) == 0u;
            }
            else
            {
                _5102 = _5093;
            }
            float _13567;
            if (_5102)
            {
                _13567 = 1.0 - _5078;
            }
            else
            {
                _13567 = _5078;
            }
            bool _5409;
            float4 _4989 = float4(float2(as_type<half2>(_13490)).x, float2(as_type<half2>(_13491)).x, _13567, float((_13490 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            float _5151 = float(_4461.z > 0.0);
            float _5163 = float(_4637.z > 0.0);
            float _5175 = float(_4813.z > 0.0);
            float _5187 = float(_4989.z > 0.0);
            float _5195 = ((_5151 + _5163) + _5175) + _5187;
            float4 _5202 = ((((_4461 * _5151) + (_4637 * _5163)) + (_4813 * _5175)) + (_4989 * _5187)) / float4((_5195 > 0.001000000047497451305389404296875) ? _5195 : 1.0);
            rw_inpainting_pyramid0.write(_5202, uint2((_2285 + int2(_2287, _2357))));
            int2 _2383 = _2273 + int2(_2309, _2346);
            uint2 _2397 = uint2(_2383);
            uint2 _5314 = _2397 + uint2(0u, 1u);
            uint2 _5316 = _2397 + uint2(1u, 0u);
            uint2 _5318 = _2397 + uint2(1u);
            uint _13584;
            do
            {
                _5409 = any(_2397 >= _2635);
                if (_5409)
                {
                    _13584 = 0u;
                    break;
                }
                _13584 = _368.r_game_motion_vector_field_x_data[(_2383.y * _2655.x) + _2383.x];
                break;
            } while(false);
            uint _13585;
            do
            {
                if (_5409)
                {
                    _13585 = 0u;
                    break;
                }
                _13585 = _394.r_game_motion_vector_field_y_data[(_2383.y * _2655.x) + _2383.x];
                break;
            } while(false);
            float _5474 = float((_13584 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _5489 = _5474 > 0.0;
            bool _5498;
            if (_5489)
            {
                _5498 = (_13584 & 2147483648u) == 0u;
            }
            else
            {
                _5498 = _5489;
            }
            float _13678;
            if (_5498)
            {
                _13678 = 1.0 - _5474;
            }
            else
            {
                _13678 = _5474;
            }
            bool _5585;
            float4 _5385 = float4(float2(as_type<half2>(_13584)).x, float2(as_type<half2>(_13585)).x, _13678, float((_13584 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _5344 = int2(_5314);
            uint _13679;
            do
            {
                _5585 = any(_5314 >= _2635);
                if (_5585)
                {
                    _13679 = 0u;
                    break;
                }
                _13679 = _368.r_game_motion_vector_field_x_data[(_5344.y * _2655.x) + _5344.x];
                break;
            } while(false);
            uint _13680;
            do
            {
                if (_5585)
                {
                    _13680 = 0u;
                    break;
                }
                _13680 = _394.r_game_motion_vector_field_y_data[(_5344.y * _2655.x) + _5344.x];
                break;
            } while(false);
            float _5650 = float((_13679 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _5665 = _5650 > 0.0;
            bool _5674;
            if (_5665)
            {
                _5674 = (_13679 & 2147483648u) == 0u;
            }
            else
            {
                _5674 = _5665;
            }
            float _13777;
            if (_5674)
            {
                _13777 = 1.0 - _5650;
            }
            else
            {
                _13777 = _5650;
            }
            bool _5761;
            float4 _5561 = float4(float2(as_type<half2>(_13679)).x, float2(as_type<half2>(_13680)).x, _13777, float((_13679 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _5348 = int2(_5316);
            uint _13778;
            do
            {
                _5761 = any(_5316 >= _2635);
                if (_5761)
                {
                    _13778 = 0u;
                    break;
                }
                _13778 = _368.r_game_motion_vector_field_x_data[(_5348.y * _2655.x) + _5348.x];
                break;
            } while(false);
            uint _13779;
            do
            {
                if (_5761)
                {
                    _13779 = 0u;
                    break;
                }
                _13779 = _394.r_game_motion_vector_field_y_data[(_5348.y * _2655.x) + _5348.x];
                break;
            } while(false);
            float _5826 = float((_13778 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _5841 = _5826 > 0.0;
            bool _5850;
            if (_5841)
            {
                _5850 = (_13778 & 2147483648u) == 0u;
            }
            else
            {
                _5850 = _5841;
            }
            float _13880;
            if (_5850)
            {
                _13880 = 1.0 - _5826;
            }
            else
            {
                _13880 = _5826;
            }
            bool _5937;
            float4 _5737 = float4(float2(as_type<half2>(_13778)).x, float2(as_type<half2>(_13779)).x, _13880, float((_13778 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            int2 _5352 = int2(_5318);
            uint _13881;
            do
            {
                _5937 = any(_5318 >= _2635);
                if (_5937)
                {
                    _13881 = 0u;
                    break;
                }
                _13881 = _368.r_game_motion_vector_field_x_data[(_5352.y * _2655.x) + _5352.x];
                break;
            } while(false);
            uint _13882;
            do
            {
                if (_5937)
                {
                    _13882 = 0u;
                    break;
                }
                _13882 = _394.r_game_motion_vector_field_y_data[(_5352.y * _2655.x) + _5352.x];
                break;
            } while(false);
            float _6002 = float((_13881 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _6017 = _6002 > 0.0;
            bool _6026;
            if (_6017)
            {
                _6026 = (_13881 & 2147483648u) == 0u;
            }
            else
            {
                _6026 = _6017;
            }
            float _13987;
            if (_6026)
            {
                _13987 = 1.0 - _6002;
            }
            else
            {
                _13987 = _6002;
            }
            float4 _5913 = float4(float2(as_type<half2>(_13881)).x, float2(as_type<half2>(_13882)).x, _13987, float((_13881 >> 16u) & 31u) * 0.0322580635547637939453125) * _2612;
            float _6075 = float(_5385.z > 0.0);
            float _6087 = float(_5561.z > 0.0);
            float _6099 = float(_5737.z > 0.0);
            float _6111 = float(_5913.z > 0.0);
            float _6119 = ((_6075 + _6087) + _6099) + _6111;
            float4 _6126 = ((((_5385 * _6075) + (_5561 * _6087)) + (_5737 * _6099)) + (_5913 * _6111)) / float4((_6119 > 0.001000000047497451305389404296875) ? _6119 : 1.0);
            rw_inpainting_pyramid0.write(_6126, uint2((_2285 + int2(_2321, _2357))));
            if (cbInpaintingPyramid.mips <= 1u)
            {
                break;
            }
            float4 _6240 = spvQuadSwap(_3354, 0u);
            float4 _6242 = spvQuadSwap(_3354, 1u);
            float4 _6244 = spvQuadSwap(_3354, 2u);
            float _6261 = float(_3354.z > 0.0);
            float _6273 = float(_6240.z > 0.0);
            float _6285 = float(_6242.z > 0.0);
            float _6297 = float(_6244.z > 0.0);
            float _6305 = ((_6261 + _6273) + _6285) + _6297;
            float4 _6312 = ((((_3354 * _6261) + (_6240 * _6273)) + (_6242 * _6285)) + (_6244 * _6297)) / float4((_6305 > 0.001000000047497451305389404296875) ? _6305 : 1.0);
            float4 _6326 = spvQuadSwap(_4278, 0u);
            float4 _6328 = spvQuadSwap(_4278, 1u);
            float4 _6330 = spvQuadSwap(_4278, 2u);
            float _6347 = float(_4278.z > 0.0);
            float _6359 = float(_6326.z > 0.0);
            float _6371 = float(_6328.z > 0.0);
            float _6383 = float(_6330.z > 0.0);
            float _6391 = ((_6347 + _6359) + _6371) + _6383;
            float4 _6398 = ((((_4278 * _6347) + (_6326 * _6359)) + (_6328 * _6371)) + (_6330 * _6383)) / float4((_6391 > 0.001000000047497451305389404296875) ? _6391 : 1.0);
            float4 _6412 = spvQuadSwap(_5202, 0u);
            float4 _6414 = spvQuadSwap(_5202, 1u);
            float4 _6416 = spvQuadSwap(_5202, 2u);
            float _6433 = float(_5202.z > 0.0);
            float _6445 = float(_6412.z > 0.0);
            float _6457 = float(_6414.z > 0.0);
            float _6469 = float(_6416.z > 0.0);
            float _6477 = ((_6433 + _6445) + _6457) + _6469;
            float4 _6484 = ((((_5202 * _6433) + (_6412 * _6445)) + (_6414 * _6457)) + (_6416 * _6469)) / float4((_6477 > 0.001000000047497451305389404296875) ? _6477 : 1.0);
            float4 _6498 = spvQuadSwap(_6126, 0u);
            float4 _6500 = spvQuadSwap(_6126, 1u);
            float4 _6502 = spvQuadSwap(_6126, 2u);
            float _6519 = float(_6126.z > 0.0);
            float _6531 = float(_6498.z > 0.0);
            float _6543 = float(_6500.z > 0.0);
            float _6555 = float(_6502.z > 0.0);
            float _6563 = ((_6519 + _6531) + _6543) + _6555;
            float4 _6570 = ((((_6126 * _6519) + (_6498 * _6531)) + (_6500 * _6543)) + (_6502 * _6555)) / float4((_6563 > 0.001000000047497451305389404296875) ? _6563 : 1.0);
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2433 = int2(_2034 * uint2(16u));
                uint _2435 = _2084 / 2u;
                int _2436 = int(_2435);
                uint _2438 = _2090 / 2u;
                int _2439 = int(_2438);
                rw_inpainting_pyramid1.write(_6312, uint2((_2433 + int2(_2436, _2439))));
                spdIntermediateR[_2435][_2438] = _6312.x;
                spdIntermediateG[_2435][_2438] = _6312.y;
                spdIntermediateB[_2435][_2438] = _6312.z;
                spdIntermediateA[_2435][_2438] = _6312.w;
                uint _2459 = _2435 + 8u;
                int _2460 = int(_2459);
                rw_inpainting_pyramid1.write(_6398, uint2((_2433 + int2(_2460, _2439))));
                spdIntermediateR[_2459][_2438] = _6398.x;
                spdIntermediateG[_2459][_2438] = _6398.y;
                spdIntermediateB[_2459][_2438] = _6398.z;
                spdIntermediateA[_2459][_2438] = _6398.w;
                uint _2487 = _2438 + 8u;
                int _2488 = int(_2487);
                rw_inpainting_pyramid1.write(_6484, uint2((_2433 + int2(_2436, _2488))));
                spdIntermediateR[_2435][_2487] = _6484.x;
                spdIntermediateG[_2435][_2487] = _6484.y;
                spdIntermediateB[_2435][_2487] = _6484.z;
                spdIntermediateA[_2435][_2487] = _6484.w;
                rw_inpainting_pyramid1.write(_6570, uint2((_2433 + int2(_2460, _2488))));
                spdIntermediateR[_2459][_2487] = _6570.x;
                spdIntermediateG[_2459][_2487] = _6570.y;
                spdIntermediateB[_2459][_2487] = _6570.z;
                spdIntermediateA[_2459][_2487] = _6570.w;
            }
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _7190 = spdIntermediateR[_2084][_2090];
            float _7194 = spdIntermediateG[_2084][_2090];
            float _7198 = spdIntermediateB[_2084][_2090];
            float4 _7203 = float4(_7190, _7194, _7198, spdIntermediateA[_2084][_2090]);
            float4 _7216 = spvQuadSwap(_7203, 0u);
            float4 _7218 = spvQuadSwap(_7203, 1u);
            float4 _7220 = spvQuadSwap(_7203, 2u);
            float _7237 = float(_7198 > 0.0);
            float _7249 = float(_7216.z > 0.0);
            float _7261 = float(_7218.z > 0.0);
            float _7273 = float(_7220.z > 0.0);
            float _7281 = ((_7237 + _7249) + _7261) + _7273;
            float4 _7288 = ((((_7203 * _7237) + (_7216 * _7249)) + (_7218 * _7261)) + (_7220 * _7273)) / float4((_7281 > 0.001000000047497451305389404296875) ? _7281 : 1.0);
            bool _7158 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_7158)
            {
                uint _7168 = _2090 / 2u;
                rw_inpainting_pyramid2.write(_7288, uint2((int2(_2034 * uint2(8u)) + int2(int(_2084 / 2u), int(_7168)))));
                uint _7180 = _2084 + (_7168 % 2u);
                spdIntermediateR[_7180][_2090] = _7288.x;
                spdIntermediateG[_7180][_2090] = _7288.y;
                spdIntermediateB[_7180][_2090] = _7288.z;
                spdIntermediateA[_7180][_2090] = _7288.w;
            }
            if (cbInpaintingPyramid.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _7431 = _2275 + (_2090 % 2u);
                float _7473 = spdIntermediateR[_7431][_2278];
                float _7477 = spdIntermediateG[_7431][_2278];
                float _7481 = spdIntermediateB[_7431][_2278];
                float4 _7486 = float4(_7473, _7477, _7481, spdIntermediateA[_7431][_2278]);
                float4 _7499 = spvQuadSwap(_7486, 0u);
                float4 _7501 = spvQuadSwap(_7486, 1u);
                float4 _7503 = spvQuadSwap(_7486, 2u);
                float _7520 = float(_7481 > 0.0);
                float _7532 = float(_7499.z > 0.0);
                float _7544 = float(_7501.z > 0.0);
                float _7556 = float(_7503.z > 0.0);
                float _7564 = ((_7520 + _7532) + _7544) + _7556;
                float4 _7571 = ((((_7486 * _7520) + (_7499 * _7532)) + (_7501 * _7544)) + (_7503 * _7556)) / float4((_7564 > 0.001000000047497451305389404296875) ? _7564 : 1.0);
                if (_7158)
                {
                    uint _7449 = _2090 / 2u;
                    rw_inpainting_pyramid3.write(_7571, uint2((int2(_2034 * uint2(4u)) + int2(int(_2084 / 2u), int(_7449)))));
                    uint _7461 = _2275 + _7449;
                    spdIntermediateR[_7461][_2278] = _7571.x;
                    spdIntermediateG[_7461][_2278] = _7571.y;
                    spdIntermediateB[_7461][_2278] = _7571.z;
                    spdIntermediateA[_7461][_2278] = _7571.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _7713 = (_2084 * 4u) + _2090;
                uint _7715 = _2090 * 4u;
                float _7752 = spdIntermediateR[_7713][_7715];
                float _7756 = spdIntermediateG[_7713][_7715];
                float _7760 = spdIntermediateB[_7713][_7715];
                float4 _7765 = float4(_7752, _7756, _7760, spdIntermediateA[_7713][_7715]);
                float4 _7778 = spvQuadSwap(_7765, 0u);
                float4 _7780 = spvQuadSwap(_7765, 1u);
                float4 _7782 = spvQuadSwap(_7765, 2u);
                float _7799 = float(_7760 > 0.0);
                float _7811 = float(_7778.z > 0.0);
                float _7823 = float(_7780.z > 0.0);
                float _7835 = float(_7782.z > 0.0);
                float _7843 = ((_7799 + _7811) + _7823) + _7835;
                float4 _7850 = ((((_7765 * _7799) + (_7778 * _7811)) + (_7780 * _7823)) + (_7782 * _7835)) / float4((_7843 > 0.001000000047497451305389404296875) ? _7843 : 1.0);
                if (_7158)
                {
                    uint _7728 = _2084 / 2u;
                    rw_inpainting_pyramid4.write(_7850, uint2((int2(_2034 * uint2(2u)) + int2(int(_7728), int(_2090 / 2u)))));
                    uint _7742 = _7728 + _2090;
                    spdIntermediateR[_7742][0u] = _7850.x;
                    spdIntermediateG[_7742][0u] = _7850.y;
                    spdIntermediateB[_7742][0u] = _7850.z;
                    spdIntermediateA[_7742][0u] = _7850.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _8020 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _8033 = spvQuadSwap(_8020, 0u);
                float4 _8035 = spvQuadSwap(_8020, 1u);
                float4 _8037 = spvQuadSwap(_8020, 2u);
                float _8054 = float(spdIntermediateB[gl_LocalInvocationIndex][0u] > 0.0);
                float _8066 = float(_8033.z > 0.0);
                float _8078 = float(_8035.z > 0.0);
                float _8090 = float(_8037.z > 0.0);
                float _8098 = ((_8054 + _8066) + _8078) + _8090;
                if (_7158)
                {
                    rw_inpainting_pyramid5.write(((((_8020 * _8054) + (_8033 * _8066)) + (_8035 * _8078)) + (_8037 * _8090)) / float4((_8098 > 0.001000000047497451305389404296875) ? _8098 : 1.0), uint2(int2(_2034)));
                }
            }
            break;
        } while(false);
        if (cbInpaintingPyramid.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _8234 = atomic_fetch_add_explicit((volatile device atomic_uint*)&rw_counters.data[0], 1u, memory_order_relaxed);
            spdCounter = _8234;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbInpaintingPyramid.numWorkGroups - 1u))
        {
            break;
        }
        uint _8302;
        uint _8306;
        uint _8254 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[0], 0u, memory_order_relaxed);
        do
        {
            _8302 = _2084 * 4u;
            int _8304 = int(_8302);
            _8306 = _2090 * 4u;
            int _8308 = int(_8306);
            int2 _8309 = int2(_8304, _8308);
            uint2 _8320 = uint2(_8309);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8534 = rw_inpainting_pyramid5.read(uint2(_8309));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8638 = rw_inpainting_pyramid5.read(uint2(int2(_8320 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8742 = rw_inpainting_pyramid5.read(uint2(int2(_8320 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8846 = rw_inpainting_pyramid5.read(uint2(int2(_8320 + uint2(1u))));
            float _8910 = float(_8534.z > 0.0);
            float _8922 = float(_8638.z > 0.0);
            float _8934 = float(_8742.z > 0.0);
            float _8946 = float(_8846.z > 0.0);
            float _8954 = ((_8910 + _8922) + _8934) + _8946;
            float4 _8961 = ((((_8534 * _8910) + (_8638 * _8922)) + (_8742 * _8934)) + (_8846 * _8946)) / float4((_8954 > 0.001000000047497451305389404296875) ? _8954 : 1.0);
            rw_inpainting_pyramid6.write(_8961, uint2(_2280));
            int _8330 = int(_8302 + 2u);
            int2 _8335 = int2(_8330, _8308);
            int _8339 = int(_2275 + 1u);
            uint2 _8346 = uint2(_8335);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9170 = rw_inpainting_pyramid5.read(uint2(_8335));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9274 = rw_inpainting_pyramid5.read(uint2(int2(_8346 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9378 = rw_inpainting_pyramid5.read(uint2(int2(_8346 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9482 = rw_inpainting_pyramid5.read(uint2(int2(_8346 + uint2(1u))));
            float _9546 = float(_9170.z > 0.0);
            float _9558 = float(_9274.z > 0.0);
            float _9570 = float(_9378.z > 0.0);
            float _9582 = float(_9482.z > 0.0);
            float _9590 = ((_9546 + _9558) + _9570) + _9582;
            float4 _9597 = ((((_9170 * _9546) + (_9274 * _9558)) + (_9378 * _9570)) + (_9482 * _9582)) / float4((_9590 > 0.001000000047497451305389404296875) ? _9590 : 1.0);
            rw_inpainting_pyramid6.write(_9597, uint2(int2(_8339, _2279)));
            int _8360 = int(_8306 + 2u);
            int2 _8361 = int2(_8304, _8360);
            int _8369 = int(_2278 + 1u);
            uint2 _8372 = uint2(_8361);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9806 = rw_inpainting_pyramid5.read(uint2(_8361));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9910 = rw_inpainting_pyramid5.read(uint2(int2(_8372 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10014 = rw_inpainting_pyramid5.read(uint2(int2(_8372 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10118 = rw_inpainting_pyramid5.read(uint2(int2(_8372 + uint2(1u))));
            float _10182 = float(_9806.z > 0.0);
            float _10194 = float(_9910.z > 0.0);
            float _10206 = float(_10014.z > 0.0);
            float _10218 = float(_10118.z > 0.0);
            float _10226 = ((_10182 + _10194) + _10206) + _10218;
            float4 _10233 = ((((_9806 * _10182) + (_9910 * _10194)) + (_10014 * _10206)) + (_10118 * _10218)) / float4((_10226 > 0.001000000047497451305389404296875) ? _10226 : 1.0);
            rw_inpainting_pyramid6.write(_10233, uint2(int2(_2276, _8369)));
            int2 _8387 = int2(_8330, _8360);
            uint2 _8398 = uint2(_8387);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10442 = rw_inpainting_pyramid5.read(uint2(_8387));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10546 = rw_inpainting_pyramid5.read(uint2(int2(_8398 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10650 = rw_inpainting_pyramid5.read(uint2(int2(_8398 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _10754 = rw_inpainting_pyramid5.read(uint2(int2(_8398 + uint2(1u))));
            float _10818 = float(_10442.z > 0.0);
            float _10830 = float(_10546.z > 0.0);
            float _10842 = float(_10650.z > 0.0);
            float _10854 = float(_10754.z > 0.0);
            float _10862 = ((_10818 + _10830) + _10842) + _10854;
            float4 _10869 = ((((_10442 * _10818) + (_10546 * _10830)) + (_10650 * _10842)) + (_10754 * _10854)) / float4((_10862 > 0.001000000047497451305389404296875) ? _10862 : 1.0);
            rw_inpainting_pyramid6.write(_10869, uint2(int2(_8339, _8369)));
            if (cbInpaintingPyramid.mips <= 7u)
            {
                break;
            }
            float _10982 = float(_8961.z > 0.0);
            float _10994 = float(_9597.z > 0.0);
            float _11006 = float(_10233.z > 0.0);
            float _11018 = float(_10869.z > 0.0);
            float _11026 = ((_10982 + _10994) + _11006) + _11018;
            float4 _11033 = ((((_8961 * _10982) + (_9597 * _10994)) + (_10233 * _11006)) + (_10869 * _11018)) / float4((_11026 > 0.001000000047497451305389404296875) ? _11026 : 1.0);
            rw_inpainting_pyramid7.write(_11033, uint2(_2290));
            spdIntermediateR[_2084][_2090] = _11033.x;
            spdIntermediateG[_2084][_2090] = _11033.y;
            spdIntermediateB[_2084][_2090] = _11033.z;
            spdIntermediateA[_2084][_2090] = _11033.w;
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _11290 = spdIntermediateR[_2084][_2090];
            float _11294 = spdIntermediateG[_2084][_2090];
            float _11298 = spdIntermediateB[_2084][_2090];
            float4 _11303 = float4(_11290, _11294, _11298, spdIntermediateA[_2084][_2090]);
            float4 _11316 = spvQuadSwap(_11303, 0u);
            float4 _11318 = spvQuadSwap(_11303, 1u);
            float4 _11320 = spvQuadSwap(_11303, 2u);
            float _11337 = float(_11298 > 0.0);
            float _11349 = float(_11316.z > 0.0);
            float _11361 = float(_11318.z > 0.0);
            float _11373 = float(_11320.z > 0.0);
            float _11381 = ((_11337 + _11349) + _11361) + _11373;
            float4 _11388 = ((((_11303 * _11337) + (_11316 * _11349)) + (_11318 * _11361)) + (_11320 * _11373)) / float4((_11381 > 0.001000000047497451305389404296875) ? _11381 : 1.0);
            bool _11258 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_11258)
            {
                uint _11268 = _2090 / 2u;
                rw_inpainting_pyramid8.write(_11388, uint2(int2(int(_2084 / 2u), int(_11268))));
                uint _11280 = _2084 + (_11268 % 2u);
                spdIntermediateR[_11280][_2090] = _11388.x;
                spdIntermediateG[_11280][_2090] = _11388.y;
                spdIntermediateB[_11280][_2090] = _11388.z;
                spdIntermediateA[_11280][_2090] = _11388.w;
            }
            if (cbInpaintingPyramid.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _11531 = _2275 + (_2090 % 2u);
                float _11573 = spdIntermediateR[_11531][_2278];
                float _11577 = spdIntermediateG[_11531][_2278];
                float _11581 = spdIntermediateB[_11531][_2278];
                float4 _11586 = float4(_11573, _11577, _11581, spdIntermediateA[_11531][_2278]);
                float4 _11599 = spvQuadSwap(_11586, 0u);
                float4 _11601 = spvQuadSwap(_11586, 1u);
                float4 _11603 = spvQuadSwap(_11586, 2u);
                float _11620 = float(_11581 > 0.0);
                float _11632 = float(_11599.z > 0.0);
                float _11644 = float(_11601.z > 0.0);
                float _11656 = float(_11603.z > 0.0);
                float _11664 = ((_11620 + _11632) + _11644) + _11656;
                float4 _11671 = ((((_11586 * _11620) + (_11599 * _11632)) + (_11601 * _11644)) + (_11603 * _11656)) / float4((_11664 > 0.001000000047497451305389404296875) ? _11664 : 1.0);
                if (_11258)
                {
                    uint _11549 = _2090 / 2u;
                    rw_inpainting_pyramid9.write(_11671, uint2(int2(int(_2084 / 2u), int(_11549))));
                    uint _11561 = _2275 + _11549;
                    spdIntermediateR[_11561][_2278] = _11671.x;
                    spdIntermediateG[_11561][_2278] = _11671.y;
                    spdIntermediateB[_11561][_2278] = _11671.z;
                    spdIntermediateA[_11561][_2278] = _11671.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _11813 = _8302 + _2090;
                float _11852 = spdIntermediateR[_11813][_8306];
                float _11856 = spdIntermediateG[_11813][_8306];
                float _11860 = spdIntermediateB[_11813][_8306];
                float4 _11865 = float4(_11852, _11856, _11860, spdIntermediateA[_11813][_8306]);
                float4 _11878 = spvQuadSwap(_11865, 0u);
                float4 _11880 = spvQuadSwap(_11865, 1u);
                float4 _11882 = spvQuadSwap(_11865, 2u);
                float _11899 = float(_11860 > 0.0);
                float _11911 = float(_11878.z > 0.0);
                float _11923 = float(_11880.z > 0.0);
                float _11935 = float(_11882.z > 0.0);
                float _11943 = ((_11899 + _11911) + _11923) + _11935;
                float4 _11950 = ((((_11865 * _11899) + (_11878 * _11911)) + (_11880 * _11923)) + (_11882 * _11935)) / float4((_11943 > 0.001000000047497451305389404296875) ? _11943 : 1.0);
                if (_11258)
                {
                    uint _11828 = _2084 / 2u;
                    rw_inpainting_pyramid10.write(_11950, uint2(int2(int(_11828), int(_2090 / 2u))));
                    uint _11842 = _11828 + _2090;
                    spdIntermediateR[_11842][0u] = _11950.x;
                    spdIntermediateG[_11842][0u] = _11950.y;
                    spdIntermediateB[_11842][0u] = _11950.z;
                    spdIntermediateA[_11842][0u] = _11950.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _12120 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _12133 = spvQuadSwap(_12120, 0u);
                float4 _12135 = spvQuadSwap(_12120, 1u);
                float4 _12137 = spvQuadSwap(_12120, 2u);
                float _12154 = float(spdIntermediateB[gl_LocalInvocationIndex][0u] > 0.0);
                float _12166 = float(_12133.z > 0.0);
                float _12178 = float(_12135.z > 0.0);
                float _12190 = float(_12137.z > 0.0);
                float _12198 = ((_12154 + _12166) + _12178) + _12190;
                if (_11258)
                {
                    rw_inpainting_pyramid11.write(((((_12120 * _12154) + (_12133 * _12166)) + (_12135 * _12178)) + (_12137 * _12190)) / float4((_12198 > 0.001000000047497451305389404296875) ? _12198 : 1.0), uint2(int2(0)));
                }
            }
            break;
        } while(false);
        break;
    } while(false);
}

)FZMSL",
            256, 1, 1, srv, uav, cb, 2, 12, 2, nullptr, uavBuffer, 0, 1
        };
        return &shader;
    }
    case FFX_FRAMEINTERPOLATION_PASS_DEBUG_VIEW: {
        static constexpr Ffx31Binding srv[] = {
            {L"r_game_motion_vector_field_x", 0, true},
            {L"r_game_motion_vector_field_y", 1, true},
            {L"r_optical_flow_motion_vector_field_x", 2, true},
            {L"r_optical_flow_motion_vector_field_y", 3, true},
            {L"r_disocclusion_mask", 4, false},
            {L"r_present_backbuffer", 5, false},
            {L"r_inpainting_pyramid", 6, false},
            {L"r_current_interpolation_source", 7, false},
            {L"r_input_distortion_field", 8, false},
        };
        static constexpr Ffx31Binding uav[] = {
            {L"rw_output", 9, false},
        };
        static constexpr Ffx31Binding cb[] = {
            {L"cbFI", 10, true},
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

struct FfxFrameInterpolationDebugViewport
{
    int2 offset;
    int2 size;
};

struct cbFI_t
{
    int2 renderSize;
    int2 displaySize;
    float2 displaySizeRcp;
    float cameraNear;
    float cameraFar;
    int2 upscalerTargetSize;
    int Mode;
    int reset;
    float4 fDeviceToViewDepth;
    float deltaTime;
    int HUDLessAttachedFactor;
    int2 distortionFieldSize;
    float2 opticalFlowScale;
    int opticalFlowBlockSize;
    uint dispatchFlags;
    int2 maxRenderSize;
    int opticalFlowHalfResMode;
    int NumInstances;
    int2 interpolationRectBase;
    int2 interpolationRectSize;
    packed_float3 debugBarColor;
    uint backBufferTransferFunction;
    float2 minMaxLuminance;
    float fTanHalfFOV;
    int _pad1;
    float2 fJitter;
    float2 fMotionVectorScale;
};

struct r_game_motion_vector_field_x
{
    uint r_game_motion_vector_field_x_data[1];
};

struct r_game_motion_vector_field_y
{
    uint r_game_motion_vector_field_y_data[1];
};

struct r_optical_flow_motion_vector_field_x
{
    uint r_optical_flow_motion_vector_field_x_data[1];
};

struct r_optical_flow_motion_vector_field_y
{
    uint r_optical_flow_motion_vector_field_y_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 4> _4217 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_game_motion_vector_field_x& _308 [[buffer(0)]], const device r_game_motion_vector_field_y& _335 [[buffer(1)]], const device r_optical_flow_motion_vector_field_x& _373 [[buffer(2)]], const device r_optical_flow_motion_vector_field_y& _398 [[buffer(3)]], constant cbFI_t& cbFI [[buffer(10)]], texture2d<float> r_disocclusion_mask [[texture(4)]], texture2d<float> r_present_backbuffer [[texture(5)]], texture2d<float> r_inpainting_pyramid [[texture(6)]], texture2d<float> r_current_interpolation_source [[texture(7)]], texture2d<float> r_input_distortion_field [[texture(8)]], texture2d<float, access::write> rw_output [[texture(9)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        if (any(gl_GlobalInvocationID.xy >= uint2(cbFI.displaySize)))
        {
            break;
        }
        int2 _1270 = int2(gl_GlobalInvocationID.xy);
        float2 _1342 = float2(cbFI.displaySize);
        int2 _1345 = int2(_1342 * float2(0.3333333432674407958984375));
        int _3852;
        _3852 = 0;
        spvUnsafeArray<spvUnsafeArray<FfxFrameInterpolationDebugViewport, 3>, 3> _1315;
        for (; _3852 < 3; _3852++)
        {
            for (int _4178 = 0; _4178 < 3; )
            {
                _1315[_3852][_4178].offset = _1345 * int2(_4178, _3852);
                _1315[_3852][_4178].size = _1345;
                _4178++;
                continue;
            }
        }
        int2 _1447 = _1315[0][0].offset + _1315[0][0].size;
        int _1449 = _1270.x;
        bool _1452 = _1449 >= _1315[0][0].offset.x;
        bool _1460;
        if (_1452)
        {
            _1460 = _1449 < _1447.x;
        }
        else
        {
            _1460 = _1452;
        }
        bool _1476;
        if (_1460)
        {
            int _1463 = _1270.y;
            bool _1466 = _1463 >= _1315[0][0].offset.y;
            bool _1474;
            if (_1466)
            {
                _1474 = _1463 < _1447.y;
            }
            else
            {
                _1474 = _1466;
            }
            _1476 = _1474;
        }
        else
        {
            _1476 = _1460;
        }
        if (_1476)
        {
            bool _1618;
            float2 _1511 = (float2(_1270 - _1315[0][0].offset) + float2(0.5)) / float2(_1315[0][0].size);
            int2 _1529 = int2(_1511 * float2(cbFI.renderSize));
            uint _3853;
            do
            {
                _1618 = any(uint2(_1529) >= uint2(cbFI.renderSize));
                if (_1618)
                {
                    _3853 = 0u;
                    break;
                }
                _3853 = _308.r_game_motion_vector_field_x_data[(_1529.y * cbFI.renderSize.x) + _1529.x];
                break;
            } while(false);
            uint _3854;
            do
            {
                if (_1618)
                {
                    _3854 = 0u;
                    break;
                }
                _3854 = _335.r_game_motion_vector_field_y_data[(_1529.y * cbFI.renderSize.x) + _1529.x];
                break;
            } while(false);
            float _1683 = float((_3853 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            float2 _3895;
            if ((isunordered(_1683, 0.0) || _1683 <= 0.0))
            {
                float4 _3893;
                int2 _4171;
                _4171 = cbFI.renderSize;
                _3893 = float4(0.0);
                int2 _1553;
                float4 _1816;
                int _3892 = 0;
                for (;;)
                {
                    bool _1543 = _3892 < 11;
                    bool _1549;
                    if (_1543)
                    {
                        _1549 = _3893.w == 0.0;
                    }
                    else
                    {
                        _1549 = _1543;
                    }
                    if (_1549)
                    {
                        _1553 = _4171 / int2(2);
                        float2 _1828 = (_1511 * float2(_1553)) - float2(0.5);
                        int2 _1831 = int2(floor(_1828));
                        float2 _1871 = fract(_1828);
                        float _1840 = _1871.x;
                        float _1841 = 1.0 - _1840;
                        float _1843 = _1871.y;
                        float _1844 = 1.0 - _1843;
                        spvUnsafeArray<float, 4> _3702 = spvUnsafeArray<float, 4>({ _1841 * _1844, _1840 * _1844, _1841 * _1843, _1840 * _1843 });
                        spvUnsafeArray<float, 4> _3552 = _3702;
                        float _4174;
                        float4 _4175;
                        _4175 = float4(0.0);
                        _4174 = 0.0;
                        float _4213;
                        float4 _4214;
                        for (int _4173 = 0; _4173 < 4; _4175 = _4214, _4174 = _4213, _4173++)
                        {
                            int2 _1777 = _1831 + _4217[_4173];
                            if (all(uint2(_1777) < uint2(_1553)))
                            {
                                float4 _1886 = r_inpainting_pyramid.read(uint2(_1777), _3892);
                                float _1785 = _1886.z;
                                float _1796 = (_3552[_4173] * float(_1785 > 0.0)) * _1785;
                                _4214 = _4175 + (_1886 * _1796);
                                _4213 = _4174 + _1796;
                            }
                            else
                            {
                                _4214 = _4175;
                                _4213 = _4174;
                            }
                        }
                        _1816 = _4175 / float4((_4174 > 0.0) ? _4174 : 1.0);
                        _4171 = _1553;
                        _3893 = _1816;
                        _3892++;
                        continue;
                    }
                    else
                    {
                        break;
                    }
                }
                _3895 = _3893.xy;
            }
            else
            {
                _3895 = float2(float2(as_type<half2>(_3853)).x, float2(as_type<half2>(_3854)).x);
            }
            rw_output.write(float4(float2(0.5) + ((_3895 * _1342) * 0.100000001490116119384765625), 0.5, 1.0), uint2(_1270));
        }
        int2 _1960 = _1315[0][1].offset + _1315[0][1].size;
        bool _1965 = _1449 >= _1315[0][1].offset.x;
        bool _1973;
        if (_1965)
        {
            _1973 = _1449 < _1960.x;
        }
        else
        {
            _1973 = _1965;
        }
        bool _1989;
        if (_1973)
        {
            int _1976 = _1270.y;
            bool _1979 = _1976 >= _1315[0][1].offset.y;
            bool _1987;
            if (_1979)
            {
                _1987 = _1976 < _1960.y;
            }
            else
            {
                _1987 = _1979;
            }
            _1989 = _1987;
        }
        else
        {
            _1989 = _1973;
        }
        if (_1989)
        {
            float2 _2023 = (float2(_1270 - _1315[0][1].offset) + float2(0.5)) / float2(_1315[0][1].size);
            int2 _2041 = int2(_2023 * float2(cbFI.renderSize));
            uint _3926;
            do
            {
                if (any(uint2(_2041) >= uint2(cbFI.renderSize)))
                {
                    _3926 = 0u;
                    break;
                }
                _3926 = _308.r_game_motion_vector_field_x_data[(_2041.y * cbFI.renderSize.x) + _2041.x];
                break;
            } while(false);
            float _2195 = float((_3926 >> 21u) & 1023u) * 0.000977517105638980865478515625;
            bool _2210 = _2195 > 0.0;
            bool _2219;
            if (_2210)
            {
                _2219 = (_3926 & 2147483648u) == 0u;
            }
            else
            {
                _2219 = _2210;
            }
            float _4029;
            if (_2219)
            {
                _4029 = 1.0 - _2195;
            }
            else
            {
                _4029 = _2195;
            }
            float _4061;
            if (!_2210)
            {
                float4 _4031;
                int2 _4163;
                _4163 = cbFI.renderSize;
                _4031 = float4(0.0);
                int2 _2065;
                float4 _2328;
                int _4030 = 0;
                for (;;)
                {
                    bool _2055 = _4030 < 11;
                    bool _2061;
                    if (_2055)
                    {
                        _2061 = _4031.w == 0.0;
                    }
                    else
                    {
                        _2061 = _2055;
                    }
                    if (_2061)
                    {
                        _2065 = _4163 / int2(2);
                        float2 _2340 = (_2023 * float2(_2065)) - float2(0.5);
                        int2 _2343 = int2(floor(_2340));
                        float2 _2383 = fract(_2340);
                        float _2352 = _2383.x;
                        float _2353 = 1.0 - _2352;
                        float _2355 = _2383.y;
                        float _2356 = 1.0 - _2355;
                        spvUnsafeArray<float, 4> _3684 = spvUnsafeArray<float, 4>({ _2353 * _2356, _2352 * _2356, _2353 * _2355, _2352 * _2355 });
                        spvUnsafeArray<float, 4> _3474 = _3684;
                        float _4166;
                        float4 _4167;
                        _4167 = float4(0.0);
                        _4166 = 0.0;
                        float _4208;
                        float4 _4209;
                        for (int _4165 = 0; _4165 < 4; _4167 = _4209, _4166 = _4208, _4165++)
                        {
                            int2 _2289 = _2343 + _4217[_4165];
                            if (all(uint2(_2289) < uint2(_2065)))
                            {
                                float4 _2398 = r_inpainting_pyramid.read(uint2(_2289), _4030);
                                float _2297 = _2398.z;
                                float _2308 = (_3474[_4165] * float(_2297 > 0.0)) * _2297;
                                _4209 = _4167 + (_2398 * _2308);
                                _4208 = _4166 + _2308;
                            }
                            else
                            {
                                _4209 = _4167;
                                _4208 = _4166;
                            }
                        }
                        _2328 = _4167 / float4((_4166 > 0.0) ? _4166 : 1.0);
                        _4163 = _2065;
                        _4031 = _2328;
                        _4030++;
                        continue;
                    }
                    else
                    {
                        break;
                    }
                }
                _4061 = _4031.z;
            }
            else
            {
                _4061 = _4029;
            }
            rw_output.write(float4(0.0, _4061, 0.0, 1.0), uint2(_1270));
        }
        int2 _2456 = _1315[0][2].offset + _1315[0][2].size;
        bool _2461 = _1449 >= _1315[0][2].offset.x;
        bool _2469;
        if (_2461)
        {
            _2469 = _1449 < _2456.x;
        }
        else
        {
            _2469 = _2461;
        }
        bool _2485;
        if (_2469)
        {
            int _2472 = _1270.y;
            bool _2475 = _2472 >= _1315[0][2].offset.y;
            bool _2483;
            if (_2475)
            {
                _2483 = _2472 < _2456.y;
            }
            else
            {
                _2483 = _2475;
            }
            _2485 = _2483;
        }
        else
        {
            _2485 = _2469;
        }
        if (_2485)
        {
            int2 _2543 = int2(float2(int2((float2(1.0) / cbFI.opticalFlowScale) / float2(int2(cbFI.opticalFlowBlockSize))) * int2(1)) * 1.0);
            float2 _2676 = (((float2(_1270 - _1315[0][2].offset) + float2(0.5)) / float2(_1315[0][2].size)) * float2(_2543)) - float2(0.5);
            int2 _2679 = int2(floor(_2676));
            float2 _2719 = fract(_2676);
            float _2688 = _2719.x;
            float _2689 = 1.0 - _2688;
            float _2691 = _2719.y;
            float _2692 = 1.0 - _2691;
            spvUnsafeArray<float, 4> _3666 = spvUnsafeArray<float, 4>({ _2689 * _2692, _2688 * _2692, _2689 * _2691, _2688 * _2691 });
            spvUnsafeArray<float, 4> _3398 = _3666;
            float _4065;
            float2 _4066;
            _4066 = float2(0.0);
            _4065 = 0.0;
            float _4196;
            float2 _4197;
            for (int _4064 = 0; _4064 < 4; _4066 = _4197, _4065 = _4196, _4064++)
            {
                int2 _2558 = _2679 + _4217[_4064];
                uint2 _2756 = uint2(_2558);
                if (all(_2756 < uint2(_2543)))
                {
                    bool _2798;
                    int2 _2816;
                    uint _4094;
                    do
                    {
                        _2816 = cbFI.renderSize;
                        _2798 = any(_2756 >= uint2(_2816));
                        if (_2798)
                        {
                            _4094 = 0u;
                            break;
                        }
                        _4094 = _373.r_optical_flow_motion_vector_field_x_data[(_2558.y * _2816.x) + _2558.x];
                        break;
                    } while(false);
                    uint _4095;
                    do
                    {
                        if (_2798)
                        {
                            _4095 = 0u;
                            break;
                        }
                        _4095 = _398.r_optical_flow_motion_vector_field_y_data[(_2558.y * _2816.x) + _2558.x];
                        break;
                    } while(false);
                    _4197 = _4066 + (float2(float2(as_type<half2>(_4094)).x, float2(as_type<half2>(_4095)).x) * _3398[_4064]);
                    _4196 = _4065 + _3398[_4064];
                }
                else
                {
                    _4197 = _4066;
                    _4196 = _4065;
                }
            }
            float2 _4069;
            if (_4065 > 0.0)
            {
                _4069 = _4066 / float2(_4065);
            }
            else
            {
                _4069 = _4066;
            }
            rw_output.write(float4(float2(0.5) + ((_4069 * _1342) * 0.100000001490116119384765625), 0.5, 1.0), uint2(_1270));
        }
        int2 _2994 = _1315[2][0].offset + _1315[2][0].size;
        bool _2999 = _1449 >= _1315[2][0].offset.x;
        bool _3007;
        if (_2999)
        {
            _3007 = _1449 < _2994.x;
        }
        else
        {
            _3007 = _2999;
        }
        bool _3023;
        if (_3007)
        {
            int _3010 = _1270.y;
            bool _3013 = _3010 >= _1315[2][0].offset.y;
            bool _3021;
            if (_3013)
            {
                _3021 = _3010 < _2994.y;
            }
            else
            {
                _3021 = _3013;
            }
            _3023 = _3021;
        }
        else
        {
            _3023 = _3007;
        }
        if (_3023)
        {
            rw_output.write(float4(fast::clamp(r_disocclusion_mask.sample(s_LinearClamp, (((float2(_1270 - _1315[2][0].offset) + float2(0.5)) / float2(_1315[2][0].size)) * (float2(cbFI.renderSize) / float2(cbFI.maxRenderSize))), level(0.0)).xy, float2(0.0), float2(1.0)), 0.0, 1.0), uint2(_1270));
        }
        int2 _3111 = _1315[2][1].offset + _1315[2][1].size;
        bool _3116 = _1449 >= _1315[2][1].offset.x;
        bool _3124;
        if (_3116)
        {
            _3124 = _1449 < _3111.x;
        }
        else
        {
            _3124 = _3116;
        }
        bool _3140;
        if (_3124)
        {
            int _3127 = _1270.y;
            bool _3130 = _3127 >= _1315[2][1].offset.y;
            bool _3138;
            if (_3130)
            {
                _3138 = _3127 < _3111.y;
            }
            else
            {
                _3138 = _3130;
            }
            _3140 = _3138;
        }
        else
        {
            _3140 = _3124;
        }
        if (_3140)
        {
            rw_output.write(float4(r_current_interpolation_source.sample(s_LinearClamp, ((float2(_1270 - _1315[2][1].offset) + float2(0.5)) / float2(_1315[2][1].size)), level(0.0)).xyz, 1.0), uint2(_1270));
        }
        int2 _3196 = _1315[2][2].offset + _1315[2][2].size;
        bool _3201 = _1449 >= _1315[2][2].offset.x;
        bool _3209;
        if (_3201)
        {
            _3209 = _1449 < _3196.x;
        }
        else
        {
            _3209 = _3201;
        }
        bool _3225;
        if (_3209)
        {
            int _3212 = _1270.y;
            bool _3215 = _3212 >= _1315[2][2].offset.y;
            bool _3223;
            if (_3215)
            {
                _3223 = _3212 < _3196.y;
            }
            else
            {
                _3223 = _3215;
            }
            _3225 = _3223;
        }
        else
        {
            _3225 = _3209;
        }
        if (_3225)
        {
            float2 _3264 = (float2(_1270 - _1315[2][2].offset) + float2(0.5)) / float2(_1315[2][2].size);
            float4 _4093;
            if (cbFI.HUDLessAttachedFactor == 1)
            {
                _4093 = r_present_backbuffer.sample(s_LinearClamp, _3264, level(0.0));
            }
            else
            {
                _4093 = float4(abs(r_input_distortion_field.sample(s_LinearClamp, _3264, level(0.0)).xy) * 10.0, 0.0, 1.0);
            }
            rw_output.write(_4093, uint2(_1270));
        }
        break;
    } while(false);
}

)FZMSL",
            8, 8, 1, srv, uav, cb, 9, 1, 1, nullptr, nullptr, 0, 0
        };
        return &shader;
    }
    default: return nullptr;
    }
    return nullptr;
}
