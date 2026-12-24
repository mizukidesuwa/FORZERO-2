#version 450

layout(set = 1, binding = 0) uniform RainUBO {
    mat4 uVp;
    vec4 uEyeTime;
    vec4 uWind; // xyz = eye pos, w = timeSec
};

layout(location = 0) out float vAlpha;

float hash1(float n) {
    return fract(sin(n) * 43758.5453);
}

void main() {
    int id = gl_VertexIndex >> 1;
    int end = gl_VertexIndex & 1;
    float fi = float(id);

    vec3 span = vec3(28.0, 14.0, 28.0);
    vec3 seed = vec3(hash1(fi * 1.17), hash1(fi * 2.73), hash1(fi * 4.31));
    vec3 drift = vec3(-2.2, -14.6 - seed.z * 3.5, 1.2);
    vec3 relative = mod(seed * span + drift * uEyeTime.w - uEyeTime.xyz, span) - span * 0.5;
    // Apply the crosswind over one drop's fall, independent of session uptime.
    drift.xz += uWind.xy * 0.68;
    relative.xz += uWind.xy * (relative.y / drift.y) * 0.68;
    relative.xz = mod(relative.xz + span.xz * 0.5, span.xz) - span.xz * 0.5;
    vec3 pos = uEyeTime.xyz + relative + (end == 1 ? drift * (0.014 + 0.012 * seed.y) : vec3(0.0));
    float d = length(relative);
    vAlpha = (1.0 - smoothstep(9.0, 13.0, d)) * smoothstep(1.6, 3.7, d) * (0.078 + 0.095 * seed.x) * (end == 1 ? 1.0 : 0.24);
    gl_Position = uVp * vec4(pos, 1.0);
}
