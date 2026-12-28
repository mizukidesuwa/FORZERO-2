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

struct r_optical_flow_scd
{
    uint r_optical_flow_scd_data[1];
};

constant uint3 gl_WorkGroupSize [[maybe_unused]] = uint3(8u, 8u, 1u);
constant float3 _2150 = {};
constant float4 _2247 = {};

constant spvUnsafeArray<int2, 4> _2230 = spvUnsafeArray<int2, 4>({ int2(0), int2(1, 0), int2(0, 1), int2(1) });

kernel void main0(const device r_optical_flow_scd& _405 [[buffer(0)]], constant cbFI_t& cbFI [[buffer(8)]], texture2d<float> r_inpainting_pyramid [[texture(1)]], texture2d<float> r_present_backbuffer [[texture(2)]], texture2d<float> r_current_interpolation_source [[texture(3)]], texture2d<float, access::read_write> rw_output [[texture(7)]], uint3 gl_GlobalInvocationID [[thread_position_in_grid]])
{
    do
    {
        if (any(gl_GlobalInvocationID.xy >= uint2(cbFI.displaySize)))
        {
            break;
        }
        int2 _964 = int2(gl_GlobalInvocationID.xy);
        spvImageFence(rw_output);
        float4 _1139 = rw_output.read(uint2(_964));
        float _1029 = _1139.w;
        bool _1031 = _1029 > 0.001000000047497451305389404296875;
        float4 _2164;
        if (_1031)
        {
            float2 _1159 = (float2(_964) + float2(0.5)) / float2(cbFI.displaySize);
            float4 _2146;
            int2 _2206;
            _2206 = cbFI.displaySize;
            _2146 = float4(0.0);
            int2 _1168;
            float4 _2213;
            for (int _2145 = 0; _2145 < 10; _2206 = _1168, _2146 = _2213, _2145++)
            {
                _1168 = _2206 / int2(2);
                float2 _1289 = (_1159 * float2(_1168)) - float2(0.5);
                int2 _1292 = int2(floor(_1289));
                float2 _1332 = fract(_1289);
                float _1301 = _1332.x;
                float _1302 = 1.0 - _1301;
                float _1304 = _1332.y;
                float _1305 = 1.0 - _1304;
                spvUnsafeArray<float, 4> _2084 = spvUnsafeArray<float, 4>({ _1302 * _1305, _1301 * _1305, _1302 * _1304, _1301 * _1304 });
                spvUnsafeArray<float, 4> _2060 = _2084;
                float4 _2208;
                _2208 = float4(0.0);
                float4 _2226;
                for (int _2207 = 0; _2207 < 4; _2208 = _2226, _2207++)
                {
                    int2 _1247 = _1292 + _2230[_2207];
                    if (all(uint2(_1247) < uint2(_1168)))
                    {
                        float4 _1347 = r_inpainting_pyramid.read(uint2(_1247), _2145);
                        float _1261 = _2060[_2207] * float(_1347.w > 0.0);
                        _2226 = _2208 + float4(_1347.xyz * _1261, _1261);
                    }
                    else
                    {
                        _2226 = _2208;
                    }
                }
                if (_2208.w > 0.0)
                {
                    _2213 = _2146 + (float4(_2208.xyz / float3(_2208.w), 1.0) * (powr(1.0 - (float(_2145) * 0.100000001490116119384765625), 3.0) * _2208.w));
                }
                else
                {
                    _2213 = _2146;
                }
            }
            float3 _1363 = mix(_1139.xyz, (_2146.xyz / float3(_2146.w)) * float(cbFI.displaySize.x > 0), float3(_1029));
            float4 _2100;
            _2100.x = _1363.x;
            _2100.y = _1363.y;
            _2100.z = _1363.z;
            _2164 = _2100;
        }
        else
        {
            _2164 = _1139;
        }
        float4 _2165;
        bool _2168;
        if (cbFI.HUDLessAttachedFactor == 1)
        {
            float3 _1373 = r_current_interpolation_source.read(uint2(_964), 0).xyz;
            float3 _1058 = r_present_backbuffer.read(uint2(_964), 0).xyz;
            float4 _2166;
            bool _2170;
            if (any(abs(_1373 - _1058) > float3(0.0)))
            {
                float3 _2148;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1461 = fast::clamp((_1373 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1434 = powr((_1373 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _2148 = (_1461 * (_1373 * float3(0.077399380505084991455078125))) + (((-_1461) * _1434) + _1434);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1495 = powr(_1373, float3(0.01268330030143260955810546875));
                        _2148 = powr(fast::clamp(_1495 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1495)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _2148 = (_1373 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _2148 = _2150;
                        break;
                    }
                }
                float3 _2152;
                switch (cbFI.backBufferTransferFunction)
                {
                    case 0u:
                    {
                        float3 _1663 = fast::clamp((_1058 - float3(0.040449999272823333740234375)) * float3(as_type<float>(0xff800000u /* -inf */)), float3(0.0), float3(1.0));
                        float3 _1636 = powr((_1058 * float3(0.94786727428436279296875)) + float3(0.0521326996386051177978515625), float3(2.400000095367431640625));
                        _2152 = (_1663 * (_1058 * float3(0.077399380505084991455078125))) + (((-_1663) * _1636) + _1636);
                        break;
                    }
                    case 1u:
                    {
                        float3 _1697 = powr(_1058, float3(0.01268330030143260955810546875));
                        _2152 = powr(fast::clamp(_1697 - float3(0.835937976837158203125), float3(0.0), float3(1.0)) / (float3(18.85160064697265625) - (float3(18.6875) * _1697)), float3(6.277390003204345703125)) * (10000.0 / cbFI.minMaxLuminance.y);
                        break;
                    }
                    case 2u:
                    {
                        _2152 = (_1058 - float3(cbFI.minMaxLuminance.x * 0.012500000186264514923095703125)) / float3((cbFI.minMaxLuminance.y - cbFI.minMaxLuminance.x) * 0.012500000186264514923095703125);
                        break;
                    }
                    default:
                    {
                        _2152 = _2150;
                        break;
                    }
                }
                float _1846 = fast::max(_2148.x, _2152.x);
                float _2156;
                if (_1846 != 0.0)
                {
                    _2156 = fast::min(_2148.x, _2152.x) / _1846;
                }
                else
                {
                    _2156 = 0.0;
                }
                float _1878 = fast::max(_2148.y, _2152.y);
                float _2157;
                if (_1878 != 0.0)
                {
                    _2157 = fast::min(_2148.y, _2152.y) / _1878;
                }
                else
                {
                    _2157 = 0.0;
                }
                float _1910 = fast::max(_2148.z, _2152.z);
                float _2158;
                if (_1910 != 0.0)
                {
                    _2158 = fast::min(_2148.z, _2152.z) / _1910;
                }
                else
                {
                    _2158 = 0.0;
                }
                float3 _1927 = fast::clamp(float3(fast::clamp((1.0 - _2156) * 10.0, 0.0, 1.0), fast::clamp((1.0 - _2157) * 10.0, 0.0, 1.0), fast::clamp((1.0 - _2158) * 10.0, 0.0, 1.0)), float3(0.0), float3(1.0));
                float _1823 = fast::max(_1927.x, fast::max(_1927.y, _1927.z));
                bool _1072 = _1823 > 0.001000000047497451305389404296875;
                float4 _2167;
                if (_1072)
                {
                    float3 _1942 = mix(_2164.xyz, _1058, float3(_1823));
                    float4 _2115;
                    _2115.x = _1942.x;
                    _2115.y = _1942.y;
                    _2115.z = _1942.z;
                    _2167 = _2115;
                }
                else
                {
                    _2167 = _2164;
                }
                _2170 = _1072 ? true : _1031;
                _2166 = _2167;
            }
            else
            {
                _2170 = _1031;
                _2166 = _2164;
            }
            _2168 = _2170;
            _2165 = _2166;
        }
        else
        {
            _2168 = _1031;
            _2165 = _2164;
        }
        float4 _2183;
        bool _2184;
        if ((cbFI.dispatchFlags & 1u) != 0u)
        {
            float3 _1094 = _2165.xyz;
            int _1949 = _964.x;
            float3 _2177;
            bool _2181;
            if (_1949 < 16)
            {
                float3 _2122 = _1094;
                _2122.y = 1.0;
                _2181 = true;
                _2177 = _2122;
            }
            else
            {
                bool _1959 = _1949 > (cbFI.displaySize.x - 16);
                float3 _2178;
                if (_1959)
                {
                    _2178 = _1094 + float3(cbFI.debugBarColor);
                }
                else
                {
                    _2178 = _1094;
                }
                _2181 = _1959 ? true : _2168;
                _2177 = _2178;
            }
            float4 _2125;
            _2125.x = _2177.x;
            _2125.y = _2177.y;
            _2125.z = _2177.z;
            _2184 = _2181;
            _2183 = _2125;
        }
        else
        {
            _2184 = _2168;
            _2183 = _2165;
        }
        bool _2204;
        float4 _2205;
        if ((cbFI.dispatchFlags & 2u) != 0u)
        {
            float3 _1112 = _2183.xyz;
            int _1980 = _964.y;
            bool _1981 = _1980 < 32;
            bool _1985;
            if (_1981)
            {
                _1985 = cbFI.reset == 1;
            }
            else
            {
                _1985 = _1981;
            }
            float3 _2190;
            bool _2198;
            if (_1985)
            {
                float3 _2132 = _1112;
                _2132.x = 1.0;
                _2198 = true;
                _2190 = _2132;
            }
            else
            {
                bool _1991 = _1980 > 32;
                bool _1997;
                if (_1991)
                {
                    _1997 = _1980 < 64;
                }
                else
                {
                    _1997 = _1991;
                }
                bool _2001;
                if (_1997)
                {
                    uint _2185;
                    do
                    {
                        if (any(bool2(false)))
                        {
                            _2185 = 0u;
                            break;
                        }
                        _2185 = _405.r_optical_flow_scd_data[1];
                        break;
                    } while(false);
                    _2001 = (_2185 & 15u) != 0u;
                }
                else
                {
                    _2001 = _1997;
                }
                float3 _2191;
                if (_2001)
                {
                    float3 _2138 = _1112;
                    _2138.z = 1.0;
                    _2191 = _2138;
                }
                else
                {
                    _2191 = _1112;
                }
                _2198 = _2001 ? true : _2184;
                _2190 = _2191;
            }
            float4 _2140;
            _2140.x = _2190.x;
            _2140.y = _2190.y;
            _2140.z = _2190.z;
            _2205 = _2140;
            _2204 = _2198;
        }
        else
        {
            _2205 = _2183;
            _2204 = _2184;
        }
        if (_2204)
        {
            rw_output.write(float4(_2205.xyz, 1.0), uint2(_964));
        }
        break;
    } while(false);
}

