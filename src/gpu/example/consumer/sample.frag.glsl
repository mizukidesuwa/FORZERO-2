#version 450
layout(set=2,binding=0) uniform sampler2D source;
#ifdef TEMPORAL
layout(set=2,binding=1) uniform sampler2D depth;
layout(set=2,binding=2) uniform sampler2D history;
#endif
layout(set=3,binding=0) uniform Frame { vec2 size; float weight; float gain; };
layout(location=0) out vec4 result;

void main() {
    vec2 uv=gl_FragCoord.xy/size;
    result=texture(source,uv);
#ifdef TEMPORAL
    if (texture(depth,uv).r>0.) result=mix(result,texture(history,uv),weight);
#endif
    result.rgb*=gain;
}
