#pragma clang diagnostic ignored "-Wunused-variable"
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

