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

