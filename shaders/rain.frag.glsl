#version 450

layout(location = 0) in float vAlpha;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(0.74, 0.82, 0.88, vAlpha);
}
