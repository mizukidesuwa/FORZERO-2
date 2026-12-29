#version 450
#extension GL_EXT_control_flow_attributes : require
#if defined(EXTRA_OPAQUE)
#define OPAQUE_PASS
#define EXTRA_LIGHTING
#elif defined(EXTRA_MIRROR)
#define MIRROR_PASS
#define EXTRA_LIGHTING
#elif defined(EXTRA_LABEL)
#define LABEL_PASS
#define EXTRA_LIGHTING
#elif defined(PROP_INSTANCES)
#define EXTRA_LIGHTING
#elif defined(BASE_PROP)
#define PROP_INSTANCES
#endif
#extension GL_GOOGLE_include_directive : require
#include "prop_coverage.h"
#ifdef EXTRA_LIGHTING
#include "../src/render/cloud_deck.h"
#endif
#if defined(OPAQUE_PASS) || defined(PROP_INSTANCES)
// Props only shade with read-only EQUAL. Their depth pass handles the fade.
layout(early_fragment_tests) in;
#endif

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 4) in vec4 vFarShadow;
layout(location = 5) in vec4 vNearShadow;
layout(location = 6) in vec4 vIndirect;
layout(location = 7) flat in float vWallSeed;
layout(location = 8) flat in vec2 vPropInfo;
#ifdef LABEL_PASS
layout(location = 9) flat in vec4 vLabel;
#endif
#ifdef EXTRA_LIGHTING
layout(location = 10) in float vVolumeWeight;
#endif

layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2DShadow uFarShadow;
layout(set = 2, binding = 1) uniform sampler2DShadow uNearShadow;
layout(set = 2, binding = 2) uniform sampler2D uWetScene;
layout(set = 2, binding = 3) uniform sampler2D uReflection;
layout(set = 2, binding = 4) uniform sampler2D uGroundNoise;
layout(set = 2, binding = 5) uniform sampler2D uCover;
layout(set = 2, binding = 6) uniform sampler2D uCanopy;
layout(set = 2, binding = 7) uniform sampler2D uIrradiance;
layout(set = 2, binding = 8) uniform sampler2D uFloor;
#ifdef EXTRA_LIGHTING
layout(set = 2, binding = 9) uniform sampler2D uCloudDensity;
#endif
#ifdef LABEL_PASS
#ifdef EXTRA_LIGHTING
layout(set = 2, binding = 10) uniform sampler2DArray uLabels;
#else
layout(set = 2, binding = 9) uniform sampler2DArray uLabels;
#endif
#endif

layout(set = 3, binding = 0) uniform FragUBO {
    mat4 uVp;           // cached camera for reused water, current view otherwise
    vec4 uEye;          // xyz = eye pos, w = timeSec
    vec4 uSun;          // xyz = normalized sun dir, w = daylight weight
    vec4 uSunColor;     // rgb = direct sun light, w = cloudShadow
    vec4 uFillLow;      // rgb = lower hemisphere fill, w = headlight
    vec4 uFillHigh;     // rgb = upper hemisphere fill, w = mirrorLevel
    vec4 uFogColor;     // rgb = fog base color, w = fogHeight
    vec4 uSunScatter;   // rgb = forward fog scatter, w = hasWetScene (1 or 0)
    vec4 uParams;       // x = fogDensity, y = wetness, z = flags (bit0=isMirror, bit1=hasReflect, bit2=farOnly, bit3=reproject), w = materialId
    vec4 uRiderPos;     // xyz = rider pos, w = contactShadowStrength
    vec4 uRiderFwd;     // xyz = rider forward / head dir, w = wind.x
    vec4 uHeadPos;      // xyz = headlight world pos, w = wind.z
    vec4 uScreenSize;   // xy = target size, zw = horizontal/vertical light reach in cells
    vec4 uSurfaceDomain; // ground cover (originXZ, invSize, 0) or cached water UV bounds
    vec4 uMatProps;     // x = roughness, y = metallic, z = wide PCF, w = shadowStrength
    vec4 uLightSite[6]; // xyz = local light world pos, [0].w = rear lamp slot + 1 or zero
    vec4 uLightRgb[6];  // rgb = local light HDR radiance
    vec4 uStreetBounds; // xy = minXZ, zw = maxXZ
    vec4 uLightMeta;    // x = streetCount, y = precipitation, z = blockers, w = mist
    vec4 uPaintTint;    // xyz = sRGB target paint, w = strength. For ghost/traffic, x = coverage.
    vec4 uCanopyDomain; // xyz = origin, w = invSpan (0 if disabled)
#ifdef EXTRA_LIGHTING
    vec4 uDeck;
    vec4 uAir;
    vec4 uSurface;
    vec4 uLeaves;
    vec4 uRearContact;
    vec4 uFrontContact;
    vec4 uBlockers[5];
#endif
};

// Material IDs:
//  0 = solid (masonry / scenery / urban / frontage / props)
//  1 = terrain
//  2 = road
//  3 = foliage
//  4 = water
//  5 = vehicle / rider
//  6 = external PBR GLB
//  7 = distant ridgelines
//  8 = translucent ghost rider/vehicle
//  9 = emissive 3D route gates
// 10 = tiled pavement
// 11 = road/building signs (label texture array)

vec3 toLinear(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.2));
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

#ifdef EXTRA_LIGHTING
// Keep the fade centred on the observer, with enough room to gather
// neighbouring samples even immediately before a 64 m field recenter.
float fieldDistance(vec3 p, vec2 uv) {
    if (uDeck.x>0.) {
        vec2 eye=abs(p.xz-uEye.xz);
        return max(eye.x,eye.y)*(.29/66.);
    }
    return max(abs(uv.x),abs(uv.y));
}

#endif
vec4 indirectAt(vec3 p) {
    if (uCanopyDomain.w <= 0.0001) return vec4(0.0);
    vec3 rel = p - uCanopyDomain.xyz;
    vec2 offset = rel.xz * uCanopyDomain.w;
#ifdef EXTRA_LIGHTING
    float radius=fieldDistance(p,offset);
    if (radius >= 0.29) return vec4(0.0);
#else
    if (max(abs(offset.x), abs(offset.y)) >= 0.29) return vec4(0.0);
#endif
    vec2 uv = offset + 0.5;
    float ground = textureLod(uFloor, uv, 0.0).a;
    float h = rel.y - ((ground > 0.0 ? ground : 0.375) - 0.5) * 128.0;
#ifdef EXTRA_LIGHTING
    float falloff = (1.0 - smoothstep(0.18, 0.29, radius))
#else
    float falloff = (1.0 - smoothstep(0.18, 0.29, max(abs(offset.x), abs(offset.y))))
#endif
                  * (1.0 - smoothstep(1.6, 8.0, abs(h)));
    vec4 e = textureLod(uIrradiance, uv, 0.0);
    return vec4(e.rgb * e.rgb, e.a) * falloff;
}

vec4 localSky(vec3 pos, float blur) {
    if (uCanopyDomain.w <= 0.0001) return vec4(0.0);
    vec3 rel = pos - uCanopyDomain.xyz;
    vec2 uv = rel.xz * uCanopyDomain.w;
#ifdef EXTRA_LIGHTING
    float radius=fieldDistance(pos,uv);
    if (radius >= 0.29) return vec4(0.0);
    float influence = 1.0 - smoothstep(0.19, 0.29, radius);
#else
    if (max(abs(uv.x), abs(uv.y)) >= 0.29) return vec4(0.0);
    float influence = 1.0 - smoothstep(0.19, 0.29, max(abs(uv.x), abs(uv.y)));
#endif
    float lod = blur + log2(max(float(textureSize(uCanopy, 0).x), 1.0) / 512.0);
    vec4 sampleField = textureLod(uCanopy, 0.5 + uv, lod);
    float ceiling = (sampleField.a - 0.5) * 128.0 - rel.y;
    return vec4(sampleField.rgb, influence * smoothstep(0.35, 3.5, ceiling));
}

// Exact FORZERO-6 terrain-field.js ground noise & cached terrain field evaluation
float noise(vec2 p) {
    vec2 f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return texture(uGroundNoise, (floor(p) + s + 0.5) / 512.0).r;
}

vec4 terrainFieldAt(vec2 p) {
    float h = noise(p * 0.055);
    vec2 relief = h - vec2(
        noise((p + vec2(1.6, 0.0)) * 0.055),
        noise((p + vec2(0.0, 1.6)) * 0.055));
    float macro = noise(p * 0.030) * 0.65 + noise(p * 0.072 + vec2(17.3, 9.1)) * 0.35;
    return vec4(relief, macro, noise(p * 0.14));
}

// FORZERO-6 frontage-material.js facade layout with a recessed interior.
float insetRect(vec2 p, vec2 halfSize, vec2 aa) {
    vec2 inside = 1.0 - smoothstep(halfSize - aa, halfSize + aa, abs(p));
    return inside.x * inside.y;
}

