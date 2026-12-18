#version 450

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 4) in vec4 vShadow;

layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uShadowMap;
layout(set = 2, binding = 1) uniform sampler2D uWetScene;

layout(set = 3, binding = 0) uniform FragUBO {
    mat4 uVp;
    vec4 uEye;          // xyz = eye pos, w = timeSec
    vec4 uSun;          // xyz = normalized sun dir, w = isDaylight (1 day / 0 rain)
    vec4 uSunColor;     // rgb = direct sun light (linear HDR)
    vec4 uFillLow;      // rgb = lower hemisphere fill
    vec4 uFillHigh;     // rgb = upper hemisphere fill
    vec4 uFogColor;     // rgb = fog base color, w = fogHeight
    vec4 uSunScatter;   // rgb = forward fog scatter, w = hasWetScene (1 or 0)
    vec4 uParams;       // x = fogDensity, y = wetness, z = unused, w = materialId
    vec4 uRiderPos;     // xyz = rider pos, w = contactShadowStrength
    vec4 uRiderFwd;     // xyz = rider forward dir, w = 0
    vec4 uMatProps;     // x = roughness, y = metallic, z = shadowBias, w = shadowStrength
    vec4 uLightSite[6]; // xyz = local light world pos
    vec4 uLightRgb[6];  // rgb = local light HDR radiance
    vec4 uStreetBounds; // xy = minXZ, zw = maxXZ
    vec4 uLightMeta;    // x = streetCount
    vec4 uPaintTint;    // xyz = sRGB target paint, w = strength (0 or 1)
};

vec3 toLinear(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.2));
}

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i), hash21(i + vec2(1.0, 0.0)), s.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), s.x),
        s.y);
}

