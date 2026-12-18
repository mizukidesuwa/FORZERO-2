#version 450

layout(set = 1, binding = 0) uniform GlowUBO {
    mat4 uVp;
    vec4 uEye;
    vec4 uRight;
    vec4 uUp;
    vec4 uLightSite[6]; // xyz = world pos
    vec4 uLightRgb[6];  // rgb = HDR radiance
    vec4 uLightLens[6]; // xyz = dir (0,0,0 = omni), w = lens radius
};

layout(location = 0) out vec2 vCorner;
layout(location = 1) out vec3 vRadiance;

const vec2 kQuad[6] = vec2[6](
    vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
    vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
);

void main() {
    int slot = gl_InstanceIndex;
    vec3 center = uLightSite[slot].xyz;
    vec4 lens = uLightLens[slot];
    vec3 toEye = uEye.xyz - center;
    float distanceToEye = max(length(toEye), 0.01);
    toEye /= distanceToEye;

    float facing = dot(lens.xyz, lens.xyz) > 0.0
        ? smoothstep(-0.05, 0.55, dot(toEye, lens.xyz))
        : 1.0;

    vCorner = kQuad[gl_VertexIndex % 6];
    float radius = lens.w + min(distanceToEye * 0.0016, 0.055);
    vec3 point = center + toEye * lens.w + (uRight.xyz * vCorner.x + uUp.xyz * vCorner.y) * radius;
    gl_Position = uVp * vec4(point, 1.0);
    vRadiance = uLightRgb[slot].rgb * facing * (1.0 - smoothstep(32.0, 75.0, distanceToEye));
}
