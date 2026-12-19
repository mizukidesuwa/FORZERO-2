#version 450

layout(location = 0) in vec2 vCorner;
layout(location = 1) in float vFade;
layout(location = 2) flat in float vKind;
layout(location = 3) flat in float vSeed;
layout(location = 0) out vec4 outColor;

layout(set = 3, binding = 0) uniform ParticleFragUBO {
    vec4 uFill; // rgb = fill
};

void main() {
    float d2 = dot(vCorner, vCorner);
    float rim = 1.0 - smoothstep(0.24, 1.0, d2);
    vec3 fill = uFill.rgb;
    if (vKind < 1.5) {
        float soft = 0.62 + 0.38 * sqrt(max(0.0, 1.0 - d2));
        float facet = smoothstep(-0.65, 0.7, vCorner.y + 0.38 * vCorner.x);
        vec3 dirt = mix(vec3(0.30, 0.19, 0.105), vec3(0.70, 0.51, 0.29), facet);
        outColor = vec4(dirt * fill * soft, rim * vFade * (0.19 + vSeed * 0.18));
    } else if (vKind < 2.5) {
        float mist = exp(-d2 * 3.1) * rim;
        outColor = vec4(fill * vec3(0.76, 0.81, 0.85), mist * vFade * (0.16 + vSeed * 0.09));
    } else if (vKind < 3.5) {
        float angular = 1.0 - smoothstep(0.55, 0.73, max(abs(vCorner.x + vCorner.y * 0.37), abs(vCorner.y)));
        outColor = vec4(mix(vec3(0.22, 0.15, 0.10), vec3(0.64, 0.51, 0.38), step(-0.18, vCorner.y)) * fill,
                        angular * vFade * 0.82);
    } else {
        outColor = vec4(fill * vec3(0.86, 0.91, 0.95), rim * vFade * 0.48);
    }
}
