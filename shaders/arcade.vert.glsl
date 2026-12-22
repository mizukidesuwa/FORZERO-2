#version 450
layout(set=1,binding=0) uniform Camera {mat4 vp;};
layout(location=0) in vec3 position;
layout(location=1) in vec3 n;
layout(location=2) in vec3 color;
layout(location=0) out vec3 normal;
layout(location=1) out vec3 base;
layout(location=2) out vec3 world;
void main(){
    world=position;
    normal=normalize(n);
    base=color;
    gl_Position=vp*vec4(world,1.);
}
