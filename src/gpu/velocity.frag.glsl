#version 450

layout(location=0) out vec2 velocity;
layout(set=2,binding=0) uniform sampler2D sceneDepth;
layout(set=3,binding=0) uniform VelocityUniform {
    mat4 reprojection;
    vec2 jitter;
    float inverseNear;
    float inverseFar;
};

void main() {
    vec2 size=vec2(textureSize(sceneDepth,0));
    vec2 current=(gl_FragCoord.xy-jitter)/size;
    vec2 ndc=(current-.5)*vec2(2.,-2.);
    float depth=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    // Sky receives rotation only. For geometry use finite reversed Z.
    float inverseZ=depth>0. ? mix(inverseFar,inverseNear,depth) : 0.;
    vec4 clip=reprojection*vec4(ndc,1.,inverseZ);
    velocity=vec2(0.);
    if (clip.w>0.) {
        vec2 previous=clip.xy/clip.w*vec2(.5,-.5)+.5;
        velocity=clamp((previous-current)*size,-size,size);
    }
}
