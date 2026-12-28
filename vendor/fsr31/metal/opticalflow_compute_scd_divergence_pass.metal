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

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

struct rw_optical_flow_scd_histogram
{
    uint rw_optical_flow_scd_histogram_data[2304];
};

struct rw_optical_flow_scd_temp
{
    uint rw_optical_flow_scd_temp_data[3];
};

struct rw_optical_flow_scd_output
{
    uint rw_optical_flow_scd_output_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(device rw_optical_flow_scd_histogram& _168 [[buffer(0)]], device rw_optical_flow_scd_temp& _212 [[buffer(2)]], device rw_optical_flow_scd_output& _270 [[buffer(3)]], texture2d<float, access::read_write> rw_optical_flow_scd_previous_histogram [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<float, 256> sourceHistogram;
    threadgroup spvUnsafeArray<float, 256> filteredHistogram;
    threadgroup spvUnsafeArray<float, 256> tempBuffer;
    threadgroup spvUnsafeArray<float2, 256> tempBuffer2;
    bool _1581;
    int3 _967 = int3(gl_GlobalInvocationID);
    int _975 = int(gl_LocalInvocationIndex);
    int _1123 = _967.x;
    int2 _1571 = int2(_1123, 0);
    uint _2133;
    do
    {
        _1581 = any(uint2(_1571) >= uint2(2304u, 1u));
        if (_1581)
        {
            _2133 = 0u;
            break;
        }
        _2133 = _168.rw_optical_flow_scd_histogram_data[_1123];
        break;
    } while(false);
    sourceHistogram[_975] = float(_2133);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    int _1184 = _975 + 1;
    int _1193 = _975 + 2;
    int _1211 = _975 + 4;
    float _1227 = ((((((((((0.008812229149043560028076171875 * sourceHistogram[max(0, min(255, (_975 + (-5))))]) + (0.02714357711374759674072265625 * sourceHistogram[max(0, min(255, (_975 + (-4))))])) + (0.065114058554172515869140625 * sourceHistogram[max(0, min(255, (_975 + (-3))))])) + (0.12164907157421112060546875 * sourceHistogram[max(0, min(255, (_975 + (-2))))])) + (0.1769983470439910888671875 * sourceHistogram[max(0, min(255, (_975 + (-1))))])) + (0.20056541264057159423828125 * sourceHistogram[max(0, min(255, _975))])) + (0.1769983470439910888671875 * sourceHistogram[max(0, min(255, _1184))])) + (0.12164907157421112060546875 * sourceHistogram[max(0, min(255, _1193))])) + (0.065114058554172515869140625 * sourceHistogram[max(0, min(255, (_975 + 3)))])) + (0.02714357711374759674072265625 * sourceHistogram[max(0, min(255, _1211))])) + (0.008812229149043560028076171875 * sourceHistogram[max(0, min(255, (_975 + 5)))]);
    float _1229 = _1227 + 1.0;
    int _1231 = _967.y;
    if (_1231 == 0)
    {
        if (_975 == 0)
        {
            filteredHistogram[255] = 1.0;
        }
        else
        {
            filteredHistogram[_975 - 1] = _1229;
        }
    }
    else
    {
        if (_1231 == 1)
        {
            filteredHistogram[_975] = _1229;
        }
        else
        {
            if (_1231 == 2)
            {
                if (_975 == 255)
                {
                    filteredHistogram[0] = 1.0;
                }
                else
                {
                    filteredHistogram[_1184] = _1229;
                }
            }
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    tempBuffer[_975] = filteredHistogram[_975];
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1276 = _975 < 128;
    if (_1276)
    {
        tempBuffer[_975] += tempBuffer[_975 + 128];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1289 = _975 < 64;
    if (_1289)
    {
        tempBuffer[_975] += tempBuffer[_975 + 64];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    bool _1302 = _975 < 32;
    if (_1302)
    {
        tempBuffer[_975] += tempBuffer[_975 + 32];
    }
    bool _1315 = _975 < 16;
    if (_1315)
    {
        tempBuffer[_975] += tempBuffer[_975 + 16];
    }
    bool _1328 = _975 < 8;
    if (_1328)
    {
        tempBuffer[_975] += tempBuffer[_975 + 8];
    }
    bool _1341 = _975 < 4;
    if (_1341)
    {
        tempBuffer[_975] += tempBuffer[_1211];
    }
    bool _1354 = _975 < 2;
    if (_1354)
    {
        tempBuffer[_975] += tempBuffer[_1193];
    }
    if (_975 < 1)
    {
        tempBuffer[_975] += tempBuffer[_1184];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    filteredHistogram[_975] /= tempBuffer[0];
    float _1388 = filteredHistogram[_975];
    spvImageFence(rw_optical_flow_scd_previous_histogram);
    float4 _1709 = rw_optical_flow_scd_previous_histogram.read(uint2(_1571));
    float _1710 = _1709.x;
    tempBuffer2[_975] = float2(_1388 * log(_1388 / _1710), _1710 * log(_1710 / _1388));
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1276)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 128];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1289)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 64];
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (_1302)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 32];
    }
    if (_1315)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 16];
    }
    if (_1328)
    {
        tempBuffer2[_975] += tempBuffer2[_975 + 8];
    }
    if (_1341)
    {
        tempBuffer2[_975] += tempBuffer2[_1211];
    }
    if (_1354)
    {
        tempBuffer2[_975] += tempBuffer2[_1193];
    }
    if (_975 == 0)
    {
        float2 _1505 = tempBuffer2[0] + tempBuffer2[1];
        do
        {
            if (any(uint2(int2(_1231, 0)) >= uint2(3u, 1u)))
            {
                break;
            }
            uint _1737 = atomic_fetch_add_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[_1231], uint((1.0 - exp(-(abs(_1505.x) + abs(_1505.y)))) * 111111.109375), memory_order_relaxed);
            break;
        } while(false);
        bool _1756;
        uint _2134;
        do
        {
            _1756 = any(bool2(false));
            if (_1756)
            {
                _2134 = 0u;
                break;
            }
            uint _1767 = atomic_fetch_add_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[2], 1u, memory_order_relaxed);
            _2134 = _1767;
            break;
        } while(false);
        if (_2134 == 26u)
        {
            uint _2135;
            do
            {
                if (_1756)
                {
                    _2135 = 0u;
                    break;
                }
                _2135 = _212.rw_optical_flow_scd_temp_data[0];
                break;
            } while(false);
            uint _2136;
            do
            {
                if (_1756)
                {
                    _2136 = 0u;
                    break;
                }
                _2136 = _212.rw_optical_flow_scd_temp_data[1];
                break;
            } while(false);
            uint _2137;
            do
            {
                if (_1756)
                {
                    _2137 = 0u;
                    break;
                }
                _2137 = _212.rw_optical_flow_scd_temp_data[2];
                break;
            } while(false);
            float _1537 = float(min(_2135, min(_2136, _2137))) * 9.9999999747524270787835121154785e-07;
            uint _2138;
            do
            {
                if (_1756)
                {
                    _2138 = 0u;
                    break;
                }
                _2138 = _270.rw_optical_flow_scd_output_data[1];
                break;
            } while(false);
            uint _1539 = _2138 << uint(1);
            uint _2140;
            if (_1537 > 0.449999988079071044921875)
            {
                _2140 = _1539 | 1u;
            }
            else
            {
                _2140 = _1539;
            }
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1922 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[0], as_type<uint>(_1537), memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1951 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[1], _2140, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _1980 = atomic_exchange_explicit((device atomic_uint*)&_270.rw_optical_flow_scd_output_data[2], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2012 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[0], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2034 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[1], 0u, memory_order_relaxed);
                break;
            } while(false);
            do
            {
                if (_1756)
                {
                    break;
                }
                uint _2056 = atomic_exchange_explicit((device atomic_uint*)&_212.rw_optical_flow_scd_temp_data[2], 0u, memory_order_relaxed);
                break;
            } while(false);
        }
    }
    if (_1231 == 1)
    {
        rw_optical_flow_scd_previous_histogram.write(float4(_1388, 0.0, 0.0, 0.0), uint2(_1571));
        do
        {
            if (_1581)
            {
                break;
            }
            uint _2091 = atomic_exchange_explicit((device atomic_uint*)&_168.rw_optical_flow_scd_histogram_data[_1123], 0u, memory_order_relaxed);
            break;
        } while(false);
    }
}