float ggxSpec(vec3 n, vec3 v, vec3 l, float rough, float f0) {
    vec3 h = normalize(l + v);
    float NdotL = max(dot(n, l), 0.0);
    float NdotV = max(dot(n, v), 0.001);
    float NdotH = max(dot(n, h), 0.0);
    float VdotH = max(dot(v, h), 0.0);
    float a = max(rough * rough, 0.01);
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (3.14159265 * denom * denom);
    float k = (rough + 1.0);
    k = (k * k) * 0.125;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
    float F = f0 + (1.0 - f0) * pow(1.0 - VdotH, 5.0);
    return min((D * G * F) / max(4.0 * NdotV * NdotL, 0.001), 3.0) * NdotL;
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

vec3 streetLightAt(vec3 world, vec3 normal) {
    int count = int(uLightMeta.x + 0.5);
    if (count <= 0) return vec3(0.0);
    if (any(lessThan(world.xz, uStreetBounds.xy)) || any(greaterThan(world.xz, uStreetBounds.zw))) {
        return vec3(0.0);
    }
    const float radiusSquared = 90.25; // 9.5^2
    vec3 acc = vec3(0.0);
    for (int i = 0; i < count; ++i) {
        vec3 delta = uLightSite[i].xyz - world;
        float d2 = dot(delta, delta);
        if (d2 >= radiusSquared) continue;
        float facing = max(dot(normal, delta) * inversesqrt(max(d2, 0.01)), 0.0);
        float fall = 1.0 - d2 / radiusSquared;
        acc += uLightRgb[i].rgb * (0.18 + 0.82 * facing) * fall * fall / (1.0 + 0.075 * d2);
    }
    return acc;
}

vec3 applyFog(vec3 color, vec3 viewDir, vec3 sunDir) {
    vec3 delta = vWorld - uEye.xyz;
    float d = length(delta.xz) + abs(delta.y) * 0.20;
    float wetness = uParams.y;
    float air = exp2(-max(0.0, vWorld.y + uEye.y - 3.0) * (0.34 * uFogColor.w));
    float optical = max(0.0, d - mix(24.0, 16.0, wetness)) * uParams.x;
    float haze = min(0.943, 1.0 - exp2(-optical * (0.85 + 1.11 * air)));
    float forward = max(dot(-viewDir, sunDir), 0.0);
    float beam = forward * forward;
    float sunAlign = beam * beam * forward;
    vec3 fogColor = mix(uFogColor.rgb, uSunScatter.rgb, sunAlign * 0.54);
    fogColor *= 0.92 + 0.18 * air;

    float band = exp2(-abs(delta.y) * 0.061);
    haze = min(0.94, haze * (0.73 + 0.23 * band));
    fogColor *= mix(vec3(0.66, 0.82, 1.04), vec3(1.19, 1.07, 0.99), band);
    float farHaze = smoothstep(160.0, 610.0, d);
    float mist = exp2(-abs(delta.y + 3.0) * mix(0.125, 0.017, farHaze));
    fogColor += wetness * mist * mix(1.0, 0.56, farHaze) * vec3(0.25, 0.146, 0.079);
    haze *= mix(1.0, 0.76 + 0.24 * mist, wetness);

    if (uSun.w > 0.5) {
        float distanceAir = 1.0 - exp2(-max(0.0, d - 38.0) * 0.0034);
        haze = min(0.86, max(haze, distanceAir));
        fogColor = mix(
            vec3(0.164, 0.317, 0.531),
            uFogColor.rgb + 0.09 * uSunScatter.rgb,
            smoothstep(58.0, 320.0, d) * 0.44 + sunAlign * 0.42);
    }
    return mix(color, fogColor, haze);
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
    float timeSec = uEye.w;
    bool isDaylight = uSun.w > 0.5;
    vec3 color = toLinear(vColor);

    if (matId == 5 && uPaintTint.w > 0.5) {
        float dTeal = length(vColor - vec3(0.161, 0.455, 0.427));
        float paintMask = 1.0 - smoothstep(0.14, 0.32, dTeal);
        if (paintMask > 0.001) {
            float baseLuma = max(dot(vColor, vec3(0.299, 0.587, 0.114)), 0.05);
            float refLuma = dot(vec3(0.161, 0.455, 0.427), vec3(0.299, 0.587, 0.114));
            float shadeRatio = clamp(baseLuma / refLuma, 0.65, 1.35);
            vec3 repainted = toLinear(clamp(uPaintTint.rgb * shadeRatio, 0.0, 1.0));
            color = mix(color, repainted, paintMask);
        }
    }

    float ndl = max(dot(n, sunDir), 0.0);

    // Distant ridgelines (matId == 7) - unshadowed horizon silhouettes melted into fog
    if (matId == 7) {
        vec3 hemiR = mix(uFillLow.rgb, uFillHigh.rgb, n.y * 0.5 + 0.5);
        vec3 litR = color * (hemiR * 1.15 + uSunColor.rgb * ndl * 0.35);
        outColor = vec4(applyFog(litR, viewDir, sunDir), 1.0);
        return;
    }

    // Translucent holographic ghost rider/bike (matId == 8)
    if (matId == 8) {
        float rimG = pow(1.0 - max(abs(dot(n, viewDir)), 0.0), 2.2);
        vec3 ghostCol = mix(vec3(0.18, 0.78, 0.96), vec3(0.62, 1.0, 1.0), rimG) * 1.35;
        outColor = vec4(applyFog(ghostCol, viewDir, sunDir), mix(0.28, 0.72, rimG));
        return;
    }

    // Emissive 3D route checkpoint gates (matId == 9)
    if (matId == 9) {
        float shadeG = 0.80 + 0.20 * max(n.y, 0.0);
        vec3 gateCol = vColor * 1.55 * shadeG;
        outColor = vec4(applyFog(gateCol, viewDir, sunDir), 0.74);
        return;
    }

    // Directional shadow (3x3 tent PCF; overcast rain softens shadows per FORZERO-6)
    float shadow = 1.0;
    if (matId != 4 && uMatProps.w > 0.001) {
        float slopeBias = uMatProps.z * (1.0 + 1.5 * (1.0 - ndl));
        float rawShadow = sampleShadow(vShadow, slopeBias);
        shadow = mix(rawShadow, 0.76, 0.78 * wetness);
        shadow = mix(1.0, shadow, uMatProps.w);
    }

    // Water surface (matId == 4)
    if (matId == 4) {
        float ripple = sin(dot(vWorld.xz, vec2(2.35, 3.85)) - 2.4 * timeSec);
        float ripple2 = sin(dot(vWorld.xz, vec2(-0.72, 5.95)) + 1.75 * timeSec);
        float broad = sin(dot(vWorld.xz, vec2(0.37, 0.79)) - 0.55 * timeSec);
        vec3 surface = normalize(vec3(0.013 * ripple + 0.008 * broad, 1.0, 0.014 * ripple2 - 0.009 * ripple));
        float bank = clamp(length(vUv), 0.0, 1.0);
        float shore = smoothstep(0.46, 0.98, bank + 0.028 * broad);
        vec3 deep = vec3(0.016, 0.174, 0.288);
        vec3 shallow = vec3(0.078, 0.40, 0.318);
        vec3 waterBase = mix(deep, shallow, shore);
        vec3 reflected = mix(uFillLow.rgb, uFillHigh.rgb, 0.78) * 1.65;
        float NdotV = max(dot(surface, viewDir), 0.0);
        float fresnel = 0.08 + 0.36 * pow(1.0 - NdotV, 3.6);
        float shimmer = pow(max(dot(reflect(-sunDir, surface), viewDir), 0.0), 150.0);
        float ambient = clamp(uFillHigh.g * 1.55 + uSunColor.g * 0.23, 0.14, 1.0);
        float lakeTone = ambient * mix(1.0, 0.85, wetness);
        vec3 lake = mix(waterBase * lakeTone, reflected * vec3(0.76, 0.92, 0.98) * mix(1.0, 0.76, wetness), fresnel)
                  + uSunColor.rgb * shimmer * 1.10 * (0.35 + 0.65 * shadow);
        lake *= 0.85 + 0.15 * shadow;
        outColor = vec4(applyFog(lake, viewDir, sunDir), 1.0);
        return;
    }

    float rough = 0.72;
    float f0 = 0.03;
    float metallic = 0.0;
    bool allowSpec = false;
    vec3 specLight = vec3(0.0);

    // Terrain slopes -> granite rock planes (matId == 1)
    if (matId == 1 && n.y < 0.78) {
        float altitude = smoothstep(0.0, 90.0, vWorld.y);
        vec3 rock = mix(vec3(0.155, 0.155, 0.176), vec3(0.304, 0.289, 0.273), altitude * 0.55 + 0.45 * max(0.0, n.y));
        color = mix(color, rock, 1.0 - smoothstep(0.56, 0.78, n.y));
    }

    // Road surface (matId == 2)
    if (matId == 2) {
        bool markedPaved = vUv.y > 1.0001;
        bool hasRoadUv = markedPaved || vUv.y < -0.5;
        float absU = abs(vUv.x);
        float du = clamp(fwidth(vUv.x), 0.002, 0.04);
        float dv = clamp(fwidth(vUv.y), 0.002, 0.15);
        float grain = noise2(vWorld.xz * 1.6);
        float trackOffset = (absU - 0.42) / 0.18;
        float trackBand = exp(-trackOffset * trackOffset);

        color = max(color, vec3(0.115, 0.122, 0.140));

        if (hasRoadUv) {
            float roadEdge = smoothstep(0.89, 1.01, absU);
            color *= 1.0 - trackBand * 0.085;
            color = mix(color, vec3(0.212, 0.170, 0.115), roadEdge * (0.35 + 0.25 * grain));
            if (markedPaved) {
                float seam = abs(fract(vUv.y / 1.35) - 0.5);
                float joint = 1.0 - smoothstep(0.012, 0.012 + dv, seam);
                color *= 1.0 + smoothstep(0.93, 0.98, absU) * (0.23 - joint * 0.57);
            }
        }

        if (wetness > 0.01) {
            float shoulder = hasRoadUv ? smoothstep(0.60, 0.95, absU) : 0.0;
            float wetTrack = hasRoadUv ? (0.30 + 0.38 * trackBand + 0.24 * shoulder) : 0.53;
            color *= mix(1.0, 0.46 * 0.97, wetness);
            rough = mix(0.74, 0.24, wetness * (0.35 + 0.65 * wetTrack));
            f0 = mix(0.025, 0.048, wetness);
            allowSpec = true;

            float NdotV = max(dot(n, viewDir), 0.0);
            float fres = 0.03 + 0.34 * pow(1.0 - NdotV, 3.8);
            vec3 wetSky = mix(uFillLow.rgb * 1.2, uFillHigh.rgb * 1.38, smoothstep(0.15, 0.85, 1.0 - NdotV));
            vec3 ray = reflect(-viewDir, n);
            vec3 horizon = wetSky * vec3(1.43, 1.57, 1.78);
            color *= (0.72 - 0.26 * wetTrack);

            if (uSunScatter.w > 0.5) {
                vec4 clip = uVp * vec4(ray, 0.0);
                if (clip.w > 0.001) {
                    vec2 st = vec2(clip.x / clip.w * 0.5 + 0.5, 0.5 - clip.y / clip.w * 0.5);
                    vec2 edge = min(st, 1.0 - st);
                    vec2 smear = vec2(0.0, 0.009 + 0.012 * (1.0 - wetTrack));
                    vec3 env = textureLod(uWetScene, st, 0.0).rgb * 0.5
                             + 0.25 * (textureLod(uWetScene, st - smear, 0.0).rgb
                                     + textureLod(uWetScene, st + smear, 0.0).rgb);
                    env = min(env, vec3(1.0));
                    float mask = smoothstep(0.0, 0.10, min(edge.x, edge.y));
                    horizon = mix(horizon, env * 1.46, mask * 0.82);
                    fres += 0.09 * wetTrack * (1.0 - NdotV);
                    fres *= 1.0 - 0.35 * smoothstep(0.24, 0.60, NdotV);
                }
            }
            float nearFilm = 1.0 - smoothstep(14.0, 52.0, dist);
            wetSky = mix(wetSky, horizon, 0.40 + 0.50 * nearFilm);
            fres *= 0.56 + 0.40 * nearFilm;
            specLight += wetSky * fres * (0.35 + 0.65 * wetTrack) * wetness;

            // Warm vertical streetlamp reflection streaks on wet asphalt (FORZERO-6 shaders.js)
            int sCount = int(uLightMeta.x + 0.5);
            for (int i = 0; i < sCount; ++i) {
                vec3 delta = uLightSite[i].xyz - vWorld;
                float d2 = dot(delta, delta);
                if (d2 > 480.0) continue;
                vec3 err = ray - delta * inversesqrt(max(0.01, d2));
                float line = dot(err.xz, err.xz) * 720.0 + err.y * err.y * 32.0;
                specLight += uLightRgb[i].rgb * (0.38 * exp2(-line) / (1.0 + 0.022 * d2)) * wetness;
            }
        }

        if (markedPaved) {
            float edgeDist = abs(absU - 0.875);
            float edgeMask = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, edgeDist);
            float centerW = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, absU);
            float dashP = fract((vUv.y - 1.0) / 5.6);
            float dashLen = smoothstep(0.0, 0.02 + dv * 0.25, dashP) * (1.0 - smoothstep(0.39, 0.41 + dv * 0.25, dashP));
            float dashDistFade = 1.0 - smoothstep(48.0, 96.0, dist);
            float centerMask = centerW * dashLen * dashDistFade;
            float wear = 0.86 + 0.14 * grain;
            float dampStripe = mix(1.0, 0.72, wetness);
            color = mix(color, vec3(0.74, 0.78, 0.75) * wear * dampStripe, edgeMask * 0.88);
            color = mix(color, vec3(0.76, 0.72, 0.58) * wear * dampStripe, centerMask * 0.90);
        }
    } else if (matId == 5) {
        rough = 0.45;
        f0 = 0.04;
        allowSpec = true;
    } else if (matId == 6) {
        rough = clamp(uMatProps.x, 0.06, 0.98);
        metallic = clamp(uMatProps.y, 0.0, 1.0);
        f0 = mix(0.04, 0.85, metallic);
        allowSpec = true;
    }

    vec3 hemi = mix(uFillLow.rgb, uFillHigh.rgb, n.y * 0.5 + 0.5);
    vec3 light = hemi * 1.28 + uSunColor.rgb * ndl * 0.58 * shadow + streetLightAt(vWorld, n);

    bool isFoliage = (matId == 3);
    if (isFoliage) {
        float sss = pow(clamp(dot(viewDir, -sunDir), 0.0, 1.0), 3.0) * (0.30 + 0.70 * shadow);
        float leafEdge = 1.0 - abs(dot(n, viewDir));
        light += uSunColor.rgb * vec3(1.22, 1.08, 0.58) * sss * (0.12 + 0.40 * leafEdge);
        light += uFillHigh.rgb * leafEdge * leafEdge * 0.19;
        float crown = max(n.y, 0.0);
        float rimSun = max(dot(n, sunDir) * 0.72 + 0.28, 0.0) * leafEdge;
        light += vec3(1.0, 0.84, 0.33) * uSunColor.rgb * (0.12 * crown + 0.35 * rimSun * rimSun) * shadow;
        light *= mix(vec3(0.84, 0.94, 1.05), vec3(1.06, 1.0, 0.91), crown);
        light *= mix(vec3(0.64, 0.79, 0.90), vec3(1.26, 1.23, 0.94), smoothstep(-0.33, 0.9, n.y));
        light += uFillHigh.rgb * vec3(0.29, 0.36, 0.09) * smoothstep(0.1, 1.0, n.y);
    }

    // Elliptical bicycle + tyre contact occlusion
    if ((matId == 1 || matId == 2) && uRiderPos.w > 0.0) {
        vec2 rel = vWorld.xz - uRiderPos.xz;
        float dy = abs(vWorld.y - uRiderPos.y);
        if (dot(rel, rel) < 4.5 && dy < 1.0) {
            vec2 fwd = normalize(length(uRiderFwd.xz) > 1e-4 ? uRiderFwd.xz : vec2(1.0, 0.0));
            vec2 right = vec2(-fwd.y, fwd.x);
            float ax = dot(rel, fwd);
            float az = dot(rel, right);
            float bikeOcc = exp(-(ax * ax) / (0.68 * 0.68) - (az * az) / (0.28 * 0.28));
            float tireOcc = exp(-(ax * ax) / (0.54 * 0.54) - (az * az) / (0.11 * 0.11));
            float axle = abs(ax) - 0.54;
            tireOcc = max(tireOcc, exp(-axle * axle * 21.0 - az * az * 74.0));
            float contact = clamp(bikeOcc * 0.45 + tireOcc * 0.55, 0.0, 1.0) * (1.0 - smoothstep(0.35, 0.95, dy));
            float contactStrength = isDaylight ? 0.70 : mix(0.40, 0.78, wetness);
            light *= 1.0 - clamp(contact * contactStrength, 0.0, 0.72);
            specLight *= 1.0 - clamp(contact * 0.88, 0.0, 0.88);
        }
    }

    float specAmt = allowSpec ? ggxSpec(n, viewDir, sunDir, rough, f0) * shadow : 0.0;
    vec3 diffColor = color * (1.0 - metallic * 0.82);
    vec3 specTint = (matId == 6) ? mix(vec3(1.0), color, metallic) : vec3(1.0);
    if (matId == 6 && metallic > 0.05) {
        vec3 refl = reflect(-viewDir, n);
        vec3 envCol = mix(uFillLow.rgb, uFillHigh.rgb, clamp(refl.y * 0.5 + 0.5, 0.0, 1.0)) * 2.2;
        float fres = mix(0.25, 1.0, pow(1.0 - max(dot(n, viewDir), 0.0), 3.0));
        specLight += envCol * color * metallic * (1.0 - rough) * fres;
    }

    float rim = (!isFoliage && (matId == 0 || matId == 5)) ? pow(1.0 - max(dot(n, viewDir), 0.0), 3.8) * 0.11 : 0.0;
    vec3 shaded = diffColor * light + uSunColor.rgb * specTint * specAmt + specLight + uFillHigh.rgb * rim;

    if (matId == 1 || isFoliage) {
        shaded *= mix(vec3(1.0), vec3(0.58, 0.74, 0.95), wetness);
    }

    outColor = vec4(applyFog(shaded, viewDir, sunDir), 1.0);
}
