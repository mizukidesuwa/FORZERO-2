#version 450

layout(location = 0) in vec4 aStart; // xyz = start pos, w = start clock
layout(location = 1) in vec4 aEnd;   // xyz = end pos, w = strength
layout(location = 2) in vec4 aStyle; // x = halfWidth, y = wet

layout(set = 1, binding = 0) uniform TrackUBO {
    mat4 uVp;
    vec4 uEyeClock; // xyz = eye, w = clock
};

layout(location = 0) out float vAcross;
layout(location = 1) out float vStrength;
layout(location = 2) out float vWet;

const int kCornerIdx[6] = int[6](0, 1, 2, 1, 3, 2);

void main() {
    int cid = kCornerIdx[gl_VertexIndex % 6];
    float along = float(cid >> 1);
    vAcross = float(cid & 1) * 2.0 - 1.0;
    vec3 p = mix(aStart.xyz, aEnd.xyz, along);
    vec2 delta = aEnd.xz - aStart.xz;
    float dlen = max(length(delta), 1e-4);
    vec2 side = vec2(-delta.y, delta.x) / dlen;
    p.xz += side * (vAcross * aStyle.x);
    float age = uEyeClock.w - aStart.w;
    float fade = 1.0 - smoothstep(2.8, 7.0, age);
    vStrength = fade * aEnd.w * (1.0 - smoothstep(22.0, 45.0, length(p - uEyeClock.xyz)));
    vWet = aStyle.y;
    gl_Position = (fade > 0.0) ? (uVp * vec4(p, 1.0)) : vec4(2.0, 2.0, 2.0, 1.0);
}
