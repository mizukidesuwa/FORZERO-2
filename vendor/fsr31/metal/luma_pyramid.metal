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

template <typename ImageT>
void spvImageFence(ImageT img) { img.fence(); }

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

struct cbSPD_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
    uint2 renderSize;
};

struct rw_spd_global_atomic
{
    uint spdCounterValue;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(volatile device rw_spd_global_atomic& _557 [[buffer(2)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(11)]], constant cbSPD_t& cbSPD [[buffer(12)]], texture2d<float> r_current_luma [[texture(0)]], texture2d<float> r_farthest_depth [[texture(1)]], texture2d<float, access::read_write> rw_frame_info [[texture(3)]], texture2d<float, access::read_write> rw_spd_mip5 [[texture(9)]], texture2d<float, access::write> rw_farthest_depth_mip1 [[texture(10)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _1930 = gl_WorkGroupID.xy + cbSPD.workGroupOffset;
    do
    {
        uint _2171;
        int _2172;
        uint _2174;
        int _2175;
        int2 _2176;
        int2 _2186;
        uint _2948;
        uint _1972 = gl_LocalInvocationIndex % 64u;
        uint _1980 = insert_bits(extract_bits(_1972, uint(2), uint(3)), _1972, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _1986 = insert_bits(extract_bits(_1972, uint(3), uint(3)), extract_bits(_1972, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2169 = int2(_1930 * uint2(64u));
            _2171 = _1980 * 2u;
            _2172 = int(_2171);
            _2174 = _1986 * 2u;
            _2175 = int(_2174);
            _2176 = int2(_2172, _2175);
            int2 _2177 = _2169 + _2176;
            int2 _2181 = int2(_1930 * uint2(32u));
            int _2183 = int(_1980);
            int _2185 = int(_1986);
            _2186 = int2(_2183, _2185);
            int2 _2187 = _2181 + _2186;
            uint2 _2189 = uint2(_2177);
            int2 _2503 = int2(float2(_2177));
            int _2540 = cbFSR3Upscaler.iRenderSize.x - 1;
            int _2548 = cbFSR3Upscaler.iRenderSize.y - 1;
            int2 _11808 = int2(max(0, min(_2503.x, _2540)), max(0, min(_2503.y, _2548)));
            float4 _2579 = r_current_luma.read(uint2(_11808), 0);
            float _2580 = _2579.x;
            float4 _11033 = float4(0.0);
            _11033.x = fast::max(6.099999882280826568603515625e-05, log(_2580));
            _11033.y = _2580;
            _11033.z = r_farthest_depth.read(uint2(_11808), 0).x;
            int2 _2607 = int2(float2(int2(_2189 + uint2(0u, 1u))));
            int2 _11809 = int2(max(0, min(_2607.x, _2540)), max(0, min(_2607.y, _2548)));
            float4 _2683 = r_current_luma.read(uint2(_11809), 0);
            float _2684 = _2683.x;
            float4 _11047 = float4(0.0);
            _11047.x = fast::max(6.099999882280826568603515625e-05, log(_2684));
            _11047.y = _2684;
            _11047.z = r_farthest_depth.read(uint2(_11809), 0).x;
            int2 _2711 = int2(float2(int2(_2189 + uint2(1u, 0u))));
            int2 _11810 = int2(max(0, min(_2711.x, _2540)), max(0, min(_2711.y, _2548)));
            float4 _2787 = r_current_luma.read(uint2(_11810), 0);
            float _2788 = _2787.x;
            float4 _11061 = float4(0.0);
            _11061.x = fast::max(6.099999882280826568603515625e-05, log(_2788));
            _11061.y = _2788;
            _11061.z = r_farthest_depth.read(uint2(_11810), 0).x;
            int2 _2815 = int2(float2(int2(_2189 + uint2(1u))));
            int2 _11811 = int2(max(0, min(_2815.x, _2540)), max(0, min(_2815.y, _2548)));
            float4 _2891 = r_current_luma.read(uint2(_11811), 0);
            float _2892 = _2891.x;
            float4 _11075 = float4(0.0);
            _11075.x = fast::max(6.099999882280826568603515625e-05, log(_2892));
            _11075.y = _2892;
            _11075.z = r_farthest_depth.read(uint2(_11811), 0).x;
            float4 _2913 = (((_11033 + _11047) + _11061) + _11075) * 0.25;
            rw_farthest_depth_mip1.write(float4(_2913.z, 0.0, 0.0, 0.0), uint2(_2187));
            _2948 = cbSPD.mips - 1u;
            bool _2949 = 0u == _2948;
            if (_2949)
            {
                if (all(_2187 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _3062 = rw_frame_info.read(uint2(int2(0)));
                    float _2959 = _3062.y;
                    float _2961 = _2913.x;
                    float _11502;
                    if (_2959 < 10000.0)
                    {
                        _11502 = fast::max(0.0, _2959 + ((_2961 - _2959) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11502 = _2961;
                    }
                    _3062.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11502) * 8.0));
                    _3062.y = _11502;
                    _3062.z = _2913.y;
                    rw_frame_info.write(_3062, uint2(int2(0)));
                }
            }
            int _2205 = int(_2171 + 32u);
            int2 _2210 = _2169 + int2(_2205, _2175);
            int _2217 = int(_1980 + 16u);
            int2 _2221 = _2181 + int2(_2217, _2185);
            uint2 _2223 = uint2(_2210);
            int2 _3172 = int2(float2(_2210));
            int2 _11815 = int2(max(0, min(_3172.x, _2540)), max(0, min(_3172.y, _2548)));
            float4 _3248 = r_current_luma.read(uint2(_11815), 0);
            float _3249 = _3248.x;
            float4 _11099 = float4(0.0);
            _11099.x = fast::max(6.099999882280826568603515625e-05, log(_3249));
            _11099.y = _3249;
            _11099.z = r_farthest_depth.read(uint2(_11815), 0).x;
            int2 _3276 = int2(float2(int2(_2223 + uint2(0u, 1u))));
            int2 _11816 = int2(max(0, min(_3276.x, _2540)), max(0, min(_3276.y, _2548)));
            float4 _3352 = r_current_luma.read(uint2(_11816), 0);
            float _3353 = _3352.x;
            float4 _11113 = float4(0.0);
            _11113.x = fast::max(6.099999882280826568603515625e-05, log(_3353));
            _11113.y = _3353;
            _11113.z = r_farthest_depth.read(uint2(_11816), 0).x;
            int2 _3380 = int2(float2(int2(_2223 + uint2(1u, 0u))));
            int2 _11817 = int2(max(0, min(_3380.x, _2540)), max(0, min(_3380.y, _2548)));
            float4 _3456 = r_current_luma.read(uint2(_11817), 0);
            float _3457 = _3456.x;
            float4 _11127 = float4(0.0);
            _11127.x = fast::max(6.099999882280826568603515625e-05, log(_3457));
            _11127.y = _3457;
            _11127.z = r_farthest_depth.read(uint2(_11817), 0).x;
            int2 _3484 = int2(float2(int2(_2223 + uint2(1u))));
            int2 _11818 = int2(max(0, min(_3484.x, _2540)), max(0, min(_3484.y, _2548)));
            float4 _3560 = r_current_luma.read(uint2(_11818), 0);
            float _3561 = _3560.x;
            float4 _11141 = float4(0.0);
            _11141.x = fast::max(6.099999882280826568603515625e-05, log(_3561));
            _11141.y = _3561;
            _11141.z = r_farthest_depth.read(uint2(_11818), 0).x;
            float4 _3582 = (((_11099 + _11113) + _11127) + _11141) * 0.25;
            rw_farthest_depth_mip1.write(float4(_3582.z, 0.0, 0.0, 0.0), uint2(_2221));
            if (_2949)
            {
                if (all(_2221 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _3731 = rw_frame_info.read(uint2(int2(0)));
                    float _3628 = _3731.y;
                    float _3630 = _3582.x;
                    float _11504;
                    if (_3628 < 10000.0)
                    {
                        _11504 = fast::max(0.0, _3628 + ((_3630 - _3628) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11504 = _3630;
                    }
                    _3731.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11504) * 8.0));
                    _3731.y = _11504;
                    _3731.z = _3582.y;
                    rw_frame_info.write(_3731, uint2(int2(0)));
                }
            }
            int _2242 = int(_2174 + 32u);
            int2 _2244 = _2169 + int2(_2172, _2242);
            int _2253 = int(_1986 + 16u);
            int2 _2255 = _2181 + int2(_2183, _2253);
            uint2 _2257 = uint2(_2244);
            int2 _3841 = int2(float2(_2244));
            int2 _11819 = int2(max(0, min(_3841.x, _2540)), max(0, min(_3841.y, _2548)));
            float4 _3917 = r_current_luma.read(uint2(_11819), 0);
            float _3918 = _3917.x;
            float4 _11165 = float4(0.0);
            _11165.x = fast::max(6.099999882280826568603515625e-05, log(_3918));
            _11165.y = _3918;
            _11165.z = r_farthest_depth.read(uint2(_11819), 0).x;
            int2 _3945 = int2(float2(int2(_2257 + uint2(0u, 1u))));
            int2 _11820 = int2(max(0, min(_3945.x, _2540)), max(0, min(_3945.y, _2548)));
            float4 _4021 = r_current_luma.read(uint2(_11820), 0);
            float _4022 = _4021.x;
            float4 _11179 = float4(0.0);
            _11179.x = fast::max(6.099999882280826568603515625e-05, log(_4022));
            _11179.y = _4022;
            _11179.z = r_farthest_depth.read(uint2(_11820), 0).x;
            int2 _4049 = int2(float2(int2(_2257 + uint2(1u, 0u))));
            int2 _11821 = int2(max(0, min(_4049.x, _2540)), max(0, min(_4049.y, _2548)));
            float4 _4125 = r_current_luma.read(uint2(_11821), 0);
            float _4126 = _4125.x;
            float4 _11193 = float4(0.0);
            _11193.x = fast::max(6.099999882280826568603515625e-05, log(_4126));
            _11193.y = _4126;
            _11193.z = r_farthest_depth.read(uint2(_11821), 0).x;
            int2 _4153 = int2(float2(int2(_2257 + uint2(1u))));
            int2 _11822 = int2(max(0, min(_4153.x, _2540)), max(0, min(_4153.y, _2548)));
            float4 _4229 = r_current_luma.read(uint2(_11822), 0);
            float _4230 = _4229.x;
            float4 _11207 = float4(0.0);
            _11207.x = fast::max(6.099999882280826568603515625e-05, log(_4230));
            _11207.y = _4230;
            _11207.z = r_farthest_depth.read(uint2(_11822), 0).x;
            float4 _4251 = (((_11165 + _11179) + _11193) + _11207) * 0.25;
            rw_farthest_depth_mip1.write(float4(_4251.z, 0.0, 0.0, 0.0), uint2(_2255));
            if (_2949)
            {
                if (all(_2255 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _4400 = rw_frame_info.read(uint2(int2(0)));
                    float _4297 = _4400.y;
                    float _4299 = _4251.x;
                    float _11506;
                    if (_4297 < 10000.0)
                    {
                        _11506 = fast::max(0.0, _4297 + ((_4299 - _4297) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11506 = _4299;
                    }
                    _4400.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11506) * 8.0));
                    _4400.y = _11506;
                    _4400.z = _4251.y;
                    rw_frame_info.write(_4400, uint2(int2(0)));
                }
            }
            int2 _2279 = _2169 + int2(_2205, _2242);
            int2 _2291 = _2181 + int2(_2217, _2253);
            uint2 _2293 = uint2(_2279);
            int2 _4510 = int2(float2(_2279));
            int2 _11823 = int2(max(0, min(_4510.x, _2540)), max(0, min(_4510.y, _2548)));
            float4 _4586 = r_current_luma.read(uint2(_11823), 0);
            float _4587 = _4586.x;
            float4 _11231 = float4(0.0);
            _11231.x = fast::max(6.099999882280826568603515625e-05, log(_4587));
            _11231.y = _4587;
            _11231.z = r_farthest_depth.read(uint2(_11823), 0).x;
            int2 _4614 = int2(float2(int2(_2293 + uint2(0u, 1u))));
            int2 _11824 = int2(max(0, min(_4614.x, _2540)), max(0, min(_4614.y, _2548)));
            float4 _4690 = r_current_luma.read(uint2(_11824), 0);
            float _4691 = _4690.x;
            float4 _11245 = float4(0.0);
            _11245.x = fast::max(6.099999882280826568603515625e-05, log(_4691));
            _11245.y = _4691;
            _11245.z = r_farthest_depth.read(uint2(_11824), 0).x;
            int2 _4718 = int2(float2(int2(_2293 + uint2(1u, 0u))));
            int2 _11825 = int2(max(0, min(_4718.x, _2540)), max(0, min(_4718.y, _2548)));
            float4 _4794 = r_current_luma.read(uint2(_11825), 0);
            float _4795 = _4794.x;
            float4 _11259 = float4(0.0);
            _11259.x = fast::max(6.099999882280826568603515625e-05, log(_4795));
            _11259.y = _4795;
            _11259.z = r_farthest_depth.read(uint2(_11825), 0).x;
            int2 _4822 = int2(float2(int2(_2293 + uint2(1u))));
            int2 _11826 = int2(max(0, min(_4822.x, _2540)), max(0, min(_4822.y, _2548)));
            float4 _4898 = r_current_luma.read(uint2(_11826), 0);
            float _4899 = _4898.x;
            float4 _11273 = float4(0.0);
            _11273.x = fast::max(6.099999882280826568603515625e-05, log(_4899));
            _11273.y = _4899;
            _11273.z = r_farthest_depth.read(uint2(_11826), 0).x;
            float4 _4920 = (((_11231 + _11245) + _11259) + _11273) * 0.25;
            rw_farthest_depth_mip1.write(float4(_4920.z, 0.0, 0.0, 0.0), uint2(_2291));
            if (_2949)
            {
                if (all(_2291 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _5069 = rw_frame_info.read(uint2(int2(0)));
                    float _4966 = _5069.y;
                    float _4968 = _4920.x;
                    float _11508;
                    if (_4966 < 10000.0)
                    {
                        _11508 = fast::max(0.0, _4966 + ((_4968 - _4966) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11508 = _4968;
                    }
                    _5069.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11508) * 8.0));
                    _5069.y = _11508;
                    _5069.z = _4920.y;
                    rw_frame_info.write(_5069, uint2(int2(0)));
                }
            }
            if (cbSPD.mips <= 1u)
            {
                break;
            }
            float4 _5116 = spvQuadSwap(_2913, 0u);
            float4 _5118 = spvQuadSwap(_2913, 1u);
            float4 _5120 = spvQuadSwap(_2913, 2u);
            float4 _5135 = (((_2913 + _5116) + _5118) + _5120) * 0.25;
            float4 _5148 = spvQuadSwap(_3582, 0u);
            float4 _5150 = spvQuadSwap(_3582, 1u);
            float4 _5152 = spvQuadSwap(_3582, 2u);
            float4 _5167 = (((_3582 + _5148) + _5150) + _5152) * 0.25;
            float4 _5180 = spvQuadSwap(_4251, 0u);
            float4 _5182 = spvQuadSwap(_4251, 1u);
            float4 _5184 = spvQuadSwap(_4251, 2u);
            float4 _5199 = (((_4251 + _5180) + _5182) + _5184) * 0.25;
            float4 _5212 = spvQuadSwap(_4920, 0u);
            float4 _5214 = spvQuadSwap(_4920, 1u);
            float4 _5216 = spvQuadSwap(_4920, 2u);
            float4 _5231 = (((_4920 + _5212) + _5214) + _5216) * 0.25;
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2329 = int2(_1930 * uint2(16u));
                uint _2331 = _1980 / 2u;
                int _2332 = int(_2331);
                uint _2334 = _1986 / 2u;
                int _2335 = int(_2334);
                bool _5267 = 1u == _2948;
                if (_5267)
                {
                    if (all((_2329 + int2(_2332, _2335)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5380 = rw_frame_info.read(uint2(int2(0)));
                        float _5277 = _5380.y;
                        float _5279 = _5135.x;
                        float _11620;
                        if (_5277 < 10000.0)
                        {
                            _11620 = fast::max(0.0, _5277 + ((_5279 - _5277) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11620 = _5279;
                        }
                        _5380.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11620) * 8.0));
                        _5380.y = _11620;
                        _5380.z = _5135.y;
                        rw_frame_info.write(_5380, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2331][_2334] = _5135.x;
                spdIntermediateG[_2331][_2334] = _5135.y;
                spdIntermediateB[_2331][_2334] = _5135.z;
                spdIntermediateA[_2331][_2334] = _5135.w;
                uint _2355 = _2331 + 8u;
                int _2356 = int(_2355);
                if (_5267)
                {
                    if (all((_2329 + int2(_2356, _2335)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5584 = rw_frame_info.read(uint2(int2(0)));
                        float _5481 = _5584.y;
                        float _5483 = _5167.x;
                        float _11644;
                        if (_5481 < 10000.0)
                        {
                            _11644 = fast::max(0.0, _5481 + ((_5483 - _5481) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11644 = _5483;
                        }
                        _5584.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11644) * 8.0));
                        _5584.y = _11644;
                        _5584.z = _5167.y;
                        rw_frame_info.write(_5584, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2355][_2334] = _5167.x;
                spdIntermediateG[_2355][_2334] = _5167.y;
                spdIntermediateB[_2355][_2334] = _5167.z;
                spdIntermediateA[_2355][_2334] = _5167.w;
                uint _2383 = _2334 + 8u;
                int _2384 = int(_2383);
                if (_5267)
                {
                    if (all((_2329 + int2(_2332, _2384)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5788 = rw_frame_info.read(uint2(int2(0)));
                        float _5685 = _5788.y;
                        float _5687 = _5199.x;
                        float _11679;
                        if (_5685 < 10000.0)
                        {
                            _11679 = fast::max(0.0, _5685 + ((_5687 - _5685) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11679 = _5687;
                        }
                        _5788.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11679) * 8.0));
                        _5788.y = _11679;
                        _5788.z = _5199.y;
                        rw_frame_info.write(_5788, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2331][_2383] = _5199.x;
                spdIntermediateG[_2331][_2383] = _5199.y;
                spdIntermediateB[_2331][_2383] = _5199.z;
                spdIntermediateA[_2331][_2383] = _5199.w;
                if (_5267)
                {
                    if (all((_2329 + int2(_2356, _2384)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _5992 = rw_frame_info.read(uint2(int2(0)));
                        float _5889 = _5992.y;
                        float _5891 = _5231.x;
                        float _11725;
                        if (_5889 < 10000.0)
                        {
                            _11725 = fast::max(0.0, _5889 + ((_5891 - _5889) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11725 = _5891;
                        }
                        _5992.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11725) * 8.0));
                        _5992.y = _11725;
                        _5992.z = _5231.y;
                        rw_frame_info.write(_5992, uint2(int2(0)));
                    }
                }
                spdIntermediateR[_2355][_2383] = _5231.x;
                spdIntermediateG[_2355][_2383] = _5231.y;
                spdIntermediateB[_2355][_2383] = _5231.z;
                spdIntermediateA[_2355][_2383] = _5231.w;
            }
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _6182 = spdIntermediateR[_1980][_1986];
            float _6186 = spdIntermediateG[_1980][_1986];
            float _6190 = spdIntermediateB[_1980][_1986];
            float4 _6195 = float4(_6182, _6186, _6190, spdIntermediateA[_1980][_1986]);
            float4 _6208 = spvQuadSwap(_6195, 0u);
            float4 _6210 = spvQuadSwap(_6195, 1u);
            float4 _6212 = spvQuadSwap(_6195, 2u);
            float4 _6227 = (((_6195 + _6208) + _6210) + _6212) * 0.25;
            bool _6150 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_6150)
            {
                uint _6160 = _1986 / 2u;
                if (2u == _2948)
                {
                    if (all((int2(_1930 * uint2(8u)) + int2(int(_1980 / 2u), int(_6160))) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _6376 = rw_frame_info.read(uint2(int2(0)));
                        float _6273 = _6376.y;
                        float _6275 = _6227.x;
                        float _11738;
                        if (_6273 < 10000.0)
                        {
                            _11738 = fast::max(0.0, _6273 + ((_6275 - _6273) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11738 = _6275;
                        }
                        _6376.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11738) * 8.0));
                        _6376.y = _11738;
                        _6376.z = _6227.y;
                        rw_frame_info.write(_6376, uint2(int2(0)));
                    }
                }
                uint _6172 = _1980 + (_6160 % 2u);
                spdIntermediateR[_6172][_1986] = _6227.x;
                spdIntermediateG[_6172][_1986] = _6227.y;
                spdIntermediateB[_6172][_1986] = _6227.z;
                spdIntermediateA[_6172][_1986] = _6227.w;
            }
            if (cbSPD.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _6452 = _2171 + (_1986 % 2u);
                float _6494 = spdIntermediateR[_6452][_2174];
                float _6498 = spdIntermediateG[_6452][_2174];
                float _6502 = spdIntermediateB[_6452][_2174];
                float4 _6507 = float4(_6494, _6498, _6502, spdIntermediateA[_6452][_2174]);
                float4 _6520 = spvQuadSwap(_6507, 0u);
                float4 _6522 = spvQuadSwap(_6507, 1u);
                float4 _6524 = spvQuadSwap(_6507, 2u);
                float4 _6539 = (((_6507 + _6520) + _6522) + _6524) * 0.25;
                if (_6150)
                {
                    uint _6470 = _1986 / 2u;
                    if (3u == _2948)
                    {
                        if (all((int2(_1930 * uint2(4u)) + int2(int(_1980 / 2u), int(_6470))) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _6688 = rw_frame_info.read(uint2(int2(0)));
                            float _6585 = _6688.y;
                            float _6587 = _6539.x;
                            float _11740;
                            if (_6585 < 10000.0)
                            {
                                _11740 = fast::max(0.0, _6585 + ((_6587 - _6585) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11740 = _6587;
                            }
                            _6688.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11740) * 8.0));
                            _6688.y = _11740;
                            _6688.z = _6539.y;
                            rw_frame_info.write(_6688, uint2(int2(0)));
                        }
                    }
                    uint _6482 = _2171 + _6470;
                    spdIntermediateR[_6482][_2174] = _6539.x;
                    spdIntermediateG[_6482][_2174] = _6539.y;
                    spdIntermediateB[_6482][_2174] = _6539.z;
                    spdIntermediateA[_6482][_2174] = _6539.w;
                }
            }
            if (cbSPD.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _6763 = (_1980 * 4u) + _1986;
                uint _6765 = _1986 * 4u;
                float _6802 = spdIntermediateR[_6763][_6765];
                float _6806 = spdIntermediateG[_6763][_6765];
                float _6810 = spdIntermediateB[_6763][_6765];
                float4 _6815 = float4(_6802, _6806, _6810, spdIntermediateA[_6763][_6765]);
                float4 _6828 = spvQuadSwap(_6815, 0u);
                float4 _6830 = spvQuadSwap(_6815, 1u);
                float4 _6832 = spvQuadSwap(_6815, 2u);
                float4 _6847 = (((_6815 + _6828) + _6830) + _6832) * 0.25;
                if (_6150)
                {
                    uint _6778 = _1980 / 2u;
                    if (4u == _2948)
                    {
                        if (all((int2(_1930 * uint2(2u)) + int2(int(_6778), int(_1986 / 2u))) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _6996 = rw_frame_info.read(uint2(int2(0)));
                            float _6893 = _6996.y;
                            float _6895 = _6847.x;
                            float _11742;
                            if (_6893 < 10000.0)
                            {
                                _11742 = fast::max(0.0, _6893 + ((_6895 - _6893) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11742 = _6895;
                            }
                            _6996.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11742) * 8.0));
                            _6996.y = _11742;
                            _6996.z = _6847.y;
                            rw_frame_info.write(_6996, uint2(int2(0)));
                        }
                    }
                    uint _6792 = _6778 + _1986;
                    spdIntermediateR[_6792][0u] = _6847.x;
                    spdIntermediateG[_6792][0u] = _6847.y;
                    spdIntermediateB[_6792][0u] = _6847.z;
                    spdIntermediateA[_6792][0u] = _6847.w;
                }
            }
            if (cbSPD.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _7099 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _7112 = spvQuadSwap(_7099, 0u);
                float4 _7114 = spvQuadSwap(_7099, 1u);
                float4 _7116 = spvQuadSwap(_7099, 2u);
                float4 _7131 = (((_7099 + _7112) + _7114) + _7116) * 0.25;
                if (_6150)
                {
                    int2 _7074 = int2(_1930);
                    float _7264 = _7131.x;
                    rw_spd_mip5.write(float4(_7264, _7131.y, 0.0, 0.0), uint2(_7074));
                    if (5u == _2948)
                    {
                        if (all(_7074 == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _7280 = rw_frame_info.read(uint2(int2(0)));
                            float _7177 = _7280.y;
                            float _11744;
                            if (_7177 < 10000.0)
                            {
                                _11744 = fast::max(0.0, _7177 + ((_7264 - _7177) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11744 = _7264;
                            }
                            _7280.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11744) * 8.0));
                            _7280.y = _11744;
                            _7280.z = _7131.y;
                            rw_frame_info.write(_7280, uint2(int2(0)));
                        }
                    }
                }
            }
            break;
        } while(false);
        if (cbSPD.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _7336 = atomic_fetch_add_explicit((volatile device atomic_uint*)&_557.spdCounterValue, 1u, memory_order_relaxed);
            spdCounter = _7336;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbSPD.numWorkGroups - 1u))
        {
            break;
        }
        uint _7392;
        uint _7396;
        uint _7345 = atomic_exchange_explicit((volatile device atomic_uint*)&_557.spdCounterValue, 0u, memory_order_relaxed);
        do
        {
            _7392 = _1980 * 4u;
            int _7394 = int(_7392);
            _7396 = _1986 * 4u;
            int _7398 = int(_7396);
            int2 _7399 = int2(_7394, _7398);
            uint2 _7410 = uint2(_7399);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _7838 = (((float4(rw_spd_mip5.read(uint2(_7399)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7410 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            bool _7874 = 6u == _2948;
            if (_7874)
            {
                if (all(_2176 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _7987 = rw_frame_info.read(uint2(int2(0)));
                    float _7884 = _7987.y;
                    float _7886 = _7838.x;
                    float _11754;
                    if (_7884 < 10000.0)
                    {
                        _11754 = fast::max(0.0, _7884 + ((_7886 - _7884) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11754 = _7886;
                    }
                    _7987.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11754) * 8.0));
                    _7987.y = _11754;
                    _7987.z = _7838.y;
                    rw_frame_info.write(_7987, uint2(int2(0)));
                }
            }
            int _7420 = int(_7392 + 2u);
            int2 _7425 = int2(_7420, _7398);
            int _7429 = int(_2171 + 1u);
            uint2 _7436 = uint2(_7425);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _8343 = (((float4(rw_spd_mip5.read(uint2(_7425)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7436 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_7429, _2175) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _8492 = rw_frame_info.read(uint2(int2(0)));
                    float _8389 = _8492.y;
                    float _8391 = _8343.x;
                    float _11764;
                    if (_8389 < 10000.0)
                    {
                        _11764 = fast::max(0.0, _8389 + ((_8391 - _8389) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11764 = _8391;
                    }
                    _8492.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11764) * 8.0));
                    _8492.y = _11764;
                    _8492.z = _8343.y;
                    rw_frame_info.write(_8492, uint2(int2(0)));
                }
            }
            int _7450 = int(_7396 + 2u);
            int2 _7451 = int2(_7394, _7450);
            int _7459 = int(_2174 + 1u);
            uint2 _7462 = uint2(_7451);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _8848 = (((float4(rw_spd_mip5.read(uint2(_7451)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7462 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_2172, _7459) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _8997 = rw_frame_info.read(uint2(int2(0)));
                    float _8894 = _8997.y;
                    float _8896 = _8848.x;
                    float _11774;
                    if (_8894 < 10000.0)
                    {
                        _11774 = fast::max(0.0, _8894 + ((_8896 - _8894) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11774 = _8896;
                    }
                    _8997.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11774) * 8.0));
                    _8997.y = _11774;
                    _8997.z = _8848.y;
                    rw_frame_info.write(_8997, uint2(int2(0)));
                }
            }
            int2 _7477 = int2(_7420, _7450);
            uint2 _7488 = uint2(_7477);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            float4 _9353 = (((float4(rw_spd_mip5.read(uint2(_7477)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_7488 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25;
            if (_7874)
            {
                if (all(int2(_7429, _7459) == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _9502 = rw_frame_info.read(uint2(int2(0)));
                    float _9399 = _9502.y;
                    float _9401 = _9353.x;
                    float _11784;
                    if (_9399 < 10000.0)
                    {
                        _11784 = fast::max(0.0, _9399 + ((_9401 - _9399) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11784 = _9401;
                    }
                    _9502.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11784) * 8.0));
                    _9502.y = _11784;
                    _9502.z = _9353.y;
                    rw_frame_info.write(_9502, uint2(int2(0)));
                }
            }
            if (cbSPD.mips <= 7u)
            {
                break;
            }
            float4 _9546 = (((_7838 + _8343) + _8848) + _9353) * 0.25;
            if (7u == _2948)
            {
                if (all(_2186 == int2(0)))
                {
                    spvImageFence(rw_frame_info);
                    float4 _9695 = rw_frame_info.read(uint2(int2(0)));
                    float _9592 = _9695.y;
                    float _9594 = _9546.x;
                    float _11786;
                    if (_9592 < 10000.0)
                    {
                        _11786 = fast::max(0.0, _9592 + ((_9594 - _9592) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                    }
                    else
                    {
                        _11786 = _9594;
                    }
                    _9695.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11786) * 8.0));
                    _9695.y = _11786;
                    _9695.z = _9546.y;
                    rw_frame_info.write(_9695, uint2(int2(0)));
                }
            }
            spdIntermediateR[_1980][_1986] = _9546.x;
            spdIntermediateG[_1980][_1986] = _9546.y;
            spdIntermediateB[_1980][_1986] = _9546.z;
            spdIntermediateA[_1980][_1986] = _9546.w;
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _9885 = spdIntermediateR[_1980][_1986];
            float _9889 = spdIntermediateG[_1980][_1986];
            float _9893 = spdIntermediateB[_1980][_1986];
            float4 _9898 = float4(_9885, _9889, _9893, spdIntermediateA[_1980][_1986]);
            float4 _9911 = spvQuadSwap(_9898, 0u);
            float4 _9913 = spvQuadSwap(_9898, 1u);
            float4 _9915 = spvQuadSwap(_9898, 2u);
            float4 _9930 = (((_9898 + _9911) + _9913) + _9915) * 0.25;
            bool _9853 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_9853)
            {
                uint _9863 = _1986 / 2u;
                if (8u == _2948)
                {
                    if (all(int2(int(_1980 / 2u), int(_9863)) == int2(0)))
                    {
                        spvImageFence(rw_frame_info);
                        float4 _10079 = rw_frame_info.read(uint2(int2(0)));
                        float _9976 = _10079.y;
                        float _9978 = _9930.x;
                        float _11788;
                        if (_9976 < 10000.0)
                        {
                            _11788 = fast::max(0.0, _9976 + ((_9978 - _9976) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                        }
                        else
                        {
                            _11788 = _9978;
                        }
                        _10079.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11788) * 8.0));
                        _10079.y = _11788;
                        _10079.z = _9930.y;
                        rw_frame_info.write(_10079, uint2(int2(0)));
                    }
                }
                uint _9875 = _1980 + (_9863 % 2u);
                spdIntermediateR[_9875][_1986] = _9930.x;
                spdIntermediateG[_9875][_1986] = _9930.y;
                spdIntermediateB[_9875][_1986] = _9930.z;
                spdIntermediateA[_9875][_1986] = _9930.w;
            }
            if (cbSPD.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _10155 = _2171 + (_1986 % 2u);
                float _10197 = spdIntermediateR[_10155][_2174];
                float _10201 = spdIntermediateG[_10155][_2174];
                float _10205 = spdIntermediateB[_10155][_2174];
                float4 _10210 = float4(_10197, _10201, _10205, spdIntermediateA[_10155][_2174]);
                float4 _10223 = spvQuadSwap(_10210, 0u);
                float4 _10225 = spvQuadSwap(_10210, 1u);
                float4 _10227 = spvQuadSwap(_10210, 2u);
                float4 _10242 = (((_10210 + _10223) + _10225) + _10227) * 0.25;
                if (_9853)
                {
                    uint _10173 = _1986 / 2u;
                    if (9u == _2948)
                    {
                        if (all(int2(int(_1980 / 2u), int(_10173)) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10391 = rw_frame_info.read(uint2(int2(0)));
                            float _10288 = _10391.y;
                            float _10290 = _10242.x;
                            float _11790;
                            if (_10288 < 10000.0)
                            {
                                _11790 = fast::max(0.0, _10288 + ((_10290 - _10288) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11790 = _10290;
                            }
                            _10391.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11790) * 8.0));
                            _10391.y = _11790;
                            _10391.z = _10242.y;
                            rw_frame_info.write(_10391, uint2(int2(0)));
                        }
                    }
                    uint _10185 = _2171 + _10173;
                    spdIntermediateR[_10185][_2174] = _10242.x;
                    spdIntermediateG[_10185][_2174] = _10242.y;
                    spdIntermediateB[_10185][_2174] = _10242.z;
                    spdIntermediateA[_10185][_2174] = _10242.w;
                }
            }
            if (cbSPD.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _10466 = _7392 + _1986;
                float _10505 = spdIntermediateR[_10466][_7396];
                float _10509 = spdIntermediateG[_10466][_7396];
                float _10513 = spdIntermediateB[_10466][_7396];
                float4 _10518 = float4(_10505, _10509, _10513, spdIntermediateA[_10466][_7396]);
                float4 _10531 = spvQuadSwap(_10518, 0u);
                float4 _10533 = spvQuadSwap(_10518, 1u);
                float4 _10535 = spvQuadSwap(_10518, 2u);
                float4 _10550 = (((_10518 + _10531) + _10533) + _10535) * 0.25;
                if (_9853)
                {
                    uint _10481 = _1980 / 2u;
                    if (10u == _2948)
                    {
                        if (all(int2(int(_10481), int(_1986 / 2u)) == int2(0)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10699 = rw_frame_info.read(uint2(int2(0)));
                            float _10596 = _10699.y;
                            float _10598 = _10550.x;
                            float _11792;
                            if (_10596 < 10000.0)
                            {
                                _11792 = fast::max(0.0, _10596 + ((_10598 - _10596) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11792 = _10598;
                            }
                            _10699.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11792) * 8.0));
                            _10699.y = _11792;
                            _10699.z = _10550.y;
                            rw_frame_info.write(_10699, uint2(int2(0)));
                        }
                    }
                    uint _10495 = _10481 + _1986;
                    spdIntermediateR[_10495][0u] = _10550.x;
                    spdIntermediateG[_10495][0u] = _10550.y;
                    spdIntermediateB[_10495][0u] = _10550.z;
                    spdIntermediateA[_10495][0u] = _10550.w;
                }
            }
            if (cbSPD.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _10802 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _10815 = spvQuadSwap(_10802, 0u);
                float4 _10817 = spvQuadSwap(_10802, 1u);
                float4 _10819 = spvQuadSwap(_10802, 2u);
                float4 _10834 = (((_10802 + _10815) + _10817) + _10819) * 0.25;
                if (_9853)
                {
                    if (11u == _2948)
                    {
                        if (all(bool2(true)))
                        {
                            spvImageFence(rw_frame_info);
                            float4 _10983 = rw_frame_info.read(uint2(int2(0)));
                            float _10880 = _10983.y;
                            float _10882 = _10834.x;
                            float _11794;
                            if (_10880 < 10000.0)
                            {
                                _11794 = fast::max(0.0, _10880 + ((_10882 - _10880) * (1.0 - exp(-cbFSR3Upscaler.fDeltaTime))));
                            }
                            else
                            {
                                _11794 = _10882;
                            }
                            _10983.x = 0.833333313465118408203125 / powr(2.0, log2(exp(_11794) * 8.0));
                            _10983.y = _11794;
                            _10983.z = _10834.y;
                            rw_frame_info.write(_10983, uint2(int2(0)));
                        }
                    }
                }
            }
            break;
        } while(false);
        break;
    } while(false);
}

