#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uTone; // rgb = tonemapped sRGB, a = perceptual luma

layout(set = 3, binding = 0) uniform FxaaUBO {
    vec4 uParams; // x = invWidth, y = invHeight, z = fxaaEnabled, w = unused
};

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec4 center = texture(uTone, vUv);
    if (uParams.z < 0.5) {
        outColor = vec4(center.rgb, 1.0);
        return;
    }

    vec2 texel = uParams.xy;
    float m  = center.a;
    float nw = texture(uTone, vUv + vec2(-1.0, -1.0) * texel).a;
    float ne = texture(uTone, vUv + vec2( 1.0, -1.0) * texel).a;
    float sw = texture(uTone, vUv + vec2(-1.0,  1.0) * texel).a;
    float se = texture(uTone, vUv + vec2( 1.0,  1.0) * texel).a;

    float lo = min(m, min(min(nw, ne), min(sw, se)));
    float hi = max(m, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.024, hi * 0.115)) {
        outColor = vec4(center.rgb, 1.0);
        return;
    }

    vec2 direction = vec2(nw + sw - ne - se, nw + ne - sw - se);
    float softness = max(0.008, (nw + ne + sw + se) * 0.028);
    direction = clamp(direction / (min(abs(direction.x), abs(direction.y)) + softness), vec2(-6.0), vec2(6.0)) * texel;

    vec3 a = (texture(uTone, vUv - direction * 0.162).rgb + texture(uTone, vUv + direction * 0.162).rgb) * 0.5;
    vec3 b = a * 0.5 + (texture(uTone, vUv - direction * 0.495).rgb + texture(uTone, vUv + direction * 0.495).rgb) * 0.25;
    float ba = luma(b);
    outColor = vec4(ba < lo || ba > hi ? a : b, 1.0);
}
