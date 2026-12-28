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

struct rw_reconstructed_depth_previous_frame
{
    uint rw_reconstructed_depth_previous_frame_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 9> _368 = spvUnsafeArray<int2, 9>({ int2(0), int2(1, 0), int2(0, 1), int2(0, -1), int2(-1, 0), int2(-1, 1), int2(1), int2(-1), int2(1, -1) });
constant spvUnsafeArray<int2, 4> _914 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_depth_previous_frame& _186 [[buffer(2)]], constant cbFI_t& cbFI [[buffer(5)]], texture2d<float> r_input_motion_vectors [[texture(0)]], depth2d<float, access::read> r_input_depth [[texture(1)]], texture2d<float, access::write> rw_dilated_motion_vectors [[texture(3)]], texture2d<float, access::write> rw_dilated_depth [[texture(4)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _466 = uint2(cbFI.renderSize);
        if (any(gl_GlobalInvocationID.xy >= _466))
        {
            break;
        }
        int2 _474 = int2(gl_GlobalInvocationID.xy);
        spvUnsafeArray<float, 9> _556;
        for (int _898 = 0; _898 < 9; )
        {
            _556[_898] = r_input_depth.read(uint2((_474 + _368[_898])), 0);
            _898++;
            continue;
        }
        float _900;
        int2 _901;
        _901 = _474;
        _900 = _556[0];
        float _908;
        int2 _910;
        for (int _899 = 1; _899 < 9; _901 = _910, _900 = _908, _899++)
        {
            int2 _594 = _474 + _368[_899];
            if (all(uint2(_594) < _466))
            {
                bool _604 = _556[_899] > _900;
                _910 = select(_901, _594, bool2(_604));
                _908 = _604 ? _556[_899] : _900;
            }
            else
            {
                _910 = _901;
                _908 = _900;
            }
        }
        float2 _638 = r_input_motion_vectors.read(uint2(_901), 0).xy * cbFI.fMotionVectorScale;
        rw_dilated_depth.write(float4(_900, 0.0, 0.0, 0.0), uint2(_474));
        rw_dilated_motion_vectors.write(float4(_638, 0.0, 0.0), uint2(_474));
        float2 _688 = float2(cbFI.renderSize);
        float2 _745 = ((((float2(_474) + float2(0.5)) / _688) + (_638 * float(length(_638 * float2(cbFI.displaySize)) > 0.100000001490116119384765625))) * _688) - float2(0.5);
        int2 _748 = int2(floor(_745));
        float2 _788 = fract(_745);
        float _757 = _788.x;
        float _758 = 1.0 - _757;
        float _760 = _788.y;
        float _761 = 1.0 - _760;
        spvUnsafeArray<float, 4> _887 = spvUnsafeArray<float, 4>({ _758 * _761, _757 * _761, _758 * _760, _757 * _760 });
        spvUnsafeArray<float, 4> _863 = _887;
        for (int _902 = 0; _902 < 4; _902++)
        {
            if (_863[_902] > 0.001000000047497451305389404296875)
            {
                int2 _713 = _748 + _914[_902];
                uint2 _792 = uint2(_713);
                if (all(_792 < _466))
                {
                    do
                    {
                        if (any(_792 >= _466))
                        {
                            break;
                        }
                        uint _834 = atomic_fetch_max_explicit((device atomic_uint*)&_186.rw_reconstructed_depth_previous_frame_data[(_713.y * cbFI.renderSize.x) + _713.x], as_type<uint>(_900), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        break;
    } while(false);
}

