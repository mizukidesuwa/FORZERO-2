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

template<typename T>
inline T spvQuadSwap(T value, uint dir)
{
    return quad_shuffle_xor(value, dir + 1);
}

template<>
inline bool spvQuadSwap(bool value, uint dir)
{
    return !!quad_shuffle_xor((ushort)value, dir + 1);
}

template<uint N>
inline vec<bool, N> spvQuadSwap(vec<bool, N> value, uint dir)
{
    return (vec<bool, N>)quad_shuffle_xor((vec<ushort, N>)value, dir + 1);
}

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(texture2d<uint> rw_optical_flow_input [[texture(0)]], texture2d<uint, access::write> rw_optical_flow_input_level_1 [[texture(1)]], texture2d<uint, access::write> rw_optical_flow_input_level_2 [[texture(2)]], texture2d<uint, access::write> rw_optical_flow_input_level_3 [[texture(3)]], texture2d<uint, access::write> rw_optical_flow_input_level_4 [[texture(4)]], texture2d<uint, access::write> rw_optical_flow_input_level_5 [[texture(5)]], texture2d<uint, access::write> rw_optical_flow_input_level_6 [[texture(6)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint _1535 = gl_LocalInvocationIndex % 64u;
    uint _1543 = insert_bits(extract_bits(_1535, uint(2), uint(3)), _1535, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
    uint _1549 = insert_bits(extract_bits(_1535, uint(3), uint(3)), extract_bits(_1535, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
    int2 _1732 = int2(gl_WorkGroupID.xy * uint2(64u));
    uint _1734 = _1543 * 2u;
    int _1735 = int(_1734);
    uint _1737 = _1549 * 2u;
    int _1738 = int(_1737);
    int2 _1740 = _1732 + int2(_1735, _1738);
    int2 _1744 = int2(gl_WorkGroupID.xy * uint2(32u));
    int _1746 = int(_1543);
    int _1748 = int(_1549);
    uint2 _1752 = uint2(_1740);
    float4 _2124 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1740)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1752 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2124.x), 0u, 0u, 0u), uint2((_1744 + int2(_1746, _1748))));
    int _1768 = int(_1734 + 32u);
    int2 _1773 = _1732 + int2(_1768, _1738);
    int _1780 = int(_1543 + 16u);
    uint2 _1786 = uint2(_1773);
    float4 _2298 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1773)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1786 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2298.x), 0u, 0u, 0u), uint2((_1744 + int2(_1780, _1748))));
    int _1805 = int(_1737 + 32u);
    int2 _1807 = _1732 + int2(_1735, _1805);
    int _1816 = int(_1549 + 16u);
    uint2 _1820 = uint2(_1807);
    float4 _2472 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1807)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1820 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2472.x), 0u, 0u, 0u), uint2((_1744 + int2(_1746, _1816))));
    int2 _1842 = _1732 + int2(_1768, _1805);
    uint2 _1856 = uint2(_1842);
    float4 _2646 = (((float4(float(rw_optical_flow_input.read(uint2(int2(float2(_1842)))).x), 0.0, 0.0, 0.0) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(0u, 1u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(1u, 0u)))))).x), 0.0, 0.0, 0.0)) + float4(float(rw_optical_flow_input.read(uint2(int2(float2(int2(_1856 + uint2(1u)))))).x), 0.0, 0.0, 0.0)) * 0.25;
    rw_optical_flow_input_level_1.write(uint4(uint(_2646.x), 0u, 0u, 0u), uint2((_1744 + int2(_1780, _1816))));
    float4 _2699 = spvQuadSwap(_2124, 0u);
    float4 _2701 = spvQuadSwap(_2124, 1u);
    float4 _2703 = spvQuadSwap(_2124, 2u);
    float4 _2718 = (((_2124 + _2699) + _2701) + _2703) * 0.25;
    float4 _2731 = spvQuadSwap(_2298, 0u);
    float4 _2733 = spvQuadSwap(_2298, 1u);
    float4 _2735 = spvQuadSwap(_2298, 2u);
    float4 _2750 = (((_2298 + _2731) + _2733) + _2735) * 0.25;
    float4 _2763 = spvQuadSwap(_2472, 0u);
    float4 _2765 = spvQuadSwap(_2472, 1u);
    float4 _2767 = spvQuadSwap(_2472, 2u);
    float4 _2782 = (((_2472 + _2763) + _2765) + _2767) * 0.25;
    float4 _2814 = (((_2646 + spvQuadSwap(_2646, 0u)) + spvQuadSwap(_2646, 1u)) + spvQuadSwap(_2646, 2u)) * 0.25;
    bool _1887 = (gl_LocalInvocationIndex % 4u) == 0u;
    if (_1887)
    {
        int2 _1892 = int2(gl_WorkGroupID.xy * uint2(16u));
        uint _1894 = _1543 / 2u;
        int _1895 = int(_1894);
        uint _1897 = _1549 / 2u;
        int _1898 = int(_1897);
        float _2822 = _2718.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2822), 0u, 0u, 0u), uint2((_1892 + int2(_1895, _1898))));
        spdIntermediateR[_1894][_1897] = _2822;
        spdIntermediateG[_1894][_1897] = _2718.y;
        spdIntermediateB[_1894][_1897] = _2718.z;
        spdIntermediateA[_1894][_1897] = _2718.w;
        uint _1918 = _1894 + 8u;
        int _1919 = int(_1918);
        float _2883 = _2750.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2883), 0u, 0u, 0u), uint2((_1892 + int2(_1919, _1898))));
        spdIntermediateR[_1918][_1897] = _2883;
        spdIntermediateG[_1918][_1897] = _2750.y;
        spdIntermediateB[_1918][_1897] = _2750.z;
        spdIntermediateA[_1918][_1897] = _2750.w;
        uint _1946 = _1897 + 8u;
        int _1947 = int(_1946);
        float _2944 = _2782.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_2944), 0u, 0u, 0u), uint2((_1892 + int2(_1895, _1947))));
        spdIntermediateR[_1894][_1946] = _2944;
        spdIntermediateG[_1894][_1946] = _2782.y;
        spdIntermediateB[_1894][_1946] = _2782.z;
        spdIntermediateA[_1894][_1946] = _2782.w;
        float _3005 = _2814.x;
        rw_optical_flow_input_level_2.write(uint4(uint(_3005), 0u, 0u, 0u), uint2((_1892 + int2(_1919, _1947))));
        spdIntermediateR[_1918][_1946] = _3005;
        spdIntermediateG[_1918][_1946] = _2814.y;
        spdIntermediateB[_1918][_1946] = _2814.z;
        spdIntermediateA[_1918][_1946] = _2814.w;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    float _3193 = spdIntermediateR[_1543][_1549];
    float _3197 = spdIntermediateG[_1543][_1549];
    float _3201 = spdIntermediateB[_1543][_1549];
    float4 _3206 = float4(_3193, _3197, _3201, spdIntermediateA[_1543][_1549]);
    float4 _3219 = spvQuadSwap(_3206, 0u);
    float4 _3221 = spvQuadSwap(_3206, 1u);
    float4 _3223 = spvQuadSwap(_3206, 2u);
    float4 _3238 = (((_3206 + _3219) + _3221) + _3223) * 0.25;
    if (_1887)
    {
        uint _3171 = _1549 / 2u;
        float _3246 = _3238.x;
        rw_optical_flow_input_level_3.write(uint4(uint(_3246), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(8u)) + int2(int(_1543 / 2u), int(_3171)))));
        uint _3183 = _1543 + (_3171 % 2u);
        spdIntermediateR[_3183][_1549] = _3246;
        spdIntermediateG[_3183][_1549] = _3238.y;
        spdIntermediateB[_3183][_1549] = _3238.z;
        spdIntermediateA[_3183][_1549] = _3238.w;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 64u)
    {
        uint _3320 = _1734 + (_1549 % 2u);
        float _3362 = spdIntermediateR[_3320][_1737];
        float _3366 = spdIntermediateG[_3320][_1737];
        float _3370 = spdIntermediateB[_3320][_1737];
        float4 _3375 = float4(_3362, _3366, _3370, spdIntermediateA[_3320][_1737]);
        float4 _3388 = spvQuadSwap(_3375, 0u);
        float4 _3390 = spvQuadSwap(_3375, 1u);
        float4 _3392 = spvQuadSwap(_3375, 2u);
        float4 _3407 = (((_3375 + _3388) + _3390) + _3392) * 0.25;
        if (_1887)
        {
            uint _3338 = _1549 / 2u;
            float _3415 = _3407.x;
            rw_optical_flow_input_level_4.write(uint4(uint(_3415), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(4u)) + int2(int(_1543 / 2u), int(_3338)))));
            uint _3350 = _1734 + _3338;
            spdIntermediateR[_3350][_1737] = _3415;
            spdIntermediateG[_3350][_1737] = _3407.y;
            spdIntermediateB[_3350][_1737] = _3407.z;
            spdIntermediateA[_3350][_1737] = _3407.w;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 16u)
    {
        uint _3488 = (_1543 * 4u) + _1549;
        uint _3490 = _1549 * 4u;
        float _3527 = spdIntermediateR[_3488][_3490];
        float _3531 = spdIntermediateG[_3488][_3490];
        float _3535 = spdIntermediateB[_3488][_3490];
        float4 _3540 = float4(_3527, _3531, _3535, spdIntermediateA[_3488][_3490]);
        float4 _3553 = spvQuadSwap(_3540, 0u);
        float4 _3555 = spvQuadSwap(_3540, 1u);
        float4 _3557 = spvQuadSwap(_3540, 2u);
        float4 _3572 = (((_3540 + _3553) + _3555) + _3557) * 0.25;
        if (_1887)
        {
            uint _3503 = _1543 / 2u;
            float _3580 = _3572.x;
            rw_optical_flow_input_level_5.write(uint4(uint(_3580), 0u, 0u, 0u), uint2((int2(gl_WorkGroupID.xy * uint2(2u)) + int2(int(_3503), int(_1549 / 2u)))));
            uint _3517 = _3503 + _1549;
            spdIntermediateR[_3517][0u] = _3580;
            spdIntermediateG[_3517][0u] = _3572.y;
            spdIntermediateB[_3517][0u] = _3572.z;
            spdIntermediateA[_3517][0u] = _3572.w;
        }
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
    if (gl_LocalInvocationIndex < 4u)
    {
        float4 _3681 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
        float4 _3694 = spvQuadSwap(_3681, 0u);
        float4 _3696 = spvQuadSwap(_3681, 1u);
        float4 _3698 = spvQuadSwap(_3681, 2u);
        if (_1887)
        {
            rw_optical_flow_input_level_6.write(uint4(uint(((((_3681 + _3694) + _3696) + _3698) * 0.25).x), 0u, 0u, 0u), uint2(int2(gl_WorkGroupID.xy)));
        }
    }
}

