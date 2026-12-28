#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/tyre_contact.h"
#include "../src/render/crown_bend.h"

layout(location = 0) in vec3 aPos;
#ifdef PROP_INSTANCES
layout(location = 4) in vec4 aPropPos;  // xyz = world pos, w = scale
layout(location = 5) in vec4 aPropMeta; // x = yaw, y = phase, z = tint, w = kind
#endif

layout(set = 1, binding = 0) uniform ShadowUBO {
    mat4 uLightVp;
#ifdef PROP_INSTANCES
    vec4 uWind;
#else
    mat4 uModel;
    vec4 uTyre;
#endif
};

void main() {
#ifdef PROP_INSTANCES
    float c = cos(aPropMeta.x);
    float s = sin(aPropMeta.x);
    vec3 localPos = aPos * aPropPos.w;
    vec3 pos = aPropPos.xyz + vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
    pos.xz += crownBend(aPos, aPropPos.w, aPropMeta, uWind.xy);
    gl_Position = uLightVp * vec4(pos, 1.0);
#else
    gl_Position = uLightVp * uModel * vec4(tyreContact(aPos, uTyre), 1.0);
#endif
}
