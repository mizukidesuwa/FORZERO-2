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
};

static inline __attribute__((always_inline))
float ign(thread const float2& xy)
{
    return fract(52.98291778564453125 * fract(dot(xy, float2(0.067110560834407806396484375, 0.005837149918079376220703125))));
}

static inline __attribute__((always_inline))
float3 applyFog(thread const float3& color, thread const float3& viewDir, thread const float3& sunDir, constant FragUBO& _163, thread float3& vWorld)
{
    float3 delta = vWorld - _163.uEye.xyz;
    float d = length(delta.xz) + (abs(delta.y) * 0.20000000298023223876953125);
    float wetness = _163.uParams.y;
    float air = exp2((-fast::max(0.0, (vWorld.y + _163.uEye.y) - 3.0)) * (0.3400000035762786865234375 * _163.uFogColor.w));
    float optical = fast::max(0.0, d - mix(24.0, 16.0, wetness)) * _163.uParams.x;
    float haze = fast::min(0.943000018596649169921875, 1.0 - exp2((-optical) * (0.85000002384185791015625 + (1.11000001430511474609375 * air))));
    float forward = fast::max(dot(-viewDir, sunDir), 0.0);
    float beam = forward * forward;
    float sunAlign = (beam * beam) * forward;
    float3 fogColor = mix(_163.uFogColor.xyz, _163.uSunScatter.xyz, float3(sunAlign * 0.540000021457672119140625));
    fogColor *= (0.920000016689300537109375 + (0.180000007152557373046875 * air));
    float band = exp2((-abs(delta.y)) * 0.0610000006854534149169921875);
    haze = fast::min(0.939999997615814208984375, haze * (0.730000019073486328125 + (0.23000000417232513427734375 * band)));
    fogColor *= mix(float3(0.660000026226043701171875, 0.819999992847442626953125, 1.03999996185302734375), float3(1.190000057220458984375, 1.07000005245208740234375, 0.9900000095367431640625), float3(band));
    float farHaze = smoothstep(160.0, 610.0, d);
    float mist = exp2((-abs(delta.y + 3.0)) * mix(0.125, 0.0170000009238719940185546875, farHaze));
    fogColor += (float3(0.25, 0.1459999978542327880859375, 0.079000003635883331298828125) * ((wetness * mist) * mix(1.0, 0.560000002384185791015625, farHaze)));
    haze *= mix(1.0, 0.7599999904632568359375 + (0.23999999463558197021484375 * mist), wetness);
    if (_163.uSun.w > 0.001000000047497451305389404296875)
    {
        float distanceAir = 1.0 - exp2((-fast::max(0.0, d - 38.0)) * 0.00340000004507601261138916015625);
        haze = mix(haze, fast::min(0.86000001430511474609375, fast::max(haze, distanceAir)), _163.uSun.w);
        float3 clearFog = mix(float3(0.1640000045299530029296875, 0.3170000016689300537109375, 0.53100001811981201171875), _163.uFogColor.xyz + (_163.uSunScatter.xyz * 0.0900000035762786865234375), float3((smoothstep(58.0, 320.0, d) * 0.439999997615814208984375) + (sunAlign * 0.4199999868869781494140625)));
        fogColor = mix(fogColor, clearFog, float3(_163.uSun.w));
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
float4 localSky(thread const float3& pos, thread const float& blur, constant FragUBO& _163, texture2d<float> uCanopy, sampler uCanopySmplr)
{
    if (_163.uCanopyDomain.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 rel = pos - _163.uCanopyDomain.xyz;
    float2 uv = rel.xz * _163.uCanopyDomain.w;
    if (fast::max(abs(uv.x), abs(uv.y)) >= 0.2899999916553497314453125)
    {
        return float4(0.0);
    }
    float influence = 1.0 - smoothstep(0.189999997615814208984375, 0.2899999916553497314453125, fast::max(abs(uv.x), abs(uv.y)));
    float lod = blur + log2(fast::max(float(int2(uCanopy.get_width(), uCanopy.get_height()).x), 1.0) / 512.0);
    float4 sampleField = uCanopy.sample(uCanopySmplr, (float2(0.5) + uv), level(lod));
    float ceiling = ((sampleField.w - 0.5) * 128.0) - rel.y;
    return float4(sampleField.xyz, influence * smoothstep(0.3499999940395355224609375, 3.5, ceiling));
}

static inline __attribute__((always_inline))
float3 frontageColor(thread float3& wall, thread const float3& baseVColor, thread const float3& n, thread const float3& viewDir, thread const float& wallSeed, thread const float2& footprint, thread const float& daylight, thread const float& wetness, constant FragUBO& _163, texture2d<float> uCanopy, sampler uCanopySmplr, thread float2& vUv, thread float3& vWorld)
{
    float family = floor((vUv.x + 9.9999997473787516355514526367188e-05) / 128.0);
    float2 uv = float2(vUv.x - (family * 128.0), (-vUv.y) - 32.0);
    float2 aa = fast::clamp(footprint * 0.550000011920928955078125, float2(0.000600000028498470783233642578125), float2(0.2199999988079071044921875));
    float pitch = fast::max(footprint.x, footprint.y);
    if (daylight > 0.001000000047497451305389404296875)
    {
        pitch = fast::max(pitch, (daylight * 0.2700000107288360595703125) * smoothstep(108.0, 370.0, length(_163.uEye.xyz - vWorld)));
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
    float2 _669;
    if (curtain)
    {
        _669 = float2(0.477999985218048095703125, 0.4059999883174896240234375);
    }
    else
    {
        float2 _677;
        if (metal)
        {
            _677 = float2(0.435000002384185791015625, 0.3449999988079071044921875);
        }
        else
        {
            float2 _685;
            if (shop)
            {
                _685 = float2(0.4329999983310699462890625, 0.361000001430511474609375);
            }
            else
            {
                float2 _693;
                if (classroom)
                {
                    _693 = float2(0.3540000021457672119140625, 0.3120000064373016357421875);
                }
                else
                {
                    float2 _701;
                    if (arch)
                    {
                        _701 = float2(0.300000011920928955078125, 0.352999985218048095703125);
                    }
                    else
                    {
                        float2 _709;
                        if (base)
                        {
                            _709 = float2(0.2479999959468841552734375, 0.319999992847442626953125);
                        }
                        else
                        {
                            _709 = select(float2(0.26499998569488525390625, 0.3400000035762786865234375), float2(0.2750000059604644775390625, 0.328000009059906005859375), bool2(stone));
                        }
                        _701 = _709;
                    }
                    _693 = _701;
                }
                _685 = _693;
            }
            _677 = _685;
        }
        _669 = _677;
    }
    float2 size = _669;
    if (family == 7.0)
    {
        size = float2(0.310000002384185791015625, 0.2899999916553497314453125);
    }
    float3 _740;
    if (curtain)
    {
        _740 = wall * 0.810000002384185791015625;
    }
    else
    {
        float3 _748;
        if (metal)
        {
            _748 = float3(0.5099999904632568359375, 0.550000011920928955078125, 0.540000021457672119140625);
        }
        else
        {
            float3 _756;
            if (shop)
            {
                _756 = wall * 0.7200000286102294921875;
            }
            else
            {
                _756 = mix(wall, float3(0.89999997615814208984375, 0.85000002384185791015625, 0.7400000095367431640625), float3(0.689999997615814208984375));
            }
            _748 = _756;
        }
        _740 = _748;
    }
    float3 trim = _740;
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
    float headlight = _163.uFillLow.w;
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
        float3 reflected = reflect(-viewDir, n);
        float3 param_10 = vWorld + (reflected * 17.0);
        float param_11 = 1.39999997615814208984375;
        float4 street = localSky(param_10, param_11, _163, uCanopy, uCanopySmplr);
        float3 reflection = mix(float3(0.1599999964237213134765625, 0.20000000298023223876953125, 0.2599999904632568359375), float3(0.4600000083446502685546875, 0.579999983310699462890625, 0.699999988079071044921875), float3(smoothstep(-0.119999997317790985107421875, 0.319999992847442626953125, reflected.y)));
        reflection = mix(reflection, street.xyz * 0.689999997615814208984375, float3(street.w * 0.810000002384185791015625));
        float glare = ((0.07999999821186065673828125 + (0.300000011920928955078125 * (1.0 - facing))) * (1.0 - (0.85000002384185791015625 * occupied))) * (1.0 - (0.300000011920928955078125 * blind));
        roomColor = mix(roomColor, reflection, float3(glare));
        glass = mix(glass, roomColor, float3(detail * (1.0 - (0.680000007152557373046875 * blind))));
    }
    glass *= (1.0 - (0.300000011920928955078125 * smoothstep((size.y - 0.100000001490116119384765625) - aa.y, size.y + aa.y, p.y)));
    float _1305;
    if (shop)
    {
        _1305 = 0.189999997615814208984375;
    }
    else
    {
        float _1310;
        if (arch)
        {
            _1310 = size.y - ((arcade ? 0.7799999713897705078125 : 0.5) * size.x);
        }
        else
        {
            _1310 = 0.034000001847743988037109375;
        }
        _1305 = _1310;
    }
    float2 bars = abs(q - float2(0.0, _1305));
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
    bool _1472 = uv.x <= 0.00200000009499490261077880859375;
    bool _1480;
    if (!_1472)
    {
        _1480 = uv.x >= 0.99800002574920654296875;
    }
    else
    {
        _1480 = _1472;
    }
    bool _1487;
    if (!_1480)
    {
        _1487 = uv.y <= 0.00200000009499490261077880859375;
    }
    else
    {
        _1487 = _1480;
    }
    bool _1494;
    if (!_1487)
    {
        _1494 = uv.y >= 0.99800002574920654296875;
    }
    else
    {
        _1494 = _1487;
    }
    if ((_1494 || (z > 1.0)) || (z < 0.0))
    {
        return 1.0;
    }
    float edge = fast::max(abs(ndc.x), abs(ndc.y));
    float3 _1519 = float3(uv, z - bias0);
    return mix(spvDepthCast(depth).sample_compare(depthSmplr, _1519.xy, _1519.z), 1.0, smoothstep(0.839999973773956298828125, 0.995999991893768310546875, edge));
}

static inline __attribute__((always_inline))
float shadowsTent(texture2d<float> depth, sampler depthSmplr, thread const float3& ndc, thread const float& bias0, thread const float& spread, constant FragUBO& _163)
{
    float2 uv = float2((ndc.x * 0.5) + 0.5, 0.5 - (ndc.y * 0.5));
    float z = ndc.z;
    float2 size = float2(int2(depth.get_width(), depth.get_height()));
    if (_163.uMatProps.z < 0.5)
    {
        float2 phase = fract((uv * size) - float2(0.5));
        float2 lo = float2(3.0) - (phase * 2.0);
        float2 hi = float2(1.0) + (phase * 2.0);
        float2 a = (float2(-1.0) + ((float2(2.0) - phase) / lo)) - phase;
        float2 b = (float2(1.0) + (phase / hi)) - phase;
        float2 radius = float2(mix(1.0, 1.65999996662139892578125, smoothstep(2.099999904632568359375, 5.88000011444091796875, spread))) / size;
        float4 xy = float4(uv, uv) + (float4(a, b) * radius.xyxy);
        float ref = z - bias0;
        float3 _1631 = float3(xy.xy, ref);
        float3 _1643 = float3(xy.zy, ref);
        float top = (lo.x * spvDepthCast(depth).sample_compare(depthSmplr, _1631.xy, _1631.z)) + (hi.x * spvDepthCast(depth).sample_compare(depthSmplr, _1643.xy, _1643.z));
        float3 _1657 = float3(xy.xw, ref);
        float3 _1669 = float3(xy.zw, ref);
        float bottom = (lo.x * spvDepthCast(depth).sample_compare(depthSmplr, _1657.xy, _1657.z)) + (hi.x * spvDepthCast(depth).sample_compare(depthSmplr, _1669.xy, _1669.z));
        return ((lo.y * top) + (hi.y * bottom)) * 0.0625;
    }
    float2 tap = (float2(spread) / size) * 0.62000000476837158203125;
    float lit = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            float w = ((x == 0) ? 2.0 : 1.0) * ((y == 0) ? 2.0 : 1.0);
            float3 _1735 = float3(uv + (float2(float(x), float(y)) * tap), z - bias0);
            lit += (w * spvDepthCast(depth).sample_compare(depthSmplr, _1735.xy, _1735.z));
        }
    }
    return lit * 0.0625;
}

static inline __attribute__((always_inline))
float sampleCascadeShadow(thread const float& sunDot, thread const bool& isMirror, thread const bool& farOnly, thread const float& wetness, constant FragUBO& _163, texture2d<float> uFarShadow, sampler uFarShadowSmplr, thread float4& vFarShadow, thread float4& vNearShadow, texture2d<float> uNearShadow, sampler uNearShadowSmplr)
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
    bool _1798 = nearEdge >= 0.7799999713897705078125;
    bool _1805;
    if (!_1798)
    {
        _1805 = nearNdc.z < 0.0;
    }
    else
    {
        _1805 = _1798;
    }
    bool _1812;
    if (!_1805)
    {
        _1812 = nearNdc.z > 1.0;
    }
    else
    {
        _1812 = _1805;
    }
    if (_1812)
    {
        float4 param_2 = vFarShadow;
        float param_3 = biasFar;
        farShadow = shadow1(uFarShadow, uFarShadowSmplr, param_2, param_3);
    }
    float res = farShadow;
    bool _1824 = nearEdge < 0.980000019073486328125;
    bool _1830;
    if (_1824)
    {
        _1830 = nearNdc.z >= 0.0;
    }
    else
    {
        _1830 = _1824;
    }
    bool _1836;
    if (_1830)
    {
        _1836 = nearNdc.z <= 1.0;
    }
    else
    {
        _1836 = _1830;
    }
    if (_1836)
    {
        float biasNear = (0.00022000000171829015016555786132812 + (0.00019999999494757503271102905273438 * (1.0 - sunDot))) * 0.4105978906154632568359375;
        float3 param_4 = nearNdc;
        float param_5 = biasNear;
        float param_6 = 2.099999904632568359375 * rainBlur;
        float nearShadow = shadowsTent(uNearShadow, uNearShadowSmplr, param_4, param_5, param_6, _163);
        float blend = smoothstep(0.7799999713897705078125, 0.980000019073486328125, nearEdge);
        res = mix(nearShadow, farShadow, blend);
    }
    return mix(res, 0.7599999904632568359375, 0.7799999713897705078125 * wetness);
}

