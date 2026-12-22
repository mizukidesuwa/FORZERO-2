#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;
#ifdef PROP_INSTANCES
layout(location = 4) in vec4 aPropPos;  // xyz = world pos, w = scale
layout(location = 5) in vec4 aPropMeta; // x = yaw, y = phase, z = tint, w = kind
#endif

layout(set = 1, binding = 0) uniform ShadowUBO {
    mat4 uLightVp;
    mat4 uModel;
};

void main() {
#ifdef PROP_INSTANCES
    float c = cos(aPropMeta.x);
    float s = sin(aPropMeta.x);
    vec3 localPos = aPos * aPropPos.w;
    vec3 pos = aPropPos.xyz + vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
    gl_Position = uLightVp * vec4(pos, 1.0);
#else
    gl_Position = uLightVp * uModel * vec4(aPos, 1.0);
#endif
}
