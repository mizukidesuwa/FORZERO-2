#version 450

layout(location = 0) in vec2 vCorner;
layout(location = 1) in float vAlpha;
layout(location = 2) in float vWarm;
layout(location = 0) out vec4 outColor;

void main() {
    float mask = smoothstep(1.0, 0.24, length(vCorner));
    vec3 col = mix(vec3(1.15, 0.98, 0.68), vec3(1.10, 0.84, 0.88), step(0.80, vWarm));
    outColor = vec4(col, vAlpha * mask);
}
