#version 450

layout(location = 0) in vec2 vRay;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uCloudDensity;

layout(set = 3, binding = 0) uniform SkyUBO {
    vec4 uForward;     // xyz = camera forward, w = mirror (1 or 0)
    vec4 uRight;       // xyz = camera right
    vec4 uUp;          // xyz = camera up
    vec4 uSun;         // xyz = sun dir
    vec4 uSkyLow;      // rgb = horizon sky
    vec4 uSkyHigh;     // rgb = zenith sky
    vec4 uCloudColor;  // rgb = cloud deck / overcast color
    vec4 uSunGlow;     // rgb = solar aura
    vec4 uParams;      // x = tanHalfFovX, y = tanHalfFovY, z = storm, w = timeSec
    vec4 uParams2;     // x = cloudAlpha, y = noon, z = daylight (1 or 0), w = unused
    vec4 uCloudDomain; // xy = min, zw = span
};

void main() {
    vec3 ray = normalize(uForward.xyz + uRight.xyz * vRay.x * uParams.x + uUp.xyz * vRay.y * uParams.y);
    if (uForward.w > 0.5) ray.y = -ray.y;
    float above = clamp(ray.y, 0.0, 1.0);
    vec3 sunDir = normalize(uSun.xyz);
    float sunlight = max(dot(ray, sunDir), 0.0);

    // FORZERO-6 SKYLIGHT linear HDR sky (shaders.js:866-917)
    vec3 air = mix(uSkyHigh.rgb, uSkyLow.rgb, exp2(-above * 14.4));
    float aura = 0.54 * pow(sunlight, 7.0) + 1.21 * pow(sunlight, 58.0);
    vec3 noon = air + uSunGlow.rgb * (aura + 5.0 * smoothstep(0.9982, 0.9996, sunlight));

    bool isDaylight = (uParams2.z > 0.5);
    float uNoon = uParams2.y;
    float uStorm = uParams.z;
    float uTime = uParams.w;
    float uCloudAlpha = uParams2.x;

    if (isDaylight && uNoon >= 0.9999) {
        outColor = vec4(noon, 1.0);
        return;
    }

    if (uStorm > 0.001) {
        float wind = sin(uTime * 0.033) * 0.014;
        float edge = above + wind + 0.053 * ray.x - 0.031 * ray.z;
        float bank = smoothstep(0.035, 0.162, edge);
        vec3 horizon = mix(uSkyLow.rgb, uCloudColor.rgb, smoothstep(0.0, 0.112, above));
        vec3 overcast = mix(uCloudColor.rgb * 0.64, uSkyHigh.rgb, smoothstep(0.045, 0.46, above));
        vec3 light = uSunGlow.rgb * (0.38 * pow(sunlight, 5.0) + 0.14 * exp2(-abs(edge - 0.06) * 25.0));
        outColor = vec4(mix(noon, mix(horizon, overcast, bank) + light, uStorm), 1.0);
        return;
    }

    vec3 sky = mix(uSkyLow.rgb, uSkyHigh.rgb, pow(above, 0.385));
    sky += uSunGlow.rgb * pow(sunlight, 7.0);
    sky += uSunGlow.rgb * 0.75 * pow(sunlight, 45.0);
    float glint = smoothstep(0.9974, 0.9991, sunlight);
    sky = mix(sky, vec3(2.9, 2.5, 1.8), glint * clamp(uSunGlow.r * 2.2, 0.0, 1.0));

    if (above > 0.02) {
        vec2 cloud = ray.xz / (above + 0.115) * vec2(1.61, 2.24) + vec2(8.9, 3.1);
        cloud += vec2(0.83 * sin(uTime * 0.014), 0.68 * sin(uTime * 0.009));
        vec2 sunStep = sunDir.xz * 0.14;
        float f = texture(uCloudDensity, (cloud - uCloudDomain.xy) / uCloudDomain.zw).r;
        float fSun = texture(uCloudDensity, (cloud + sunStep - uCloudDomain.xy) / uCloudDomain.zw).r;
        float wisp = smoothstep(0.505, 0.656, f) * smoothstep(0.02, 0.14, above);
        float cloudShade = clamp(0.66 + (f - fSun) * 4.35, 0.12, 1.06);
        vec3 cloudTone = mix(uSkyLow.rgb * 0.76, uCloudColor.rgb, cloudShade);
        cloudTone += uSunGlow.rgb * pow(sunlight, 5.0) * (1.0 - wisp) * 1.3;
        float scatter = clamp(0.52 + 5.1 * (f - fSun), 0.0, 1.0);
        cloudTone += uSunGlow.rgb * pow(sunlight, 3.0) * scatter * scatter * 0.46;
        sky = mix(sky, cloudTone, wisp * uCloudAlpha);
    }

    sky = mix(sky, noon, uNoon);
    outColor = vec4(sky, 1.0);
}
