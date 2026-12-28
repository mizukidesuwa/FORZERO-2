#pragma clang diagnostic ignored "-Wunused-variable"

#include <metal_stdlib>
#include <simd/simd.h>
#include <metal_atomic>

using namespace metal;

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

struct r_optical_flow_scd
{
    uint r_optical_flow_scd_data[3];
};

struct rw_game_motion_vector_field_x
{
    uint rw_game_motion_vector_field_x_data[1];
};

struct rw_game_motion_vector_field_y
{
    uint rw_game_motion_vector_field_y_data[1];
};

struct rw_optical_flow_motion_vector_field_x
{
    uint rw_optical_flow_motion_vector_field_x_data[1];
};

struct rw_optical_flow_motion_vector_field_y
{
    uint rw_optical_flow_motion_vector_field_y_data[1];
};

struct FrameInterpolationRWCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

kernel void main0(device r_optical_flow_scd& _126 [[buffer(0)]], device rw_game_motion_vector_field_x& _169 [[buffer(1)]], device rw_game_motion_vector_field_y& _195 [[buffer(2)]], device rw_optical_flow_motion_vector_field_x& _231 [[buffer(3)]], device rw_optical_flow_motion_vector_field_y& _257 [[buffer(4)]], volatile device FrameInterpolationRWCounters_t& rw_counters [[buffer(6)]], constant cbFI_t& cbFI [[buffer(7)]], texture2d<float, access::write> rw_disocclusion_mask [[texture(5)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        bool _369 = any(gl_GlobalInvocationID.xy >= uint2(cbFI.renderSize));
        if (_369)
        {
            break;
        }
        int2 _375 = int2(gl_GlobalInvocationID.xy);
        bool _458 = all(_375 == int2(0));
        if (_458)
        {
            uint _499 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[0], 0u, memory_order_relaxed);
        }
        if (_458)
        {
            bool _505 = cbFI.reset == 1;
            bool _471;
            if (!_505)
            {
                uint _745;
                do
                {
                    if (any(bool2(false)))
                    {
                        _745 = 0u;
                        break;
                    }
                    _745 = _126.r_optical_flow_scd_data[1];
                    break;
                } while(false);
                _471 = (_745 & 15u) != 0u;
            }
            else
            {
                _471 = _505;
            }
            if (_471)
            {
                uint _541 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[1], 0u, memory_order_relaxed);
            }
            else
            {
                uint _566 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[1], rw_counters.data[1] + 1u, memory_order_relaxed);
            }
        }
        do
        {
            if (_369)
            {
                break;
            }
            uint _597 = atomic_exchange_explicit((device atomic_uint*)&_169.rw_game_motion_vector_field_x_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _637 = atomic_exchange_explicit((device atomic_uint*)&_195.rw_game_motion_vector_field_y_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _677 = atomic_exchange_explicit((device atomic_uint*)&_231.rw_optical_flow_motion_vector_field_x_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        do
        {
            if (_369)
            {
                break;
            }
            uint _717 = atomic_exchange_explicit((device atomic_uint*)&_257.rw_optical_flow_motion_vector_field_y_data[(_375.y * cbFI.renderSize.x) + _375.x], 0u, memory_order_relaxed);
            break;
        } while(false);
        rw_disocclusion_mask.write(float4(0.0), uint2(_375));
        break;
    } while(false);
}

