#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/map_vertex.h"
#include "../src/render/tyre_contact.h"
#include "../src/render/crown_bend.h"

layout(location = 0) in vec3 aPos;
#ifdef MAP_TABLE
layout(location = 1) in uint aEntry;
layout(set = 0, binding = 1, std430) readonly buffer MapAttributes { vec2 attributes[]; };
#else
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;
#endif
#ifdef PROP_INSTANCES
layout(location = 4) in vec4 aPropPos;  // xyz = world pos, w = scale
layout(location = 5) in vec4 aPropMeta; // x = yaw, y = phase, z = tint, w = kind
#elif defined(LABEL_PASS)
layout(location = 4) in vec4 aLabel;    // xyz = paper RGB (-1 if RGBA), w = layer
#endif

layout(set = 0, binding = 0) uniform sampler2D uVolume;

layout(set = 1, binding = 0) uniform VertUBO {
    mat4 uVp;
    mat4 uModel;
    mat4 uFarLightVp;
    mat4 uNearLightVp;
    vec4 uVertParams; // x = timeSec, y = foliage (1), gates (-1) or default (0), z/w = prop fade
    vec4 uGrid;       // xyz = radiance grid origin, w = enabled (1 or 0)
    vec4 uEye;
    vec4 uWind;       // xy = wind, zw = optional horizontal/vertical light reach in cells
    vec4 uTyre;
};

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vColor;
layout(location = 3) out vec2 vUv;
layout(location = 4) out vec4 vFarShadow;
layout(location = 5) out vec4 vNearShadow;
layout(location = 6) out vec4 vIndirect;
layout(location = 7) flat out float vWallSeed;
layout(location = 8) flat out vec2 vPropInfo; // x = coverage, y = isPropFoliage
#ifdef LABEL_PASS
layout(location = 9) flat out vec4 vLabel;
#endif
layout(location = 10) out float vVolumeWeight;

vec4 volumeLight(vec3 p, out float sampleWeight) {
    sampleWeight = 0.0;
    if (uGrid.w <= 0.0001) return vec4(0.0);
    vec3 q = (p - uGrid.xyz) / 4.0;
    vec3 d = min(q, vec3(64.0, 16.0, 64.0) - q);
    // Keep interpolation in the atlas, but fade by the continuous camera
    // position so moving the grid cannot switch an entire facade on at once.
    if (uWind.z > 0.0) d = min(d, uWind.zwz - abs(p - uEye.xyz) / 4.0);
    float fade = smoothstep(0.6, 3.0, min(min(d.x, d.z), d.y)) * uGrid.w;
    if (fade <= 0.0) return vec4(0.0);
    // The optional path interpolates coverage alongside premultiplied RGBA.
    if (uWind.z > 0.0) sampleWeight = fade;
    float y = clamp(floor(q.y - 0.5), 0.0, 14.0);
    vec2 a = vec2(mod(y, 4.0), floor(y / 4.0));
    vec2 b = vec2(mod(y + 1.0, 4.0), floor((y + 1.0) / 4.0));
    vec4 lo = textureLod(uVolume, (a + q.xz / 64.0) / 4.0, 0.0);
    vec4 hi = textureLod(uVolume, (b + q.xz / 64.0) / 4.0, 0.0);
    vec4 e = mix(lo, hi, clamp(fract(q.y - 0.5), 0.0, 1.0));
    return vec4(2.0 * e.rgb * e.rgb, e.a) * fade;
}