static inline __attribute__((always_inline))
float4 indirectAt(thread const float3& p, constant FragUBO& _163, texture2d<float> uFloor, sampler uFloorSmplr, texture2d<float> uIrradiance, sampler uIrradianceSmplr)
{
    if (_163.uCanopyDomain.w <= 9.9999997473787516355514526367188e-05)
    {
        return float4(0.0);
    }
    float3 rel = p - _163.uCanopyDomain.xyz;
    float2 offset = rel.xz * _163.uCanopyDomain.w;
    if (fast::max(abs(offset.x), abs(offset.y)) >= 0.2899999916553497314453125)
    {
        return float4(0.0);
    }
    float2 uv = offset + float2(0.5);
    float ground = uFloor.sample(uFloorSmplr, uv, level(0.0)).w;
    float h = rel.y - ((((ground > 0.0) ? ground : 0.375) - 0.5) * 128.0);
    float falloff = (1.0 - smoothstep(0.180000007152557373046875, 0.2899999916553497314453125, fast::max(abs(offset.x), abs(offset.y)))) * (1.0 - smoothstep(1.60000002384185791015625, 8.0, abs(h)));
    float4 e = uIrradiance.sample(uIrradianceSmplr, uv, level(0.0));
    return float4(e.xyz * e.xyz, e.w) * falloff;
}

