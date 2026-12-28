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

// Implementation of signed integer mod accurate to SPIR-V specification
template<typename Tx, typename Ty>
inline Tx spvSMod(Tx x, Ty y)
{
    Tx remainder = x - y * (x / y);
    return select(Tx(remainder + y), remainder, remainder == 0 || (x >= 0) == (y >= 0));
}

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

struct rw_optical_flow_scd_histogram
{
    uint rw_optical_flow_scd_histogram_data[2304];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(32u, 8u, 1u);

kernel void main0(device rw_optical_flow_scd_histogram& _78 [[buffer(1)]], constant cbOF_t& cbOF [[buffer(2)]], texture2d<uint> r_optical_flow_input [[texture(0)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<uint, 2560> scdBuffer;
    int3 _315 = int3(gl_GlobalInvocationID);
    int _323 = int(gl_LocalInvocationIndex);
    uint _375 = uint(cbOF.iInputLumaResolution.x) / 3u;
    uint _379 = uint(cbOF.iInputLumaResolution.y) / 3u;
    int _381 = _315.z;
    uint _382 = uint(_381);
    uint _390 = _375 * (_382 % 3u);
    uint _393 = _379 * (_382 / 3u);
    uint _399 = _393 + _379;
    uint _402 = uint(_323 * 10);
    for (int _607 = 0; _607 < 10; )
    {
        scdBuffer[_402 + uint(_607)] = 0u;
        _607++;
        continue;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    uint _422 = _390 + uint(4 * _315.x);
    if (_422 < (_390 + _375))
    {
        int2 _608;
        _608 = int2(int(_422), int(_393 + uint(_315.y)));
        for (; uint(_608.y) < _399; )
        {
            uint4 _460 = uint4(r_optical_flow_input.read(uint2(_608), 0).x, r_optical_flow_input.read(uint2((_608 + int2(1, 0))), 0).x, r_optical_flow_input.read(uint2((_608 + int2(2, 0))), 0).x, r_optical_flow_input.read(uint2((_608 + int2(3, 0))), 0).x) * uint4(10u);
            uint _463 = uint(spvSMod(_323, 10));
            uint _469 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.x + _463], 1u, memory_order_relaxed);
            uint _475 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.y + _463], 1u, memory_order_relaxed);
            uint _481 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.z + _463], 1u, memory_order_relaxed);
            uint _487 = atomic_fetch_add_explicit((threadgroup atomic_uint*)&scdBuffer[_460.w + _463], 1u, memory_order_relaxed);
            int2 _601 = _608;
            _601.y = _608.y + 128;
            _608 = _601;
            continue;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    uint _610;
    _610 = 0u;
    for (int _609 = 0; _609 < 10; )
    {
        _610 += scdBuffer[_402 + uint(_609)];
        _609++;
        continue;
    }
    int _525 = int(uint(256 * _381) + gl_LocalInvocationIndex);
    do
    {
        if (any(uint2(int2(_525, 0)) >= uint2(2304u, 1u)))
        {
            break;
        }
        uint _586 = atomic_fetch_add_explicit((device atomic_uint*)&_78.rw_optical_flow_scd_histogram_data[_525], _610, memory_order_relaxed);
        break;
    } while(false);
}

