#pragma clang diagnostic ignored "-Wmissing-prototypes"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

// Implementation of the GLSL mod() function, which is slightly different than Metal fmod()
template<typename Tx, typename Ty>
inline Tx mod(Tx x, Ty y)
{
    return x - y * floor(x / y);
}

template <typename T>
static inline depth2d<T> spvDepthCast(texture2d<T> t)
{
    return reinterpret_cast<thread const depth2d<T> &>(t);
}

template <typename T>
static inline depth2d_array<T> spvDepthCast(texture2d_array<T> t)
{
    return reinterpret_cast<thread const depth2d_array<T> &>(t);
}

template <typename T>
static inline depthcube<T> spvDepthCast(texturecube<T> t)
{
    return reinterpret_cast<thread const depthcube<T> &>(t);
}

template <typename T>
static inline depthcube_array<T> spvDepthCast(texturecube_array<T> t)
{
    return reinterpret_cast<thread const depthcube_array<T> &>(t);
}

struct FragUBO
{
    float4x4 uVp;
    float4 uEye;
    float4 uSun;
    float4 uSunColor;
    float4 uFillLow;
    float4 uFillHigh;
    float4 uFogColor;
    float4 uSunScatter;
    float4 uParams;
    float4 uRiderPos;
    float4 uRiderFwd;
    float4 uHeadPos;
    float4 uScreenSize;
    float4 uCoverDomain;
    float4 uMatProps;
    float4 uLightSite[6];
    float4 uLightRgb[6];
    float4 uStreetBounds;
    float4 uLightMeta;
    float4 uPaintTint;
    float4 uCanopyDomain;
    float4 uDeck;
    float4 uAir;
    float4 uSurface;
    float4 uLeaves;
    float4 uRearContact;
    float4 uFrontContact;
    float4 uBlockers[5];
};

struct main0_out
{
    float4 outColor [[color(0)]];
};

struct main0_in
{
    float3 vWorld [[user(locn0)]];
    float3 vNormal [[user(locn1)]];
    float3 vColor [[user(locn2)]];
    float2 vUv [[user(locn3)]];
    float4 vFarShadow [[user(locn4)]];
    float4 vNearShadow [[user(locn5)]];
    float4 vIndirect [[user(locn6)]];
    float vWallSeed [[user(locn7), flat]];
    float vVolumeWeight [[user(locn10)]];
};

static inline __attribute__((always_inline))
float ign(thread const float2& xy)
{
    return fract(52.98291778564453125 * fract(dot(xy, float2(0.067110560834407806396484375, 0.005837149918079376220703125))));
}

static inline __attribute__((always_inline))
float3 applyFog(thread const float3& color, thread const float3& viewDir, thread const float3& sunDir, constant FragUBO& _233, thread float3& vWorld)
{
    float3 delta = vWorld - _233.uEye.xyz;
    float d = length(delta.xz) + (abs(delta.y) * 0.20000000298023223876953125);
    float wetness = _233.uParams.y;
    float air = exp2((-fast::max(0.0, (vWorld.y + _233.uEye.y) - 3.0)) * (0.3400000035762786865234375 * _233.uFogColor.w));
    float optical = fast::max(0.0, d - mix(24.0, 16.0, wetness)) * _233.uParams.x;
    float haze = fast::min(0.943000018596649169921875, 1.0 - exp2((-optical) * (0.85000002384185791015625 + (1.11000001430511474609375 * air))));
    float forward = fast::max(dot(-viewDir, sunDir), 0.0);
    float beam = forward * forward;
    float sunAlign = (beam * beam) * forward;
    float3 fogColor = mix(_233.uFogColor.xyz, _233.uSunScatter.xyz, float3(sunAlign * 0.540000021457672119140625));
    fogColor *= (0.920000016689300537109375 + (0.180000007152557373046875 * air));
    float band = exp2((-abs(delta.y)) * 0.0610000006854534149169921875);
    haze = fast::min(0.939999997615814208984375, haze * (0.730000019073486328125 + (0.23000000417232513427734375 * band)));
    fogColor *= mix(float3(0.660000026226043701171875, 0.819999992847442626953125, 1.03999996185302734375), float3(1.190000057220458984375, 1.07000005245208740234375, 0.9900000095367431640625), float3(band));
    float farHaze = smoothstep(160.0, 610.0, d);
    float mist = exp2((-abs(delta.y + 3.0)) * mix(0.125, 0.0170000009238719940185546875, farHaze));
    fogColor += (float3(0.25, 0.1459999978542327880859375, 0.079000003635883331298828125) * ((wetness * mist) * mix(1.0, 0.560000002384185791015625, farHaze)));
    haze *= mix(1.0, 0.7599999904632568359375 + (0.23999999463558197021484375 * mist), wetness);
    if (_233.uSun.w > 0.001000000047497451305389404296875)
    {
        float distanceAir = 1.0 - exp2((-fast::max(0.0, d - 38.0)) * 0.00340000004507601261138916015625);
        haze = mix(haze, fast::min(0.86000001430511474609375, fast::max(haze, distanceAir)), _233.uSun.w);
        float3 clearFog = mix(float3(0.1640000045299530029296875, 0.3170000016689300537109375, 0.53100001811981201171875), _233.uFogColor.xyz + (_233.uSunScatter.xyz * 0.0900000035762786865234375), float3((smoothstep(58.0, 320.0, d) * 0.439999997615814208984375) + (sunAlign * 0.4199999868869781494140625)));
        fogColor = mix(fogColor, clearFog, float3(_233.uSun.w));
    }
    if (_233.uAir.w > 0.0)
    {
        float horizon = 1.0 - smoothstep(0.0199999995529651641845703125, 0.36000001430511474609375, abs(viewDir.y));
        float extinction = 1.0 - exp((-_233.uAir.w) * fast::max(0.0, d - 24.0));
        haze = mix(haze, fast::max(haze, extinction), _233.uAir.x * horizon);
        fogColor = mix(fogColor, _233.uFogColor.xyz + ((_233.uSunScatter.xyz * 0.180000007152557373046875) * sunAlign), float3(_233.uAir.x * farHaze));
        float humidity = fast::max(_233.uLightMeta.w, 0.7400000095367431640625 * fast::max(wetness, _233.uLightMeta.y));
        float low = 1.0 - smoothstep(1.0, 31.0, vWorld.y - _233.uFillHigh.w);
        float depth = smoothstep(44.0, 230.0, d);
        float veil = (low * depth) * (0.100000001490116119384765625 + (0.3499999940395355224609375 * humidity));
        haze += (veil * (1.0 - haze));
        fogColor = mix(fogColor, _233.uFogColor.xyz + ((_233.uSunScatter.xyz * 0.2800000011920928955078125) * sunAlign), float3(veil));
    }
    return mix(color, fogColor, float3(haze));
}

static inline __attribute__((always_inline))
float hash(thread const float2& p)
{
    float3 q = fract(float3(p.xyx) * 0.103100001811981201171875);
    q += float3(dot(q, q.yzx + float3(33.3300018310546875)));
    return fract((q.x + q.y) * q.z);
}

static inline __attribute__((always_inline))
float insetRect(thread const float2& p, thread const float2& halfSize, thread const float2& aa)
{
    float2 inside = float2(1.0) - smoothstep(halfSize - aa, halfSize + aa, abs(p));
    return inside.x * inside.y;
}

static inline __attribute__((always_inline))
float fieldDistance(thread const float3& p, thread const float2& uv, constant FragUBO& _233)
{
    if (_233.uDeck.x > 0.0)
    {
        float2 eye = abs(p.xz - _233.uEye.xz);
        return fast::max(eye.x, eye.y) * 0.0043939393945038318634033203125;
    }
    return fast::max(abs(uv.x), abs(uv.y));
}

