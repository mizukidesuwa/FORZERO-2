#version 450

#ifdef FORZERO_OBJECT_DEFORMATION
#extension GL_GOOGLE_include_directive : require
#include "object_velocity.inl"
#else
vec3 deformPosition(vec3 p, vec4 parameters) { return p; }
#endif

layout(location=0) in vec3 position;
layout(location=1) in vec3 previousPosition;
layout(set=1,binding=0) uniform ObjectVelocity {
    mat4 raster;
    mat4 camera;
    mat4 previousCamera;
    mat4 model;
    mat4 previousModel;
    vec4 deformation;
    vec4 previousDeformation;
    vec4 pixels;
};
layout(location=0) out vec3 currentClip;
layout(location=1) out vec3 previousClip;
layout(location=2) flat out vec2 scale;

void main() {
    // Keep the same model then VP multiplication as the scene depth pass.
    vec4 world = model * vec4(deformPosition(position,deformation),1.0);
    gl_Position = raster * world;
    vec4 oldWorld = previousModel * vec4(deformPosition(previousPosition,previousDeformation),1.0);
    currentClip = (camera * world).xyw;
    previousClip = (previousCamera * oldWorld).xyw;
    scale = pixels.xy;
}
