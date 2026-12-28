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

struct rw_optical_flow_scd_output
{
    uint rw_optical_flow_scd_output_data[3];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(4u);

kernel void main0(const device rw_optical_flow_scd_output& _283 [[buffer(4)]], constant cbOF_t& cbOF [[buffer(5)]], texture2d<uint> r_optical_flow_input [[texture(0)]], texture2d<uint> r_optical_flow_previous_input [[texture(1)]], texture2d<int> r_optical_flow [[texture(2)]], texture2d<int, access::write> rw_optical_flow_next_level [[texture(3)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]], uint3 gl_LocalInvocationID [[thread_position_in_threadgroup]])
{
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<int2, 4>, 4>, 4> nearestVectors;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 4>, 4>, 4> localRegion;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 4>, 4>, 4> sads;
    int3 _704 = int3(gl_GlobalInvocationID);
    int3 _707 = int3(gl_LocalInvocationID);
    do
    {
        bool _1499;
        do
        {
            if (cbOF.iFrameIndex <= 5u)
            {
                _1499 = true;
                break;
            }
            else
            {
                uint _1498;
                do
                {
                    if (any(bool2(false)))
                    {
                        _1498 = 0u;
                        break;
                    }
                    _1498 = _283.rw_optical_flow_scd_output_data[1];
                    break;
                } while(false);
                _1499 = (_1498 & 15u) != 0u;
                break;
            }
            break; // unreachable workaround
        } while(false);
        if (_1499)
        {
            rw_optical_flow_next_level.write(int4(0), uint2(_704.xy));
            break;
        }
        int _765 = _707.z;
        int _769 = _704.x;
        int _777 = _704.y;
        int2 _982 = r_optical_flow.read(uint2(int2((_769 / 2) + ((spvSMod(_765, 2) - 1) + spvSMod(_769, 2)), (_777 / 2) + (((_765 / 2) - 1) + spvSMod(_777, 2)))), 0).xy;
        int _796 = _707.y;
        int _798 = _707.x;
        nearestVectors[_765][_796][_798] = _982 * int2(2);
        for (int _1500 = _765; _1500 < 4; _1500 += 4)
        {
            int _813 = _769 * 4;
            int _1013 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
            int _1019 = _1013 - 4;
            int2 _1030 = int2(max(0, min(_1019, _813)), max(0, min(((cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1), ((_777 * 4) + _1500))));
            uint _1125 = ((r_optical_flow_input.read(uint2(_1030), 0).x | (r_optical_flow_input.read(uint2((_1030 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_input.read(uint2((_1030 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_input.read(uint2((_1030 + int2(3, 0))), 0).x << uint(24));
            uint _1535;
            if (_813 < 0)
            {
                uint _1130 = _1125 & 255u;
                uint _1533;
                if (_813 <= (-1))
                {
                    _1533 = (_1125 << uint(8)) | _1130;
                }
                else
                {
                    _1533 = _1125;
                }
                uint _1534;
                if (_813 <= (-2))
                {
                    _1534 = (_1533 << uint(8)) | _1130;
                }
                else
                {
                    _1534 = _1533;
                }
                uint _1536;
                if (_813 <= (-3))
                {
                    _1536 = (_1534 << uint(8)) | _1130;
                }
                else
                {
                    _1536 = _1534;
                }
                _1535 = _1536;
            }
            else
            {
                uint _1537;
                if (_813 > _1019)
                {
                    uint _1162 = _1125 & 4278190080u;
                    uint _1531;
                    if (_813 >= (_1013 - 3))
                    {
                        _1531 = (_1125 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1531 = _1125;
                    }
                    uint _1532;
                    if (_813 >= (_1013 - 2))
                    {
                        _1532 = (_1531 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1532 = _1531;
                    }
                    uint _1538;
                    if (_813 >= (_1013 - 1))
                    {
                        _1538 = (_1532 >> uint(8)) | _1162;
                    }
                    else
                    {
                        _1538 = _1532;
                    }
                    _1537 = _1538;
                }
                else
                {
                    _1537 = _1125;
                }
                _1535 = _1537;
            }
            localRegion[_1500][_796][_798] = _1535;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        uint _1502;
        _1502 = 0u;
        uint _864;
        for (int _1501 = 0; _1501 < 4; _1502 = _864, _1501++)
        {
            int2 _851 = int2(_769 * 4, (_777 * 4) + _1501) + _982;
            int _1226 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
            int _1232 = _1226 - 4;
            int _1234 = _851.x;
            int2 _1243 = int2(max(0, min(_1232, _1234)), max(0, min(((cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1), _851.y)));
            uint _1338 = ((r_optical_flow_previous_input.read(uint2(_1243), 0).x | (r_optical_flow_previous_input.read(uint2((_1243 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2((_1243 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2((_1243 + int2(3, 0))), 0).x << uint(24));
            uint _1511;
            if (_1234 < 0)
            {
                uint _1343 = _1338 & 255u;
                uint _1509;
                if (_1234 <= (-1))
                {
                    _1509 = (_1338 << uint(8)) | _1343;
                }
                else
                {
                    _1509 = _1338;
                }
                uint _1510;
                if (_1234 <= (-2))
                {
                    _1510 = (_1509 << uint(8)) | _1343;
                }
                else
                {
                    _1510 = _1509;
                }
                uint _1512;
                if (_1234 <= (-3))
                {
                    _1512 = (_1510 << uint(8)) | _1343;
                }
                else
                {
                    _1512 = _1510;
                }
                _1511 = _1512;
            }
            else
            {
                uint _1513;
                if (_1234 > _1232)
                {
                    uint _1375 = _1338 & 4278190080u;
                    uint _1507;
                    if (_1234 >= (_1226 - 3))
                    {
                        _1507 = (_1338 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1507 = _1338;
                    }
                    uint _1508;
                    if (_1234 >= (_1226 - 2))
                    {
                        _1508 = (_1507 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1508 = _1507;
                    }
                    uint _1514;
                    if (_1234 >= (_1226 - 1))
                    {
                        _1514 = (_1508 >> uint(8)) | _1375;
                    }
                    else
                    {
                        _1514 = _1508;
                    }
                    _1513 = _1514;
                }
                else
                {
                    _1513 = _1338;
                }
                _1511 = _1513;
            }
            _864 = _1502 + uint(((abs(int(localRegion[_1501][_796][_798] & 255u) - int(_1511 & 255u)) + abs(int((localRegion[_1501][_796][_798] >> uint(8)) & 255u) - int((_1511 >> uint(8)) & 255u))) + abs(int((localRegion[_1501][_796][_798] >> uint(16)) & 255u) - int((_1511 >> uint(16)) & 255u))) + abs(int((localRegion[_1501][_796][_798] >> uint(24)) & 255u) - int((_1511 >> uint(24)) & 255u)));
        }
        sads[_765][_796][_798] = _1502;
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (_765 == 0)
        {
            uint _1504;
            _1504 = 0u;
            uint _1548;
            uint _1549;
            int _1503 = 0;
            uint _1505 = 4294967295u;
            for (; _1503 < 4; _1505 = _1549, _1504 = _1548, _1503++)
            {
                if (sads[_1503][_796][_798] < _1505)
                {
                    _1549 = sads[_1503][_796][_798];
                    _1548 = uint(_1503);
                }
                else
                {
                    _1549 = _1505;
                    _1548 = _1504;
                }
            }
            rw_optical_flow_next_level.write(int4(nearestVectors[_1504][_796][_798], 0, 0), uint2(_704.xy));
        }
        break;
    } while(false);
}