static inline __attribute__((always_inline))
float4 localSky(thread const float3& pos, thread const float& blur, constant FragUBO& _233, texture2d<float> uCanopy, sampler uCanopySmplr)
{
    if (_233.uCanopyDomain.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 rel = pos - _233.uCanopyDomain.xyz;
    float2 uv = rel.xz * _233.uCanopyDomain.w;
    float3 param = pos;
    float2 param_1 = uv;
    float radius = fieldDistance(param, param_1, _233);
    if (radius >= 0.2899999916553497314453125)
    {
        return float4(0.0);
    }
    float influence = 1.0 - smoothstep(0.189999997615814208984375, 0.2899999916553497314453125, radius);
    float lod = blur + log2(fast::max(float(int2(uCanopy.get_width(), uCanopy.get_height()).x), 1.0) / 512.0);
    float4 sampleField = uCanopy.sample(uCanopySmplr, (float2(0.5) + uv), level(lod));
    float ceiling = ((sampleField.w - 0.5) * 128.0) - rel.y;
    return float4(sampleField.xyz, influence * smoothstep(0.3499999940395355224609375, 3.5, ceiling));
}

static inline __attribute__((always_inline))
float3 frontageColor(thread float3& wall, thread const float3& baseVColor, thread const float3& n, thread const float3& viewDir, thread const float& wallSeed, thread const float2& footprint, thread const float& daylight, thread const float& wetness, constant FragUBO& _233, texture2d<float> uCanopy, sampler uCanopySmplr, thread float2& vUv, thread float3& vWorld)
{
    float family = floor((vUv.x + 9.9999997473787516355514526367188e-05) / 128.0);
    float2 uv = float2(vUv.x - (family * 128.0), (-vUv.y) - 32.0);
    float2 aa = fast::clamp(footprint * 0.550000011920928955078125, float2(0.000600000028498470783233642578125), float2(0.2199999988079071044921875));
    float pitch = fast::max(footprint.x, footprint.y);
    if (daylight > 0.001000000047497451305389404296875)
    {
        pitch = fast::max(pitch, (daylight * 0.2700000107288360595703125) * smoothstep(108.0, 370.0, length(_233.uEye.xyz - vWorld)));
    }
    float2 p = fract(uv) - float2(0.5);
    bool curtain = family == 11.0;
    bool metal = (curtain || (family == 2.0)) || (family == 5.0);
    bool shop = family == 3.0;
    bool base = family == 4.0;
    bool residence = family == 12.0;
    bool classroom = residence || (family == 10.0);
    bool arcade = family == 9.0;
    bool arch = arcade || (family == 8.0);
    bool stone = (base || arcade) || (family == 1.0);
    bool brickwork = family == 6.0;
    float3 distant = wall * select(float3(0.88999998569488525390625, 0.89999997615814208984375, 0.89999997615814208984375), float3(0.7400000095367431640625, 0.829999983310699462890625, 0.87000000476837158203125), bool3(metal));
    if (pitch >= 0.7200000286102294921875)
    {
        return select(distant, wall, bool3(brickwork));
    }
    float close = 1.0 - smoothstep(0.1599999964237213134765625, 0.699999988079071044921875, pitch * (stone ? 6.0 : 24.0));
    if ((((!metal) && (!shop)) && (!classroom)) && (close > 0.0))
    {
        float2 brickUV = uv * select(float2(10.0, 24.0), float2(3.0, 6.0), bool2(stone));
        brickUV.x += (0.5 * mod(floor(brickUV.y), 2.0));
        float2 mortar = abs(fract(brickUV) - float2(0.5));
        float joint = smoothstep(0.430000007152557373046875, 0.4900000095367431640625, fast::max(mortar.x, mortar.y));
        float2 param = floor(brickUV);
        wall *= (1.0 + (close * ((0.09600000083446502685546875 * joint) + (0.0900000035762786865234375 * (hash(param) - 0.5)))));
    }
    if (brickwork)
    {
        return wall;
    }
    float2 _756;
    if (curtain)
    {
        _756 = float2(0.477999985218048095703125, 0.4059999883174896240234375);
    }
    else
    {
        float2 _764;
        if (metal)
        {
            _764 = float2(0.435000002384185791015625, 0.3449999988079071044921875);
        }
        else
        {
            float2 _772;
            if (shop)
            {
                _772 = float2(0.4329999983310699462890625, 0.361000001430511474609375);
            }
            else
            {
                float2 _780;
                if (classroom)
                {
                    _780 = float2(0.3540000021457672119140625, 0.3120000064373016357421875);
                }
                else
                {
                    float2 _788;
                    if (arch)
                    {
                        _788 = float2(0.300000011920928955078125, 0.352999985218048095703125);
                    }
                    else
                    {
                        float2 _796;
                        if (base)
                        {
                            _796 = float2(0.2479999959468841552734375, 0.319999992847442626953125);
                        }
                        else
                        {
                            _796 = select(float2(0.26499998569488525390625, 0.3400000035762786865234375), float2(0.2750000059604644775390625, 0.328000009059906005859375), bool2(stone));
                        }
                        _788 = _796;
                    }
                    _780 = _788;
                }
                _772 = _780;
            }
            _764 = _772;
        }
        _756 = _764;
    }
    float2 size = _756;
    if (family == 7.0)
    {
        size = float2(0.310000002384185791015625, 0.2899999916553497314453125);
    }
    float3 _827;
    if (curtain)
    {
        _827 = wall * 0.810000002384185791015625;
    }
    else
    {
        float3 _835;
        if (metal)
        {
            _835 = float3(0.5099999904632568359375, 0.550000011920928955078125, 0.540000021457672119140625);
        }
        else
        {
            float3 _843;
            if (shop)
            {
                _843 = wall * 0.7200000286102294921875;
            }
            else
            {
                _843 = mix(wall, float3(0.89999997615814208984375, 0.85000002384185791015625, 0.7400000095367431640625), float3(0.689999997615814208984375));
            }
            _835 = _843;
        }
        _827 = _835;
    }
    float3 trim = _827;
    if (family == 7.0)
    {
        trim = wall * 0.7599999904632568359375;
    }
    float facing = abs(dot(viewDir, n));
    float2 tangent = float2(dot(viewDir.xz, float2(n.z, -n.x)), viewDir.y);
    float2 recess = tangent * ((curtain ? 0.00999999977648258209228515625 : 0.0379999987781047821044921875) / fast::max(0.319999992847442626953125, facing));
    float2 gap = abs(p) - size;
    if (arch)
    {
        float sc = arcade ? 0.7799999713897705078125 : 0.5;
        float2 crown = float2(p.x * sc, fast::max(0.0, (p.y - size.y) + (size.x * sc)));
        gap.y = fast::max((-p.y) - size.y, length(crown) - (size.x * sc));
    }
    float outside = fast::max(gap.x, gap.y);
    float edge = fast::max(aa.x, aa.y);
    if (!curtain)
    {
        float2 param_1 = p + float2(0.0, size.y + 0.04500000178813934326171875);
        float2 param_2 = float2(size.x + 0.05200000107288360595703125, 0.02700000070035457611083984375);
        float2 param_3 = aa;
        float sill = insetRect(param_1, param_2, param_3);
        wall = mix(wall, trim * 0.7799999713897705078125, float3(sill));
        float moulding = arch ? 0.04500000178813934326171875 : 0.02899999916553497314453125;
        wall = mix(wall, trim, float3(1.0 - smoothstep(moulding - edge, moulding + edge, outside)));
    }
    float pane = 1.0 - smoothstep(-edge, edge, outside);
    float2 q = p - recess;
    float2 param_4 = q;
    float2 param_5 = size - float2(0.0089999996125698089599609375);
    float2 param_6 = aa;
    float interior = insetRect(param_4, param_5, param_6);
    float2 param_7 = floor(uv) + float2(wallSeed, floor((baseVColor.x * 255.0) + 0.5));
    float seed = hash(param_7);
    float sky = smoothstep(-0.1599999964237213134765625, 0.319999992847442626953125, -viewDir.y);
    float3 glass = mix(float3(0.115000002086162567138671875, 0.180000007152557373046875, 0.20499999821186065673828125), float3(0.314999997615814208984375, 0.425000011920928955078125, 0.4749999940395355224609375), float3(fast::clamp(((seed * 0.519999980926513671875) + (sky * 0.300000011920928955078125)) + 0.07999999821186065673828125, 0.0, 1.0)));
    if (curtain)
    {
        glass = mix(glass, wall, float3(0.4000000059604644775390625));
    }
    float blind = smoothstep(0.560000002384185791015625, 0.7799999713897705078125, seed) * smoothstep(0.180000007152557373046875 - aa.y, 0.20000000298023223876953125 + aa.y, q.y + ((seed - 0.7400000095367431640625) * 0.800000011920928955078125));
    float3 blindColor = mix(float3(0.449999988079071044921875, 0.4099999964237213134765625, 0.36000001430511474609375), float3(0.540000021457672119140625, 0.4900000095367431640625, 0.4099999964237213134765625), float3(fract(seed * 7.30000019073486328125)));
    glass = mix(glass, blindColor, float3(blind * 0.63999998569488525390625));
    glass += (((float3(0.054999999701976776123046875, 0.085000000894069671630859375, 0.115000002086162567138671875) * (1.0 - facing)) * (1.0 - facing)) * (1.0 - (0.449999988079071044921875 * blind)));
    float headlight = _233.uFillLow.w;
    float occupied = smoothstep(0.579999983310699462890625, 0.819999992847442626953125, seed) * headlight;
    if (residence)
    {
        occupied = smoothstep(0.2700000107288360595703125, 0.61000001430511474609375, seed) * headlight;
    }
    float2 param_8 = floor(uv * float2(0.25, 1.0)) + float2(wallSeed);
    float office = smoothstep(0.689999997615814208984375, 0.86000001430511474609375, seed) * smoothstep(0.319999992847442626953125, 0.62999999523162841796875, hash(param_8));
    float2 param_9 = floor(uv) + float2(2.0);
    occupied = fast::max(occupied, (office * (0.579999983310699462890625 + (0.4199999868869781494140625 * hash(param_9)))) * wetness);
    if (curtain)
    {
        glass += (float3(0.02999999932944774627685546875, 0.0949999988079071044921875, 0.14000000059604644775390625) * smoothstep(-0.07999999821186065673828125, 0.23999999463558197021484375, -viewDir.y));
    }
    float _1187;
    if (_233.uSurface.w > 0.0)
    {
        _1187 = wetness * headlight;
    }
    else
    {
        _1187 = 0.0;
    }
    float evening = _1187;
    if (evening > 0.001000000047497451305389404296875)
    {
        float ground = 1.0 - smoothstep(0.0599999986588954925537109375, 0.23999999463558197021484375 + edge, uv.y);
        wall *= (1.0 - ((0.2700000107288360595703125 * evening) * ground));
        if (shop)
        {
            occupied = fast::max(occupied, evening * (0.769999980926513671875 + (0.180000007152557373046875 * seed)));
        }
    }
    glass = mix(glass, float3(1.88999998569488525390625, 1.2599999904632568359375, 0.62000000476837158203125) * (1.0 + (q.y * 0.3400000035762786865234375)), float3(occupied));
    if (((pane * interior) > 0.001000000047497451305389404296875) && (pitch < 0.0719999969005584716796875))
    {
        float detail = 1.0 - smoothstep(0.01200000010430812835693359375, 0.0719999969005584716796875, pitch);
        float2 ray = (-tangent) * (0.62999999523162841796875 / fast::max(0.100000001490116119384765625, facing));
        float2 hit = (float2(0.4900000095367431640625) - (sign(ray) * q)) / fast::max(abs(ray), float2(9.9999997473787516355514526367188e-05));
        float depth = fast::clamp(fast::min(hit.x, hit.y), 0.0, 1.0);
        float2 room = q + (ray * depth);
        float side = smoothstep(0.4600000083446502685546875, 0.4900000095367431640625, abs(room.x));
        float ceiling = smoothstep(0.4600000083446502685546875, 0.4900000095367431640625, room.y);
        float floorShade = smoothstep(0.2899999916553497314453125, 0.4900000095367431640625, -room.y);
        float cornice = 1.0 - smoothstep(0.02500000037252902984619140625, 0.039999999105930328369140625 + aa.y, abs(depth - 0.540000021457672119140625));
        float light = (ceiling * cornice) * (1.0 - smoothstep(0.23000000417232513427734375, 0.2800000011920928955078125 + aa.x, abs(room.x)));
        float shade = (((0.680000007152557373046875 + (0.20000000298023223876953125 * depth)) - (0.2199999988079071044921875 * side)) - (0.23999999463558197021484375 * floorShade)) + (0.14000000059604644775390625 * ceiling);
        float3 roomColor = (glass * shade) + ((float3(0.310000002384185791015625, 0.25, 0.1599999964237213134765625) * light) * (0.14000000059604644775390625 + (1.15999996662139892578125 * occupied)));
        if (evening > 0.001000000047497451305389404296875)
        {
            float inset = shop ? 0.3499999940395355224609375 : 0.14000000059604644775390625;
            float2 item = q + (ray * inset);
            float _1368;
            if (shop)
            {
                float2 param_10 = item + float2(0.0, 0.310000002384185791015625);
                float2 param_11 = float2(0.36000001430511474609375, 0.17000000178813934326171875);
                float2 param_12 = aa;
                _1368 = insetRect(param_10, param_11, param_12);
            }
            else
            {
                _1368 = smoothstep(0.2599999904632568359375 - aa.x, 0.300000011920928955078125 + aa.x, item.x * ((seed < 0.75) ? (-1.0) : 1.0));
            }
            float occluder = _1368;
            float coverage = smoothstep(inset, inset + 0.070000000298023223876953125, depth) * occluder;
            float3 bounce = mix(float3(1.0, 0.88999998569488525390625, 0.7799999713897705078125), float3(0.89999997615814208984375, 1.03999996185302734375, 1.269999980926513671875), float3(seed));
            roomColor *= mix(float3(1.0), bounce * (1.0 - (0.550000011920928955078125 * coverage)), float3(evening * occupied));
            bool _1432 = shop && (pitch < 0.04500000178813934326171875);
            bool _1438;
            if (_1432)
            {
                _1438 = uv.y < 1.0;
            }
            else
            {
                _1438 = _1432;
            }
            if (_1438)
            {
                float2 shelf = q + (ray * 0.5299999713897705078125);
                float fade = (((evening * occupied) * (1.0 - smoothstep(0.01200000010430812835693359375, 0.04500000178813934326171875, pitch))) * smoothstep(0.5299999713897705078125, 0.60000002384185791015625, depth)) * (1.0 - coverage);
                float2 param_13 = shelf + float2(0.0, 0.104999996721744537353515625);
                float2 param_14 = float2(0.4000000059604644775390625, 0.02199999988079071044921875);
                float2 param_15 = aa;
                float ledge = insetRect(param_13, param_14, param_15);
                float direction = (seed < 0.5) ? (-1.0) : 1.0;
                float post = (shelf.x * direction) - (0.14000000059604644775390625 + (0.10999999940395355224609375 * seed));
                float2 param_16 = float2(post, shelf.y + 0.0199999995529651641845703125);
                float2 param_17 = float2(0.01200000010430812835693359375, 0.07999999821186065673828125);
                float2 param_18 = aa;
                float stem = insetRect(param_16, param_17, param_18);
                float h = shelf.y - 0.087999999523162841796875;
                float shadeWidth = 0.086000002920627593994140625 - (0.36000001430511474609375 * fast::clamp(h, -0.0599999986588954925537109375, 0.0599999986588954925537109375));
                float2 param_19 = float2(post, h);
                float2 param_20 = float2(shadeWidth, 0.0599999986588954925537109375);
                float2 param_21 = aa;
                float linen = insetRect(param_19, param_20, param_21);
                float3 brass = float3(0.3400000035762786865234375, 0.23000000417232513427734375, 0.14000000059604644775390625) * (0.85000002384185791015625 + (0.300000011920928955078125 * seed));
                float2 param_22 = float2(post, shelf.y + 0.07500000298023223876953125);
                float2 param_23 = float2(0.05200000107288360595703125, 0.01200000010430812835693359375);
                float2 param_24 = aa;
                float stand = insetRect(param_22, param_23, param_24);
                roomColor = mix(roomColor, brass, float3(fade * fast::max(ledge, fast::max(stand, stem))));
                float2 row = float2((shelf.x * direction) + 0.17000000178813934326171875, shelf.y + 0.082999996840953826904296875);
                float slot = fast::clamp(floor((row.x + 0.13500000536441802978515625) / 0.0900000035762786865234375), 0.0, 2.0);
                float height = 0.075999997556209564208984375 + (0.05099999904632568359375 * fract((seed * 5.0) + (slot * 0.62000000476837158203125)));
                float2 param_25 = float2((row.x + 0.0900000035762786865234375) - (slot * 0.0900000035762786865234375), row.y - height);
                float2 param_26 = float2(0.03599999845027923583984375, height);
                float2 param_27 = aa;
                float display = insetRect(param_25, param_26, param_27);
                float3 binding = mix(float3(0.2199999988079071044921875, 0.1599999964237213134765625, 0.12999999523162841796875), float3(0.14000000059604644775390625, 0.3300000131130218505859375, 0.300000011920928955078125), float3(fract(seed + (slot * 0.5299999713897705078125))));
                roomColor = mix(roomColor, binding, float3(fade * display));
                float3 cloth = mix(float3(1.35000002384185791015625, 0.4600000083446502685546875, 0.1599999964237213134765625), float3(0.23999999463558197021484375, 0.63999998569488525390625, 0.589999973773956298828125), float3(smoothstep(0.4000000059604644775390625, 0.60000002384185791015625, seed)));
                roomColor = mix(roomColor, cloth, float3(fade * linen));
            }
        }
        float3 reflected = reflect(-viewDir, n);
        float3 param_28 = vWorld + (reflected * 17.0);
        float param_29 = 1.39999997615814208984375;
        float4 street = localSky(param_28, param_29, _233, uCanopy, uCanopySmplr);
        float3 reflection = mix(float3(0.1599999964237213134765625, 0.20000000298023223876953125, 0.2599999904632568359375), float3(0.4600000083446502685546875, 0.579999983310699462890625, 0.699999988079071044921875), float3(smoothstep(-0.119999997317790985107421875, 0.319999992847442626953125, reflected.y)));
        reflection = mix(reflection, street.xyz * 0.689999997615814208984375, float3(street.w * 0.810000002384185791015625));
        float glare = ((0.07999999821186065673828125 + (0.300000011920928955078125 * (1.0 - facing))) * (1.0 - (0.85000002384185791015625 * occupied))) * (1.0 - (0.300000011920928955078125 * blind));
        roomColor = mix(roomColor, reflection, float3(glare));
        glass = mix(glass, roomColor, float3(detail * (1.0 - (0.680000007152557373046875 * blind))));
    }
    glass *= (1.0 - (0.300000011920928955078125 * smoothstep((size.y - 0.100000001490116119384765625) - aa.y, size.y + aa.y, p.y)));
    float _1720;
    if (shop)
    {
        _1720 = 0.189999997615814208984375;
    }
    else
    {
        float _1725;
        if (arch)
        {
            _1725 = size.y - ((arcade ? 0.7799999713897705078125 : 0.5) * size.x);
        }
        else
        {
            _1725 = 0.034000001847743988037109375;
        }
        _1720 = _1725;
    }
    float2 bars = abs(q - float2(0.0, _1720));
    if ((family == 0.0) || arch)
    {
        bars.x = abs(bars.x - (size.x / 3.0));
        if (!arch)
        {
            bars.y = fast::min(abs(q.y), abs(abs(q.y) - (size.y * 0.5)));
        }
    }
    float2 rails = float2(1.0) - smoothstep(float2(0.007000000216066837310791015625, 0.00999999977648258209228515625) - aa, float2(0.007000000216066837310791015625, 0.00999999977648258209228515625) + aa, bars);
    glass = mix(glass, trim * 0.89999997615814208984375, float3(fast::max(rails.x, rails.y) * (1.0 - smoothstep(0.0199999995529651641845703125, 0.104999996721744537353515625, pitch))));
    float3 jamb = trim * (0.449999988079071044921875 + (0.2599999904632568359375 * step(0.0, p.x * recess.x)));
    wall = mix(wall, mix(jamb, glass, float3(interior)), float3(pane));
    if (family == 5.0)
    {
        float fin = 1.0 - smoothstep(0.026000000536441802978515625 - (aa.x * 3.0), 0.026000000536441802978515625 + (aa.x * 3.0), abs(fract(uv.x * 3.0) - 0.5));
        wall = mix(wall, float3(0.62000000476837158203125, 0.36000001430511474609375, 0.23999999463558197021484375), float3(fin * (1.0 - smoothstep(0.039999999105930328369140625, 0.17000000178813934326171875, pitch))));
    }
    return mix(wall, distant, float3(smoothstep(0.1500000059604644775390625, 0.7200000286102294921875, pitch)));
}

static inline __attribute__((always_inline))
float3 toLinear(thread const float3& c)
{
    return powr(fast::max(c, float3(0.0)), float3(2.2000000476837158203125));
}

static inline __attribute__((always_inline))
float2 cloudDeckUv(thread const float3& origin, thread const float3& direction, thread const float4& projection)
{
    float2 p = origin.xz + (direction.xz * (fast::max(200.0 - origin.y, 0.0) / fast::max(direction.y, 0.0500000007450580596923828125)));
    return float2(1.0) - abs(mod((p * projection.xy) + projection.zw, float2(2.0)) - float2(1.0));
}

static inline __attribute__((always_inline))
float cloudDeckMask(thread const float& density, thread const float& threshold)
{
    return smoothstep(threshold, threshold + 0.1270000040531158447265625, density);
}

static inline __attribute__((always_inline))
float deckLight(thread const float3& sunDir, constant FragUBO& _233, thread float3& vWorld, texture2d<float> uCloudDensity, sampler uCloudDensitySmplr)
{
    float3 param = vWorld;
    float3 param_1 = sunDir;
    float4 param_2 = _233.uDeck;
    float density = uCloudDensity.sample(uCloudDensitySmplr, cloudDeckUv(param, param_1, param_2), level(0.0)).x;
    float param_3 = density;
    float param_4 = _233.uAir.y;
    return 1.0 - (_233.uAir.z * cloudDeckMask(param_3, param_4));
}

static inline __attribute__((always_inline))
float _noise(thread const float2& p, texture2d<float> uGroundNoise, sampler uGroundNoiseSmplr)
{
    float2 f = fract(p);
    float2 s = (f * f) * (float2(3.0) - (f * 2.0));
    return uGroundNoise.sample(uGroundNoiseSmplr, (((floor(p) + s) + float2(0.5)) / float2(512.0))).x;
}

static inline __attribute__((always_inline))
float4 terrainFieldAt(thread const float2& p, texture2d<float> uGroundNoise, sampler uGroundNoiseSmplr)
{
    float2 param = p * 0.054999999701976776123046875;
    float h = _noise(param, uGroundNoise, uGroundNoiseSmplr);
    float2 param_1 = (p + float2(1.60000002384185791015625, 0.0)) * 0.054999999701976776123046875;
    float2 param_2 = (p + float2(0.0, 1.60000002384185791015625)) * 0.054999999701976776123046875;
    float2 relief = float2(h) - float2(_noise(param_1, uGroundNoise, uGroundNoiseSmplr), _noise(param_2, uGroundNoise, uGroundNoiseSmplr));
    float2 param_3 = p * 0.02999999932944774627685546875;
    float2 param_4 = (p * 0.0719999969005584716796875) + float2(17.299999237060546875, 9.1000003814697265625);
    float macro = (_noise(param_3, uGroundNoise, uGroundNoiseSmplr) * 0.64999997615814208984375) + (_noise(param_4, uGroundNoise, uGroundNoiseSmplr) * 0.3499999940395355224609375);
    float2 param_5 = p * 0.14000000059604644775390625;
    return float4(relief, macro, _noise(param_5, uGroundNoise, uGroundNoiseSmplr));
}

static inline __attribute__((always_inline))
float shadow1(texture2d<float> depth, sampler depthSmplr, thread const float4& light, thread const float& bias0)
{
    float3 ndc = light.xyz / float3(fast::max(light.w, 9.9999997473787516355514526367188e-06));
    float2 uv = float2((ndc.x * 0.5) + 0.5, 0.5 - (ndc.y * 0.5));
    float z = ndc.z;
    bool _1884 = uv.x <= 0.00200000009499490261077880859375;
    bool _1892;
    if (!_1884)
    {
        _1892 = uv.x >= 0.99800002574920654296875;
    }
    else
    {
        _1892 = _1884;
    }
    bool _1899;
    if (!_1892)
    {
        _1899 = uv.y <= 0.00200000009499490261077880859375;
    }
    else
    {
        _1899 = _1892;
    }
    bool _1906;
    if (!_1899)
    {
        _1906 = uv.y >= 0.99800002574920654296875;
    }
    else
    {
        _1906 = _1899;
    }
    if ((_1906 || (z > 1.0)) || (z < 0.0))
    {
        return 1.0;
    }
    float edge = fast::max(abs(ndc.x), abs(ndc.y));
    float3 _1931 = float3(uv, z - bias0);
    return mix(spvDepthCast(depth).sample_compare(depthSmplr, _1931.xy, _1931.z), 1.0, smoothstep(0.839999973773956298828125, 0.995999991893768310546875, edge));
}

static inline __attribute__((always_inline))
float shadowsTent(texture2d<float> depth, sampler depthSmplr, thread const float3& ndc, thread const float& bias0, thread const float& spread, constant FragUBO& _233)
{
    float2 uv = float2((ndc.x * 0.5) + 0.5, 0.5 - (ndc.y * 0.5));
    float z = ndc.z;
    float2 size = float2(int2(depth.get_width(), depth.get_height()));
    if (_233.uMatProps.z < 0.5)
    {
        float2 phase = fract((uv * size) - float2(0.5));
        float2 lo = float2(3.0) - (phase * 2.0);
        float2 hi = float2(1.0) + (phase * 2.0);
        float2 a = (float2(-1.0) + ((float2(2.0) - phase) / lo)) - phase;
        float2 b = (float2(1.0) + (phase / hi)) - phase;
        float2 radius = float2(mix(1.0, 1.65999996662139892578125, smoothstep(2.099999904632568359375, 5.88000011444091796875, spread))) / size;
        float4 xy = float4(uv, uv) + (float4(a, b) * radius.xyxy);
        float ref = z - bias0;
        float3 _2042 = float3(xy.xy, ref);
        float3 _2054 = float3(xy.zy, ref);
        float top = (lo.x * spvDepthCast(depth).sample_compare(depthSmplr, _2042.xy, _2042.z)) + (hi.x * spvDepthCast(depth).sample_compare(depthSmplr, _2054.xy, _2054.z));
        float3 _2068 = float3(xy.xw, ref);
        float3 _2080 = float3(xy.zw, ref);
        float bottom = (lo.x * spvDepthCast(depth).sample_compare(depthSmplr, _2068.xy, _2068.z)) + (hi.x * spvDepthCast(depth).sample_compare(depthSmplr, _2080.xy, _2080.z));
        return ((lo.y * top) + (hi.y * bottom)) * 0.0625;
    }
    float2 tap = (float2(spread) / size) * 0.62000000476837158203125;
    float lit = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            float w = ((x == 0) ? 2.0 : 1.0) * ((y == 0) ? 2.0 : 1.0);
            float3 _2146 = float3(uv + (float2(float(x), float(y)) * tap), z - bias0);
            lit += (w * spvDepthCast(depth).sample_compare(depthSmplr, _2146.xy, _2146.z));
        }
    }
    return lit * 0.0625;
}

