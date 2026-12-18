#version 450

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 4) in vec4 vShadow;

layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uShadowMap;

layout(set = 3, binding = 0) uniform FragUBO {
    vec4 uEye;        // xyz = eye pos
    vec4 uSun;        // xyz = normalized sun dir
    vec4 uSunColor;   // rgb = direct sun light
    vec4 uFillLow;    // rgb = lower hemisphere fill
    vec4 uFillHigh;   // rgb = upper hemisphere fill
    vec4 uFogColor;   // rgb = fog base color
    vec4 uSunScatter; // rgb = forward fog scatter
    vec4 uParams;     // x = fogDensity, y = wetness, z = exposure, w = materialId
    vec4 uRiderPos;   // xyz = rider pos, w = contactShadowStrength
    vec4 uMatProps;   // x = roughness, y = metallic, z = shadowBias, w = shadowStrength
};

vec3 toLinear(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.2));
}

vec3 tonemap(vec3 c, float exposure) {
    c *= exposure;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}

float sampleShadow(vec4 lightPos, float bias) {
    vec3 ndc = lightPos.xyz / max(lightPos.w, 1e-5);
    vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    float z = ndc.z;
    if (uv.x <= 0.002 || uv.x >= 0.998 || uv.y <= 0.002 || uv.y >= 0.998 || z <= 0.0 || z >= 1.0) {
        return 1.0;
    }
    vec2 texel = 1.15 / vec2(textureSize(uShadowMap, 0));
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            float w = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
            float d = texture(uShadowMap, uv + vec2(float(x), float(y)) * texel).r;
            lit += w * step(z - bias, d);
        }
    }
    float edge = max(abs(ndc.x), abs(ndc.y));
    return mix(lit * 0.0625, 1.0, smoothstep(0.84, 0.996, edge));
}

void main() {
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 sunDir = normalize(uSun.xyz);
    vec3 viewVec = uEye.xyz - vWorld;
    float dist = length(viewVec);
    vec3 viewDir = viewVec / max(dist, 1e-4);

    int matId = int(uParams.w + 0.5);
    float wetness = uParams.y;
    vec3 albedo = toLinear(vColor);

    float rough = 0.78;
    float metallic = 0.0;
    float specBoost = 0.04;

    if (matId == 2) {
        // Road: marked paved strips encode chainage + 1 in vUv.y
        bool markedPaved = vUv.y > 1.0001;
        if (markedPaved) {
            float ax = abs(vUv.x);
            float du = clamp(fwidth(vUv.x), 0.003, 0.05);
            float edgeStripe = smoothstep(0.87 - du, 0.87 + du, ax) * (1.0 - smoothstep(0.955 - du, 0.955 + du, ax));
            float dashCycle = fract((vUv.y - 1.0) / 7.5);
            float centerLine = (1.0 - smoothstep(0.028 - du, 0.028 + du, ax)) * step(dashCycle, 0.40);
            float paint = clamp(edgeStripe + centerLine, 0.0, 1.0);
            albedo = mix(albedo, vec3(0.78, 0.79, 0.80), paint * 0.92);
        }
        albedo *= mix(1.0, 0.62, wetness);
        rough = mix(0.72, 0.18, wetness);
        specBoost = mix(0.04, 0.28, wetness);
    } else if (matId == 4) {
        // Water surface
        float ndv = max(dot(n, viewDir), 0.0);
        float fresnel = 0.08 + 0.42 * pow(1.0 - ndv, 3.5);
        vec3 skyRefl = mix(uFillLow.rgb, uFillHigh.rgb, 0.85) * 1.4;
        albedo = mix(albedo * 0.85, skyRefl, fresnel);
        rough = 0.10;
        specBoost = 0.45;
    } else if (matId == 5) {
        // Rider & bicycle
        rough = 0.45;
        specBoost = 0.12;
    } else if (matId == 6) {
        // External glTF PBR model
        rough = clamp(uMatProps.x, 0.06, 0.98);
        metallic = clamp(uMatProps.y, 0.0, 1.0);
        specBoost = mix(0.08, 0.95, metallic) * mix(1.0, 0.22, rough);
    }

    float ndl = max(dot(n, sunDir), 0.0);
    vec3 hemi = mix(uFillLow.rgb, uFillHigh.rgb, n.y * 0.5 + 0.5);
    vec3 halfVec = normalize(sunDir + viewDir);
    float specPow = mix(8.0, 144.0, 1.0 - rough);
    float specTerm = pow(max(dot(n, halfVec), 0.0), specPow) * specBoost * (0.25 + 0.75 * ndl);

    // Directional shadow map (3x3 tent PCF, slope-scaled bias)
    float shadowVis = 1.0;
    if (matId != 4 && uMatProps.w > 0.001) {
        float slopeBias = uMatProps.z * (1.0 + 1.5 * (1.0 - ndl));
        float rawShadow = sampleShadow(vShadow, slopeBias);
        shadowVis = mix(1.0, rawShadow, uMatProps.w);
    }

    // Subtle ground contact occlusion under the bicycle tyres
    float contactShadow = 1.0;
    if ((matId == 1 || matId == 2) && uRiderPos.w > 0.0) {
        vec2 d = vWorld.xz - uRiderPos.xz;
        float dy = abs(vWorld.y - uRiderPos.y);
        float r2 = dot(d, d);
        float blob = exp(-r2 * 2.2) * smoothstep(0.9, 0.0, dy);
        contactShadow = 1.0 - blob * 0.30 * uRiderPos.w;
    }

    vec3 diffAlbedo = albedo * (1.0 - metallic * 0.82);
    vec3 specColor = (matId == 6) ? mix(vec3(1.0), albedo, metallic) : vec3(1.0);
    vec3 envSpec = vec3(0.0);
    if (matId == 6 && metallic > 0.05) {
        vec3 refl = reflect(-viewDir, n);
        vec3 envCol = mix(uFillLow.rgb, uFillHigh.rgb, clamp(refl.y * 0.5 + 0.5, 0.0, 1.0)) * 1.85;
        float fres = mix(0.25, 1.0, pow(1.0 - max(dot(n, viewDir), 0.0), 3.0));
        envSpec = envCol * albedo * metallic * (1.0 - rough) * fres;
    }

    vec3 ambient = diffAlbedo * hemi * 1.15 + envSpec;
    vec3 direct = (diffAlbedo * uSunColor.rgb * ndl * 0.58 + uSunColor.rgb * specColor * specTerm) * shadowVis;
    vec3 lit = (ambient + direct) * contactShadow;

    // Atmospheric distance fog
    float optical = max(0.0, dist - 24.0) * uParams.x;
    float haze = min(0.92, 1.0 - exp(-optical * 1.45));
    float forwardSun = max(dot(-viewDir, sunDir), 0.0);
    vec3 fogCol = mix(uFogColor.rgb, uSunScatter.rgb, pow(forwardSun, 5.0) * 0.45);
    vec3 finalCol = mix(lit, fogCol, haze);

    outColor = vec4(tonemap(finalCol, uParams.z), 1.0);
}
