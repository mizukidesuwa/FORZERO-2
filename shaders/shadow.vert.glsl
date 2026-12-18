#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;

layout(set = 1, binding = 0) uniform ShadowUBO {
    mat4 uLightVp;
    mat4 uModel;
};

void main() {
    gl_Position = uLightVp * uModel * vec4(aPos, 1.0);
}