static inline __attribute__((always_inline))
float sampleCascadeShadow(thread const float& sunDot, thread const bool& isMirror, thread const bool& farOnly, thread const float& wetness, constant FragUBO& _233, texture2d<float> uFarShadow, sampler uFarShadowSmplr, thread float4& vFarShadow, thread float4& vNearShadow, texture2d<float> uNearShadow, sampler uNearShadowSmplr)
{
    float rainBlur = mix(1.0, 2.7999999523162841796875, wetness);
    float biasFar = 0.00038000001222826540470123291015625 + (0.000319999991916120052337646484375 * (1.0 - sunDot));
    if (isMirror || farOnly)
    {
        float4 param = vFarShadow;
        float param_1 = biasFar;
        return mix(shadow1(uFarShadow, uFarShadowSmplr, param, param_1), 0.7799999713897705078125, 0.7799999713897705078125 * wetness);
    }
    float3 nearNdc = vNearShadow.xyz / float3(fast::max(vNearShadow.w, 9.9999997473787516355514526367188e-06));
    float2 nearAbs = abs(nearNdc.xy);
    float nearEdge = fast::max(nearAbs.x, nearAbs.y);
    float farShadow = 1.0;
    bool _2209 = nearEdge >= 0.7799999713897705078125;
    bool _2216;
    if (!_2209)
    {
        _2216 = nearNdc.z < 0.0;
    }
    else
    {
        _2216 = _2209;
    }
    bool _2223;
    if (!_2216)
    {
        _2223 = nearNdc.z > 1.0;
    }
    else
    {
        _2223 = _2216;
    }
    if (_2223)
    {
        float4 param_2 = vFarShadow;
        float param_3 = biasFar;
        farShadow = shadow1(uFarShadow, uFarShadowSmplr, param_2, param_3);
    }
    float res = farShadow;
    bool _2235 = nearEdge < 0.980000019073486328125;
    bool _2241;
    if (_2235)
    {
        _2241 = nearNdc.z >= 0.0;
    }
    else
    {
        _2241 = _2235;
    }
    bool _2247;
    if (_2241)
    {
        _2247 = nearNdc.z <= 1.0;
    }
    else
    {
        _2247 = _2241;
    }
    if (_2247)
    {
        float biasNear = (0.00022000000171829015016555786132812 + (0.00019999999494757503271102905273438 * (1.0 - sunDot))) * 0.4105978906154632568359375;
        float3 param_4 = nearNdc;
        float param_5 = biasNear;
        float param_6 = 2.099999904632568359375 * rainBlur;
        float nearShadow = shadowsTent(uNearShadow, uNearShadowSmplr, param_4, param_5, param_6, _233);
        float blend = smoothstep(0.7799999713897705078125, 0.980000019073486328125, nearEdge);
        res = mix(nearShadow, farShadow, blend);
    }
    return mix(res, 0.7599999904632568359375, 0.7799999713897705078125 * wetness);
}