vec3 frontageColor(vec3 wall, vec3 baseVColor, vec3 n, vec3 viewDir, float wallSeed, vec2 footprint, float daylight, float wetness) {
    float family = floor((vUv.x + 0.0001) / 128.0);
    vec2 uv = vec2(vUv.x - family * 128.0, -vUv.y - 32.0);
    vec2 aa = clamp(footprint * 0.55, vec2(0.0006), vec2(0.22));
    float pitch = max(footprint.x, footprint.y);
    if (daylight > .001) {
        pitch = max(pitch, daylight * 0.27 * smoothstep(108.0, 370.0, length(uEye.xyz - vWorld)));
    }
    vec2 p = fract(uv) - 0.5;
    bool curtain = (family == 11.0);
    bool metal = curtain || (family == 2.0) || (family == 5.0);
    bool shop = (family == 3.0);
    bool base = (family == 4.0);
    bool residence = (family == 12.0);
    bool classroom = residence || (family == 10.0);
    bool arcade = (family == 9.0);
    bool arch = arcade || (family == 8.0);
    bool stone = base || arcade || (family == 1.0);
    bool brickwork = (family == 6.0);
    vec3 distant = wall * (metal ? vec3(0.74, 0.83, 0.87) : vec3(0.89, 0.90, 0.90));
    if (pitch >= 0.72) return brickwork ? wall : distant;
    float close = 1.0 - smoothstep(0.16, 0.70, pitch * (stone ? 6.0 : 24.0));
    if (!metal && !shop && !classroom && close > 0.0) {
        vec2 brickUV = uv * (stone ? vec2(3.0, 6.0) : vec2(10.0, 24.0));
        brickUV.x += 0.5 * mod(floor(brickUV.y), 2.0);
        vec2 mortar = abs(fract(brickUV) - 0.5);
        float joint = smoothstep(0.43, 0.49, max(mortar.x, mortar.y));
        wall *= 1.0 + close * (0.096 * joint + 0.09 * (hash(floor(brickUV)) - 0.5));
    }
    if (brickwork) return wall;

    vec2 size = curtain ? vec2(0.478, 0.406) : metal ? vec2(0.435, 0.345) : shop ? vec2(0.433, 0.361) :
                classroom ? vec2(0.354, 0.312) : arch ? vec2(0.30, 0.353) : base ? vec2(0.248, 0.32) :
                stone ? vec2(0.275, 0.328) : vec2(0.265, 0.34);
    if (family == 7.0) size = vec2(0.31, 0.29);
    vec3 trim = curtain ? wall * 0.81 : metal ? vec3(0.51, 0.55, 0.54) : shop ? wall * 0.72 :
                mix(wall, vec3(0.90, 0.85, 0.74), 0.69);
    if (family == 7.0) trim = wall * 0.76;

    float facing = abs(dot(viewDir, n));
    vec2 tangent = vec2(dot(viewDir.xz, vec2(n.z, -n.x)), viewDir.y);
    vec2 recess = tangent * ((curtain ? 0.010 : 0.038) / max(0.32, facing));
    vec2 gap = abs(p) - size;
    if (arch) {
        float sc = arcade ? 0.78 : 0.50;
        vec2 crown = vec2(p.x * sc, max(0.0, p.y - size.y + size.x * sc));
        gap.y = max(-p.y - size.y, length(crown) - size.x * sc);
    }
    float outside = max(gap.x, gap.y);
    float edge = max(aa.x, aa.y);
    if (!curtain) {
        float sill = insetRect(p + vec2(0.0, size.y + 0.045), vec2(size.x + 0.052, 0.027), aa);
        wall = mix(wall, trim * 0.78, sill);
        float moulding = arch ? 0.045 : 0.029;
        wall = mix(wall, trim, 1.0 - smoothstep(moulding - edge, moulding + edge, outside));
    }
    float pane = 1.0 - smoothstep(-edge, edge, outside);
    vec2 q = p - recess;
    float interior = insetRect(q, size - vec2(0.009), aa);
    float seed = hash(floor(uv) + vec2(wallSeed, floor(baseVColor.r * 255.0 + 0.5)));
    float sky = smoothstep(-0.16, 0.32, -viewDir.y);
    vec3 glass = mix(vec3(0.115, 0.180, 0.205), vec3(0.315, 0.425, 0.475), clamp(seed * 0.52 + sky * 0.30 + 0.08, 0.0, 1.0));
    if (curtain) glass = mix(glass, wall, 0.40);
    float blind = smoothstep(0.56, 0.78, seed) * smoothstep(0.18 - aa.y, 0.20 + aa.y, q.y + (seed - 0.74) * 0.8);
    vec3 blindColor = mix(vec3(0.45, 0.41, 0.36), vec3(0.54, 0.49, 0.41), fract(seed * 7.3));
    glass = mix(glass, blindColor, blind * 0.64);
    glass += vec3(0.055, 0.085, 0.115) * (1.0 - facing) * (1.0 - facing) * (1.0 - 0.45 * blind);

    float headlight = uFillLow.w;
    float occupied = smoothstep(0.58, 0.82, seed) * headlight;
    if (residence) {
        occupied = smoothstep(0.27, 0.61, seed) * headlight;
    }
    float office = smoothstep(0.69, 0.86, seed) * smoothstep(0.32, 0.63, hash(floor(uv * vec2(0.25, 1.0)) + wallSeed));
    occupied = max(occupied, office * (0.58 + 0.42 * hash(floor(uv) + 2.0)) * wetness);
    if (curtain) glass += vec3(0.03, 0.095, 0.14) * smoothstep(-0.08, 0.24, -viewDir.y);

#ifdef EXTRA_LIGHTING
    // Keep each lit bay stable as rain arrives. Window courses start at the
    // sill, so use facade UVs for the damp plinth even on sloping streets.
    float evening = uSurface.w > 0.0 ? wetness * headlight : 0.0;
    if (evening > .001) {
        float ground = 1. - smoothstep(.06, .24 + edge, uv.y);
        wall *= 1. - .27 * evening * ground;
        if (shop) occupied = max(occupied, evening * (.77 + .18 * seed));
    }
#endif
    glass = mix(glass, vec3(1.89, 1.26, 0.62) * (1.0 + q.y * 0.34), occupied);
    if(pane*interior>.001 && pitch<.072) {
        // Trace one analytic room in window coordinates. The walls and ceiling
        // move behind the frame as the rider passes. Fade before subpixel size.
        float detail=1.-smoothstep(.012,.072,pitch);
        vec2 ray=-tangent*(.63/max(.10,facing));
        vec2 hit=(vec2(.49)-sign(ray)*q)/max(abs(ray),vec2(.0001));
        float depth=clamp(min(hit.x,hit.y),0.,1.);
        vec2 room=q+ray*depth;
        float side=smoothstep(.46,.49,abs(room.x));
        float ceiling=smoothstep(.46,.49,room.y);
        float floorShade=smoothstep(.29,.49,-room.y);
        float cornice=1.-smoothstep(.025,.04+aa.y,abs(depth-.54));
        float light=ceiling*cornice*(1.-smoothstep(.23,.28+aa.x,abs(room.x)));
        float shade=.68+.20*depth-.22*side-.24*floorShade+.14*ceiling;
        vec3 roomColor=glass*shade+light*vec3(.31,.25,.16)*(.14+1.16*occupied);
#ifdef EXTRA_LIGHTING
        if (evening > .001) {
            // One short curtain, or a low display counter in a shop. Sample
            // before the back wall and clip at the first wall intersection.
            float inset = shop ? .35 : .14;
            vec2 item = q + ray * inset;
            float occluder = shop
                ? insetRect(item + vec2(0., .31), vec2(.36, .17), aa)
                : smoothstep(.26 - aa.x, .30 + aa.x, item.x * (seed < .75 ? -1. : 1.));
            float coverage = smoothstep(inset, inset + .07, depth) * occluder;
            vec3 bounce = mix(vec3(1., .89, .78), vec3(.90, 1.04, 1.27), seed);
            roomColor *= mix(vec3(1.), bounce * (1. - .55 * coverage), evening * occupied);
            // A recessed display shelf and linen shades sit behind the counter.
            // Anchor them in facade coordinates and filter before they get small.
            if (shop && pitch < .045 && uv.y < 1.) {
                vec2 shelf = q + ray * .53;
                float fade = evening * occupied * (1. - smoothstep(.012, .045, pitch))
                           * smoothstep(.53, .60, depth) * (1. - coverage);
                float ledge = insetRect(shelf + vec2(0., .105), vec2(.40, .022), aa);
                float direction = seed < .5 ? -1. : 1.;
                float post = shelf.x * direction - (.14 + .11 * seed);
                float stem = insetRect(vec2(post, shelf.y + .02), vec2(.012, .08), aa);
                float h = shelf.y - .088;
                float shadeWidth = .086 - .36 * clamp(h, -.06, .06);
                float linen = insetRect(vec2(post, h), vec2(shadeWidth, .060), aa);
                vec3 brass = vec3(.34, .23, .14) * (.85 + .3 * seed);
                float stand = insetRect(vec2(post, shelf.y + .075), vec2(.052, .012), aa);
                roomColor = mix(roomColor, brass, fade * max(ledge, max(stand, stem)));
                // Group neighbouring objects on the opposite side of the shelf.
                vec2 row = vec2(shelf.x * direction + .17, shelf.y + .083);
                float slot = clamp(floor((row.x + .135) / .09), 0., 2.);
                float height = .076 + .051 * fract(seed * 5. + slot * .62);
                float display = insetRect(vec2(row.x + .09 - slot * .09, row.y - height),
                                          vec2(.036, height), aa);
                vec3 binding = mix(vec3(.22, .16, .13), vec3(.14, .33, .30), fract(seed + slot * .53));
                roomColor = mix(roomColor, binding, fade * display);
                vec3 cloth = mix(vec3(1.35, .46, .16), vec3(.24, .64, .59), smoothstep(.4, .6, seed));
                roomColor = mix(roomColor, cloth, fade * linen);
            }
        }
#endif
        vec3 reflected=reflect(-viewDir,n);
        vec4 street=localSky(vWorld+reflected*17.,1.4);
        vec3 reflection=mix(vec3(.16,.20,.26),vec3(.46,.58,.70),smoothstep(-.12,.32,reflected.y));
        reflection=mix(reflection,street.rgb*.69,street.a*.81);
        float glare=(.08+.30*(1.-facing))*(1.-.85*occupied)*(1.-.30*blind);
        roomColor=mix(roomColor,reflection,glare);
        glass=mix(glass,roomColor,detail*(1.-.68*blind));
    }
    glass *= 1.0 - 0.30 * smoothstep(size.y - 0.10 - aa.y, size.y + aa.y, p.y);
    vec2 bars = abs(q - vec2(0.0, shop ? 0.19 : arch ? size.y - (arcade ? 0.78 : 0.50) * size.x : 0.034));
    if (family == 0.0 || arch) {
        bars.x = abs(bars.x - size.x / 3.0);
        if (!arch) bars.y = min(abs(q.y), abs(abs(q.y) - size.y * 0.50));
    }
    vec2 rails = 1.0 - smoothstep(vec2(0.007, 0.010) - aa, vec2(0.007, 0.010) + aa, bars);
    glass = mix(glass, trim * 0.90, max(rails.x, rails.y) * (1.0 - smoothstep(0.02, 0.105, pitch)));
    vec3 jamb = trim * (0.45 + 0.26 * step(0.0, p.x * recess.x));
    wall = mix(wall, mix(jamb, glass, interior), pane);
    if (family == 5.0) {
        float fin = 1.0 - smoothstep(0.026 - aa.x * 3.0, 0.026 + aa.x * 3.0, abs(fract(uv.x * 3.0) - 0.5));
        wall = mix(wall, vec3(0.62, 0.36, 0.24), fin * (1.0 - smoothstep(0.04, 0.17, pitch)));
    }
    return mix(wall, distant, smoothstep(0.15, 0.72, pitch));
}

