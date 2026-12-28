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

