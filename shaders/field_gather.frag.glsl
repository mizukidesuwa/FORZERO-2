#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uRoof;
layout(set = 2, binding = 1) uniform sampler2D uFloor;

layout(set = 3, binding = 0) uniform FieldGatherUBO {
    vec4 uSun; // xyz = sun dir
    vec4 uKey; // rgb = sun color
    vec4 uSky; // rgb = fillHigh
};

const vec2 kAxes[8] = vec2[8](
    vec2( 1.0,  0.0), vec2( 0.707,  0.707), vec2( 0.0,  1.0), vec2(-0.707,  0.707),
    vec2(-1.0,  0.0), vec2(-0.707, -0.707), vec2( 0.0, -1.0), vec2( 0.707, -0.707)
);

void main() {
    vec4 ground = textureLod(uFloor, vUv, 0.0);
    float base = (ground.a > 0.0) ? ground.a : 0.375;
    vec3 bounce = vec3(0.0);
    float blocked = 0.0;
    vec3 sunDir = uSun.xyz;
    vec3 key = uKey.rgb;
    vec3 sky = uSky.rgb;

    for (int i = 0; i < 8; ++i) {
        vec2 dir = kAxes[i];
        float horizon = 0.0;
        float incidence = max(dot(-dir, sunDir.xz), 0.0);
        for (int j = 0; j < 3; ++j) {
            float r = (j == 0) ? 1.5 : ((j == 1) ? 4.0 : 10.0);
            vec4 hit = textureLod(uRoof, vUv + dir * (r / 256.0), 0.0);
            float height = max(0.0, (hit.a - base) * 128.0 - 0.48);
            float slope = height * inversesqrt(r * r + height * height);
            float cover = slope * slope;
            float visible = max(0.0, cover - horizon);
            vec3 incident = sky * 0.66 + key * (0.12 + 0.72 * incidence);
            bounce += hit.rgb * hit.rgb * incident * (visible / (1.0 + r * 0.08));
            horizon = max(horizon, cover);
        }
        blocked += horizon;
    }
    float shade = blocked * 0.125;
    vec3 soil = ground.rgb * ground.rgb * (sky + key * sunDir.y) * (1.0 - shade);
    outColor = vec4(sqrt(max(vec3(0.0), bounce * 0.125 + 0.12 * soil)), shade);
}
