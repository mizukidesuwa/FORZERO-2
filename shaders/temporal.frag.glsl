#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/scene_depth.h"
layout(location=0) in vec2 vUv;
layout(location=0) out vec4 result;
layout(set=2,binding=0) uniform sampler2D uCurrent;
layout(set=2,binding=1) uniform sampler2D uDepth;
layout(set=2,binding=2) uniform sampler2D uPrevious;
layout(set=3,binding=0) uniform TemporalUBO {
    mat4 uPreviousVP;
    vec4 uEye; // xyz camera, w history valid
    vec4 uRight; // xyz scaled by tanHalfX, w near
    vec4 uUp; // xyz scaled by tanHalfY, w far
    vec4 uForward;
    uvec4 uMoving[5]; // 32 x 20 conservative tile mask
};

void main() {
    ivec2 size=textureSize(uCurrent,0);
    ivec2 p=clamp(ivec2(vUv*vec2(size)),ivec2(0),size-1);
    vec3 color=texelFetch(uCurrent,p,0).rgb;
    float depth=texelFetch(uDepth,p,0).r;
    // A deterministic developer probe visualizes geometric rejection. It
    // writes the same depth and mask values, independent of history colour.
    bool probe=uForward.w>.5;
    result=vec4(probe ? vec3(0.) : color,-2.);
    ivec2 tile=clamp(ivec2(vUv*vec2(32.,20.)),ivec2(0),ivec2(31,19));
    uint row=uMoving[tile.y>>2][tile.y&3];
    if (depth<=0.) return;
    if ((row&(1u<<uint(tile.x)))!=0u) {
        result=vec4(probe ? vec3(0.,0.,1.) : color,-1.);
        return;
    }
    float n=uRight.w, f=uUp.w;
    float z=sceneDistance(depth,n,f);
    result.a=z;
    if(uEye.w==0.) return;

    vec2 ndc=vec2(vUv.x,1.-vUv.y)*2.-1.;
    vec3 ray=uForward.xyz+uRight.xyz*ndc.x+uUp.xyz*ndc.y;
    vec4 clip=uPreviousVP*vec4(uEye.xyz+ray*z,1.);
    if(clip.w<=0.) return;
    vec2 previous=clip.xy/clip.w*vec2(.5,-.5)+.5;
    vec2 velocity=(previous-vUv)*vec2(size);
    vec2 uvMargin=.5/vec2(size);
    if(any(lessThan(previous,uvMargin)) || any(greaterThan(previous,1.-uvMargin))) return;

    // Zero blend weight needs no history or neighbourhood. The geometric
    // probe still reports coverage and all exits retain current depth.
    float speed=length(velocity);
    if (!probe && speed>=34.) return;

    // Each of the four bilinear taps must belong to the same surface.
    vec2 coord=clamp(previous*vec2(size)-.5,vec2(0.),vec2(size-1));
    ivec2 anchor=ivec2(floor(coord));
    vec4 a=texelFetch(uPrevious,anchor,0);
    vec4 b=texelFetch(uPrevious,min(anchor+ivec2(1,0),size-1),0);
    vec4 c=texelFetch(uPrevious,min(anchor+ivec2(0,1),size-1),0);
    vec4 d=texelFetch(uPrevious,min(anchor+ivec2(1,1),size-1),0);
    vec4 depths=vec4(a.a,b.a,c.a,d.a);
    if (probe) result.rgb=any(equal(depths,vec4(-1.))) ? vec3(1.,0.,0.) : vec3(1.,1.,0.);
    vec4 distance=abs(depths-clip.w);
    if(any(greaterThan(distance,vec4(.055+.017*clip.w)))) return;
    if (probe) {
        result.rgb=vec3(0.,1.,0.);
        return;
    }
    vec2 t=fract(coord);
    vec3 old=mix(mix(a.rgb,b.rgb,t.x),mix(c.rgb,d.rgb,t.x),t.y);

    float difference=length(old-color);
    if (difference>=.30) return;

    vec3 lo=color, hi=color;
    const ivec2 offsets[4]=ivec2[](ivec2(1,0),ivec2(0,1),ivec2(-1,0),ivec2(0,-1));
    for(int i=0;i<4;i++) {
        vec3 v=texelFetch(uCurrent,clamp(p+offsets[i],ivec2(0),size-1),0).rgb;
        lo=min(lo,v); hi=max(hi,v);
    }
    float weight=.53*(1.-smoothstep(.065,.30,difference))*(1.-smoothstep(6.,34.,speed));
    result.rgb=mix(color,clamp(old,lo,hi),weight);
}
