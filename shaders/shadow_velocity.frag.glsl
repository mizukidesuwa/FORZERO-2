#version 450
#extension GL_EXT_control_flow_attributes : require
// Camera motion remains in place unless both the receiver and the nearest
// light-space blocker agree with a moving rider shadow. Visible objects are
// drawn afterwards with the actual scene depth test.
layout(location=0) out vec4 velocity;
layout(set=2,binding=0) uniform sampler2D sceneDepth;
layout(set=2,binding=1) uniform sampler2D nearShadow;
layout(set=3,binding=0) uniform ShadowMotion {
    mat4 previous,light;
    vec4 eye,right,up,forward,origin,sun,shift,directions;
};

void main() {
    vec2 size=vec2(textureSize(sceneDepth,0));
    vec2 current=(gl_FragCoord.xy-vec2(up.w,forward.w))/size;
    vec2 ndc=(current-.5)*vec2(2.,-2.);
    float depth=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    vec3 world=eye.xyz+(forward.xyz+ndc.x*right.xyz+ndc.y*up.xyz)/mix(right.w,eye.w,depth);
    if (depth<=0. || abs(world.y-origin.y)>.35) discard;
    vec3 q=(light*vec4(world,1.)).xyz;
    if (max(abs(q.x),abs(q.y))>=.78 || q.z<=0. || q.z>=1.) discard;
    vec2 uv=q.xy*vec2(.5,-.5)+.5;
    vec2 texels=vec2(textureSize(nearShadow,0));
    vec2 pixel=uv*texels;
    ivec2 center=ivec2(pixel);
    vec2 axis=directions.xy;
    vec3 offset;
    vec3 u=vec3(light[0].x,light[1].x,light[2].x);
    // Keep the single centre sample when two texels span at least 5 cm.
    // A wider footprint can drag the curb along with the wheel shadow.
    if (texels.x*length(u)*.05<=4.) {
        float blocker=texelFetch(nearShadow,center,0).r;
        float distanceToCaster=(q.z-blocker)*sun.w;
        offset=(world-origin.xyz)+distanceToCaster*sun.xyz;
        if (distanceToCaster<.06 || offset.y<-.08 || offset.y>2.1 ||
            abs(dot(offset.xz,axis))>1.25 || abs(dot(offset.xz,vec2(-axis.y,axis.x)))>.52) discard;
    } else {
        // Reconstruct each tap on its own light ray. The first two rows of
        // the orthographic light transform share a common scale.
        vec3 v=-vec3(light[0].y,light[1].y,light[2].y);
        float scale=2./(texels.x*dot(u,u));
        vec3 dx=u*scale,dy=v*scale;
        offset=vec3(0.);
        float weight=0.;
        bool occluded=false;
        [[unroll]] for (int y=-1;y<=1;++y) [[unroll]] for (int x=-1;x<=1;++x) {
            ivec2 tap=center+ivec2(x,y)*2;
            float blocker=texelFetch(nearShadow,tap,0).r;
            float distanceToCaster=(q.z-blocker)*sun.w;
            vec2 delta=vec2(tap)+.5-pixel;
            vec3 ray=distanceToCaster*sun.xyz+dx*delta.x+dy*delta.y;
            // Require clearance above the receiver even for coarse taps on
            // sloping ground. Reject offsets consistent with up to 30% grade.
            bool raised=distanceToCaster>=.06 && ray.y>=.04 && ray.y*ray.y>.09*dot(ray.xz,ray.xz);
            vec3 caster=world-origin.xyz+ray;
            bool inside=caster.y>=-.08 && caster.y<=2.1 && abs(dot(caster.xz,axis))<=1.12 &&
                        abs(dot(caster.xz,vec2(-axis.y,axis.x)))<=.37;
            // A tree or vehicle at the centre still owns this shadow.
            if (x==0 && y==0) occluded=raised && !inside;
            float w=raised && inside ? (x==0 ? 2. : 1.)*(y==0 ? 2. : 1.) : 0.;
            offset+=w*caster;
            weight+=w;
        }
        if (occluded || weight==0.) discard;
        offset/=weight;
    }
    // Rotate the blocker about the bike, keeping the sunlight direction fixed.
    vec3 old=world+shift.xyz;
    old.xz+=(directions.z-1.)*offset.xz+directions.w*vec2(-offset.z,offset.x);
    vec4 clip=previous*vec4(old,1.);
    if (clip.w<=0.) discard;
    vec2 prior=clip.xy/clip.w*vec2(.5,-.5)+.5;
    velocity=vec4(clamp((prior-current)*size,-size,size),0.,1.);
}
