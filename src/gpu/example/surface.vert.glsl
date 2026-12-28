#version 450
layout(location=0) in vec3 position;
layout(set=1, binding=0) uniform Vertex { mat4 viewProjection; };
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
}
