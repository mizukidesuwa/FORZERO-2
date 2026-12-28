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

