#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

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

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);

kernel void main0(constant cbFSR3UPSCALER_t& cbFSR3Upscaler [[buffer(9)]], texture2d<float> r_input_exposure [[texture(0)]], texture2d<float> r_dilated_reactive_masks [[texture(1)]], texture2d<float> r_dilated_motion_vectors [[texture(2)]], texture2d<float> r_luma_history [[texture(4)]], texture2d<float> r_current_luma [[texture(6)]], texture2d<float, access::write> rw_luma_history [[texture(7)]], texture2d<float, access::write> rw_luma_instability [[texture(8)]], sampler s_LinearClamp [[sampler(1)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    int2 _627 = int2(gl_GlobalInvocationID.xy);
    float2 _814 = r_dilated_motion_vectors.read(uint2(_627), 0).xy;
    float2 _706 = float2(cbFSR3Upscaler.iRenderSize);
    float2 _707 = (float2(_627) + float2(0.5)) / _706;
    float2 _717 = float2(cbFSR3Upscaler.iPreviousFrameRenderSize);
    float2 _722 = (_707 + (cbFSR3Upscaler.fPreviousFrameJitter / _717)) + _814;
    float _838 = _722.x;
    bool _839 = _838 >= 0.0;
    bool _845;
    if (_839)
    {
        _845 = _838 <= 1.0;
    }
    else
    {
        _845 = _839;
    }
    bool _857;
    if (_845)
    {
        float _848 = _722.y;
        bool _849 = _848 >= 0.0;
        bool _855;
        if (_849)
        {
            _855 = _848 <= 1.0;
        }
        else
        {
            _855 = _849;
        }
        _857 = _855;
    }
    else
    {
        _857 = _845;
    }
    float4 _1318;
    float _1323;
    if (_857)
    {
        float2 _887 = float2(cbFSR3Upscaler.iMaxRenderSize);
        float2 _888 = fast::max(float2(0.5), fast::min((_707 + (cbFSR3Upscaler.fJitter / _706)) * _706, _706 - float2(0.5))) / _887;
        float4 _906 = r_dilated_reactive_masks.sample(s_LinearClamp, _888, level(0.0));
        float4 _1322;
        float _1324;
        if (fast::clamp(_906.w, 0.0, 1.0) > 0.89999997615814208984375)
        {
            float4 _977 = r_input_exposure.read(uint2(int2(0)), 0);
            float _978 = _977.x;
            float _756 = r_current_luma.sample(s_LinearClamp, _888, level(0.0)).x * ((_978 == 0.0) ? 1.0 : _978);
            float4 _1041 = r_input_exposure.read(uint2(int2(0)), 0);
            float _1042 = _1041.x;
            float4 _1277 = (r_luma_history.sample(s_LinearClamp, (fast::max(float2(0.5), fast::min(_722 * _717, _717 - float2(0.5))) / _887), level(0.0)) * cbFSR3Upscaler.fDeltaPreExposure) * ((_1042 == 0.0) ? 1.0 : _1042);
            float _1112 = _756 - _1277.x;
            float _1202 = fast::max(_756, _1277.x);
            float _1311;
            if (_1202 != 0.0)
            {
                _1311 = fast::min(_756, _1277.x) / _1202;
            }
            else
            {
                _1311 = 1.0;
            }
            float _1316;
            if (_1311 < 1.0)
            {
                float _1313;
                _1313 = _1311;
                float _1329;
                for (int _1312 = 1; _1312 <= 3; _1313 = _1329, _1312++)
                {
                    float _1230 = fast::max(_756, _1277[_1312]);
                    float _1325;
                    if (_1230 != 0.0)
                    {
                        _1325 = fast::min(_756, _1277[_1312]) / _1230;
                    }
                    else
                    {
                        _1325 = 0.0;
                    }
                    if (sign(_1112) == sign(_756 - _1277[_1312]))
                    {
                        _1329 = fast::max(_1313, _1325);
                    }
                    else
                    {
                        _1329 = _1313;
                    }
                }
                _1316 = float(_1313 > _1311);
            }
            else
            {
                _1316 = 0.0;
            }
            _1277.w = _1277.z;
            _1277.z = _1277.y;
            _1277.y = _1277.x;
            _1277.x = _756;
            float4 _1245 = r_input_exposure.read(uint2(int2(0)), 0);
            float _1246 = _1245.x;
            float4 _1168 = _1277;
            float4 _1170 = _1168 / float4((_1246 == 0.0) ? 1.0 : _1246);
            _1277 = _1170;
            _1324 = (_1316 * float(_1277.w != 0.0)) * ((((1.0 - fast::clamp(length(_814 * float2(3840.0, 2160.0)) * 0.0500000007450580596923828125, 0.0, 1.0)) * (1.0 - fast::clamp(_906.y, 0.0, 1.0))) * (1.0 - fast::clamp(_906.x, 0.0, 1.0))) * (1.0 - fast::clamp(_906.z, 0.0, 1.0)));
            _1322 = _1170;
        }
        else
        {
            _1324 = 0.0;
            _1322 = float4(0.0);
        }
        _1323 = _1324;
        _1318 = _1322;
    }
    else
    {
        _1323 = 0.0;
        _1318 = float4(0.0);
    }
    rw_luma_history.write(_1318, uint2(_627));
    rw_luma_instability.write(float4(_1323, 0.0, 0.0, 0.0), uint2(_627));
}

