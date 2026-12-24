import { volumeSampling } from './radiance-volume.js';
import { fieldSampling } from './lighting-field.js';
import { frontageMaterial, streetDetail } from '../data/map-assets.js';
import { WATER_Y } from '../core/math.js';
import { frontageShader } from './frontage-material.js';
import { LOCAL_LIGHT_FRAGMENT } from './local-lights.js';
import { groundNoiseShader, terrainFieldShader } from './terrain-field.js';

export const VERTEX = `#version 300 es
precision highp float;
${import.meta.forzeroSix ? volumeSampling : ''}
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUv;
#ifdef LABELS
layout(location = 4) in vec4 aLabel;
flat out vec4 vLabel;
#endif
#ifdef TRAFFIC_INSTANCES
uniform mat4 uVehicles[32];
#ifdef MULTI_TRAFFIC
uniform int uFirst[32];
#else
uniform int uFirst;
#endif
flat out float vTrafficOpacity;
flat out float vDetail;
#elif defined(PROP_INSTANCES)
flat out float vPropFoliage;
flat out float vCoverage;
uniform vec2 uPropFade;
#endif
uniform mat4 uVp, uModel, uLight, uNearLight;
uniform vec3 uEye;
uniform float uTime;
out vec3 vWorld, vNormal, vColor;
out vec2 vUv;
flat out float vWallSeed;
uniform ivec2 uLayers;
flat out float vLayer;
out vec4 vShadow, vNearShadow;
void main() {
#ifdef STATIC_SCENE
  vec3 pos = aPosition;
#ifdef FOLIAGE_PASS
  float sway = sin(uTime * 1.85 + pos.x * 0.42 + pos.z * 0.37)
             + 0.45 * cos(uTime * 3.05 + pos.x * 1.15 - pos.z * 0.85);
  pos += vec3(0.028, 0.006, 0.018) * sway;
#endif
  vec4 world = vec4(pos, 1.0);
  vNormal = aNormal;
  vColor = aColor.rgb;
#elif defined(TRAFFIC_INSTANCES)
#ifdef MULTI_TRAFFIC
  mat4 aTrafficModel = uVehicles[uFirst[gl_DrawID]+gl_InstanceID];
#else
  mat4 aTrafficModel = uVehicles[uFirst+gl_InstanceID];
#endif
  vTrafficOpacity = aTrafficModel[0].w;
  vDetail = aTrafficModel[1].w;
  aTrafficModel[0].w = 0.0;
  aTrafficModel[1].w = 0.0;
  vec4 world = aTrafficModel * vec4(aPosition, 1.0);
  vNormal = mat3(aTrafficModel) * aNormal;
  vColor = aColor.rgb;
#elif defined(PROP_INSTANCES)
  int id = 2 * (PROP_BASE + gl_InstanceID);
  vec4 aPropPos = transforms[id], aPropMeta = transforms[id+1];
  float c = cos(aPropMeta.x);
  float s = sin(aPropMeta.x);
  vec3 localPos = aPosition * aPropPos.w;
  float kind = aPropMeta.w;
  if (kind == 1.0) {
    float gust = sin(uTime * 2.1 + aPropMeta.y + aPropPos.x * 0.31)
               + 0.4 * cos(uTime * 3.6 + aPropMeta.y * 1.7);
    float hWeight = clamp(aPosition.y * 1.4, 0.0, 1.0);
    localPos.x += gust * 0.030 * hWeight * aPropPos.w;
    localPos.z += gust * 0.018 * hWeight * aPropPos.w;
  }
  vec3 rotatedPos = vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
  vec4 world = vec4(aPropPos.xyz + rotatedPos, 1.0);
  // All vertices of an instance share the same coverage. Towers and the
  // distant avenue canopy survive all the way to the edge of the map.
  float d = length(aPropPos.xz-uEye.xz);
  vCoverage = 1.0;
  if (kind <= 1.0) vCoverage = 1.0 - smoothstep(uPropFade.x,uPropFade.y,d);
  if (kind == 2.0) vCoverage = 1.0 - smoothstep(${streetDetail.furniture[0]}.0,${streetDetail.furniture[1]}.0,d);
  if (kind == 3.0 || kind == 4.0) {
    float t = smoothstep(${streetDetail.canopy[0]}.0,${streetDetail.canopy[1]}.0,d);
    vCoverage = kind == 3.0 ? 1.0-t : -t;
  }
  vNormal = vec3(aNormal.x * c - aNormal.z * s, aNormal.y, aNormal.x * s + aNormal.z * c);
  vColor = aColor.rgb * aPropMeta.z;
  vPropFoliage = kind == 1.0 || ((kind == 3.0 || kind == 4.0) && aColor.g > aColor.r) ? 1.0 : 0.0;
#else
  vec4 world = uModel * vec4(aPosition, 1.0);
  vNormal = mat3(uModel) * aNormal;
  vColor = aColor.rgb;
#endif
  vWorld = world.xyz;
#ifdef LABELS
  vLabel = aLabel;
#endif
  vLayer = gl_VertexID < uLayers.x ? 2.0 : gl_VertexID < uLayers.y ? 4.0 : 3.0;
  vWallSeed = floor(aColor.a * 255.0 + 0.5);
  vUv = aUv;
  vec3 nBias = normalize(vNormal);
  ${import.meta.forzeroSix ? 'vIndirect=volumeLight(world.xyz+nBias*1.45);' : ''}
  vShadow = uLight * vec4(world.xyz + nBias * 0.16, 1.0);
  vNearShadow = uNearLight * vec4(world.xyz + nBias * 0.065, 1.0);
  gl_Position = uVp * world;
}`;