// 2-cascade hardware PCF shadow sampling (Vulkan Z in [0, 1], Y-down shadow UV)
float shadow1(sampler2DShadow depth, vec4 light, float bias) {
    vec3 ndc = light.xyz / max(light.w, 1e-5);
    vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    float z = ndc.z;
    if (uv.x <= 0.002 || uv.x >= 0.998 || uv.y <= 0.002 || uv.y >= 0.998 || z > 1.0 || z < 0.0) {
        return 1.0;
    }
    float edge = max(abs(ndc.x), abs(ndc.y));
    return mix(texture(depth, vec3(uv, z - bias)), 1.0, smoothstep(0.84, 0.996, edge));
}

// The cascade selector already checked the depth and the inner 98%.
float shadowsTent(sampler2DShadow depth, vec3 ndc, float bias, float spread) {
    vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    float z = ndc.z;
    vec2 size = vec2(textureSize(depth, 0));
    if (uMatProps.z < 0.5) {
        // Separable 1:2:1 tent. Fold adjacent weights into the hardware
        // comparison filter, retaining the fractional offset of the receiver.
        vec2 phase = fract(uv * size - 0.5);
        vec2 lo = 3.0 - 2.0 * phase;
        vec2 hi = 1.0 + 2.0 * phase;
        vec2 a = (-1.0 + (2.0 - phase)/lo - phase);
        vec2 b = ( 1.0 + phase/hi - phase);
        vec2 radius = vec2(mix(1.0,1.66,smoothstep(2.1,5.88,spread))) / size;
        vec4 xy = vec4(uv,uv) + vec4(a,b)*radius.xyxy;
        float ref = z - bias;
        float top = lo.x * texture(depth,vec3(xy.xy,ref)) + hi.x * texture(depth,vec3(xy.zy,ref));
        float bottom = lo.x * texture(depth,vec3(xy.xw,ref)) + hi.x * texture(depth,vec3(xy.zw,ref));
        return (lo.y*top + hi.y*bottom) * .0625;
    }
    vec2 tap = (spread / size) * 0.62;
    float lit = 0.0;
    // Expose all nine independent wide PCF reads with constant offsets
    // and weights. Keep the original accumulation order.
    [[unroll]] for (int y = -1; y <= 1; ++y) {
        [[unroll]] for (int x = -1; x <= 1; ++x) {
            float w = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
            lit += w * texture(depth, vec3(uv + vec2(float(x), float(y)) * tap, z - bias));
        }
    }
    return lit * 0.0625;
}

float sampleCascadeShadow(float sunDot, bool isMirror, bool farOnly, float wetness) {
    float rainBlur = mix(1.0, 2.8, wetness);
    float biasFar = 0.00038 + 0.00032 * (1.0 - sunDot);
    if (isMirror || farOnly) {
        return mix(shadow1(uFarShadow, vFarShadow, biasFar), 0.78, 0.78 * wetness);
    }
    vec3 nearNdc = vNearShadow.xyz / max(vNearShadow.w, 1e-5);
    vec2 nearAbs = abs(nearNdc.xy);
    float nearEdge = max(nearAbs.x, nearAbs.y);
    float farShadow = 1.0;
    if (nearEdge >= 0.78 || nearNdc.z < 0.0 || nearNdc.z > 1.0) {
        farShadow = shadow1(uFarShadow, vFarShadow, biasFar);
    }
    float res = farShadow;
    if (nearEdge < 0.98 && nearNdc.z >= 0.0 && nearNdc.z <= 1.0) {
        float biasNear = (0.00022 + 0.00020 * (1.0 - sunDot)) * (144.9 / 352.9);
        float nearShadow = shadowsTent(uNearShadow, nearNdc, biasNear, 2.1 * rainBlur);
        float blend = smoothstep(0.78, 0.98, nearEdge);
        res = mix(nearShadow, farShadow, blend);
    }
    return mix(res, 0.76, 0.78 * wetness);
}

float ggxSpec(vec3 n, vec3 v, vec3 l, float rough, float f0) {
    vec3 h = normalize(l + v);
    float NdotL = max(dot(n, l), 0.0);
    float NdotV = max(dot(n, v), 0.001);
    float NdotH = max(dot(n, h), 0.0);
    float VdotH = max(dot(v, h), 0.0);
    float a = max(rough * rough, 0.01);
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (3.14159265 * denom * denom);
    float k = (rough + 1.0);
    k = (k * k) * 0.125;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
    float F = f0 + (1.0 - f0) * pow(1.0 - VdotH, 5.0);
    return min((D * G * F) / max(4.0 * NdotV * NdotL, 0.001), 3.0) * NdotL;
}

vec3 streetLightAt(vec3 world, vec3 normal) {
#ifdef MIRROR_PASS
    return vec3(0.0); // The mirror view submits zero local lights.
#endif
    int count = int(uLightMeta.x + 0.5);
    if (count <= 0) return vec3(0.0);
    if (any(lessThan(world.xz, uStreetBounds.xy)) || any(greaterThan(world.xz, uStreetBounds.zw))) {
        return vec3(0.0);
    }
    const float radiusSquared = 90.25; // 9.5^2
    vec3 acc = vec3(0.0);
    for (int i = 0; i < count; ++i) {
        vec3 delta = uLightSite[i].xyz - world;
        float d2 = dot(delta, delta);
        if (d2 >= radiusSquared) continue;
        float facing = max(dot(normal, delta) * inversesqrt(max(d2, 0.01)), 0.0);
        float fall = 1.0 - d2 / radiusSquared;
        acc += uLightRgb[i].rgb * (0.18 + 0.82 * facing) * fall * fall / (1.0 + 0.075 * d2);
    }
    return acc;
}

#ifdef EXTRA_LIGHTING
float deckLight(vec3 sunDir) {
    float density=textureLod(uCloudDensity,cloudDeckUv(vWorld,sunDir,uDeck),0.).r;
    return 1.-uAir.z*cloudDeckMask(density,uAir.y);
}
#endif

vec3 applyFog(vec3 color, vec3 viewDir, vec3 sunDir) {
    vec3 delta = vWorld - uEye.xyz;
    float d = length(delta.xz) + abs(delta.y) * 0.20;
    float wetness = uParams.y;
    float air = exp2(-max(0.0, vWorld.y + uEye.y - 3.0) * (0.34 * uFogColor.w));
    float optical = max(0.0, d - mix(24.0, 16.0, wetness)) * uParams.x;
    float haze = min(0.943, 1.0 - exp2(-optical * (0.85 + 1.11 * air)));
    float forward = max(dot(-viewDir, sunDir), 0.0);
    float beam = forward * forward;
    float sunAlign = beam * beam * forward;
    vec3 fogColor = mix(uFogColor.rgb, uSunScatter.rgb, sunAlign * 0.54);
    fogColor *= 0.92 + 0.18 * air;

    float band = exp2(-abs(delta.y) * 0.061);
    haze = min(0.94, haze * (0.73 + 0.23 * band));
    fogColor *= mix(vec3(0.66, 0.82, 1.04), vec3(1.19, 1.07, 0.99), band);
    float farHaze = smoothstep(160.0, 610.0, d);
    float mist = exp2(-abs(delta.y + 3.0) * mix(0.125, 0.017, farHaze));
    fogColor += wetness * mist * mix(1.0, 0.56, farHaze) * vec3(0.25, 0.146, 0.079);
    haze *= mix(1.0, 0.76 + 0.24 * mist, wetness);

    if (uSun.w > .001) {
        float distanceAir = 1.0 - exp2(-max(0.0, d - 38.0) * 0.0034);
        haze = mix(haze,min(0.86, max(haze, distanceAir)),uSun.w);
        vec3 clearFog = mix(
            vec3(0.164, 0.317, 0.531),
            uFogColor.rgb + 0.09 * uSunScatter.rgb,
            smoothstep(58.0, 320.0, d) * 0.44 + sunAlign * 0.42);
        fogColor = mix(fogColor,clearFog,uSun.w);
    }
#ifdef EXTRA_LIGHTING
    if (uAir.w>0.) {
        float horizon=1.-smoothstep(.02,.36,abs(viewDir.y));
        float extinction=1.-exp(-uAir.w*max(0.,d-24.));
        haze=mix(haze, max(haze,extinction),uAir.x*horizon);
        fogColor=mix(fogColor,uFogColor.rgb+.18*uSunScatter.rgb*sunAlign,uAir.x*farHaze);
        // A shallow layer over valley floors, attenuated above the basin.
        // Work in world height so a reflected peak stays out of the mist.
        float humidity=max(uLightMeta.w,.74*max(wetness,uLightMeta.y));
        float low=1.-smoothstep(1.,31.,vWorld.y-uFillHigh.w);
        float depth=smoothstep(44.,230.,d);
        float veil=low*depth*(.10+.35*humidity);
        haze+=veil*(1.-haze);
        fogColor=mix(fogColor,uFogColor.rgb+.28*uSunScatter.rgb*sunAlign,veil);
    }
#endif
    return mix(color, fogColor, haze);
#ifdef EXTRA_LIGHTING
}

