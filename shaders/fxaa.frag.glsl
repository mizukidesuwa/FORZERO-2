#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D uTone; // perceptual luma in alpha

layout(set = 3, binding = 0) uniform FxaaUBO {
    vec4 uParams; // inverse world size, enabled, upscale amount
};

void main() {
    vec4 center=texture(uTone,vUv);
    if (uParams.z<.5 && uParams.w==0.) {
        outColor=vec4(center.rgb,1.);
        return;
    }

    vec2 d=uParams.xy;
    vec4 nw=texture(uTone,vUv-d);
    vec4 ne=texture(uTone,vUv+vec2(d.x,-d.y));
    vec4 sw=texture(uTone,vUv+vec2(-d.x,d.y));
    vec4 se=texture(uTone,vUv+d);
    float lo=min(center.a,min(min(nw.a,ne.a),min(sw.a,se.a)));
    float hi=max(center.a,max(max(nw.a,ne.a),max(sw.a,se.a)));
    float contrast=hi-lo;
    vec4 mean=.25*(nw+ne+sw+se);
    vec3 detail=center.rgb-mean.rgb;
    vec3 value=center.rgb;

    if (uParams.z>=.5 && contrast>max(.024,.115*hi)) {
        // UV increases downwards. Sample along the tangent (-dy,dx) so a
        // lane marking is not averaged with asphalt on either side.
        vec2 tangent=vec2(nw.a+ne.a-sw.a-se.a,ne.a+se.a-nw.a-sw.a);
        vec2 magnitude=abs(tangent);
        float softness=max(.012,mean.a*.056);
        vec2 span=tangent/(min(magnitude.x,magnitude.y)+softness);
        vec2 offset=clamp(span,vec2(-5.),vec2(5.))*d*.27;
        vec3 along=.5*(textureLod(uTone,vUv-offset,0.).rgb+textureLod(uTone,vUv+offset,0.).rgb);
        // At thin spokes, isolated points or corners, opposite gradients
        // cancel. Keep coverage local instead of extending an arbitrary line.
        float edge=smoothstep(.05,.85,max(magnitude.x,magnitude.y)/contrast);
        value=mix(center.rgb-detail*(.31*(1.-edge)),along,edge*(.69-.13*uParams.w));
    }
    // Only compensate for the bilinear enlargement of a reduced world.
    // Limit overshoot and leave the full-resolution instrument layer alone.
    value+=clamp(detail*(.10*uParams.w),vec3(-.027),vec3(.027));
    outColor=vec4(value,1.);
}
