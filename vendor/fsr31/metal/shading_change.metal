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

