#version 450

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 3, binding = 0) uniform PuddleFragUBO {
    vec4 uEye;        // xyz = eye, w = timeSec
    vec4 uSun;        // xyz = sun dir, w = current rain intensity
    vec4 uFillLow;    // rgb = fillLow, w = fogDensity
    vec4 uFillHigh;   // rgb = fillHigh, w = wetness
    vec4 uFogColor;   // rgb = fogColor, w = fogHeight
    vec4 uSunScatter; // rgb = sunScatter, w = surface response
};

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

void main() {
    // A shallow rim drains before the centre. Leave full pools unchanged.
    float retreat = uSunScatter.w * (1.0 - smoothstep(.10, .96, uFillHigh.w));
    float radial = length(vUv) * (1.0 + .55 * retreat);
    float edgeWave = 0.5 + 0.5 * sin(vWorld.x * 2.3 + vWorld.z * 1.7) * cos(vWorld.x * 1.1 - vWorld.z * 2.9);
    float outerFade = 1.0 - smoothstep(0.74, 1.08, radial);
    if (outerFade <= 0.002) discard;
    float coreRadial = radial + 0.12 * (edgeWave - 0.5);

    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(uEye.xyz - vWorld);
    float dist = length(vWorld - uEye.xyz);
    float ringSignal = 0.0;
    float timeSec = uEye.w;
    if (uSun.w > .001 && dist < 36.0) {
        vec2 cell = floor(vWorld.xz * 2.5);
        vec2 local = fract(vWorld.xz * 2.5) - 0.5;
        float phase = fract(timeSec * 1.45 + hash(cell));
        float d = length(local);
        float ring = sin((d - phase * 0.42) * 38.0) * exp(-d * 9.5) * (1.0 - phase) * (1.0 - smoothstep(18.0, 36.0, dist));
        float waterMask = 1.0 - smoothstep(0.70, 0.96, radial);
        ringSignal = ring * waterMask * uSun.w;
        n = normalize(n + vec3(local.x * ringSignal * 0.14, 0.0, local.y * ringSignal * 0.14));
    }

    float NdotV = max(dot(n, viewDir), 0.0);
    float fresnel = 0.14 + 0.48 * pow(1.0 - NdotV, 3.2);
    vec3 skyRefl = mix(uFillLow.rgb * 0.92, uFillHigh.rgb * 1.15, smoothstep(0.10, 0.85, 1.0 - NdotV));
    float dampRim = smoothstep(0.44, 0.74, radial);
    vec3 dampColor = vec3(0.025, 0.029, 0.032);
    vec3 dampSurface = mix(dampColor, skyRefl * (0.50 + 0.25 * edgeWave), fresnel * 0.55);
    float waterCore = 1.0 - smoothstep(0.48, 0.78, coreRadial);
    vec3 puddleTint = pow(max(vColor, vec3(0.0)), vec3(2.2)) * mix(0.28, 0.42, waterCore);
    vec3 surface = mix(puddleTint, skyRefl, fresnel) + vec3(0.06, 0.075, 0.085) * max(ringSignal, 0.0);
    vec3 finalRgb = mix(dampSurface, surface, waterCore);

    float dXZ = length(vWorld.xz - uEye.xz) + abs(vWorld.y - uEye.y) * 0.20;
    float haze = clamp(1.0 - exp(-max(0.0, dXZ - 22.0) * uFillLow.w), 0.0, 0.95);
    float sunAlign = pow(max(dot(normalize(vWorld - uEye.xyz), normalize(uSun.xyz)), 0.0), 5.0);
    vec3 fogCol = mix(uFogColor.rgb, uSunScatter.rgb, sunAlign * 0.48);
    finalRgb = mix(finalRgb, fogCol, haze);

    float alpha = clamp(waterCore * (0.14 + fresnel * 0.22) + dampRim * 0.16, 0.0, 0.32) * outerFade * (1.0 - haze * 0.65);
    outColor = vec4(finalRgb, alpha * smoothstep(.10,.76,uFillHigh.w));
}
