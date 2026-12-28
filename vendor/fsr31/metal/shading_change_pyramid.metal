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

constant spvUnsafeArray<int2, 5> _1002 = spvUnsafeArray<int2, 5>({ int2(0), int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) });

kernel void main0(volatile device rw_spd_global_atomic& _620 [[buffer(4)]], constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(11)]], constant cbSPD_t& cbSPD [[buffer(12)]], texture2d<float> r_current_luma [[texture(0)]], texture2d<float> r_previous_luma [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_input_exposure [[texture(3)]], texture2d<float, access::write> rw_spd_mip0 [[texture(5)]], texture2d<float, access::write> rw_spd_mip1 [[texture(6)]], texture2d<float, access::write> rw_spd_mip2 [[texture(7)]], texture2d<float, access::write> rw_spd_mip3 [[texture(8)]], texture2d<float, access::write> rw_spd_mip4 [[texture(9)]], texture2d<float, access::read_write> rw_spd_mip5 [[texture(10)]], uint3 gl_WorkGroupID [[threadgroup_position_in_grid]], uint gl_LocalInvocationIndex [[thread_index_in_threadgroup]])
{
    threadgroup uint spdCounter;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateR;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateG;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateB;
    threadgroup spvUnsafeArray<spvUnsafeArray<float, 16>, 16> spdIntermediateA;
    uint2 _2397 = gl_WorkGroupID.xy + cbSPD.workGroupOffset;
    do
    {
        uint _2638;
        uint _2641;
        uint _2439 = gl_LocalInvocationIndex % 64u;
        uint _2447 = insert_bits(extract_bits(_2439, uint(2), uint(3)), _2439, uint(0), uint(1)) + (8u * ((gl_LocalInvocationIndex >> uint(6)) % 2u));
        uint _2453 = insert_bits(extract_bits(_2439, uint(3), uint(3)), extract_bits(_2439, uint(1), uint(2)), uint(0), uint(2)) + (8u * (gl_LocalInvocationIndex >> uint(7)));
        do
        {
            int2 _2636 = int2(_2397 * uint2(64u));
            _2638 = _2447 * 2u;
            int _2639 = int(_2638);
            _2641 = _2453 * 2u;
            int _2642 = int(_2641);
            int2 _2644 = _2636 + int2(_2639, _2642);
            int2 _2648 = int2(_2397 * uint2(32u));
            int _2650 = int(_2447);
            int _2652 = int(_2453);
            uint2 _2656 = uint2(_2644);
            int2 _2971 = int2(float2(_2644));
            int _3020 = cbFSR3Upscaler.iRenderSize.x - 1;
            int _3028 = cbFSR3Upscaler.iRenderSize.y - 1;
            int2 _30745 = int2(max(0, min(_2971.x, _3020)), max(0, min(_2971.y, _3028)));
            float2 _2981 = float2(cbFSR3Upscaler.iRenderSize);
            float2 _2982 = (float2(_30745) + float2(0.5)) / _2981;
            float2 _3111 = cbFSR3Upscaler.fJitter / _2981;
            int2 _3118 = int2(floor((_2982 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27923;
            for (int _29503 = 0; _29503 < 5; )
            {
                int2 _3182 = _3118 + _1002[_29503];
                float4 _3230 = r_input_exposure.read(uint2(int2(0)), 0);
                float _3231 = _3230.x;
                _27923[_29503] = r_current_luma.read(uint2(int2(max(0, min(_3182.x, _3020)), max(0, min(_3182.y, _3028)))), 0).x * ((_3231 == 0.0) ? 1.0 : _3231);
                _27923[_29503] = powr(_27923[_29503], 1.0);
                _27923[_29503] = fast::max(_27923[_29503], 6.099999882280826568603515625e-05);
                _29503++;
                continue;
            }
            float2 _3268 = float2(cbFSR3Upscaler.iPreviousFrameRenderSize);
            float2 _3269 = cbFSR3Upscaler.fPreviousFrameJitter / _3268;
            float2 _3273 = (_2982 + _3269) + r_dilated_motion_vectors.read(uint2(_30745), 0).xy;
            float _3334 = _3273.x;
            bool _3335 = _3334 >= 0.0;
            bool _3341;
            if (_3335)
            {
                _3341 = _3334 <= 1.0;
            }
            else
            {
                _3341 = _3335;
            }
            bool _3353;
            if (_3341)
            {
                float _3344 = _3273.y;
                bool _3345 = _3344 >= 0.0;
                bool _3351;
                if (_3345)
                {
                    _3351 = _3344 <= 1.0;
                }
                else
                {
                    _3351 = _3345;
                }
                _3353 = _3351;
            }
            else
            {
                _3353 = _3341;
            }
            spvUnsafeArray<float, 5> _28645;
            if (_3353)
            {
                int2 _3285 = int2(floor(_3273 * _3268));
                for (int _29504 = 0; _29504 < 5; )
                {
                    int2 _3375 = _3285 + _1002[_29504];
                    float4 _3427 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _3428 = _3427.x;
                    _28645[_29504] = (r_previous_luma.read(uint2(int2(max(0, min(_3375.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_3375.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_3428 == 0.0) ? 1.0 : _3428);
                    _28645[_29504] = powr(_28645[_29504], 1.0);
                    _28645[_29504] = fast::max(_28645[_29504], 6.099999882280826568603515625e-05);
                    _29504++;
                    continue;
                }
            }
            float _29508;
            if (_3353)
            {
                float _3707 = fast::min(_27923[0], _27923[3]);
                float _3712 = fast::max(_27923[0], _27923[3]);
                float _3717 = fast::min(_27923[1], _27923[4]);
                float _3722 = fast::max(_27923[1], _27923[4]);
                float _3727 = fast::min(_3707, _27923[2]);
                float _3732 = fast::max(_3707, _27923[2]);
                float _3737 = fast::min(_3717, _3712);
                float _3742 = fast::max(_3717, _3712);
                float _3752 = fast::max(_3727, _3737);
                float _3757 = fast::min(_3732, _3722);
                float _3762 = fast::max(_3732, _3722);
                float _3772 = fast::max(_3752, _3757);
                float _3777 = fast::min(_3742, _3762);
                spvUnsafeArray<float, 5> _28628 = spvUnsafeArray<float, 5>({ fast::min(_3727, _3737), fast::min(_3752, _3757), fast::min(_3772, _3777), fast::max(_3772, _3777), fast::max(_3742, _3762) });
                spvUnsafeArray<float, 5> _27935 = _28628;
                float _3960 = fast::min(_28645[0], _28645[3]);
                float _3965 = fast::max(_28645[0], _28645[3]);
                float _3970 = fast::min(_28645[1], _28645[4]);
                float _3975 = fast::max(_28645[1], _28645[4]);
                float _3980 = fast::min(_3960, _28645[2]);
                float _3985 = fast::max(_3960, _28645[2]);
                float _3990 = fast::min(_3970, _3965);
                float _3995 = fast::max(_3970, _3965);
                float _4005 = fast::max(_3980, _3990);
                float _4010 = fast::min(_3985, _3975);
                float _4015 = fast::max(_3985, _3975);
                float _4025 = fast::max(_4005, _4010);
                float _4030 = fast::min(_3995, _4015);
                spvUnsafeArray<float, 5> _28644 = spvUnsafeArray<float, 5>({ fast::min(_3980, _3990), fast::min(_4005, _4010), fast::min(_4025, _4030), fast::max(_4025, _4030), fast::max(_3995, _4015) });
                spvUnsafeArray<float, 5> _27942 = _28644;
                float _29507;
                if (fast::min(_27935[4], _27942[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29506;
                    _29506 = 65503.0;
                    float _30491;
                    int _30729;
                    int _30730;
                    for (int _29505 = 0, _30479 = 0, _30480 = 0; (_29505 < 5) && (_29506 < 65504.0); _30480 = _30730, _30479 = _30729, _29506 = _30491, _29505++)
                    {
                        float _3484 = _27935[_30479] - _27942[_30480];
                        if (abs(_3484) > 6.099999882280826568603515625e-05)
                        {
                            float _4073 = fast::max(_27935[_30479], _27942[_30480]);
                            float _30481;
                            if (_4073 != 0.0)
                            {
                                _30481 = fast::min(_27935[_30479], _27942[_30480]) / _4073;
                            }
                            else
                            {
                                _30481 = 0.0;
                            }
                            float _3499 = sign(_3484) * (1.0 - _30481);
                            int _3517 = _30479 + int(_27935[_30479] < _27942[_30480]);
                            _30730 = _30480 + int(_27935[_3517] >= _27942[_30480]);
                            _30729 = _3517;
                            _30491 = (abs(_3499) < abs(_29506)) ? _3499 : _29506;
                        }
                        else
                        {
                            _30730 = _30480;
                            _30729 = _30479;
                            _30491 = 65504.0;
                        }
                    }
                    _29507 = _29506;
                }
                else
                {
                    _29507 = 65503.0;
                }
                _29508 = _29507 * float(_29507 < 65503.0);
            }
            else
            {
                _29508 = 0.0;
            }
            float4 _28944 = float4(0.0);
            _28944.x = _29508;
            float _29515;
            if (_29508 != 0.0)
            {
                _29515 = sign(_29508);
            }
            else
            {
                _29515 = 0.0;
            }
            _28944.y = _29515;
            _28944.z = 1.0;
            int2 _4095 = int2(float2(int2(_2656 + uint2(0u, 1u))));
            int2 _30746 = int2(max(0, min(_4095.x, _3020)), max(0, min(_4095.y, _3028)));
            float2 _4106 = (float2(_30746) + float2(0.5)) / _2981;
            int2 _4242 = int2(floor((_4106 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27771;
            for (int _29517 = 0; _29517 < 5; )
            {
                int2 _4306 = _4242 + _1002[_29517];
                float4 _4354 = r_input_exposure.read(uint2(int2(0)), 0);
                float _4355 = _4354.x;
                _27771[_29517] = r_current_luma.read(uint2(int2(max(0, min(_4306.x, _3020)), max(0, min(_4306.y, _3028)))), 0).x * ((_4355 == 0.0) ? 1.0 : _4355);
                _27771[_29517] = powr(_27771[_29517], 1.0);
                _27771[_29517] = fast::max(_27771[_29517], 6.099999882280826568603515625e-05);
                _29517++;
                continue;
            }
            float2 _4397 = (_4106 + _3269) + r_dilated_motion_vectors.read(uint2(_30746), 0).xy;
            float _4458 = _4397.x;
            bool _4459 = _4458 >= 0.0;
            bool _4465;
            if (_4459)
            {
                _4465 = _4458 <= 1.0;
            }
            else
            {
                _4465 = _4459;
            }
            bool _4477;
            if (_4465)
            {
                float _4468 = _4397.y;
                bool _4469 = _4468 >= 0.0;
                bool _4475;
                if (_4469)
                {
                    _4475 = _4468 <= 1.0;
                }
                else
                {
                    _4475 = _4469;
                }
                _4477 = _4475;
            }
            else
            {
                _4477 = _4465;
            }
            spvUnsafeArray<float, 5> _28601;
            if (_4477)
            {
                int2 _4409 = int2(floor(_4397 * _3268));
                for (int _29518 = 0; _29518 < 5; )
                {
                    int2 _4499 = _4409 + _1002[_29518];
                    float4 _4551 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _4552 = _4551.x;
                    _28601[_29518] = (r_previous_luma.read(uint2(int2(max(0, min(_4499.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_4499.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_4552 == 0.0) ? 1.0 : _4552);
                    _28601[_29518] = powr(_28601[_29518], 1.0);
                    _28601[_29518] = fast::max(_28601[_29518], 6.099999882280826568603515625e-05);
                    _29518++;
                    continue;
                }
            }
            float _29522;
            if (_4477)
            {
                float _4831 = fast::min(_27771[0], _27771[3]);
                float _4836 = fast::max(_27771[0], _27771[3]);
                float _4841 = fast::min(_27771[1], _27771[4]);
                float _4846 = fast::max(_27771[1], _27771[4]);
                float _4851 = fast::min(_4831, _27771[2]);
                float _4856 = fast::max(_4831, _27771[2]);
                float _4861 = fast::min(_4841, _4836);
                float _4866 = fast::max(_4841, _4836);
                float _4876 = fast::max(_4851, _4861);
                float _4881 = fast::min(_4856, _4846);
                float _4886 = fast::max(_4856, _4846);
                float _4896 = fast::max(_4876, _4881);
                float _4901 = fast::min(_4866, _4886);
                spvUnsafeArray<float, 5> _28584 = spvUnsafeArray<float, 5>({ fast::min(_4851, _4861), fast::min(_4876, _4881), fast::min(_4896, _4901), fast::max(_4896, _4901), fast::max(_4866, _4886) });
                spvUnsafeArray<float, 5> _27783 = _28584;
                float _5084 = fast::min(_28601[0], _28601[3]);
                float _5089 = fast::max(_28601[0], _28601[3]);
                float _5094 = fast::min(_28601[1], _28601[4]);
                float _5099 = fast::max(_28601[1], _28601[4]);
                float _5104 = fast::min(_5084, _28601[2]);
                float _5109 = fast::max(_5084, _28601[2]);
                float _5114 = fast::min(_5094, _5089);
                float _5119 = fast::max(_5094, _5089);
                float _5129 = fast::max(_5104, _5114);
                float _5134 = fast::min(_5109, _5099);
                float _5139 = fast::max(_5109, _5099);
                float _5149 = fast::max(_5129, _5134);
                float _5154 = fast::min(_5119, _5139);
                spvUnsafeArray<float, 5> _28600 = spvUnsafeArray<float, 5>({ fast::min(_5104, _5114), fast::min(_5129, _5134), fast::min(_5149, _5154), fast::max(_5149, _5154), fast::max(_5119, _5139) });
                spvUnsafeArray<float, 5> _27790 = _28600;
                float _29521;
                if (fast::min(_27783[4], _27790[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29520;
                    _29520 = 65503.0;
                    float _30494;
                    int _30727;
                    int _30728;
                    for (int _29519 = 0, _30467 = 0, _30468 = 0; (_29519 < 5) && (_29520 < 65504.0); _30468 = _30728, _30467 = _30727, _29520 = _30494, _29519++)
                    {
                        float _4608 = _27783[_30467] - _27790[_30468];
                        if (abs(_4608) > 6.099999882280826568603515625e-05)
                        {
                            float _5197 = fast::max(_27783[_30467], _27790[_30468]);
                            float _30469;
                            if (_5197 != 0.0)
                            {
                                _30469 = fast::min(_27783[_30467], _27790[_30468]) / _5197;
                            }
                            else
                            {
                                _30469 = 0.0;
                            }
                            float _4623 = sign(_4608) * (1.0 - _30469);
                            int _4641 = _30467 + int(_27783[_30467] < _27790[_30468]);
                            _30728 = _30468 + int(_27783[_4641] >= _27790[_30468]);
                            _30727 = _4641;
                            _30494 = (abs(_4623) < abs(_29520)) ? _4623 : _29520;
                        }
                        else
                        {
                            _30728 = _30468;
                            _30727 = _30467;
                            _30494 = 65504.0;
                        }
                    }
                    _29521 = _29520;
                }
                else
                {
                    _29521 = 65503.0;
                }
                _29522 = _29521 * float(_29521 < 65503.0);
            }
            else
            {
                _29522 = 0.0;
            }
            float4 _28978 = float4(0.0);
            _28978.x = _29522;
            float _29529;
            if (_29522 != 0.0)
            {
                _29529 = sign(_29522);
            }
            else
            {
                _29529 = 0.0;
            }
            _28978.y = _29529;
            _28978.z = 1.0;
            int2 _5219 = int2(float2(int2(_2656 + uint2(1u, 0u))));
            int2 _30747 = int2(max(0, min(_5219.x, _3020)), max(0, min(_5219.y, _3028)));
            float2 _5230 = (float2(_30747) + float2(0.5)) / _2981;
            int2 _5366 = int2(floor((_5230 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27619;
            for (int _29531 = 0; _29531 < 5; )
            {
                int2 _5430 = _5366 + _1002[_29531];
                float4 _5478 = r_input_exposure.read(uint2(int2(0)), 0);
                float _5479 = _5478.x;
                _27619[_29531] = r_current_luma.read(uint2(int2(max(0, min(_5430.x, _3020)), max(0, min(_5430.y, _3028)))), 0).x * ((_5479 == 0.0) ? 1.0 : _5479);
                _27619[_29531] = powr(_27619[_29531], 1.0);
                _27619[_29531] = fast::max(_27619[_29531], 6.099999882280826568603515625e-05);
                _29531++;
                continue;
            }
            float2 _5521 = (_5230 + _3269) + r_dilated_motion_vectors.read(uint2(_30747), 0).xy;
            float _5582 = _5521.x;
            bool _5583 = _5582 >= 0.0;
            bool _5589;
            if (_5583)
            {
                _5589 = _5582 <= 1.0;
            }
            else
            {
                _5589 = _5583;
            }
            bool _5601;
            if (_5589)
            {
                float _5592 = _5521.y;
                bool _5593 = _5592 >= 0.0;
                bool _5599;
                if (_5593)
                {
                    _5599 = _5592 <= 1.0;
                }
                else
                {
                    _5599 = _5593;
                }
                _5601 = _5599;
            }
            else
            {
                _5601 = _5589;
            }
            spvUnsafeArray<float, 5> _28557;
            if (_5601)
            {
                int2 _5533 = int2(floor(_5521 * _3268));
                for (int _29532 = 0; _29532 < 5; )
                {
                    int2 _5623 = _5533 + _1002[_29532];
                    float4 _5675 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _5676 = _5675.x;
                    _28557[_29532] = (r_previous_luma.read(uint2(int2(max(0, min(_5623.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_5623.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_5676 == 0.0) ? 1.0 : _5676);
                    _28557[_29532] = powr(_28557[_29532], 1.0);
                    _28557[_29532] = fast::max(_28557[_29532], 6.099999882280826568603515625e-05);
                    _29532++;
                    continue;
                }
            }
            float _29536;
            if (_5601)
            {
                float _5955 = fast::min(_27619[0], _27619[3]);
                float _5960 = fast::max(_27619[0], _27619[3]);
                float _5965 = fast::min(_27619[1], _27619[4]);
                float _5970 = fast::max(_27619[1], _27619[4]);
                float _5975 = fast::min(_5955, _27619[2]);
                float _5980 = fast::max(_5955, _27619[2]);
                float _5985 = fast::min(_5965, _5960);
                float _5990 = fast::max(_5965, _5960);
                float _6000 = fast::max(_5975, _5985);
                float _6005 = fast::min(_5980, _5970);
                float _6010 = fast::max(_5980, _5970);
                float _6020 = fast::max(_6000, _6005);
                float _6025 = fast::min(_5990, _6010);
                spvUnsafeArray<float, 5> _28540 = spvUnsafeArray<float, 5>({ fast::min(_5975, _5985), fast::min(_6000, _6005), fast::min(_6020, _6025), fast::max(_6020, _6025), fast::max(_5990, _6010) });
                spvUnsafeArray<float, 5> _27631 = _28540;
                float _6208 = fast::min(_28557[0], _28557[3]);
                float _6213 = fast::max(_28557[0], _28557[3]);
                float _6218 = fast::min(_28557[1], _28557[4]);
                float _6223 = fast::max(_28557[1], _28557[4]);
                float _6228 = fast::min(_6208, _28557[2]);
                float _6233 = fast::max(_6208, _28557[2]);
                float _6238 = fast::min(_6218, _6213);
                float _6243 = fast::max(_6218, _6213);
                float _6253 = fast::max(_6228, _6238);
                float _6258 = fast::min(_6233, _6223);
                float _6263 = fast::max(_6233, _6223);
                float _6273 = fast::max(_6253, _6258);
                float _6278 = fast::min(_6243, _6263);
                spvUnsafeArray<float, 5> _28556 = spvUnsafeArray<float, 5>({ fast::min(_6228, _6238), fast::min(_6253, _6258), fast::min(_6273, _6278), fast::max(_6273, _6278), fast::max(_6243, _6263) });
                spvUnsafeArray<float, 5> _27638 = _28556;
                float _29535;
                if (fast::min(_27631[4], _27638[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29534;
                    _29534 = 65503.0;
                    float _30497;
                    int _30725;
                    int _30726;
                    for (int _29533 = 0, _30455 = 0, _30456 = 0; (_29533 < 5) && (_29534 < 65504.0); _30456 = _30726, _30455 = _30725, _29534 = _30497, _29533++)
                    {
                        float _5732 = _27631[_30455] - _27638[_30456];
                        if (abs(_5732) > 6.099999882280826568603515625e-05)
                        {
                            float _6321 = fast::max(_27631[_30455], _27638[_30456]);
                            float _30457;
                            if (_6321 != 0.0)
                            {
                                _30457 = fast::min(_27631[_30455], _27638[_30456]) / _6321;
                            }
                            else
                            {
                                _30457 = 0.0;
                            }
                            float _5747 = sign(_5732) * (1.0 - _30457);
                            int _5765 = _30455 + int(_27631[_30455] < _27638[_30456]);
                            _30726 = _30456 + int(_27631[_5765] >= _27638[_30456]);
                            _30725 = _5765;
                            _30497 = (abs(_5747) < abs(_29534)) ? _5747 : _29534;
                        }
                        else
                        {
                            _30726 = _30456;
                            _30725 = _30455;
                            _30497 = 65504.0;
                        }
                    }
                    _29535 = _29534;
                }
                else
                {
                    _29535 = 65503.0;
                }
                _29536 = _29535 * float(_29535 < 65503.0);
            }
            else
            {
                _29536 = 0.0;
            }
            float4 _29012 = float4(0.0);
            _29012.x = _29536;
            float _29543;
            if (_29536 != 0.0)
            {
                _29543 = sign(_29536);
            }
            else
            {
                _29543 = 0.0;
            }
            _29012.y = _29543;
            _29012.z = 1.0;
            int2 _6343 = int2(float2(int2(_2656 + uint2(1u))));
            int2 _30748 = int2(max(0, min(_6343.x, _3020)), max(0, min(_6343.y, _3028)));
            float2 _6354 = (float2(_30748) + float2(0.5)) / _2981;
            int2 _6490 = int2(floor((_6354 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27467;
            for (int _29545 = 0; _29545 < 5; )
            {
                int2 _6554 = _6490 + _1002[_29545];
                float4 _6602 = r_input_exposure.read(uint2(int2(0)), 0);
                float _6603 = _6602.x;
                _27467[_29545] = r_current_luma.read(uint2(int2(max(0, min(_6554.x, _3020)), max(0, min(_6554.y, _3028)))), 0).x * ((_6603 == 0.0) ? 1.0 : _6603);
                _27467[_29545] = powr(_27467[_29545], 1.0);
                _27467[_29545] = fast::max(_27467[_29545], 6.099999882280826568603515625e-05);
                _29545++;
                continue;
            }
            float2 _6645 = (_6354 + _3269) + r_dilated_motion_vectors.read(uint2(_30748), 0).xy;
            float _6706 = _6645.x;
            bool _6707 = _6706 >= 0.0;
            bool _6713;
            if (_6707)
            {
                _6713 = _6706 <= 1.0;
            }
            else
            {
                _6713 = _6707;
            }
            bool _6725;
            if (_6713)
            {
                float _6716 = _6645.y;
                bool _6717 = _6716 >= 0.0;
                bool _6723;
                if (_6717)
                {
                    _6723 = _6716 <= 1.0;
                }
                else
                {
                    _6723 = _6717;
                }
                _6725 = _6723;
            }
            else
            {
                _6725 = _6713;
            }
            spvUnsafeArray<float, 5> _28513;
            if (_6725)
            {
                int2 _6657 = int2(floor(_6645 * _3268));
                for (int _29546 = 0; _29546 < 5; )
                {
                    int2 _6747 = _6657 + _1002[_29546];
                    float4 _6799 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _6800 = _6799.x;
                    _28513[_29546] = (r_previous_luma.read(uint2(int2(max(0, min(_6747.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_6747.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_6800 == 0.0) ? 1.0 : _6800);
                    _28513[_29546] = powr(_28513[_29546], 1.0);
                    _28513[_29546] = fast::max(_28513[_29546], 6.099999882280826568603515625e-05);
                    _29546++;
                    continue;
                }
            }
            float _29550;
            if (_6725)
            {
                float _7079 = fast::min(_27467[0], _27467[3]);
                float _7084 = fast::max(_27467[0], _27467[3]);
                float _7089 = fast::min(_27467[1], _27467[4]);
                float _7094 = fast::max(_27467[1], _27467[4]);
                float _7099 = fast::min(_7079, _27467[2]);
                float _7104 = fast::max(_7079, _27467[2]);
                float _7109 = fast::min(_7089, _7084);
                float _7114 = fast::max(_7089, _7084);
                float _7124 = fast::max(_7099, _7109);
                float _7129 = fast::min(_7104, _7094);
                float _7134 = fast::max(_7104, _7094);
                float _7144 = fast::max(_7124, _7129);
                float _7149 = fast::min(_7114, _7134);
                spvUnsafeArray<float, 5> _28496 = spvUnsafeArray<float, 5>({ fast::min(_7099, _7109), fast::min(_7124, _7129), fast::min(_7144, _7149), fast::max(_7144, _7149), fast::max(_7114, _7134) });
                spvUnsafeArray<float, 5> _27479 = _28496;
                float _7332 = fast::min(_28513[0], _28513[3]);
                float _7337 = fast::max(_28513[0], _28513[3]);
                float _7342 = fast::min(_28513[1], _28513[4]);
                float _7347 = fast::max(_28513[1], _28513[4]);
                float _7352 = fast::min(_7332, _28513[2]);
                float _7357 = fast::max(_7332, _28513[2]);
                float _7362 = fast::min(_7342, _7337);
                float _7367 = fast::max(_7342, _7337);
                float _7377 = fast::max(_7352, _7362);
                float _7382 = fast::min(_7357, _7347);
                float _7387 = fast::max(_7357, _7347);
                float _7397 = fast::max(_7377, _7382);
                float _7402 = fast::min(_7367, _7387);
                spvUnsafeArray<float, 5> _28512 = spvUnsafeArray<float, 5>({ fast::min(_7352, _7362), fast::min(_7377, _7382), fast::min(_7397, _7402), fast::max(_7397, _7402), fast::max(_7367, _7387) });
                spvUnsafeArray<float, 5> _27486 = _28512;
                float _29549;
                if (fast::min(_27479[4], _27486[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29548;
                    _29548 = 65503.0;
                    float _30500;
                    int _30723;
                    int _30724;
                    for (int _29547 = 0, _30443 = 0, _30444 = 0; (_29547 < 5) && (_29548 < 65504.0); _30444 = _30724, _30443 = _30723, _29548 = _30500, _29547++)
                    {
                        float _6856 = _27479[_30443] - _27486[_30444];
                        if (abs(_6856) > 6.099999882280826568603515625e-05)
                        {
                            float _7445 = fast::max(_27479[_30443], _27486[_30444]);
                            float _30445;
                            if (_7445 != 0.0)
                            {
                                _30445 = fast::min(_27479[_30443], _27486[_30444]) / _7445;
                            }
                            else
                            {
                                _30445 = 0.0;
                            }
                            float _6871 = sign(_6856) * (1.0 - _30445);
                            int _6889 = _30443 + int(_27479[_30443] < _27486[_30444]);
                            _30724 = _30444 + int(_27479[_6889] >= _27486[_30444]);
                            _30723 = _6889;
                            _30500 = (abs(_6871) < abs(_29548)) ? _6871 : _29548;
                        }
                        else
                        {
                            _30724 = _30444;
                            _30723 = _30443;
                            _30500 = 65504.0;
                        }
                    }
                    _29549 = _29548;
                }
                else
                {
                    _29549 = 65503.0;
                }
                _29550 = _29549 * float(_29549 < 65503.0);
            }
            else
            {
                _29550 = 0.0;
            }
            float4 _29046 = float4(0.0);
            _29046.x = _29550;
            float _29557;
            if (_29550 != 0.0)
            {
                _29557 = sign(_29550);
            }
            else
            {
                _29557 = 0.0;
            }
            _29046.y = _29557;
            _29046.z = 1.0;
            float4 _7460 = (((_28944 + _28978) + _29012) + _29046) * 0.25;
            rw_spd_mip0.write(float4(_7460.xy, 0.0, 0.0), uint2((_2648 + int2(_2650, _2652))));
            int _2672 = int(_2638 + 32u);
            int2 _2677 = _2636 + int2(_2672, _2642);
            int _2684 = int(_2447 + 16u);
            uint2 _2690 = uint2(_2677);
            int2 _7611 = int2(float2(_2677));
            int2 _30749 = int2(max(0, min(_7611.x, _3020)), max(0, min(_7611.y, _3028)));
            float2 _7622 = (float2(_30749) + float2(0.5)) / _2981;
            int2 _7758 = int2(floor((_7622 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27315;
            for (int _29599 = 0; _29599 < 5; )
            {
                int2 _7822 = _7758 + _1002[_29599];
                float4 _7870 = r_input_exposure.read(uint2(int2(0)), 0);
                float _7871 = _7870.x;
                _27315[_29599] = r_current_luma.read(uint2(int2(max(0, min(_7822.x, _3020)), max(0, min(_7822.y, _3028)))), 0).x * ((_7871 == 0.0) ? 1.0 : _7871);
                _27315[_29599] = powr(_27315[_29599], 1.0);
                _27315[_29599] = fast::max(_27315[_29599], 6.099999882280826568603515625e-05);
                _29599++;
                continue;
            }
            float2 _7913 = (_7622 + _3269) + r_dilated_motion_vectors.read(uint2(_30749), 0).xy;
            float _7974 = _7913.x;
            bool _7975 = _7974 >= 0.0;
            bool _7981;
            if (_7975)
            {
                _7981 = _7974 <= 1.0;
            }
            else
            {
                _7981 = _7975;
            }
            bool _7993;
            if (_7981)
            {
                float _7984 = _7913.y;
                bool _7985 = _7984 >= 0.0;
                bool _7991;
                if (_7985)
                {
                    _7991 = _7984 <= 1.0;
                }
                else
                {
                    _7991 = _7985;
                }
                _7993 = _7991;
            }
            else
            {
                _7993 = _7981;
            }
            spvUnsafeArray<float, 5> _28469;
            if (_7993)
            {
                int2 _7925 = int2(floor(_7913 * _3268));
                for (int _29600 = 0; _29600 < 5; )
                {
                    int2 _8015 = _7925 + _1002[_29600];
                    float4 _8067 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _8068 = _8067.x;
                    _28469[_29600] = (r_previous_luma.read(uint2(int2(max(0, min(_8015.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_8015.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_8068 == 0.0) ? 1.0 : _8068);
                    _28469[_29600] = powr(_28469[_29600], 1.0);
                    _28469[_29600] = fast::max(_28469[_29600], 6.099999882280826568603515625e-05);
                    _29600++;
                    continue;
                }
            }
            float _29604;
            if (_7993)
            {
                float _8347 = fast::min(_27315[0], _27315[3]);
                float _8352 = fast::max(_27315[0], _27315[3]);
                float _8357 = fast::min(_27315[1], _27315[4]);
                float _8362 = fast::max(_27315[1], _27315[4]);
                float _8367 = fast::min(_8347, _27315[2]);
                float _8372 = fast::max(_8347, _27315[2]);
                float _8377 = fast::min(_8357, _8352);
                float _8382 = fast::max(_8357, _8352);
                float _8392 = fast::max(_8367, _8377);
                float _8397 = fast::min(_8372, _8362);
                float _8402 = fast::max(_8372, _8362);
                float _8412 = fast::max(_8392, _8397);
                float _8417 = fast::min(_8382, _8402);
                spvUnsafeArray<float, 5> _28452 = spvUnsafeArray<float, 5>({ fast::min(_8367, _8377), fast::min(_8392, _8397), fast::min(_8412, _8417), fast::max(_8412, _8417), fast::max(_8382, _8402) });
                spvUnsafeArray<float, 5> _27327 = _28452;
                float _8600 = fast::min(_28469[0], _28469[3]);
                float _8605 = fast::max(_28469[0], _28469[3]);
                float _8610 = fast::min(_28469[1], _28469[4]);
                float _8615 = fast::max(_28469[1], _28469[4]);
                float _8620 = fast::min(_8600, _28469[2]);
                float _8625 = fast::max(_8600, _28469[2]);
                float _8630 = fast::min(_8610, _8605);
                float _8635 = fast::max(_8610, _8605);
                float _8645 = fast::max(_8620, _8630);
                float _8650 = fast::min(_8625, _8615);
                float _8655 = fast::max(_8625, _8615);
                float _8665 = fast::max(_8645, _8650);
                float _8670 = fast::min(_8635, _8655);
                spvUnsafeArray<float, 5> _28468 = spvUnsafeArray<float, 5>({ fast::min(_8620, _8630), fast::min(_8645, _8650), fast::min(_8665, _8670), fast::max(_8665, _8670), fast::max(_8635, _8655) });
                spvUnsafeArray<float, 5> _27334 = _28468;
                float _29603;
                if (fast::min(_27327[4], _27334[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29602;
                    _29602 = 65503.0;
                    float _30519;
                    int _30721;
                    int _30722;
                    for (int _29601 = 0, _30431 = 0, _30432 = 0; (_29601 < 5) && (_29602 < 65504.0); _30432 = _30722, _30431 = _30721, _29602 = _30519, _29601++)
                    {
                        float _8124 = _27327[_30431] - _27334[_30432];
                        if (abs(_8124) > 6.099999882280826568603515625e-05)
                        {
                            float _8713 = fast::max(_27327[_30431], _27334[_30432]);
                            float _30433;
                            if (_8713 != 0.0)
                            {
                                _30433 = fast::min(_27327[_30431], _27334[_30432]) / _8713;
                            }
                            else
                            {
                                _30433 = 0.0;
                            }
                            float _8139 = sign(_8124) * (1.0 - _30433);
                            int _8157 = _30431 + int(_27327[_30431] < _27334[_30432]);
                            _30722 = _30432 + int(_27327[_8157] >= _27334[_30432]);
                            _30721 = _8157;
                            _30519 = (abs(_8139) < abs(_29602)) ? _8139 : _29602;
                        }
                        else
                        {
                            _30722 = _30432;
                            _30721 = _30431;
                            _30519 = 65504.0;
                        }
                    }
                    _29603 = _29602;
                }
                else
                {
                    _29603 = 65503.0;
                }
                _29604 = _29603 * float(_29603 < 65503.0);
            }
            else
            {
                _29604 = 0.0;
            }
            float4 _29080 = float4(0.0);
            _29080.x = _29604;
            float _29611;
            if (_29604 != 0.0)
            {
                _29611 = sign(_29604);
            }
            else
            {
                _29611 = 0.0;
            }
            _29080.y = _29611;
            _29080.z = 1.0;
            int2 _8735 = int2(float2(int2(_2690 + uint2(0u, 1u))));
            int2 _30750 = int2(max(0, min(_8735.x, _3020)), max(0, min(_8735.y, _3028)));
            float2 _8746 = (float2(_30750) + float2(0.5)) / _2981;
            int2 _8882 = int2(floor((_8746 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27163;
            for (int _29613 = 0; _29613 < 5; )
            {
                int2 _8946 = _8882 + _1002[_29613];
                float4 _8994 = r_input_exposure.read(uint2(int2(0)), 0);
                float _8995 = _8994.x;
                _27163[_29613] = r_current_luma.read(uint2(int2(max(0, min(_8946.x, _3020)), max(0, min(_8946.y, _3028)))), 0).x * ((_8995 == 0.0) ? 1.0 : _8995);
                _27163[_29613] = powr(_27163[_29613], 1.0);
                _27163[_29613] = fast::max(_27163[_29613], 6.099999882280826568603515625e-05);
                _29613++;
                continue;
            }
            float2 _9037 = (_8746 + _3269) + r_dilated_motion_vectors.read(uint2(_30750), 0).xy;
            float _9098 = _9037.x;
            bool _9099 = _9098 >= 0.0;
            bool _9105;
            if (_9099)
            {
                _9105 = _9098 <= 1.0;
            }
            else
            {
                _9105 = _9099;
            }
            bool _9117;
            if (_9105)
            {
                float _9108 = _9037.y;
                bool _9109 = _9108 >= 0.0;
                bool _9115;
                if (_9109)
                {
                    _9115 = _9108 <= 1.0;
                }
                else
                {
                    _9115 = _9109;
                }
                _9117 = _9115;
            }
            else
            {
                _9117 = _9105;
            }
            spvUnsafeArray<float, 5> _28425;
            if (_9117)
            {
                int2 _9049 = int2(floor(_9037 * _3268));
                for (int _29614 = 0; _29614 < 5; )
                {
                    int2 _9139 = _9049 + _1002[_29614];
                    float4 _9191 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _9192 = _9191.x;
                    _28425[_29614] = (r_previous_luma.read(uint2(int2(max(0, min(_9139.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_9139.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_9192 == 0.0) ? 1.0 : _9192);
                    _28425[_29614] = powr(_28425[_29614], 1.0);
                    _28425[_29614] = fast::max(_28425[_29614], 6.099999882280826568603515625e-05);
                    _29614++;
                    continue;
                }
            }
            float _29618;
            if (_9117)
            {
                float _9471 = fast::min(_27163[0], _27163[3]);
                float _9476 = fast::max(_27163[0], _27163[3]);
                float _9481 = fast::min(_27163[1], _27163[4]);
                float _9486 = fast::max(_27163[1], _27163[4]);
                float _9491 = fast::min(_9471, _27163[2]);
                float _9496 = fast::max(_9471, _27163[2]);
                float _9501 = fast::min(_9481, _9476);
                float _9506 = fast::max(_9481, _9476);
                float _9516 = fast::max(_9491, _9501);
                float _9521 = fast::min(_9496, _9486);
                float _9526 = fast::max(_9496, _9486);
                float _9536 = fast::max(_9516, _9521);
                float _9541 = fast::min(_9506, _9526);
                spvUnsafeArray<float, 5> _28408 = spvUnsafeArray<float, 5>({ fast::min(_9491, _9501), fast::min(_9516, _9521), fast::min(_9536, _9541), fast::max(_9536, _9541), fast::max(_9506, _9526) });
                spvUnsafeArray<float, 5> _27175 = _28408;
                float _9724 = fast::min(_28425[0], _28425[3]);
                float _9729 = fast::max(_28425[0], _28425[3]);
                float _9734 = fast::min(_28425[1], _28425[4]);
                float _9739 = fast::max(_28425[1], _28425[4]);
                float _9744 = fast::min(_9724, _28425[2]);
                float _9749 = fast::max(_9724, _28425[2]);
                float _9754 = fast::min(_9734, _9729);
                float _9759 = fast::max(_9734, _9729);
                float _9769 = fast::max(_9744, _9754);
                float _9774 = fast::min(_9749, _9739);
                float _9779 = fast::max(_9749, _9739);
                float _9789 = fast::max(_9769, _9774);
                float _9794 = fast::min(_9759, _9779);
                spvUnsafeArray<float, 5> _28424 = spvUnsafeArray<float, 5>({ fast::min(_9744, _9754), fast::min(_9769, _9774), fast::min(_9789, _9794), fast::max(_9789, _9794), fast::max(_9759, _9779) });
                spvUnsafeArray<float, 5> _27182 = _28424;
                float _29617;
                if (fast::min(_27175[4], _27182[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29616;
                    _29616 = 65503.0;
                    float _30522;
                    int _30719;
                    int _30720;
                    for (int _29615 = 0, _30419 = 0, _30420 = 0; (_29615 < 5) && (_29616 < 65504.0); _30420 = _30720, _30419 = _30719, _29616 = _30522, _29615++)
                    {
                        float _9248 = _27175[_30419] - _27182[_30420];
                        if (abs(_9248) > 6.099999882280826568603515625e-05)
                        {
                            float _9837 = fast::max(_27175[_30419], _27182[_30420]);
                            float _30421;
                            if (_9837 != 0.0)
                            {
                                _30421 = fast::min(_27175[_30419], _27182[_30420]) / _9837;
                            }
                            else
                            {
                                _30421 = 0.0;
                            }
                            float _9263 = sign(_9248) * (1.0 - _30421);
                            int _9281 = _30419 + int(_27175[_30419] < _27182[_30420]);
                            _30720 = _30420 + int(_27175[_9281] >= _27182[_30420]);
                            _30719 = _9281;
                            _30522 = (abs(_9263) < abs(_29616)) ? _9263 : _29616;
                        }
                        else
                        {
                            _30720 = _30420;
                            _30719 = _30419;
                            _30522 = 65504.0;
                        }
                    }
                    _29617 = _29616;
                }
                else
                {
                    _29617 = 65503.0;
                }
                _29618 = _29617 * float(_29617 < 65503.0);
            }
            else
            {
                _29618 = 0.0;
            }
            float4 _29114 = float4(0.0);
            _29114.x = _29618;
            float _29625;
            if (_29618 != 0.0)
            {
                _29625 = sign(_29618);
            }
            else
            {
                _29625 = 0.0;
            }
            _29114.y = _29625;
            _29114.z = 1.0;
            int2 _9859 = int2(float2(int2(_2690 + uint2(1u, 0u))));
            int2 _30751 = int2(max(0, min(_9859.x, _3020)), max(0, min(_9859.y, _3028)));
            float2 _9870 = (float2(_30751) + float2(0.5)) / _2981;
            int2 _10006 = int2(floor((_9870 + _3111) * _2981));
            spvUnsafeArray<float, 5> _27011;
            for (int _29627 = 0; _29627 < 5; )
            {
                int2 _10070 = _10006 + _1002[_29627];
                float4 _10118 = r_input_exposure.read(uint2(int2(0)), 0);
                float _10119 = _10118.x;
                _27011[_29627] = r_current_luma.read(uint2(int2(max(0, min(_10070.x, _3020)), max(0, min(_10070.y, _3028)))), 0).x * ((_10119 == 0.0) ? 1.0 : _10119);
                _27011[_29627] = powr(_27011[_29627], 1.0);
                _27011[_29627] = fast::max(_27011[_29627], 6.099999882280826568603515625e-05);
                _29627++;
                continue;
            }
            float2 _10161 = (_9870 + _3269) + r_dilated_motion_vectors.read(uint2(_30751), 0).xy;
            float _10222 = _10161.x;
            bool _10223 = _10222 >= 0.0;
            bool _10229;
            if (_10223)
            {
                _10229 = _10222 <= 1.0;
            }
            else
            {
                _10229 = _10223;
            }
            bool _10241;
            if (_10229)
            {
                float _10232 = _10161.y;
                bool _10233 = _10232 >= 0.0;
                bool _10239;
                if (_10233)
                {
                    _10239 = _10232 <= 1.0;
                }
                else
                {
                    _10239 = _10233;
                }
                _10241 = _10239;
            }
            else
            {
                _10241 = _10229;
            }
            spvUnsafeArray<float, 5> _28381;
            if (_10241)
            {
                int2 _10173 = int2(floor(_10161 * _3268));
                for (int _29628 = 0; _29628 < 5; )
                {
                    int2 _10263 = _10173 + _1002[_29628];
                    float4 _10315 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _10316 = _10315.x;
                    _28381[_29628] = (r_previous_luma.read(uint2(int2(max(0, min(_10263.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_10263.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_10316 == 0.0) ? 1.0 : _10316);
                    _28381[_29628] = powr(_28381[_29628], 1.0);
                    _28381[_29628] = fast::max(_28381[_29628], 6.099999882280826568603515625e-05);
                    _29628++;
                    continue;
                }
            }
            float _29632;
            if (_10241)
            {
                float _10595 = fast::min(_27011[0], _27011[3]);
                float _10600 = fast::max(_27011[0], _27011[3]);
                float _10605 = fast::min(_27011[1], _27011[4]);
                float _10610 = fast::max(_27011[1], _27011[4]);
                float _10615 = fast::min(_10595, _27011[2]);
                float _10620 = fast::max(_10595, _27011[2]);
                float _10625 = fast::min(_10605, _10600);
                float _10630 = fast::max(_10605, _10600);
                float _10640 = fast::max(_10615, _10625);
                float _10645 = fast::min(_10620, _10610);
                float _10650 = fast::max(_10620, _10610);
                float _10660 = fast::max(_10640, _10645);
                float _10665 = fast::min(_10630, _10650);
                spvUnsafeArray<float, 5> _28364 = spvUnsafeArray<float, 5>({ fast::min(_10615, _10625), fast::min(_10640, _10645), fast::min(_10660, _10665), fast::max(_10660, _10665), fast::max(_10630, _10650) });
                spvUnsafeArray<float, 5> _27023 = _28364;
                float _10848 = fast::min(_28381[0], _28381[3]);
                float _10853 = fast::max(_28381[0], _28381[3]);
                float _10858 = fast::min(_28381[1], _28381[4]);
                float _10863 = fast::max(_28381[1], _28381[4]);
                float _10868 = fast::min(_10848, _28381[2]);
                float _10873 = fast::max(_10848, _28381[2]);
                float _10878 = fast::min(_10858, _10853);
                float _10883 = fast::max(_10858, _10853);
                float _10893 = fast::max(_10868, _10878);
                float _10898 = fast::min(_10873, _10863);
                float _10903 = fast::max(_10873, _10863);
                float _10913 = fast::max(_10893, _10898);
                float _10918 = fast::min(_10883, _10903);
                spvUnsafeArray<float, 5> _28380 = spvUnsafeArray<float, 5>({ fast::min(_10868, _10878), fast::min(_10893, _10898), fast::min(_10913, _10918), fast::max(_10913, _10918), fast::max(_10883, _10903) });
                spvUnsafeArray<float, 5> _27030 = _28380;
                float _29631;
                if (fast::min(_27023[4], _27030[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29630;
                    _29630 = 65503.0;
                    float _30525;
                    int _30717;
                    int _30718;
                    for (int _29629 = 0, _30407 = 0, _30408 = 0; (_29629 < 5) && (_29630 < 65504.0); _30408 = _30718, _30407 = _30717, _29630 = _30525, _29629++)
                    {
                        float _10372 = _27023[_30407] - _27030[_30408];
                        if (abs(_10372) > 6.099999882280826568603515625e-05)
                        {
                            float _10961 = fast::max(_27023[_30407], _27030[_30408]);
                            float _30409;
                            if (_10961 != 0.0)
                            {
                                _30409 = fast::min(_27023[_30407], _27030[_30408]) / _10961;
                            }
                            else
                            {
                                _30409 = 0.0;
                            }
                            float _10387 = sign(_10372) * (1.0 - _30409);
                            int _10405 = _30407 + int(_27023[_30407] < _27030[_30408]);
                            _30718 = _30408 + int(_27023[_10405] >= _27030[_30408]);
                            _30717 = _10405;
                            _30525 = (abs(_10387) < abs(_29630)) ? _10387 : _29630;
                        }
                        else
                        {
                            _30718 = _30408;
                            _30717 = _30407;
                            _30525 = 65504.0;
                        }
                    }
                    _29631 = _29630;
                }
                else
                {
                    _29631 = 65503.0;
                }
                _29632 = _29631 * float(_29631 < 65503.0);
            }
            else
            {
                _29632 = 0.0;
            }
            float4 _29148 = float4(0.0);
            _29148.x = _29632;
            float _29639;
            if (_29632 != 0.0)
            {
                _29639 = sign(_29632);
            }
            else
            {
                _29639 = 0.0;
            }
            _29148.y = _29639;
            _29148.z = 1.0;
            int2 _10983 = int2(float2(int2(_2690 + uint2(1u))));
            int2 _30752 = int2(max(0, min(_10983.x, _3020)), max(0, min(_10983.y, _3028)));
            float2 _10994 = (float2(_30752) + float2(0.5)) / _2981;
            int2 _11130 = int2(floor((_10994 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26859;
            for (int _29641 = 0; _29641 < 5; )
            {
                int2 _11194 = _11130 + _1002[_29641];
                float4 _11242 = r_input_exposure.read(uint2(int2(0)), 0);
                float _11243 = _11242.x;
                _26859[_29641] = r_current_luma.read(uint2(int2(max(0, min(_11194.x, _3020)), max(0, min(_11194.y, _3028)))), 0).x * ((_11243 == 0.0) ? 1.0 : _11243);
                _26859[_29641] = powr(_26859[_29641], 1.0);
                _26859[_29641] = fast::max(_26859[_29641], 6.099999882280826568603515625e-05);
                _29641++;
                continue;
            }
            float2 _11285 = (_10994 + _3269) + r_dilated_motion_vectors.read(uint2(_30752), 0).xy;
            float _11346 = _11285.x;
            bool _11347 = _11346 >= 0.0;
            bool _11353;
            if (_11347)
            {
                _11353 = _11346 <= 1.0;
            }
            else
            {
                _11353 = _11347;
            }
            bool _11365;
            if (_11353)
            {
                float _11356 = _11285.y;
                bool _11357 = _11356 >= 0.0;
                bool _11363;
                if (_11357)
                {
                    _11363 = _11356 <= 1.0;
                }
                else
                {
                    _11363 = _11357;
                }
                _11365 = _11363;
            }
            else
            {
                _11365 = _11353;
            }
            spvUnsafeArray<float, 5> _28337;
            if (_11365)
            {
                int2 _11297 = int2(floor(_11285 * _3268));
                for (int _29642 = 0; _29642 < 5; )
                {
                    int2 _11387 = _11297 + _1002[_29642];
                    float4 _11439 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _11440 = _11439.x;
                    _28337[_29642] = (r_previous_luma.read(uint2(int2(max(0, min(_11387.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_11387.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_11440 == 0.0) ? 1.0 : _11440);
                    _28337[_29642] = powr(_28337[_29642], 1.0);
                    _28337[_29642] = fast::max(_28337[_29642], 6.099999882280826568603515625e-05);
                    _29642++;
                    continue;
                }
            }
            float _29646;
            if (_11365)
            {
                float _11719 = fast::min(_26859[0], _26859[3]);
                float _11724 = fast::max(_26859[0], _26859[3]);
                float _11729 = fast::min(_26859[1], _26859[4]);
                float _11734 = fast::max(_26859[1], _26859[4]);
                float _11739 = fast::min(_11719, _26859[2]);
                float _11744 = fast::max(_11719, _26859[2]);
                float _11749 = fast::min(_11729, _11724);
                float _11754 = fast::max(_11729, _11724);
                float _11764 = fast::max(_11739, _11749);
                float _11769 = fast::min(_11744, _11734);
                float _11774 = fast::max(_11744, _11734);
                float _11784 = fast::max(_11764, _11769);
                float _11789 = fast::min(_11754, _11774);
                spvUnsafeArray<float, 5> _28320 = spvUnsafeArray<float, 5>({ fast::min(_11739, _11749), fast::min(_11764, _11769), fast::min(_11784, _11789), fast::max(_11784, _11789), fast::max(_11754, _11774) });
                spvUnsafeArray<float, 5> _26871 = _28320;
                float _11972 = fast::min(_28337[0], _28337[3]);
                float _11977 = fast::max(_28337[0], _28337[3]);
                float _11982 = fast::min(_28337[1], _28337[4]);
                float _11987 = fast::max(_28337[1], _28337[4]);
                float _11992 = fast::min(_11972, _28337[2]);
                float _11997 = fast::max(_11972, _28337[2]);
                float _12002 = fast::min(_11982, _11977);
                float _12007 = fast::max(_11982, _11977);
                float _12017 = fast::max(_11992, _12002);
                float _12022 = fast::min(_11997, _11987);
                float _12027 = fast::max(_11997, _11987);
                float _12037 = fast::max(_12017, _12022);
                float _12042 = fast::min(_12007, _12027);
                spvUnsafeArray<float, 5> _28336 = spvUnsafeArray<float, 5>({ fast::min(_11992, _12002), fast::min(_12017, _12022), fast::min(_12037, _12042), fast::max(_12037, _12042), fast::max(_12007, _12027) });
                spvUnsafeArray<float, 5> _26878 = _28336;
                float _29645;
                if (fast::min(_26871[4], _26878[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29644;
                    _29644 = 65503.0;
                    float _30528;
                    int _30715;
                    int _30716;
                    for (int _29643 = 0, _30395 = 0, _30396 = 0; (_29643 < 5) && (_29644 < 65504.0); _30396 = _30716, _30395 = _30715, _29644 = _30528, _29643++)
                    {
                        float _11496 = _26871[_30395] - _26878[_30396];
                        if (abs(_11496) > 6.099999882280826568603515625e-05)
                        {
                            float _12085 = fast::max(_26871[_30395], _26878[_30396]);
                            float _30397;
                            if (_12085 != 0.0)
                            {
                                _30397 = fast::min(_26871[_30395], _26878[_30396]) / _12085;
                            }
                            else
                            {
                                _30397 = 0.0;
                            }
                            float _11511 = sign(_11496) * (1.0 - _30397);
                            int _11529 = _30395 + int(_26871[_30395] < _26878[_30396]);
                            _30716 = _30396 + int(_26871[_11529] >= _26878[_30396]);
                            _30715 = _11529;
                            _30528 = (abs(_11511) < abs(_29644)) ? _11511 : _29644;
                        }
                        else
                        {
                            _30716 = _30396;
                            _30715 = _30395;
                            _30528 = 65504.0;
                        }
                    }
                    _29645 = _29644;
                }
                else
                {
                    _29645 = 65503.0;
                }
                _29646 = _29645 * float(_29645 < 65503.0);
            }
            else
            {
                _29646 = 0.0;
            }
            float4 _29182 = float4(0.0);
            _29182.x = _29646;
            float _29653;
            if (_29646 != 0.0)
            {
                _29653 = sign(_29646);
            }
            else
            {
                _29653 = 0.0;
            }
            _29182.y = _29653;
            _29182.z = 1.0;
            float4 _12100 = (((_29080 + _29114) + _29148) + _29182) * 0.25;
            rw_spd_mip0.write(float4(_12100.xy, 0.0, 0.0), uint2((_2648 + int2(_2684, _2652))));
            int _2709 = int(_2641 + 32u);
            int2 _2711 = _2636 + int2(_2639, _2709);
            int _2720 = int(_2453 + 16u);
            uint2 _2724 = uint2(_2711);
            int2 _12251 = int2(float2(_2711));
            int2 _30753 = int2(max(0, min(_12251.x, _3020)), max(0, min(_12251.y, _3028)));
            float2 _12262 = (float2(_30753) + float2(0.5)) / _2981;
            int2 _12398 = int2(floor((_12262 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26707;
            for (int _29695 = 0; _29695 < 5; )
            {
                int2 _12462 = _12398 + _1002[_29695];
                float4 _12510 = r_input_exposure.read(uint2(int2(0)), 0);
                float _12511 = _12510.x;
                _26707[_29695] = r_current_luma.read(uint2(int2(max(0, min(_12462.x, _3020)), max(0, min(_12462.y, _3028)))), 0).x * ((_12511 == 0.0) ? 1.0 : _12511);
                _26707[_29695] = powr(_26707[_29695], 1.0);
                _26707[_29695] = fast::max(_26707[_29695], 6.099999882280826568603515625e-05);
                _29695++;
                continue;
            }
            float2 _12553 = (_12262 + _3269) + r_dilated_motion_vectors.read(uint2(_30753), 0).xy;
            float _12614 = _12553.x;
            bool _12615 = _12614 >= 0.0;
            bool _12621;
            if (_12615)
            {
                _12621 = _12614 <= 1.0;
            }
            else
            {
                _12621 = _12615;
            }
            bool _12633;
            if (_12621)
            {
                float _12624 = _12553.y;
                bool _12625 = _12624 >= 0.0;
                bool _12631;
                if (_12625)
                {
                    _12631 = _12624 <= 1.0;
                }
                else
                {
                    _12631 = _12625;
                }
                _12633 = _12631;
            }
            else
            {
                _12633 = _12621;
            }
            spvUnsafeArray<float, 5> _28293;
            if (_12633)
            {
                int2 _12565 = int2(floor(_12553 * _3268));
                for (int _29696 = 0; _29696 < 5; )
                {
                    int2 _12655 = _12565 + _1002[_29696];
                    float4 _12707 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _12708 = _12707.x;
                    _28293[_29696] = (r_previous_luma.read(uint2(int2(max(0, min(_12655.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_12655.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_12708 == 0.0) ? 1.0 : _12708);
                    _28293[_29696] = powr(_28293[_29696], 1.0);
                    _28293[_29696] = fast::max(_28293[_29696], 6.099999882280826568603515625e-05);
                    _29696++;
                    continue;
                }
            }
            float _29700;
            if (_12633)
            {
                float _12987 = fast::min(_26707[0], _26707[3]);
                float _12992 = fast::max(_26707[0], _26707[3]);
                float _12997 = fast::min(_26707[1], _26707[4]);
                float _13002 = fast::max(_26707[1], _26707[4]);
                float _13007 = fast::min(_12987, _26707[2]);
                float _13012 = fast::max(_12987, _26707[2]);
                float _13017 = fast::min(_12997, _12992);
                float _13022 = fast::max(_12997, _12992);
                float _13032 = fast::max(_13007, _13017);
                float _13037 = fast::min(_13012, _13002);
                float _13042 = fast::max(_13012, _13002);
                float _13052 = fast::max(_13032, _13037);
                float _13057 = fast::min(_13022, _13042);
                spvUnsafeArray<float, 5> _28276 = spvUnsafeArray<float, 5>({ fast::min(_13007, _13017), fast::min(_13032, _13037), fast::min(_13052, _13057), fast::max(_13052, _13057), fast::max(_13022, _13042) });
                spvUnsafeArray<float, 5> _26719 = _28276;
                float _13240 = fast::min(_28293[0], _28293[3]);
                float _13245 = fast::max(_28293[0], _28293[3]);
                float _13250 = fast::min(_28293[1], _28293[4]);
                float _13255 = fast::max(_28293[1], _28293[4]);
                float _13260 = fast::min(_13240, _28293[2]);
                float _13265 = fast::max(_13240, _28293[2]);
                float _13270 = fast::min(_13250, _13245);
                float _13275 = fast::max(_13250, _13245);
                float _13285 = fast::max(_13260, _13270);
                float _13290 = fast::min(_13265, _13255);
                float _13295 = fast::max(_13265, _13255);
                float _13305 = fast::max(_13285, _13290);
                float _13310 = fast::min(_13275, _13295);
                spvUnsafeArray<float, 5> _28292 = spvUnsafeArray<float, 5>({ fast::min(_13260, _13270), fast::min(_13285, _13290), fast::min(_13305, _13310), fast::max(_13305, _13310), fast::max(_13275, _13295) });
                spvUnsafeArray<float, 5> _26726 = _28292;
                float _29699;
                if (fast::min(_26719[4], _26726[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29698;
                    _29698 = 65503.0;
                    float _30547;
                    int _30713;
                    int _30714;
                    for (int _29697 = 0, _30383 = 0, _30384 = 0; (_29697 < 5) && (_29698 < 65504.0); _30384 = _30714, _30383 = _30713, _29698 = _30547, _29697++)
                    {
                        float _12764 = _26719[_30383] - _26726[_30384];
                        if (abs(_12764) > 6.099999882280826568603515625e-05)
                        {
                            float _13353 = fast::max(_26719[_30383], _26726[_30384]);
                            float _30385;
                            if (_13353 != 0.0)
                            {
                                _30385 = fast::min(_26719[_30383], _26726[_30384]) / _13353;
                            }
                            else
                            {
                                _30385 = 0.0;
                            }
                            float _12779 = sign(_12764) * (1.0 - _30385);
                            int _12797 = _30383 + int(_26719[_30383] < _26726[_30384]);
                            _30714 = _30384 + int(_26719[_12797] >= _26726[_30384]);
                            _30713 = _12797;
                            _30547 = (abs(_12779) < abs(_29698)) ? _12779 : _29698;
                        }
                        else
                        {
                            _30714 = _30384;
                            _30713 = _30383;
                            _30547 = 65504.0;
                        }
                    }
                    _29699 = _29698;
                }
                else
                {
                    _29699 = 65503.0;
                }
                _29700 = _29699 * float(_29699 < 65503.0);
            }
            else
            {
                _29700 = 0.0;
            }
            float4 _29216 = float4(0.0);
            _29216.x = _29700;
            float _29707;
            if (_29700 != 0.0)
            {
                _29707 = sign(_29700);
            }
            else
            {
                _29707 = 0.0;
            }
            _29216.y = _29707;
            _29216.z = 1.0;
            int2 _13375 = int2(float2(int2(_2724 + uint2(0u, 1u))));
            int2 _30754 = int2(max(0, min(_13375.x, _3020)), max(0, min(_13375.y, _3028)));
            float2 _13386 = (float2(_30754) + float2(0.5)) / _2981;
            int2 _13522 = int2(floor((_13386 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26555;
            for (int _29709 = 0; _29709 < 5; )
            {
                int2 _13586 = _13522 + _1002[_29709];
                float4 _13634 = r_input_exposure.read(uint2(int2(0)), 0);
                float _13635 = _13634.x;
                _26555[_29709] = r_current_luma.read(uint2(int2(max(0, min(_13586.x, _3020)), max(0, min(_13586.y, _3028)))), 0).x * ((_13635 == 0.0) ? 1.0 : _13635);
                _26555[_29709] = powr(_26555[_29709], 1.0);
                _26555[_29709] = fast::max(_26555[_29709], 6.099999882280826568603515625e-05);
                _29709++;
                continue;
            }
            float2 _13677 = (_13386 + _3269) + r_dilated_motion_vectors.read(uint2(_30754), 0).xy;
            float _13738 = _13677.x;
            bool _13739 = _13738 >= 0.0;
            bool _13745;
            if (_13739)
            {
                _13745 = _13738 <= 1.0;
            }
            else
            {
                _13745 = _13739;
            }
            bool _13757;
            if (_13745)
            {
                float _13748 = _13677.y;
                bool _13749 = _13748 >= 0.0;
                bool _13755;
                if (_13749)
                {
                    _13755 = _13748 <= 1.0;
                }
                else
                {
                    _13755 = _13749;
                }
                _13757 = _13755;
            }
            else
            {
                _13757 = _13745;
            }
            spvUnsafeArray<float, 5> _28249;
            if (_13757)
            {
                int2 _13689 = int2(floor(_13677 * _3268));
                for (int _29710 = 0; _29710 < 5; )
                {
                    int2 _13779 = _13689 + _1002[_29710];
                    float4 _13831 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _13832 = _13831.x;
                    _28249[_29710] = (r_previous_luma.read(uint2(int2(max(0, min(_13779.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_13779.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_13832 == 0.0) ? 1.0 : _13832);
                    _28249[_29710] = powr(_28249[_29710], 1.0);
                    _28249[_29710] = fast::max(_28249[_29710], 6.099999882280826568603515625e-05);
                    _29710++;
                    continue;
                }
            }
            float _29714;
            if (_13757)
            {
                float _14111 = fast::min(_26555[0], _26555[3]);
                float _14116 = fast::max(_26555[0], _26555[3]);
                float _14121 = fast::min(_26555[1], _26555[4]);
                float _14126 = fast::max(_26555[1], _26555[4]);
                float _14131 = fast::min(_14111, _26555[2]);
                float _14136 = fast::max(_14111, _26555[2]);
                float _14141 = fast::min(_14121, _14116);
                float _14146 = fast::max(_14121, _14116);
                float _14156 = fast::max(_14131, _14141);
                float _14161 = fast::min(_14136, _14126);
                float _14166 = fast::max(_14136, _14126);
                float _14176 = fast::max(_14156, _14161);
                float _14181 = fast::min(_14146, _14166);
                spvUnsafeArray<float, 5> _28232 = spvUnsafeArray<float, 5>({ fast::min(_14131, _14141), fast::min(_14156, _14161), fast::min(_14176, _14181), fast::max(_14176, _14181), fast::max(_14146, _14166) });
                spvUnsafeArray<float, 5> _26567 = _28232;
                float _14364 = fast::min(_28249[0], _28249[3]);
                float _14369 = fast::max(_28249[0], _28249[3]);
                float _14374 = fast::min(_28249[1], _28249[4]);
                float _14379 = fast::max(_28249[1], _28249[4]);
                float _14384 = fast::min(_14364, _28249[2]);
                float _14389 = fast::max(_14364, _28249[2]);
                float _14394 = fast::min(_14374, _14369);
                float _14399 = fast::max(_14374, _14369);
                float _14409 = fast::max(_14384, _14394);
                float _14414 = fast::min(_14389, _14379);
                float _14419 = fast::max(_14389, _14379);
                float _14429 = fast::max(_14409, _14414);
                float _14434 = fast::min(_14399, _14419);
                spvUnsafeArray<float, 5> _28248 = spvUnsafeArray<float, 5>({ fast::min(_14384, _14394), fast::min(_14409, _14414), fast::min(_14429, _14434), fast::max(_14429, _14434), fast::max(_14399, _14419) });
                spvUnsafeArray<float, 5> _26574 = _28248;
                float _29713;
                if (fast::min(_26567[4], _26574[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29712;
                    _29712 = 65503.0;
                    float _30550;
                    int _30711;
                    int _30712;
                    for (int _29711 = 0, _30371 = 0, _30372 = 0; (_29711 < 5) && (_29712 < 65504.0); _30372 = _30712, _30371 = _30711, _29712 = _30550, _29711++)
                    {
                        float _13888 = _26567[_30371] - _26574[_30372];
                        if (abs(_13888) > 6.099999882280826568603515625e-05)
                        {
                            float _14477 = fast::max(_26567[_30371], _26574[_30372]);
                            float _30373;
                            if (_14477 != 0.0)
                            {
                                _30373 = fast::min(_26567[_30371], _26574[_30372]) / _14477;
                            }
                            else
                            {
                                _30373 = 0.0;
                            }
                            float _13903 = sign(_13888) * (1.0 - _30373);
                            int _13921 = _30371 + int(_26567[_30371] < _26574[_30372]);
                            _30712 = _30372 + int(_26567[_13921] >= _26574[_30372]);
                            _30711 = _13921;
                            _30550 = (abs(_13903) < abs(_29712)) ? _13903 : _29712;
                        }
                        else
                        {
                            _30712 = _30372;
                            _30711 = _30371;
                            _30550 = 65504.0;
                        }
                    }
                    _29713 = _29712;
                }
                else
                {
                    _29713 = 65503.0;
                }
                _29714 = _29713 * float(_29713 < 65503.0);
            }
            else
            {
                _29714 = 0.0;
            }
            float4 _29250 = float4(0.0);
            _29250.x = _29714;
            float _29721;
            if (_29714 != 0.0)
            {
                _29721 = sign(_29714);
            }
            else
            {
                _29721 = 0.0;
            }
            _29250.y = _29721;
            _29250.z = 1.0;
            int2 _14499 = int2(float2(int2(_2724 + uint2(1u, 0u))));
            int2 _30755 = int2(max(0, min(_14499.x, _3020)), max(0, min(_14499.y, _3028)));
            float2 _14510 = (float2(_30755) + float2(0.5)) / _2981;
            int2 _14646 = int2(floor((_14510 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26403;
            for (int _29723 = 0; _29723 < 5; )
            {
                int2 _14710 = _14646 + _1002[_29723];
                float4 _14758 = r_input_exposure.read(uint2(int2(0)), 0);
                float _14759 = _14758.x;
                _26403[_29723] = r_current_luma.read(uint2(int2(max(0, min(_14710.x, _3020)), max(0, min(_14710.y, _3028)))), 0).x * ((_14759 == 0.0) ? 1.0 : _14759);
                _26403[_29723] = powr(_26403[_29723], 1.0);
                _26403[_29723] = fast::max(_26403[_29723], 6.099999882280826568603515625e-05);
                _29723++;
                continue;
            }
            float2 _14801 = (_14510 + _3269) + r_dilated_motion_vectors.read(uint2(_30755), 0).xy;
            float _14862 = _14801.x;
            bool _14863 = _14862 >= 0.0;
            bool _14869;
            if (_14863)
            {
                _14869 = _14862 <= 1.0;
            }
            else
            {
                _14869 = _14863;
            }
            bool _14881;
            if (_14869)
            {
                float _14872 = _14801.y;
                bool _14873 = _14872 >= 0.0;
                bool _14879;
                if (_14873)
                {
                    _14879 = _14872 <= 1.0;
                }
                else
                {
                    _14879 = _14873;
                }
                _14881 = _14879;
            }
            else
            {
                _14881 = _14869;
            }
            spvUnsafeArray<float, 5> _28205;
            if (_14881)
            {
                int2 _14813 = int2(floor(_14801 * _3268));
                for (int _29724 = 0; _29724 < 5; )
                {
                    int2 _14903 = _14813 + _1002[_29724];
                    float4 _14955 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _14956 = _14955.x;
                    _28205[_29724] = (r_previous_luma.read(uint2(int2(max(0, min(_14903.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_14903.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_14956 == 0.0) ? 1.0 : _14956);
                    _28205[_29724] = powr(_28205[_29724], 1.0);
                    _28205[_29724] = fast::max(_28205[_29724], 6.099999882280826568603515625e-05);
                    _29724++;
                    continue;
                }
            }
            float _29728;
            if (_14881)
            {
                float _15235 = fast::min(_26403[0], _26403[3]);
                float _15240 = fast::max(_26403[0], _26403[3]);
                float _15245 = fast::min(_26403[1], _26403[4]);
                float _15250 = fast::max(_26403[1], _26403[4]);
                float _15255 = fast::min(_15235, _26403[2]);
                float _15260 = fast::max(_15235, _26403[2]);
                float _15265 = fast::min(_15245, _15240);
                float _15270 = fast::max(_15245, _15240);
                float _15280 = fast::max(_15255, _15265);
                float _15285 = fast::min(_15260, _15250);
                float _15290 = fast::max(_15260, _15250);
                float _15300 = fast::max(_15280, _15285);
                float _15305 = fast::min(_15270, _15290);
                spvUnsafeArray<float, 5> _28188 = spvUnsafeArray<float, 5>({ fast::min(_15255, _15265), fast::min(_15280, _15285), fast::min(_15300, _15305), fast::max(_15300, _15305), fast::max(_15270, _15290) });
                spvUnsafeArray<float, 5> _26415 = _28188;
                float _15488 = fast::min(_28205[0], _28205[3]);
                float _15493 = fast::max(_28205[0], _28205[3]);
                float _15498 = fast::min(_28205[1], _28205[4]);
                float _15503 = fast::max(_28205[1], _28205[4]);
                float _15508 = fast::min(_15488, _28205[2]);
                float _15513 = fast::max(_15488, _28205[2]);
                float _15518 = fast::min(_15498, _15493);
                float _15523 = fast::max(_15498, _15493);
                float _15533 = fast::max(_15508, _15518);
                float _15538 = fast::min(_15513, _15503);
                float _15543 = fast::max(_15513, _15503);
                float _15553 = fast::max(_15533, _15538);
                float _15558 = fast::min(_15523, _15543);
                spvUnsafeArray<float, 5> _28204 = spvUnsafeArray<float, 5>({ fast::min(_15508, _15518), fast::min(_15533, _15538), fast::min(_15553, _15558), fast::max(_15553, _15558), fast::max(_15523, _15543) });
                spvUnsafeArray<float, 5> _26422 = _28204;
                float _29727;
                if (fast::min(_26415[4], _26422[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29726;
                    _29726 = 65503.0;
                    float _30553;
                    int _30709;
                    int _30710;
                    for (int _29725 = 0, _30359 = 0, _30360 = 0; (_29725 < 5) && (_29726 < 65504.0); _30360 = _30710, _30359 = _30709, _29726 = _30553, _29725++)
                    {
                        float _15012 = _26415[_30359] - _26422[_30360];
                        if (abs(_15012) > 6.099999882280826568603515625e-05)
                        {
                            float _15601 = fast::max(_26415[_30359], _26422[_30360]);
                            float _30361;
                            if (_15601 != 0.0)
                            {
                                _30361 = fast::min(_26415[_30359], _26422[_30360]) / _15601;
                            }
                            else
                            {
                                _30361 = 0.0;
                            }
                            float _15027 = sign(_15012) * (1.0 - _30361);
                            int _15045 = _30359 + int(_26415[_30359] < _26422[_30360]);
                            _30710 = _30360 + int(_26415[_15045] >= _26422[_30360]);
                            _30709 = _15045;
                            _30553 = (abs(_15027) < abs(_29726)) ? _15027 : _29726;
                        }
                        else
                        {
                            _30710 = _30360;
                            _30709 = _30359;
                            _30553 = 65504.0;
                        }
                    }
                    _29727 = _29726;
                }
                else
                {
                    _29727 = 65503.0;
                }
                _29728 = _29727 * float(_29727 < 65503.0);
            }
            else
            {
                _29728 = 0.0;
            }
            float4 _29284 = float4(0.0);
            _29284.x = _29728;
            float _29735;
            if (_29728 != 0.0)
            {
                _29735 = sign(_29728);
            }
            else
            {
                _29735 = 0.0;
            }
            _29284.y = _29735;
            _29284.z = 1.0;
            int2 _15623 = int2(float2(int2(_2724 + uint2(1u))));
            int2 _30756 = int2(max(0, min(_15623.x, _3020)), max(0, min(_15623.y, _3028)));
            float2 _15634 = (float2(_30756) + float2(0.5)) / _2981;
            int2 _15770 = int2(floor((_15634 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26251;
            for (int _29737 = 0; _29737 < 5; )
            {
                int2 _15834 = _15770 + _1002[_29737];
                float4 _15882 = r_input_exposure.read(uint2(int2(0)), 0);
                float _15883 = _15882.x;
                _26251[_29737] = r_current_luma.read(uint2(int2(max(0, min(_15834.x, _3020)), max(0, min(_15834.y, _3028)))), 0).x * ((_15883 == 0.0) ? 1.0 : _15883);
                _26251[_29737] = powr(_26251[_29737], 1.0);
                _26251[_29737] = fast::max(_26251[_29737], 6.099999882280826568603515625e-05);
                _29737++;
                continue;
            }
            float2 _15925 = (_15634 + _3269) + r_dilated_motion_vectors.read(uint2(_30756), 0).xy;
            float _15986 = _15925.x;
            bool _15987 = _15986 >= 0.0;
            bool _15993;
            if (_15987)
            {
                _15993 = _15986 <= 1.0;
            }
            else
            {
                _15993 = _15987;
            }
            bool _16005;
            if (_15993)
            {
                float _15996 = _15925.y;
                bool _15997 = _15996 >= 0.0;
                bool _16003;
                if (_15997)
                {
                    _16003 = _15996 <= 1.0;
                }
                else
                {
                    _16003 = _15997;
                }
                _16005 = _16003;
            }
            else
            {
                _16005 = _15993;
            }
            spvUnsafeArray<float, 5> _28161;
            if (_16005)
            {
                int2 _15937 = int2(floor(_15925 * _3268));
                for (int _29738 = 0; _29738 < 5; )
                {
                    int2 _16027 = _15937 + _1002[_29738];
                    float4 _16079 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _16080 = _16079.x;
                    _28161[_29738] = (r_previous_luma.read(uint2(int2(max(0, min(_16027.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_16027.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_16080 == 0.0) ? 1.0 : _16080);
                    _28161[_29738] = powr(_28161[_29738], 1.0);
                    _28161[_29738] = fast::max(_28161[_29738], 6.099999882280826568603515625e-05);
                    _29738++;
                    continue;
                }
            }
            float _29742;
            if (_16005)
            {
                float _16359 = fast::min(_26251[0], _26251[3]);
                float _16364 = fast::max(_26251[0], _26251[3]);
                float _16369 = fast::min(_26251[1], _26251[4]);
                float _16374 = fast::max(_26251[1], _26251[4]);
                float _16379 = fast::min(_16359, _26251[2]);
                float _16384 = fast::max(_16359, _26251[2]);
                float _16389 = fast::min(_16369, _16364);
                float _16394 = fast::max(_16369, _16364);
                float _16404 = fast::max(_16379, _16389);
                float _16409 = fast::min(_16384, _16374);
                float _16414 = fast::max(_16384, _16374);
                float _16424 = fast::max(_16404, _16409);
                float _16429 = fast::min(_16394, _16414);
                spvUnsafeArray<float, 5> _28144 = spvUnsafeArray<float, 5>({ fast::min(_16379, _16389), fast::min(_16404, _16409), fast::min(_16424, _16429), fast::max(_16424, _16429), fast::max(_16394, _16414) });
                spvUnsafeArray<float, 5> _26263 = _28144;
                float _16612 = fast::min(_28161[0], _28161[3]);
                float _16617 = fast::max(_28161[0], _28161[3]);
                float _16622 = fast::min(_28161[1], _28161[4]);
                float _16627 = fast::max(_28161[1], _28161[4]);
                float _16632 = fast::min(_16612, _28161[2]);
                float _16637 = fast::max(_16612, _28161[2]);
                float _16642 = fast::min(_16622, _16617);
                float _16647 = fast::max(_16622, _16617);
                float _16657 = fast::max(_16632, _16642);
                float _16662 = fast::min(_16637, _16627);
                float _16667 = fast::max(_16637, _16627);
                float _16677 = fast::max(_16657, _16662);
                float _16682 = fast::min(_16647, _16667);
                spvUnsafeArray<float, 5> _28160 = spvUnsafeArray<float, 5>({ fast::min(_16632, _16642), fast::min(_16657, _16662), fast::min(_16677, _16682), fast::max(_16677, _16682), fast::max(_16647, _16667) });
                spvUnsafeArray<float, 5> _26270 = _28160;
                float _29741;
                if (fast::min(_26263[4], _26270[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29740;
                    _29740 = 65503.0;
                    float _30556;
                    int _30707;
                    int _30708;
                    for (int _29739 = 0, _30347 = 0, _30348 = 0; (_29739 < 5) && (_29740 < 65504.0); _30348 = _30708, _30347 = _30707, _29740 = _30556, _29739++)
                    {
                        float _16136 = _26263[_30347] - _26270[_30348];
                        if (abs(_16136) > 6.099999882280826568603515625e-05)
                        {
                            float _16725 = fast::max(_26263[_30347], _26270[_30348]);
                            float _30349;
                            if (_16725 != 0.0)
                            {
                                _30349 = fast::min(_26263[_30347], _26270[_30348]) / _16725;
                            }
                            else
                            {
                                _30349 = 0.0;
                            }
                            float _16151 = sign(_16136) * (1.0 - _30349);
                            int _16169 = _30347 + int(_26263[_30347] < _26270[_30348]);
                            _30708 = _30348 + int(_26263[_16169] >= _26270[_30348]);
                            _30707 = _16169;
                            _30556 = (abs(_16151) < abs(_29740)) ? _16151 : _29740;
                        }
                        else
                        {
                            _30708 = _30348;
                            _30707 = _30347;
                            _30556 = 65504.0;
                        }
                    }
                    _29741 = _29740;
                }
                else
                {
                    _29741 = 65503.0;
                }
                _29742 = _29741 * float(_29741 < 65503.0);
            }
            else
            {
                _29742 = 0.0;
            }
            float4 _29318 = float4(0.0);
            _29318.x = _29742;
            float _29749;
            if (_29742 != 0.0)
            {
                _29749 = sign(_29742);
            }
            else
            {
                _29749 = 0.0;
            }
            _29318.y = _29749;
            _29318.z = 1.0;
            float4 _16740 = (((_29216 + _29250) + _29284) + _29318) * 0.25;
            rw_spd_mip0.write(float4(_16740.xy, 0.0, 0.0), uint2((_2648 + int2(_2650, _2720))));
            int2 _2746 = _2636 + int2(_2672, _2709);
            uint2 _2760 = uint2(_2746);
            int2 _16891 = int2(float2(_2746));
            int2 _30757 = int2(max(0, min(_16891.x, _3020)), max(0, min(_16891.y, _3028)));
            float2 _16902 = (float2(_30757) + float2(0.5)) / _2981;
            int2 _17038 = int2(floor((_16902 + _3111) * _2981));
            spvUnsafeArray<float, 5> _26099;
            for (int _29791 = 0; _29791 < 5; )
            {
                int2 _17102 = _17038 + _1002[_29791];
                float4 _17150 = r_input_exposure.read(uint2(int2(0)), 0);
                float _17151 = _17150.x;
                _26099[_29791] = r_current_luma.read(uint2(int2(max(0, min(_17102.x, _3020)), max(0, min(_17102.y, _3028)))), 0).x * ((_17151 == 0.0) ? 1.0 : _17151);
                _26099[_29791] = powr(_26099[_29791], 1.0);
                _26099[_29791] = fast::max(_26099[_29791], 6.099999882280826568603515625e-05);
                _29791++;
                continue;
            }
            float2 _17193 = (_16902 + _3269) + r_dilated_motion_vectors.read(uint2(_30757), 0).xy;
            float _17254 = _17193.x;
            bool _17255 = _17254 >= 0.0;
            bool _17261;
            if (_17255)
            {
                _17261 = _17254 <= 1.0;
            }
            else
            {
                _17261 = _17255;
            }
            bool _17273;
            if (_17261)
            {
                float _17264 = _17193.y;
                bool _17265 = _17264 >= 0.0;
                bool _17271;
                if (_17265)
                {
                    _17271 = _17264 <= 1.0;
                }
                else
                {
                    _17271 = _17265;
                }
                _17273 = _17271;
            }
            else
            {
                _17273 = _17261;
            }
            spvUnsafeArray<float, 5> _28117;
            if (_17273)
            {
                int2 _17205 = int2(floor(_17193 * _3268));
                for (int _29792 = 0; _29792 < 5; )
                {
                    int2 _17295 = _17205 + _1002[_29792];
                    float4 _17347 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _17348 = _17347.x;
                    _28117[_29792] = (r_previous_luma.read(uint2(int2(max(0, min(_17295.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_17295.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_17348 == 0.0) ? 1.0 : _17348);
                    _28117[_29792] = powr(_28117[_29792], 1.0);
                    _28117[_29792] = fast::max(_28117[_29792], 6.099999882280826568603515625e-05);
                    _29792++;
                    continue;
                }
            }
            float _29796;
            if (_17273)
            {
                float _17627 = fast::min(_26099[0], _26099[3]);
                float _17632 = fast::max(_26099[0], _26099[3]);
                float _17637 = fast::min(_26099[1], _26099[4]);
                float _17642 = fast::max(_26099[1], _26099[4]);
                float _17647 = fast::min(_17627, _26099[2]);
                float _17652 = fast::max(_17627, _26099[2]);
                float _17657 = fast::min(_17637, _17632);
                float _17662 = fast::max(_17637, _17632);
                float _17672 = fast::max(_17647, _17657);
                float _17677 = fast::min(_17652, _17642);
                float _17682 = fast::max(_17652, _17642);
                float _17692 = fast::max(_17672, _17677);
                float _17697 = fast::min(_17662, _17682);
                spvUnsafeArray<float, 5> _28100 = spvUnsafeArray<float, 5>({ fast::min(_17647, _17657), fast::min(_17672, _17677), fast::min(_17692, _17697), fast::max(_17692, _17697), fast::max(_17662, _17682) });
                spvUnsafeArray<float, 5> _26111 = _28100;
                float _17880 = fast::min(_28117[0], _28117[3]);
                float _17885 = fast::max(_28117[0], _28117[3]);
                float _17890 = fast::min(_28117[1], _28117[4]);
                float _17895 = fast::max(_28117[1], _28117[4]);
                float _17900 = fast::min(_17880, _28117[2]);
                float _17905 = fast::max(_17880, _28117[2]);
                float _17910 = fast::min(_17890, _17885);
                float _17915 = fast::max(_17890, _17885);
                float _17925 = fast::max(_17900, _17910);
                float _17930 = fast::min(_17905, _17895);
                float _17935 = fast::max(_17905, _17895);
                float _17945 = fast::max(_17925, _17930);
                float _17950 = fast::min(_17915, _17935);
                spvUnsafeArray<float, 5> _28116 = spvUnsafeArray<float, 5>({ fast::min(_17900, _17910), fast::min(_17925, _17930), fast::min(_17945, _17950), fast::max(_17945, _17950), fast::max(_17915, _17935) });
                spvUnsafeArray<float, 5> _26118 = _28116;
                float _29795;
                if (fast::min(_26111[4], _26118[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29794;
                    _29794 = 65503.0;
                    float _30575;
                    int _30705;
                    int _30706;
                    for (int _29793 = 0, _30335 = 0, _30336 = 0; (_29793 < 5) && (_29794 < 65504.0); _30336 = _30706, _30335 = _30705, _29794 = _30575, _29793++)
                    {
                        float _17404 = _26111[_30335] - _26118[_30336];
                        if (abs(_17404) > 6.099999882280826568603515625e-05)
                        {
                            float _17993 = fast::max(_26111[_30335], _26118[_30336]);
                            float _30337;
                            if (_17993 != 0.0)
                            {
                                _30337 = fast::min(_26111[_30335], _26118[_30336]) / _17993;
                            }
                            else
                            {
                                _30337 = 0.0;
                            }
                            float _17419 = sign(_17404) * (1.0 - _30337);
                            int _17437 = _30335 + int(_26111[_30335] < _26118[_30336]);
                            _30706 = _30336 + int(_26111[_17437] >= _26118[_30336]);
                            _30705 = _17437;
                            _30575 = (abs(_17419) < abs(_29794)) ? _17419 : _29794;
                        }
                        else
                        {
                            _30706 = _30336;
                            _30705 = _30335;
                            _30575 = 65504.0;
                        }
                    }
                    _29795 = _29794;
                }
                else
                {
                    _29795 = 65503.0;
                }
                _29796 = _29795 * float(_29795 < 65503.0);
            }
            else
            {
                _29796 = 0.0;
            }
            float4 _29352 = float4(0.0);
            _29352.x = _29796;
            float _29803;
            if (_29796 != 0.0)
            {
                _29803 = sign(_29796);
            }
            else
            {
                _29803 = 0.0;
            }
            _29352.y = _29803;
            _29352.z = 1.0;
            int2 _18015 = int2(float2(int2(_2760 + uint2(0u, 1u))));
            int2 _30758 = int2(max(0, min(_18015.x, _3020)), max(0, min(_18015.y, _3028)));
            float2 _18026 = (float2(_30758) + float2(0.5)) / _2981;
            int2 _18162 = int2(floor((_18026 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25947;
            for (int _29805 = 0; _29805 < 5; )
            {
                int2 _18226 = _18162 + _1002[_29805];
                float4 _18274 = r_input_exposure.read(uint2(int2(0)), 0);
                float _18275 = _18274.x;
                _25947[_29805] = r_current_luma.read(uint2(int2(max(0, min(_18226.x, _3020)), max(0, min(_18226.y, _3028)))), 0).x * ((_18275 == 0.0) ? 1.0 : _18275);
                _25947[_29805] = powr(_25947[_29805], 1.0);
                _25947[_29805] = fast::max(_25947[_29805], 6.099999882280826568603515625e-05);
                _29805++;
                continue;
            }
            float2 _18317 = (_18026 + _3269) + r_dilated_motion_vectors.read(uint2(_30758), 0).xy;
            float _18378 = _18317.x;
            bool _18379 = _18378 >= 0.0;
            bool _18385;
            if (_18379)
            {
                _18385 = _18378 <= 1.0;
            }
            else
            {
                _18385 = _18379;
            }
            bool _18397;
            if (_18385)
            {
                float _18388 = _18317.y;
                bool _18389 = _18388 >= 0.0;
                bool _18395;
                if (_18389)
                {
                    _18395 = _18388 <= 1.0;
                }
                else
                {
                    _18395 = _18389;
                }
                _18397 = _18395;
            }
            else
            {
                _18397 = _18385;
            }
            spvUnsafeArray<float, 5> _28073;
            if (_18397)
            {
                int2 _18329 = int2(floor(_18317 * _3268));
                for (int _29806 = 0; _29806 < 5; )
                {
                    int2 _18419 = _18329 + _1002[_29806];
                    float4 _18471 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _18472 = _18471.x;
                    _28073[_29806] = (r_previous_luma.read(uint2(int2(max(0, min(_18419.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_18419.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_18472 == 0.0) ? 1.0 : _18472);
                    _28073[_29806] = powr(_28073[_29806], 1.0);
                    _28073[_29806] = fast::max(_28073[_29806], 6.099999882280826568603515625e-05);
                    _29806++;
                    continue;
                }
            }
            float _29810;
            if (_18397)
            {
                float _18751 = fast::min(_25947[0], _25947[3]);
                float _18756 = fast::max(_25947[0], _25947[3]);
                float _18761 = fast::min(_25947[1], _25947[4]);
                float _18766 = fast::max(_25947[1], _25947[4]);
                float _18771 = fast::min(_18751, _25947[2]);
                float _18776 = fast::max(_18751, _25947[2]);
                float _18781 = fast::min(_18761, _18756);
                float _18786 = fast::max(_18761, _18756);
                float _18796 = fast::max(_18771, _18781);
                float _18801 = fast::min(_18776, _18766);
                float _18806 = fast::max(_18776, _18766);
                float _18816 = fast::max(_18796, _18801);
                float _18821 = fast::min(_18786, _18806);
                spvUnsafeArray<float, 5> _28056 = spvUnsafeArray<float, 5>({ fast::min(_18771, _18781), fast::min(_18796, _18801), fast::min(_18816, _18821), fast::max(_18816, _18821), fast::max(_18786, _18806) });
                spvUnsafeArray<float, 5> _25959 = _28056;
                float _19004 = fast::min(_28073[0], _28073[3]);
                float _19009 = fast::max(_28073[0], _28073[3]);
                float _19014 = fast::min(_28073[1], _28073[4]);
                float _19019 = fast::max(_28073[1], _28073[4]);
                float _19024 = fast::min(_19004, _28073[2]);
                float _19029 = fast::max(_19004, _28073[2]);
                float _19034 = fast::min(_19014, _19009);
                float _19039 = fast::max(_19014, _19009);
                float _19049 = fast::max(_19024, _19034);
                float _19054 = fast::min(_19029, _19019);
                float _19059 = fast::max(_19029, _19019);
                float _19069 = fast::max(_19049, _19054);
                float _19074 = fast::min(_19039, _19059);
                spvUnsafeArray<float, 5> _28072 = spvUnsafeArray<float, 5>({ fast::min(_19024, _19034), fast::min(_19049, _19054), fast::min(_19069, _19074), fast::max(_19069, _19074), fast::max(_19039, _19059) });
                spvUnsafeArray<float, 5> _25966 = _28072;
                float _29809;
                if (fast::min(_25959[4], _25966[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29808;
                    _29808 = 65503.0;
                    float _30578;
                    int _30703;
                    int _30704;
                    for (int _29807 = 0, _30323 = 0, _30324 = 0; (_29807 < 5) && (_29808 < 65504.0); _30324 = _30704, _30323 = _30703, _29808 = _30578, _29807++)
                    {
                        float _18528 = _25959[_30323] - _25966[_30324];
                        if (abs(_18528) > 6.099999882280826568603515625e-05)
                        {
                            float _19117 = fast::max(_25959[_30323], _25966[_30324]);
                            float _30325;
                            if (_19117 != 0.0)
                            {
                                _30325 = fast::min(_25959[_30323], _25966[_30324]) / _19117;
                            }
                            else
                            {
                                _30325 = 0.0;
                            }
                            float _18543 = sign(_18528) * (1.0 - _30325);
                            int _18561 = _30323 + int(_25959[_30323] < _25966[_30324]);
                            _30704 = _30324 + int(_25959[_18561] >= _25966[_30324]);
                            _30703 = _18561;
                            _30578 = (abs(_18543) < abs(_29808)) ? _18543 : _29808;
                        }
                        else
                        {
                            _30704 = _30324;
                            _30703 = _30323;
                            _30578 = 65504.0;
                        }
                    }
                    _29809 = _29808;
                }
                else
                {
                    _29809 = 65503.0;
                }
                _29810 = _29809 * float(_29809 < 65503.0);
            }
            else
            {
                _29810 = 0.0;
            }
            float4 _29386 = float4(0.0);
            _29386.x = _29810;
            float _29817;
            if (_29810 != 0.0)
            {
                _29817 = sign(_29810);
            }
            else
            {
                _29817 = 0.0;
            }
            _29386.y = _29817;
            _29386.z = 1.0;
            int2 _19139 = int2(float2(int2(_2760 + uint2(1u, 0u))));
            int2 _30759 = int2(max(0, min(_19139.x, _3020)), max(0, min(_19139.y, _3028)));
            float2 _19150 = (float2(_30759) + float2(0.5)) / _2981;
            int2 _19286 = int2(floor((_19150 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25795;
            for (int _29819 = 0; _29819 < 5; )
            {
                int2 _19350 = _19286 + _1002[_29819];
                float4 _19398 = r_input_exposure.read(uint2(int2(0)), 0);
                float _19399 = _19398.x;
                _25795[_29819] = r_current_luma.read(uint2(int2(max(0, min(_19350.x, _3020)), max(0, min(_19350.y, _3028)))), 0).x * ((_19399 == 0.0) ? 1.0 : _19399);
                _25795[_29819] = powr(_25795[_29819], 1.0);
                _25795[_29819] = fast::max(_25795[_29819], 6.099999882280826568603515625e-05);
                _29819++;
                continue;
            }
            float2 _19441 = (_19150 + _3269) + r_dilated_motion_vectors.read(uint2(_30759), 0).xy;
            float _19502 = _19441.x;
            bool _19503 = _19502 >= 0.0;
            bool _19509;
            if (_19503)
            {
                _19509 = _19502 <= 1.0;
            }
            else
            {
                _19509 = _19503;
            }
            bool _19521;
            if (_19509)
            {
                float _19512 = _19441.y;
                bool _19513 = _19512 >= 0.0;
                bool _19519;
                if (_19513)
                {
                    _19519 = _19512 <= 1.0;
                }
                else
                {
                    _19519 = _19513;
                }
                _19521 = _19519;
            }
            else
            {
                _19521 = _19509;
            }
            spvUnsafeArray<float, 5> _28029;
            if (_19521)
            {
                int2 _19453 = int2(floor(_19441 * _3268));
                for (int _29820 = 0; _29820 < 5; )
                {
                    int2 _19543 = _19453 + _1002[_29820];
                    float4 _19595 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _19596 = _19595.x;
                    _28029[_29820] = (r_previous_luma.read(uint2(int2(max(0, min(_19543.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_19543.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_19596 == 0.0) ? 1.0 : _19596);
                    _28029[_29820] = powr(_28029[_29820], 1.0);
                    _28029[_29820] = fast::max(_28029[_29820], 6.099999882280826568603515625e-05);
                    _29820++;
                    continue;
                }
            }
            float _29824;
            if (_19521)
            {
                float _19875 = fast::min(_25795[0], _25795[3]);
                float _19880 = fast::max(_25795[0], _25795[3]);
                float _19885 = fast::min(_25795[1], _25795[4]);
                float _19890 = fast::max(_25795[1], _25795[4]);
                float _19895 = fast::min(_19875, _25795[2]);
                float _19900 = fast::max(_19875, _25795[2]);
                float _19905 = fast::min(_19885, _19880);
                float _19910 = fast::max(_19885, _19880);
                float _19920 = fast::max(_19895, _19905);
                float _19925 = fast::min(_19900, _19890);
                float _19930 = fast::max(_19900, _19890);
                float _19940 = fast::max(_19920, _19925);
                float _19945 = fast::min(_19910, _19930);
                spvUnsafeArray<float, 5> _28012 = spvUnsafeArray<float, 5>({ fast::min(_19895, _19905), fast::min(_19920, _19925), fast::min(_19940, _19945), fast::max(_19940, _19945), fast::max(_19910, _19930) });
                spvUnsafeArray<float, 5> _25807 = _28012;
                float _20128 = fast::min(_28029[0], _28029[3]);
                float _20133 = fast::max(_28029[0], _28029[3]);
                float _20138 = fast::min(_28029[1], _28029[4]);
                float _20143 = fast::max(_28029[1], _28029[4]);
                float _20148 = fast::min(_20128, _28029[2]);
                float _20153 = fast::max(_20128, _28029[2]);
                float _20158 = fast::min(_20138, _20133);
                float _20163 = fast::max(_20138, _20133);
                float _20173 = fast::max(_20148, _20158);
                float _20178 = fast::min(_20153, _20143);
                float _20183 = fast::max(_20153, _20143);
                float _20193 = fast::max(_20173, _20178);
                float _20198 = fast::min(_20163, _20183);
                spvUnsafeArray<float, 5> _28028 = spvUnsafeArray<float, 5>({ fast::min(_20148, _20158), fast::min(_20173, _20178), fast::min(_20193, _20198), fast::max(_20193, _20198), fast::max(_20163, _20183) });
                spvUnsafeArray<float, 5> _25814 = _28028;
                float _29823;
                if (fast::min(_25807[4], _25814[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29822;
                    _29822 = 65503.0;
                    float _30581;
                    int _30701;
                    int _30702;
                    for (int _29821 = 0, _30311 = 0, _30312 = 0; (_29821 < 5) && (_29822 < 65504.0); _30312 = _30702, _30311 = _30701, _29822 = _30581, _29821++)
                    {
                        float _19652 = _25807[_30311] - _25814[_30312];
                        if (abs(_19652) > 6.099999882280826568603515625e-05)
                        {
                            float _20241 = fast::max(_25807[_30311], _25814[_30312]);
                            float _30313;
                            if (_20241 != 0.0)
                            {
                                _30313 = fast::min(_25807[_30311], _25814[_30312]) / _20241;
                            }
                            else
                            {
                                _30313 = 0.0;
                            }
                            float _19667 = sign(_19652) * (1.0 - _30313);
                            int _19685 = _30311 + int(_25807[_30311] < _25814[_30312]);
                            _30702 = _30312 + int(_25807[_19685] >= _25814[_30312]);
                            _30701 = _19685;
                            _30581 = (abs(_19667) < abs(_29822)) ? _19667 : _29822;
                        }
                        else
                        {
                            _30702 = _30312;
                            _30701 = _30311;
                            _30581 = 65504.0;
                        }
                    }
                    _29823 = _29822;
                }
                else
                {
                    _29823 = 65503.0;
                }
                _29824 = _29823 * float(_29823 < 65503.0);
            }
            else
            {
                _29824 = 0.0;
            }
            float4 _29420 = float4(0.0);
            _29420.x = _29824;
            float _29831;
            if (_29824 != 0.0)
            {
                _29831 = sign(_29824);
            }
            else
            {
                _29831 = 0.0;
            }
            _29420.y = _29831;
            _29420.z = 1.0;
            int2 _20263 = int2(float2(int2(_2760 + uint2(1u))));
            int2 _30760 = int2(max(0, min(_20263.x, _3020)), max(0, min(_20263.y, _3028)));
            float2 _20274 = (float2(_30760) + float2(0.5)) / _2981;
            int2 _20410 = int2(floor((_20274 + _3111) * _2981));
            spvUnsafeArray<float, 5> _25643;
            for (int _29833 = 0; _29833 < 5; )
            {
                int2 _20474 = _20410 + _1002[_29833];
                float4 _20522 = r_input_exposure.read(uint2(int2(0)), 0);
                float _20523 = _20522.x;
                _25643[_29833] = r_current_luma.read(uint2(int2(max(0, min(_20474.x, _3020)), max(0, min(_20474.y, _3028)))), 0).x * ((_20523 == 0.0) ? 1.0 : _20523);
                _25643[_29833] = powr(_25643[_29833], 1.0);
                _25643[_29833] = fast::max(_25643[_29833], 6.099999882280826568603515625e-05);
                _29833++;
                continue;
            }
            float2 _20565 = (_20274 + _3269) + r_dilated_motion_vectors.read(uint2(_30760), 0).xy;
            float _20626 = _20565.x;
            bool _20627 = _20626 >= 0.0;
            bool _20633;
            if (_20627)
            {
                _20633 = _20626 <= 1.0;
            }
            else
            {
                _20633 = _20627;
            }
            bool _20645;
            if (_20633)
            {
                float _20636 = _20565.y;
                bool _20637 = _20636 >= 0.0;
                bool _20643;
                if (_20637)
                {
                    _20643 = _20636 <= 1.0;
                }
                else
                {
                    _20643 = _20637;
                }
                _20645 = _20643;
            }
            else
            {
                _20645 = _20633;
            }
            spvUnsafeArray<float, 5> _27985;
            if (_20645)
            {
                int2 _20577 = int2(floor(_20565 * _3268));
                for (int _29834 = 0; _29834 < 5; )
                {
                    int2 _20667 = _20577 + _1002[_29834];
                    float4 _20719 = r_input_exposure.read(uint2(int2(0)), 0);
                    float _20720 = _20719.x;
                    _27985[_29834] = (r_previous_luma.read(uint2(int2(max(0, min(_20667.x, (cbFSR3Upscaler.iPreviousFrameRenderSize.x - 1))), max(0, min(_20667.y, (cbFSR3Upscaler.iPreviousFrameRenderSize.y - 1))))), 0).x * cbFSR3Upscaler.fDeltaPreExposure) * ((_20720 == 0.0) ? 1.0 : _20720);
                    _27985[_29834] = powr(_27985[_29834], 1.0);
                    _27985[_29834] = fast::max(_27985[_29834], 6.099999882280826568603515625e-05);
                    _29834++;
                    continue;
                }
            }
            float _29838;
            if (_20645)
            {
                float _20999 = fast::min(_25643[0], _25643[3]);
                float _21004 = fast::max(_25643[0], _25643[3]);
                float _21009 = fast::min(_25643[1], _25643[4]);
                float _21014 = fast::max(_25643[1], _25643[4]);
                float _21019 = fast::min(_20999, _25643[2]);
                float _21024 = fast::max(_20999, _25643[2]);
                float _21029 = fast::min(_21009, _21004);
                float _21034 = fast::max(_21009, _21004);
                float _21044 = fast::max(_21019, _21029);
                float _21049 = fast::min(_21024, _21014);
                float _21054 = fast::max(_21024, _21014);
                float _21064 = fast::max(_21044, _21049);
                float _21069 = fast::min(_21034, _21054);
                spvUnsafeArray<float, 5> _27968 = spvUnsafeArray<float, 5>({ fast::min(_21019, _21029), fast::min(_21044, _21049), fast::min(_21064, _21069), fast::max(_21064, _21069), fast::max(_21034, _21054) });
                spvUnsafeArray<float, 5> _25655 = _27968;
                float _21252 = fast::min(_27985[0], _27985[3]);
                float _21257 = fast::max(_27985[0], _27985[3]);
                float _21262 = fast::min(_27985[1], _27985[4]);
                float _21267 = fast::max(_27985[1], _27985[4]);
                float _21272 = fast::min(_21252, _27985[2]);
                float _21277 = fast::max(_21252, _27985[2]);
                float _21282 = fast::min(_21262, _21257);
                float _21287 = fast::max(_21262, _21257);
                float _21297 = fast::max(_21272, _21282);
                float _21302 = fast::min(_21277, _21267);
                float _21307 = fast::max(_21277, _21267);
                float _21317 = fast::max(_21297, _21302);
                float _21322 = fast::min(_21287, _21307);
                spvUnsafeArray<float, 5> _27984 = spvUnsafeArray<float, 5>({ fast::min(_21272, _21282), fast::min(_21297, _21302), fast::min(_21317, _21322), fast::max(_21317, _21322), fast::max(_21287, _21307) });
                spvUnsafeArray<float, 5> _25662 = _27984;
                float _29837;
                if (fast::min(_25655[4], _25662[4]) > 1.1754943508222875079687365372222e-38)
                {
                    float _29836;
                    _29836 = 65503.0;
                    float _30584;
                    int _30699;
                    int _30700;
                    for (int _29835 = 0, _30299 = 0, _30300 = 0; (_29835 < 5) && (_29836 < 65504.0); _30300 = _30700, _30299 = _30699, _29836 = _30584, _29835++)
                    {
                        float _20776 = _25655[_30299] - _25662[_30300];
                        if (abs(_20776) > 6.099999882280826568603515625e-05)
                        {
                            float _21365 = fast::max(_25655[_30299], _25662[_30300]);
                            float _30301;
                            if (_21365 != 0.0)
                            {
                                _30301 = fast::min(_25655[_30299], _25662[_30300]) / _21365;
                            }
                            else
                            {
                                _30301 = 0.0;
                            }
                            float _20791 = sign(_20776) * (1.0 - _30301);
                            int _20809 = _30299 + int(_25655[_30299] < _25662[_30300]);
                            _30700 = _30300 + int(_25655[_20809] >= _25662[_30300]);
                            _30699 = _20809;
                            _30584 = (abs(_20791) < abs(_29836)) ? _20791 : _29836;
                        }
                        else
                        {
                            _30700 = _30300;
                            _30699 = _30299;
                            _30584 = 65504.0;
                        }
                    }
                    _29837 = _29836;
                }
                else
                {
                    _29837 = 65503.0;
                }
                _29838 = _29837 * float(_29837 < 65503.0);
            }
            else
            {
                _29838 = 0.0;
            }
            float4 _29454 = float4(0.0);
            _29454.x = _29838;
            float _29845;
            if (_29838 != 0.0)
            {
                _29845 = sign(_29838);
            }
            else
            {
                _29845 = 0.0;
            }
            _29454.y = _29845;
            _29454.z = 1.0;
            float4 _21380 = (((_29352 + _29386) + _29420) + _29454) * 0.25;
            rw_spd_mip0.write(float4(_21380.xy, 0.0, 0.0), uint2((_2648 + int2(_2684, _2720))));
            if (cbSPD.mips <= 1u)
            {
                break;
            }
            float4 _21467 = spvQuadSwap(_7460, 0u);
            float4 _21469 = spvQuadSwap(_7460, 1u);
            float4 _21471 = spvQuadSwap(_7460, 2u);
            float4 _21486 = (((_7460 + _21467) + _21469) + _21471) * 0.25;
            float4 _21499 = spvQuadSwap(_12100, 0u);
            float4 _21501 = spvQuadSwap(_12100, 1u);
            float4 _21503 = spvQuadSwap(_12100, 2u);
            float4 _21518 = (((_12100 + _21499) + _21501) + _21503) * 0.25;
            float4 _21531 = spvQuadSwap(_16740, 0u);
            float4 _21533 = spvQuadSwap(_16740, 1u);
            float4 _21535 = spvQuadSwap(_16740, 2u);
            float4 _21550 = (((_16740 + _21531) + _21533) + _21535) * 0.25;
            float4 _21563 = spvQuadSwap(_21380, 0u);
            float4 _21565 = spvQuadSwap(_21380, 1u);
            float4 _21567 = spvQuadSwap(_21380, 2u);
            float4 _21582 = (((_21380 + _21563) + _21565) + _21567) * 0.25;
            if ((gl_LocalInvocationIndex % 4u) == 0u)
            {
                int2 _2796 = int2(_2397 * uint2(16u));
                uint _2798 = _2447 / 2u;
                int _2799 = int(_2798);
                uint _2801 = _2453 / 2u;
                int _2802 = int(_2801);
                float _21613 = _21486.x;
                rw_spd_mip1.write(float4(_21613, _21486.y, 0.0, 0.0), uint2((_2796 + int2(_2799, _2802))));
                spdIntermediateR[_2798][_2801] = _21613;
                spdIntermediateG[_2798][_2801] = _21486.y;
                spdIntermediateB[_2798][_2801] = _21486.z;
                spdIntermediateA[_2798][_2801] = _21486.w;
                uint _2822 = _2798 + 8u;
                int _2823 = int(_2822);
                float _21708 = _21518.x;
                rw_spd_mip1.write(float4(_21708, _21518.y, 0.0, 0.0), uint2((_2796 + int2(_2823, _2802))));
                spdIntermediateR[_2822][_2801] = _21708;
                spdIntermediateG[_2822][_2801] = _21518.y;
                spdIntermediateB[_2822][_2801] = _21518.z;
                spdIntermediateA[_2822][_2801] = _21518.w;
                uint _2850 = _2801 + 8u;
                int _2851 = int(_2850);
                float _21803 = _21550.x;
                rw_spd_mip1.write(float4(_21803, _21550.y, 0.0, 0.0), uint2((_2796 + int2(_2799, _2851))));
                spdIntermediateR[_2798][_2850] = _21803;
                spdIntermediateG[_2798][_2850] = _21550.y;
                spdIntermediateB[_2798][_2850] = _21550.z;
                spdIntermediateA[_2798][_2850] = _21550.w;
                float _21898 = _21582.x;
                rw_spd_mip1.write(float4(_21898, _21582.y, 0.0, 0.0), uint2((_2796 + int2(_2823, _2851))));
                spdIntermediateR[_2822][_2850] = _21898;
                spdIntermediateG[_2822][_2850] = _21582.y;
                spdIntermediateB[_2822][_2850] = _21582.z;
                spdIntermediateA[_2822][_2850] = _21582.w;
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
            float _22097 = spdIntermediateR[_2447][_2453];
            float _22101 = spdIntermediateG[_2447][_2453];
            float _22105 = spdIntermediateB[_2447][_2453];
            float4 _22110 = float4(_22097, _22101, _22105, spdIntermediateA[_2447][_2453]);
            float4 _22123 = spvQuadSwap(_22110, 0u);
            float4 _22125 = spvQuadSwap(_22110, 1u);
            float4 _22127 = spvQuadSwap(_22110, 2u);
            float4 _22142 = (((_22110 + _22123) + _22125) + _22127) * 0.25;
            bool _22065 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_22065)
            {
                uint _22075 = _2453 / 2u;
                float _22183 = _22142.x;
                rw_spd_mip2.write(float4(_22183, _22142.y, 0.0, 0.0), uint2((int2(_2397 * uint2(8u)) + int2(int(_2447 / 2u), int(_22075)))));
                uint _22087 = _2447 + (_22075 % 2u);
                spdIntermediateR[_22087][_2453] = _22183;
                spdIntermediateG[_22087][_2453] = _22142.y;
                spdIntermediateB[_22087][_2453] = _22142.z;
                spdIntermediateA[_22087][_2453] = _22142.w;
            }
            if (cbSPD.mips <= 3u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _22258 = _2638 + (_2453 % 2u);
                float _22300 = spdIntermediateR[_22258][_2641];
                float _22304 = spdIntermediateG[_22258][_2641];
                float _22308 = spdIntermediateB[_22258][_2641];
                float4 _22313 = float4(_22300, _22304, _22308, spdIntermediateA[_22258][_2641]);
                float4 _22326 = spvQuadSwap(_22313, 0u);
                float4 _22328 = spvQuadSwap(_22313, 1u);
                float4 _22330 = spvQuadSwap(_22313, 2u);
                float4 _22345 = (((_22313 + _22326) + _22328) + _22330) * 0.25;
                if (_22065)
                {
                    uint _22276 = _2453 / 2u;
                    float _22396 = _22345.x;
                    rw_spd_mip3.write(float4(_22396, _22345.y, 0.0, 0.0), uint2((int2(_2397 * uint2(4u)) + int2(int(_2447 / 2u), int(_22276)))));
                    uint _22288 = _2638 + _22276;
                    spdIntermediateR[_22288][_2641] = _22396;
                    spdIntermediateG[_22288][_2641] = _22345.y;
                    spdIntermediateB[_22288][_2641] = _22345.z;
                    spdIntermediateA[_22288][_2641] = _22345.w;
                }
            }
            if (cbSPD.mips <= 4u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _22460 = (_2447 * 4u) + _2453;
                uint _22462 = _2453 * 4u;
                float _22499 = spdIntermediateR[_22460][_22462];
                float _22503 = spdIntermediateG[_22460][_22462];
                float _22507 = spdIntermediateB[_22460][_22462];
                float4 _22512 = float4(_22499, _22503, _22507, spdIntermediateA[_22460][_22462]);
                float4 _22525 = spvQuadSwap(_22512, 0u);
                float4 _22527 = spvQuadSwap(_22512, 1u);
                float4 _22529 = spvQuadSwap(_22512, 2u);
                float4 _22544 = (((_22512 + _22525) + _22527) + _22529) * 0.25;
                if (_22065)
                {
                    uint _22475 = _2447 / 2u;
                    float _22605 = _22544.x;
                    rw_spd_mip4.write(float4(_22605, _22544.y, 0.0, 0.0), uint2((int2(_2397 * uint2(2u)) + int2(int(_22475), int(_2453 / 2u)))));
                    uint _22489 = _22475 + _2453;
                    spdIntermediateR[_22489][0u] = _22605;
                    spdIntermediateG[_22489][0u] = _22544.y;
                    spdIntermediateB[_22489][0u] = _22544.z;
                    spdIntermediateA[_22489][0u] = _22544.w;
                }
            }
            if (cbSPD.mips <= 5u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _22687 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
                float4 _22700 = spvQuadSwap(_22687, 0u);
                float4 _22702 = spvQuadSwap(_22687, 1u);
                float4 _22704 = spvQuadSwap(_22687, 2u);
                if (_22065)
                {
                    rw_spd_mip5.write(float4(((((_22687 + _22700) + _22702) + _22704) * 0.25).xy, 0.0, 0.0), uint2(int2(_2397)));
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
            uint _22815 = atomic_fetch_add_explicit((volatile device atomic_uint*)&_620.spdCounterValue, 1u, memory_order_relaxed);
            spdCounter = _22815;
        }
        threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
        if (spdCounter != (cbSPD.numWorkGroups - 1u))
        {
            break;
        }
        uint _22871;
        uint _22875;
        uint _22824 = atomic_exchange_explicit((volatile device atomic_uint*)&_620.spdCounterValue, 0u, memory_order_relaxed);
        do
        {
            _22871 = _2447 * 4u;
            int _22873 = int(_22871);
            _22875 = _2453 * 4u;
            int _22877 = int(_22875);
            int2 _22878 = int2(_22873, _22877);
            uint2 _22889 = uint2(_22878);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int _22899 = int(_22871 + 2u);
            int2 _22904 = int2(_22899, _22877);
            uint2 _22915 = uint2(_22904);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int _22929 = int(_22875 + 2u);
            int2 _22930 = int2(_22873, _22929);
            uint2 _22941 = uint2(_22930);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            int2 _22956 = int2(_22899, _22929);
            uint2 _22967 = uint2(_22956);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            spvImageFence(rw_spd_mip5);
            if (cbSPD.mips <= 7u)
            {
                break;
            }
            float4 _24588 = ((((((float4(rw_spd_mip5.read(uint2(_22878)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22889 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25) + ((((float4(rw_spd_mip5.read(uint2(_22904)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22915 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25)) + ((((float4(rw_spd_mip5.read(uint2(_22930)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22941 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25)) + ((((float4(rw_spd_mip5.read(uint2(_22956)).xy, 0.0, 0.0) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(0u, 1u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(1u, 0u)))).xy, 0.0, 0.0)) + float4(rw_spd_mip5.read(uint2(int2(_22967 + uint2(1u)))).xy, 0.0, 0.0)) * 0.25);
            float4 _24589 = _24588 * 0.25;
            spdIntermediateR[_2447][_2453] = _24589.x;
            spdIntermediateG[_2447][_2453] = _24589.y;
            spdIntermediateB[_2447][_2453] = _24589.z;
            spdIntermediateA[_2447][_2453] = _24589.w;
            break;
        } while(false);
        do
        {
            if (cbSPD.mips <= 8u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            float _24819 = spdIntermediateR[_2447][_2453];
            float _24823 = spdIntermediateG[_2447][_2453];
            float _24827 = spdIntermediateB[_2447][_2453];
            float4 _24832 = float4(_24819, _24823, _24827, spdIntermediateA[_2447][_2453]);
            float4 _24845 = spvQuadSwap(_24832, 0u);
            float4 _24847 = spvQuadSwap(_24832, 1u);
            float4 _24849 = spvQuadSwap(_24832, 2u);
            float4 _24864 = (((_24832 + _24845) + _24847) + _24849) * 0.25;
            bool _24787 = (gl_LocalInvocationIndex % 4u) == 0u;
            if (_24787)
            {
                uint _24809 = _2447 + ((_2453 / 2u) % 2u);
                spdIntermediateR[_24809][_2453] = _24864.x;
                spdIntermediateG[_24809][_2453] = _24864.y;
                spdIntermediateB[_24809][_2453] = _24864.z;
                spdIntermediateA[_24809][_2453] = _24864.w;
            }
            if (cbSPD.mips <= 9u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 64u)
            {
                uint _24980 = _2638 + (_2453 % 2u);
                float _25022 = spdIntermediateR[_24980][_2641];
                float _25026 = spdIntermediateG[_24980][_2641];
                float _25030 = spdIntermediateB[_24980][_2641];
                float4 _25035 = float4(_25022, _25026, _25030, spdIntermediateA[_24980][_2641]);
                float4 _25048 = spvQuadSwap(_25035, 0u);
                float4 _25050 = spvQuadSwap(_25035, 1u);
                float4 _25052 = spvQuadSwap(_25035, 2u);
                float4 _25067 = (((_25035 + _25048) + _25050) + _25052) * 0.25;
                if (_24787)
                {
                    uint _25010 = _2638 + (_2453 / 2u);
                    spdIntermediateR[_25010][_2641] = _25067.x;
                    spdIntermediateG[_25010][_2641] = _25067.y;
                    spdIntermediateB[_25010][_2641] = _25067.z;
                    spdIntermediateA[_25010][_2641] = _25067.w;
                }
            }
            if (cbSPD.mips <= 10u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 16u)
            {
                uint _25182 = _22871 + _2453;
                float _25221 = spdIntermediateR[_25182][_22875];
                float _25225 = spdIntermediateG[_25182][_22875];
                float _25229 = spdIntermediateB[_25182][_22875];
                float4 _25234 = float4(_25221, _25225, _25229, spdIntermediateA[_25182][_22875]);
                float4 _25247 = spvQuadSwap(_25234, 0u);
                float4 _25249 = spvQuadSwap(_25234, 1u);
                float4 _25251 = spvQuadSwap(_25234, 2u);
                float4 _25266 = (((_25234 + _25247) + _25249) + _25251) * 0.25;
                if (_24787)
                {
                    uint _25211 = (_2447 / 2u) + _2453;
                    spdIntermediateR[_25211][0u] = _25266.x;
                    spdIntermediateG[_25211][0u] = _25266.y;
                    spdIntermediateB[_25211][0u] = _25266.z;
                    spdIntermediateA[_25211][0u] = _25266.w;
                }
            }
            if (cbSPD.mips <= 11u)
            {
                break;
            }
            threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup | mem_flags::mem_texture);
            if (gl_LocalInvocationIndex < 4u)
            {
                float4 _25409 = float4(spdIntermediateR[gl_LocalInvocationIndex][0u], spdIntermediateG[gl_LocalInvocationIndex][0u], spdIntermediateB[gl_LocalInvocationIndex][0u], spdIntermediateA[gl_LocalInvocationIndex][0u]);
            }
            break;
        } while(false);
        break;
    } while(false);
}

