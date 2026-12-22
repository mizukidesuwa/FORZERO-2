#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;
layout(set = 2, binding = 1) uniform sampler2D uDetail;

layout(set = 3, binding = 0) uniform BloomUpUBO {
    vec4 uTexelBlend; // xy = 1/srcW, 1/srcH, z = blend
};

void main() {
    vec2 t = uTexelBlend.xy;
    vec3 sum = texture(uSource, vUv + vec2(-t.x * 2.0, 0.0)).rgb;
    sum += texture(uSource, vUv + vec2( t.x * 2.0, 0.0)).rgb;
    sum += texture(uSource, vUv + vec2(0.0, -t.y * 2.0)).rgb;
    sum += texture(uSource, vUv + vec2(0.0,  t.y * 2.0)).rgb;
    sum += texture(uSource, vUv + vec2(-t.x, -t.y)).rgb * 2.0;
    sum += texture(uSource, vUv + vec2( t.x, -t.y)).rgb * 2.0;
    sum += texture(uSource, vUv + vec2(-t.x,  t.y)).rgb * 2.0;
    sum += texture(uSource, vUv + vec2( t.x,  t.y)).rgb * 2.0;
    vec3 base = texture(uDetail, vUv).rgb;
    outColor = vec4(mix(base, sum / 12.0, uTexelBlend.z), 1.0);
}
