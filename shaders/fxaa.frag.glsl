#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D uTone; // perceptual luma in alpha

layout(set = 3, binding = 0) uniform FxaaUBO {
    vec4 uParams; // inverse world size, FxaaQuality (0..4), upscale amount
#ifdef MOTION_FILTER
    vec4 uFilters; // x = history carries depth, y = spatial detail strength (0 disables)
#endif
};

#ifdef MOTION_FILTER
vec4 sampleTone(vec2 uv) {
    vec4 s=texture(uTone,uv);
    if(uFilters.x>.5) s.a=dot(s.rgb,vec3(.299,.587,.114));
    return s;
}
#else
#define sampleTone(uv) texture(uTone,uv)
#endif

// Sample explicitly at LOD 0 inside non-uniform edge searches. Temporal
// history stores depth in alpha instead of the tone pass's packed luma.
float edgeLuma(vec2 uv) {
    vec4 s=textureLod(uTone,uv,0.);
#ifdef MOTION_FILTER
    if(uFilters.x>.5) return dot(s.rgb,vec3(.299,.587,.114));
#endif
    return s.a;
}

// Fetch three independent taps before resolving the first hit. The fourth
// distance marks a miss and has zero delta, so an unbroken edge never shifts.
vec2 endpoint(vec2 uv,vec2 stepUV,float mid,float limit,vec4 steps) {
    vec3 delta=vec3(edgeLuma(uv+stepUV*steps.x),
                    edgeLuma(uv+stepUV*steps.y),
                    edgeLuma(uv+stepUV*steps.z))-mid;
    bvec3 hit=greaterThanEqual(abs(delta),vec3(limit));
    return hit.x ? vec2(steps.x,delta.x) :
           hit.y ? vec2(steps.y,delta.y) :
           hit.z ? vec2(steps.z,delta.z) : vec2(steps.w,0.);
}