void main() {
#ifdef MAP_TABLE
    uint offset = (aEntry / FZ_MAP_UVS)*3u;
    vec2 middle = attributes[offset+1u];
    vec3 aNorm = vec3(attributes[offset],middle.x);
    vec3 aCol = vec3(middle.y,attributes[offset+2u]);
    vec2 aUv = attributes[aEntry % FZ_MAP_UVS];
#endif
    vUv = aUv;
#ifdef PROP_INSTANCES
    float c = cos(aPropMeta.x);
    float s = sin(aPropMeta.x);
    vec3 localPos = aPos * aPropPos.w;
    float kind = aPropMeta.w;
    vec2 bend = vec2(0.0);
    if (kind == 1.0) {
        float gust = sin(uVertParams.x * 2.1 + aPropMeta.y + aPropPos.x * 0.31)
                   + 0.4 * cos(uVertParams.x * 3.6 + aPropMeta.y * 1.7);
        float hWeight = clamp(aPos.y * 1.4, 0.0, 1.0);
        bend = uWind.xy * (0.008 + gust * 0.003) * hWeight * aPropPos.w;
        localPos.x += gust * 0.030 * hWeight * aPropPos.w;
        localPos.z += gust * 0.018 * hWeight * aPropPos.w;
    }
    vec3 rotatedPos = vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
    vec4 world = vec4(aPropPos.xyz + rotatedPos, 1.0);
    world.xz += bend + crownBend(aPos, aPropPos.w, aPropMeta, uWind.xy);
    vec3 worldNorm = normalize(vec3(aNorm.x * c - aNorm.z * s, aNorm.y, aNorm.x * s + aNorm.z * c));
    float dProp = length(aPropPos.xz - uEye.xz);
    float coverage = 1.0;
    if (kind <= 1.0) coverage = 1.0 - smoothstep(uVertParams.z, uVertParams.w, dProp);
    if (kind == 2.0) coverage = 1.0 - smoothstep(324.0, 434.0, dProp);
    if (kind == 3.0 || kind == 4.0) {
        float tFade = smoothstep(324.0, 412.0, dProp);
        coverage = (kind == 3.0) ? (1.0 - tFade) : -tFade;
    }
    vColor = aCol * aPropMeta.z;
    vPropInfo = vec2(coverage, (kind == 1.0 || ((kind == 3.0 || kind == 4.0) && aCol.g > aCol.r)) ? 1.0 : 0.0);
    vWallSeed = 255.0;
#else
    vec3 pos = aPos;
#if !defined(MAP_TABLE) && !defined(LABEL_PASS)
    pos = tyreContact(pos, uTyre);
#endif
    if (uVertParams.y > 0.5) {
        float sway = sin(uVertParams.x * 1.85 + pos.x * 0.42 + pos.z * 0.37)
                   + 0.45 * cos(uVertParams.x * 3.05 + pos.x * 1.15 - pos.z * 0.85);
        pos.xz += uWind.xy * (0.009 + 0.004 * sway);
        pos += vec3(0.028, 0.006, 0.018) * sway;
    }
#ifndef LABEL_PASS
    // Authored floating meshes. The integer part selects a phase, the
    // fractional part weights the bob. Zero keeps glints at the waterline.
    if (aUv.x == -25.0 && aUv.y >= 0.0 && aUv.y < 5.0 && uVertParams.y == 0.0) {
        float t = uVertParams.x, phase = floor(aUv.y) * 2.4;
        float weight = fract(aUv.y);
        float bend = smoothstep(0.25, 0.719, weight);
        pos.xz += vec2(0.098 * sin(t * 0.57 + phase), 0.077 * cos(t * 0.46 - phase));
        pos.y += min(1.0, weight * 4.0) * 0.016 * sin(t * 2.1 + phase);
        pos.xz += bend * vec2(0.035 * sin(t * 1.36 + phase), 0.022 * cos(t * 1.7 + phase));
        vUv = vec2(0.0);
    }
#endif
    vec4 world = uModel * vec4(pos, 1.0);
    vec3 worldNorm = normalize(mat3(uModel) * aNorm);
#if !defined(MAP_TABLE) && !defined(LABEL_PASS)
    // Arrows share a draw with gates (U <= -2) and paint (zero UV). Tip distant marks towards
    // the camera, especially side-on turn exits that shrink below a pixel.
    if (uVertParams.y < -0.5 && aUv.x > -1.5 && dot(aUv, aUv) > 0.0) {
        vec2 delta = world.xz - aUv - uEye.xz;
        float d = length(delta);
        vec2 view = delta / max(1.0, d);
        float side = 1.0 - abs(dot(aNorm.xz, view));
        float tilt = mix(0.27, 0.54, side) * smoothstep(18.0, 54.0, d);
        world.y += tilt * (1.10 + dot(aUv, view));
        vUv = vec2(smoothstep(86.0, 112.0, max(d, aNorm.y)), 0.0);
        worldNorm = vec3(0.0, 1.0, 0.0);
    }
#endif
    vColor = aCol;
    vPropInfo = vec2(1.0, 0.0);
    vWallSeed = (aUv.y <= -32.0)
        ? mod(floor((aPos.x * aNorm.x + aPos.z * aNorm.z) * 0.73 + 0.379), 256.0)
        : 255.0;
#endif
#ifdef LABEL_PASS
    vLabel = aLabel;
#endif
    vWorld = world.xyz;
    vNormal = worldNorm;
    vIndirect = volumeLight(world.xyz + worldNorm * 1.45, vVolumeWeight);
    vFarShadow = uFarLightVp * vec4(world.xyz + worldNorm * 0.16, 1.0);
    vNearShadow = uNearLightVp * vec4(world.xyz + worldNorm * 0.065, 1.0);
    gl_Position = uVp * world;
}
