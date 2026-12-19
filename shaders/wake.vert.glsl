#version 450

layout(location = 0) in vec3 aPos;

layout(set = 1, binding = 0) uniform WakeUBO {
    mat4 uVp;
};

void main() {
    gl_Position = uVp * vec4(aPos, 1.0);
}