void main() {
    vec4 center=sampleTone(vUv);
    if (uParams.z<.5 && uParams.w==0.
#ifdef MOTION_FILTER
        && uFilters.y==0.
#endif
    ) {
        outColor=vec4(center.rgb,1.);
        return;
    }

    vec2 d=uParams.xy;
    vec4 nw=sampleTone(vUv-d);
    vec4 ne=sampleTone(vUv+vec2(d.x,-d.y));
    vec4 sw=sampleTone(vUv+vec2(-d.x,d.y));
    vec4 se=sampleTone(vUv+d);
    float lo=min(center.a,min(min(nw.a,ne.a),min(sw.a,se.a)));
    float hi=max(center.a,max(max(nw.a,ne.a),max(sw.a,se.a)));
    float contrast=hi-lo;
    vec4 mean=.25*(nw+ne+sw+se);
    vec3 detail=center.rgb-mean.rgb;
    vec3 value=center.rgb;

    bool refine=uParams.z>=2.5;
    float threshold=refine?max(.014,.075*hi):max(.024,.115*hi);
    if (uParams.z>1.5 && contrast>threshold) {
        // UV increases downwards. Sample along the tangent (-dy,dx) so a
        // lane marking is not averaged with asphalt on either side.
        vec2 tangent=vec2(nw.a+ne.a-sw.a-se.a,ne.a+se.a-nw.a-sw.a);
        vec2 magnitude=abs(tangent);
        float softness=max(.012,mean.a*.056);
        vec2 span=tangent/(min(magnitude.x,magnitude.y)+softness);
        bool ultra=uParams.z>3.5;
        vec2 offset=clamp(span,vec2(-5.),vec2(5.))*d*(ultra?.17:.27);
        vec3 along=.5*(textureLod(uTone,vUv-offset,0.).rgb+textureLod(uTone,vUv+offset,0.).rgb);
        if(ultra) {
            vec2 outer=clamp(span,vec2(-5.),vec2(5.))*d*.39;
            vec3 wide=.5*(textureLod(uTone,vUv-outer,0.).rgb+textureLod(uTone,vUv+outer,0.).rgb);
            along=mix(along,wide,.46);
        }
        // At thin spokes, isolated points or corners, opposite gradients
        // cancel. Keep coverage local instead of extending an arbitrary line.
        float edge=smoothstep(.05,.85,max(magnitude.x,magnitude.y)/contrast);
        float strength=ultra?.83-.29*uParams.w:.69-.13*uParams.w;
        value=mix(center.rgb-detail*((ultra?.38:.31)*(1.-edge)),along,edge*strength);
    } else if (uParams.z>.5 && uParams.z<1.5 && contrast>max(.035,.15*hi)) {
        // Low reuses the five taps. Reduce smoothing on straight edges.
        float axis=max(abs(nw.a+ne.a-sw.a-se.a),abs(ne.a+se.a-nw.a-sw.a));
        value-=detail*((.26-.12*uParams.w)*(1.-.75*smoothstep(1.,2.,axis/contrast)));
    }

    if (refine && contrast>threshold) {
        bool ultra=uParams.z>3.5;
        float n=edgeLuma(vUv-vec2(0.,d.y)), s=edgeLuma(vUv+vec2(0.,d.y));
        float w=edgeLuma(vUv-vec2(d.x,0.)), e=edgeLuma(vUv+vec2(d.x,0.));
        // Second differences across each candidate edge, weighted towards
        // the center. Follow the stronger pair to avoid crossing thin lines.
        float h=abs(nw.a+sw.a-2.*w)+2.*abs(n+s-2.*center.a)+abs(ne.a+se.a-2.*e);
        float v=abs(nw.a+ne.a-2.*n)+2.*abs(w+e-2.*center.a)+abs(sw.a+se.a-2.*s);
        bool horizontal=h>=v;
        vec2 pair=(horizontal?vec2(n,s):vec2(w,e))-center.a;
        bool negative=abs(pair.x)>=abs(pair.y);
        float gradient=negative?pair.x:pair.y;
        vec2 normal=(horizontal?vec2(0.,d.y):vec2(d.x,0.))*(negative?-1.:1.);
        vec2 tangent=horizontal?vec2(d.x,0.):vec2(0.,d.y);
        float shift=0.;
        if(abs(gradient)>.15*contrast) {
            vec2 origin=vUv+.5*normal;
            float mid=center.a+.5*gradient, limit=.25*abs(gradient);
            const vec4 nearSteps=vec4(1.,2.,3.5,5.5), farSteps=vec4(5.5,8.5,13.,17.);
            vec2 a=endpoint(origin,-tangent,mid,limit,nearSteps);
            vec2 b=endpoint(origin, tangent,mid,limit,nearSteps);
            if(ultra) {
                if(a.x==nearSteps.w) a=endpoint(origin,-tangent,mid,limit,farSteps);
                if(b.x==nearSteps.w) b=endpoint(origin, tangent,mid,limit,farSteps);
            }
            vec2 nearEnd=a.x<b.x?a:b;
            if(nearEnd.y*gradient>0.) shift=.5-nearEnd.x/(a.x+b.x);
        }
        // Local subpixel coverage for corners and spokes; clamp to avoid
        // flattening isolated highlights or doubling the upscale filter.
        float local=(2.*(n+s+w+e)+4.*mean.a)/12.;
        float coverage=smoothstep(.05,.92,abs(local-center.a)/contrast);
        shift=max(shift,.35*coverage)*(1.-.5*uParams.w);
        vec3 boundary=textureLod(uTone,vUv+normal*shift,0.).rgb;
        value=mix(value,boundary,(ultra?.42:.23)*(1.-.58*uParams.w));
    }
    // Only compensate for the bilinear enlargement of a reduced world.
    // Limit overshoot and leave the full-resolution instrument layer alone.
    value+=clamp(detail*(.10*uParams.w),vec3(-.027),vec3(.027));
#ifdef MOTION_FILTER
    if(uFilters.y>0.) {
        // A one-pixel peak across both diagonals identifies unresolved
        // spokes, rail edges and isolated crown highlights.
        vec2 second=abs(vec2(nw.a+se.a,ne.a+sw.a)-2.*center.a);
        float impulse=smoothstep(.07,.45,min(second.x,second.y));
        value=mix(value,mean.rgb,(.24*uFilters.y)*impulse);
    }
#endif
    outColor=vec4(value,1.);
}