static inline __attribute__((always_inline))
float3 streetLightAt(thread const float3& world, thread const float3& normal, constant FragUBO& _163)
{
    int count = int(_163.uLightMeta.x + 0.5);
    if (count <= 0)
    {
        return float3(0.0);
    }
    bool _1990 = any(world.xz < _163.uStreetBounds.xy);
    bool _2001;
    if (!_1990)
    {
        _2001 = any(world.xz > _163.uStreetBounds.zw);
    }
    else
    {
        _2001 = _1990;
    }
    if (_2001)
    {
        return float3(0.0);
    }
    float3 acc = float3(0.0);
    for (int i = 0; i < count; i++)
    {
        float3 delta = _163.uLightSite[i].xyz - world;
        float d2 = dot(delta, delta);
        if (d2 >= 90.25)
        {
            continue;
        }
        float facing = fast::max(dot(normal, delta) * rsqrt(fast::max(d2, 0.00999999977648258209228515625)), 0.0);
        float fall = 1.0 - (d2 / 90.25);
        acc += ((((_163.uLightRgb[i].xyz * (0.180000007152557373046875 + (0.819999992847442626953125 * facing))) * fall) * fall) / float3(1.0 + (0.07500000298023223876953125 * d2)));
    }
    return acc;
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

fragment main0_out main0(main0_in in [[stage_in]], constant FragUBO& _163 [[buffer(0)]], texture2d<float> uFarShadow [[texture(0)]], texture2d<float> uNearShadow [[texture(1)]], texture2d<float> uWetScene [[texture(2)]], texture2d<float> uReflection [[texture(3)]], texture2d<float> uGroundNoise [[texture(4)]], texture2d<float> uCover [[texture(5)]], texture2d<float> uCanopy [[texture(6)]], texture2d<float> uIrradiance [[texture(7)]], texture2d<float> uFloor [[texture(8)]], sampler uFarShadowSmplr [[sampler(0)]], sampler uNearShadowSmplr [[sampler(1)]], sampler uWetSceneSmplr [[sampler(2)]], sampler uReflectionSmplr [[sampler(3)]], sampler uGroundNoiseSmplr [[sampler(4)]], sampler uCoverSmplr [[sampler(5)]], sampler uCanopySmplr [[sampler(6)]], sampler uIrradianceSmplr [[sampler(7)]], sampler uFloorSmplr [[sampler(8)]], float4 gl_FragCoord [[position]])
{
    main0_out out = {};
    int flags = int(_163.uParams.z + 0.5);
    bool isMirror = (flags & 1) != 0;
    bool hasReflect = (flags & 2) != 0;
    bool farOnly = (flags & 4) != 0;
    bool _2313;
    if (isMirror)
    {
        _2313 = in.vWorld.y < (_163.uFillHigh.w + 0.007000000216066837310791015625);
    }
    else
    {
        _2313 = isMirror;
    }
    if (_2313)
    {
        discard_fragment();
    }
    float3 n = fast::normalize(in.vNormal);
    float3 sunDir = fast::normalize(_163.uSun.xyz);
    float3 viewVec = _163.uEye.xyz - in.vWorld;
    float dist = length(viewVec);
    float3 viewDir = viewVec / float3(fast::max(dist, 9.9999997473787516355514526367188e-05));
    int matId = int(_163.uParams.w + 0.5);
    if (matId == 13)
    {
        float2 param = gl_FragCoord.xy;
        if (ign(param) >= _163.uPaintTint.x)
        {
            discard_fragment();
        }
        matId = 5;
    }
    float wetness = _163.uParams.y;
    float timeSec = _163.uEye.w;
    float daylight = _163.uSun.w;
    float surfaceMix = fast::max(daylight, smoothstep(0.0, 0.119999997317790985107421875, wetness));
    bool cleanSurface = surfaceMix > 0.001000000047497451305389404296875;
    float cloudShadow = _163.uSunColor.w;
    float headlight = _163.uFillLow.w;
    if (matId == 8)
    {
        float rimG = powr(1.0 - fast::max(abs(dot(n, viewDir)), 0.0), 2.2000000476837158203125);
        float3 ghostCol = mix(float3(0.180000007152557373046875, 0.7799999713897705078125, 0.959999978542327880859375), float3(0.62000000476837158203125, 1.0, 1.0), float3(rimG)) * 1.35000002384185791015625;
        float3 param_1 = ghostCol;
        float3 param_2 = viewDir;
        float3 param_3 = sunDir;
        out.outColor = float4(applyFog(param_1, param_2, param_3, _163, in.vWorld), _163.uPaintTint.x * mix(0.2800000011920928955078125, 0.7200000286102294921875, rimG));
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
            out.outColor = float4(applyFog(param_4, param_5, param_6, _163, in.vWorld), 0.980000019073486328125);
            return out;
        }
        float shadeG = 0.800000011920928955078125 + (0.20000000298023223876953125 * fast::max(n.y, 0.0));
        float3 gateCol = (in.vColor * 1.5499999523162841796875) * shadeG;
        float3 param_7 = gateCol;
        float3 param_8 = viewDir;
        float3 param_9 = sunDir;
        out.outColor = float4(applyFog(param_7, param_8, param_9, _163, in.vWorld), 0.7400000095367431640625 * (1.0 - in.vUv.x));
        return out;
    }
    float2 uvFootprint = fwidth(in.vUv);
    float3 baseColor = in.vColor;
    bool _2576 = _163.uParams.w == 13.0;
    bool _2582;
    if (_2576)
    {
        _2582 = _163.uPaintTint.z > 0.0;
    }
    else
    {
        _2582 = _2576;
    }
    bool roadCar = _2582;
    bool _2589;
    if (roadCar)
    {
        _2589 = in.vUv.y > 7.0;
    }
    else
    {
        _2589 = roadCar;
    }
    if (_2589)
    {
        float2 axis = in.vUv - float2(0.0, 8.0);
        axis *= rsqrt(fast::max(0.001000000047497451305389404296875, dot(axis, axis)));
        float2 second = float2((axis.x * axis.x) - (axis.y * axis.y), (2.0 * axis.x) * axis.y);
        float2 fourth = float2((second.x * second.x) - (second.y * second.y), ((-2.0) * second.x) * second.y);
        float wave_1 = dot(fourth, _163.uMatProps.xy);
        float aa = smoothstep(0.07999999821186065673828125, 0.4099999964237213134765625, fast::max(uvFootprint.x, uvFootprint.y));
        baseColor *= (0.689999997615814208984375 + ((0.310000002384185791015625 * (1.0 - aa)) * ((2.0 * smoothstep(-0.550000011920928955078125, 0.550000011920928955078125, wave_1)) - 1.0)));
    }
    else
    {
        bool _2674;
        if (roadCar)
        {
            _2674 = in.vUv.x > 0.5;
        }
        else
        {
            _2674 = roadCar;
        }
        if (_2674)
        {
            uint rgb = uint(_163.uPaintTint.z);
            baseColor *= (float3(float(rgb >> 16u), float((rgb >> 8u) & 255u), float(rgb & 255u)) / float3(255.0));
        }
    }
    bool _2702 = matId == 0;
    bool _2709;
    if (_2702)
    {
        _2709 = in.vUv.y <= (-32.0);
    }
    else
    {
        _2709 = _2702;
    }
    bool isFrontage = _2709;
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
        float3 _2730 = frontageColor(param_10, param_11, param_12, param_13, param_14, param_15, param_16, param_17, _163, uCanopy, uCanopySmplr, in.vUv, in.vWorld);
        baseColor = _2730;
    }
    float3 param_18 = baseColor;
    float3 color = toLinear(param_18);
    bool _2736 = matId == 5;
    bool _2742;
    if (_2736)
    {
        _2742 = _163.uParams.w < 6.0;
    }
    else
    {
        _2742 = _2736;
    }
    bool _2748;
    if (_2742)
    {
        _2748 = _163.uPaintTint.w > 0.5;
    }
    else
    {
        _2748 = _2742;
    }
    if (_2748)
    {
        float dTeal = length(in.vColor - float3(0.16099999845027923583984375, 0.4550000131130218505859375, 0.426999986171722412109375));
        float paintMask = 1.0 - smoothstep(0.14000000059604644775390625, 0.319999992847442626953125, dTeal);
        if (paintMask > 0.001000000047497451305389404296875)
        {
            float baseLuma = fast::max(dot(in.vColor, float3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625)), 0.0500000007450580596923828125);
            float refLuma = 0.3639020025730133056640625;
            float shadeRatio = fast::clamp(baseLuma / refLuma, 0.64999997615814208984375, 1.35000002384185791015625);
            float3 param_19 = fast::clamp(_163.uPaintTint.xyz * shadeRatio, float3(0.0), float3(1.0));
            float3 repainted = toLinear(param_19);
            color = mix(color, repainted, float3(paintMask));
        }
    }
    if (matId == 7)
    {
        float ndlR = fast::max(dot(n, sunDir), 0.0);
        float3 hemiR = mix(_163.uFillLow.xyz, _163.uFillHigh.xyz, float3((n.y * 0.5) + 0.5));
        float3 litR = color * (hemiR + (_163.uSunColor.xyz * ndlR));
        float3 param_20 = litR;
        float3 param_21 = viewDir;
        float3 param_22 = sunDir;
        out.outColor = float4(applyFog(param_20, param_21, param_22, _163, in.vWorld), 1.0);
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
        float2 param_23 = in.vWorld.xz;
        field = terrainFieldAt(param_23, uGroundNoise, uGroundNoiseSmplr);
        if (n.y > 0.60000002384185791015625)
        {
            float3 rawFace = cross(dfdx(in.vWorld), dfdy(in.vWorld));
            float faceLen = length(rawFace);
            float3 _2923;
            if (faceLen > 9.9999999747524270787835121154785e-07)
            {
                _2923 = rawFace / float3(faceLen);
            }
            else
            {
                _2923 = n;
            }
            float3 faceN = _2923;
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
            float2 param_24 = in.vWorld.xz * 0.550000011920928955078125;
            asphalt = _noise(param_24, uGroundNoise, uGroundNoiseSmplr);
            float rippleWeight = 1.0 - smoothstep(0.0240000002086162567138671875, 0.083999998867511749267578125, roadFootprint);
            if ((_163.uLightMeta.y > 0.00999999977648258209228515625) && (rippleWeight > 0.0))
            {
                float2 param_25 = in.vWorld.xz * 1.60000002384185791015625;
                float wetFilm = ((smoothstep(0.4199999868869781494140625, 0.7200000286102294921875, (asphalt * 0.60000002384185791015625) + (_noise(param_25, uGroundNoise, uGroundNoiseSmplr) * 0.4000000059604644775390625)) * _163.uLightMeta.y) * wetness) * rippleWeight;
                float2 rc = floor(in.vWorld.xz * 2.7999999523162841796875);
                float2 rl = fract(in.vWorld.xz * 2.7999999523162841796875) - float2(0.5);
                float2 param_26 = rc;
                float rp = fract((timeSec * 1.64999997615814208984375) + hash(param_26));
                float rd = length(rl);
                float ring = ((sin((rd - (rp * 0.449999988079071044921875)) * 44.0) * exp((-rd) * 9.0)) * (1.0 - rp)) * wetFilm;
                n = fast::normalize(mix(n, float3(0.0, 1.0, 0.0), float3(0.2800000011920928955078125 * wetFilm)) + float3((rl.x * ring) * 0.1599999964237213134765625, 0.0, (rl.y * ring) * 0.1599999964237213134765625));
            }
        }
    }
    float sunDot = fast::max(dot(n, sunDir), 0.0);
    float _3096;
    if (isFoliageMat)
    {
        _3096 = fast::max((dot(n, sunDir) + 0.180000007152557373046875) / 1.17999994754791259765625, 0.0);
    }
    else
    {
        _3096 = sunDot;
    }
    float wrapSun = _3096;
    float shadow = 1.0;
    bool _3111 = wrapSun > 0.0;
    bool _3117;
    if (_3111)
    {
        _3117 = _163.uMatProps.w > 0.001000000047497451305389404296875;
    }
    else
    {
        _3117 = _3111;
    }
    if (_3117)
    {
        float param_27 = sunDot;
        bool param_28 = isMirror;
        bool param_29 = farOnly;
        float param_30 = wetness;
        shadow = sampleCascadeShadow(param_27, param_28, param_29, param_30, _163, uFarShadow, uFarShadowSmplr, in.vFarShadow, in.vNearShadow, uNearShadow, uNearShadowSmplr);
        shadow = mix(1.0, shadow, _163.uMatProps.w);
    }
    if ((((!isMirror) && (cloudShadow > 0.001000000047497451305389404296875)) && (wetness < 0.100000001490116119384765625)) && (daylight > 0.001000000047497451305389404296875))
    {
        float2 cp = in.vWorld.xz - ((sunDir.xz * in.vWorld.y) / float2(fast::max(sunDir.y, 0.0500000007450580596923828125)));
        float2 param_31 = (cp * 0.046999998390674591064453125) + (float2(0.01400000043213367462158203125, 0.0089999996125698089599609375) * timeSec);
        float skyCover = _noise(param_31, uGroundNoise, uGroundNoiseSmplr);
        shadow *= (1.0 - (((daylight * (1.0 - smoothstep(0.0, 0.100000001490116119384765625, wetness))) * cloudShadow) * smoothstep(0.3400000035762786865234375, 0.709999978542327880859375, skyCover)));
    }
    if (matId == 4)
    {
        float ripple = sin(dot(in.vWorld.xz, float2(2.349999904632568359375, 3.849999904632568359375)) - (2.400000095367431640625 * timeSec));
        float ripple2 = sin(dot(in.vWorld.xz, float2(-0.7200000286102294921875, 5.94999980926513671875)) + (1.75 * timeSec));
        float broad = sin(dot(in.vWorld.xz, float2(0.37000000476837158203125, 0.790000021457672119140625)) - (0.550000011920928955078125 * timeSec));
        float3 surface = fast::normalize(float3((0.0130000002682209014892578125 * ripple) + (0.008000000379979610443115234375 * broad), 1.0, (0.01400000043213367462158203125 * ripple2) - (0.0089999996125698089599609375 * ripple)));
        float bank = length(in.vUv);
        float shore = smoothstep(0.439999997615814208984375, 0.959999978542327880859375, bank + (0.0280000008642673492431640625 * broad));
        float midBand = smoothstep(0.319999992847442626953125, 0.7200000286102294921875, shore);
        float3 deep = float3(0.01400000043213367462158203125, 0.1480000019073486328125, 0.26800000667572021484375);
        float3 midWater = float3(0.0280000008642673492431640625, 0.2579999864101409912109375, 0.301999986171722412109375);
        float3 shallow = float3(0.087999999523162841796875, 0.4050000011920928955078125, 0.3079999983310699462890625);
        float3 waterBase = mix(deep, midWater, float3(shore));
        waterBase = mix(waterBase, shallow, float3(midBand));
        float2 screen = gl_FragCoord.xy / fast::max(_163.uScreenSize.xy, float2(1.0));
        float2 rippleShift = float2((ripple * 0.00120000005699694156646728515625) + (broad * 0.00200000009499490261077880859375), (ripple2 * 0.00179999996908009052276611328125) + (ripple * 0.001000000047497451305389404296875));
        bool samePlane = abs(in.vWorld.y - _163.uFillHigh.w) < 0.00999999977648258209228515625;
        float3 _3312;
        if (hasReflect && samePlane)
        {
            _3312 = uReflection.sample(uReflectionSmplr, fast::clamp(screen + rippleShift, float2(0.00200000009499490261077880859375), float2(0.99800002574920654296875))).xyz;
        }
        else
        {
            _3312 = mix(_163.uFillLow.xyz, _163.uFillHigh.xyz, float3(0.7799999713897705078125));
        }
        float3 reflected = _3312;
        float NdotV = fast::max(dot(surface, viewDir), 0.0);
        float fresnel = 0.07999999821186065673828125 + (0.36000001430511474609375 * powr(1.0 - NdotV, 3.599999904632568359375));
        float shimmer = powr(fast::max(dot(reflect(-sunDir, surface), viewDir), 0.0), 150.0);
        float wash = bank + ((ripple2 + broad) * 0.014999999664723873138427734375);
        float foamFade = 1.0 - smoothstep(40.0, 120.0, dist);
        float foamBreak = smoothstep(0.180000007152557373046875, 0.85000002384185791015625, (0.5 + (0.3400000035762786865234375 * ripple)) + (0.23999999463558197021484375 * (ripple2 - broad)));
        float foamLine = (smoothstep(0.935000002384185791015625, 0.995999991893768310546875, wash) * foamBreak) * foamFade;
        float shelf = smoothstep(0.7599999904632568359375, 0.920000016689300537109375, wash) * (1.0 - smoothstep(0.920000016689300537109375, 0.99500000476837158203125, wash));
        waterBase += (float3(0.0320000015199184417724609375, 0.06800000369548797607421875, 0.0439999997615814208984375) * shelf);
        float ambient = fast::clamp((_163.uFillHigh.y * 1.5499999523162841796875) + (_163.uSunColor.y * 0.23000000417232513427734375), 0.14000000059604644775390625, 1.0);
        float lakeTone = ambient * mix(1.0, 0.85000002384185791015625, wetness);
        float3 lake = (mix(waterBase * lakeTone, (reflected * float3(0.7599999904632568359375, 0.920000016689300537109375, 0.980000019073486328125)) * mix(1.0, 0.7599999904632568359375, wetness), float3(fresnel)) + (((_163.uSunColor.xyz * shimmer) * 1.10000002384185791015625) * (0.3499999940395355224609375 + (0.64999997615814208984375 * shadow)))) + (((float3(0.839999973773956298828125, 0.910000026226043701171875, 0.920000016689300537109375) * foamLine) * 0.4199999868869781494140625) * lakeTone);
        lake *= (0.85000002384185791015625 + (0.1500000059604644775390625 * shadow));
        float3 param_32 = lake;
        float3 param_33 = viewDir;
        float3 param_34 = sunDir;
        out.outColor = float4(applyFog(param_32, param_33, param_34, _163, in.vWorld), 1.0);
        return out;
    }
    float rough = 0.7200000286102294921875;
    float f0 = 0.02999999932944774627685546875;
    float metallic = 0.0;
    bool allowSpec = false;
    float3 specLight = float3(0.0);
    bool _3477 = matId == 0;
    bool _3485;
    if (_3477)
    {
        _3485 = abs(in.vUv.x - 2.0) < 0.001000000047497451305389404296875;
    }
    else
    {
        _3485 = _3477;
    }
    bool _3492;
    if (_3485)
    {
        _3492 = abs(in.vUv.y) < 0.001000000047497451305389404296875;
    }
    else
    {
        _3492 = _3485;
    }
    bool markedRock = _3492;
    bool _3505;
    if (!markedRock)
    {
        bool _3498 = matId == 1;
        bool _3504;
        if (_3498)
        {
            _3504 = n.y < 0.7799999713897705078125;
        }
        else
        {
            _3504 = _3498;
        }
        _3505 = _3504;
    }
    else
    {
        _3505 = markedRock;
    }
    if (_3505)
    {
        float _3510;
        if (markedRock)
        {
            float2 param_35 = (in.vWorld.xz * 0.2899999916553497314453125) + float2(in.vWorld.y * 0.100000001490116119384765625);
            _3510 = _noise(param_35, uGroundNoise, uGroundNoiseSmplr);
        }
        else
        {
            _3510 = field.w;
        }
        float grain = _3510;
        float _3529;
        if (markedRock)
        {
            _3529 = grain * 0.37999999523162841796875;
        }
        else
        {
            _3529 = (dot(field.xy, float2(2.099999904632568359375, -1.7000000476837158203125)) + (field.z * 1.2999999523162841796875)) + (grain * 0.680000007152557373046875);
        }
        float fold = _3529;
        float bed = ((in.vWorld.y * 0.23999999463558197021484375) + dot(in.vWorld.xz, float2(0.0320000015199184417724609375, -0.056000001728534698486328125))) + fold;
        float layer = abs((fract(bed) * 2.0) - 1.0);
        float nearMix = 1.0 - smoothstep(46.0, 164.0, dist);
        float _3576;
        if (markedRock)
        {
            _3576 = 1.0;
        }
        else
        {
            _3576 = smoothstep(0.180000007152557373046875, 0.819999992847442626953125, (0.60000002384185791015625 * grain) + (0.4000000059604644775390625 * field.z));
        }
        float exposure = _3576;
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
        bool _3732;
        if (cleanSurface)
        {
            _3732 = n.y > 0.60000002384185791015625;
        }
        else
        {
            _3732 = cleanSurface;
        }
        if (_3732)
        {
            float turfDist = 1.0 - smoothstep(36.0, 106.0, dist);
            float turfTone = smoothstep(0.23999999463558197021484375, 0.730000019073486328125, ((0.699999988079071044921875 * field.z) + (0.300000011920928955078125 * field.w)) + (0.3499999940395355224609375 * field.x));
            float3 turf = mix(float3(0.0610000006854534149169921875, 0.14300000667572021484375, 0.0489999987185001373291015625), float3(0.17900000512599945068359375, 0.25499999523162841796875, 0.064999997615814208984375), float3(turfTone));
            float turfVariation = ((0.2599999904632568359375 * (field.w - 0.5)) + (0.100000001490116119384765625 * (field.z - 0.5))) + (0.2800000011920928955078125 * field.x);
            float3 turfTint = mix(float3(0.939999997615814208984375, 0.9900000095367431640625, 1.059999942779541015625), float3(1.07000005245208740234375, 1.019999980926513671875, 0.89999997615814208984375), float3(smoothstep(0.300000011920928955078125, 0.699999988079071044921875, field.w + (0.3499999940395355224609375 * field.x))));
            turf *= (mix(float3(1.0), turfTint, float3(0.60000002384185791015625 * turfDist)) * (1.0 + (turfVariation * turfDist)));
            color = mix(color, turf, float3((0.769999980926513671875 * (1.0 - slope)) * surfaceMix));
        }
        bool _3817 = _163.uCoverDomain.z > 0.0;
        bool _3823;
        if (_3817)
        {
            _3823 = n.y > 0.60000002384185791015625;
        }
        else
        {
            _3823 = _3817;
        }
        if (_3823)
        {
            float2 covUv = (in.vWorld.xz - _163.uCoverDomain.xy) * _163.uCoverDomain.z;
            bool _3839 = all(covUv > float2(0.0));
            bool _3845;
            if (_3839)
            {
                _3845 = all(covUv < float2(1.0));
            }
            else
            {
                _3845 = _3839;
            }
            if (_3845)
            {
                float cover = ((uCover.sample(uCoverSmplr, covUv, level(0.0)).x * 255.0) - 128.0) / 127.0;
                float canopy = fast::max(0.0, -cover);
                color *= (float3(1.0) - (float3(0.550000011920928955078125, 0.439999997615814208984375, 0.310000002384185791015625) * canopy));
                if (cover > 0.0)
                {
                    float2 param_36 = in.vWorld.xz * 1.86000001430511474609375;
                    float roughEdge = (0.319999992847442626953125 * (_noise(param_36, uGroundNoise, uGroundNoiseSmplr) - 0.5)) * (1.0 - smoothstep(26.0, 86.0, dist));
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
            float2 param_37 = in.vWorld.xz * 1.39999997615814208984375;
            float trackN = 0.5 + ((_noise(param_37, uGroundNoise, uGroundNoiseSmplr) - 0.5) * variation);
            color *= ((mix(0.8025000095367431640625, 0.94249999523162841796875, isEarth) + (0.0900000035762786865234375 * cloud)) + (0.0350000001490116119384765625 * trackN));
            if (daylight > 0.001000000047497451305389404296875)
            {
                float roadMask = (1.0 - isEarth) * (1.0 - smoothstep(0.5099999904632568359375, 0.7200000286102294921875, baseColor.x));
                float3 param_38 = baseColor;
                float3 pavement = toLinear(param_38) * float3(0.7070000171661376953125, 0.662000000476837158203125, 0.67599999904632568359375);
                color = mix(color, pavement, float3(roadMask * daylight));
                color *= mix(float3(1.0), float3(0.680000007152557373046875, 0.689999997615814208984375, 0.769999980926513671875), float3(isEarth * daylight));
            }
            color *= ((1.0 + (0.05200000107288360595703125 * (cloud - 0.5))) + (0.0439999997615814208984375 * (trackN - 0.5)));
            bool markedPaved = in.vUv.y > 1.00010001659393310546875;
            bool _4023;
            if (!markedPaved)
            {
                _4023 = in.vUv.y < (-0.5);
            }
            else
            {
                _4023 = markedPaved;
            }
            bool hasRoadUv = _4023;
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
                float _4224;
                if (hasRoadUv)
                {
                    _4224 = smoothstep(0.60000002384185791015625, 0.949999988079071044921875, absU);
                }
                else
                {
                    _4224 = 0.0;
                }
                float shoulder_1 = _4224;
                float _4234;
                if (hasRoadUv)
                {
                    _4234 = (0.300000011920928955078125 + (0.37999999523162841796875 * trackBand)) + (0.23999999463558197021484375 * shoulder_1);
                }
                else
                {
                    _4234 = 0.5299999713897705078125;
                }
                float wetTrack = _4234;
                float dampVar = 0.930000007152557373046875 + (0.07999999821186065673828125 * cloud);
                color *= mix(1.0, mix(0.4600000083446502685546875, 0.7200000286102294921875, isEarth) * dampVar, wetness);
                rough = mix(0.7400000095367431640625, mix(0.23999999463558197021484375, 0.62000000476837158203125, isEarth), wetness * (0.3499999940395355224609375 + (0.64999997615814208984375 * wetTrack)));
                f0 = mix(0.02500000037252902984619140625, 0.048000000417232513427734375, (1.0 - isEarth) * wetness);
                allowSpec = isEarth < 0.5;
                float NdotV_1 = fast::max(dot(n, viewDir), 0.0);
                float fres = 0.02999999932944774627685546875 + (0.3400000035762786865234375 * powr(1.0 - NdotV_1, 3.7999999523162841796875));
                float3 wetSky = mix(_163.uFillLow.xyz * 1.2000000476837158203125, _163.uFillHigh.xyz * 1.37999999523162841796875, float3(smoothstep(0.1500000059604644775390625, 0.85000002384185791015625, 1.0 - NdotV_1)));
                float3 ray = reflect(-viewDir, n);
                float3 horizon = wetSky * float3(1.42999994754791259765625, 1.57000005245208740234375, 1.7799999713897705078125);
                color *= mix(1.0, mix(0.7200000286102294921875 - (0.2599999904632568359375 * wetTrack), 0.85000002384185791015625 - (0.0900000035762786865234375 * wetTrack), isEarth), wetness);
                if (_163.uSunScatter.w > 0.5)
                {
                    float4 clip = _163.uVp * float4(ray, 0.0);
                    float2 st = float2(((clip.x / fast::max(0.001000000047497451305389404296875, clip.w)) * 0.5) + 0.5, 0.5 - ((clip.y / fast::max(0.001000000047497451305389404296875, clip.w)) * 0.5));
                    float2 edge = fast::min(st, float2(1.0) - st);
                    if (fast::min(edge.x, edge.y) > 0.0)
                    {
                        float2 smear = float2(0.0, 0.0089999996125698089599609375 + (0.01200000010430812835693359375 * (1.0 - wetTrack)));
                        float3 env = (uWetScene.sample(uWetSceneSmplr, st, level(0.0)).xyz * 0.5) + ((uWetScene.sample(uWetSceneSmplr, (st - smear), level(0.0)).xyz + uWetScene.sample(uWetSceneSmplr, (st + smear), level(0.0)).xyz) * 0.25);
                        float mask = smoothstep(0.0, 0.100000001490116119384765625, fast::min(edge.x, edge.y));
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
                        float3 param_39 = in.vWorld + (ray * travel);
                        float param_40 = width + (0.2700000107288360595703125 * float(i));
                        float4 hit = localSky(param_39, param_40, _163, uCanopy, uCanopySmplr);
                        float3 tint = (hit.xyz * hit.xyz) * (_163.uFillHigh.xyz + (_163.uSunColor.xyz * 0.180000007152557373046875));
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
                specLight += ((((mix(_163.uFillHigh.xyz, wetSky, float3(0.449999988079071044921875)) * isEarth) * clayFilm) * wetness) * (1.0 - NdotV_1));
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
                float2 param_41 = floor(tiles);
                float tileSeed = hash(param_41);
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
                    rough = fast::clamp(_163.uMatProps.x, 0.0599999986588954925537109375, 0.980000019073486328125);
                    metallic = fast::clamp(_163.uMatProps.y, 0.0, 1.0);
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
        float _4828;
        if (abs(in.vUv.y - 3.0) < 0.100000001490116119384765625)
        {
            _4828 = 0.87999999523162841796875;
        }
        else
        {
            _4828 = (abs(in.vUv.y - 2.0) < 0.100000001490116119384765625) ? 0.1599999964237213134765625 : 0.3400000035762786865234375;
        }
        rough = _4828;
        bool _4842 = in.vUv.y > 1.5;
        bool _4849;
        if (_4842)
        {
            _4849 = in.vUv.y < 2.5;
        }
        else
        {
            _4849 = _4842;
        }
        if (_4849)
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
    float3 fill = mix(_163.uFillLow.xyz, _163.uFillHigh.xyz, float3(sky));
    float3 param_42 = in.vWorld + (n * 0.3300000131130218505859375);
    float param_43 = 1.5499999523162841796875;
    float4 shelter = localSky(param_42, param_43, _163, uCanopy, uCanopySmplr);
    float3 param_44 = in.vWorld + (n * 0.4000000059604644775390625);
    float4 irradiance = indirectAt(param_44, _163, uFloor, uFloorSmplr, uIrradiance, uIrradianceSmplr);
    float canopyShade = shelter.w * (isFoliageMat ? 0.2599999904632568359375 : 0.7799999713897705078125);
    float leafCover = smoothstep(0.014999999664723873138427734375, 0.115000002086162567138671875, shelter.y - fast::max(shelter.x, shelter.z));
    float through = ((daylight * (1.0 - wetness)) * leafCover) * shelter.w;
    canopyShade *= (1.0 - (0.189999997615814208984375 * through));
    float occ = fast::max(canopyShade, irradiance.w);
    fill *= mix(float3(1.03499996662139892578125), float3(0.23999999463558197021484375, 0.3400000035762786865234375, 0.5099999904632568359375), float3(occ));
    fill += (irradiance.xyz * (1.2400000095367431640625 - (0.63999998569488525390625 * fast::max(n.y, 0.0))));
    fill *= (1.0 - (0.319999992847442626953125 * fast::max(0.0, in.vIndirect.w - occ)));
    fill += (fast::max(float3(0.0), in.vIndirect.xyz - (irradiance.xyz * 0.579999983310699462890625)) * (0.89999997615814208984375 - (0.2599999904632568359375 * n.y)));
    fill += ((((float3(0.0949999988079071044921875, 0.1019999980926513671875, 0.0579999983310699462890625) * _163.uSunColor.xyz) * through) * (1.0 - shadow)) * sky);
    shadow *= (1.0 - (occ * (0.180000007152557373046875 + (0.300000011920928955078125 * wetness))));
    if (((matId == 0) && (!isFrontage)) || (matId == 5))
    {
        float gloss = smoothstep(0.0199999995529651641845703125, 0.680000007152557373046875, fast::max(color.x, fast::max(color.y, color.z)));
        rough = mix(0.5299999713897705078125, 0.2899999916553497314453125, gloss);
        f0 = mix(0.034000001847743988037109375, 0.07299999892711639404296875, gloss);
        specLight += (((_163.uFillHigh.xyz * powr(1.0 - abs(dot(n, viewDir)), 3.0)) * 0.125) * gloss);
    }
    float3 param_45 = in.vWorld;
    float3 param_46 = n;
    float3 light = (fill + ((_163.uSunColor.xyz * wrapSun) * shadow)) + streetLightAt(param_45, param_46, _163);
    bool roadGlint = (matId == 2) && (wetness > 0.100000001490116119384765625);
    float film = 0.0;
    if (roadGlint)
    {
        float3 reflected_1 = reflect(-viewDir, n);
        int sCount = int(_163.uLightMeta.x + 0.5);
        for (int i_1 = 0; i_1 < sCount; i_1++)
        {
            float3 delta = _163.uLightSite[i_1].xyz - in.vWorld;
            float d2 = dot(delta, delta);
            float3 toward = delta * rsqrt(fast::max(0.00999999977648258209228515625, d2));
            float3 err = reflected_1 - toward;
            float line = (dot(err.xz, err.xz) * 720.0) + ((err.y * err.y) * 32.0);
            float strength = 0.37999999523162841796875;
            specLight += (_163.uLightRgb[i_1].xyz * ((strength * exp2(-line)) / (1.0 + (0.02199999988079071044921875 * d2))));
        }
    }
    if (isFoliageMat)
    {
        float leafSun = dot(n, sunDir);
        float sss = (powr(fast::clamp(dot(viewDir, -sunDir), 0.0, 1.0), 3.0) * (0.20000000298023223876953125 + (0.800000011920928955078125 * shadow))) * (1.0 - (0.449999988079071044921875 * occ));
        float leafEdge = 1.0 - abs(dot(n, viewDir));
        float rimMask = (leafEdge * leafEdge) * (1.0 - (0.550000011920928955078125 * occ));
        light += (((_163.uSunColor.xyz * float3(1.15999996662139892578125, 1.03999996185302734375, 0.519999980926513671875)) * sss) * (0.07999999821186065673828125 + (0.300000011920928955078125 * leafEdge)));
        light += ((_163.uFillHigh.xyz * rimMask) * 0.10999999940395355224609375);
        light += (((((float3(0.23000000417232513427734375, 0.24500000476837158203125, 0.1019999980926513671875) * _163.uSunColor.xyz) * daylight) * (1.0 - wetness)) * (1.0 - sky)) * (0.3499999940395355224609375 + (0.64999997615814208984375 * leafEdge)));
        float crown_1 = fast::max(n.y, 0.0);
        float sunFacet = fast::max((leafSun * 0.7799999713897705078125) + 0.2199999988079071044921875, 0.0);
        float rimSun = (sunFacet * leafEdge) * (1.0 - (0.5 * occ));
        light += (((float3(0.949999988079071044921875, 0.819999992847442626953125, 0.4000000059604644775390625) * _163.uSunColor.xyz) * (((0.0900000035762786865234375 * crown_1) * sunFacet) + ((0.1599999964237213134765625 * rimSun) * rimSun))) * shadow);
        light *= mix(float3(0.7599999904632568359375, 0.87999999523162841796875, 1.019999980926513671875), float3(1.03999996185302734375, 0.9900000095367431640625, 0.89999997615814208984375), float3(crown_1 * (0.449999988079071044921875 + (0.550000011920928955078125 * shadow))));
    }
    bool _5280 = ((matId == 1) || (matId == 2)) || (matId == 10);
    bool _5286;
    if (_5280)
    {
        _5286 = _163.uRiderPos.w > 0.0;
    }
    else
    {
        _5286 = _5280;
    }
    if (_5286)
    {
        float2 rel = in.vWorld.xz - _163.uRiderPos.xz;
        float dy = abs(in.vWorld.y - _163.uRiderPos.y);
        if ((dot(rel, rel) < 4.5) && (dy < 1.0))
        {
            float2 _5319;
            if (length(_163.uRiderFwd.xz) > 9.9999997473787516355514526367188e-05)
            {
                _5319 = _163.uRiderFwd.xz;
            }
            else
            {
                _5319 = float2(1.0, 0.0);
            }
            float2 fwd = fast::normalize(_5319);
            float2 right = float2(-fwd.y, fwd.x);
            float ax = dot(rel, fwd);
            float az = dot(rel, right);
            float bikeOcc = exp(((-(ax * ax)) / 0.4623999893665313720703125) - ((az * az) / 0.07840000092983245849609375));
            float tireOcc = exp(((-(ax * ax)) / 0.2915999889373779296875) - ((az * az) / 0.0120999999344348907470703125));
            float axle = abs(ax) - 0.540000021457672119140625;
            tireOcc = fast::max(tireOcc, exp((((-axle) * axle) * 21.0) - ((az * az) * 74.0)));
            float contact = fast::clamp((bikeOcc * 0.449999988079071044921875) + (tireOcc * 0.550000011920928955078125), 0.0, 1.0) * (1.0 - smoothstep(0.3499999940395355224609375, 0.949999988079071044921875, dy));
            float contactStrength = mix(mix(0.4000000059604644775390625, 0.7799999713897705078125, wetness), 0.699999988079071044921875, daylight);
            light *= (1.0 - fast::clamp(contact * contactStrength, 0.0, 0.7200000286102294921875));
            specLight *= (1.0 - fast::clamp(contact * 0.87999999523162841796875, 0.0, 0.87999999523162841796875));
        }
    }
    if (headlight > 0.00999999977648258209228515625)
    {
        float3 toFrag = in.vWorld - _163.uHeadPos.xyz;
        float hDist = length(toFrag);
        if (hDist < 32.0)
        {
            float3 dir = toFrag / float3(fast::max(hDist, 0.001000000047497451305389404296875));
            float cone = smoothstep(0.7599999904632568359375, 0.959999978542327880859375, dot(dir, fast::normalize(_163.uRiderFwd.xyz)));
            float atten = 1.0 / (1.0 + ((0.014999999664723873138427734375 * hDist) * hDist));
            light += (float3(1.5499999523162841796875, 1.37999999523162841796875, 1.0499999523162841796875) * ((cone * atten) * headlight));
        }
    }
    float _5471;
    if (allowSpec)
    {
        float3 param_47 = n;
        float3 param_48 = viewDir;
        float3 param_49 = sunDir;
        float param_50 = rough;
        float param_51 = f0;
        _5471 = ggxSpec(param_47, param_48, param_49, param_50, param_51) * shadow;
    }
    else
    {
        _5471 = 0.0;
    }
    float specAmt = _5471;
    float3 diffColor = color * (1.0 - (metallic * 0.819999992847442626953125));
    float3 _5498;
    if (matId == 6)
    {
        _5498 = mix(float3(1.0), color, float3(metallic));
    }
    else
    {
        _5498 = float3(1.0);
    }
    float3 specTint = _5498;
    if ((matId == 6) && (metallic > 0.0500000007450580596923828125))
    {
        float3 refl = reflect(-viewDir, n);
        float3 envCol = mix(_163.uFillLow.xyz, _163.uFillHigh.xyz, float3(fast::clamp((refl.y * 0.5) + 0.5, 0.0, 1.0))) * 2.2000000476837158203125;
        float fres_1 = mix(0.25, 1.0, powr(1.0 - fast::max(dot(n, viewDir), 0.0), 3.0));
        specLight += ((((envCol * color) * metallic) * (1.0 - rough)) * fres_1);
    }
    bool _5556 = !isFoliageMat;
    bool _5564;
    if (_5556)
    {
        _5564 = (matId == 0) || (matId == 5);
    }
    else
    {
        _5564 = _5556;
    }
    float _5565;
    if (_5564)
    {
        _5565 = powr(1.0 - fast::max(dot(n, viewDir), 0.0), 3.7999999523162841796875) * 0.10999999940395355224609375;
    }
    else
    {
        _5565 = 0.0;
    }
    float rim = _5565;
    if (isFoliageMat)
    {
        float topLit = smoothstep(-0.3300000131130218505859375, 0.89999997615814208984375, n.y);
        light *= mix(float3(0.579999983310699462890625, 0.7400000095367431640625, 0.87999999523162841796875), float3(1.13999998569488525390625, 1.12000000476837158203125, 0.89999997615814208984375), float3(topLit));
        light += ((((_163.uFillHigh.xyz * float3(0.20000000298023223876953125, 0.2700000107288360595703125, 0.07999999821186065673828125)) * smoothstep(0.100000001490116119384765625, 1.0, n.y)) * (1.0 - (0.550000011920928955078125 * occ))) * (0.449999988079071044921875 + (0.550000011920928955078125 * shadow)));
    }
    float3 shaded = (((diffColor * light) + ((_163.uSunColor.xyz * specTint) * specAmt)) + specLight) + (_163.uFillHigh.xyz * rim);
    if (isFrontage)
    {
        shaded += (float3(1.92999994754791259765625, 0.819999992847442626953125, 0.20000000298023223876953125) * fast::max(baseColor.x - 1.0, 0.0));
    }
    if ((matId == 1) || isFoliageMat)
    {
        shaded *= mix(float3(1.0), float3(0.519999980926513671875, 0.689999997615814208984375, 0.939999997615814208984375), float3(wetness));
    }
    bool _5658 = cleanSurface && isFoliageMat;
    bool _5667;
    if (_5658)
    {
        _5667 = in.vColor.y > (in.vColor.x * 0.920000016689300537109375);
    }
    else
    {
        _5667 = _5658;
    }
    if (_5667)
    {
        float planeLight = smoothstep(-0.4799999892711639404296875, 0.699999988079071044921875, (n.y * 0.519999980926513671875) + (dot(sunDir, n) * 0.4799999892711639404296875));
        float3 tint_1 = mix(float3(0.62000000476837158203125, 0.86000001430511474609375, 1.2400000095367431640625), float3(0.7599999904632568359375, 0.949999988079071044921875, 0.7799999713897705078125), float3(planeLight));
        shaded *= mix(float3(1.0), tint_1, float3(surfaceMix));
        shaded += (((float3(0.006000000052154064178466796875, 0.0130000002682209014892578125, 0.0240000002086162567138671875) * (1.0 - planeLight)) * (1.0 - (0.75 * occ))) * surfaceMix);
    }
    if (((!isMirror) && (surfaceMix < 0.999000012874603271484375)) && isFoliageMat)
    {
        float edge_1 = 1.0 - abs(dot(n, viewDir));
        shaded += (((((float3(0.670000016689300537109375, 0.829999983310699462890625, 0.589999973773956298828125) * _163.uFillHigh.xyz) * 0.119999997317790985107421875) * edge_1) * edge_1) * (1.0 - surfaceMix));
    }
    bool _5739 = matId == 0;
    bool _5747;
    if (_5739)
    {
        _5747 = abs(in.vUv.x + 24.0) < 0.001000000047497451305389404296875;
    }
    else
    {
        _5747 = _5739;
    }
    bool _5753;
    if (_5747)
    {
        _5753 = in.vUv.y > 0.0;
    }
    else
    {
        _5753 = _5747;
    }
    bool _5760;
    if (_5753)
    {
        _5760 = in.vUv.y <= 5.0100002288818359375;
    }
    else
    {
        _5760 = _5753;
    }
    if (_5760)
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
    bool _5796 = _163.uParams.w == 13.0;
    bool _5803;
    if (_5796)
    {
        _5803 = in.vUv.y >= 3.900000095367431640625;
    }
    else
    {
        _5803 = _5796;
    }
    bool _5810;
    if (_5803)
    {
        _5810 = in.vUv.y <= 5.099999904632568359375;
    }
    else
    {
        _5810 = _5803;
    }
    if (_5810)
    {
        float running = 1.0 - smoothstep(0.12999999523162841796875, 0.85000002384185791015625, daylight);
        if (in.vUv.y < 4.5)
        {
            shaded += (float3(1.39999997615814208984375, 1.2000000476837158203125, 0.839999973773956298828125) * running);
        }
        else
        {
            shaded += (float3(1.0, 0.0320000015199184417724609375, 0.00999999977648258209228515625) * ((0.4000000059604644775390625 * running) + (1.5 * _163.uPaintTint.y)));
        }
    }
    bool _5839 = matId == 5;
    bool _5846;
    if (_5839)
    {
        _5846 = in.vUv.x < (-16.5);
    }
    else
    {
        _5846 = _5839;
    }
    bool _5852;
    if (_5846)
    {
        _5852 = in.vUv.y > 0.0;
    }
    else
    {
        _5852 = _5846;
    }
    bool _5859;
    if (_5852)
    {
        _5859 = in.vUv.y <= 1.00100004673004150390625;
    }
    else
    {
        _5859 = _5852;
    }
    if (_5859)
    {
        if (abs(in.vUv.x + 17.0) < 0.00999999977648258209228515625)
        {
            float3 param_52 = in.vColor;
            shaded += (toLinear(param_52) * (0.579999983310699462890625 * fast::min(1.0, in.vUv.y)));
        }
        bool _5884 = abs(in.vUv.x + 18.0) < 0.00999999977648258209228515625;
        bool _5892;
        if (_5884)
        {
            float2 param_53 = gl_FragCoord.xy;
            _5892 = ign(param_53) < 0.319999992847442626953125;
        }
        else
        {
            _5892 = _5884;
        }
        if (_5892)
        {
            discard_fragment();
        }
        if (abs(in.vUv.x + 19.0) < 0.00999999977648258209228515625)
        {
            shaded += (float3(0.37999999523162841796875) * powr(fast::max(0.0, dot(n, fast::normalize(viewDir + sunDir))), 22.0));
        }
    }
    float3 param_54 = shaded;
    float3 param_55 = viewDir;
    float3 param_56 = sunDir;
    out.outColor = float4(applyFog(param_54, param_55, param_56, _163, in.vWorld), 1.0);
    return out;
}

