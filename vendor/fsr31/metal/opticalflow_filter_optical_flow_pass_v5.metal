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

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(16u, 4u, 1u);

kernel void main0(texture2d<int> r_optical_flow_previous [[texture(0)]], texture2d<int, access::write> rw_optical_flow [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _173 = int2(gl_GlobalInvocationID.xy);
    int _315;
    _315 = -1;
    spvUnsafeArray<int2, 9> _205;
    int _324;
    for (int _325 = 0; _315 < 2; _315++, _325 = _324)
    {
        _324 = _325;
        for (int _322 = -1; _322 < 2; )
        {
            _205[_324] = r_optical_flow_previous.read(uint2((_173 + int2(_315, _322))), 0).xy;
            _324++;
            _322++;
            continue;
        }
    }
    int _316;
    uint _317;
    _317 = 4294967295u;
    _316 = 0;
    uint _286;
    for (; _316 < 9; _317 = _286, _316++)
    {
        uint _319;
        _319 = 0u;
        for (int _318 = 0; _318 < 9; )
        {
            int2 _260 = _205[_316] - _205[_318];
            int _262 = _260.x;
            int _268 = _260.y;
            _319 = uint(_262 * _262) + (uint(_268 * _268) + _319);
            _318++;
            continue;
        }
        _286 = min(((_319 << uint(4)) | uint(_316)), _317);
    }
    rw_optical_flow.write(int4(_205[_317 & 15u], 0, 0), uint2(_173));
}

