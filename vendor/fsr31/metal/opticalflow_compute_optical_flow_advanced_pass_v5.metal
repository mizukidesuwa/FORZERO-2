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

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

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
    uint rw_optical_flow_scd_output_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(64u, 1u, 1u);
constant int2 _3415 = {};

kernel void main0(const device rw_optical_flow_scd_output& _445 [[buffer(3)]], constant cbOF_t& cbOF [[buffer(4)]], texture2d<uint> r_optical_flow_input [[texture(0)]], texture2d<uint> r_optical_flow_previous_input [[texture(1)]], texture2d<int, access::read_write> rw_optical_flow [[texture(2)]], uint gl_SubgroupSize [[thread_execution_width]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup spvUnsafeArray<uint, 2> sWaveSad;
    threadgroup spvUnsafeArray<spvUnsafeArray<spvUnsafeArray<uint, 5>, 16>, 4> sadMapBuffer;
    threadgroup spvUnsafeArray<uint, 2> sWaveMin;
    threadgroup spvUnsafeArray<spvUnsafeArray<uint, 144>, 1> searchBuffer;
    threadgroup spvUnsafeArray<spvUnsafeArray<uint, 2>, 8> pixels;
    int2 _1260 = int2(gl_WorkGroupID.xy);
    int _1263 = int(gl_LocalInvocationIndex);
    do
    {
        int _1493 = int(gl_LocalInvocationIndex & 3u);
        int _1497 = int((gl_LocalInvocationIndex >> 2u) & 15u);
        int _1507 = int(((gl_LocalInvocationIndex >> 1u) & 1u) | (((gl_LocalInvocationIndex >> 5u) & 1u) << 1u));
        int2 _1510 = _1260 << int2(uint2(4u));
        int2 _1513 = _1510 + (int2(_1493, _1497) * int2(4, 1));
        bool _3389;
        do
        {
            if (cbOF.iFrameIndex <= 5u)
            {
                _3389 = true;
                break;
            }
            else
            {
                uint _3388;
                do
                {
                    if (any(bool2(false)))
                    {
                        _3388 = 0u;
                        break;
                    }
                    _3388 = _445.rw_optical_flow_scd_output_data[1];
                    break;
                } while(false);
                _3389 = (_3388 & 15u) != 0u;
                break;
            }
            break; // unreachable workaround
        } while(false);
        if (_3389)
        {
            bool _1348 = (_1497 & 7) == 0;
            bool _1355;
            if (_1348)
            {
                _1355 = (_1493 & 1) == 0;
            }
            else
            {
                _1355 = _1348;
            }
            if (_1355)
            {
                rw_optical_flow.write(int4(0), uint2((_1513 >> int2(uint2(3u)))));
            }
            break;
        }
        uint _1363 = cbOF.uOpticalFlowPyramidLevelCount - 1u;
        int _1650 = cbOF.iInputLumaResolution.x >> int(cbOF.uOpticalFlowPyramidLevel);
        int _1656 = _1650 - 4;
        int _1658 = _1513.x;
        int _1662 = (cbOF.iInputLumaResolution.y >> int(cbOF.uOpticalFlowPyramidLevel)) - 1;
        int2 _1667 = int2(max(0, min(_1656, _1658)), max(0, min(_1662, _1513.y)));
        int2 _1672 = _1667 + int2(1, 0);
        int2 _1675 = _1667 + int2(2, 0);
        int2 _1678 = _1667 + int2(3, 0);
        uint _1762 = ((r_optical_flow_input.read(uint2(_1667), 0).x | (r_optical_flow_input.read(uint2(_1672), 0).x << uint(8))) | (r_optical_flow_input.read(uint2(_1675), 0).x << uint(16))) | (r_optical_flow_input.read(uint2(_1678), 0).x << uint(24));
        bool _1764 = _1658 < 0;
        uint _3394;
        if (_1764)
        {
            uint _1767 = _1762 & 255u;
            uint _3392;
            if (_1658 <= (-1))
            {
                _3392 = (_1762 << uint(8)) | _1767;
            }
            else
            {
                _3392 = _1762;
            }
            uint _3393;
            if (_1658 <= (-2))
            {
                _3393 = (_3392 << uint(8)) | _1767;
            }
            else
            {
                _3393 = _3392;
            }
            uint _3395;
            if (_1658 <= (-3))
            {
                _3395 = (_3393 << uint(8)) | _1767;
            }
            else
            {
                _3395 = _3393;
            }
            _3394 = _3395;
        }
        else
        {
            uint _3396;
            if (_1658 > _1656)
            {
                uint _1799 = _1762 & 4278190080u;
                uint _3390;
                if (_1658 >= (_1650 - 3))
                {
                    _3390 = (_1762 >> uint(8)) | _1799;
                }
                else
                {
                    _3390 = _1762;
                }
                uint _3391;
                if (_1658 >= (_1650 - 2))
                {
                    _3391 = (_3390 >> uint(8)) | _1799;
                }
                else
                {
                    _3391 = _3390;
                }
                uint _3397;
                if (_1658 >= (_1650 - 1))
                {
                    _3397 = (_3391 >> uint(8)) | _1799;
                }
                else
                {
                    _3397 = _3391;
                }
                _3396 = _3397;
            }
            else
            {
                _3396 = _1762;
            }
            _3394 = _3396;
        }
        uint _1975 = ((r_optical_flow_previous_input.read(uint2(_1667), 0).x | (r_optical_flow_previous_input.read(uint2(_1672), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2(_1675), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2(_1678), 0).x << uint(24));
        uint _3402;
        if (_1764)
        {
            uint _1980 = _1975 & 255u;
            uint _3400;
            if (_1658 <= (-1))
            {
                _3400 = (_1975 << uint(8)) | _1980;
            }
            else
            {
                _3400 = _1975;
            }
            uint _3401;
            if (_1658 <= (-2))
            {
                _3401 = (_3400 << uint(8)) | _1980;
            }
            else
            {
                _3401 = _3400;
            }
            uint _3403;
            if (_1658 <= (-3))
            {
                _3403 = (_3401 << uint(8)) | _1980;
            }
            else
            {
                _3403 = _3401;
            }
            _3402 = _3403;
        }
        else
        {
            uint _3404;
            if (_1658 > _1656)
            {
                uint _2012 = _1975 & 4278190080u;
                uint _3398;
                if (_1658 >= (_1650 - 3))
                {
                    _3398 = (_1975 >> uint(8)) | _2012;
                }
                else
                {
                    _3398 = _1975;
                }
                uint _3399;
                if (_1658 >= (_1650 - 2))
                {
                    _3399 = (_3398 >> uint(8)) | _2012;
                }
                else
                {
                    _3399 = _3398;
                }
                uint _3405;
                if (_1658 >= (_1650 - 1))
                {
                    _3405 = (_3399 >> uint(8)) | _2012;
                }
                else
                {
                    _3405 = _3399;
                }
                _3404 = _3405;
            }
            else
            {
                _3404 = _1975;
            }
            _3402 = _3404;
        }
        uint _2050 = _3394 & 255u;
        uint _2054 = _3402 & 255u;
        uint _2059 = _3394 >> uint(8);
        uint _2063 = _3402 >> uint(8);
        uint _2070 = _3394 >> uint(16);
        uint _2074 = _3402 >> uint(16);
        uint _2081 = _3394 >> uint(24);
        uint _2085 = _3402 >> uint(24);
        uint _2091 = uint(((abs(int(_2050) - int(_2054)) + abs(int(_2059 & 255u) - int(_2063 & 255u))) + abs(int(_2070 & 255u) - int(_2074 & 255u))) + abs(int(_2081 & 255u) - int(_2085 & 255u)));
        int2 _1374 = _1260 << int2(uint2(1u));
        int2 _3302;
        _3302.y = 0;
        int2 _3425;
        _3425 = _3302;
        int2 _3387;
        int2 _3426;
        for (; _3425.y < 2; _3387 = _3426, _3387.y = _3426.y + 1, _3425 = _3387)
        {
            int2 _3305 = _3425;
            _3305.x = 0;
            _3426 = _3305;
            int2 _3384;
            int _1389;
            for (;;)
            {
                _1389 = _3426.x;
                if (_1389 < 2)
                {
                    int2 _1394 = _1374 + _3426;
                    spvImageFence(rw_optical_flow);
                    int2 _3582 = select(rw_optical_flow.read(uint2(_1394)).xy, int2(0), bool2(cbOF.uOpticalFlowPyramidLevel == _1363));
                    int _1402 = _3426.y;
                    int _1406 = (_1402 * 2) + _1389;
                    if (_1507 == _1406)
                    {
                        pixels[_1497 & 7][_1493 & 1] = _3394;
                    }
                    int2 _1424 = (_1510 + (_3426 * int2(8))) + _3582;
                    int _2109 = _1424.x - 8;
                    int _2112 = _1424.y - 8;
                    for (int _3431 = _1263; _3431 < 144; _3431 += 64)
                    {
                        int _2126 = _2109 + (spvSMod(_3431, 6) * 4);
                        int2 _2187 = int2(max(0, min(_1656, _2126)), max(0, min(_1662, (_2112 + (_3431 / 6)))));
                        uint _2282 = ((r_optical_flow_previous_input.read(uint2(_2187), 0).x | (r_optical_flow_previous_input.read(uint2((_2187 + int2(1, 0))), 0).x << uint(8))) | (r_optical_flow_previous_input.read(uint2((_2187 + int2(2, 0))), 0).x << uint(16))) | (r_optical_flow_previous_input.read(uint2((_2187 + int2(3, 0))), 0).x << uint(24));
                        uint _3524;
                        if (_2126 < 0)
                        {
                            uint _2287 = _2282 & 255u;
                            uint _3522;
                            if (_2126 <= (-1))
                            {
                                _3522 = (_2282 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3522 = _2282;
                            }
                            uint _3523;
                            if (_2126 <= (-2))
                            {
                                _3523 = (_3522 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3523 = _3522;
                            }
                            uint _3525;
                            if (_2126 <= (-3))
                            {
                                _3525 = (_3523 << uint(8)) | _2287;
                            }
                            else
                            {
                                _3525 = _3523;
                            }
                            _3524 = _3525;
                        }
                        else
                        {
                            uint _3526;
                            if (_2126 > _1656)
                            {
                                uint _2319 = _2282 & 4278190080u;
                                uint _3520;
                                if (_2126 >= (_1650 - 3))
                                {
                                    _3520 = (_2282 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3520 = _2282;
                                }
                                uint _3521;
                                if (_2126 >= (_1650 - 2))
                                {
                                    _3521 = (_3520 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3521 = _3520;
                                }
                                uint _3527;
                                if (_2126 >= (_1650 - 1))
                                {
                                    _3527 = (_3521 >> uint(8)) | _2319;
                                }
                                else
                                {
                                    _3527 = _3521;
                                }
                                _3526 = _3527;
                            }
                            else
                            {
                                _3526 = _2282;
                            }
                            _3524 = _3526;
                        }
                        searchBuffer[0][_3431] = _3524;
                    }
                    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                    uint4 _3433;
                    _3433 = uint4(0u);
                    for (int _3432 = 0; _3432 < 8; )
                    {
                        int _2382 = ((_1497 + _3432) * 6) + _1493;
                        int _2389 = _2382 + 1;
                        int _2396 = _2382 + 2;
                        int _2483 = int(pixels[_3432][0] & 255u);
                        uint _2487 = searchBuffer[0][_2382] >> uint(8);
                        int _2493 = int((pixels[_3432][0] >> uint(8)) & 255u);
                        int _2504 = int((pixels[_3432][0] >> uint(16)) & 255u);
                        int _2515 = int((pixels[_3432][0] >> uint(24)) & 255u);
                        uint _2442 = searchBuffer[0][_2389] & 255u;
                        uint _2444 = _2487 | (_2442 << uint(24));
                        uint _2446 = searchBuffer[0][_2389] >> uint(8);
                        uint _2533 = _2444 >> uint(8);
                        uint _2454 = _2446 & 255u;
                        uint _2456 = _2533 | (_2454 << uint(24));
                        uint _2579 = _2456 >> uint(8);
                        uint _2468 = _2579 | (((_2446 >> uint(8)) & 255u) << uint(24));
                        uint4 _2406 = _3433 + uint4(uint(((abs(int(searchBuffer[0][_2382] & 255u) - _2483) + abs(int(_2487 & 255u) - _2493)) + abs(int((searchBuffer[0][_2382] >> uint(16)) & 255u) - _2504)) + abs(int((searchBuffer[0][_2382] >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2444 & 255u) - _2483) + abs(int(_2533 & 255u) - _2493)) + abs(int((_2444 >> uint(16)) & 255u) - _2504)) + abs(int((_2444 >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2456 & 255u) - _2483) + abs(int(_2579 & 255u) - _2493)) + abs(int((_2456 >> uint(16)) & 255u) - _2504)) + abs(int((_2456 >> uint(24)) & 255u) - _2515)), uint(((abs(int(_2468 & 255u) - _2483) + abs(int((_2468 >> uint(8)) & 255u) - _2493)) + abs(int((_2468 >> uint(16)) & 255u) - _2504)) + abs(int((_2468 >> uint(24)) & 255u) - _2515)));
                        int _2717 = int(pixels[_3432][1] & 255u);
                        int _2727 = int((pixels[_3432][1] >> uint(8)) & 255u);
                        int _2738 = int((pixels[_3432][1] >> uint(16)) & 255u);
                        int _2749 = int((pixels[_3432][1] >> uint(24)) & 255u);
                        uint _2678 = _2446 | ((searchBuffer[0][_2396] & 255u) << uint(24));
                        uint _2680 = searchBuffer[0][_2396] >> uint(8);
                        uint _2767 = _2678 >> uint(8);
                        uint _2690 = _2767 | ((_2680 & 255u) << uint(24));
                        uint _2813 = _2690 >> uint(8);
                        uint _2702 = _2813 | (((_2680 >> uint(8)) & 255u) << uint(24));
                        uint4 _2414 = _2406 + uint4(uint(((abs(int(_2442) - _2717) + abs(int(_2454) - _2727)) + abs(int((searchBuffer[0][_2389] >> uint(16)) & 255u) - _2738)) + abs(int((searchBuffer[0][_2389] >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2678 & 255u) - _2717) + abs(int(_2767 & 255u) - _2727)) + abs(int((_2678 >> uint(16)) & 255u) - _2738)) + abs(int((_2678 >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2690 & 255u) - _2717) + abs(int(_2813 & 255u) - _2727)) + abs(int((_2690 >> uint(16)) & 255u) - _2738)) + abs(int((_2690 >> uint(24)) & 255u) - _2749)), uint(((abs(int(_2702 & 255u) - _2717) + abs(int((_2702 >> uint(8)) & 255u) - _2727)) + abs(int((_2702 >> uint(16)) & 255u) - _2738)) + abs(int((_2702 >> uint(24)) & 255u) - _2749)));
                        _3433 = _2414;
                        _3432++;
                        continue;
                    }
                    int _2906 = _1493 * 4;
                    int2 _2971 = int2(_2906, _1497) - int2(8);
                    int2 _2997 = _2971 >> int2(31);
                    uint2 _3003 = uint2((_2971 + _2997) ^ _2997);
                    uint _2983 = uint(_1497 << 4);
                    sadMapBuffer[0][_1497][_1493] = (_3433.x << uint(16)) | ((((_3003.y << uint(12)) | (_3003.x << uint(8))) | _2983) | uint(_2906));
                    int _2924 = _2906 + 1;
                    int2 _3011 = int2(_2924, _1497) - int2(8);
                    int2 _3037 = _3011 >> int2(31);
                    uint2 _3043 = uint2((_3011 + _3037) ^ _3037);
                    sadMapBuffer[1][_1497][_1493] = (_3433.y << uint(16)) | ((((_3043.y << uint(12)) | (_3043.x << uint(8))) | _2983) | uint(_2924));
                    int _2941 = _2906 + 2;
                    int2 _3051 = int2(_2941, _1497) - int2(8);
                    int2 _3077 = _3051 >> int2(31);
                    uint2 _3083 = uint2((_3051 + _3077) ^ _3077);
                    sadMapBuffer[2][_1497][_1493] = (_3433.z << uint(16)) | ((((_3083.y << uint(12)) | (_3083.x << uint(8))) | _2983) | uint(_2941));
                    int _2958 = _2906 + 3;
                    int2 _3091 = int2(_2958, _1497) - int2(8);
                    int2 _3117 = _3091 >> int2(31);
                    uint2 _3123 = uint2((_3091 + _3117) ^ _3117);
                    sadMapBuffer[3][_1497][_1493] = (_3433.w << uint(16)) | ((((_3123.y << uint(12)) | (_3123.x << uint(8))) | _2983) | uint(_2958));
                    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                    uint _3149 = sadMapBuffer[0][_1497][_1493];
                    uint _3151 = sadMapBuffer[1][_1497][_1493];
                    uint _3162 = sadMapBuffer[2][_1497][_1493];
                    uint _3164 = sadMapBuffer[3][_1497][_1493];
                    uint _3208 = simd_min(min(min(_3149, _3151), min(_3162, _3164)));
                    bool _3172 = gl_SubgroupSize == 32u;
                    uint _3435;
                    if (_3172)
                    {
                        int _3175 = _1263 >> int(5u);
                        bool _3216 = simd_is_first();
                        if (_3216)
                        {
                            sWaveMin[_3175] = _3208;
                        }
                        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                        _3435 = min(_3208, sWaveMin[_3175 ^ 1]);
                    }
                    else
                    {
                        _3435 = _3208;
                    }
                    uint _3227 = _3435 & 15u;
                    uint _3231 = _3435 >> uint(4);
                    uint _3271 = simd_sum((_1507 != _1406) ? 0u : _2091);
                    uint _3446;
                    if (_3172)
                    {
                        int _3253 = _1263 >> int(5u);
                        bool _3279 = simd_is_first();
                        if (_3279)
                        {
                            sWaveSad[_3253] = _3271;
                        }
                        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
                        _3446 = _3271 + sWaveSad[_3253 ^ 1];
                    }
                    else
                    {
                        _3446 = _3271;
                    }
                    bool _1451 = cbOF.uOpticalFlowPyramidLevel == 0u;
                    bool _1458;
                    if (_1451)
                    {
                        _1458 = _3446 <= (_3435 >> 16u);
                    }
                    else
                    {
                        _1458 = _1451;
                    }
                    rw_optical_flow.write(int4(select(_3582 + int2(int(_3227) - 8, int(_3231 & 15u) - 8), int2(0), bool2(_1458)), 0, 0), uint2(_1394));
                    _3384 = _3426;
                    _3384.x = _1389 + 1;
                    _3426 = _3384;
                    continue;
                }
                else
                {
                    break;
                }
            }
        }
        break;
    } while(false);
}