float tyreShade(vec4 wheel,vec2 fwd) {
    vec3 p=vWorld-wheel.xyz;
    float along=dot(p.xz,fwd), lateral=dot(p.xz,vec2(-fwd.y,fwd.x));
    return wheel.w*exp(-along*along*23.-lateral*lateral*124.)*(1.-smoothstep(.05,.29,abs(p.y)));
#endif
}

void main() {
#ifdef MIRROR_PASS
    // Static solids, foliage and ridgelines only. Reflected signs use
    // their own shader. Keep the same waterline discard and far shadow.
    const bool isMirror = true, hasReflect = false, farOnly = true;
#else
    int flags = int(uParams.z + 0.5);
    bool isMirror = (flags & 1) != 0;
    bool hasReflect = (flags & 2) != 0;
    bool farOnly = (flags & 4) != 0;
#endif

#ifndef OPAQUE_PASS
    if (isMirror && vWorld.y < uFillHigh.w + 0.007) discard;

#ifdef PROP_INSTANCES
    // Coplanar near/far meshes can both pass EQUAL at the same pixel.
    if (!propCovered(vPropInfo.x, gl_FragCoord.xy)) discard;
#endif
#endif

    vec3 n = normalize(vNormal);
    vec3 sunDir = normalize(uSun.xyz);
    vec3 viewVec = uEye.xyz - vWorld;
    float dist = length(viewVec);
    vec3 viewDir = viewVec / max(dist, 1e-4);

#ifdef PROP_INSTANCES
    int matId = 0;
#elif defined(SURFACE_ID)
    const int matId = SURFACE_ID;
#elif defined(LABEL_PASS)
    int matId = 11;
#else
    int matId = int(uParams.w + 0.5);
#endif
#ifndef OPAQUE_PASS
    // One mesh throughout the original traffic fade interval.
    if (matId == 13) {
        if (ign(gl_FragCoord.xy) >= uPaintTint.x) discard;
        matId = 5;
    }
#endif
    float wetness = uParams.y;
    float timeSec = uEye.w;
    float daylight = uSun.w;
    float surfaceMix = max(daylight, smoothstep(0.0, .12, wetness));
    bool cleanSurface = surfaceMix > .001;
    float cloudShadow = uSunColor.w;
    float headlight = uFillLow.w;

    // Translucent holographic ghost rider/bike (matId == 8)
    if (matId == 8) {
        float rimG = pow(1.0 - max(abs(dot(n, viewDir)), 0.0), 2.2);
        vec3 ghostCol = mix(vec3(0.18, 0.78, 0.96), vec3(0.62, 1.0, 1.0), rimG) * 1.35;
        outColor = vec4(applyFog(ghostCol, viewDir, sunDir), uPaintTint.x * mix(0.28, 0.72, rimG));
        return;
    }

    // Emissive 3D route checkpoint gates (matId == 9)
    if (matId == 9) {
        if (vUv.x < -1.5) {
            // Alpha pass has no depth writes. Reject the far face even when
            // the route normal is reversed. Subpixel checks resolve to grey.
            vec3 enamel = vColor;
            if (vUv.x < -2.5) {
                vec2 cell = vec2(-3.0 - vUv.x, vUv.y);
                vec2 fw = max(fwidth(cell), vec2(.001));
                vec2 wave = abs(fract(cell * .5 + .25) - .5) * 2.0 - .5;
                vec2 grid = clamp(2.0 * wave / fw, -1.0, 1.0);
                float weight = 1.0 - smoothstep(.36, 1.12, max(fw.x, fw.y));
                float checks = .5 - .5 * grid.x * grid.y * weight;
                enamel = mix(vec3(.035,.058,.08), vec3(.96,.94,.82), checks);
            }
            if (dot(viewDir, n) <= 0.0) discard;
            float shade = .84 + .26 * max(dot(sunDir,n),0.) + .17 * n.y;
            outColor = vec4(applyFog(enamel * shade, viewDir, sunDir), .98);
            return;
        }
        float shadeG = 0.80 + 0.20 * max(n.y, 0.0);
        vec3 gateCol = vColor * 1.55 * shadeG;
        outColor = vec4(applyFog(gateCol, viewDir, sunDir), 0.74 * (1.0 - vUv.x));
        return;
    }

    vec2 uvFootprint = fwidth(vUv);
    vec3 baseColor = vColor;
#ifndef OPAQUE_PASS
    // Road cars share one mesh per body and footprint. Paint is packed
    // sRGB24, held exactly in the unused third traffic uniform component.
    bool roadCar = uParams.w == 13.0 && uPaintTint.z > 0.0;
    if (roadCar && vUv.y > 7.0) {
        // Four rotating alloy spokes on a circular hub. Evaluate the fourth
        // harmonic in wheel space. No geometry split or per-wheel draw.
        vec2 axis = vUv - vec2(0.0,8.0);
        axis *= inversesqrt(max(0.001,dot(axis,axis)));
        vec2 second = vec2(axis.x*axis.x-axis.y*axis.y,2.0*axis.x*axis.y);
        vec2 fourth = vec2(second.x*second.x-second.y*second.y,-2.0*second.x*second.y);
        float wave = dot(fourth,uMatProps.xy);
        float aa = smoothstep(.08,.41,max(uvFootprint.x,uvFootprint.y));
        baseColor *= .69 + .31 * (1.0-aa) * (2.0*smoothstep(-.55,.55,wave)-1.0);
    } else if (roadCar && vUv.x > 0.5) {
        uint rgb = uint(uPaintTint.z);
        baseColor *= vec3(rgb >> 16u, (rgb >> 8u) & 255u, rgb & 255u) / 255.0;
    }
#endif
    bool isFrontage = (matId == 0 && vUv.y <= -32.0);
    if (isFrontage) {
        baseColor = frontageColor(baseColor, vColor, n, viewDir, vWallSeed, uvFootprint, daylight, wetness);
    }
    vec3 color = toLinear(baseColor);

    if (matId == 5 && uParams.w < 6.0 && uPaintTint.w > 0.5) {
        float dTeal = length(vColor - vec3(0.161, 0.455, 0.427));
        float paintMask = 1.0 - smoothstep(0.14, 0.32, dTeal);
        if (paintMask > 0.001) {
            float baseLuma = max(dot(vColor, vec3(0.299, 0.587, 0.114)), 0.05);
            float refLuma = dot(vec3(0.161, 0.455, 0.427), vec3(0.299, 0.587, 0.114));
            float shadeRatio = clamp(baseLuma / refLuma, 0.65, 1.35);
            vec3 repainted = toLinear(clamp(uPaintTint.rgb * shadeRatio, 0.0, 1.0));
            color = mix(color, repainted, paintMask);
        }
    }

    // Distant ridgelines see the same deck as their reflection and shore.
    if (matId == 7) {
        float ndlR = max(dot(n, sunDir), 0.0);
#ifdef EXTRA_LIGHTING
        if (uDeck.x>0.) ndlR*=deckLight(sunDir);
#endif
        vec3 hemiR = mix(uFillLow.rgb, uFillHigh.rgb, n.y * 0.5 + 0.5);
        vec3 litR = color * (hemiR + uSunColor.rgb * ndlR);
        outColor = vec4(applyFog(litR, viewDir, sunDir), 1.0);
        return;
    }

    bool isFoliageMat = (matId == 3);
#ifdef PROP_INSTANCES
    isFoliageMat = isFoliageMat || (vPropInfo.y > 0.5);
#endif

    // FORZERO-6 applies plane alignment only in FOLIAGE_PASS. Instanced
    // plants share foliage lighting but keep their authored normals.
    if (matId == 3) {
        vec3 plane = cross(dFdx(vWorld), dFdy(vWorld));
        plane *= inversesqrt(max(1e-12, dot(plane, plane)));
        n = normalize(n + plane * (dot(n, plane) < 0.0 ? -0.52 : 0.52));
        if (cleanSurface) {
            n = normalize(n + plane * (dot(n, plane) < 0.0 ? -0.47 : 0.47) * surfaceMix);
        }
    }

    vec4 field = vec4(0.0, 0.0, 0.5, 0.5);
#ifndef MIRROR_PASS
    float asphalt = 0.5;
    float roadFootprint = 0.0;

    if (matId == 1) {
        field = terrainFieldAt(vWorld.xz);
        if (n.y > 0.60) {
            vec3 rawFace = cross(dFdx(vWorld), dFdy(vWorld));
            float faceLen = length(rawFace);
            vec3 faceN = faceLen > 1e-6 ? (rawFace / faceLen) : n;
            if (faceN.y < 0.0) faceN = -faceN;
            n = normalize(mix(n, faceN, 0.42));
            float relief = smoothstep(0.65, 0.94, n.y) * 0.68;
            if (cleanSurface) {
                n = normalize(mix(n, faceN, 0.50 * surfaceMix));
                relief *= mix(1.,.21,surfaceMix);
            }
            n = normalize(n + vec3(field.x * relief, 0.0, field.y * relief));
        }
    } else if (matId == 2) {
        vec2 footprint = fwidth(vWorld.xz);
        roadFootprint = max(footprint.x, footprint.y);
        // Keep the authored road normal. Fine random bumps and albedo
        // speckles shimmer at riding speed, especially on reflective asphalt.
        asphalt = noise(vWorld.xz * 0.55);
        float rippleWeight = 1.0 - smoothstep(0.024, 0.084, roadFootprint);
        if (uLightMeta.y > 0.01 && rippleWeight > 0.0) {
            float wetFilm = smoothstep(0.42, 0.72, asphalt * 0.6 + noise(vWorld.xz * 1.6) * 0.4)
                          * uLightMeta.y * wetness * rippleWeight;
            vec2 rc = floor(vWorld.xz * 2.8);
            vec2 rl = fract(vWorld.xz * 2.8) - 0.5;
            float rp = fract(timeSec * 1.65 + hash(rc));
            float rd = length(rl);
            float ring = sin((rd - rp * 0.45) * 44.0) * exp(-rd * 9.0) * (1.0 - rp) * wetFilm;
            n = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.28 * wetFilm) + vec3(rl.x * ring * 0.16, 0.0, rl.y * ring * 0.16));
        }
    }

