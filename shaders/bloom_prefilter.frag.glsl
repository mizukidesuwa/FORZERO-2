#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;

layout(set = 3, binding = 0) uniform BloomPrefilterUBO {
    vec4 uTexel;  // xy = 1/srcW, 1/srcH
    vec4 uParams; // x = threshold (1.35), y = knee (0.35)
};

vec3 safeSample(vec2 uv) {
    return min(texture(uSource, clamp(uv, uTexel.xy * 0.5, 1.0 - uTexel.xy * 0.5)).rgb, vec3(10.0));
}

void main() {
    vec3 c = safeSample(vUv) * 0.5
        + (safeSample(vUv + vec2(-1.0, -1.0) * uTexel.xy)
         + safeSample(vUv + vec2( 1.0, -1.0) * uTexel.xy)
         + safeSample(vUv + vec2(-1.0,  1.0) * uTexel.xy)
         + safeSample(vUv + vec2( 1.0,  1.0) * uTexel.xy)) * 0.125;
    float br = max(max(c.r, c.g), c.b);
    float threshold = uParams.x;
    float knee = uParams.y;
    float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 1e-4);
    float contrib = max(soft, br - threshold) / max(br, 1e-4);
    outColor = vec4(c * max(contrib, 0.0), 1.0);
}
