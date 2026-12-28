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

