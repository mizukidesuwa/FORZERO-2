#version 450
layout(set=2,binding=0) uniform sampler2D current;
layout(set=2,binding=1) uniform sampler2D depth;
layout(set=2,binding=2) uniform sampler2D previous;
layout(set=3,binding=0) uniform Weight {vec4 weights;};
layout(location=0) out vec4 result;
void main() {
    result=mix(texture(current,vec2(.5)),texture(previous,vec2(.5)),weights.x);
}