#endif
    float sunDot = max(dot(n, sunDir), 0.0);
    float wrapSun = isFoliageMat ? max((dot(n, sunDir) + 0.18) / 1.18, 0.0) : sunDot;
    float shadow = 1.0;
    if (wrapSun > 0.0 && uMatProps.w > 0.001) {
        shadow = sampleCascadeShadow(sunDot, isMirror, farOnly, wetness);
        shadow = mix(1.0, shadow, uMatProps.w);
    }
    // Daylight drifting cloud shadow (FORZERO-6 shaders.js:403-424)
#ifdef EXTRA_LIGHTING
    if (uDeck.x>0.) {
        shadow*=deckLight(sunDir);
    } else if (!isMirror && cloudShadow > 0.001 && wetness < 0.1 && daylight>.001) {
#else
    if (!isMirror && cloudShadow > 0.001 && wetness < 0.1 && daylight>.001) {
#endif
        vec2 cp = vWorld.xz - sunDir.xz * vWorld.y / max(sunDir.y, 0.05);
        float skyCover = noise(cp * 0.047 + vec2(0.014, 0.009) * timeSec);
        shadow *= 1.0 - daylight * (1.-smoothstep(0.,.1,wetness)) * cloudShadow * smoothstep(0.34, 0.71, skyCover);
    }

#ifndef MIRROR_PASS
    // Water surface with planar reflection (matId == 4, FORZERO-6 shaders.js:426-457)
    if (matId == 4) {
        float ripple = sin(dot(vWorld.xz, vec2(2.35, 3.85)) - 2.4 * timeSec);
        float ripple2 = sin(dot(vWorld.xz, vec2(-0.72, 5.95)) + 1.75 * timeSec);
        float broad = sin(dot(vWorld.xz, vec2(0.37, 0.79)) - 0.55 * timeSec);
#ifdef EXTRA_LIGHTING
        if (uDeck.x>0.) {
            // Fixed wave fronts keep gusts from rotating the lake about
            // the origin. Fade small ripples before they become subpixel.
            vec2 wind=clamp(vec2(uRiderFwd.w,uHeadPos.w)*.085,-1.,1.);
            float fine=1.-.78*smoothstep(32.,135.,dist);
            ripple=(ripple+abs(wind.x)*sin(sign(wind.x)*vWorld.x*2.83-timeSec*3.1))*fine;
            ripple2=(ripple2+abs(wind.y)*sin(sign(wind.y)*vWorld.z*3.31-timeSec*3.4))*fine;
            broad*=1.+.33*min(1.,length(wind));
        }
#endif
        vec3 surface = normalize(vec3(0.013 * ripple + 0.008 * broad, 1.0, 0.014 * ripple2 - 0.009 * ripple));
        float bank = length(vUv);
        float shore = smoothstep(0.44, 0.96, bank + 0.028 * broad);
        float midBand = smoothstep(0.32, 0.72, shore);
        vec3 deep = vec3(0.014, 0.148, 0.268);
        vec3 midWater = vec3(0.028, 0.258, 0.302);
        vec3 shallow = vec3(0.088, 0.405, 0.308);
        vec3 waterBase = mix(deep, midWater, shore);
        waterBase = mix(waterBase, shallow, midBand);
        vec2 screen = gl_FragCoord.xy / max(uScreenSize.xy, vec2(1.0));
        vec2 rippleShift = vec2(ripple * 0.0012 + broad * 0.0020, ripple2 * 0.0018 + ripple * 0.0010);
        // The renderer captures one plane. Never borrow its texture for
        // a different elevation on a map with several reservoirs.
        bool samePlane = abs(vWorld.y-uFillHigh.w)<.01;
        vec3 reflected = mix(uFillLow.rgb, uFillHigh.rgb, 0.78);
        if (hasReflect && samePlane) {
            vec2 uv = clamp(screen + rippleShift, 0.002, 0.998);
            if ((flags & 8) != 0) {
                // Undo camera rotation in the cached view. The mirror pass
                // already flipped the scenery, so project the incoming ray.
                vec4 clip = uVp * vec4(-viewVec, 0.0);
                vec2 cached = 0.5 + vec2(0.5, -0.5) * clip.xy / max(clip.w, 1e-5);
                uv = clamp(cached + rippleShift, uSurfaceDomain.xy, uSurfaceDomain.zw);
            }
            reflected = textureLod(uReflection, uv, 0.0).rgb;
        }
        float NdotV = max(dot(surface, viewDir), 0.0);
        float fresnel = 0.08 + 0.36 * pow(1.0 - NdotV, 3.6);
        float shimmer = pow(max(dot(reflect(-sunDir, surface), viewDir), 0.0), 150.0);
#ifdef EXTRA_LIGHTING
        if (uSurface.w>0.) {
            float edge=pow(1.-clamp(NdotV,0.,1.),5.);
            fresnel=mix(fresnel,uSurface.y+(1.-uSurface.y)*edge,uSurface.w);
            shimmer=pow(max(dot(reflect(-sunDir,surface),viewDir),0.),2./(uSurface.x*uSurface.x));
            waterBase*=uSurface.z;
        }
#endif
        float wash = bank + (ripple2 + broad) * 0.015;
        float foamFade = 1.0 - smoothstep(40.0, 120.0, dist);
        float foamBreak = smoothstep(0.18, 0.85, 0.50 + 0.34 * ripple + 0.24 * (ripple2 - broad));
        float foamLine = smoothstep(0.935, 0.996, wash) * foamBreak * foamFade;
        float shelf = smoothstep(0.76, 0.92, wash) * (1.0 - smoothstep(0.92, 0.995, wash));
        waterBase += shelf * vec3(0.032, 0.068, 0.044);
        float ambient = clamp(uFillHigh.g * 1.55 + uSunColor.g * 0.23, 0.14, 1.0);
        float lakeTone = ambient * mix(1.0, 0.85, wetness);
#ifdef EXTRA_LIGHTING
        if (uDeck.x>0.) {
            // The reflection already contains cloud shadow. Only apply the
            // extra attenuation to shallow water and the solar highlight.
            lakeTone*=mix(1.,shadow,.38*shore);
            shimmer*=shadow;
        }
#endif
        vec3 lake = mix(waterBase * lakeTone, reflected * vec3(0.76, 0.92, 0.98) * mix(1.0, 0.76, wetness), fresnel)
                  + uSunColor.rgb * shimmer * 1.10 * (0.35 + 0.65 * shadow)
                  + vec3(0.84, 0.91, 0.92) * foamLine * 0.42 * lakeTone;
        lake *= 0.85 + 0.15 * shadow;
        outColor = vec4(applyFog(lake, viewDir, sunDir), 1.0);
        return;
    }

#endif
    float rough = 0.72;
    float f0 = 0.03;
    float metallic = 0.0;
    bool allowSpec = false;
    vec3 specLight = vec3(0.0);

    // Rock strata & granite planes (FORZERO-6 shaders.js:466-489)
    bool markedRock = (matId == 0 && abs(vUv.x - 2.0) < 0.001 && abs(vUv.y) < 0.001);
    if (markedRock || (matId == 1 && n.y < 0.78)) {
        float grain = markedRock ? noise(vWorld.xz * 0.29 + vWorld.y * 0.1) : field.w;
        float fold = markedRock ? grain * 0.38 : dot(field.xy, vec2(2.1, -1.7)) + field.z * 1.3 + grain * 0.68;
        float bed = vWorld.y * 0.24 + dot(vWorld.xz, vec2(0.032, -0.056)) + fold;
        float layer = abs(fract(bed) * 2.0 - 1.0);
        float nearMix = 1.0 - smoothstep(46.0, 164.0, dist);
        float exposure = markedRock ? 1.0 : smoothstep(0.18, 0.82, 0.6 * grain + 0.4 * field.z);
        float seam = (1.0 - smoothstep(0.015, 0.11, layer)) * nearMix * exposure;
        float stone = mix(grain, smoothstep(0.18, 0.86, layer), 0.47 * exposure);
        vec3 rock = mix(vec3(0.103, 0.125, 0.131), vec3(0.292, 0.230, 0.175), stone);
        rock *= 1.0 - 0.32 * seam;
        if (cleanSurface) {
            float altitude = smoothstep(0.0, 90.0, vWorld.y);
            vec3 plane = mix(vec3(0.155, 0.155, 0.176), vec3(0.304, 0.289, 0.273), altitude * 0.55 + 0.45 * max(0.0, n.y));
            rock = mix(rock,plane,(0.79-0.32*nearMix)*surfaceMix);
        }
        if (markedRock) color = mix(color, rock, 0.67);
        else color = mix(color, rock, 1.0 - smoothstep(0.56, 0.78, n.y));
    }

#ifndef MIRROR_PASS
    if (matId == 1) {
        // Meadow & turf palette + groundCover canopy shade / verge shoulder (FORZERO-6 shaders.js:490-521)
        float slope = 1.0 - smoothstep(0.56, 0.78, n.y);
        float zone = field.z + 0.28 * (field.w - 0.5) + 0.32 * field.x;
        float sunMeadow = smoothstep(0.38, 0.64, zone);
        vec3 coolSage = vec3(0.51, 0.86, 0.99);
        vec3 warmMeadow = vec3(1.19, 1.11, 0.64);
        float drift = smoothstep(0.43, 0.57, field.w + 0.14 * field.y);
        color *= mix(mix(coolSage, warmMeadow, sunMeadow) * (0.84 + 0.14 * drift + 0.12 * field.w), vec3(1.0), slope);
        if (cleanSurface && n.y > 0.60) {
            float turfDist = 1.0 - smoothstep(36.0, 106.0, dist);
            float turfTone = smoothstep(0.24, 0.73, 0.70 * field.z + 0.30 * field.w + 0.35 * field.x);
            vec3 turf = mix(vec3(0.061,0.143,0.049),vec3(0.179,0.255,0.065), turfTone);
            float turfVariation = .26*(field.w-.5)+.10*(field.z-.5)+.28*field.x;
            vec3 turfTint = mix(vec3(0.94, 0.99, 1.06), vec3(1.07, 1.02, 0.90),
                smoothstep(0.30, 0.70, field.w + 0.35 * field.x));
            turf *= (1.0 + turfVariation * turfDist) * mix(vec3(1.0), turfTint, 0.60 * turfDist);
            color = mix(color,turf,.77*(1.0-slope)*surfaceMix);
        }
        if (uSurfaceDomain.z > 0.0 && n.y > 0.60) {
            vec2 covUv = (vWorld.xz - uSurfaceDomain.xy) * uSurfaceDomain.z;
            if (all(greaterThan(covUv, vec2(0.0))) && all(lessThan(covUv, vec2(1.0)))) {
                float cover = (textureLod(uCover, covUv, 0.0).r * 255.0 - 128.0) / 127.0;
                float canopy = max(0.0, -cover);
                color *= 1.0 - vec3(0.55, 0.44, 0.31) * canopy;
                if (cover > 0.0) {
                    float roughEdge = 0.32 * (noise(vWorld.xz * 1.86) - 0.5) * (1.0-smoothstep(26.,86.,dist));
                    float compacted = smoothstep(0.09, 0.83, cover + roughEdge);
                    color = mix(color,vec3(0.196,0.146,0.091)*(0.74+0.43*field.w+roughEdge),compacted*.89);
                }
            }
        }
    } else if (matId == 2) {
        // Follow the authored road UVs for wear, drainage and lane markings.
        float du = clamp(fwidth(vUv.x), 0.0025, 0.06);
        float dv = clamp(fwidth(vUv.y), 0.02, 0.35);
        float isEarth = smoothstep(0.02, 0.10, baseColor.r - baseColor.b);
        // Preserve slow wear and drainage variation on paved roads. Dirt
        // tracks retain their larger patches. The mean dry colour is unchanged.
        float variation = mix(.18, 1., isEarth);
        float cloud = .5 + (asphalt - .5) * variation;
        float trackN = .5 + (noise(vWorld.xz * 1.4) - .5) * variation;
        color *= mix(0.8025, 0.9425, isEarth) + 0.090 * cloud + 0.035 * trackN;
        if (daylight > .001) {
            float roadMask = (1.0 - isEarth) * (1.0 - smoothstep(0.51, 0.72, baseColor.r));
            vec3 pavement = toLinear(baseColor) * vec3(0.707,0.662,0.676);
            color = mix(color,pavement,roadMask*daylight);
            color *= mix(vec3(1.0), vec3(0.68, 0.69, 0.77), isEarth * daylight);
        }
        color *= 1.0 + .052*(cloud-.5) + .044*(trackN-.5);
        bool markedPaved = vUv.y > 1.0001;
        bool hasRoadUv = markedPaved || vUv.y < -0.5;
        float absU = abs(vUv.x);
        float trackOffset = (absU - 0.42) / 0.18;
        float trackBand = exp(-trackOffset * trackOffset);
        if (hasRoadUv) {
            float roadEdge = smoothstep(0.89, 1.01, absU + 0.045 * (trackN - 0.5));
            float wheelPath = trackBand * (0.58 + 0.72 * cloud);
            color *= 1.0 - wheelPath * mix(0.105, 0.235, isEarth);
            float dryPaved = (1.0 - isEarth) * (1.0 - wetness);
            if (dryPaved > 0.001) {
                float dryFade = 1.0 - smoothstep(0.035, 0.12, roadFootprint);
                float broadFade = 1.0 - smoothstep(0.06, 0.24, roadFootprint);
                float wearBreak = (cloud - 0.5) * 0.048 + (trackN - 0.5) * 0.036 * dryFade;
                float wearLift = (wheelPath * 0.024 - trackBand * wearBreak) * broadFade;
                float crown = (1.0 - smoothstep(0.0, 0.25, absU)) * (0.055 + 0.024 * (cloud - 0.5)) * broadFade;
                float verge = smoothstep(0.62, 0.88, absU + 0.035 * (trackN - 0.5) * dryFade) * (1.0 - roadEdge) * broadFade;
                float vergeDust = verge * (0.058 + 0.022 * (trackN - 0.5) * dryFade);
                vec3 dryTint = mix(vec3(1.0), vec3(0.980, 0.994, 1.018), trackBand * 0.75 * broadFade);
                dryTint *= mix(vec3(1.0), vec3(1.032, 1.012, 0.962), verge * 0.80);
                color *= (1.0 + (wearLift + crown + vergeDust) * dryPaved) * mix(vec3(1.0), dryTint, dryPaved);
            }
            vec3 shoulder = mix(vec3(0.212, 0.17, 0.115), color * 1.18, isEarth);
            color = mix(color, shoulder, roadEdge * 0.57);
            if (markedPaved) {
                float seam = abs(fract(vUv.y / 1.35) - 0.5);
                float joint = (1.0 - smoothstep(0.012, 0.012 + dv, seam)) * (1.0 - smoothstep(0.035, 0.12, roadFootprint));
                color *= 1.0 + smoothstep(0.93, 0.98, absU) * (0.23 - joint * 0.57);
            }
        }
        if (wetness > 0.01) {
            float shoulder = hasRoadUv ? smoothstep(0.60, 0.95, absU) : 0.0;
            float wetTrack = hasRoadUv ? (0.30 + 0.38 * trackBand + 0.24 * shoulder) : 0.53;
            float dampVar = .93 + .08*cloud;
            color *= mix(1.0, mix(0.46, 0.72, isEarth) * dampVar, wetness);
            rough = mix(0.74, mix(0.24, 0.62, isEarth), wetness * (0.35 + 0.65 * wetTrack));
            f0 = mix(0.025, 0.048, (1.0 - isEarth) * wetness);
            allowSpec = isEarth < 0.5;
            float NdotV = max(dot(n, viewDir), 0.0);
            float fres = 0.03 + 0.34 * pow(1.0 - NdotV, 3.8);
            vec3 wetSky = mix(uFillLow.rgb * 1.2, uFillHigh.rgb * 1.38, smoothstep(0.15, 0.85, 1.0 - NdotV));
            vec3 ray = reflect(-viewDir, n);
            vec3 horizon = wetSky * vec3(1.43, 1.57, 1.78);
            color *= mix(1.0, mix(0.72 - 0.26 * wetTrack, 0.85 - 0.09 * wetTrack, isEarth), wetness);
            if (uSunScatter.w > 0.5) {
                vec4 clip = uVp * vec4(ray, 0.0);
                vec2 st = vec2(clip.x / max(0.001, clip.w) * 0.5 + 0.5, 0.5 - clip.y / max(0.001, clip.w) * 0.5);
                vec2 edge = min(st, 1.0 - st);
                if (min(edge.x, edge.y) > 0.0) {
                    vec2 smear = vec2(0.0, 0.009 + 0.012 * (1.0 - wetTrack));
                    vec3 env = textureLod(uWetScene, st, 0.0).rgb * 0.5
                             + 0.25 * (textureLod(uWetScene, st - smear, 0.0).rgb
                                     + textureLod(uWetScene, st + smear, 0.0).rgb);
                    float mask = smoothstep(0.0, 0.10, min(edge.x, edge.y));
                    horizon = mix(horizon, env * 1.46, mask * 0.82);
                }
                fres += 0.09 * wetTrack * (1.0 - NdotV);
                fres *= 1.0 - 0.35 * smoothstep(0.24, 0.60, NdotV);
            } else {
                float width = 1.86 - 0.84 * wetTrack;
                for (int i = 3; i >= 0; --i) {
                    float travel = 3.5 + float(i * i) * 3.6;
                    vec4 hit = localSky(vWorld + ray * travel, width + 0.27 * float(i));
                    vec3 tint = hit.rgb * hit.rgb * (uFillHigh.rgb + 0.18 * uSunColor.rgb);
                    horizon = mix(horizon, tint, hit.a * 0.84);
                }
            }
            float nearFilm = 1.0 - smoothstep(14.0, 52.0, dist);
            wetSky = mix(wetSky, horizon, 0.40 + 0.50 * nearFilm);
            fres *= 0.56 + 0.40 * nearFilm;
            float rut = 0.0;
            if (hasRoadUv && isEarth > 0.0) {
                float level = 0.52 + 0.29 * sin(dot(vWorld.xz, vec2(0.47, 0.62)))
                            + 0.24 * sin(dot(vWorld.xz, vec2(0.73, -0.37)) + vUv.x * 2.6);
                float pooled = smoothstep(0.19, 0.78, level);
                float margin = abs(absU - 0.42 + 0.035 * (level - 0.5));
                rut = pooled * (1.0 - smoothstep(0.015, 0.115 + 0.113 * pooled, margin));
            }
            float clayFilm = (0.054 + 0.066 * wetTrack + 0.113 * rut) * (0.42 + 0.58 * nearFilm);
            specLight += mix(uFillHigh.rgb, wetSky, 0.45) * isEarth * clayFilm * wetness * (1.0 - NdotV);
            specLight += wetSky * fres * (0.35 + 0.65 * wetTrack) * (1.0 - isEarth) * wetness;
        }
        if (markedPaved && isEarth < 0.5) {
            float edgeDist = abs(absU - 0.875);
            float edgeMask = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, edgeDist);
            float centerW = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, absU);
            float dashP = fract(vUv.y / 5.6);
            float dashLen = smoothstep(0.0, 0.02 + dv * 0.25, dashP) * (1.0 - smoothstep(0.39, 0.41 + dv * 0.25, dashP));
            float dashDistFade = 1.0 - smoothstep(48.0, 96.0, dist);
            float centerMask = centerW * dashLen * dashDistFade;
            const float wear = 0.93;
            float dampStripe = mix(1.0, 0.72, wetness);
            color = mix(color, vec3(0.74, 0.78, 0.75) * wear * dampStripe, edgeMask * 0.88);
            color = mix(color, vec3(0.76, 0.72, 0.58) * wear * dampStripe, centerMask * 0.90);
        }
    } else if (matId == 10) {
        // Exact FORZERO-6 tiled pavement shader (shaders.js:642-653)
        vec2 tiles = vec2(vWorld.x * 2.22 + floor(vWorld.z * 3.32) * 0.5, vWorld.z * 3.32);
        vec2 grout = min(fract(tiles), 1.0 - fract(tiles));
        vec2 tileFootprint = fwidth(vWorld.xz) * vec2(2.22, 3.32);
        float aa = max(tileFootprint.x, tileFootprint.y);
        float joints = 1.0 - smoothstep(0.008, 0.04 + aa * 0.45, min(grout.x, grout.y));
        float tileSeed = hash(floor(tiles));
        float tileTemp = fract(tileSeed * 7.31) - 0.5;
        float jointFade = 1.0 - smoothstep(0.13, 0.68, aa);
        float varFade = 1.0 - smoothstep(0.08, 0.34, aa);
        float varAmp = mix(0.09, 0.115, surfaceMix) * mix(1.0, 0.72, wetness);
        float variation = varAmp * (tileSeed - 0.5) * varFade;
        vec3 tileTint = vec3(1.0) + vec3(0.055, 0.010, -0.060) * (tileTemp * surfaceMix * varFade * mix(1.0, 0.65, wetness));
        color *= (1.02 + variation - 0.23 * joints * jointFade) * tileTint;
        if (wetness > 0.01) color *= mix(1.0, 0.68, wetness);
#ifdef LABEL_PASS
    } else if (matId == 11) {
        vec4 texel = texture(uLabels, vec3(vUv, vLabel.w));
        if (vLabel.x < 0.0) {
            if (texel.a < 0.24) discard;
            color = toLinear(texel.rgb);
        } else {
            color = toLinear(mix(vLabel.xyz, vColor, texel.r));
        }
#endif
    } else if (matId == 6) {
        rough = clamp(uMatProps.x, 0.06, 0.98);
        metallic = clamp(uMatProps.y, 0.0, 1.0);
        f0 = mix(0.04, 0.85, metallic);
        allowSpec = true;
    } else
