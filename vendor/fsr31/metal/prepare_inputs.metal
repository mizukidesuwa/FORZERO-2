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

struct rw_reconstructed_previous_nearest_depth
{
    uint nextDepth[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

constant spvUnsafeArray<int2, 9> _510 = spvUnsafeArray<int2, 9>({ int2(0), int2(1, 0), int2(0, 1), int2(0, -1), int2(-1, 0), int2(-1, 1), int2(1), int2(-1), int2(1, -1) });
constant spvUnsafeArray<int2, 4> _1296 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(device rw_reconstructed_previous_nearest_depth& _266 [[buffer(5)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(8)]], texture2d<float> r_input_motion_vectors [[texture(0)]], depth2d<float, access::read> r_input_depth [[texture(1)]], texture2d<float> r_input_color_jittered [[texture(2)]], texture2d<float, access::write> rw_dilated_motion_vectors [[texture(3)]], texture2d<float, access::write> rw_dilated_depth [[texture(4)]], texture2d<float, access::write> rw_farthest_depth [[texture(6)]], texture2d<float, access::write> rw_current_luma [[texture(7)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        uint2 _666 = uint2(cbFSR3Upscaler.iRenderSize);
        if (any(gl_GlobalInvocationID.xy >= _666))
        {
            break;
        }
        int2 _674 = int2(gl_GlobalInvocationID.xy);
        spvUnsafeArray<float, 9> _759;
        for (int _1277 = 0; _1277 < 9; )
        {
            _759[_1277] = r_input_depth.read(uint2((_674 + _510[_1277])), 0);
            _1277++;
            continue;
        }
        float _1279;
        int2 _1280;
        float _1281;
        _1281 = _759[0];
        _1280 = _674;
        _1279 = _759[0];
        float _1288;
        int2 _1290;
        float _1292;
        for (int _1278 = 1; _1278 < 9; _1281 = _1292, _1280 = _1290, _1279 = _1288, _1278++)
        {
            int2 _806 = _674 + _510[_1278];
            if (all(uint2(_806) < _666))
            {
                bool _817 = _759[_1278] > _1281;
                float _1289;
                if (_817)
                {
                    _1289 = fast::min(_1279, _759[_1278]);
                }
                else
                {
                    _1289 = _1279;
                }
                _1292 = _817 ? _759[_1278] : _1281;
                _1290 = select(_1280, _806, bool2(_817));
                _1288 = _1289;
            }
            else
            {
                _1292 = _1281;
                _1290 = _1280;
                _1288 = _1279;
            }
        }
        float2 _879 = r_input_motion_vectors.read(uint2(_1280), 0).xy * cbFSR3Upscaler.fMotionVectorScale;
        float2 _923 = float2(cbFSR3Upscaler.iRenderSize);
        float2 _1036 = ((((float2(_674) + float2(0.5)) / _923) + (_879 * float(length(_879 * float2(3840.0, 2160.0)) > mix(0.25, 0.75, fast::clamp(fast::min((cbFSR3Upscaler.fDeviceToViewDepth.y / (_1281 - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor, 65504.0) * 0.00999999977648258209228515625, 0.0, 1.0))))) * _923) - float2(0.5);
        int2 _1039 = int2(floor(_1036));
        float2 _1079 = fract(_1036);
        float _1048 = _1079.x;
        float _1049 = 1.0 - _1048;
        float _1051 = _1079.y;
        float _1052 = 1.0 - _1051;
        spvUnsafeArray<float, 4> _1262 = spvUnsafeArray<float, 4>({ _1049 * _1052, _1048 * _1052, _1049 * _1051, _1048 * _1051 });
        spvUnsafeArray<float, 4> _1226 = _1262;
        for (int _1282 = 0; _1282 < 4; _1282++)
        {
            if (_1226[_1282] > 0.0006099999882280826568603515625)
            {
                int2 _948 = _1039 + _1296[_1282];
                uint2 _1087 = uint2(_948);
                if (all(_1087 < _666))
                {
                    do
                    {
                        if (any(_1087 >= _666))
                        {
                            break;
                        }
                        uint _1116 = atomic_fetch_max_explicit((device atomic_uint*)&_266.nextDepth[(_948.y * cbFSR3Upscaler.iRenderSize.x) + _948.x], as_type<uint>(_1281), memory_order_relaxed);
                        break;
                    } while(false);
                }
            }
        }
        rw_dilated_motion_vectors.write(float4(_879, 0.0, 0.0), uint2(_674));
        rw_dilated_depth.write(float4(_1281, 0.0, 0.0, 0.0), uint2(_674));
        rw_farthest_depth.write(float4(fast::min((cbFSR3Upscaler.fDeviceToViewDepth.y / (_1279 - cbFSR3Upscaler.fDeviceToViewDepth.x)) * cbFSR3Upscaler.fViewSpaceToMetersFactor, 65504.0), 0.0, 0.0, 0.0), uint2(_674));
        rw_current_luma.write(float4(dot(fast::max(float3(0.0), r_input_color_jittered.read(uint2(_674), 0).xyz), float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875)), 0.0, 0.0, 0.0), uint2(_674));
        break;
    } while(false);
}

