#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 3, binding = 0) uniform CloudBakeUBO {
    vec4 uDomain; // xy = min, zw = span
};

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash(i), hash(i + vec2(1.0, 0.0)), s.x),
        mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), s.x),
        s.y);
}

float cloudDensity(vec2 cloud) {
    return noise(cloud) * 0.59
         + noise(cloud * 2.38) * 0.26
         + noise(cloud * 5.13) * 0.105
         + noise(cloud * 11.77) * 0.045;
}

void main() {
    float d = cloudDensity(uDomain.xy + vUv * uDomain.zw);
    outColor = vec4(d, 0.0, 0.0, 1.0);
}
