#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;

layout(set = 3, binding = 0) uniform BloomDownUBO {
    vec4 uTexel; // xy = 1/srcW, 1/srcH
};

void main() {
    vec2 t = uTexel.xy;
    vec3 sum = texture(uSource, vUv).rgb * 4.0;
    sum += texture(uSource, vUv - t).rgb;
    sum += texture(uSource, vUv + t).rgb;
    sum += texture(uSource, vUv + vec2(t.x, -t.y)).rgb;
    sum += texture(uSource, vUv + vec2(-t.x, t.y)).rgb;
    outColor = vec4(sum * 0.125, 1.0);
}
