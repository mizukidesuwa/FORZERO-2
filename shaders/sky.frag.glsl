#version 450

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;

layout(set = 3, binding = 0) uniform SkyUBO {
    vec4 uForward;   // xyz = camera forward (-back)
    vec4 uRight;     // xyz = camera right
    vec4 uUp;        // xyz = camera up
    vec4 uSun;       // xyz = normalized sun dir
    vec4 uSkyLow;    // rgb = horizon sky
    vec4 uSkyHigh;   // rgb = zenith sky
    vec4 uSunGlow;   // rgb = sun glow tint
    vec4 uParams;    // x = tanHalfFovX, y = tanHalfFovY, z = exposure, w = wetness
};

vec3 tonemap(vec3 c, float exposure) {
    c *= exposure;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}

void main() {
    vec3 dir = normalize(uForward.xyz + vNdc.x * uParams.x * uRight.xyz + vNdc.y * uParams.y * uUp.xyz);
    float h = clamp(dir.y, 0.0, 1.0);
    vec3 sky = mix(uSkyLow.rgb, uSkyHigh.rgb, pow(h, 0.58));

    float sunDot = max(dot(dir, normalize(uSun.xyz)), 0.0);
    float glow = pow(sunDot, 12.0) * 0.45 + pow(sunDot, 180.0) * 1.4;
    sky += uSunGlow.rgb * glow * (1.0 - 0.75 * uParams.w);

    outColor = vec4(tonemap(sky, uParams.z), 1.0);
}
