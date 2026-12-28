#version 450
layout(set=3,binding=0) uniform Tint {vec4 tint;};
layout(location=0) out vec4 result;
void main() { result=tint; }
