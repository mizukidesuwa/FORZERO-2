#version 450

layout(set = 1, binding = 0) uniform MoteUBO {
    mat4 uVp;
    vec4 uEyeTime; // xyz = eye, w = timeSec
    vec4 uRight;   // xyz = camera right, w = tanHalfFovY / viewportHeight
    vec4 uUp;      // xyz = camera up, w = unused
};

layout(location = 0) out vec2 vCorner;
layout(location = 1) out float vAlpha;
layout(location = 2) out float vWarm;

const vec2 kQuad[6] = vec2[6](
    vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
    vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
);

float hash1(float n) {
    return fract(sin(n) * 43758.5453);
}

void main() {
    int id = gl_VertexIndex / 6;
    float fi = float(id);
    float t = uEyeTime.w;
    vec3 eye = uEyeTime.xyz;

    vec3 span = vec3(32.0, 7.5, 32.0);
    vec3 seed = vec3(hash1(fi * 1.37), hash1(fi * 3.19), hash1(fi * 5.71));
    vec3 drift = vec3(t * (0.55 + seed.x * 0.35), sin(t * 0.9 + fi) * 0.35 + t * 0.12, t * (0.38 + seed.z * 0.25));
    vec3 local = mod(seed * span + drift, span);
    vec3 center = vec3(
        eye.x + mod(local.x - span.x * 0.5, span.x) - span.x * 0.5,
        max(0.25, eye.y - 2.2 + local.y),
        eye.z + mod(local.z - span.z * 0.5, span.z) - span.z * 0.5
    );
    float dist = length(center - eye);
    vAlpha = (1.0 - smoothstep(14.0, 22.0, dist)) * smoothstep(2.0, 5.0, dist) * 0.42;
    vWarm = hash1(fi * 7.13);
    vCorner = kQuad[gl_VertexIndex % 6];

    float pointPx = clamp(18.0 / max(dist, 2.0), 1.5, 4.2);
    float halfSize = pointPx * dist * max(uRight.w, 1e-5);
    vec3 pos = center + (uRight.xyz * vCorner.x + uUp.xyz * vCorner.y) * halfSize;
    gl_Position = uVp * vec4(pos, 1.0);
}
