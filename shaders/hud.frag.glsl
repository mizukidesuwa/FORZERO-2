#version 450

layout(set = 2, binding = 0) uniform sampler2D atlas;
layout(location = 1) in vec2 texcoord;
layout(location = 0) in vec4 vColor;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(vColor.rgb, vColor.a * texture(atlas, texcoord).r);
}