static inline __attribute__((always_inline))
float4 indirectAt(thread const float3& p, constant FragUBO& _233, texture2d<float> uFloor, sampler uFloorSmplr, texture2d<float> uIrradiance, sampler uIrradianceSmplr)
{
    if (_233.uCanopyDomain.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 rel = p - _233.uCanopyDomain.xyz;
    float2 offset = rel.xz * _233.uCanopyDomain.w;
    float3 param = p;
    float2 param_1 = offset;
    float radius = fieldDistance(param, param_1, _233);
    if (radius >= 0.2899999916553497314453125)
    {
        return float4(0.0);
    }
    float2 uv = offset + float2(0.5);
    float ground = uFloor.sample(uFloorSmplr, uv, level(0.0)).w;
    float h = rel.y - ((((ground > 0.0) ? ground : 0.375) - 0.5) * 128.0);
    float falloff = (1.0 - smoothstep(0.180000007152557373046875, 0.2899999916553497314453125, radius)) * (1.0 - smoothstep(1.60000002384185791015625, 8.0, abs(h)));
    float4 e = uIrradiance.sample(uIrradianceSmplr, uv, level(0.0));
    return float4(e.xyz * e.xyz, e.w) * falloff;
}

static inline __attribute__((always_inline))
float3 streetLightAt(thread const float3& world, thread const float3& normal, constant FragUBO& _233)
{
    int count = int(_233.uLightMeta.x + 0.5);
    if (count <= 0)
    {
        return float3(0.0);
    }
    bool _2401 = any(world.xz < _233.uStreetBounds.xy);
    bool _2412;
    if (!_2401)
    {
        _2412 = any(world.xz > _233.uStreetBounds.zw);
    }
    else
    {
        _2412 = _2401;
    }
    if (_2412)
    {
        return float3(0.0);
    }
    float3 acc = float3(0.0);
    for (int i = 0; i < count; i++)
    {
        float3 delta = _233.uLightSite[i].xyz - world;
        float d2 = dot(delta, delta);
        if (d2 >= 90.25)
        {
            continue;
        }
        float facing = fast::max(dot(normal, delta) * rsqrt(fast::max(d2, 0.00999999977648258209228515625)), 0.0);
        float fall = 1.0 - (d2 / 90.25);
        acc += ((((_233.uLightRgb[i].xyz * (0.180000007152557373046875 + (0.819999992847442626953125 * facing))) * fall) * fall) / float3(1.0 + (0.07500000298023223876953125 * d2)));
    }
    return acc;
}

static inline __attribute__((always_inline))
float tyreShade(thread const float4& wheel, thread const float2& fwd, thread float3& vWorld)
{
    float3 p = vWorld - wheel.xyz;
    float along = dot(p.xz, fwd);
    float lateral = dot(p.xz, float2(-fwd.y, fwd.x));
    return (wheel.w * exp((((-along) * along) * 23.0) - ((lateral * lateral) * 124.0))) * (1.0 - smoothstep(0.0500000007450580596923828125, 0.2899999916553497314453125, abs(p.y)));
}

static inline __attribute__((always_inline))
float ggxSpec(thread const float3& n, thread const float3& v, thread const float3& l, thread const float& rough, thread const float& f0)
{
    float3 h = fast::normalize(l + v);
    float NdotL = fast::max(dot(n, l), 0.0);
    float NdotV = fast::max(dot(n, v), 0.001000000047497451305389404296875);
    float NdotH = fast::max(dot(n, h), 0.0);
    float VdotH = fast::max(dot(v, h), 0.0);
    float a = fast::max(rough * rough, 0.00999999977648258209228515625);
    float a2 = a * a;
    float denom = ((NdotH * NdotH) * (a2 - 1.0)) + 1.0;
    float D = a2 / ((3.1415927410125732421875 * denom) * denom);
    float k = rough + 1.0;
    k = (k * k) * 0.125;
    float G = (NdotV / ((NdotV * (1.0 - k)) + k)) * (NdotL / ((NdotL * (1.0 - k)) + k));
    float F = f0 + ((1.0 - f0) * powr(1.0 - VdotH, 5.0));
    return fast::min(((D * G) * F) / fast::max((4.0 * NdotV) * NdotL, 0.001000000047497451305389404296875), 3.0) * NdotL;
}

fragment main0_out main0(main0_in in [[stage_in]], constant FragUBO& _233 [[buffer(0)]], texture2d<float> uFarShadow [[texture(0)]], texture2d<float> uNearShadow [[texture(1)]], texture2d<float> uWetScene [[texture(2)]], texture2d<float> uReflection [[texture(3)]], texture2d<float> uGroundNoise [[texture(4)]], texture2d<float> uCover [[texture(5)]], texture2d<float> uCanopy [[texture(6)]], texture2d<float> uIrradiance [[texture(7)]], texture2d<float> uFloor [[texture(8)]], texture2d<float> uCloudDensity [[texture(9)]], sampler uFarShadowSmplr [[sampler(0)]], sampler uNearShadowSmplr [[sampler(1)]], sampler uWetSceneSmplr [[sampler(2)]], sampler uReflectionSmplr [[sampler(3)]], sampler uGroundNoiseSmplr [[sampler(4)]], sampler uCoverSmplr [[sampler(5)]], sampler uCanopySmplr [[sampler(6)]], sampler uIrradianceSmplr [[sampler(7)]], sampler uFloorSmplr [[sampler(8)]], sampler uCloudDensitySmplr [[sampler(9)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    int flags = int(_233.uParams.z + 0.5);
    bool isMirror = (flags & 1) != 0;
    bool hasReflect = (flags & 2) != 0;
    bool farOnly = (flags & 4) != 0;
    bool _2890;
    if (isMirror)
    {
        _2890 = in.vWorld.y < (_233.uFillHigh.w + 0.007000000216066837310791015625);
    }
    else
    {
        _2890 = isMirror;
    }
    if (_2890)
    {
        discard_fragment();
    }
    float3 n = fast::normalize(in.vNormal);
    float3 sunDir = fast::normalize(_233.uSun.xyz);
    float3 viewVec = _233.uEye.xyz - in.vWorld;
    float dist = length(viewVec);
    float3 viewDir = viewVec / float3(fast::max(dist, 9.9999997473787516355514526367188e-05));
    int matId = int(_233.uParams.w + 0.5);
    if (matId == 13)
    {
        float2 param = gl_FragCoord.xy;
        if (ign(param) >= _233.uPaintTint.x)
        {
            discard_fragment();
        }
        matId = 5;
    }
    float wetness = _233.uParams.y;
    float timeSec = _233.uEye.w;
    float daylight = _233.uSun.w;
    float surfaceMix = fast::max(daylight, smoothstep(0.0, 0.119999997317790985107421875, wetness));
    bool cleanSurface = surfaceMix > 0.001000000047497451305389404296875;
    float cloudShadow = _233.uSunColor.w;
    float headlight = _233.uFillLow.w;
    if (matId == 8)
    {
        float rimG = powr(1.0 - fast::max(abs(dot(n, viewDir)), 0.0), 2.2000000476837158203125);
        float3 ghostCol = mix(float3(0.180000007152557373046875, 0.7799999713897705078125, 0.959999978542327880859375), float3(0.62000000476837158203125, 1.0, 1.0), float3(rimG)) * 1.35000002384185791015625;
        float3 param_1 = ghostCol;
        float3 param_2 = viewDir;
        float3 param_3 = sunDir;
        out.outColor = float4(applyFog(param_1, param_2, param_3, _233, in.vWorld), _233.uPaintTint.x * mix(0.2800000011920928955078125, 0.7200000286102294921875, rimG));
        return out;
    }
    if (matId == 9)
    {
        if (in.vUv.x < (-1.5))
        {
            float3 enamel = in.vColor;
            if (in.vUv.x < (-2.5))
            {
                float2 cell = float2((-3.0) - in.vUv.x, in.vUv.y);
                float2 fw = fast::max(fwidth(cell), float2(0.001000000047497451305389404296875));
                float2 wave = (abs(fract((cell * 0.5) + float2(0.25)) - float2(0.5)) * 2.0) - float2(0.5);
                float2 grid = fast::clamp((wave * 2.0) / fw, float2(-1.0), float2(1.0));
                float weight = 1.0 - smoothstep(0.36000001430511474609375, 1.12000000476837158203125, fast::max(fw.x, fw.y));
                float checks = 0.5 - (((0.5 * grid.x) * grid.y) * weight);
                enamel = mix(float3(0.0350000001490116119384765625, 0.0579999983310699462890625, 0.07999999821186065673828125), float3(0.959999978542327880859375, 0.939999997615814208984375, 0.819999992847442626953125), float3(checks));
            }
            if (dot(viewDir, n) <= 0.0)
            {
                discard_fragment();
            }
            float shade = (0.839999973773956298828125 + (0.2599999904632568359375 * fast::max(dot(sunDir, n), 0.0))) + (0.17000000178813934326171875 * n.y);
            float3 param_4 = enamel * shade;
            float3 param_5 = viewDir;
            float3 param_6 = sunDir;
            out.outColor = float4(applyFog(param_4, param_5, param_6, _233, in.vWorld), 0.980000019073486328125);
            return out;
        }
        float shadeG = 0.800000011920928955078125 + (0.20000000298023223876953125 * fast::max(n.y, 0.0));
        float3 gateCol = (in.vColor * 1.5499999523162841796875) * shadeG;
        float3 param_7 = gateCol;
        float3 param_8 = viewDir;
        float3 param_9 = sunDir;
        out.outColor = float4(applyFog(param_7, param_8, param_9, _233, in.vWorld), 0.7400000095367431640625 * (1.0 - in.vUv.x));
        return out;
    }
    float2 uvFootprint = fwidth(in.vUv);
    float3 baseColor = in.vColor;
    bool _3152 = _233.uParams.w == 13.0;
    bool _3158;
    if (_3152)
    {
        _3158 = _233.uPaintTint.z > 0.0;
    }
    else
    {
        _3158 = _3152;
    }
    bool roadCar = _3158;
    bool _3165;
    if (roadCar)
    {
        _3165 = in.vUv.y > 7.0;
    }
    else
    {
        _3165 = roadCar;
    }
    if (_3165)
    {
        float2 axis = in.vUv - float2(0.0, 8.0);
        axis *= rsqrt(fast::max(0.001000000047497451305389404296875, dot(axis, axis)));
        float2 second = float2((axis.x * axis.x) - (axis.y * axis.y), (2.0 * axis.x) * axis.y);
        float2 fourth = float2((second.x * second.x) - (second.y * second.y), ((-2.0) * second.x) * second.y);
        float wave_1 = dot(fourth, _233.uMatProps.xy);
        float aa = smoothstep(0.07999999821186065673828125, 0.4099999964237213134765625, fast::max(uvFootprint.x, uvFootprint.y));
        baseColor *= (0.689999997615814208984375 + ((0.310000002384185791015625 * (1.0 - aa)) * ((2.0 * smoothstep(-0.550000011920928955078125, 0.550000011920928955078125, wave_1)) - 1.0)));
    }
    else
    {
        bool _3250;
        if (roadCar)
        {
            _3250 = in.vUv.x > 0.5;
        }
        else
        {
            _3250 = roadCar;
        }
        if (_3250)
        {
            uint rgb = uint(_233.uPaintTint.z);
            baseColor *= (float3(float(rgb >> 16u), float((rgb >> 8u) & 255u), float(rgb & 255u)) / float3(255.0));
        }
    }
    bool _3278 = matId == 0;
    bool _3285;
    if (_3278)
    {
        _3285 = in.vUv.y <= (-32.0);
    }
    else
    {
        _3285 = _3278;
    }
    bool isFrontage = _3285;
    if (isFrontage)
    {
        float3 param_10 = baseColor;
        float3 param_11 = in.vColor;
        float3 param_12 = n;
        float3 param_13 = viewDir;
        float param_14 = in.vWallSeed;
        float2 param_15 = uvFootprint;
        float param_16 = daylight;
        float param_17 = wetness;
        float3 _3306 = frontageColor(param_10, param_11, param_12, param_13, param_14, param_15, param_16, param_17, _233, uCanopy, uCanopySmplr, in.vUv, in.vWorld);
        baseColor = _3306;
    }
    float3 param_18 = baseColor;
    float3 color = toLinear(param_18);
    bool _3312 = matId == 5;
    bool _3318;
    if (_3312)
    {
        _3318 = _233.uParams.w < 6.0;
    }
    else
    {
        _3318 = _3312;
    }
    bool _3324;
    if (_3318)
    {
        _3324 = _233.uPaintTint.w > 0.5;
    }
    else
    {
        _3324 = _3318;
    }
    if (_3324)
    {
        float dTeal = length(in.vColor - float3(0.16099999845027923583984375, 0.4550000131130218505859375, 0.426999986171722412109375));
        float paintMask = 1.0 - smoothstep(0.14000000059604644775390625, 0.319999992847442626953125, dTeal);
        if (paintMask > 0.001000000047497451305389404296875)
        {
            float baseLuma = fast::max(dot(in.vColor, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625)), 0.0500000007450580596923828125);
            float refLuma = 0.3639020025730133056640625;
            float shadeRatio = fast::clamp(baseLuma / refLuma, 0.64999997615814208984375, 1.35000002384185791015625);
            float3 param_19 = fast::clamp(_233.uPaintTint.xyz * shadeRatio, float3(0.0), float3(1.0));
            float3 repainted = toLinear(param_19);
            color = mix(color, repainted, float3(paintMask));
        }
    }
    if (matId == 7)
    {
        float ndlR = fast::max(dot(n, sunDir), 0.0);
        if (_233.uDeck.x > 0.0)
        {
            float3 param_20 = sunDir;
            ndlR *= deckLight(param_20, _233, in.vWorld, uCloudDensity, uCloudDensitySmplr);
        }
        float3 hemiR = mix(_233.uFillLow.xyz, _233.uFillHigh.xyz, float3((n.y * 0.5) + 0.5));
        float3 litR = color * (hemiR + (_233.uSunColor.xyz * ndlR));
        float3 param_21 = litR;
        float3 param_22 = viewDir;
        float3 param_23 = sunDir;
        out.outColor = float4(applyFog(param_21, param_22, param_23, _233, in.vWorld), 1.0);
        return out;
    }
    bool isFoliageMat = matId == 3;
    if (matId == 3)
    {
        float3 plane = cross(dfdx(in.vWorld), dfdy(in.vWorld));
        plane *= rsqrt(fast::max(9.9999999600419720025001879548654e-13, dot(plane, plane)));
        n = fast::normalize(n + (plane * ((dot(n, plane) < 0.0) ? (-0.519999980926513671875) : 0.519999980926513671875)));
        if (cleanSurface)
        {
            n = fast::normalize(n + ((plane * ((dot(n, plane) < 0.0) ? (-0.4699999988079071044921875) : 0.4699999988079071044921875)) * surfaceMix));
        }
    }
    float4 field = float4(0.0, 0.0, 0.5, 0.5);
    float asphalt = 0.5;
    float roadFootprint = 0.0;
    if (matId == 1)
    {
        float2 param_24 = in.vWorld.xz;
        field = terrainFieldAt(param_24, uGroundNoise, uGroundNoiseSmplr);
        if (n.y > 0.60000002384185791015625)
        {
            float3 rawFace = cross(dfdx(in.vWorld), dfdy(in.vWorld));
            float faceLen = length(rawFace);
            float3 _3507;
            if (faceLen > 9.9999999747524270787835121154785e-07)
            {
                _3507 = rawFace / float3(faceLen);
            }
            else
            {
                _3507 = n;
            }
            float3 faceN = _3507;
            if (faceN.y < 0.0)
            {
                faceN = -faceN;
            }
            n = fast::normalize(mix(n, faceN, float3(0.4199999868869781494140625)));
            float relief = smoothstep(0.64999997615814208984375, 0.939999997615814208984375, n.y) * 0.680000007152557373046875;
            if (cleanSurface)
            {
                n = fast::normalize(mix(n, faceN, float3(0.5 * surfaceMix)));
                relief *= mix(1.0, 0.20999999344348907470703125, surfaceMix);
            }
            n = fast::normalize(n + float3(field.x * relief, 0.0, field.y * relief));
        }
    }
    else
    {
        if (matId == 2)
        {
            float2 footprint = fwidth(in.vWorld.xz);
            roadFootprint = fast::max(footprint.x, footprint.y);
            float2 param_25 = in.vWorld.xz * 0.550000011920928955078125;
            asphalt = _noise(param_25, uGroundNoise, uGroundNoiseSmplr);
            float rippleWeight = 1.0 - smoothstep(0.0240000002086162567138671875, 0.083999998867511749267578125, roadFootprint);
            if ((_233.uLightMeta.y > 0.00999999977648258209228515625) && (rippleWeight > 0.0))
            {
                float2 param_26 = in.vWorld.xz * 1.60000002384185791015625;
                float wetFilm = ((smoothstep(0.4199999868869781494140625, 0.7200000286102294921875, (asphalt * 0.60000002384185791015625) + (_noise(param_26, uGroundNoise, uGroundNoiseSmplr) * 0.4000000059604644775390625)) * _233.uLightMeta.y) * wetness) * rippleWeight;
                float2 rc = floor(in.vWorld.xz * 2.7999999523162841796875);
                float2 rl = fract(in.vWorld.xz * 2.7999999523162841796875) - float2(0.5);
                float2 param_27 = rc;
                float rp = fract((timeSec * 1.64999997615814208984375) + hash(param_27));
                float rd = length(rl);
                float ring = ((sin((rd - (rp * 0.449999988079071044921875)) * 44.0) * exp((-rd) * 9.0)) * (1.0 - rp)) * wetFilm;
                n = fast::normalize(mix(n, float3(0.0, 1.0, 0.0), float3(0.2800000011920928955078125 * wetFilm)) + float3((rl.x * ring) * 0.1599999964237213134765625, 0.0, (rl.y * ring) * 0.1599999964237213134765625));
            }
        }
    }
    float sunDot = fast::max(dot(n, sunDir), 0.0);
    float _3679;
    if (isFoliageMat)
    {
        _3679 = fast::max((dot(n, sunDir) + 0.180000007152557373046875) / 1.17999994754791259765625, 0.0);
    }
    else
    {
        _3679 = sunDot;
    }
    float wrapSun = _3679;
    float shadow = 1.0;
    bool _3694 = wrapSun > 0.0;
    bool _3700;
    if (_3694)
    {
        _3700 = _233.uMatProps.w > 0.001000000047497451305389404296875;
    }
    else
    {
        _3700 = _3694;
    }
    if (_3700)
    {
        float param_28 = sunDot;
        bool param_29 = isMirror;
        bool param_30 = farOnly;
        float param_31 = wetness;
        shadow = sampleCascadeShadow(param_28, param_29, param_30, param_31, _233, uFarShadow, uFarShadowSmplr, in.vFarShadow, in.vNearShadow, uNearShadow, uNearShadowSmplr);
        shadow = mix(1.0, shadow, _233.uMatProps.w);
    }
    if (_233.uDeck.x > 0.0)
    {
        float3 param_32 = sunDir;
        shadow *= deckLight(param_32, _233, in.vWorld, uCloudDensity, uCloudDensitySmplr);
    }
    else
    {
        if ((((!isMirror) && (cloudShadow > 0.001000000047497451305389404296875)) && (wetness < 0.100000001490116119384765625)) && (daylight > 0.001000000047497451305389404296875))
        {
            float2 cp = in.vWorld.xz - ((sunDir.xz * in.vWorld.y) / float2(fast::max(sunDir.y, 0.0500000007450580596923828125)));
            float2 param_33 = (cp * 0.046999998390674591064453125) + (float2(0.01400000043213367462158203125, 0.0089999996125698089599609375) * timeSec);
            float skyCover = _noise(param_33, uGroundNoise, uGroundNoiseSmplr);
            shadow *= (1.0 - (((daylight * (1.0 - smoothstep(0.0, 0.100000001490116119384765625, wetness))) * cloudShadow) * smoothstep(0.3400000035762786865234375, 0.709999978542327880859375, skyCover)));
        }
    }
    if (matId == 4)
    {
        float ripple = sin(dot(in.vWorld.xz, float2(2.349999904632568359375, 3.849999904632568359375)) - (2.400000095367431640625 * timeSec));
        float ripple2 = sin(dot(in.vWorld.xz, float2(-0.7200000286102294921875, 5.94999980926513671875)) + (1.75 * timeSec));
        float broad = sin(dot(in.vWorld.xz, float2(0.37000000476837158203125, 0.790000021457672119140625)) - (0.550000011920928955078125 * timeSec));
        if (_233.uDeck.x > 0.0)
        {
            float2 wind = fast::clamp(float2(_233.uRiderFwd.w, _233.uHeadPos.w) * 0.085000000894069671630859375, float2(-1.0), float2(1.0));
            float fine = 1.0 - (0.7799999713897705078125 * smoothstep(32.0, 135.0, dist));
            ripple = (ripple + (abs(wind.x) * sin(((sign(wind.x) * in.vWorld.x) * 2.8299999237060546875) - (timeSec * 3.099999904632568359375)))) * fine;
            ripple2 = (ripple2 + (abs(wind.y) * sin(((sign(wind.y) * in.vWorld.z) * 3.309999942779541015625) - (timeSec * 3.400000095367431640625)))) * fine;
            broad *= (1.0 + (0.3300000131130218505859375 * fast::min(1.0, length(wind))));
        }
        float3 surface = fast::normalize(float3((0.0130000002682209014892578125 * ripple) + (0.008000000379979610443115234375 * broad), 1.0, (0.01400000043213367462158203125 * ripple2) - (0.0089999996125698089599609375 * ripple)));
        float bank = length(in.vUv);
        float shore = smoothstep(0.439999997615814208984375, 0.959999978542327880859375, bank + (0.0280000008642673492431640625 * broad));
        float midBand = smoothstep(0.319999992847442626953125, 0.7200000286102294921875, shore);
        float3 deep = float3(0.01400000043213367462158203125, 0.1480000019073486328125, 0.26800000667572021484375);
        float3 midWater = float3(0.0280000008642673492431640625, 0.2579999864101409912109375, 0.301999986171722412109375);
        float3 shallow = float3(0.087999999523162841796875, 0.4050000011920928955078125, 0.3079999983310699462890625);
        float3 waterBase = mix(deep, midWater, float3(shore));
        waterBase = mix(waterBase, shallow, float3(midBand));
        float2 screen = gl_FragCoord.xy / fast::max(_233.uScreenSize.xy, float2(1.0));
        float2 rippleShift = float2((ripple * 0.00120000005699694156646728515625) + (broad * 0.00200000009499490261077880859375), (ripple2 * 0.00179999996908009052276611328125) + (ripple * 0.001000000047497451305389404296875));
        bool samePlane = abs(in.vWorld.y - _233.uFillHigh.w) < 0.00999999977648258209228515625;
        float3 _3977;
        if (hasReflect && samePlane)
        {
            _3977 = uReflection.sample(uReflectionSmplr, fast::clamp(screen + rippleShift, float2(0.00200000009499490261077880859375), float2(0.99800002574920654296875))).xyz;
        }
        else
        {
            _3977 = mix(_233.uFillLow.xyz, _233.uFillHigh.xyz, float3(0.7799999713897705078125));
        }
        float3 reflected = _3977;
        float NdotV = fast::max(dot(surface, viewDir), 0.0);
        float fresnel = 0.07999999821186065673828125 + (0.36000001430511474609375 * powr(1.0 - NdotV, 3.599999904632568359375));
        float shimmer = powr(fast::max(dot(reflect(-sunDir, surface), viewDir), 0.0), 150.0);
        if (_233.uSurface.w > 0.0)
        {
            float edge = powr(1.0 - fast::clamp(NdotV, 0.0, 1.0), 5.0);
            fresnel = mix(fresnel, _233.uSurface.y + ((1.0 - _233.uSurface.y) * edge), _233.uSurface.w);
            shimmer = powr(fast::max(dot(reflect(-sunDir, surface), viewDir), 0.0), 2.0 / (_233.uSurface.x * _233.uSurface.x));
            waterBase *= _233.uSurface.z;
        }
        float wash = bank + ((ripple2 + broad) * 0.014999999664723873138427734375);
        float foamFade = 1.0 - smoothstep(40.0, 120.0, dist);
        float foamBreak = smoothstep(0.180000007152557373046875, 0.85000002384185791015625, (0.5 + (0.3400000035762786865234375 * ripple)) + (0.23999999463558197021484375 * (ripple2 - broad)));
        float foamLine = (smoothstep(0.935000002384185791015625, 0.995999991893768310546875, wash) * foamBreak) * foamFade;
        float shelf = smoothstep(0.7599999904632568359375, 0.920000016689300537109375, wash) * (1.0 - smoothstep(0.920000016689300537109375, 0.99500000476837158203125, wash));
        waterBase += (float3(0.0320000015199184417724609375, 0.06800000369548797607421875, 0.0439999997615814208984375) * shelf);
        float ambient = fast::clamp((_233.uFillHigh.y * 1.5499999523162841796875) + (_233.uSunColor.y * 0.23000000417232513427734375), 0.14000000059604644775390625, 1.0);
        float lakeTone = ambient * mix(1.0, 0.85000002384185791015625, wetness);
        if (_233.uDeck.x > 0.0)
        {
            lakeTone *= mix(1.0, shadow, 0.37999999523162841796875 * shore);
            shimmer *= shadow;
        }
        float3 lake = (mix(waterBase * lakeTone, (reflected * float3(0.7599999904632568359375, 0.920000016689300537109375, 0.980000019073486328125)) * mix(1.0, 0.7599999904632568359375, wetness), float3(fresnel)) + (((_233.uSunColor.xyz * shimmer) * 1.10000002384185791015625) * (0.3499999940395355224609375 + (0.64999997615814208984375 * shadow)))) + (((float3(0.839999973773956298828125, 0.910000026226043701171875, 0.920000016689300537109375) * foamLine) * 0.4199999868869781494140625) * lakeTone);
        lake *= (0.85000002384185791015625 + (0.1500000059604644775390625 * shadow));
        float3 param_34 = lake;
        float3 param_35 = viewDir;
        float3 param_36 = sunDir;
        out.outColor = float4(applyFog(param_34, param_35, param_36, _233, in.vWorld), 1.0);
        return out;
    }
    float rough = 0.7200000286102294921875;
    float f0 = 0.02999999932944774627685546875;
    float metallic = 0.0;
    bool allowSpec = false;
    float3 specLight = float3(0.0);
    bool _4197 = matId == 0;
    bool _4205;
    if (_4197)
    {
        _4205 = abs(in.vUv.x - 2.0) < 0.001000000047497451305389404296875;
    }
    else
    {
        _4205 = _4197;
    }
    bool _4212;
    if (_4205)
    {
        _4212 = abs(in.vUv.y) < 0.001000000047497451305389404296875;
    }
    else
    {
        _4212 = _4205;
    }
    bool markedRock = _4212;
    bool _4225;
    if (!markedRock)
    {
        bool _4218 = matId == 1;
        bool _4224;
        if (_4218)
        {
            _4224 = n.y < 0.7799999713897705078125;
        }
        else
        {
            _4224 = _4218;
        }
        _4225 = _4224;
    }
    else
    {
        _4225 = markedRock;
    }
    if (_4225)
    {
        float _4230;
        if (markedRock)
        {
            float2 param_37 = (in.vWorld.xz * 0.2899999916553497314453125) + float2(in.vWorld.y * 0.100000001490116119384765625);
            _4230 = _noise(param_37, uGroundNoise, uGroundNoiseSmplr);
        }
        else
        {
            _4230 = field.w;
        }
        float grain = _4230;
        float _4249;
        if (markedRock)
        {
            _4249 = grain * 0.37999999523162841796875;
        }
        else
        {
            _4249 = (dot(field.xy, float2(2.099999904632568359375, -1.7000000476837158203125)) + (field.z * 1.2999999523162841796875)) + (grain * 0.680000007152557373046875);
        }
        float fold = _4249;
        float bed = ((in.vWorld.y * 0.23999999463558197021484375) + dot(in.vWorld.xz, float2(0.0320000015199184417724609375, -0.056000001728534698486328125))) + fold;
        float layer = abs((fract(bed) * 2.0) - 1.0);
        float nearMix = 1.0 - smoothstep(46.0, 164.0, dist);
        float _4295;
        if (markedRock)
        {
            _4295 = 1.0;
        }
        else
        {
            _4295 = smoothstep(0.180000007152557373046875, 0.819999992847442626953125, (0.60000002384185791015625 * grain) + (0.4000000059604644775390625 * field.z));
        }
        float exposure = _4295;
        float seam = ((1.0 - smoothstep(0.014999999664723873138427734375, 0.10999999940395355224609375, layer)) * nearMix) * exposure;
        float stone = mix(grain, smoothstep(0.180000007152557373046875, 0.86000001430511474609375, layer), 0.4699999988079071044921875 * exposure);
        float3 rock = mix(float3(0.10300000011920928955078125, 0.125, 0.13099999725818634033203125), float3(0.291999995708465576171875, 0.23000000417232513427734375, 0.17499999701976776123046875), float3(stone));
        rock *= (1.0 - (0.319999992847442626953125 * seam));
        if (cleanSurface)
        {
            float altitude = smoothstep(0.0, 90.0, in.vWorld.y);
            float3 plane_1 = mix(float3(0.1550000011920928955078125, 0.1550000011920928955078125, 0.17599999904632568359375), float3(0.3039999902248382568359375, 0.2890000045299530029296875, 0.2730000019073486328125), float3((altitude * 0.550000011920928955078125) + (0.449999988079071044921875 * fast::max(0.0, n.y))));
            rock = mix(rock, plane_1, float3((0.790000021457672119140625 - (0.319999992847442626953125 * nearMix)) * surfaceMix));
        }
        if (markedRock)
        {
            color = mix(color, rock, float3(0.670000016689300537109375));
        }
        else
        {
            color = mix(color, rock, float3(1.0 - smoothstep(0.560000002384185791015625, 0.7799999713897705078125, n.y)));
        }
    }
    if (matId == 1)
    {
        float slope = 1.0 - smoothstep(0.560000002384185791015625, 0.7799999713897705078125, n.y);
        float zone = (field.z + (0.2800000011920928955078125 * (field.w - 0.5))) + (0.319999992847442626953125 * field.x);
        float sunMeadow = smoothstep(0.37999999523162841796875, 0.63999998569488525390625, zone);
        float3 coolSage = float3(0.5099999904632568359375, 0.86000001430511474609375, 0.9900000095367431640625);
        float3 warmMeadow = float3(1.190000057220458984375, 1.11000001430511474609375, 0.63999998569488525390625);
        float drift = smoothstep(0.430000007152557373046875, 0.569999992847442626953125, field.w + (0.14000000059604644775390625 * field.y));
        color *= mix(mix(coolSage, warmMeadow, float3(sunMeadow)) * ((0.839999973773956298828125 + (0.14000000059604644775390625 * drift)) + (0.119999997317790985107421875 * field.w)), float3(1.0), float3(slope));
        bool _4449;
        if (cleanSurface)
        {
            _4449 = n.y > 0.60000002384185791015625;
        }
        else
        {
            _4449 = cleanSurface;
        }
        if (_4449)
        {
            float turfDist = 1.0 - smoothstep(36.0, 106.0, dist);
            float turfTone = smoothstep(0.23999999463558197021484375, 0.730000019073486328125, ((0.699999988079071044921875 * field.z) + (0.300000011920928955078125 * field.w)) + (0.3499999940395355224609375 * field.x));
            float3 turf = mix(float3(0.0610000006854534149169921875, 0.14300000667572021484375, 0.0489999987185001373291015625), float3(0.17900000512599945068359375, 0.25499999523162841796875, 0.064999997615814208984375), float3(turfTone));
            float turfVariation = ((0.2599999904632568359375 * (field.w - 0.5)) + (0.100000001490116119384765625 * (field.z - 0.5))) + (0.2800000011920928955078125 * field.x);
            float3 turfTint = mix(float3(0.939999997615814208984375, 0.9900000095367431640625, 1.059999942779541015625), float3(1.07000005245208740234375, 1.019999980926513671875, 0.89999997615814208984375), float3(smoothstep(0.300000011920928955078125, 0.699999988079071044921875, field.w + (0.3499999940395355224609375 * field.x))));
            turf *= (mix(float3(1.0), turfTint, float3(0.60000002384185791015625 * turfDist)) * (1.0 + (turfVariation * turfDist)));
            color = mix(color, turf, float3((0.769999980926513671875 * (1.0 - slope)) * surfaceMix));
        }
        bool _4533 = _233.uCoverDomain.z > 0.0;
        bool _4539;
        if (_4533)
        {
            _4539 = n.y > 0.60000002384185791015625;
        }
        else
        {
            _4539 = _4533;
        }
        if (_4539)
        {
            float2 covUv = (in.vWorld.xz - _233.uCoverDomain.xy) * _233.uCoverDomain.z;
            bool _4555 = all(covUv > float2(0.0));
            bool _4561;
            if (_4555)
            {
                _4561 = all(covUv < float2(1.0));
            }
            else
            {
                _4561 = _4555;
            }
            if (_4561)
            {
                float cover = ((uCover.sample(uCoverSmplr, covUv, level(0.0)).x * 255.0) - 128.0) / 127.0;
                float canopy = fast::max(0.0, -cover);
                color *= (float3(1.0) - (float3(0.550000011920928955078125, 0.439999997615814208984375, 0.310000002384185791015625) * canopy));
                if (cover > 0.0)
                {
                    float2 param_38 = in.vWorld.xz * 1.86000001430511474609375;
                    float roughEdge = (0.319999992847442626953125 * (_noise(param_38, uGroundNoise, uGroundNoiseSmplr) - 0.5)) * (1.0 - smoothstep(26.0, 86.0, dist));
                    float compacted = smoothstep(0.0900000035762786865234375, 0.829999983310699462890625, cover + roughEdge);
                    color = mix(color, float3(0.19599999487400054931640625, 0.1459999978542327880859375, 0.090999998152256011962890625) * ((0.7400000095367431640625 + (0.430000007152557373046875 * field.w)) + roughEdge), float3(compacted * 0.88999998569488525390625));
                }
            }
        }
    }
    else
    {
        if (matId == 2)
        {
            float du = fast::clamp(fwidth(in.vUv.x), 0.0024999999441206455230712890625, 0.0599999986588954925537109375);
            float dv = fast::clamp(fwidth(in.vUv.y), 0.0199999995529651641845703125, 0.3499999940395355224609375);
            float isEarth = smoothstep(0.0199999995529651641845703125, 0.100000001490116119384765625, baseColor.x - baseColor.z);
            float variation = mix(0.180000007152557373046875, 1.0, isEarth);
            float cloud = 0.5 + ((asphalt - 0.5) * variation);
            float2 param_39 = in.vWorld.xz * 1.39999997615814208984375;
            float trackN = 0.5 + ((_noise(param_39, uGroundNoise, uGroundNoiseSmplr) - 0.5) * variation);
            color *= ((mix(0.8025000095367431640625, 0.94249999523162841796875, isEarth) + (0.0900000035762786865234375 * cloud)) + (0.0350000001490116119384765625 * trackN));
            if (daylight > 0.001000000047497451305389404296875)
            {
                float roadMask = (1.0 - isEarth) * (1.0 - smoothstep(0.5099999904632568359375, 0.7200000286102294921875, baseColor.x));
                float3 param_40 = baseColor;
                float3 pavement = toLinear(param_40) * float3(0.7070000171661376953125, 0.662000000476837158203125, 0.67599999904632568359375);
                color = mix(color, pavement, float3(roadMask * daylight));
                color *= mix(float3(1.0), float3(0.680000007152557373046875, 0.689999997615814208984375, 0.769999980926513671875), float3(isEarth * daylight));
            }
            color *= ((1.0 + (0.05200000107288360595703125 * (cloud - 0.5))) + (0.0439999997615814208984375 * (trackN - 0.5)));
            bool markedPaved = in.vUv.y > 1.00010001659393310546875;
            bool _4738;
            if (!markedPaved)
            {
                _4738 = in.vUv.y < (-0.5);
            }
            else
            {
                _4738 = markedPaved;
            }
            bool hasRoadUv = _4738;
            float absU = abs(in.vUv.x);
            float trackOffset = (absU - 0.4199999868869781494140625) / 0.180000007152557373046875;
            float trackBand = exp((-trackOffset) * trackOffset);
            if (hasRoadUv)
            {
                float roadEdge = smoothstep(0.88999998569488525390625, 1.0099999904632568359375, absU + (0.04500000178813934326171875 * (trackN - 0.5)));
                float wheelPath = trackBand * (0.579999983310699462890625 + (0.7200000286102294921875 * cloud));
                color *= (1.0 - (wheelPath * mix(0.104999996721744537353515625, 0.23499999940395355224609375, isEarth)));
                float dryPaved = (1.0 - isEarth) * (1.0 - wetness);
                if (dryPaved > 0.001000000047497451305389404296875)
                {
                    float dryFade = 1.0 - smoothstep(0.0350000001490116119384765625, 0.119999997317790985107421875, roadFootprint);
                    float broadFade = 1.0 - smoothstep(0.0599999986588954925537109375, 0.23999999463558197021484375, roadFootprint);
                    float wearBreak = ((cloud - 0.5) * 0.048000000417232513427734375) + (((trackN - 0.5) * 0.03599999845027923583984375) * dryFade);
                    float wearLift = ((wheelPath * 0.0240000002086162567138671875) - (trackBand * wearBreak)) * broadFade;
                    float crown = ((1.0 - smoothstep(0.0, 0.25, absU)) * (0.054999999701976776123046875 + (0.0240000002086162567138671875 * (cloud - 0.5)))) * broadFade;
                    float verge = (smoothstep(0.62000000476837158203125, 0.87999999523162841796875, absU + ((0.0350000001490116119384765625 * (trackN - 0.5)) * dryFade)) * (1.0 - roadEdge)) * broadFade;
                    float vergeDust = verge * (0.0579999983310699462890625 + ((0.02199999988079071044921875 * (trackN - 0.5)) * dryFade));
                    float3 dryTint = mix(float3(1.0), float3(0.980000019073486328125, 0.994000017642974853515625, 1.01800000667572021484375), float3((trackBand * 0.75) * broadFade));
                    dryTint *= mix(float3(1.0), float3(1.03199994564056396484375, 1.01199996471405029296875, 0.96200001239776611328125), float3(verge * 0.800000011920928955078125));
                    color *= (mix(float3(1.0), dryTint, float3(dryPaved)) * (1.0 + (((wearLift + crown) + vergeDust) * dryPaved)));
                }
                float3 shoulder = mix(float3(0.21199999749660491943359375, 0.17000000178813934326171875, 0.115000002086162567138671875), color * 1.17999994754791259765625, float3(isEarth));
                color = mix(color, shoulder, float3(roadEdge * 0.569999992847442626953125));
                if (markedPaved)
                {
                    float seam_1 = abs(fract(in.vUv.y / 1.35000002384185791015625) - 0.5);
                    float joint = (1.0 - smoothstep(0.01200000010430812835693359375, 0.01200000010430812835693359375 + dv, seam_1)) * (1.0 - smoothstep(0.0350000001490116119384765625, 0.119999997317790985107421875, roadFootprint));
                    color *= (1.0 + (smoothstep(0.930000007152557373046875, 0.980000019073486328125, absU) * (0.23000000417232513427734375 - (joint * 0.569999992847442626953125))));
                }
            }
            if (wetness > 0.00999999977648258209228515625)
            {
                float _4936;
                if (hasRoadUv)
                {
                    _4936 = smoothstep(0.60000002384185791015625, 0.949999988079071044921875, absU);
                }
                else
                {
                    _4936 = 0.0;
                }
                float shoulder_1 = _4936;
                float _4946;
                if (hasRoadUv)
                {
                    _4946 = (0.300000011920928955078125 + (0.37999999523162841796875 * trackBand)) + (0.23999999463558197021484375 * shoulder_1);
                }
                else
                {
                    _4946 = 0.5299999713897705078125;
                }
                float wetTrack = _4946;
                float dampVar = 0.930000007152557373046875 + (0.07999999821186065673828125 * cloud);
                color *= mix(1.0, mix(0.4600000083446502685546875, 0.7200000286102294921875, isEarth) * dampVar, wetness);
                rough = mix(0.7400000095367431640625, mix(0.23999999463558197021484375, 0.62000000476837158203125, isEarth), wetness * (0.3499999940395355224609375 + (0.64999997615814208984375 * wetTrack)));
                f0 = mix(0.02500000037252902984619140625, 0.048000000417232513427734375, (1.0 - isEarth) * wetness);
                allowSpec = isEarth < 0.5;
                float NdotV_1 = fast::max(dot(n, viewDir), 0.0);
                float fres = 0.02999999932944774627685546875 + (0.3400000035762786865234375 * powr(1.0 - NdotV_1, 3.7999999523162841796875));
                float3 wetSky = mix(_233.uFillLow.xyz * 1.2000000476837158203125, _233.uFillHigh.xyz * 1.37999999523162841796875, float3(smoothstep(0.1500000059604644775390625, 0.85000002384185791015625, 1.0 - NdotV_1)));
                float3 ray = reflect(-viewDir, n);
                float3 horizon = wetSky * float3(1.42999994754791259765625, 1.57000005245208740234375, 1.7799999713897705078125);
                color *= mix(1.0, mix(0.7200000286102294921875 - (0.2599999904632568359375 * wetTrack), 0.85000002384185791015625 - (0.0900000035762786865234375 * wetTrack), isEarth), wetness);
                if (_233.uSunScatter.w > 0.5)
                {
                    float4 clip = _233.uVp * float4(ray, 0.0);
                    float2 st = float2(((clip.x / fast::max(0.001000000047497451305389404296875, clip.w)) * 0.5) + 0.5, 0.5 - ((clip.y / fast::max(0.001000000047497451305389404296875, clip.w)) * 0.5));
                    float2 edge_1 = fast::min(st, float2(1.0) - st);
                    if (fast::min(edge_1.x, edge_1.y) > 0.0)
                    {
                        float2 smear = float2(0.0, 0.0089999996125698089599609375 + (0.01200000010430812835693359375 * (1.0 - wetTrack)));
                        float3 env = (uWetScene.sample(uWetSceneSmplr, st, level(0.0)).xyz * 0.5) + ((uWetScene.sample(uWetSceneSmplr, (st - smear), level(0.0)).xyz + uWetScene.sample(uWetSceneSmplr, (st + smear), level(0.0)).xyz) * 0.25);
                        float mask = smoothstep(0.0, 0.100000001490116119384765625, fast::min(edge_1.x, edge_1.y));
                        horizon = mix(horizon, env * 1.46000003814697265625, float3(mask * 0.819999992847442626953125));
                    }
                    fres += ((0.0900000035762786865234375 * wetTrack) * (1.0 - NdotV_1));
                    fres *= (1.0 - (0.3499999940395355224609375 * smoothstep(0.23999999463558197021484375, 0.60000002384185791015625, NdotV_1)));
                }
                else
                {
                    float width = 1.86000001430511474609375 - (0.839999973773956298828125 * wetTrack);
                    for (int i = 3; i >= 0; i--)
                    {
                        float travel = 3.5 + (float(i * i) * 3.599999904632568359375);
                        float3 param_41 = in.vWorld + (ray * travel);
                        float param_42 = width + (0.2700000107288360595703125 * float(i));
                        float4 hit = localSky(param_41, param_42, _233, uCanopy, uCanopySmplr);
                        float3 tint = (hit.xyz * hit.xyz) * (_233.uFillHigh.xyz + (_233.uSunColor.xyz * 0.180000007152557373046875));
                        horizon = mix(horizon, tint, float3(hit.w * 0.839999973773956298828125));
                    }
                }
                float nearFilm = 1.0 - smoothstep(14.0, 52.0, dist);
                wetSky = mix(wetSky, horizon, float3(0.4000000059604644775390625 + (0.5 * nearFilm)));
                fres *= (0.560000002384185791015625 + (0.4000000059604644775390625 * nearFilm));
                float rut = 0.0;
                if (hasRoadUv && (isEarth > 0.0))
                {
                    float level0 = (0.519999980926513671875 + (0.2899999916553497314453125 * sin(dot(in.vWorld.xz, float2(0.4699999988079071044921875, 0.62000000476837158203125))))) + (0.23999999463558197021484375 * sin(dot(in.vWorld.xz, float2(0.730000019073486328125, -0.37000000476837158203125)) + (in.vUv.x * 2.599999904632568359375)));
                    float pooled = smoothstep(0.189999997615814208984375, 0.7799999713897705078125, level0);
                    float margin = abs((absU - 0.4199999868869781494140625) + (0.0350000001490116119384765625 * (level0 - 0.5)));
                    rut = pooled * (1.0 - smoothstep(0.014999999664723873138427734375, 0.115000002086162567138671875 + (0.112999998033046722412109375 * pooled), margin));
                }
                float clayFilm = ((0.0540000014007091522216796875 + (0.06599999964237213134765625 * wetTrack)) + (0.112999998033046722412109375 * rut)) * (0.4199999868869781494140625 + (0.579999983310699462890625 * nearFilm));
                specLight += ((((mix(_233.uFillHigh.xyz, wetSky, float3(0.449999988079071044921875)) * isEarth) * clayFilm) * wetness) * (1.0 - NdotV_1));
                specLight += ((((wetSky * fres) * (0.3499999940395355224609375 + (0.64999997615814208984375 * wetTrack))) * (1.0 - isEarth)) * wetness);
            }
            if (markedPaved && (isEarth < 0.5))
            {
                float edgeDist = abs(absU - 0.875);
                float edgeMask = 1.0 - smoothstep(0.02199999988079071044921875, 0.02199999988079071044921875 + (du * 1.39999997615814208984375), edgeDist);
                float centerW = 1.0 - smoothstep(0.02199999988079071044921875, 0.02199999988079071044921875 + (du * 1.39999997615814208984375), absU);
                float dashP = fract(in.vUv.y / 5.599999904632568359375);
                float dashLen = smoothstep(0.0, 0.0199999995529651641845703125 + (dv * 0.25), dashP) * (1.0 - smoothstep(0.38999998569488525390625, 0.4099999964237213134765625 + (dv * 0.25), dashP));
                float dashDistFade = 1.0 - smoothstep(48.0, 96.0, dist);
                float centerMask = (centerW * dashLen) * dashDistFade;
                float dampStripe = mix(1.0, 0.7200000286102294921875, wetness);
                color = mix(color, float3(0.6881999969482421875, 0.72539997100830078125, 0.6974999904632568359375) * dampStripe, float3(edgeMask * 0.87999999523162841796875));
                color = mix(color, float3(0.706799983978271484375, 0.669600009918212890625, 0.53939998149871826171875) * dampStripe, float3(centerMask * 0.89999997615814208984375));
            }
        }
        else
        {
            if (matId == 10)
            {
                float2 tiles = float2((in.vWorld.x * 2.2200000286102294921875) + (floor(in.vWorld.z * 3.3199999332427978515625) * 0.5), in.vWorld.z * 3.3199999332427978515625);
                float2 grout = fast::min(fract(tiles), float2(1.0) - fract(tiles));
                float2 tileFootprint = fwidth(in.vWorld.xz) * float2(2.2200000286102294921875, 3.3199999332427978515625);
                float aa_1 = fast::max(tileFootprint.x, tileFootprint.y);
                float joints = 1.0 - smoothstep(0.008000000379979610443115234375, 0.039999999105930328369140625 + (aa_1 * 0.449999988079071044921875), fast::min(grout.x, grout.y));
                float2 param_43 = floor(tiles);
                float tileSeed = hash(param_43);
                float tileTemp = fract(tileSeed * 7.309999942779541015625) - 0.5;
                float jointFade = 1.0 - smoothstep(0.12999999523162841796875, 0.680000007152557373046875, aa_1);
                float varFade = 1.0 - smoothstep(0.07999999821186065673828125, 0.3400000035762786865234375, aa_1);
                float varAmp = mix(0.0900000035762786865234375, 0.115000002086162567138671875, surfaceMix) * mix(1.0, 0.7200000286102294921875, wetness);
                float variation_1 = (varAmp * (tileSeed - 0.5)) * varFade;
                float3 tileTint = float3(1.0) + (float3(0.054999999701976776123046875, 0.00999999977648258209228515625, -0.0599999986588954925537109375) * (((tileTemp * surfaceMix) * varFade) * mix(1.0, 0.64999997615814208984375, wetness)));
                color *= (tileTint * ((1.019999980926513671875 + variation_1) - ((0.23000000417232513427734375 * joints) * jointFade)));
                if (wetness > 0.00999999977648258209228515625)
                {
                    color *= mix(1.0, 0.680000007152557373046875, wetness);
                }
            }
            else
            {
                if (matId == 6)
                {
                    rough = fast::clamp(_233.uMatProps.x, 0.0599999986588954925537109375, 0.980000019073486328125);
                    metallic = fast::clamp(_233.uMatProps.y, 0.0, 1.0);
                    f0 = mix(0.039999999105930328369140625, 0.85000002384185791015625, metallic);
                    allowSpec = true;
                }
                else
                {
                    if (!isFoliageMat)
                    {
                        rough = isFrontage ? 0.4799999892711639404296875 : 0.439999997615814208984375;
                        f0 = isFrontage ? 0.0500000007450580596923828125 : 0.039999999105930328369140625;
                        allowSpec = true;
                    }
                }
            }
        }
    }
    if (roadCar)
    {
        float _5536;
        if (abs(in.vUv.y - 3.0) < 0.100000001490116119384765625)
        {
            _5536 = 0.87999999523162841796875;
        }
        else
        {
            _5536 = (abs(in.vUv.y - 2.0) < 0.100000001490116119384765625) ? 0.1599999964237213134765625 : 0.3400000035762786865234375;
        }
        rough = _5536;
        bool _5550 = in.vUv.y > 1.5;
        bool _5557;
        if (_5550)
        {
            _5557 = in.vUv.y < 2.5;
        }
        else
        {
            _5557 = _5550;
        }
        if (_5557)
        {
            f0 = 0.0949999988079071044921875;
        }
    }
    if ((wetness > 0.00999999977648258209228515625) && (matId != 2))
    {
        float lumC = dot(color, float3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
        color = mix(color, float3(lumC), float3(wetness * 0.119999997317790985107421875)) * mix(1.0, 0.819999992847442626953125, wetness);
    }
    float sky = (n.y * 0.5) + 0.5;
    float3 fill = mix(_233.uFillLow.xyz, _233.uFillHigh.xyz, float3(sky));
    float3 param_44 = in.vWorld + (n * 0.3300000131130218505859375);
    float param_45 = 1.5499999523162841796875;
    float4 shelter = localSky(param_44, param_45, _233, uCanopy, uCanopySmplr);
    float3 param_46 = in.vWorld + (n * 0.4000000059604644775390625);
    float4 irradiance = indirectAt(param_46, _233, uFloor, uFloorSmplr, uIrradiance, uIrradianceSmplr);
    float canopyShade = shelter.w * (isFoliageMat ? 0.2599999904632568359375 : 0.7799999713897705078125);
    float leafCover = smoothstep(0.014999999664723873138427734375, 0.115000002086162567138671875, shelter.y - fast::max(shelter.x, shelter.z));
    float through = ((daylight * (1.0 - wetness)) * leafCover) * shelter.w;
    canopyShade *= (1.0 - (0.189999997615814208984375 * through));
    float occ = fast::max(canopyShade, irradiance.w);
    fill *= mix(float3(1.03499996662139892578125), float3(0.23999999463558197021484375, 0.3400000035762786865234375, 0.5099999904632568359375), float3(occ));
    fill += (irradiance.xyz * (1.2400000095367431640625 - (0.63999998569488525390625 * fast::max(n.y, 0.0))));
    float4 localIndirect = in.vIndirect;
    float w = in.vVolumeWeight;
    if ((w > 0.0) && (w < 1.0))
    {
        float3 offset = (in.vNormal * 1.4500000476837158203125) - viewVec;
        if (isMirror)
        {
            offset.y += (2.0 * (_233.uEye.y - _233.uFillHigh.w));
        }
        float3 edge_2 = _233.uScreenSize.zwz - (abs(offset) * 0.25);
        float target = smoothstep(0.60000002384185791015625, 3.0, fast::min(fast::min(edge_2.x, edge_2.z), edge_2.y));
        float confidenceOverWeight = w * (6.0 + (w * ((3.0 * w) - 8.0)));
        float4 _5735 = localIndirect;
        float3 _5737 = _5735.xyz * (1.0 + (fast::max(target - w, 0.0) * confidenceOverWeight));
        localIndirect.x = _5737.x;
        localIndirect.y = _5737.y;
        localIndirect.z = _5737.z;
    }
    fill *= (1.0 - (0.319999992847442626953125 * fast::max(0.0, in.vIndirect.w - occ)));
    fill += (fast::max(float3(0.0), localIndirect.xyz - (irradiance.xyz * 0.579999983310699462890625)) * (0.89999997615814208984375 - (0.2599999904632568359375 * n.y)));
    bool _5774 = ((matId == 1) || (matId == 2)) || (matId == 10);
    bool _5780;
    if (_5774)
    {
        _5780 = _233.uLightMeta.z > 0.0;
    }
    else
    {
        _5780 = _5774;
    }
    if (_5780)
    {
        float occlusion = 0.0;
        for (int i_1 = 0; i_1 < int(_233.uLightMeta.z); i_1++)
        {
            float3 p = (in.vWorld - _233.uBlockers[i_1].xyz) / float3(_233.uBlockers[i_1].w);
            occlusion = fast::max(occlusion, fast::max(0.0, (1.0 - (dot(p.xz, p.xz) * 0.3499999940395355224609375)) - (abs(p.y) * 1.60000002384185791015625)));
        }
        fill *= (1.0 - (((0.189999997615814208984375 * occlusion) * occlusion) * (1.0 - smoothstep(14.0, 20.0, dist))));
    }
    fill += ((((float3(0.0949999988079071044921875, 0.1019999980926513671875, 0.0579999983310699462890625) * _233.uSunColor.xyz) * through) * (1.0 - shadow)) * sky);
    shadow *= (1.0 - (occ * (0.180000007152557373046875 + (0.300000011920928955078125 * wetness))));
    if (((matId == 0) && (!isFrontage)) || (matId == 5))
    {
        float gloss = smoothstep(0.0199999995529651641845703125, 0.680000007152557373046875, fast::max(color.x, fast::max(color.y, color.z)));
        rough = mix(0.5299999713897705078125, 0.2899999916553497314453125, gloss);
        f0 = mix(0.034000001847743988037109375, 0.07299999892711639404296875, gloss);
        specLight += (((_233.uFillHigh.xyz * powr(1.0 - abs(dot(n, viewDir)), 3.0)) * 0.125) * gloss);
    }
    float4 _5902;
    if (isFoliageMat)
    {
        _5902 = _233.uLeaves;
    }
    else
    {
        _5902 = _233.uSurface;
    }
    float4 response = _5902;
    if (response.w > 0.0)
    {
        color *= response.z;
        rough = mix(rough, response.x, 0.800000011920928955078125);
        f0 = mix(f0, response.y, 0.800000011920928955078125);
        allowSpec = true;
        float grazing = 1.0 - fast::clamp(abs(dot(viewDir, n)), 0.0, 1.0);
        specLight += (_233.uFillHigh.xyz * (((response.w * grazing) * grazing) * (0.0350000001490116119384765625 + (0.119999997317790985107421875 * wetness))));
    }
    float3 param_47 = in.vWorld;
    float3 param_48 = n;
    float3 light = (fill + ((_233.uSunColor.xyz * wrapSun) * shadow)) + streetLightAt(param_47, param_48, _233);
    bool roadGlint = (matId == 2) && (wetness > 0.100000001490116119384765625);
    float film = 0.0;
    float sheen = 1.0;
    bool _5978 = _233.uSurface.w > 0.0;
    bool _5986;
    if (_5978)
    {
        _5986 = (matId == 2) || (matId == 10);
    }
    else
    {
        _5986 = _5978;
    }
    if (_5986)
    {
        film = smoothstep(0.100000001490116119384765625, 0.86000001430511474609375, wetness) * headlight;
        sheen = smoothstep(0.100000001490116119384765625, 0.4000000059604644775390625, wetness);
        bool _6007;
        if (!roadGlint)
        {
            bool _6000 = film > 0.001000000047497451305389404296875;
            bool _6006;
            if (_6000)
            {
                _6006 = n.y > 0.60000002384185791015625;
            }
            else
            {
                _6006 = _6000;
            }
            _6007 = _6006;
        }
        else
        {
            _6007 = roadGlint;
        }
        roadGlint = _6007;
    }
    if (roadGlint)
    {
        float3 reflected_1 = reflect(-viewDir, n);
        int sCount = int(_233.uLightMeta.x + 0.5);
        float _6101;
        for (int i_2 = 0; i_2 < sCount; i_2++)
        {
            float3 delta = _233.uLightSite[i_2].xyz - in.vWorld;
            float d2 = dot(delta, delta);
            float3 toward = delta * rsqrt(fast::max(0.00999999977648258209228515625, d2));
            float3 err = reflected_1 - toward;
            float line = (dot(err.xz, err.xz) * 720.0) + ((err.y * err.y) * 32.0);
            float strength = 0.37999999523162841796875;
            float lateral = (reflected_1.x * toward.z) - (reflected_1.z * toward.x);
            float streak = (22.0 * dot(err, err)) + ((315.0 * lateral) * lateral);
            bool paving = matId == 10;
            line = mix(line, streak, paving ? 1.0 : film);
            if (paving)
            {
                _6101 = 0.12999999523162841796875 * film;
            }
            else
            {
                _6101 = sheen * mix(0.37999999523162841796875, 0.4799999892711639404296875, film);
            }
            strength = _6101;
            specLight += (_233.uLightRgb[i_2].xyz * ((strength * exp2(-line)) / (1.0 + (0.02199999988079071044921875 * d2))));
        }
    }
    if (isFoliageMat)
    {
        float leafSun = dot(n, sunDir);
        float sss = (powr(fast::clamp(dot(viewDir, -sunDir), 0.0, 1.0), 3.0) * (0.20000000298023223876953125 + (0.800000011920928955078125 * shadow))) * (1.0 - (0.449999988079071044921875 * occ));
        float leafEdge = 1.0 - abs(dot(n, viewDir));
        float rimMask = (leafEdge * leafEdge) * (1.0 - (0.550000011920928955078125 * occ));
        light += (((_233.uSunColor.xyz * float3(1.15999996662139892578125, 1.03999996185302734375, 0.519999980926513671875)) * sss) * (0.07999999821186065673828125 + (0.300000011920928955078125 * leafEdge)));
        light += ((_233.uFillHigh.xyz * rimMask) * 0.10999999940395355224609375);
        light += (((((float3(0.23000000417232513427734375, 0.24500000476837158203125, 0.1019999980926513671875) * _233.uSunColor.xyz) * daylight) * (1.0 - wetness)) * (1.0 - sky)) * (0.3499999940395355224609375 + (0.64999997615814208984375 * leafEdge)));
        float crown_1 = fast::max(n.y, 0.0);
        float sunFacet = fast::max((leafSun * 0.7799999713897705078125) + 0.2199999988079071044921875, 0.0);
        float rimSun = (sunFacet * leafEdge) * (1.0 - (0.5 * occ));
        light += (((float3(0.949999988079071044921875, 0.819999992847442626953125, 0.4000000059604644775390625) * _233.uSunColor.xyz) * (((0.0900000035762786865234375 * crown_1) * sunFacet) + ((0.1599999964237213134765625 * rimSun) * rimSun))) * shadow);
        light *= mix(float3(0.7599999904632568359375, 0.87999999523162841796875, 1.019999980926513671875), float3(1.03999996185302734375, 0.9900000095367431640625, 0.89999997615814208984375), float3(crown_1 * (0.449999988079071044921875 + (0.550000011920928955078125 * shadow))));
    }
    bool _6261 = ((matId == 1) || (matId == 2)) || (matId == 10);
    bool _6267;
    if (_6261)
    {
        _6267 = _233.uRiderPos.w > 0.0;
    }
    else
    {
        _6267 = _6261;
    }
    if (_6267)
    {
        float2 rel = in.vWorld.xz - _233.uRiderPos.xz;
        float dy = abs(in.vWorld.y - _233.uRiderPos.y);
        if ((dot(rel, rel) < 4.5) && (dy < 1.0))
        {
            float2 _6300;
            if (length(_233.uRiderFwd.xz) > 9.9999997473787516355514526367188e-05)
            {
                _6300 = _233.uRiderFwd.xz;
            }
            else
            {
                _6300 = float2(1.0, 0.0);
            }
            float2 fwd = fast::normalize(_6300);
            float2 right = float2(-fwd.y, fwd.x);
            float ax = dot(rel, fwd);
            float az = dot(rel, right);
            float bikeOcc = exp(((-(ax * ax)) / 0.4623999893665313720703125) - ((az * az) / 0.07840000092983245849609375));
            float tireOcc = exp(((-(ax * ax)) / 0.2915999889373779296875) - ((az * az) / 0.0120999999344348907470703125));
            float axle = abs(ax) - 0.540000021457672119140625;
            tireOcc = fast::max(tireOcc, exp((((-axle) * axle) * 21.0) - ((az * az) * 74.0)));
            if (_233.uLeaves.w > 0.0)
            {
                float4 param_49 = _233.uFrontContact;
                float2 param_50 = fwd;
                float4 param_51 = _233.uRearContact;
                float2 param_52 = fwd;
                tireOcc = fast::max(tyreShade(param_49, param_50, in.vWorld), tyreShade(param_51, param_52, in.vWorld));
                bikeOcc *= _233.uRiderPos.w;
            }
            float contact = fast::clamp((bikeOcc * 0.449999988079071044921875) + (tireOcc * 0.550000011920928955078125), 0.0, 1.0) * (1.0 - smoothstep(0.3499999940395355224609375, 0.949999988079071044921875, dy));
            float contactStrength = mix(mix(0.4000000059604644775390625, 0.7799999713897705078125, wetness), 0.699999988079071044921875, daylight);
            light *= (1.0 - fast::clamp(contact * contactStrength, 0.0, 0.7200000286102294921875));
            specLight *= (1.0 - fast::clamp(contact * 0.87999999523162841796875, 0.0, 0.87999999523162841796875));
        }
    }
    if (headlight > 0.00999999977648258209228515625)
    {
        float3 toFrag = in.vWorld - _233.uHeadPos.xyz;
        float hDist = length(toFrag);
        if (hDist < 32.0)
        {
            float3 dir = toFrag / float3(fast::max(hDist, 0.001000000047497451305389404296875));
            float cone = smoothstep(0.7599999904632568359375, 0.959999978542327880859375, dot(dir, fast::normalize(_233.uRiderFwd.xyz)));
            float atten = 1.0 / (1.0 + ((0.014999999664723873138427734375 * hDist) * hDist));
            light += (float3(1.5499999523162841796875, 1.37999999523162841796875, 1.0499999523162841796875) * ((cone * atten) * headlight));
        }
    }
    float _6475;
    if (allowSpec)
    {
        float3 param_53 = n;
        float3 param_54 = viewDir;
        float3 param_55 = sunDir;
        float param_56 = rough;
        float param_57 = f0;
        _6475 = ggxSpec(param_53, param_54, param_55, param_56, param_57) * shadow;
    }
    else
    {
        _6475 = 0.0;
    }
    float specAmt = _6475;
    float3 diffColor = color * (1.0 - (metallic * 0.819999992847442626953125));
    float3 _6502;
    if (matId == 6)
    {
        _6502 = mix(float3(1.0), color, float3(metallic));
    }
    else
    {
        _6502 = float3(1.0);
    }
    float3 specTint = _6502;
    if ((matId == 6) && (metallic > 0.0500000007450580596923828125))
    {
        float3 refl = reflect(-viewDir, n);
        float3 envCol = mix(_233.uFillLow.xyz, _233.uFillHigh.xyz, float3(fast::clamp((refl.y * 0.5) + 0.5, 0.0, 1.0))) * 2.2000000476837158203125;
        float fres_1 = mix(0.25, 1.0, powr(1.0 - fast::max(dot(n, viewDir), 0.0), 3.0));
        specLight += ((((envCol * color) * metallic) * (1.0 - rough)) * fres_1);
    }
    bool _6560 = !isFoliageMat;
    bool _6568;
    if (_6560)
    {
        _6568 = (matId == 0) || (matId == 5);
    }
    else
    {
        _6568 = _6560;
    }
    float _6569;
    if (_6568)
    {
        _6569 = powr(1.0 - fast::max(dot(n, viewDir), 0.0), 3.7999999523162841796875) * 0.10999999940395355224609375;
    }
    else
    {
        _6569 = 0.0;
    }
    float rim = _6569;
    if (isFoliageMat)
    {
        float topLit = smoothstep(-0.3300000131130218505859375, 0.89999997615814208984375, n.y);
        light *= mix(float3(0.579999983310699462890625, 0.7400000095367431640625, 0.87999999523162841796875), float3(1.13999998569488525390625, 1.12000000476837158203125, 0.89999997615814208984375), float3(topLit));
        light += ((((_233.uFillHigh.xyz * float3(0.20000000298023223876953125, 0.2700000107288360595703125, 0.07999999821186065673828125)) * smoothstep(0.100000001490116119384765625, 1.0, n.y)) * (1.0 - (0.550000011920928955078125 * occ))) * (0.449999988079071044921875 + (0.550000011920928955078125 * shadow)));
    }
    float3 shaded = (((diffColor * light) + ((_233.uSunColor.xyz * specTint) * specAmt)) + specLight) + (_233.uFillHigh.xyz * rim);
    if (isFrontage)
    {
        shaded += (float3(1.92999994754791259765625, 0.819999992847442626953125, 0.20000000298023223876953125) * fast::max(baseColor.x - 1.0, 0.0));
    }
    if ((matId == 1) || isFoliageMat)
    {
        shaded *= mix(float3(1.0), float3(0.519999980926513671875, 0.689999997615814208984375, 0.939999997615814208984375), float3(wetness));
    }
    bool _6662 = cleanSurface && isFoliageMat;
    bool _6671;
    if (_6662)
    {
        _6671 = in.vColor.y > (in.vColor.x * 0.920000016689300537109375);
    }
    else
    {
        _6671 = _6662;
    }
    if (_6671)
    {
        float planeLight = smoothstep(-0.4799999892711639404296875, 0.699999988079071044921875, (n.y * 0.519999980926513671875) + (dot(sunDir, n) * 0.4799999892711639404296875));
        float3 tint_1 = mix(float3(0.62000000476837158203125, 0.86000001430511474609375, 1.2400000095367431640625), float3(0.7599999904632568359375, 0.949999988079071044921875, 0.7799999713897705078125), float3(planeLight));
        shaded *= mix(float3(1.0), tint_1, float3(surfaceMix));
        shaded += (((float3(0.006000000052154064178466796875, 0.0130000002682209014892578125, 0.0240000002086162567138671875) * (1.0 - planeLight)) * (1.0 - (0.75 * occ))) * surfaceMix);
    }
    if (((!isMirror) && (surfaceMix < 0.999000012874603271484375)) && isFoliageMat)
    {
        float edge_3 = 1.0 - abs(dot(n, viewDir));
        shaded += (((((float3(0.670000016689300537109375, 0.829999983310699462890625, 0.589999973773956298828125) * _233.uFillHigh.xyz) * 0.119999997317790985107421875) * edge_3) * edge_3) * (1.0 - surfaceMix));
    }
    bool _6742 = matId == 0;
    bool _6750;
    if (_6742)
    {
        _6750 = abs(in.vUv.x + 24.0) < 0.001000000047497451305389404296875;
    }
    else
    {
        _6750 = _6742;
    }
    bool _6756;
    if (_6750)
    {
        _6756 = in.vUv.y > 0.0;
    }
    else
    {
        _6756 = _6750;
    }
    bool _6763;
    if (_6756)
    {
        _6763 = in.vUv.y <= 5.0100002288818359375;
    }
    else
    {
        _6763 = _6756;
    }
    if (_6763)
    {
        float night = 1.0 - smoothstep(0.07999999821186065673828125, 0.660000026226043701171875, daylight);
        float power = in.vUv.y;
        if (power > 4.5)
        {
            float sweep = smoothstep(0.670000016689300537109375, 1.0, cos(timeSec * 0.88999998569488525390625));
            power = 1.35000002384185791015625 + (4.19999980926513671875 * sweep);
        }
        shaded += (mix(float3(0.7599999904632568359375, 0.3849999904632568359375, 0.10999999940395355224609375), color, float3(0.660000026226043701171875)) * (night * power));
    }
    bool _6799 = _233.uParams.w == 13.0;
    bool _6806;
    if (_6799)
    {
        _6806 = in.vUv.y >= 3.900000095367431640625;
    }
    else
    {
        _6806 = _6799;
    }
    bool _6813;
    if (_6806)
    {
        _6813 = in.vUv.y <= 5.099999904632568359375;
    }
    else
    {
        _6813 = _6806;
    }
    if (_6813)
    {
        float running = 1.0 - smoothstep(0.12999999523162841796875, 0.85000002384185791015625, daylight);
        if (in.vUv.y < 4.5)
        {
            shaded += (float3(1.39999997615814208984375, 1.2000000476837158203125, 0.839999973773956298828125) * running);
        }
        else
        {
            shaded += (float3(1.0, 0.0320000015199184417724609375, 0.00999999977648258209228515625) * ((0.4000000059604644775390625 * running) + (1.5 * _233.uPaintTint.y)));
        }
    }
    bool _6842 = matId == 5;
    bool _6849;
    if (_6842)
    {
        _6849 = in.vUv.x < (-16.5);
    }
    else
    {
        _6849 = _6842;
    }
    bool _6855;
    if (_6849)
    {
        _6855 = in.vUv.y > 0.0;
    }
    else
    {
        _6855 = _6849;
    }
    bool _6862;
    if (_6855)
    {
        _6862 = in.vUv.y <= 1.00100004673004150390625;
    }
    else
    {
        _6862 = _6855;
    }
    if (_6862)
    {
        if (abs(in.vUv.x + 17.0) < 0.00999999977648258209228515625)
        {
            float3 param_58 = in.vColor;
            shaded += (toLinear(param_58) * (0.579999983310699462890625 * fast::min(1.0, in.vUv.y)));
        }
        bool _6887 = abs(in.vUv.x + 18.0) < 0.00999999977648258209228515625;
        bool _6895;
        if (_6887)
        {
            float2 param_59 = gl_FragCoord.xy;
            _6895 = ign(param_59) < 0.319999992847442626953125;
        }
        else
        {
            _6895 = _6887;
        }
        if (_6895)
        {
            discard_fragment();
        }
        if (abs(in.vUv.x + 19.0) < 0.00999999977648258209228515625)
        {
            shaded += (float3(0.37999999523162841796875) * powr(fast::max(0.0, dot(n, fast::normalize(viewDir + sunDir))), 22.0));
        }
    }
    float3 param_60 = shaded;
    float3 param_61 = viewDir;
    float3 param_62 = sunDir;
    out.outColor = float4(applyFog(param_60, param_61, param_62, _233, in.vWorld), 1.0);
    return out;
}

