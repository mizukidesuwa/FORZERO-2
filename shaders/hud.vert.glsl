#version 450

layout(location = 0) in vec2 inPosNdc;
layout(location = 1) in vec4 inColor;

layout(location = 2) in vec2 uv;
layout(location = 1) out vec2 texcoord;
layout(location = 0) out vec4 vColor;

void main() {
    gl_Position = vec4(inPosNdc, 0.0, 1.0);
    vColor = inColor;
    texcoord = uv;
}
