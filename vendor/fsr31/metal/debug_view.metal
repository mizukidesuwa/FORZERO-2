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

