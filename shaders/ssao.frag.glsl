#version 450
#extension GL_EXT_control_flow_attributes : require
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

#include "../src/render/ssao_kernel.h"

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

    // The minimum projected offset over the kernel's lower envelope
    // occurs at one of its endpoints. Keep a millimetre of headroom.
    float bias = 0.065 + zC * 0.0045;
    float tilt = length(n.xy);
    float minOffset = min(heightA * n.z - radiusA * tilt, heightB * n.z - radiusB * tilt);
    if (n.z >= 0.0 && zC - minOffset < uClipTan.x + bias - 0.001) {
        outColor = vec4(1.0);
        return;
    }

    vec3 upVec = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(upVec, n));
    vec3 bitangent = cross(n, tangent);

    // Combine the two in-plane rotations from the original kernel.
    float angle = ign(gl_FragCoord.xy) * 12.5663706;
    float ca = cos(angle), sa = sin(angle);
    mat3 basis = mat3(tangent * ca + bitangent * sa, bitangent * ca - tangent * sa, n);
    float radius = 1.15;
    float occ = 0.0;

    // Fixed offsets let the shader issue independent depth reads together.
    // Redirect taps that cannot occlude to the already cached centre.
    // No depth is closer than nearZ. Leave headroom for depth reconstruction.
    float minTapZ = uClipTan.x * 0.99999 + bias;
    [[unroll]] for (int i = 0; i < 8; ++i) {
        vec3 samplePos = pC + basis * kernel[i];
        vec2 sUv = vec2(
            samplePos.x / max(-samplePos.z * uClipTan.z, 1e-4) * 0.5 + 0.5,
            0.5 - samplePos.y / max(-samplePos.z * uClipTan.w, 1e-4) * 0.5);
        bool inside = all(bvec4(greaterThan(sUv, vec2(0.001)), lessThan(sUv, vec2(0.999))));
        // Only UVs strictly inside the inset can select sPx below.
        ivec2 sPx = ivec2(sUv * vec2(depthSize));
        bool possible = all(bvec2(inside, -samplePos.z >= minTapZ));
        float sZ = linearize(texelFetch(uDepth, possible ? sPx : px, 0).r);
        float dz = (-sZ) - samplePos.z;
        float stepHeight = abs(zC - sZ);
        // A contributing tap has dz >= bias > 0.
        float curbMask = smoothstep(0.12, 0.34, stepHeight + dz);
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(stepHeight, 1e-4));
        occ += all(bvec2(inside, dz >= bias)) ? rangeCheck * curbMask : 0.0;
    }

    float ao = 1.0 - (occ / 8.0) * 0.82;
    float distFade = smoothstep(52.0, 92.0, zC);
    ao = mix(clamp(ao, 0.22, 1.0), 1.0, distFade);
    outColor = vec4(ao, ao, ao, 1.0);
}
