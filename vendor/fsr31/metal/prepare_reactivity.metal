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

