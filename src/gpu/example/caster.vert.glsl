#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec2 offset;
layout(set=1, binding=0) uniform Transform { mat4 light; };
void main() {
    gl_Position = light * vec4(position.xy + offset, position.z, 1.0);
}
