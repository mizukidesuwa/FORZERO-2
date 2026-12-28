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

