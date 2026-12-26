#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/scene_depth.h"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;
layout(set = 2, binding = 1) uniform sampler2D uAo;
layout(set = 2, binding = 2) uniform sampler2D uBloom;
layout(set = 2, binding = 3) uniform sampler2D uDepth;

layout(set = 3, binding = 0) uniform ToneUBO {
    vec4 uParams;   // x = exposure, y = bloomStrength, z = clipNear, w = clipFar
    vec4 uAoParams; // x = aoStrength, y = far focus weight
};

// Exact FORZERO-6 AgX tone mapping, restrained Dual Kawase Bloom, & far focus (post-process.js)
const mat3 agxMat = mat3(
    0.842479062253094,  0.0423282422610123, 0.0423756549057051,
    0.0784335999999992, 0.878468636469772,  0.0784336,
    0.0792237451477643, 0.0791661274605434, 0.879142973793104
);
const mat3 agxMatInv = mat3(
    1.19687900512017,  -0.0528968517574562, -0.0529716355144438,
   -0.0980208811401368, 1.15190312990417,   -0.0980434501171241,
   -0.0990297440797205,-0.0989611768448433,  1.15107367264116
);

vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4
         - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

float linearize(float d) {
    float n = uParams.z;
    float f = uParams.w;
    return sceneDistance(d, n, f);
}

vec3 focusFar(vec2 uv, vec3 center) {
    if (uAoParams.y <= .001) return center;
    ivec2 sz = textureSize(uSource, 0);
    ivec2 dsz = textureSize(uDepth, 0);
    ivec2 dpx = clamp(ivec2(uv * vec2(dsz)), ivec2(0), dsz - ivec2(1));
    float depth = texelFetch(uDepth, dpx, 0).r;
    if (depth <= 0.0) return center; // Sky has no optical depth.
    float z = linearize(depth);
    float amount = uAoParams.y * smoothstep(38.0, 148.0, z);
    if (amount < 0.01) return center;
    vec2 scale = vec2(1.0 / float(max(sz.x, 1)), 1.0 / float(max(sz.y, 1)));
    vec2 radius = scale * (1.45 * amount / 900.0) / scale.y;
    vec3 sum = center;
    float weight = 1.0;
    vec2 dir = vec2(1.0, 0.0);
    for (int i = 0; i < 8; ++i) {
        vec2 p = clamp(uv + radius * dir, vec2(0.0), vec2(1.0));
        ivec2 spx = clamp(ivec2(p * vec2(dsz)), ivec2(0), dsz - ivec2(1));
        float farWeight = smoothstep(23.0, 42.0, linearize(texelFetch(uDepth, spx, 0).r));
        sum += textureLod(uSource, p, 0.0).rgb * farWeight;
        weight += farWeight;
        dir = mat2(0.707107, 0.707107, -0.707107, 0.707107) * dir;
    }
    return sum / weight;
}

void main() {
    vec3 hdr = textureLod(uSource, vUv, 0.0).rgb;
    hdr = focusFar(vUv, hdr);
    float ao = uAoParams.x > 0.0 ? textureLod(uAo, vUv, 0.0).r : 1.0;
    float lumaHdr = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
    float aoMix = mix(1.0, ao, uAoParams.x * (1.0 - 0.35 * clamp(lumaHdr, 0.0, 1.0)));
    hdr = hdr * aoMix + texture(uBloom, vUv).rgb * uParams.y;
    hdr *= uParams.x;

    vec3 val = agxMat * max(hdr, vec3(1e-6));
    val = clamp(log2(val), -12.47393, 4.026069);
    val = (val + 12.47393) / 16.5;
    vec3 display = clamp(agxMatInv * agxContrast(val), 0.0, 1.0);
    float lumaVal = dot(display, vec3(0.2126, 0.7152, 0.0722));
    vec3 grade = (display - 0.48) * 0.38 + (display - lumaVal) * 0.24;
    vec3 finalRgb = clamp(display + display * (1.0 - display) * grade, 0.0, 1.0);

    // Pack perceptual luma in alpha for zero-recompute FXAA pass
    float fxaaLuma = dot(finalRgb, vec3(0.299, 0.587, 0.114));
    outColor = vec4(finalRgb, fxaaLuma);
}