export const FRAGMENT = `#version 300 es
${import.meta.forzeroSix ? "#define LOCAL_SKY" : ""}
precision highp float;
#ifdef TRAFFIC_INSTANCES
flat in float vTrafficOpacity;
flat in float vDetail;
#elif defined(PROP_INSTANCES)
flat in float vPropFoliage;
flat in float vCoverage;
#endif
in vec3 vWorld, vNormal, vColor;
in vec2 vUv;
flat in float vWallSeed;
flat in float vLayer;
in vec4 vShadow, vNearShadow;
uniform vec3 uEye, uSun, uFogColor, uFillLow, uFillHigh, uSunColor, uHeadPos, uHeadDir, uRiderPos;
uniform vec4 uAtmosphere, uFogParams;
uniform float uDormBlackout;
uniform highp sampler2DShadow uDepth, uNearDepth;
uniform bool uFarOnly;
uniform sampler2D uReflection, uDecal, uGroundNoise;
uniform float uMirrorLevel;
#ifndef OPAQUE_PASS
uniform highp sampler2DArray uLabels;
flat in vec4 vLabel;
#endif
uniform vec3 uSignColors[2];
uniform vec2 uSize;
uniform float uTime;
#if defined(STATIC_SCENE) || defined(PROP_INSTANCES)
const int uMaterial = 0, uMirror = 0, uGhost = 0, uReflect = 0;
#elif defined(TERRAIN_PASS)
const int uMaterial = 1, uMirror = 0, uGhost = 0, uReflect = 0;
#else
uniform int uMaterial, uMirror, uGhost, uReflect;
#endif
#ifdef LOCAL_LIGHTS
${LOCAL_LIGHT_FRAGMENT}
#endif
out vec4 pixel;

#ifdef LOCAL_SKY
in vec4 vIndirect;
uniform bool uDaylight;
uniform highp sampler2D uWetScene;
uniform mat4 uVp;
uniform bool uHasWetScene;
${fieldSampling}
#endif
vec3 toLinear(vec3 c) {
  return pow(max(c, vec3(0.0)), vec3(2.2));
}
float hash(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
${frontageShader}
${groundNoiseShader}
${terrainFieldShader}
#ifdef TERRAIN_PASS
uniform highp sampler2D uTerrainField;
uniform vec3 uTerrainDomain, uCoverDomain;
uniform highp sampler2D uCover;
vec4 readTerrainField(vec2 p) {
  vec2 uv = (p - uTerrainDomain.xy) * uTerrainDomain.z;
  if (uTerrainDomain.z > 0.0 && all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998)))) {
    vec4 field = textureLod(uTerrainField, uv, 0.0);
    return vec4((field.xy - 0.5) / 3.0, field.zw);
  }
  return terrainFieldAt(p);
}
#else
#define readTerrainField terrainFieldAt
#endif
float ign(vec2 xy) {
  return fract(52.9829189 * fract(dot(xy, vec2(0.06711056, 0.00583715))));
}
float shadow1(highp sampler2DShadow depth, vec4 light, float bias) {
  vec3 uvz = light.xyz * 0.5 + 0.5;
  if (uvz.x <= 0.002 || uvz.x >= 0.998 || uvz.y <= 0.002 || uvz.y >= 0.998 || uvz.z > 1.0 || uvz.z < 0.0) return 1.0;
  float edge = max(abs(light.x),abs(light.y));
  return mix(texture(depth, vec3(uvz.xy, uvz.z - bias)), 1.0, smoothstep(0.84,0.996,edge));
}
float shadowsVogel(highp sampler2DShadow depth, vec4 light, float bias, float spread) {
  vec3 uvz = light.xyz * 0.5 + 0.5;
  if (uvz.x <= 0.002 || uvz.x >= 0.998 || uvz.y <= 0.002 || uvz.y >= 0.998 || uvz.z > 1.0 || uvz.z < 0.0) return 1.0;
  vec2 px = spread / vec2(textureSize(depth, 0));
#ifdef LOCAL_SKY
  if (uDaylight || uAtmosphere.z>.01) {
    // A fixed, symmetric tent on the light's texel grid. Each comparison
    // is already bilinear. No screen-space rotation on moving silhouettes.
    vec2 tap = px*.62;
    float lit = 0.;
    for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
      float w = (x==0 ? 2. : 1.)*(y==0 ? 2. : 1.);
      lit += w*texture(depth,vec3(uvz.xy+vec2(x,y)*tap,uvz.z-bias));
    }
    return lit*.0625;
  }
#endif
  float angle = ign(gl_FragCoord.xy) * 6.2831853;
  float z = uvz.z - bias;
  float lit = 0.0;
  float c = cos(angle), s = sin(angle);
  mat2 rotation = mat2(c, s, -s, c);
  // Two opposing pairs keep the mean sample position at the receiver.
  const vec2 offsets[4] = vec2[4](vec2(.46, .12), vec2(-.46, -.12), vec2(-.23, .82), vec2(.23, -.82));
  for (int i = 0; i < 4; i++) {
    lit += texture(depth, vec3(uvz.xy + (rotation * offsets[i]) * px, z));
  }
  return lit * 0.25;
}
float sampleCascadeShadow(float sunDot) {
  float rainBlur = mix(1.0, 2.8, uAtmosphere.z);
  float biasFar = 0.00038 + 0.00032 * (1.0 - sunDot);
  if (uMirror == 1 || uFarOnly) return mix(shadow1(uDepth, vShadow, biasFar), 0.78, 0.78 * uAtmosphere.z);
  vec2 nearAbs = abs(vNearShadow.xy);
  float nearEdge = max(nearAbs.x, nearAbs.y);
  float farShadow = 1.0;
  if (nearEdge >= 0.78 || vNearShadow.z < -1.0 || vNearShadow.z > 1.0) {
    farShadow = shadow1(uDepth, vShadow, biasFar);
  }
  float res = farShadow;
  if (nearEdge < 0.98 && vNearShadow.z >= -1.0 && vNearShadow.z <= 1.0) {
    float biasNear = (0.00022 + 0.00020 * (1.0 - sunDot)) * (144.9/352.9);
    float nearShadow = shadowsVogel(uNearDepth, vNearShadow, biasNear, 2.1 * rainBlur);
    float blend = smoothstep(0.78, 0.98, nearEdge);
    res = mix(nearShadow, farShadow, blend);
  }
  // Overcast rain softens directional shadows into gentle ambient occlusion.
  return mix(res, 0.76, 0.78 * uAtmosphere.z);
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
vec3 fog(vec3 color, vec3 viewDir) {
  vec3 delta = vWorld - uEye;
  float d = length(delta.xz) + abs(delta.y) * 0.20;
  // Cooler basin air below a clear, optically thinner ridge. Evaluate
  // density halfway along the ray so looking down from a pass stays legible.
  float air = exp2(-max(0.0, vWorld.y + uEye.y - 3.0) * (0.34*uFogParams.w));
  float optical = max(0.0,d-mix(24.0,16.0,uAtmosphere.z))*uAtmosphere.x;
  float haze = min(0.943,1.0-exp2(-optical*(0.85+1.11*air)));
  float forward = max(dot(-viewDir,uSun),0.0);
  float beam = forward*forward;
  float sunAlign = beam*beam*forward;
  vec3 fogColor = mix(uFogColor, uFogParams.rgb, sunAlign * 0.54);
  fogColor *= 0.92 + 0.18 * air;
#ifdef TRAFFIC_INSTANCES
  // Preserve silhouette contrast through rain without changing the scenery.
  haze = min(haze, 0.58);
#endif
#ifdef LOCAL_SKY
  float band = exp2(-abs(delta.y) * .061);
  haze = min(.94,haze * (.73+.23*band));
  fogColor *= mix(vec3(.66,.82,1.04),vec3(1.19,1.07,.99),band);
  float farHaze=smoothstep(160.,610.,d);
  float mist=exp2(-abs(delta.y+3.)*mix(.125,.017,farHaze));
  fogColor+=uAtmosphere.z*mist*mix(1.,.56,farHaze)*vec3(.25,.146,.079);
  haze*=mix(1.,.76+.24*mist,uAtmosphere.z);
  if (uDaylight) {
    // Keep the riding corridor clear. The skyline shares the horizon light.
    float distanceAir = 1.-exp2(-max(0.,d-38.)*.0034);
    haze = min(.86,max(haze,distanceAir));
    fogColor = mix(vec3(.164,.317,.531),uFogColor+.09*uFogParams.rgb,
                   smoothstep(58.,320.,d)*.44+sunAlign*.42);
  }
#endif
  return mix(color, fogColor, haze);
}
void main() {
#ifdef PROP_INSTANCES
  // Complementary masks cover the same pixel exactly once through the transition.
  if (vCoverage < 1.0) {
    float r = ign(gl_FragCoord.xy);
    if (vCoverage < 0.0 ? r < 1.0 + vCoverage : r >= vCoverage) discard;
  }
#endif
#ifdef TRAFFIC_INSTANCES
  if (vTrafficOpacity < 1.0) {
    if (ign(gl_FragCoord.xy) >= vTrafficOpacity) discard;
  }
  if (vDetail < 1.0) {
    float r = ign(gl_FragCoord.xy + vec2(41.0,23.0));
    if (vDetail < 0.0 ? r < 1.0 + vDetail : r >= vDetail) discard;
  }
#endif
#ifndef OPAQUE_PASS
  if (uMirror == 1 && vWorld.y < uMirrorLevel + 0.007) discard;
#endif
  vec3 n = normalize(vNormal);
  vec3 viewDir = normalize(uEye - vWorld);
  if (uGhost > 0) {
    float glow = 0.82 + 0.20 * max(dot(n, uSun), 0.0);
    vec3 tint = uGhost == 2 ? mix(toLinear(vColor), vec3(0.72, 0.88, 0.94), 0.12) : vec3(0.14, 0.76, 0.82);
    pixel = vec4(fog(tint * glow * 1.12,viewDir), uGhost == 2 ? 0.90 : 0.48);
    return;
  }
  int material = uMaterial == 8 ? int(vLayer) : uMaterial;
#ifdef LOCAL_SKY
  bool cleanSurface = uDaylight || uAtmosphere.z>.01;
#endif
  vec3 baseColor = vColor;
  bool isFrontage = material == 0 && vUv.y <= -${frontageMaterial.origin}.0;
  if (isFrontage) baseColor = frontageColor(baseColor);
  vec3 color = toLinear(baseColor);

  bool isFoliageMat = false;
#ifdef FOLIAGE_PASS
  isFoliageMat = true;
#elif defined(PROP_INSTANCES)
  isFoliageMat = vPropFoliage > 0.5;
#endif

#ifdef FOLIAGE_PASS
  // Preserve broad planes in the canopy. Align the raster normal with the
  // authored one so both windings and reflections keep the same light side.
  vec3 plane = cross(dFdx(vWorld), dFdy(vWorld));
  plane *= inversesqrt(max(1e-12, dot(plane, plane)));
  n = normalize(n + plane * (dot(n, plane) < 0.0 ? -0.52 : 0.52));
#ifdef LOCAL_SKY
  if(cleanSurface) n = normalize(n+plane*(dot(n,plane)<0.?-.47:.47));
#endif
#endif
  vec4 field;
  float aggregate = 0.5;
  float asphalt = 0.5;
  float roadFootprint = 0.0;
  if (material == 1) field = readTerrainField(vWorld.xz);
  if (material == 1 && n.y > 0.60) {
    // Sculptural LMD semi-faceted relief + gentle macro terrain undulation.
    vec3 rawFace = cross(dFdx(vWorld), dFdy(vWorld));
    float faceLen = length(rawFace);
    vec3 faceN = faceLen > 1e-6 ? (rawFace / faceLen) : n;
    if (faceN.y < 0.0) faceN = -faceN;
    n = normalize(mix(n, faceN, 0.42));
    float relief = smoothstep(0.65, 0.94, n.y) * 0.68;
#ifdef LOCAL_SKY
    if(cleanSurface) {
      n = normalize(mix(n,faceN,.50));
      relief *= .21;
    }
#endif
    n = normalize(n + vec3(field.x * relief, 0.0, field.y * relief));
  } else if (material == 2) {
    // Fade subpixel aggregate before shading, including the rain normals.
    vec2 footprint = fwidth(vWorld.xz);
    roadFootprint = max(footprint.x, footprint.y);
    float grainWeight = 1.0 - smoothstep(0.024, 0.084, roadFootprint);
#ifdef LOCAL_SKY
    if (cleanSurface) grainWeight = 0.;
#endif
    float g = (hash(floor(vWorld.xz * 26.0)) - 0.5) * grainWeight;
    float g2 = (hash(floor(vWorld.xz * 26.0 + vec2(1.0, 0.0))) - 0.5) * grainWeight;
    aggregate += g;
    asphalt = noise(vWorld.xz * 0.55);
    n = normalize(n + vec3(g * 0.075, 0.0, g2 * 0.075));
    if (uAtmosphere.z > 0.01 && grainWeight > 0.0) {
      float wetFilm = smoothstep(0.42, 0.72, asphalt * 0.6 + noise(vWorld.xz * 1.6) * 0.4) * uAtmosphere.z * grainWeight;
      vec2 rc = floor(vWorld.xz * 2.8);
      vec2 rl = fract(vWorld.xz * 2.8) - 0.5;
      float rp = fract(uTime * 1.65 + hash(rc));
      float rd = length(rl);
      float ring = sin((rd - rp * 0.45) * 44.0) * exp(-rd * 9.0) * (1.0 - rp) * wetFilm;
      n = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.28 * wetFilm) + vec3(rl.x * ring * 0.16, 0.0, rl.y * ring * 0.16));
    }
  }

  float sunDot = max(dot(n, uSun), 0.0);
  float wrapSun = isFoliageMat ? max((dot(n, uSun) + 0.18) / 1.18, 0.0) : sunDot;
  float shadow = 1.0;
  if (wrapSun > 0.0) {
    shadow = sampleCascadeShadow(sunDot);
  }
  if (uMirror == 0 && uAtmosphere.w > 0.001
#ifdef LOCAL_SKY
      && uAtmosphere.z < .1
#endif
      ) {
    float cloudShade;
#ifdef LOCAL_SKY
    if(uDaylight) {
      // Project the drifting penumbra along the solar vector onto every
      // receiver. Give shaded slopes one common soft edge, not local speckles.
      vec2 p = vWorld.xz-uSun.xz*vWorld.y/uSun.y;
      float skyCover=noise(p*.047+vec2(.014,.009)*uTime);
      cloudShade=1.-uAtmosphere.w*smoothstep(.34,.71,skyCover);
    } else
#endif
    {
      float cloudM = noise(vWorld.xz * 0.013 + vec2(uTime * 0.042, uTime * 0.021)) * 0.65
                   + noise(vWorld.xz * 0.029 - vec2(uTime * 0.026, uTime * 0.017)) * 0.35;
      cloudShade = 1.0 - smoothstep(0.47, 0.74, cloudM) * uAtmosphere.w;
    }
    shadow *= cloudShade;
  }

  if (material == 3) {
    float ripple = sin(dot(vWorld.xz, vec2(2.35, 3.85)) - 2.4 * uTime);
    float ripple2 = sin(dot(vWorld.xz, vec2(-0.72, 5.95)) + 1.75 * uTime);
    float broad = sin(dot(vWorld.xz, vec2(0.37, 0.79)) - 0.55 * uTime);
    vec3 surface = normalize(vec3(0.013 * ripple + 0.008 * broad, 1.0, 0.014 * ripple2 - 0.009 * ripple));
    float bank = length(vUv);
    float shore = smoothstep(0.46, 0.98, bank + 0.028 * broad);
    vec3 deep = vec3(0.016, 0.174, 0.288);
    vec3 shallow = vec3(0.078, 0.40, 0.318);
    vec3 waterBase = mix(deep, shallow, shore);
    vec2 screen = gl_FragCoord.xy / uSize;
    vec2 rippleShift = vec2(ripple * 0.0012 + broad * 0.0020, ripple2 * 0.0018 + ripple * 0.0010);
    vec3 reflected = uReflect == 1 && (uMirrorLevel == ${WATER_Y} || abs(vWorld.y-uMirrorLevel)<0.02)
      ? texture(uReflection, clamp(screen + rippleShift, 0.002, 0.998)).rgb
      : mix(uFillLow, uFillHigh, 0.78);
    float NdotV = max(dot(surface, viewDir), 0.0);
    float fresnel = 0.08 + 0.36 * pow(1.0 - NdotV, 3.6);
    float shimmer = pow(max(dot(reflect(-uSun, surface), viewDir), 0.0), 150.0);
    float wash = bank + (ripple2 + broad) * 0.015;
    float foamLine = smoothstep(0.945, 0.998, wash) * (0.62 + 0.38 * ripple);
    float shelf = smoothstep(0.80, 0.93, wash) * (1.0 - smoothstep(0.93, 0.99, wash));
    waterBase += shelf * vec3(0.04, 0.09, 0.055);
    // Use the same incident sky and lamp level as the land at dusk and at night.
    float ambient = clamp(uFillHigh.g * 1.55 + uSunColor.g * 0.23, 0.14, 1.0);
    float lakeTone = ambient * mix(1.0, 0.85, uAtmosphere.z);
    vec3 lake = mix(waterBase * lakeTone, reflected * vec3(0.76, 0.92, 0.98) * mix(1.0, 0.76, uAtmosphere.z), fresnel)
              + uSunColor * shimmer * 1.10 * (0.35 + 0.65 * shadow)
              + vec3(0.88, 0.94, 0.95) * foamLine * 0.55 * lakeTone;
    lake *= 0.85 + 0.15 * shadow;
    pixel = vec4(fog(lake,viewDir), 1.0);
    return;
  }

  float rough = 0.72;
  float f0 = 0.03;
  bool allowSpec = false;
  vec3 specLight = vec3(0.0);

  // Shared, tilted beds cross triangle and cell boundaries in world space.
  // Use only the explicit (2,0) scenery marker, never the facade atlas.
  bool markedRock = material == 0 && abs(vUv.x - 2.0) < 0.001 && abs(vUv.y) < 0.001;
  if (markedRock || (material == 1 && n.y < 0.78)) {
    float grain = markedRock ? noise(vWorld.xz * 0.29 + vWorld.y * 0.1) : field.w;
    // Fold and weather cliff bands with the same cached field as the meadow.
    // Steep faces otherwise repeat one dark stripe every four vertical metres.
    float fold = markedRock ? grain * 0.38 : dot(field.xy, vec2(2.1, -1.7)) + field.z * 1.3 + grain * 0.68;
    float bed = vWorld.y * 0.24 + dot(vWorld.xz, vec2(0.032, -0.056)) + fold;
    float layer = abs(fract(bed) * 2.0 - 1.0);
    float nearMix = 1.0 - smoothstep(46.0, 164.0, length(vWorld - uEye));
    float exposure = markedRock ? 1.0 : smoothstep(0.18, 0.82, 0.6 * grain + 0.4 * field.z);
    float seam = (1.0 - smoothstep(0.015, 0.11, layer)) * nearMix * exposure;
    float stone = mix(grain, smoothstep(0.18, 0.86, layer), 0.47 * exposure);
    vec3 rock = mix(vec3(0.103, 0.125, 0.131), vec3(0.292, 0.230, 0.175), stone);
    rock *= 1.0 - 0.32 * seam;
#ifdef LOCAL_SKY
    // Preserve broad granite planes across both sunny and wet conditions.
    if (cleanSurface) {
      float altitude=smoothstep(0.,90.,vWorld.y);
      rock=mix(vec3(.155,.155,.176),vec3(.304,.289,.273),altitude*.55+.45*max(0.,n.y));
    }
#endif
    if (markedRock) color = mix(color, rock, 0.67);
    else color = mix(color, rock, 1.0 - smoothstep(0.56, 0.78, n.y));
  }
  if (material == 1) {
    // Reuse the cached relief, exposure and drift channels. Narrow transitions
    // separate sun-dried pockets from the cool turf below the slope.
    float slope = 1.0 - smoothstep(0.56, 0.78, n.y);
    float zone = field.z + 0.28 * (field.w - 0.5) + 0.32 * field.x;
    float sunMeadow = smoothstep(0.38, 0.64, zone);
    vec3 coolSage = vec3(0.51, 0.86, 0.99);
    vec3 warmMeadow = vec3(1.19, 1.11, 0.64);
    float drift = smoothstep(0.43, 0.57, field.w + 0.14 * field.y);
    color *= mix(mix(coolSage, warmMeadow, sunMeadow) * (0.84 + 0.14 * drift + 0.12 * field.w), vec3(1.0), slope);
#ifdef LOCAL_SKY
    if (cleanSurface && n.y>.6) {
      // Palette variation follows broad contours, never a pixel-sized pattern.
      vec3 turf = mix(vec3(.035,.172,.064),vec3(.135,.249,.054),smoothstep(.28,.69,field.z));
      color = mix(color,turf,.91*(1.-slope));
    }
#endif
#ifdef TERRAIN_PASS
    if (uCoverDomain.z > 0.0 && n.y > 0.60) {
      float cover = (textureLod(uCover, (vWorld.xz - uCoverDomain.xy) * uCoverDomain.z, 0.0).r * 255.0 - 128.0) / 127.0;
      float canopy = max(0.0, -cover);
      color *= 1.0 - vec3(0.55, 0.44, 0.31) * canopy;
      if (cover > 0.0) {
        float roughEdge = .24*(noise(vWorld.xz*1.86)-.5);
#ifdef LOCAL_SKY
        if(cleanSurface) roughEdge=0.;
#endif
        float compacted = smoothstep(0.20, 0.90, cover + roughEdge);
        color = mix(color, vec3(0.25, 0.178, 0.096) * (0.67 + 0.55 * field.w), compacted * 0.78);
      }
    }
#endif
  } else if (material == 2) {
    float du = clamp(fwidth(vUv.x), 0.0025, 0.06);
    float dv = clamp(fwidth(vUv.y), 0.02, 0.35);
    float isEarth = smoothstep(0.02, 0.10, baseColor.r - baseColor.b);
    float grain = aggregate;
    float cloud = asphalt;
    float trackN = noise(vWorld.xz * 1.4);
#ifdef LOCAL_SKY
    if(cleanSurface) {
      grain=.5;
      cloud=.5;
      trackN=.5;
    }
#endif
    color *= mix(0.76, 0.90, isEarth) + 0.085 * grain + 0.090 * cloud + 0.035 * trackN;
#ifdef LOCAL_SKY
    if (uDaylight) {
      float road = (1.-isEarth)*(1.-smoothstep(.51,.72,baseColor.r));
      color = mix(color, toLinear(baseColor)*vec3(.785,.670,.794),road);
      color *= mix(vec3(1.),vec3(.68,.69,.77),isEarth);
    }
#endif
    // Ordinary mesh quads use [0, 1]. Marked road strips encode chainage + 1.
    // Allow for interpolation rounding at the top of the ordinary UV range.
    bool markedPaved = vUv.y > 1.0001;
    bool hasRoadUv = markedPaved || vUv.y < -0.5;
    float absU = abs(vUv.x);
    float trackOffset = (absU - 0.42) / 0.18;
    float trackBand = exp(-trackOffset * trackOffset);
    if (hasRoadUv) {
      float roadEdge = smoothstep(0.89, 1.01, absU + 0.045 * (trackN - 0.5));
      float wheelPath = trackBand * (0.58 + 0.72 * cloud);
      color *= 1.0 - wheelPath * mix(0.105, 0.235, isEarth);
      vec3 shoulder = mix(vec3(0.212, 0.17, 0.115), color * 1.18, isEarth);
      color = mix(color, shoulder, roadEdge * (0.39 + 0.36 * grain));
      if (markedPaved) {
        // Narrow stone edging, cut across the direction of travel.
        float seam = abs(fract(vUv.y / 1.35) - 0.5);
        float joint = (1.0 - smoothstep(0.012, 0.012 + dv, seam)) * (1.0 - smoothstep(0.035, 0.12, roadFootprint));
        color *= 1.0 + smoothstep(0.93, 0.98, absU) * (0.23 - joint * 0.57);
      }
    }
    if (uAtmosphere.z > 0.01) {
      float wetTrack;
#ifdef LOCAL_SKY
      // Keep one continuous film per wheel path. No pixel-scale breakup.
      float shoulder=hasRoadUv?smoothstep(.60,.95,absU):0.;
      wetTrack=hasRoadUv?.30+.38*trackBand+.24*shoulder:.53;
      float dampVar=.97;
#else
      if (hasRoadUv) {
        float wetNoise = noise(vec2(vUv.x * 2.2, vUv.y * 0.14));
        wetTrack = clamp(trackBand * (0.72 + 0.42 * wetNoise) + smoothstep(0.74, 0.94, absU) * 0.65, 0.0, 1.0);
      } else {
        float macroWet = noise(vWorld.xz * 0.16) * 0.45 + asphalt * 0.35 + noise(vWorld.xz * 1.7) * 0.20;
        wetTrack = smoothstep(0.38, 0.72, macroWet);
      }
      float dampVar = 0.86 + 0.18 * asphalt;
#endif
      color *= mix(1.0, mix(0.46, 0.72, isEarth) * dampVar, uAtmosphere.z);
      rough = mix(0.74, mix(0.24, 0.62, isEarth), uAtmosphere.z * (0.35 + 0.65 * wetTrack));
      f0 = mix(0.025, 0.048, (1.0 - isEarth) * uAtmosphere.z);
      allowSpec = isEarth < 0.5;
      float NdotV = max(dot(n, viewDir), 0.0);
      float fres = 0.03 + 0.34 * pow(1.0 - NdotV, 3.8);
      vec3 wetSky = mix(uFillLow * 1.2, uFillHigh * 1.38, smoothstep(0.15, 0.85, 1.0 - NdotV));
#ifdef LOCAL_SKY
      // Sample the reflected scene, falling back to the local height field.
      vec3 ray = reflect(-viewDir,n);
      vec3 horizon = wetSky * vec3(1.43,1.57,1.78);
      color*=mix(.72-.26*wetTrack,.85-.09*wetTrack,isEarth);
      float width=1.86-.84*wetTrack;
      if(uHasWetScene) {
        vec4 clip=uVp*vec4(ray,0.);
        vec2 st=clip.xy/max(.001,clip.w)*.5+.5;
        vec2 edge=min(st,1.-st);
        vec2 smear=vec2(0.,.009+.012*(1.-wetTrack));
        vec3 env=textureLod(uWetScene,st,0.).rgb*.5+
          .25*(textureLod(uWetScene,st-smear,0.).rgb+textureLod(uWetScene,st+smear,0.).rgb);
        float mask=smoothstep(.0,.10,min(edge.x,edge.y));
        horizon=mix(horizon,env*1.46,mask*.82);
        fres+=.09*wetTrack*(1.-NdotV);
        fres*=1.0-.35*smoothstep(.24,.60,NdotV);
      } else for (int i=3;i>=0;i--) {
        float travel = 3.5+float(i*i)*3.6;
        vec4 hit = localSky(vWorld+ray*travel,width+.27*float(i));
        vec3 tint = hit.rgb*hit.rgb*(uFillHigh+.18*uSunColor);
        horizon = mix(horizon,tint,hit.a*.84);
      }
      float nearFilm=1.-smoothstep(14.,52.,length(vWorld-uEye));
      wetSky=mix(wetSky,horizon,.40+.50*nearFilm);
      fres*=.56+.40*nearFilm;
      // Compressed soil takes a softer, narrower sky reflection than asphalt.
      float rut=0.;
      if(hasRoadUv && isEarth>.0) {
        // Metre-scale pools stay fixed on the ground as the rider passes.
        float level=.52+.29*sin(dot(vWorld.xz,vec2(.47,.62)))+
                        .24*sin(dot(vWorld.xz,vec2(.73,-.37))+vUv.x*2.6);
        float pooled=smoothstep(.19,.78,level);
        float margin=abs(absU-.42+.035*(level-.5));
        rut=pooled*(1.-smoothstep(.015,.115+.113*pooled,margin));
      }
      float clayFilm=(.054+.066*wetTrack+.113*rut)*(.42+.58*nearFilm);
      specLight+=mix(uFillHigh,wetSky,.45)*isEarth*clayFilm*(1.-NdotV);
#endif
      specLight += wetSky * fres * (0.35 + 0.65 * wetTrack) * (1.0 - isEarth) * uAtmosphere.z;
    }
    if (markedPaved && isEarth < 0.5) {
      float edgeDist = abs(absU - 0.875);
      float edgeMask = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, edgeDist);
      float centerW = 1.0 - smoothstep(0.022, 0.022 + du * 1.4, absU);
      float dashP = fract(vUv.y / 5.6);
      float dashLen = smoothstep(0.0, 0.02 + dv * 0.25, dashP) * (1.0 - smoothstep(0.39, 0.41 + dv * 0.25, dashP));
      float dashDistFade = 1.0 - smoothstep(48.0, 96.0, length(vWorld - uEye));
      float centerMask = centerW * dashLen * dashDistFade;
      float wear = 0.86 + 0.14 * grain;
      float dampStripe = mix(1.0, 0.72, uAtmosphere.z);
      color = mix(color, vec3(0.74, 0.78, 0.75) * wear * dampStripe, edgeMask * 0.88);
      color = mix(color, vec3(0.76, 0.72, 0.58) * wear * dampStripe, centerMask * 0.90);
    }
  } else if (material == 4) {
    vec2 tiles = vec2(vWorld.x * 2.22 + floor(vWorld.z * 3.32) * 0.5, vWorld.z * 3.32);
    vec2 grout = min(fract(tiles), 1.0 - fract(tiles));
    vec2 tileFootprint = fwidth(vWorld.xz) * vec2(2.22, 3.32);
    float aa = max(tileFootprint.x, tileFootprint.y);
    float joints = 1.0 - smoothstep(0.008, 0.04 + aa * 0.45, min(grout.x, grout.y));
    float variation = 0.09 * (hash(floor(tiles)) - 0.5);
#ifdef LOCAL_SKY
    if(cleanSurface) variation=0.;
#endif
    color *= 1.02 + (variation - 0.23 * joints) * (1.0 - smoothstep(0.13, 0.68, aa));
    if (uAtmosphere.z > 0.01) color *= mix(1.0, 0.68, uAtmosphere.z);
#ifndef OPAQUE_PASS
  } else if (material == 7) {
    vec4 texel = texture(uLabels, vec3(vUv, vLabel.w));
    if (texel.a < 0.24) discard;
    color = toLinear(vLabel.x < 0.0 ? texel.rgb : mix(vLabel.xyz,vColor,texel.r));
  } else if (material == 5) {
    vec4 texel = texture(uDecal, vUv);
    if (texel.a < 0.24) discard;
    // Bilinear, trilinear and anisotropic filtering blend coverage in
    // display space, just like filtering the pre-coloured label.
    color = toLinear(uSignColors[0].r < 0.0 ? texel.rgb : mix(uSignColors[0], uSignColors[1], texel.r));
#endif
  } else if (!isFoliageMat) {
    rough = isFrontage ? 0.48 : 0.44;
    f0 = isFrontage ? 0.05 : 0.04;
    allowSpec = true;
  }

  if (uAtmosphere.z > 0.01 && material != 2) {
    // Keep rain foliage lush damp green without turning cold grey.
    float lumC = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(color, vec3(lumC), uAtmosphere.z * 0.12) * mix(1.0, 0.82, uAtmosphere.z);
  }

  float sky = n.y * 0.5 + 0.5;
  vec3 fill = mix(uFillLow, uFillHigh, sky);
#ifdef LOCAL_SKY
  vec4 shelter=localSky(vWorld+n*.33,1.55);
  vec4 irradiance=indirectAt(vWorld+n*.4);
  float canopyShade=shelter.a*(isFoliageMat ? .26 : .78);
  float occ=max(canopyShade,irradiance.a);
  fill*=mix(vec3(1.035),vec3(.24,.34,.51),occ);
  // Vertical surfaces see both the floor and neighbouring facades.
  fill+=irradiance.rgb*(1.24-.64*max(n.y,0.));
  // Local contact and the volume describe overlapping diffuse transfer.
  // Add only energy beyond the floor estimate and shade uncovered receivers.
  fill*=1.-.32*max(0.,vIndirect.a-occ);
  fill+=max(vec3(0.),vIndirect.rgb-.58*irradiance.rgb)*(.90-.26*n.y);
  shadow*=1.-occ*(.18+.30*uAtmosphere.z);
  // Cool shade, warm rim, bright painted metal under overcast skies.
  if (material==0 && !isFrontage) {
    float gloss=smoothstep(.02,.68,max(color.r,max(color.g,color.b)));
    rough=mix(.53,.29,gloss);
    f0=mix(.034,.073,gloss);
    specLight+=uFillHigh*pow(1.-abs(dot(n,viewDir)),3.)*.125*gloss;
  }
#endif
  vec3 light = fill + (uSunColor * wrapSun * shadow);
#ifdef LOCAL_LIGHTS
  light += streetLightAt(vWorld, n);
#ifdef LOCAL_SKY
  if(material==2 && uAtmosphere.z>.1) {
    vec3 reflected=reflect(-viewDir,n);
    for(int i=0;i<uStreetLightCount;i++){
      vec3 delta=uLightSite[i].xyz-vWorld;
      float d2=dot(delta,delta);
      vec3 err=reflected-delta*inversesqrt(max(.01,d2));
      float line=dot(err.xz,err.xz)*720.+err.y*err.y*32.;
      specLight+=uLightRgb[i].rgb*(.38*exp2(-line)/(1.+.022*d2));
    }
  }
#endif
#endif

  if (isFoliageMat) {
    float sss = pow(clamp(dot(viewDir, -uSun), 0.0, 1.0), 3.0) * (0.30 + 0.70 * shadow);
    float leafEdge = 1.0 - abs(dot(n, viewDir));
    light += uSunColor * vec3(1.22, 1.08, 0.58) * sss * (0.12 + 0.40 * leafEdge);
    light += uFillHigh * leafEdge * leafEdge * 0.19;
    float crown = max(n.y,0.0);
    float rimSun = max(dot(n,uSun)*0.72+0.28,0.0)*leafEdge;
    light += vec3(1.0,0.84,0.33)*uSunColor*(0.12*crown+0.35*rimSun*rimSun)*shadow;
    light *= mix(vec3(0.84,0.94,1.05),vec3(1.06,1.0,0.91),crown);
  }

  if (material == 1 || material == 2 || material == 4) {
    vec2 rel = vWorld.xz - uRiderPos.xz;
    float dy = abs(vWorld.y - uRiderPos.y);
    if (dot(rel, rel) < 4.5 && dy < 1.0) {
      vec2 fwd = normalize(length(uHeadDir.xz) > 1e-4 ? uHeadDir.xz : vec2(1.0, 0.0));
      vec2 right = vec2(-fwd.y, fwd.x);
      float ax = dot(rel, fwd);
      float az = dot(rel, right);
      float bikeOcc = exp(-(ax * ax) / (0.68 * 0.68) - (az * az) / (0.28 * 0.28));
      float tireOcc = exp(-(ax * ax) / (0.54 * 0.54) - (az * az) / (0.11 * 0.11));
#ifdef LOCAL_SKY
      float axle = (abs(ax)-.54);
      tireOcc=max(tireOcc,exp(-axle*axle*21.-az*az*74.));
#endif
      float contact = clamp(bikeOcc * 0.45 + tireOcc * 0.55, 0.0, 1.0) * (1.0 - smoothstep(0.35, 0.95, dy));
      float contactStrength=mix(0.40, 0.78, uAtmosphere.z);
#ifdef LOCAL_SKY
      if(uDaylight)contactStrength=.70;
#endif
      light *= 1.0 - clamp(contact * contactStrength, 0.0, 0.72);
      specLight *= 1.0 - clamp(contact * 0.88, 0.0, 0.88);
    }
  }

  if (uAtmosphere.y > 0.01) {
    vec3 toFrag = vWorld - uHeadPos;
    float dist = length(toFrag);
    if (dist < 32.0) {
      vec3 dir = toFrag / max(dist, 0.001);
      float cone = smoothstep(0.76, 0.96, dot(dir, uHeadDir));
      float atten = 1.0 / (1.0 + 0.015 * dist * dist);
      light += vec3(1.55, 1.38, 1.05) * (cone * atten * uAtmosphere.y);
    }
  }

  float specAmt = allowSpec ? ggxSpec(n, viewDir, uSun, rough, f0) * shadow : 0.0;
  float rim = (!isFoliageMat && material == 0) ? pow(1.0 - max(dot(n, viewDir), 0.0), 3.8) * 0.11 : 0.0;
  #ifdef LOCAL_SKY
  if (isFoliageMat) {
    light*=mix(vec3(.64,.79,.9),vec3(1.26,1.23,.94),smoothstep(-.33,.9,n.y));
    light+=uFillHigh*vec3(.29,.36,.09)*smoothstep(.1,1.,n.y);
  }
#endif
  vec3 shaded = color * light + uSunColor * specAmt + specLight + uFillHigh * rim;
#ifdef LOCAL_SKY
  if (isFrontage) shaded+=max(baseColor.r-1.,0.)*vec3(1.93,.82,.20);
  if(material==1||isFoliageMat) shaded*=mix(vec3(1.),vec3(.52,.69,.94),uAtmosphere.z);
  if(cleanSurface && isFoliageMat && vColor.g>vColor.r*.92) {
    // Sun on the top planes, cool reflected light along the underside.
    float planeLight = smoothstep(-.48,.70,n.y*.60+dot(uSun,n)*.40);
    shaded *= mix(vec3(.65,.91,1.44),vec3(.70,.94,.74),planeLight);
    shaded += vec3(.010,.018,.03)*(1.-planeLight)*(1.-.68*occ);
  }
  if(!cleanSurface && isFoliageMat){
    float edgeLight=1.-abs(dot(n,viewDir));
    vec2 leafUv=vWorld.xz+vec2(.82,-.32)*vWorld.y;
    float patches=noise(leafUv*2.1);
    float leafFade=1.-smoothstep(16.,48.,length(vWorld-uEye));
    shaded*=1.+.23*leafFade*(smoothstep(.42,.58,patches)-.5);
    shaded+=vec3(.67,.83,.59)*uFillHigh*.12*edgeLight*edgeLight;
  }
  if(!cleanSurface && material==1 && n.y>.52){
    float blade=noise(vWorld.xz*vec2(8.2,4.5));
    float bank=noise(vWorld.xz*.64);
    shaded*=.74+.33*smoothstep(.15,.85,bank)+.25*blade;
  }
#endif
#ifdef TRAFFIC_INSTANCES
  if (vColor.r > 0.97 && vColor.b < 0.32) shaded += toLinear(vColor) * 1.45;
#endif
  // QSS material marks occupy reserved UVs on the moving, untextured mesh.
#if !defined(STATIC_SCENE) && !defined(TRAFFIC_INSTANCES) && !defined(PROP_INSTANCES)
  if (material == 0 && vUv.x < -16.5 && vUv.y>0. && vUv.y<=1.001) {
    if (abs(vUv.x+17.)<.01) shaded += toLinear(vColor)*(.58*min(1.,vUv.y));
    if (abs(vUv.x+18.)<.01 && ign(gl_FragCoord.xy)<.32) discard;
    if (abs(vUv.x+19.)<.01) shaded += vec3(.38)*pow(max(0.,dot(n,normalize(viewDir+uSun))),22.);
  }
#endif
  pixel = vec4(fog(shaded,viewDir), 1.0);
}`;

