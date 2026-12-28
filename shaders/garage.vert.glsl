#version 450
layout(set=1,binding=0) uniform Studio {
    mat4 projection;
    vec4 mount;    // local offset, material family
    vec4 paint;
    vec4 rotation; // cos, sin, wheel radius, stock frame
};
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=0) out vec3 studioNormal;
layout(location=1) out vec3 base;
layout(location=2) out vec2 surface;

void main() {
    gl_Position=projection*vec4(position+mount.xyz,1.);
    studioNormal=vec3(rotation.x*normal.x-rotation.y*normal.z,normal.y,
                      rotation.y*normal.x+rotation.x*normal.z);
    base=color;
    if (paint.w*rotation.w>.5) {
        const vec3 factory=vec3(.161,.455,.427);
        const vec3 luma=vec3(.299,.587,.114);
        float mask=1.-smoothstep(.14,.32,distance(color,factory));
        base=mix(color,paint.rgb*clamp(dot(color,luma)/dot(factory,luma),.65,1.35),mask);
    }
    // The wheel mesh includes the spokes, rim and tyre in one draw.
    float tyre=mount.w>1.5 ? smoothstep(.81,.91,length(position.xy)/rotation.z) : 0.;
    surface=vec2(min(mount.w,1.)*(1.-tyre),tyre);
}
