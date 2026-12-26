#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/scene_depth.h"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uDepth;

layout(set = 3, binding = 0) uniform SsaoUBO {
    vec4 uClipTan;  // x = nearZ, y = farZ, z = tanHalfFovX, w = tanHalfFovY
    vec4 uStepInfo; // x = invDepthW, y = invDepthH, z = depth pixels per AO texel, w = 0
};

float linearize(float d) {
    float n = uClipTan.x;
    float f = uClipTan.y;
    return sceneDistance(d, n, f);
}

float ign(vec2 xy) {
    return fract(52.9829189 * fract(dot(xy, vec2(0.06711056, 0.00583715))));
}

vec3 viewPosAt(vec2 uv, float z) {
    // SDL_GPU Y-down texture UV -> Y-up right-handed view space
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    return vec3(ndc.x * uClipTan.z * z, ndc.y * uClipTan.w * z, -z);
}

// Golden-angle hemisphere samples pre-scaled to the 1.15 m kernel.
// Each point uses r=sqrt((i+.5)/8), height=.94-.52*r, step=.25+.75*r*r.
const vec3 kernel[8] = vec3[8](
    vec3( 0.10068572,  0.00000000, 0.32622172),
    vec3(-0.17161854,  0.15721665, 0.38422322),
    vec3( 0.03177345, -0.36204237, 0.42213693),
    vec3( 0.30050363,  0.39195369, 0.44506975),
    vec3(-0.61354925, -0.10852815, 0.45692083),
    vec3( 0.63317757, -0.40277588, 0.46052467),
    vec3(-0.22736150,  0.84577404, 0.45790049),
    vec3(-0.46055769, -0.88677536, 0.45048595));

void main() {
    ivec2 depthSize = textureSize(uDepth, 0);
    ivec2 maxPx = depthSize - ivec2(1);
    ivec2 px = clamp(ivec2(gl_FragCoord.xy) * int(uStepInfo.z), ivec2(0), maxPx);
    vec2 invSize = uStepInfo.xy;
    vec2 uvC = (vec2(px) + 0.5) * invSize;

    float dC = texelFetch(uDepth, px, 0).r;
    if (dC <= 0.0001) {
        outColor = vec4(1.0);
        return;
    }
    float zC = linearize(dC);
    if (zC > 92.0) {
        outColor = vec4(1.0);
        return;
    }
    vec3 pC = viewPosAt(uvC, zC);

    float zL = linearize(texelFetch(uDepth, clamp(px + ivec2(-1,  0), ivec2(0), maxPx), 0).r);
    float zR = linearize(texelFetch(uDepth, clamp(px + ivec2( 1,  0), ivec2(0), maxPx), 0).r);
    // In Y-down UV, -1 in y is UP on screen, +1 in y is DOWN on screen
    float zU = linearize(texelFetch(uDepth, clamp(px + ivec2( 0, -1), ivec2(0), maxPx), 0).r);
    float zD = linearize(texelFetch(uDepth, clamp(px + ivec2( 0,  1), ivec2(0), maxPx), 0).r);

    vec3 dX = abs(zR - zC) < abs(zC - zL)
        ? viewPosAt(uvC + vec2(invSize.x, 0.0), zR) - pC
        : pC - viewPosAt(uvC - vec2(invSize.x, 0.0), zL);
    vec3 dY = abs(zU - zC) < abs(zC - zD)
        ? viewPosAt(uvC - vec2(0.0, invSize.y), zU) - pC
        : pC - viewPosAt(uvC + vec2(0.0, invSize.y), zD);
    vec3 n = normalize(cross(dX, dY));

    vec3 upVec = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(upVec, n));
    vec3 bitangent = cross(n, tangent);

    // Combine the two in-plane rotations from the original kernel.
    float angle = ign(gl_FragCoord.xy) * 12.5663706;
    float ca = cos(angle), sa = sin(angle);
    mat3 basis = mat3(tangent * ca + bitangent * sa, bitangent * ca - tangent * sa, n);
    float radius = 1.15;
    float bias = 0.065 + zC * 0.0045;
    float occ = 0.0;

    for (int i = 0; i < 8; ++i) {
        vec3 samplePos = pC + basis * kernel[i];
        vec2 sUv = vec2(
            samplePos.x / max(-samplePos.z * uClipTan.z, 1e-4) * 0.5 + 0.5,
            0.5 - samplePos.y / max(-samplePos.z * uClipTan.w, 1e-4) * 0.5);
        if (sUv.x <= 0.001 || sUv.x >= 0.999 || sUv.y <= 0.001 || sUv.y >= 0.999) continue;
        ivec2 sPx = clamp(ivec2(sUv * vec2(depthSize)), ivec2(0), maxPx);
        float sZ = linearize(texelFetch(uDepth, sPx, 0).r);
        float dz = (-sZ) - samplePos.z;
        float stepHeight = abs(zC - sZ);
        float curbMask = smoothstep(0.12, 0.34, stepHeight + max(0.0, dz));
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(stepHeight, 1e-4));
        if (dz >= bias) occ += rangeCheck * curbMask;
    }

    float ao = 1.0 - (occ / 8.0) * 0.82;
    float distFade = smoothstep(52.0, 92.0, zC);
    ao = mix(clamp(ao, 0.22, 1.0), 1.0, distFade);
    outColor = vec4(ao, ao, ao, 1.0);
}