export const SKY_VERTEX = `#version 300 es
precision highp float;
out vec2 vRay;
void main() {
  vec2 pos = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vRay = pos * 2.0 - 1.0;
  gl_Position = vec4(vRay, 1.0, 1.0);
}`;

const cloudNoise = `
float hash(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 s = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), s.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1)), s.x), s.y);
}
float cloudDensity(vec2 cloud) {
  return noise(cloud) * 0.59 + noise(cloud * 2.38) * 0.26 + noise(cloud * 5.13) * 0.105 + noise(cloud * 11.77) * 0.045;
}`;

export const CLOUD_DENSITY_FRAGMENT = `#version 300 es
precision highp float;
in vec2 vRay;
uniform vec4 uDomain;
out vec4 pixel;
${cloudNoise}
void main() {
  pixel = vec4(cloudDensity(uDomain.xy + (vRay * 0.5 + 0.5) * uDomain.zw), 0.0, 0.0, 1.0);
}`;

export const SKY_FRAGMENT = `#version 300 es
precision highp float;
in vec2 vRay;
uniform vec3 uRight, uUp, uBack, uSun, uSkyLow, uSkyHigh, uCloudColor, uSunGlow;
uniform vec2 uTangent;
uniform float uCloudAlpha, uTime, uStorm, uNoon;
${import.meta.forzeroSix ? '#define SKYLIGHT' : ''}
#ifdef SKYLIGHT
uniform bool uDaylight;
#endif
uniform int uMirror;
#ifdef CLOUD_TEXTURE
uniform sampler2D uCloudDensity;
uniform vec4 uDomain;
#else
${cloudNoise}
#endif
out vec4 pixel;
void main() {
  vec3 ray = normalize(-uBack + uRight * vRay.x * uTangent.x + uUp * vRay.y * uTangent.y);
  if (uMirror == 1) ray.y = -ray.y;
  float above = clamp(ray.y, 0.0, 1.0);
  vec3 sky = mix(uSkyLow, uSkyHigh, pow(above, 0.385));
  float sunlight = max(dot(ray, uSun), 0.0);
#ifdef SKYLIGHT
  vec3 air=mix(uSkyHigh,uSkyLow,exp2(-above*14.4));
  float aura=.54*pow(sunlight,7.)+1.21*pow(sunlight,58.);
  vec3 noon=air+uSunGlow*(aura+5.*smoothstep(.9982,.9996,sunlight));
  if(uDaylight && uNoon>=.9999) {
    pixel=vec4(noon,1.);
    return;
  }
  if(uStorm>0.) {
    // Broad cloud planes and a sliver of warm sky above the horizon.
    float wind=sin(uTime*.033)*.014;
    float edge=above+wind+.053*ray.x-.031*ray.z;
    float bank=smoothstep(.035,.162,edge);
    vec3 horizon=mix(uSkyLow,uCloudColor,smoothstep(.0,.112,above));
    vec3 overcast=mix(uCloudColor*.64,uSkyHigh,smoothstep(.045,.46,above));
    vec3 light=uSunGlow*(.38*pow(sunlight,5.)+.14*exp2(-abs(edge-.06)*25.));
    pixel=vec4(mix(noon,mix(horizon,overcast,bank)+light,uStorm),1.);
    return;
  }
#endif
  sky += uSunGlow * pow(sunlight, 7.0);
  sky += uSunGlow * 0.75 * pow(sunlight, 45.0);
  float glint = smoothstep(0.9974, 0.9991, sunlight);
  sky = mix(sky, vec3(2.9, 2.5, 1.8), glint * clamp(uSunGlow.r * 2.2, 0.0, 1.0));
  if (above > 0.02) {
    vec2 cloud = ray.xz / (above + 0.115) * vec2(1.61, 2.24) + vec2(8.9, 3.1);
    cloud += vec2(0.83*sin(uTime*.014),0.68*sin(uTime*.009));
    vec2 sunStep = uSun.xz * 0.14;
#ifdef CLOUD_TEXTURE
    float f = texture(uCloudDensity, (cloud - uDomain.xy) / uDomain.zw).r;
    float fSun = texture(uCloudDensity, (cloud + sunStep - uDomain.xy) / uDomain.zw).r;
#else
    float f = cloudDensity(cloud);
    float fSun = cloudDensity(cloud + sunStep);
#endif
    float wisp = smoothstep(0.505, 0.656, f) * smoothstep(0.02, 0.14, above);
    float cloudShade = clamp(0.66 + (f - fSun) * 4.35, 0.12, 1.06);
    vec3 cloudTone = mix(uSkyLow * 0.76, uCloudColor, cloudShade);
    cloudTone += uSunGlow * pow(sunlight,5.0) * (1.0-wisp)*1.3;
#ifdef SKYLIGHT
    // Only sunset and night reach the cloud texture.
    float scatter=clamp(.52+5.1*(f-fSun),0.,1.);
    cloudTone+=uSunGlow*pow(sunlight,3.)*scatter*scatter*.46;
#endif
    sky = mix(sky, cloudTone, wisp * uCloudAlpha);
  }
#ifdef SKYLIGHT
  sky = mix(sky,noon,uNoon);
#endif
  pixel = vec4(sky, 1.0);
}`;