#endif
    if (!isFoliageMat) {
        rough = isFrontage ? 0.48 : 0.44;
        f0 = isFrontage ? 0.05 : 0.04;
        allowSpec = true;
    }

#ifndef OPAQUE_PASS
    if (roadCar) {
        rough = abs(vUv.y-3.0) < .1 ? 0.88 : abs(vUv.y-2.0) < .1 ? 0.16 : 0.34;
        if (vUv.y > 1.5 && vUv.y < 2.5) f0 = 0.095;
    }
#endif
    // Rain desaturation on non-road surfaces (FORZERO-6 shaders.js:672-676)
    if (wetness > 0.01 && matId != 2) {
        float lumC = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = mix(color, vec3(lumC), wetness * 0.12) * mix(1.0, 0.82, wetness);
    }

    float sky = n.y * 0.5 + 0.5;
    vec3 fill = mix(uFillLow.rgb, uFillHigh.rgb, sky);
    vec4 shelter = localSky(vWorld + n * 0.33, 1.55);
    vec4 irradiance = indirectAt(vWorld + n * 0.4);
    float canopyShade = shelter.a * (isFoliageMat ? 0.26 : 0.78);
    // The filtered canopy already stores the colour of the highest surface.
    // Transmit a little warm daylight through green cover. The same continuous
    // term reaches tyres, rider and pavement without a second shadow lookup.
    float leafCover = smoothstep(0.015, 0.115, shelter.g - max(shelter.r, shelter.b));
    float through = daylight * (1.0 - wetness) * leafCover * shelter.a;
    canopyShade *= 1.0 - 0.19 * through;
    float occ = max(canopyShade, irradiance.a);
    fill *= mix(vec3(1.035), vec3(0.24, 0.34, 0.51), occ);
    fill += irradiance.rgb * (1.24 - 0.64 * max(n.y, 0.0));
