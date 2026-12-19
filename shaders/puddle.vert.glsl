#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;

layout(set = 1, binding = 0) uniform PuddleVertUBO {
    mat4 uVp;
};

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vColor;
layout(location = 3) out vec2 vUv;

void main() {
    vWorld = aPos;
    vNormal = aNorm;
    vColor = aCol;
    vUv = aUv;
    gl_Position = uVp * vec4(aPos, 1.0);
}