export const DEPTH_VERTEX = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
uniform mat4 uVp, uModel;
void main() {
#ifdef PROP_INSTANCES
  int id = 2 * (PROP_BASE + gl_InstanceID);
  vec4 aPropPos = transforms[id], aPropMeta = transforms[id+1];
  float c = cos(aPropMeta.x);
  float s = sin(aPropMeta.x);
  vec3 localPos = aPosition * aPropPos.w;
  vec3 pos = aPropPos.xyz + vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
  gl_Position = uVp * vec4(pos, 1.0);
#else
  gl_Position = uVp * uModel * vec4(aPosition, 1.0);
#endif
}`;

export const DEPTH_FRAGMENT = `#version 300 es
precision highp float;
void main() {}`;

export const RAIN_VERTEX = `#version 300 es
precision highp float;
uniform mat4 uVp;
uniform vec3 uEye;
uniform float uTime;
out float vAlpha;
float hash1(float n) { return fract(sin(n) * 43758.5453); }
void main() {
  int id = gl_VertexID >> 1;
  int end = gl_VertexID & 1;
  float fi = float(id);
  ${import.meta.forzeroSix ? "#define WORLD_RAIN" : ""}
  vec3 span = vec3(28.0, 14.0, 28.0);
  vec3 seed = vec3(hash1(fi * 1.17), hash1(fi * 2.73), hash1(fi * 4.31));
#ifdef WORLD_RAIN
  vec3 drift=vec3(-2.2,-14.6-seed.z*3.5,1.2);
  vec3 relative=mod(seed*span+drift*uTime-uEye,span)-span*.5;
  vec3 pos=uEye+relative+(end==1?drift*(.014+.012*seed.y):vec3(0.));
  float d=length(relative);
  vAlpha=(1.-smoothstep(9.,13.,d))*smoothstep(1.6,3.7,d)*(.078+.095*seed.x)*(end==1?1.:.24);
#else
  vec3 local = seed * span;
  local.y = mod(local.y - uTime * (15.0 + seed.x * 4.0), span.y);
  vec3 center = uEye - span * 0.5 + local;
  // Wrap XZ smoothly around camera eye
  center.xz = uEye.xz + mod(center.xz - uEye.xz + span.xz * 0.5, span.xz) - span.xz * 0.5;
  vec3 pos = center + (end == 1 ? vec3(-0.18, -0.60, 0.09) : vec3(0.0));
  float dist = length(center - uEye);
  vAlpha = (1.0 - smoothstep(9.0, 15.5, dist)) * smoothstep(2.2, 4.4, dist) * 0.13;
#endif
  gl_Position = uVp * vec4(pos, 1.0);
}`;

export const RAIN_FRAGMENT = `#version 300 es
precision highp float;
in float vAlpha;
out vec4 pixel;
void main() {
  pixel = vec4(0.74, 0.82, 0.88, vAlpha);
}`;

export const MOTE_VERTEX = `#version 300 es
precision highp float;
uniform mat4 uVp;
uniform vec3 uEye;
uniform float uTime;
out float vAlpha;
out float vWarm;
float hash1(float n) { return fract(sin(n) * 43758.5453); }
void main() {
  float fi = float(gl_VertexID);
  vec3 span = vec3(32.0, 7.5, 32.0);
  vec3 seed = vec3(hash1(fi * 1.37), hash1(fi * 3.19), hash1(fi * 5.71));
  vec3 drift = vec3(uTime * (0.55 + seed.x * 0.35), sin(uTime * 0.9 + fi) * 0.35 + uTime * 0.12, uTime * (0.38 + seed.z * 0.25));
  vec3 local = mod(seed * span + drift, span);
  vec3 pos = vec3(
    uEye.x + mod(local.x - span.x * 0.5, span.x) - span.x * 0.5,
    max(0.25, uEye.y - 2.2 + local.y),
    uEye.z + mod(local.z - span.z * 0.5, span.z) - span.z * 0.5
  );
  float dist = length(pos - uEye);
  vAlpha = (1.0 - smoothstep(14.0, 22.0, dist)) * smoothstep(2.0, 5.0, dist) * 0.42;
  vWarm = hash1(fi * 7.13);
  gl_PointSize = clamp(18.0 / max(dist, 2.0), 1.5, 4.2);
  gl_Position = uVp * vec4(pos, 1.0);
}`;

export const MOTE_FRAGMENT = `#version 300 es
precision highp float;
in float vAlpha;
in float vWarm;
out vec4 pixel;
void main() {
  vec2 d = gl_PointCoord - 0.5;
  float mask = smoothstep(0.5, 0.12, length(d));
  vec3 col = mix(vec3(1.15, 0.98, 0.68), vec3(1.10, 0.84, 0.88), step(0.80, vWarm));
  pixel = vec4(col, vAlpha * mask);
}`;

export const PUDDLE_VERTEX = `#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUv;
uniform mat4 uVp;
out vec3 vWorld, vNormal, vColor;
out vec2 vUv;
void main() {
  vWorld = aPosition;
  vNormal = aNormal;
  vColor = aColor;
  vUv = aUv;
  gl_Position = uVp * vec4(aPosition, 1.0);
}`;

export const PUDDLE_FRAGMENT = `#version 300 es
precision highp float;
in vec3 vWorld, vNormal, vColor;
in vec2 vUv;
uniform vec3 uEye, uSun, uFillLow, uFillHigh, uFogColor;
uniform vec4 uAtmosphere, uFogParams;
uniform float uTime, uRipples;
out vec4 pixel;
${cloudNoise}
void main() {
  float radial = length(vUv);
  float outerFade = 1.0 - smoothstep(0.86, 1.24, radial);
  if (outerFade <= 0.002) discard;

  vec3 n = normalize(vNormal);
  vec3 viewDir = normalize(uEye - vWorld);
  float dist = length(vWorld - uEye);
  float ringSignal = 0.0;
  if (uRipples > 0.5 && dist < 36.0) {
    vec2 cell = floor(vWorld.xz * 2.5);
    vec2 local = fract(vWorld.xz * 2.5) - 0.5;
    float phase = fract(uTime * 1.45 + hash(cell));
    float d = length(local);
    float ring = sin((d - phase * 0.42) * 38.0) * exp(-d * 9.5) * (1.0 - phase) * (1.0 - smoothstep(18.0, 36.0, dist));
    float waterMask = 1.0 - smoothstep(0.70, 0.96, radial);
    ringSignal = ring * waterMask;
    n = normalize(n + vec3(local.x * ringSignal * 0.14, 0.0, local.y * ringSignal * 0.14));
  }

  float NdotV = max(dot(n, viewDir), 0.0);
  float fresnel = 0.14 + 0.48 * pow(1.0 - NdotV, 3.2);
  vec3 skyRefl = mix(uFillLow * 0.92, uFillHigh * 1.15, smoothstep(0.10, 0.85, 1.0 - NdotV));
  vec3 puddleTint = pow(max(vColor, vec3(0.0)), vec3(2.2)) * 0.42;
  vec3 surface = mix(puddleTint, skyRefl, fresnel) + vec3(0.06, 0.075, 0.085) * max(ringSignal, 0.0);

  // Darken damp asphalt collar smoothly before feathering out to zero alpha.
  float dampRim = smoothstep(0.76, 0.98, radial) * outerFade;
  vec3 dampColor = vec3(0.025, 0.029, 0.032);
  float waterCore = 1.0 - smoothstep(0.80, 1.02, radial);
  vec3 finalRgb = mix(dampColor, surface, waterCore);

  float dXZ = length(vWorld.xz - uEye.xz) + abs(vWorld.y - uEye.y) * 0.20;
  float haze = clamp(1.0 - exp(-max(0.0, dXZ - 22.0) * uAtmosphere.x), 0.0, 0.95);
  float sunAlign = pow(max(dot(normalize(vWorld - uEye), uSun), 0.0), 5.0);
  vec3 fogCol = mix(uFogColor, uFogParams.rgb, sunAlign * 0.48);
  finalRgb = mix(finalRgb, fogCol, haze);

  float alpha = clamp(waterCore * (0.17 + fresnel * 0.24) + dampRim * 0.22, 0.0, 0.36) * outerFade * (1.0 - haze * 0.65);
  pixel = vec4(finalRgb, alpha);
}`;