#ifdef EXTRA_LIGHTING
    vec4 localIndirect = vIndirect;
    float w = vVolumeWeight;
    if (w > 0.0 && w < 1.0) {
        // Reconstruct the perspective-interpolated probe offset. The mirror
        // uses the same volume as the main view but reflects the eye height.
        vec3 offset = 1.45 * vNormal - viewVec;
        if (isMirror) offset.y += 2.0 * (uEye.y - uFillHigh.w);
        vec3 edge = uScreenSize.zwz - abs(offset) * 0.25;
        float target = smoothstep(0.6, 3.0, min(min(edge.x, edge.z), edge.y));
        // Move w toward target by C(w)=1-(1-w)^3*(1+3w). Evaluate C(w)/w
        // as a polynomial, so tiny coverage never needs a reciprocal.
        float confidenceOverWeight = w * (6.0 + w * (3.0 * w - 8.0));
        // Shelter is a separate geometric estimate. Keep its original weight.
        localIndirect.rgb *= 1.0 + max(target - w, 0.0) * confidenceOverWeight;
    }
#else
#define localIndirect vIndirect
#endif
    fill *= 1.0 - 0.32 * max(0.0, vIndirect.a - occ);
    fill += max(vec3(0.0), localIndirect.rgb - 0.58 * irradiance.rgb) * (0.90 - 0.26 * n.y);
#ifdef EXTRA_LIGHTING
    if ((matId==1 || matId==2 || matId==10) && uLightMeta.z>0.) {
        float occlusion=0.;
        for (int i=0;i<int(uLightMeta.z);++i) {
            vec3 p=(vWorld-uBlockers[i].xyz)/uBlockers[i].w;
            occlusion=max(occlusion,max(0.,1.-dot(p.xz,p.xz)*.35-abs(p.y)*1.6));
        }
        fill*=1.-.19*occlusion*occlusion*(1.-smoothstep(14.,20.,dist));
    }
#endif
    fill += vec3(0.095, 0.102, 0.058) * uSunColor.rgb * through * (1.0 - shadow) * sky;
    shadow *= 1.0 - occ * (0.18 + 0.30 * wetness);
    if ((matId == 0 && !isFrontage) || matId == 5) {
        float gloss = smoothstep(0.02, 0.68, max(color.r, max(color.g, color.b)));
        rough = mix(0.53, 0.29, gloss);
        f0 = mix(0.034, 0.073, gloss);
        specLight += uFillHigh.rgb * pow(1.0 - abs(dot(n, viewDir)), 3.0) * 0.125 * gloss;
    }

#ifdef EXTRA_LIGHTING
    vec4 response=isFoliageMat ? uLeaves : uSurface;
    if (response.w>0.) {
        color*=response.z;
        rough=mix(rough,response.x,.8);
        f0=mix(f0,response.y,.8);
        allowSpec=true;
        float grazing=1.-clamp(abs(dot(viewDir,n)),0.,1.);
        specLight+=uFillHigh.rgb*(response.w*grazing*grazing*(.035+.12*wetness));
    }
#endif
    vec3 light = fill + (uSunColor.rgb * wrapSun * shadow) + streetLightAt(vWorld, n);

#ifndef MIRROR_PASS
    // Use the street lamps for wet highlights. Bicycle lamps stay on the vehicle.
    bool roadGlint = matId == 2 && wetness > .1;
    float film = 0.;
#ifdef EXTRA_LIGHTING
    float sheen = 1.;
    if (uSurface.w > 0. && (matId == 2 || matId == 10)) {
        film = smoothstep(.1, .86, wetness) * headlight;
        sheen = smoothstep(.10, .40, wetness);
        roadGlint = roadGlint || (film > .001 && n.y > .6);
    }
