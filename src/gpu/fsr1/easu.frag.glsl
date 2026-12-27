#version 450
#extension GL_GOOGLE_include_directive : require
// GPUOpen-Effects/FidelityFX-FSR a21ffb8f6c13233ba336352bdff293894c706575
// Use FP32 on all backends. The input covers the whole tone-mapped AA target.
layout(set=2,binding=0) uniform sampler2D source;
layout(set=3,binding=0) uniform Size { vec2 inputSize; vec2 outputSize; };
layout(location=0) out vec4 result;

#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_EASU_F 1
vec4 FsrEasuRF(vec2 p) { return textureGather(source,p,0); }
vec4 FsrEasuGF(vec2 p) { return textureGather(source,p,1); }
vec4 FsrEasuBF(vec2 p) { return textureGather(source,p,2); }
#include "ffx_fsr1.h"

void main() {
    uvec4 c0,c1,c2,c3;
    FsrEasuCon(c0,c1,c2,c3,inputSize.x,inputSize.y,inputSize.x,inputSize.y,outputSize.x,outputSize.y);
    vec3 color;
    FsrEasuF(color,uvec2(gl_FragCoord.xy),c0,c1,c2,c3);
    result=vec4(color,1.);
}
