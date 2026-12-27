#version 450
layout(set=2,binding=0) uniform sampler2D source;
layout(set=3,binding=0) uniform Tint {vec4 tint;};
layout(location=0) out vec4 result;
void main() { result=texture(source,vec2(.5))*tint; }
