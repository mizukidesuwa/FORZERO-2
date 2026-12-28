#version 450
#extension GL_EXT_control_flow_attributes : require
#extension GL_GOOGLE_include_directive : require
#include "../src/render/scene_depth.h"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uAo;
layout(set = 2, binding = 1) uniform sampler2D uDepth;

layout(set = 3, binding = 0) uniform BlurUBO {
    vec4 uParams; // x = nearZ, y = farZ, z = depth pixels per AO texel
};

float linearize(float d) {
    float n = uParams.x;
    float f = uParams.y;
    return sceneDistance(d, n, f);
}

void main() {
    ivec2 depthSize = textureSize(uDepth, 0);
    ivec2 maxPx = depthSize - ivec2(1);
    int stride = int(uParams.z);
    ivec2 basePx = clamp(ivec2(gl_FragCoord.xy) * stride, ivec2(0), maxPx);

    float dC = texelFetch(uDepth, basePx, 0).r;
    if (dC <= 0.0001) {
        outColor = vec4(1.0);
        return;
    }
    float zC = linearize(dC);
    if (zC > 92.0) { outColor = vec4(1.0); return; }
    vec2 stepUv = 1.0 / vec2(textureSize(uAo,0));
    float sum = 0.0;
    float totalW = 0.0;
    [[unroll]] for (int y = -1; y <= 1; ++y) {
        [[unroll]] for (int x = -1; x <= 1; ++x) {
            vec2 uv = vUv + vec2(float(x), float(y)) * stepUv;
            ivec2 sPx = clamp(basePx + ivec2(x, y) * stride, ivec2(0), maxPx);
            // The centre already passed the depth test and has unit weight.
            float w = 1.0;
            if (x != 0 || y != 0) {
                float zS = linearize(texelFetch(uDepth, sPx, 0).r);
                w = exp(-abs(zS - zC) * 1.4);
            }
            sum += texture(uAo, uv).r * w;
            totalW += w;
        }
    }
    float ao = sum / max(totalW, 1e-4);
    outColor = vec4(ao, ao, ao, 1.0);
}
