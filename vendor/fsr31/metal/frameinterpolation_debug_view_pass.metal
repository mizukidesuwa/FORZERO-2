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

