#version 450

layout(location = 0) in float vAcross;
layout(location = 1) in float vStrength;
layout(location = 2) in float vWet;
layout(location = 0) out vec4 outColor;

void main() {
    float edge = 1.0 - smoothstep(0.43, 1.0, abs(vAcross));
    vec3 color = mix(vec3(0.045, 0.033, 0.024), vec3(0.059, 0.070, 0.075), vWet);
    outColor = vec4(color, edge * vStrength);
}
