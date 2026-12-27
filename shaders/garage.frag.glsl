#version 450
layout(location=0) in vec3 studioNormal;
layout(location=1) in vec3 base;
layout(location=2) in vec2 surface;
layout(location=0) out vec4 outColor;

void main() {
    vec3 n=studioNormal*inversesqrt(max(dot(studioNormal,studioNormal),1.e-6));
    vec3 eye=normalize(vec3(-.205,.123,1.));
    if(dot(n,eye)<0.) n=-n;
    vec3 key=normalize(vec3(-.55,.8,.56));
    float edge=1.-max(dot(n,eye),0.);
    float light=.70+.12*n.y+.38*max(dot(n,key),0.);
    float metal=surface.x, tyre=surface.y;
    float shine=pow(max(dot(n,normalize(eye+key)),0.),56.+30.*metal-48.*tyre);
    float amount=.19+.24*metal-.16*tyre;
    vec3 reflected=vec3(.88,.94,1.)*amount*(shine+.48*edge*edge);
    outColor=vec4(base*light+reflected,1.);
}
