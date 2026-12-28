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

struct RadTransferUBO
{
    float4 uParams;
};

constant spvUnsafeArray<int3, 6> _150 = spvUnsafeArray<int3, 6>({ int3(1, 0, 0), int3(-1, 0, 0), int3(0, 0, 1), int3(0, 0, -1), int3(0, 1, 0), int3(0, -1, 0) });

struct main0_out
{
    float4 outColor [[color(0)]];
};

static inline __attribute__((always_inline))
int3 probe(thread float4& gl_FragCoord)
{
    int2 xy = int2(gl_FragCoord.xy);
    return int3(spvSMod(xy.x, 64), (xy.x / 64) + ((xy.y / 64) * 4), spvSMod(xy.y, 64));
}

static inline __attribute__((always_inline))
int2 atlasPixel(thread const int3& p)
{
    return p.xz + (int2(spvSMod(p.y, 4), p.y / 4) * int2(64));
}

static inline __attribute__((always_inline))
float4 readCell(texture2d<float> tex, sampler texSmplr, thread const int3& p)
{
    bool _78 = any(p < int3(0));
    bool _87;
    if (!_78)
    {
        _87 = any(p >= int3(64, 16, 64));
    }
    else
    {
        _87 = _78;
    }
    if (_87)
    {
        return float4(0.0);
    }
    int3 param = p;
    return tex.read(uint2(atlasPixel(param)), 0);
}

fragment main0_out main0(constant RadTransferUBO& _107 [[buffer(0)]], texture2d<float> uIncoming [[texture(0)]], texture2d<float> uMaterial [[texture(1)]], sampler uIncomingSmplr [[sampler(0)]], sampler uMaterialSmplr [[sampler(1)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    int3 p = probe(gl_FragCoord);
    bool second = _107.uParams.x > 0.5;
    float3 energy = float3(0.0);
    float shelter = 0.0;
    float4 _168;
    for (int i = 0; i < 6; i++)
    {
        float visibility = 1.0;
        for (int j = 1; j <= 4; j++)
        {
            int3 q = p + (_150[i] * int3(j));
            int3 param = q;
            float4 source = readCell(uIncoming, uIncomingSmplr, param);
            if (second)
            {
                int3 param_1 = q;
                _168 = readCell(uMaterial, uMaterialSmplr, param_1);
            }
            else
            {
                _168 = source;
            }
            float4 surface = _168;
            float cover = surface.w * visibility;
            float3 outgoing = (source.xyz * source.xyz) * 2.0;
            if (second)
            {
                outgoing *= (surface.xyz * surface.xyz);
            }
            energy += (outgoing * (cover / (0.7599999904632568359375 + (0.23999999463558197021484375 * float(j * j)))));
            visibility *= (1.0 - surface.w);
        }
        if (i < 5)
        {
            shelter += ((1.0 - visibility) * ((i == 4) ? 0.4799999892711639404296875 : 0.12999999523162841796875));
        }
    }
    energy *= 0.16666667163372039794921875;
    if (second)
    {
        int3 param_2 = p;
        float4 previous = readCell(uIncoming, uIncomingSmplr, param_2);
        energy += ((previous.xyz * previous.xyz) * 2.0);
        shelter = previous.w;
    }
    out.outColor = float4(sqrt(fast::max(float3(0.0), energy * 0.5)), shelter);
    return out;
}

