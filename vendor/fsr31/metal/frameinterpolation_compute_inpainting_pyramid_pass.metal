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

struct cbInpaintingPyramid_t
{
    uint mips;
    uint numWorkGroups;
    uint2 workGroupOffset;
};

struct FrameInterpolationRWCounters_t
{
    uint data[2];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(256u, 1u, 1u);

kernel void main0(volatile device FrameInterpolationRWCounters_t& rw_counters [[buffer(1)]], constant cbFI_t& cbFI [[buffer(15)]], constant cbInpaintingPyramid_t& cbInpaintingPyramid [[buffer(16)]], texture2d<float> r_output [[texture(0)]], texture2d<float, access::write> rw_inpainting_pyramid0 [[texture(2)]], texture2d<float, access::write> rw_inpainting_pyramid1 [[texture(3)]], texture2d<float, access::write> rw_inpainting_pyramid2 [[texture(4)]], texture2d<float, access::write> rw_inpainting_pyramid3 [[texture(5)]], texture2d<float, access::write> rw_inpainting_pyramid4 [[texture(6)]], texture2d<float, access::read_write> rw_inpainting_pyramid5 [[texture(7)]], texture2d<float, access::write> rw_inpainting_pyramid6 [[texture(8)]], texture2d<float, access::write> rw_inpainting_pyramid7 [[texture(9)]], texture2d<float, access::write> rw_inpainting_pyramid8 [[texture(10)]], texture2d<float, access::write> rw_inpainting_pyramid9 [[texture(11)]], texture2d<float, access::write> rw_inpainting_pyramid10 [[texture(12)]], texture2d<float, access::write> rw_inpainting_pyramid11 [[texture(13)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _1920 = uint2(int3(gl_WorkGroupID).xy) + cbInpaintingPyramid.workGroupOffset;
    do
    {
        uint _2161;
        int _2162;
        uint _2164;
        int _2165;
        int2 _2166;
        int2 _2176;
        uint _1962 = gl_LocalInvocationIndex % 64u;
        uint _1970 = insert_bits(extract_bits(_1962, uint(2), uint(3)), _1962, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _1976 = insert_bits(extract_bits(_1962, uint(3), uint(3)), extract_bits(_1962, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2159 = int2(_1920 * uint2(64u));
            _2161 = _1970 * 2u;
            _2162 = int(_2161);
            _2164 = _1976 * 2u;
            _2165 = int(_2164);
            _2166 = int2(_2162, _2165);
            int2 _2167 = _2159 + _2166;
            int2 _2171 = int2(_1920 * uint2(32u));
            int _2173 = int(_1970);
            int _2175 = int(_1976);
            _2176 = int2(_2173, _2175);
            uint2 _2179 = uint2(_2167);
            float _2484 = float(cbFI.displaySize.x > 0);
            float4 _2485 = r_output.read(uint2(_2167), 0) * _2484;
            _2485.w = fast::clamp(1.0 - _2485.w, 0.0, 1.0);
            int _2492 = _2167.x;
            bool _2495 = _2492 < cbFI.interpolationRectBase.x;
            bool _2507;
            if (!_2495)
            {
                _2507 = _2492 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2507 = _2495;
            }
            bool _2516;
            if (!_2507)
            {
                _2516 = _2167.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2516 = _2507;
            }
            bool _2528;
            if (!_2516)
            {
                _2528 = _2167.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2528 = _2516;
            }
            float4 _11173;
            if (_2528)
            {
                float4 _10738 = _2485;
                _10738.w = 0.0;
                _11173 = _10738;
            }
            else
            {
                _11173 = _2485;
            }
            int2 _2458 = int2(_2179 + uint2(0u, 1u));
            float4 _2581 = r_output.read(uint2(_2458), 0) * _2484;
            _2581.w = fast::clamp(1.0 - _2581.w, 0.0, 1.0);
            int _2588 = _2458.x;
            bool _2591 = _2588 < cbFI.interpolationRectBase.x;
            bool _2603;
            if (!_2591)
            {
                _2603 = _2588 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2603 = _2591;
            }
            bool _2612;
            if (!_2603)
            {
                _2612 = _2458.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2612 = _2603;
            }
            bool _2624;
            if (!_2612)
            {
                _2624 = _2458.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2624 = _2612;
            }
            float4 _11177;
            if (_2624)
            {
                float4 _10747 = _2581;
                _10747.w = 0.0;
                _11177 = _10747;
            }
            else
            {
                _11177 = _2581;
            }
            int2 _2462 = int2(_2179 + uint2(1u, 0u));
            float4 _2677 = r_output.read(uint2(_2462), 0) * _2484;
            _2677.w = fast::clamp(1.0 - _2677.w, 0.0, 1.0);
            int _2684 = _2462.x;
            bool _2687 = _2684 < cbFI.interpolationRectBase.x;
            bool _2699;
            if (!_2687)
            {
                _2699 = _2684 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2699 = _2687;
            }
            bool _2708;
            if (!_2699)
            {
                _2708 = _2462.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2708 = _2699;
            }
            bool _2720;
            if (!_2708)
            {
                _2720 = _2462.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2720 = _2708;
            }
            float4 _11181;
            if (_2720)
            {
                float4 _10756 = _2677;
                _10756.w = 0.0;
                _11181 = _10756;
            }
            else
            {
                _11181 = _2677;
            }
            int2 _2466 = int2(_2179 + uint2(1u));
            float4 _2773 = r_output.read(uint2(_2466), 0) * _2484;
            _2773.w = fast::clamp(1.0 - _2773.w, 0.0, 1.0);
            int _2780 = _2466.x;
            bool _2783 = _2780 < cbFI.interpolationRectBase.x;
            bool _2795;
            if (!_2783)
            {
                _2795 = _2780 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _2795 = _2783;
            }
            bool _2804;
            if (!_2795)
            {
                _2804 = _2466.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _2804 = _2795;
            }
            bool _2816;
            if (!_2804)
            {
                _2816 = _2466.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _2816 = _2804;
            }
            float4 _11185;
            if (_2816)
            {
                float4 _10765 = _2773;
                _10765.w = 0.0;
                _11185 = _10765;
            }
            else
            {
                _11185 = _2773;
            }
            float4 _11186;
            do
            {
                float _2884 = ((_11173.w + _11177.w) + _11181.w) + _11185.w;
                if (_2884 == 0.0)
                {
                    _11186 = float4(0.0);
                    break;
                }
                _11186 = ((((_11173 * _11173.w) + (_11177 * _11177.w)) + (_11181 * _11181.w)) + (_11185 * _11185.w)) / float4(_2884);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11186, uint2((_2171 + _2176)));
            int _2195 = int(_2161 + 32u);
            int2 _2200 = _2159 + int2(_2195, _2165);
            int _2207 = int(_1970 + 16u);
            uint2 _2213 = uint2(_2200);
            float4 _3080 = r_output.read(uint2(_2200), 0) * _2484;
            _3080.w = fast::clamp(1.0 - _3080.w, 0.0, 1.0);
            int _3087 = _2200.x;
            bool _3090 = _3087 < cbFI.interpolationRectBase.x;
            bool _3102;
            if (!_3090)
            {
                _3102 = _3087 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3102 = _3090;
            }
            bool _3111;
            if (!_3102)
            {
                _3111 = _2200.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3111 = _3102;
            }
            bool _3123;
            if (!_3111)
            {
                _3123 = _2200.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3123 = _3111;
            }
            float4 _11207;
            if (_3123)
            {
                float4 _10786 = _3080;
                _10786.w = 0.0;
                _11207 = _10786;
            }
            else
            {
                _11207 = _3080;
            }
            int2 _3053 = int2(_2213 + uint2(0u, 1u));
            float4 _3176 = r_output.read(uint2(_3053), 0) * _2484;
            _3176.w = fast::clamp(1.0 - _3176.w, 0.0, 1.0);
            int _3183 = _3053.x;
            bool _3186 = _3183 < cbFI.interpolationRectBase.x;
            bool _3198;
            if (!_3186)
            {
                _3198 = _3183 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3198 = _3186;
            }
            bool _3207;
            if (!_3198)
            {
                _3207 = _3053.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3207 = _3198;
            }
            bool _3219;
            if (!_3207)
            {
                _3219 = _3053.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3219 = _3207;
            }
            float4 _11211;
            if (_3219)
            {
                float4 _10795 = _3176;
                _10795.w = 0.0;
                _11211 = _10795;
            }
            else
            {
                _11211 = _3176;
            }
            int2 _3057 = int2(_2213 + uint2(1u, 0u));
            float4 _3272 = r_output.read(uint2(_3057), 0) * _2484;
            _3272.w = fast::clamp(1.0 - _3272.w, 0.0, 1.0);
            int _3279 = _3057.x;
            bool _3282 = _3279 < cbFI.interpolationRectBase.x;
            bool _3294;
            if (!_3282)
            {
                _3294 = _3279 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3294 = _3282;
            }
            bool _3303;
            if (!_3294)
            {
                _3303 = _3057.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3303 = _3294;
            }
            bool _3315;
            if (!_3303)
            {
                _3315 = _3057.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3315 = _3303;
            }
            float4 _11215;
            if (_3315)
            {
                float4 _10804 = _3272;
                _10804.w = 0.0;
                _11215 = _10804;
            }
            else
            {
                _11215 = _3272;
            }
            int2 _3061 = int2(_2213 + uint2(1u));
            float4 _3368 = r_output.read(uint2(_3061), 0) * _2484;
            _3368.w = fast::clamp(1.0 - _3368.w, 0.0, 1.0);
            int _3375 = _3061.x;
            bool _3378 = _3375 < cbFI.interpolationRectBase.x;
            bool _3390;
            if (!_3378)
            {
                _3390 = _3375 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3390 = _3378;
            }
            bool _3399;
            if (!_3390)
            {
                _3399 = _3061.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3399 = _3390;
            }
            bool _3411;
            if (!_3399)
            {
                _3411 = _3061.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3411 = _3399;
            }
            float4 _11219;
            if (_3411)
            {
                float4 _10813 = _3368;
                _10813.w = 0.0;
                _11219 = _10813;
            }
            else
            {
                _11219 = _3368;
            }
            float4 _11220;
            do
            {
                float _3479 = ((_11207.w + _11211.w) + _11215.w) + _11219.w;
                if (_3479 == 0.0)
                {
                    _11220 = float4(0.0);
                    break;
                }
                _11220 = ((((_11207 * _11207.w) + (_11211 * _11211.w)) + (_11215 * _11215.w)) + (_11219 * _11219.w)) / float4(_3479);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11220, uint2((_2171 + int2(_2207, _2175))));
            int _2232 = int(_2164 + 32u);
            int2 _2234 = _2159 + int2(_2162, _2232);
            int _2243 = int(_1976 + 16u);
            uint2 _2247 = uint2(_2234);
            float4 _3675 = r_output.read(uint2(_2234), 0) * _2484;
            _3675.w = fast::clamp(1.0 - _3675.w, 0.0, 1.0);
            int _3682 = _2234.x;
            bool _3685 = _3682 < cbFI.interpolationRectBase.x;
            bool _3697;
            if (!_3685)
            {
                _3697 = _3682 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3697 = _3685;
            }
            bool _3706;
            if (!_3697)
            {
                _3706 = _2234.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3706 = _3697;
            }
            bool _3718;
            if (!_3706)
            {
                _3718 = _2234.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3718 = _3706;
            }
            float4 _11241;
            if (_3718)
            {
                float4 _10834 = _3675;
                _10834.w = 0.0;
                _11241 = _10834;
            }
            else
            {
                _11241 = _3675;
            }
            int2 _3648 = int2(_2247 + uint2(0u, 1u));
            float4 _3771 = r_output.read(uint2(_3648), 0) * _2484;
            _3771.w = fast::clamp(1.0 - _3771.w, 0.0, 1.0);
            int _3778 = _3648.x;
            bool _3781 = _3778 < cbFI.interpolationRectBase.x;
            bool _3793;
            if (!_3781)
            {
                _3793 = _3778 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3793 = _3781;
            }
            bool _3802;
            if (!_3793)
            {
                _3802 = _3648.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3802 = _3793;
            }
            bool _3814;
            if (!_3802)
            {
                _3814 = _3648.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3814 = _3802;
            }
            float4 _11245;
            if (_3814)
            {
                float4 _10843 = _3771;
                _10843.w = 0.0;
                _11245 = _10843;
            }
            else
            {
                _11245 = _3771;
            }
            int2 _3652 = int2(_2247 + uint2(1u, 0u));
            float4 _3867 = r_output.read(uint2(_3652), 0) * _2484;
            _3867.w = fast::clamp(1.0 - _3867.w, 0.0, 1.0);
            int _3874 = _3652.x;
            bool _3877 = _3874 < cbFI.interpolationRectBase.x;
            bool _3889;
            if (!_3877)
            {
                _3889 = _3874 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3889 = _3877;
            }
            bool _3898;
            if (!_3889)
            {
                _3898 = _3652.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3898 = _3889;
            }
            bool _3910;
            if (!_3898)
            {
                _3910 = _3652.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _3910 = _3898;
            }
            float4 _11249;
            if (_3910)
            {
                float4 _10852 = _3867;
                _10852.w = 0.0;
                _11249 = _10852;
            }
            else
            {
                _11249 = _3867;
            }
            int2 _3656 = int2(_2247 + uint2(1u));
            float4 _3963 = r_output.read(uint2(_3656), 0) * _2484;
            _3963.w = fast::clamp(1.0 - _3963.w, 0.0, 1.0);
            int _3970 = _3656.x;
            bool _3973 = _3970 < cbFI.interpolationRectBase.x;
            bool _3985;
            if (!_3973)
            {
                _3985 = _3970 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _3985 = _3973;
            }
            bool _3994;
            if (!_3985)
            {
                _3994 = _3656.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _3994 = _3985;
            }
            bool _4006;
            if (!_3994)
            {
                _4006 = _3656.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4006 = _3994;
            }
            float4 _11253;
            if (_4006)
            {
                float4 _10861 = _3963;
                _10861.w = 0.0;
                _11253 = _10861;
            }
            else
            {
                _11253 = _3963;
            }
            float4 _11254;
            do
            {
                float _4074 = ((_11241.w + _11245.w) + _11249.w) + _11253.w;
                if (_4074 == 0.0)
                {
                    _11254 = float4(0.0);
                    break;
                }
                _11254 = ((((_11241 * _11241.w) + (_11245 * _11245.w)) + (_11249 * _11249.w)) + (_11253 * _11253.w)) / float4(_4074);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11254, uint2((_2171 + int2(_2173, _2243))));
            int2 _2269 = _2159 + int2(_2195, _2232);
            uint2 _2283 = uint2(_2269);
            float4 _4270 = r_output.read(uint2(_2269), 0) * _2484;
            _4270.w = fast::clamp(1.0 - _4270.w, 0.0, 1.0);
            int _4277 = _2269.x;
            bool _4280 = _4277 < cbFI.interpolationRectBase.x;
            bool _4292;
            if (!_4280)
            {
                _4292 = _4277 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4292 = _4280;
            }
            bool _4301;
            if (!_4292)
            {
                _4301 = _2269.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4301 = _4292;
            }
            bool _4313;
            if (!_4301)
            {
                _4313 = _2269.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4313 = _4301;
            }
            float4 _11275;
            if (_4313)
            {
                float4 _10882 = _4270;
                _10882.w = 0.0;
                _11275 = _10882;
            }
            else
            {
                _11275 = _4270;
            }
            int2 _4243 = int2(_2283 + uint2(0u, 1u));
            float4 _4366 = r_output.read(uint2(_4243), 0) * _2484;
            _4366.w = fast::clamp(1.0 - _4366.w, 0.0, 1.0);
            int _4373 = _4243.x;
            bool _4376 = _4373 < cbFI.interpolationRectBase.x;
            bool _4388;
            if (!_4376)
            {
                _4388 = _4373 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4388 = _4376;
            }
            bool _4397;
            if (!_4388)
            {
                _4397 = _4243.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4397 = _4388;
            }
            bool _4409;
            if (!_4397)
            {
                _4409 = _4243.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4409 = _4397;
            }
            float4 _11279;
            if (_4409)
            {
                float4 _10891 = _4366;
                _10891.w = 0.0;
                _11279 = _10891;
            }
            else
            {
                _11279 = _4366;
            }
            int2 _4247 = int2(_2283 + uint2(1u, 0u));
            float4 _4462 = r_output.read(uint2(_4247), 0) * _2484;
            _4462.w = fast::clamp(1.0 - _4462.w, 0.0, 1.0);
            int _4469 = _4247.x;
            bool _4472 = _4469 < cbFI.interpolationRectBase.x;
            bool _4484;
            if (!_4472)
            {
                _4484 = _4469 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4484 = _4472;
            }
            bool _4493;
            if (!_4484)
            {
                _4493 = _4247.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4493 = _4484;
            }
            bool _4505;
            if (!_4493)
            {
                _4505 = _4247.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4505 = _4493;
            }
            float4 _11283;
            if (_4505)
            {
                float4 _10900 = _4462;
                _10900.w = 0.0;
                _11283 = _10900;
            }
            else
            {
                _11283 = _4462;
            }
            int2 _4251 = int2(_2283 + uint2(1u));
            float4 _4558 = r_output.read(uint2(_4251), 0) * _2484;
            _4558.w = fast::clamp(1.0 - _4558.w, 0.0, 1.0);
            int _4565 = _4251.x;
            bool _4568 = _4565 < cbFI.interpolationRectBase.x;
            bool _4580;
            if (!_4568)
            {
                _4580 = _4565 >= (cbFI.interpolationRectSize.x + cbFI.interpolationRectBase.x);
            }
            else
            {
                _4580 = _4568;
            }
            bool _4589;
            if (!_4580)
            {
                _4589 = _4251.y < cbFI.interpolationRectBase.y;
            }
            else
            {
                _4589 = _4580;
            }
            bool _4601;
            if (!_4589)
            {
                _4601 = _4251.y >= (cbFI.interpolationRectSize.y + cbFI.interpolationRectBase.y);
            }
            else
            {
                _4601 = _4589;
            }
            float4 _11287;
            if (_4601)
            {
                float4 _10909 = _4558;
                _10909.w = 0.0;
                _11287 = _10909;
            }
            else
            {
                _11287 = _4558;
            }
            float4 _11288;
            do
            {
                float _4669 = ((_11275.w + _11279.w) + _11283.w) + _11287.w;
                if (_4669 == 0.0)
                {
                    _11288 = float4(0.0);
                    break;
                }
                _11288 = ((((_11275 * _11275.w) + (_11279 * _11279.w)) + (_11283 * _11283.w)) + (_11287 * _11287.w)) / float4(_4669);
                break;
            } while(false);
            rw_inpainting_pyramid0.write(_11288, uint2((_2171 + int2(_2207, _2243))));
            if (cbInpaintingPyramid.mips <= 1u)
            {
                break;
            }
            float4 _4810 = spvQuadSwap(_11186, 0u);
            float4 _4812 = spvQuadSwap(_11186, 1u);
            float4 _4814 = spvQuadSwap(_11186, 2u);
            float4 _11409;
            do
            {
                float _4830 = _4810.w;
                float _4832 = _4812.w;
                float _4834 = _4814.w;
                float _4846 = ((_11186.w + _4830) + _4832) + _4834;
                if (_4846 == 0.0)
                {
                    _11409 = float4(0.0);
                    break;
                }
                _11409 = ((((_11186 * _11186.w) + (_4810 * _4830)) + (_4812 * _4832)) + (_4814 * _4834)) / float4(_4846);
                break;
            } while(false);
            float4 _4887 = spvQuadSwap(_11220, 0u);
            float4 _4889 = spvQuadSwap(_11220, 1u);
            float4 _4891 = spvQuadSwap(_11220, 2u);
            float4 _11484;
            do
            {
                float _4907 = _4887.w;
                float _4909 = _4889.w;
                float _4911 = _4891.w;
                float _4923 = ((_11220.w + _4907) + _4909) + _4911;
                if (_4923 == 0.0)
                {
                    _11484 = float4(0.0);
                    break;
                }
                _11484 = ((((_11220 * _11220.w) + (_4887 * _4907)) + (_4889 * _4909)) + (_4891 * _4911)) / float4(_4923);
                break;
            } while(false);
            float4 _4964 = spvQuadSwap(_11254, 0u);
            float4 _4966 = spvQuadSwap(_11254, 1u);
            float4 _4968 = spvQuadSwap(_11254, 2u);
            float4 _11530;
            do
            {
                float _4984 = _4964.w;
                float _4986 = _4966.w;
                float _4988 = _4968.w;
                float _5000 = ((_11254.w + _4984) + _4986) + _4988;
                if (_5000 == 0.0)
                {
                    _11530 = float4(0.0);
                    break;
                }
                _11530 = ((((_11254 * _11254.w) + (_4964 * _4984)) + (_4966 * _4986)) + (_4968 * _4988)) / float4(_5000);
                break;
            } while(false);
            float4 _5041 = spvQuadSwap(_11288, 0u);
            float4 _5043 = spvQuadSwap(_11288, 1u);
            float4 _5045 = spvQuadSwap(_11288, 2u);
            float4 _11547;
            do
            {
                float _5061 = _5041.w;
                float _5063 = _5043.w;
                float _5065 = _5045.w;
                float _5077 = ((_11288.w + _5061) + _5063) + _5065;
                if (_5077 == 0.0)
                {
                    _11547 = float4(0.0);
                    break;
                }
                _11547 = ((((_11288 * _11288.w) + (_5041 * _5061)) + (_5043 * _5063)) + (_5045 * _5065)) / float4(_5077);
                break;
            } while(false);
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2319 = int2(_1920 * uint2(16u));
                uint _2321 = _1970 / 2u;
                int _2322 = int(_2321);
                uint _2324 = _1976 / 2u;
                int _2325 = int(_2324);
                rw_inpainting_pyramid1.write(_11409, uint2((_2319 + int2(_2322, _2325))));
                spdIntermediateR[_2321][_2324] = _11409.x;
                spdIntermediateG[_2321][_2324] = _11409.y;
                spdIntermediateB[_2321][_2324] = _11409.z;
                spdIntermediateA[_2321][_2324] = _11409.w;
                uint _2345 = _2321 + 8u;
                int _2346 = int(_2345);
                rw_inpainting_pyramid1.write(_11484, uint2((_2319 + int2(_2346, _2325))));
                spdIntermediateR[_2345][_2324] = _11484.x;
                spdIntermediateG[_2345][_2324] = _11484.y;
                spdIntermediateB[_2345][_2324] = _11484.z;
                spdIntermediateA[_2345][_2324] = _11484.w;
                uint _2373 = _2324 + 8u;
                int _2374 = int(_2373);
                rw_inpainting_pyramid1.write(_11530, uint2((_2319 + int2(_2322, _2374))));
                spdIntermediateR[_2321][_2373] = _11530.x;
                spdIntermediateG[_2321][_2373] = _11530.y;
                spdIntermediateB[_2321][_2373] = _11530.z;
                spdIntermediateA[_2321][_2373] = _11530.w;
                rw_inpainting_pyramid1.write(_11547, uint2((_2319 + int2(_2346, _2374))));
                spdIntermediateR[_2345][_2373] = _11547.x;
                spdIntermediateG[_2345][_2373] = _11547.y;
                spdIntermediateB[_2345][_2373] = _11547.z;
                spdIntermediateA[_2345][_2373] = _11547.w;
            }
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 2u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float4 _5737 = float4(spdIntermediateR[_1970][_1976], spdIntermediateG[_1970][_1976], spdIntermediateB[_1970][_1976], spdIntermediateA[_1970][_1976]);
            float4 _5750 = spvQuadSwap(_5737, 0u);
            float4 _5752 = spvQuadSwap(_5737, 1u);
            float4 _5754 = spvQuadSwap(_5737, 2u);
            float4 _11684;
            do
            {
                float _5770 = _5750.w;
                float _5772 = _5752.w;
                float _5774 = _5754.w;
                float _5786 = ((spdIntermediateA[_1970][_1976] + _5770) + _5772) + _5774;
                if (_5786 == 0.0)
                {
                    _11684 = float4(0.0);
                    break;
                }
                _11684 = ((((_5737 * spdIntermediateA[_1970][_1976]) + (_5750 * _5770)) + (_5752 * _5772)) + (_5754 * _5774)) / float4(_5786);
                break;
            } while(false);
            bool _5692 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_5692)
            {
                uint _5702 = _1976 / 2u;
                rw_inpainting_pyramid2.write(_11684, uint2((int2(_1920 * uint2(8u)) + int2(int(_1970 / 2u), int(_5702)))));
                uint _5714 = _1970 + (_5702 % 2u);
                spdIntermediateR[_5714][_1976] = _11684.x;
                spdIntermediateG[_5714][_1976] = _11684.y;
                spdIntermediateB[_5714][_1976] = _11684.z;
                spdIntermediateA[_5714][_1976] = _11684.w;
            }
            if (cbInpaintingPyramid.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _5956 = _2161 + (_1976 % 2u);
                float4 _6011 = float4(spdIntermediateR[_5956][_2164], spdIntermediateG[_5956][_2164], spdIntermediateB[_5956][_2164], spdIntermediateA[_5956][_2164]);
                float4 _6024 = spvQuadSwap(_6011, 0u);
                float4 _6026 = spvQuadSwap(_6011, 1u);
                float4 _6028 = spvQuadSwap(_6011, 2u);
                float4 _11698;
                do
                {
                    float _6044 = _6024.w;
                    float _6046 = _6026.w;
                    float _6048 = _6028.w;
                    float _6060 = ((spdIntermediateA[_5956][_2164] + _6044) + _6046) + _6048;
                    if (_6060 == 0.0)
                    {
                        _11698 = float4(0.0);
                        break;
                    }
                    _11698 = ((((_6011 * spdIntermediateA[_5956][_2164]) + (_6024 * _6044)) + (_6026 * _6046)) + (_6028 * _6048)) / float4(_6060);
                    break;
                } while(false);
                if (_5692)
                {
                    uint _5974 = _1976 / 2u;
                    rw_inpainting_pyramid3.write(_11698, uint2((int2(_1920 * uint2(4u)) + int2(int(_1970 / 2u), int(_5974)))));
                    uint _5986 = _2161 + _5974;
                    spdIntermediateR[_5986][_2164] = _11698.x;
                    spdIntermediateG[_5986][_2164] = _11698.y;
                    spdIntermediateB[_5986][_2164] = _11698.z;
                    spdIntermediateA[_5986][_2164] = _11698.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _6229 = (_1970 * 4u) + _1976;
                uint _6231 = _1976 * 4u;
                float4 _6281 = float4(spdIntermediateR[_6229][_6231], spdIntermediateG[_6229][_6231], spdIntermediateB[_6229][_6231], spdIntermediateA[_6229][_6231]);
                float4 _6294 = spvQuadSwap(_6281, 0u);
                float4 _6296 = spvQuadSwap(_6281, 1u);
                float4 _6298 = spvQuadSwap(_6281, 2u);
                float4 _11712;
                do
                {
                    float _6314 = _6294.w;
                    float _6316 = _6296.w;
                    float _6318 = _6298.w;
                    float _6330 = ((spdIntermediateA[_6229][_6231] + _6314) + _6316) + _6318;
                    if (_6330 == 0.0)
                    {
                        _11712 = float4(0.0);
                        break;
                    }
                    _11712 = ((((_6281 * spdIntermediateA[_6229][_6231]) + (_6294 * _6314)) + (_6296 * _6316)) + (_6298 * _6318)) / float4(_6330);
                    break;
                } while(false);
                if (_5692)
                {
                    uint _6244 = _1970 / 2u;
                    rw_inpainting_pyramid4.write(_11712, uint2((int2(_1920 * uint2(2u)) + int2(int(_6244), int(_1976 / 2u)))));
                    uint _6258 = _6244 + _1976;
                    spdIntermediateR[_6258][0u] = _11712.x;
                    spdIntermediateG[_6258][0u] = _11712.y;
                    spdIntermediateB[_6258][0u] = _11712.z;
                    spdIntermediateA[_6258][0u] = _11712.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _6527 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _6540 = spvQuadSwap(_6527, 0u);
                float4 _6542 = spvQuadSwap(_6527, 1u);
                float4 _6544 = spvQuadSwap(_6527, 2u);
                float4 _11726;
                do
                {
                    float _6560 = _6540.w;
                    float _6562 = _6542.w;
                    float _6564 = _6544.w;
                    float _6576 = ((spdIntermediateA[gl_LocalInvocationIndex][0u] + _6560) + _6562) + _6564;
                    if (_6576 == 0.0)
                    {
                        _11726 = float4(0.0);
                        break;
                    }
                    _11726 = ((((_6527 * spdIntermediateA[gl_LocalInvocationIndex][0u]) + (_6540 * _6560)) + (_6542 * _6562)) + (_6544 * _6564)) / float4(_6576);
                    break;
                } while(false);
                if (_5692)
                {
                    rw_inpainting_pyramid5.write(_11726, uint2(int2(_1920)));
                }
            }
            break;
        } while(false);
        if (cbInpaintingPyramid.mips <= 6u)
        {
            break;
        }
        if (gl_LocalInvocationIndex == 0u)
        {
            uint _6732 = atomic_fetch_add_explicit((volatile device atomic_uint*)&rw_counters.data[0], 1u, memory_order_relaxed);
            spdCounter = _6732;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbInpaintingPyramid.numWorkGroups - 1u))
        {
            break;
        }
        uint _6800;
        uint _6804;
        uint _6752 = atomic_exchange_explicit((volatile device atomic_uint*)&rw_counters.data[0], 0u, memory_order_relaxed);
        do
        {
            _6800 = _1970 * 4u;
            int _6802 = int(_6800);
            _6804 = _1976 * 4u;
            int _6806 = int(_6804);
            int2 _6807 = int2(_6802, _6806);
            uint2 _6818 = uint2(_6807);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7032 = rw_inpainting_pyramid5.read(uint2(_6807));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7136 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7240 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7344 = rw_inpainting_pyramid5.read(uint2(int2(_6818 + uint2(1u))));
            float4 _11732;
            do
            {
                float _7405 = _7032.w;
                float _7407 = _7136.w;
                float _7409 = _7240.w;
                float _7411 = _7344.w;
                float _7423 = ((_7405 + _7407) + _7409) + _7411;
                if (_7423 == 0.0)
                {
                    _11732 = float4(0.0);
                    break;
                }
                _11732 = ((((_7032 * _7405) + (_7136 * _7407)) + (_7240 * _7409)) + (_7344 * _7411)) / float4(_7423);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11732, uint2(_2166));
            int _6828 = int(_6800 + 2u);
            int2 _6833 = int2(_6828, _6806);
            int _6837 = int(_2161 + 1u);
            uint2 _6844 = uint2(_6833);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7659 = rw_inpainting_pyramid5.read(uint2(_6833));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7763 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7867 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _7971 = rw_inpainting_pyramid5.read(uint2(int2(_6844 + uint2(1u))));
            float4 _11742;
            do
            {
                float _8032 = _7659.w;
                float _8034 = _7763.w;
                float _8036 = _7867.w;
                float _8038 = _7971.w;
                float _8050 = ((_8032 + _8034) + _8036) + _8038;
                if (_8050 == 0.0)
                {
                    _11742 = float4(0.0);
                    break;
                }
                _11742 = ((((_7659 * _8032) + (_7763 * _8034)) + (_7867 * _8036)) + (_7971 * _8038)) / float4(_8050);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11742, uint2(int2(_6837, _2165)));
            int _6858 = int(_6804 + 2u);
            int2 _6859 = int2(_6802, _6858);
            int _6867 = int(_2164 + 1u);
            uint2 _6870 = uint2(_6859);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8286 = rw_inpainting_pyramid5.read(uint2(_6859));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8390 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8494 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8598 = rw_inpainting_pyramid5.read(uint2(int2(_6870 + uint2(1u))));
            float4 _11752;
            do
            {
                float _8659 = _8286.w;
                float _8661 = _8390.w;
                float _8663 = _8494.w;
                float _8665 = _8598.w;
                float _8677 = ((_8659 + _8661) + _8663) + _8665;
                if (_8677 == 0.0)
                {
                    _11752 = float4(0.0);
                    break;
                }
                _11752 = ((((_8286 * _8659) + (_8390 * _8661)) + (_8494 * _8663)) + (_8598 * _8665)) / float4(_8677);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11752, uint2(int2(_2162, _6867)));
            int2 _6885 = int2(_6828, _6858);
            uint2 _6896 = uint2(_6885);
            spvImageFence(rw_inpainting_pyramid5);
            float4 _8913 = rw_inpainting_pyramid5.read(uint2(_6885));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9017 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(0u, 1u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9121 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(1u, 0u))));
            spvImageFence(rw_inpainting_pyramid5);
            float4 _9225 = rw_inpainting_pyramid5.read(uint2(int2(_6896 + uint2(1u))));
            float4 _11762;
            do
            {
                float _9286 = _8913.w;
                float _9288 = _9017.w;
                float _9290 = _9121.w;
                float _9292 = _9225.w;
                float _9304 = ((_9286 + _9288) + _9290) + _9292;
                if (_9304 == 0.0)
                {
                    _11762 = float4(0.0);
                    break;
                }
                _11762 = ((((_8913 * _9286) + (_9017 * _9288)) + (_9121 * _9290)) + (_9225 * _9292)) / float4(_9304);
                break;
            } while(false);
            rw_inpainting_pyramid6.write(_11762, uint2(int2(_6837, _6867)));
            if (cbInpaintingPyramid.mips <= 7u)
            {
                break;
            }
            float4 _11768;
            do
            {
                float _9459 = ((_11732.w + _11742.w) + _11752.w) + _11762.w;
                if (_9459 == 0.0)
                {
                    _11768 = float4(0.0);
                    break;
                }
                _11768 = ((((_11732 * _11732.w) + (_11742 * _11742.w)) + (_11752 * _11752.w)) + (_11762 * _11762.w)) / float4(_9459);
                break;
            } while(false);
            rw_inpainting_pyramid7.write(_11768, uint2(_2176));
            spdIntermediateR[_1970][_1976] = _11768.x;
            spdIntermediateG[_1970][_1976] = _11768.y;
            spdIntermediateB[_1970][_1976] = _11768.z;
            spdIntermediateA[_1970][_1976] = _11768.w;
            break;
        } while(false);
        do
        {
            if (cbInpaintingPyramid.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float4 _9756 = float4(spdIntermediateR[_1970][_1976], spdIntermediateG[_1970][_1976], spdIntermediateB[_1970][_1976], spdIntermediateA[_1970][_1976]);
            float4 _9769 = spvQuadSwap(_9756, 0u);
            float4 _9771 = spvQuadSwap(_9756, 1u);
            float4 _9773 = spvQuadSwap(_9756, 2u);
            float4 _11769;
            do
            {
                float _9789 = _9769.w;
                float _9791 = _9771.w;
                float _9793 = _9773.w;
                float _9805 = ((spdIntermediateA[_1970][_1976] + _9789) + _9791) + _9793;
                if (_9805 == 0.0)
                {
                    _11769 = float4(0.0);
                    break;
                }
                _11769 = ((((_9756 * spdIntermediateA[_1970][_1976]) + (_9769 * _9789)) + (_9771 * _9791)) + (_9773 * _9793)) / float4(_9805);
                break;
            } while(false);
            bool _9711 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_9711)
            {
                uint _9721 = _1976 / 2u;
                rw_inpainting_pyramid8.write(_11769, uint2(int2(int(_1970 / 2u), int(_9721))));
                uint _9733 = _1970 + (_9721 % 2u);
                spdIntermediateR[_9733][_1976] = _11769.x;
                spdIntermediateG[_9733][_1976] = _11769.y;
                spdIntermediateB[_9733][_1976] = _11769.z;
                spdIntermediateA[_9733][_1976] = _11769.w;
            }
            if (cbInpaintingPyramid.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _9975 = _2161 + (_1976 % 2u);
                float4 _10030 = float4(spdIntermediateR[_9975][_2164], spdIntermediateG[_9975][_2164], spdIntermediateB[_9975][_2164], spdIntermediateA[_9975][_2164]);
                float4 _10043 = spvQuadSwap(_10030, 0u);
                float4 _10045 = spvQuadSwap(_10030, 1u);
                float4 _10047 = spvQuadSwap(_10030, 2u);
                float4 _11783;
                do
                {
                    float _10063 = _10043.w;
                    float _10065 = _10045.w;
                    float _10067 = _10047.w;
                    float _10079 = ((spdIntermediateA[_9975][_2164] + _10063) + _10065) + _10067;
                    if (_10079 == 0.0)
                    {
                        _11783 = float4(0.0);
                        break;
                    }
                    _11783 = ((((_10030 * spdIntermediateA[_9975][_2164]) + (_10043 * _10063)) + (_10045 * _10065)) + (_10047 * _10067)) / float4(_10079);
                    break;
                } while(false);
                if (_9711)
                {
                    uint _9993 = _1976 / 2u;
                    rw_inpainting_pyramid9.write(_11783, uint2(int2(int(_1970 / 2u), int(_9993))));
                    uint _10005 = _2161 + _9993;
                    spdIntermediateR[_10005][_2164] = _11783.x;
                    spdIntermediateG[_10005][_2164] = _11783.y;
                    spdIntermediateB[_10005][_2164] = _11783.z;
                    spdIntermediateA[_10005][_2164] = _11783.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _10248 = _6800 + _1976;
                float4 _10300 = float4(spdIntermediateR[_10248][_6804], spdIntermediateG[_10248][_6804], spdIntermediateB[_10248][_6804], spdIntermediateA[_10248][_6804]);
                float4 _10313 = spvQuadSwap(_10300, 0u);
                float4 _10315 = spvQuadSwap(_10300, 1u);
                float4 _10317 = spvQuadSwap(_10300, 2u);
                float4 _11797;
                do
                {
                    float _10333 = _10313.w;
                    float _10335 = _10315.w;
                    float _10337 = _10317.w;
                    float _10349 = ((spdIntermediateA[_10248][_6804] + _10333) + _10335) + _10337;
                    if (_10349 == 0.0)
                    {
                        _11797 = float4(0.0);
                        break;
                    }
                    _11797 = ((((_10300 * spdIntermediateA[_10248][_6804]) + (_10313 * _10333)) + (_10315 * _10335)) + (_10317 * _10337)) / float4(_10349);
                    break;
                } while(false);
                if (_9711)
                {
                    uint _10263 = _1970 / 2u;
                    rw_inpainting_pyramid10.write(_11797, uint2(int2(int(_10263), int(_1976 / 2u))));
                    uint _10277 = _10263 + _1976;
                    spdIntermediateR[_10277][0u] = _11797.x;
                    spdIntermediateG[_10277][0u] = _11797.y;
                    spdIntermediateB[_10277][0u] = _11797.z;
                    spdIntermediateA[_10277][0u] = _11797.w;
                }
            }
            if (cbInpaintingPyramid.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _10546 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _10559 = spvQuadSwap(_10546, 0u);
                float4 _10561 = spvQuadSwap(_10546, 1u);
                float4 _10563 = spvQuadSwap(_10546, 2u);
                float4 _11811;
                do
                {
                    float _10579 = _10559.w;
                    float _10581 = _10561.w;
                    float _10583 = _10563.w;
                    float _10595 = ((spdIntermediateA[gl_LocalInvocationIndex][0u] + _10579) + _10581) + _10583;
                    if (_10595 == 0.0)
                    {
                        _11811 = float4(0.0);
                        break;
                    }
                    _11811 = ((((_10546 * spdIntermediateA[gl_LocalInvocationIndex][0u]) + (_10559 * _10579)) + (_10561 * _10581)) + (_10563 * _10583)) / float4(_10595);
                    break;
                } while(false);
                if (_9711)
                {
                    rw_inpainting_pyramid11.write(_11811, uint2(int2(0)));
                }
            }
            break;
        } while(false);
        break;
    } while(false);
}

