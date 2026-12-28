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

struct rw_reconstructed_depth_interpolated_frame
{
    uint rw_reconstructed_depth_interpolated_frame_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 4> _704 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_depth_interpolated_frame& _149 [[buffer(4)]], constant cbFI_t& cbFI [[buffer(5)]], texture2d<float> r_dilated_motion_vectors [[texture(0)]], texture2d<float> r_dilated_depth [[texture(1)]], texture2d<float> r_input_distortion_field [[texture(3)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _352 = uint2(cbFI.renderSize);
        if (any(gl_GlobalInvocationID.xy >= _352))
        {
            break;
        }
        int2 _360 = int2(gl_GlobalInvocationID.xy);
        float2 _413 = float2(cbFI.renderSize);
        float2 _414 = (float2(_360) + float2(0.5)) / _413;
        int2 _424 = _360 + int2(r_input_distortion_field.sample(s_LinearClamp, _414, level(0.0)).xy * _413);
        float4 _462 = r_dilated_depth.read(uint2(_424), 0);
        float _463 = _462.x;
        float2 _542 = ((_414 + (r_dilated_motion_vectors.read(uint2(_424), 0).xy * 0.5)) * _413) - float2(0.5);
        int2 _545 = int2(floor(_542));
        float2 _585 = fract(_542);
        float _554 = _585.x;
        float _555 = 1.0 - _554;
        float _557 = _585.y;
        float _558 = 1.0 - _557;
        spvUnsafeArray<float, 4> _688 = spvUnsafeArray<float, 4>({ _555 * _558, _554 * _558, _555 * _557, _554 * _557 });
        spvUnsafeArray<float, 4> _664 = _688;
        for (int _699 = 0; _699 < 4; _699++)
        {
            int2 _504 = _545 + _704[_699];
            if (_664[_699] > 0.001000000047497451305389404296875)
            {
                uint2 _593 = uint2(_504);
                if (all(_593 < _352))
                {
                    do
                    {
                        if (any(_593 >= _352))
                        {
                            break;
                        }
                        uint _635 = atomic_fetch_max_explicit((device atomic_uint*)&_149.rw_reconstructed_depth_interpolated_frame_data[(_504.y * cbFI.renderSize.x) + _504.x], as_type<uint>(_463), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        break;
    } while(false);
}

