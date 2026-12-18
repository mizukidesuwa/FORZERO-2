#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;

layout(set = 1, binding = 0) uniform VertUBO {
    mat4 uVp;
    mat4 uModel;
    mat4 uLightVp;
};

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vColor;
layout(location = 3) out vec2 vUv;
layout(location = 4) out vec4 vShadow;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vec3 worldNorm = normalize(mat3(uModel) * aNorm);
    vWorld = world.xyz;
    vNormal = worldNorm;
    vColor = aCol;
    vUv = aUv;
    vShadow = uLightVp * vec4(world.xyz + worldNorm * 0.08, 1.0);
    gl_Position = uVp * world;
}
