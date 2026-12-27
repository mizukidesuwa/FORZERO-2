#version 450
layout(set=2, binding=0) uniform sampler2D sourceA;
layout(set=2, binding=1) uniform sampler2D sourceB;
layout(set=3, binding=0) uniform Pass { vec4 params; };
layout(location=0) out vec4 result;
void main() {
    vec3 a = texture(sourceA, vec2(0.5)).rgb;
    vec3 b = texture(sourceB, vec2(0.5)).rgb;
    result = vec4(a + b + vec3(0.0, 0.0, params.x), 1.0);
}
