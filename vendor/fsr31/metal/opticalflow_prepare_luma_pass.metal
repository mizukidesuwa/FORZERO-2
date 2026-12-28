#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct cbOF_t
{
    int2 iInputLumaResolution;
    uint uOpticalFlowPyramidLevel;
    uint uOpticalFlowPyramidLevelCount;
    uint iFrameIndex;
    uint backbufferTransferFunction;
    float2 minMaxLuminance;
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(16u, 16u, 1u);

kernel void main0(constant cbOF_t& cbOF [[buffer(2)]], texture2d<float> r_input_color [[texture(0)]], texture2d<uint, access::write> rw_optical_flow_input [[texture(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _376 = int2(gl_GlobalInvocationID.xy);
    for (int _712 = 0; _712 < 2; _712++)
    {
        for (int _713 = 0; _713 < 2; _713++)
        {
            int2 _423 = (_376 * int2(2)) + int2(_713, _712);
            float4 _479 = r_input_color.read(uint2(_423), 0);
            float3 _428 = _479.xyz;
            float _717;
            if (cbOF.backbufferTransferFunction == 0u)
            {
                _717 = ((0.2125999927520751953125 * _479.x) + (0.715200006961822509765625 * _479.y)) + (0.072200000286102294921875 * _479.z);
            }
            else
            {
                float _718;
                if (cbOF.backbufferTransferFunction == 1u)
                {
                    float3 _527 = powr(_428, float3(0.01268330030143260955810546875));
                    float3 _513 = powr(fast::clamp(_527 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _527)), float3(6.277390003204345703125)) * (10000.0 / cbOF.minMaxLuminance.y);
                    float _589 = ((0.2626999914646148681640625 * _513.x) + (0.677999973297119140625 * _513.y)) + (0.0593000017106533050537109375 * _513.z);
                    float _716;
                    if (_589 <= 0.008856452070176601409912109375)
                    {
                        _716 = _589 * 903.29632568359375;
                    }
                    else
                    {
                        _716 = (powr(_589, 0.3333333432674407958984375) * 116.0) - 16.0;
                    }
                    _718 = _716 * 0.00999999977648258209228515625;
                }
                else
                {
                    float _719;
                    if (cbOF.backbufferTransferFunction == 2u)
                    {
                        float3 _651 = (_428 - float3(cbOF.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbOF.minMaxLuminance.y - cbOF.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        float _673 = ((0.2125999927520751953125 * _651.x) + (0.715200006961822509765625 * _651.y)) + (0.072200000286102294921875 * _651.z);
                        float _715;
                        if (_673 <= 0.008856452070176601409912109375)
                        {
                            _715 = _673 * 903.29632568359375;
                        }
                        else
                        {
                            _715 = (powr(_673, 0.3333333432674407958984375) * 116.0) - 16.0;
                        }
                        _719 = _715 * 0.00999999977648258209228515625;
                    }
                    else
                    {
                        _719 = 0.0;
                    }
                    _718 = _719;
                }
                _717 = _718;
            }
            rw_optical_flow_input.write(uint4(uint(_717 * 255.0), 0u, 0u, 0u), uint2(_423));
        }
    }
}

