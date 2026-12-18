#version 450

layout(location = 0) in vec2 vRay;
layout(location = 0) out vec4 outColor;

layout(set = 3, binding = 0) uniform SkyUBO {
    vec4 uForward;    // xyz = camera forward
    vec4 uRight;      // xyz = camera right
    vec4 uUp;         // xyz = camera up
    vec4 uSun;        // xyz = sun dir
    vec4 uSkyLow;     // rgb = horizon sky
    vec4 uSkyHigh;    // rgb = zenith sky
    vec4 uCloudColor; // rgb = storm cloud deck
    vec4 uSunGlow;    // rgb = solar aura
    vec4 uParams;     // x = tanHalfFovX, y = tanHalfFovY, z = storm, w = timeSec
};

void main() {
    vec3 ray = normalize(uForward.xyz + uRight.xyz * vRay.x * uParams.x + uUp.xyz * vRay.y * uParams.y);
    float above = clamp(ray.y, 0.0, 1.0);
    float sunlight = max(dot(ray, normalize(uSun.xyz)), 0.0);

    // FORZERO-6 SKYLIGHT linear HDR sky (tone-mapped later in post.frag.glsl)
    vec3 air = mix(uSkyHigh.rgb, uSkyLow.rgb, exp2(-above * 14.4));
    float aura = 0.54 * pow(sunlight, 7.0) + 1.21 * pow(sunlight, 58.0);
    vec3 noon = air + uSunGlow.rgb * (aura + 5.0 * smoothstep(0.9982, 0.9996, sunlight));

    if (uParams.z > 0.001) {
        float wind = sin(uParams.w * 0.033) * 0.014;
        float edge = above + wind + 0.053 * ray.x - 0.031 * ray.z;
        float bank = smoothstep(0.035, 0.162, edge);
        vec3 horizon = mix(uSkyLow.rgb, uCloudColor.rgb, smoothstep(0.0, 0.112, above));
        vec3 overcast = mix(uCloudColor.rgb * 0.64, uSkyHigh.rgb, smoothstep(0.045, 0.46, above));
        vec3 light = uSunGlow.rgb * (0.38 * pow(sunlight, 5.0) + 0.14 * exp2(-abs(edge - 0.06) * 25.0));
        outColor = vec4(mix(noon, mix(horizon, overcast, bank) + light, uParams.z), 1.0);
        return;
    }

    outColor = vec4(noon, 1.0);
}
