#version 450

layout(location = 0) in vec2 vCorner;
layout(location = 1) in vec3 vRadiance;
layout(location = 0) out vec4 outColor;

void main() {
    float d = dot(vCorner, vCorner);
    float edge = 1.0 - smoothstep(0.0, 1.0, d);
    float lens = edge * (0.28 + 0.72 * (1.0 - smoothstep(0.05, 0.30, d)));
    outColor = vec4(vRadiance, lens);
}
