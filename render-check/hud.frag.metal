#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float4 vColor [[user(locn0)]];
    float2 texcoord [[user(locn1)]];
};

fragment main0_out main0(main0_in in [[stage_in]], texture2d<float> atlas [[texture(0)]], texture2d<float> views [[texture(1)]], sampler atlasSmplr [[sampler(0)]], sampler viewsSmplr [[sampler(1)]])
{
    main0_out out = {};
    if (in.texcoord.x < (-0.5))
    {
        out.outColor = views.sample(viewsSmplr, (in.texcoord + float2(2.0, 0.0))) * in.vColor;
        return out;
    }
    float coverage;
    if (in.texcoord.x > 1.5)
    {
        float2 p = in.texcoord - float2(4.0, 0.0);
        float2 dx = dfdx(p);
        float2 dy = dfdy(p);
        float pixel = fast::max(9.9999997473787516355514526367188e-05, sqrt(fast::max((dx.x * dx.x) + (dy.x * dy.x), (dx.y * dx.y) + (dy.y * dy.y))));
        coverage = fast::clamp(0.5 + ((1.0 - length(p)) / pixel), 0.0, 1.0);
    }
    else
    {
        bool _100 = in.texcoord.x < 0.00200000009499490261077880859375;
        bool _106;
        if (_100)
        {
            _106 = in.texcoord.y < 0.00200000009499490261077880859375;
        }
        else
        {
            _106 = _100;
        }
        if (_106)
        {
            coverage = 1.0;
        }
        else
        {
            float2 dx_1 = dfdx(in.texcoord);
            float2 dy_1 = dfdy(in.texcoord);
            float2 footprint = (abs(dx_1) + abs(dy_1)) * float2(int2(atlas.get_width(), atlas.get_height()));
            if (fast::max(footprint.x, footprint.y) > 1.60000002384185791015625)
            {
                float2 a = (dx_1 + dy_1) * 0.25;
                float2 b = (dx_1 - dy_1) * 0.25;
                coverage = 0.25 * (((atlas.sample(atlasSmplr, (in.texcoord + a)).x + atlas.sample(atlasSmplr, (in.texcoord - a)).x) + atlas.sample(atlasSmplr, (in.texcoord + b)).x) + atlas.sample(atlasSmplr, (in.texcoord - b)).x);
            }
            else
            {
                coverage = atlas.sample(atlasSmplr, in.texcoord).x;
            }
        }
    }
    out.outColor = float4(in.vColor.xyz, in.vColor.w * coverage);
    return out;
}

