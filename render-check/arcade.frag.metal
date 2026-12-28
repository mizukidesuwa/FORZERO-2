#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct Time
{
    float clock;
};

struct main0_out
{
    float4 pixel [[color(0)]];
};

struct main0_in
{
    float3 normal [[user(locn0)]];
    float3 base [[user(locn1)]];
    float3 world [[user(locn2)]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant Time& _75 [[buffer(0)]])
{
    main0_out out = {};
    float3 n = fast::normalize(in.normal);
    float3 key = float3(0.910000026226043701171875, 0.87999999523162841796875, 1.0) * (0.430000007152557373046875 + (0.4799999892711639404296875 * fast::max(0.0, dot(n, float3(-0.51268589496612548828125, 0.7887475490570068359375, 0.339161455631256103515625)))));
    float3 tint = mix(float3(0.1599999964237213134765625, 1.0, 0.9700000286102294921875), float3(1.0, 0.519999980926513671875, 0.189999997615814208984375), float3(smoothstep(-0.2800000011920928955078125, 0.2800000011920928955078125, in.world.z)));
    float3 screen = float3(0.579999983310699462890625, 1.37999999523162841796875, sign(in.world.z) * 0.6349999904632568359375) - in.world;
    float glow = 1.0 / (1.0 + (3.7999999523162841796875 * dot(screen, screen)));
    float light = 0.560000002384185791015625 + (0.439999997615814208984375 * sin((_75.clock * 5.0) + (in.world.z * 5.0)));
    float3 rgb = in.base * ((key + (float3(0.14000000059604644775390625, 0.2899999916553497314453125, 0.4199999868869781494140625) * fast::max(0.0, -n.x))) + (((tint * 1.09000003337860107421875) * fast::max(0.0, n.x)) * glow));
    float bright = smoothstep(0.990999996662139892578125, 1.0, fast::max(in.base.x, fast::max(in.base.y, in.base.z)));
    rgb += (((in.base * bright) * 0.709999978542327880859375) + ((tint * (0.039999999105930328369140625 + (0.12999999523162841796875 * light))) * glow));
    rgb += ((float3(0.12999999523162841796875, 0.0240000002086162567138671875, 0.078000001609325408935546875) * fast::max(0.0, -n.z)) * fast::max(0.0, 1.0 - (abs(in.world.z) * 0.449999988079071044921875)));
    if (in.world.y < 0.07999999821186065673828125)
    {
        float stripe = exp((-12.0) * abs(abs(in.world.z) - 1.2400000095367431640625));
        rgb += ((tint * ((stripe * 0.4099999964237213134765625) + (0.189999997615814208984375 * glow))) * fast::max(0.0, 1.0 - (abs(in.world.x - 0.20999999344348907470703125) * 0.5)));
        rgb += (float3(0.119999997317790985107421875, 0.046999998390674591064453125, 0.119999997317790985107421875) * exp((-2.0) * abs(in.world.z + 1.75)));
    }
    rgb = mix(rgb, float3(0.0610000006854534149169921875, 0.056000001728534698486328125, 0.1459999978542327880859375), float3(smoothstep(1.5499999523162841796875, 4.30000019073486328125, length(in.world - float3(0.300000011920928955078125, 1.0, 0.0))) * 0.519999980926513671875));
    out.pixel = float4(rgb, 1.0);
    return out;
}

