#version 450

const vec2 corners[3] = vec2[3](
    vec2(-0.75, -0.75), vec2(0.75, -0.75), vec2(0.0, 0.75)
);

void main() {
    gl_Position = vec4(corners[gl_VertexIndex], 0.5, 1.0);
}
