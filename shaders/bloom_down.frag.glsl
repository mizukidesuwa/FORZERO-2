#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/scene_depth.h"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;

layout(set = 2, binding = 1) uniform sampler2D uDepth;
layout(set = 2, binding = 2) uniform sampler2DShadow uSunShadow;

layout(set = 3, binding = 0) uniform BloomDownUBO {
    vec4 uTexel; // xy = inverse source extent, zw = clip near and far
    vec4 uEye;
    vec4 uForward;
    vec4 uRight;
    vec4 uUp;
    vec4 uSun;   // xyz = direction, w = low sun scatter weight
    vec4 uScatter;
    mat4 uLightVP;
};

// The first reduction already shades one pixel per 8x8 area. Integrate
// visible air here and let the existing bloom pyramid do the reconstruction.
vec3 sunShafts() {
    vec2 ndc=vec2(2.*vUv.x-1.,1.-2.*vUv.y);
    vec3 ray=uForward.xyz+uRight.xyz*ndc.x+uUp.xyz*ndc.y;
    float cosine=dot(normalize(ray),uSun.xyz);
    if(cosine<.22) return vec3(0.);
    float d=textureLod(uDepth,vUv,0.).r;
    float n=uTexel.z,f=uTexel.w;
    float distanceToSurface=sceneDistance(d,n,f);
    const float range=48.;
    float extent=min(distanceToSurface,range);
    vec3 start=(uLightVP*vec4(uEye.xyz,1.)).xyz;
    vec3 delta=(uLightVP*vec4(ray,0.)).xyz*extent;
    // The far sun projection is orthographic. One matrix transform gives
    // the whole segment, including off-screen occluders above the road.
    start.xy=start.xy*vec2(.5,-.5)+.5;
    delta.xy*=vec2(.5,-.5);
    float offset=fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
    float lit=0.;
    const int steps=12;
    for(int i=0;i<steps;i++) {
        float t=(float(i)+offset)/float(steps);
        vec3 p=start+t*delta;
        lit+=textureLod(uSunShadow,p,0.)*(1.-.60*t);
    }
    float phase=smoothstep(.22,.98,cosine)*(.35+.65*exp2(6.*(cosine-1.)));
    return uScatter.rgb*(uSun.w*phase*lit*extent/(.70*float(steps)*range));
}

void main() {
    vec2 t = uTexel.xy;
    vec3 sum = texture(uSource, vUv).rgb * 4.0;
    sum += texture(uSource, vUv - t).rgb;
    sum += texture(uSource, vUv + t).rgb;
    sum += texture(uSource, vUv + vec2(t.x, -t.y)).rgb;
    sum += texture(uSource, vUv + vec2(-t.x, t.y)).rgb;
    vec3 color=sum*.125;
    if(uSun.w>.001) color+=sunShafts();
    outColor=vec4(color,1.);
}