#endif
    if (roadGlint) {
        vec3 reflected = reflect(-viewDir, n);
        int sCount = int(uLightMeta.x + 0.5);
        for (int i = 0; i < sCount; ++i) {
            vec3 delta = uLightSite[i].xyz - vWorld;
            float d2 = dot(delta, delta);
            vec3 toward = delta * inversesqrt(max(0.01, d2));
            vec3 err = reflected - toward;
            float line = dot(err.xz, err.xz) * 720.0 + err.y * err.y * 32.0;
            float strength = .38;
#ifdef EXTRA_LIGHTING
            // Let a rough film stretch light along the viewing direction.
            // Broad, filtered lobes avoid introducing random asphalt detail.
            float lateral = reflected.x * toward.z - reflected.z * toward.x;
            float streak = 22. * dot(err, err) + 315. * lateral * lateral;
            bool paving = matId == 10;
            line = mix(line, streak, paving ? 1. : film);
            strength = paving ? .13 * film : sheen * mix(.38, .48, film);
#endif
            specLight += uLightRgb[i].rgb * (strength * exp2(-line) / (1.0 + 0.022 * d2));
        }
    }

#endif
    if (isFoliageMat) {
        float leafSun = dot(n, sunDir);
        float sss = pow(clamp(dot(viewDir, -sunDir), 0.0, 1.0), 3.0) * (0.20 + 0.80 * shadow) * (1.0 - 0.45 * occ);
        float leafEdge = 1.0 - abs(dot(n, viewDir));
        float rimMask = leafEdge * leafEdge * (1.0 - 0.55 * occ);
        light += uSunColor.rgb * vec3(1.16, 1.04, 0.52) * sss * (0.08 + 0.30 * leafEdge);
        light += uFillHigh.rgb * rimMask * 0.11;
        // The thin lower rim receives transmitted light from the upper tier.
        light += vec3(0.23, 0.245, 0.102) * uSunColor.rgb * daylight
                 * (1.0 - wetness) * (1.0 - sky) * (0.35 + 0.65 * leafEdge);
        float crown = max(n.y, 0.0);
        float sunFacet = max(leafSun * 0.78 + 0.22, 0.0);
        float rimSun = sunFacet * leafEdge * (1.0 - 0.50 * occ);
        light += vec3(0.95, 0.82, 0.40) * uSunColor.rgb * (0.09 * crown * sunFacet + 0.16 * rimSun * rimSun) * shadow;
        light *= mix(vec3(0.76, 0.88, 1.02), vec3(1.04, 0.99, 0.90), crown * (0.45 + 0.55 * shadow));
    }

    // Elliptical bicycle/motorcycle + tyre contact occlusion (FORZERO-6 shaders.js:729-751)
    if ((matId == 1 || matId == 2 || matId == 10) && uRiderPos.w > 0.0) {
        vec2 rel = vWorld.xz - uRiderPos.xz;
        float dy = abs(vWorld.y - uRiderPos.y);
        if (dot(rel, rel) < 4.5 && dy < 1.0) {
            vec2 fwd = normalize(length(uRiderFwd.xz) > 1e-4 ? uRiderFwd.xz : vec2(1.0, 0.0));
            vec2 right = vec2(-fwd.y, fwd.x);
            float ax = dot(rel, fwd);
            float az = dot(rel, right);
            float bikeOcc = exp(-(ax * ax) / (0.68 * 0.68) - (az * az) / (0.28 * 0.28));
            float tireOcc = exp(-(ax * ax) / (0.54 * 0.54) - (az * az) / (0.11 * 0.11));
            float axle = abs(ax) - 0.54;
            tireOcc = max(tireOcc, exp(-axle * axle * 21.0 - az * az * 74.0));
#ifdef EXTRA_LIGHTING
            if (uLeaves.w>0.) {
                tireOcc=max(tyreShade(uFrontContact,fwd),tyreShade(uRearContact,fwd));
                bikeOcc*=uRiderPos.w;
            }
#endif
            float contact = clamp(bikeOcc * 0.45 + tireOcc * 0.55, 0.0, 1.0) * (1.0 - smoothstep(0.35, 0.95, dy));
            float contactStrength = mix(mix(0.40, 0.78, wetness),0.70,daylight);
            light *= 1.0 - clamp(contact * contactStrength, 0.0, 0.72);
            specLight *= 1.0 - clamp(contact * 0.88, 0.0, 0.88);
        }
    }

    // Headlight cone (FORZERO-6 shaders.js:753-762)
    if (headlight > 0.01) {
        vec3 toFrag = vWorld - uHeadPos.xyz;
        float hDist = length(toFrag);
        if (hDist < 32.0) {
            vec3 dir = toFrag / max(hDist, 0.001);
            float cone = smoothstep(0.76, 0.96, dot(dir, normalize(uRiderFwd.xyz)));
            float atten = 1.0 / (1.0 + 0.015 * hDist * hDist);
            light += vec3(1.55, 1.38, 1.05) * (cone * atten * headlight);
        }
    }

    float specAmt = allowSpec ? ggxSpec(n, viewDir, sunDir, rough, f0) * shadow : 0.0;
    vec3 diffColor = color * (1.0 - metallic * 0.82);
    vec3 specTint = (matId == 6) ? mix(vec3(1.0), color, metallic) : vec3(1.0);
    if (matId == 6 && metallic > 0.05) {
        vec3 refl = reflect(-viewDir, n);
        vec3 envCol = mix(uFillLow.rgb, uFillHigh.rgb, clamp(refl.y * 0.5 + 0.5, 0.0, 1.0)) * 2.2;
        float fres = mix(0.25, 1.0, pow(1.0 - max(dot(n, viewDir), 0.0), 3.0));
        specLight += envCol * color * metallic * (1.0 - rough) * fres;
    }

    float rim = (!isFoliageMat && (matId == 0 || matId == 5)) ? pow(1.0 - max(dot(n, viewDir), 0.0), 3.8) * 0.11 : 0.0;
    if (isFoliageMat) {
        float topLit = smoothstep(-0.33, 0.9, n.y);
        light *= mix(vec3(0.58, 0.74, 0.88), vec3(1.14, 1.12, 0.90), topLit);
        light += uFillHigh.rgb * vec3(0.20, 0.27, 0.08) * smoothstep(0.1, 1.0, n.y) * (1.0 - 0.55 * occ) * (0.45 + 0.55 * shadow);
    }

    vec3 shaded = diffColor * light + uSunColor.rgb * specTint * specAmt + specLight + uFillHigh.rgb * rim;

    if (isFrontage) {
        shaded += max(baseColor.r - 1.0, 0.0) * vec3(1.93, 0.82, 0.20);
    }
    if (matId == 1 || isFoliageMat) {
        shaded *= mix(vec3(1.0), vec3(0.52, 0.69, 0.94), wetness);
    }
    if (cleanSurface && isFoliageMat && vColor.g > vColor.r * 0.92) {
        float planeLight = smoothstep(-0.48, 0.70, n.y * 0.52 + dot(sunDir, n) * 0.48);
        vec3 tint=mix(vec3(0.62, 0.86, 1.24), vec3(0.76, 0.95, 0.78), planeLight);
        shaded *= mix(vec3(1.),tint,surfaceMix);
        shaded += vec3(0.006, 0.013, 0.024) * (1.0 - planeLight) * (1.0 - 0.75 * occ) * surfaceMix;
    }
    // Keep the soft sky rim without adding mottled noise to the canopy.
    if (!isMirror && surfaceMix < .999 && isFoliageMat) {
        float edge=1.-abs(dot(n,viewDir));
        shaded+=vec3(.67,.83,.59)*uFillHigh.rgb*.12*edge*edge*(1.-surfaceMix);
    }

    // Untextured lamp glass uses a constant UV tag on each solid face.
    // Keep it inside the fog and reflection paths. The lighthouse lens
    // has a slow sweep and never goes black between passes.
    if (matId == 0 && abs(vUv.x + 24.0) < .001 && vUv.y > 0.0 && vUv.y <= 5.01) {
        float night = 1.0 - smoothstep(.08,.66,daylight);
        float power = vUv.y;
        if (power > 4.5) {
            float sweep = smoothstep(.67,1.0,cos(timeSec * .89));
            power = 1.35 + 4.2 * sweep;
        }
        shaded += night * power * mix(vec3(.76,.385,.11),color,.66);
    }

#ifndef OPAQUE_PASS
    // Lens emission only. Signals keep their authored meshes and colours.
    if (uParams.w == 13.0 && vUv.y >= 3.9 && vUv.y <= 5.1) {
        float running = 1.0 - smoothstep(.13,.85,daylight);
        if (vUv.y < 4.5) shaded += vec3(1.40,1.20,.84)*running;
        else shaded += vec3(1.0,.032,.010)*(.40*running + 1.50*uPaintTint.y);
    }
    // QSS 2 marks in the moving rider's untextured UV channel.
    if (matId == 5 && vUv.x < -16.5 && vUv.y > 0.0 && vUv.y <= 1.001) {
        if (abs(vUv.x + 17.0) < 0.01) shaded += toLinear(vColor) * (0.58 * min(1.0, vUv.y));
        if (abs(vUv.x + 18.0) < 0.01 && ign(gl_FragCoord.xy) < 0.32) discard;
        if (abs(vUv.x + 19.0) < 0.01) shaded += vec3(0.38) * pow(max(0.0, dot(n, normalize(viewDir + sunDir))), 22.0);
    }
#endif
    outColor = vec4(applyFog(shaded, viewDir, sunDir), 1.0);
}
