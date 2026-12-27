#version 450
#extension GL_GOOGLE_include_directive : require
layout(set=2,binding=0) uniform sampler2D source;
layout(set=3,binding=0) uniform Sharpen { vec2 inverseSize; float stops; };
layout(location=0) out vec4 result;

#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_RCAS_F 1
#define FSR_RCAS_DENOISE 1
vec4 FsrRcasLoadF(ivec2 p) {
    // Use the clamp-to-edge sampler even for the outermost row and column.
    return textureLod(source,(vec2(p)+.5)*inverseSize,0.);
}
void FsrRcasInputF(inout float r,inout float g,inout float b) {}
#include "ffx_fsr1.h"

void main() {
    uvec4 con;
    FsrRcasCon(con,stops);
    vec3 color;
    FsrRcasF(color.r,color.g,color.b,uvec2(gl_FragCoord.xy),con);
    result=vec4(color,1.);
}
