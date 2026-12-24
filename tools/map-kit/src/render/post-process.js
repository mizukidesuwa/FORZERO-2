// @ts-check
import { presentationGraph } from './render-graph.js';

const FULLSCREEN_VERTEX = `#version 300 es
precision highp float;
out vec2 vUv;
void main() {
  vUv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(vUv * 2.0 - 1.0, 0.0, 1.0);
}`;

// SSAO and the first/last Bloom filters have the same sample grid. Each
// filter keeps its own texture format even when both run in one invocation.
/** @param {string} bloom @param {string} [ao] */
function filterFragment(bloom, ao = '') {
  return `#version 300 es
precision highp float;
in vec2 vUv;
${bloom}
${ao}
layout(location=0) out vec4 pixel;
${bloom && ao ? 'layout(location=1) out vec4 highlight;' : ''}
void main() {
  pixel = ${ao ? 'occlusion' : 'glow'}();
  ${bloom && ao ? 'highlight = glow();' : ''}
}`;
}

const DEPTH = `
uniform highp sampler2D uDepth;
uniform vec2 uStep;
uniform vec2 uClip;
float linearize(float d) {
  float n = uClip.x, f = uClip.y;
  float ndc = d * 2.0 - 1.0;
  return (2.0 * n * f) / max(f + n - ndc * (f - n), 1e-4);
}`;

const SSAO_FRAGMENT = `${DEPTH}
uniform vec2 uTangent;

float ign(vec2 xy) {
  return fract(52.9829189 * fract(dot(xy, vec2(0.06711056, 0.00583715))));
}

vec3 viewPosAt(vec2 uv, float z) {
  vec2 ndc = uv * 2.0 - 1.0;
  return vec3(ndc.x * uTangent.x * z, ndc.y * uTangent.y * z, -z);
}

vec4 occlusion() {
  float dC = texture(uDepth, vUv).r;
  if (dC >= 0.9999) {
    return vec4(1.0);
  }
  float zC = linearize(dC);
  if (zC > 92.0) {
    return vec4(1.0);
  }
  vec3 pC = viewPosAt(vUv, zC);

  float zL = linearize(texture(uDepth, vUv - vec2(uStep.x, 0.0)).r);
  float zR = linearize(texture(uDepth, vUv + vec2(uStep.x, 0.0)).r);
  float zD = linearize(texture(uDepth, vUv - vec2(0.0, uStep.y)).r);
  float zU = linearize(texture(uDepth, vUv + vec2(0.0, uStep.y)).r);

  vec3 dX = abs(zR - zC) < abs(zC - zL)
    ? viewPosAt(vUv + vec2(uStep.x, 0.0), zR) - pC
    : pC - viewPosAt(vUv - vec2(uStep.x, 0.0), zL);
  vec3 dY = abs(zU - zC) < abs(zC - zD)
    ? viewPosAt(vUv + vec2(0.0, uStep.y), zU) - pC
    : pC - viewPosAt(vUv - vec2(0.0, uStep.y), zD);
  vec3 n = normalize(cross(dX, dY));

  vec3 upVec = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
  vec3 tangent = normalize(cross(upVec, n));
  vec3 bitangent = cross(n, tangent);

  float angle = ign(gl_FragCoord.xy) * 6.2831853;
  float ca = cos(angle), sa = sin(angle);
  float radius = 1.15;
  float bias = 0.065 + zC * 0.0045;
  float occ = 0.0;

  for (int i = 0; i < 8; i++) {
    float fi = float(i);
    float a = fi * 2.3999632 + angle;
    float r = sqrt((fi + 0.5) / 8.0);
    vec2 disk = vec2(cos(a), sin(a)) * r;
    vec3 dir = normalize(tangent * (disk.x * ca - disk.y * sa)
                       + bitangent * (disk.x * sa + disk.y * ca)
                       + n * (0.42 + 0.52 * (1.0 - r)));
    float stepScale = 0.25 + 0.75 * ((fi + 0.5) / 8.0);
    vec3 samplePos = pC + dir * (radius * stepScale);
    vec2 sUv = vec2(samplePos.x / max(-samplePos.z * uTangent.x, 1e-4),
                    samplePos.y / max(-samplePos.z * uTangent.y, 1e-4)) * 0.5 + 0.5;
    if (sUv.x <= 0.001 || sUv.x >= 0.999 || sUv.y <= 0.001 || sUv.y >= 0.999) continue;
    float sZ = linearize(texture(uDepth, sUv).r);
    float dz = (-sZ) - samplePos.z;
    float stepHeight = abs(zC - sZ);
    // Ignore shallow road-curb height steps (<14cm) so paths don't get dark cartoon borders.
    float curbMask = smoothstep(0.12, 0.34, stepHeight + max(0.0, dz));
    float rangeCheck = smoothstep(0.0, 1.0, radius / max(stepHeight, 1e-4));
    if (dz >= bias) occ += rangeCheck * curbMask;
  }

  float ao = 1.0 - (occ / 8.0) * 0.82;
  float distFade = smoothstep(52.0, 92.0, zC);
  ao = mix(clamp(ao, 0.22, 1.0), 1.0, distFade);
  return vec4(ao, 0.0, 0.0, 1.0);
}`;

const SSAO_BLUR_FRAGMENT = `${DEPTH}
uniform sampler2D uAo;

vec4 occlusion() {
  float dC = texture(uDepth, vUv).r;
  if (dC >= 0.9999) {
    return vec4(1.0);
  }
  float zC = linearize(dC);
  float sum = 0.0;
  float weightSum = 0.0;
  for (int y = -1; y <= 1; y++) {
    for (int x = -1; x <= 1; x++) {
      vec2 uv = vUv + vec2(float(x), float(y)) * uStep * 1.5;
      float ao = texture(uAo, uv).r;
      float zS = linearize(texture(uDepth, uv).r);
      float w = exp(-abs(zS - zC) * 1.4) * (x == 0 && y == 0 ? 2.0 : 1.0);
      sum += ao * w;
      weightSum += w;
    }
  }
  return vec4(sum / max(weightSum, 1e-4), 0.0, 0.0, 1.0);
}`;

const BLOOM_PREFILTER_FRAGMENT = `
uniform sampler2D uSource;
uniform vec2 uTexel;
uniform vec3 uParams;
vec3 safeSample(vec2 uv) {
  return min(texture(uSource, clamp(uv, uTexel * 0.5, 1.0 - uTexel * 0.5)).rgb, vec3(10.0));
}
vec4 glow() {
  vec3 c = safeSample(vUv) * 0.5
    + (safeSample(vUv + vec2(-1.0, -1.0) * uTexel)
     + safeSample(vUv + vec2( 1.0, -1.0) * uTexel)
     + safeSample(vUv + vec2(-1.0,  1.0) * uTexel)
     + safeSample(vUv + vec2( 1.0,  1.0) * uTexel)) * 0.125;
  float br = max(max(c.r, c.g), c.b);
  float threshold = uParams.x;
  float knee = uParams.y;
  float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
  soft = (soft * soft) / (4.0 * knee + 1e-4);
  float contrib = max(soft, br - threshold) / max(br, 1e-4);
  return vec4(c * max(contrib, 0.0), 1.0);
}`;

const BLOOM_DOWN_FRAGMENT = `#version 300 es
precision highp float;
in vec2 vUv;
uniform sampler2D uSource;
uniform vec2 uTexel;
out vec4 pixel;
void main() {
  vec3 sum = texture(uSource, vUv).rgb * 4.0;
  sum += texture(uSource, vUv - uTexel).rgb;
  sum += texture(uSource, vUv + uTexel).rgb;
  sum += texture(uSource, vUv + vec2(uTexel.x, -uTexel.y)).rgb;
  sum += texture(uSource, vUv + vec2(-uTexel.x, uTexel.y)).rgb;
  pixel = vec4(sum * 0.125, 1.0);
}`;

const BLOOM_UP_FRAGMENT = `
uniform sampler2D uSource;
uniform sampler2D uDetail;
uniform vec2 uTexel;
uniform float uBlend;
vec4 glow() {
  vec3 sum = texture(uSource, vUv + vec2(-uTexel.x * 2.0, 0.0)).rgb;
  sum += texture(uSource, vUv + vec2( uTexel.x * 2.0, 0.0)).rgb;
  sum += texture(uSource, vUv + vec2(0.0, -uTexel.y * 2.0)).rgb;
  sum += texture(uSource, vUv + vec2(0.0,  uTexel.y * 2.0)).rgb;
  sum += texture(uSource, vUv + vec2(-uTexel.x, -uTexel.y)).rgb * 2.0;
  sum += texture(uSource, vUv + vec2( uTexel.x, -uTexel.y)).rgb * 2.0;
  sum += texture(uSource, vUv + vec2(-uTexel.x,  uTexel.y)).rgb * 2.0;
  sum += texture(uSource, vUv + vec2( uTexel.x,  uTexel.y)).rgb * 2.0;
  vec3 base = texture(uDetail, vUv).rgb;
  return vec4(mix(base, sum / 12.0, uBlend), 1.0);
}`;

// The FXAA tone cache uses the same RGB10_A2 scale when writing and reading samples.
const toneCacheScale = 15 / 16;

const PRESENT_HEADER = `#version 300 es
precision highp float;
in vec2 vUv;
out vec4 pixel;
`;

const AGX = `
uniform sampler2D uSource;
uniform sampler2D uBloom;
uniform sampler2D uAo;
uniform float uExposure;
uniform float uBloomStrength;
uniform float uAoStrength;

const mat3 agxMat = mat3(
  0.842479062253094,  0.0423282422610123, 0.0423756549057051,
  0.0784335999999992, 0.878468636469772,  0.0784336,
  0.0792237451477643, 0.0791661274605434, 0.879142973793104
);
const mat3 agxMatInv = mat3(
  1.19687900512017,  -0.0528968517574562, -0.0529716355144438,
 -0.0980208811401368, 1.15190312990417,   -0.0980434501171241,
 -0.0990297440797205,-0.0989611768448433,  1.15107367264116
);

vec3 agxContrast(vec3 x) {
  vec3 x2 = x * x;
  vec3 x4 = x2 * x2;
  return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4
    - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

vec3 toneAgx(vec2 uv, vec3 hdr) {
  float ao = texture(uAo, uv).r;
  float lumaHdr = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
  float aoMix = mix(1.0, ao, uAoStrength * (1.0 - 0.35 * clamp(lumaHdr, 0.0, 1.0)));
  hdr = hdr * aoMix + texture(uBloom, uv).rgb * uBloomStrength;
  hdr *= uExposure;
  vec3 val = agxMat * max(hdr, vec3(1e-6));
  val = clamp(log2(val), -12.47393, 4.026069);
  val = (val + 12.47393) / 16.5;
  vec3 display = clamp(agxMatInv * agxContrast(val), 0.0, 1.0);
  // Anchor black and diffuse white, keeping a little more colour in the
  // sunlit midtones. Leave the toe open in rain and under street lamps.
  float luma = dot(display,vec3(0.2126,0.7152,0.0722));
  vec3 grade = (display-0.48)*0.38 + (display-luma)*0.24;
  return display + display*(1.0-display)*grade;
}`;

// Keep the nine-probe fallback out of the full-screen tone program. Even
// with a reduced scissor the viewport and the HDR texture have equal sizes.
// Keep the road, rider and turn-in points sharp. Distant samples are
// accumulated in linear light with a foreground rejection test. Reuse the
// resolved SSAO depth buffer without another target or full-screen pass.
const distanceFocus = `${DEPTH}
vec3 focusFar(vec2 uv, vec3 center) {
  if (uClip.x<=0.) return center;
  float z = linearize(textureLod(uDepth,uv,0.).r);
  float amount = smoothstep(38.,148.,z);
  if (amount<.01) return center;
  vec2 scale = vec2(1./float(textureSize(uSource,0).x),1./float(textureSize(uSource,0).y));
  vec2 radius = scale * (1.45*amount/900.) / scale.y;
  vec3 sum=center;
  float weight=1.;
  vec2 dir=vec2(1.,0.);
  for(int i=0;i<8;++i) {
    vec2 p=uv+radius*dir;
    float farWeight=smoothstep(23.,42.,linearize(textureLod(uDepth,p,0.).r));
    sum+=textureLod(uSource,p,0.).rgb*farWeight;
    weight+=farWeight;
    dir=mat2(.707107,.707107,-.707107,.707107)*dir;
  }
  return sum/weight;
}`;
/** @param {boolean} advanced */
const toneFragment = advanced => `${PRESENT_HEADER}${AGX}
${advanced ? distanceFocus : ''}
uniform float uOutputScale;
void main() {
  vec3 hdr = texelFetch(uSource, ivec2(gl_FragCoord.xy), 0).rgb;
  ${advanced ? 'hdr=focusFar(vUv,hdr);' : ''}
  pixel = vec4(toneAgx(vUv, hdr) * uOutputScale, 1.0);
}`;

const CACHED_PROBES = `
uniform highp sampler2D uToneCache;
vec3 probe(ivec2 offset) {
  ivec2 last = textureSize(uToneCache, 0) - ivec2(1);
  ivec2 coord = clamp(ivec2(gl_FragCoord.xy) + offset, ivec2(0), last);
  return texelFetch(uToneCache, coord, 0).rgb / ${toneCacheScale};
}
vec3 edgeColor(vec2 uv) {
  return texture(uToneCache, uv).rgb / ${toneCacheScale};
}`;

const DIRECT_PROBES = `${AGX}
vec3 edgeColor(vec2 uv) { return toneAgx(uv, texture(uSource, uv).rgb); }
vec3 probe(ivec2 offset) { return edgeColor(vUv + vec2(offset) * uTexel); }`;

const FXAA = `
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
  vec3 center = probe(ivec2(0));
  float m = luma(center);
  float nw = luma(probe(ivec2(-1,  1)));
  float ne = luma(probe(ivec2( 1,  1)));
  float sw = luma(probe(ivec2(-1, -1)));
  float se = luma(probe(ivec2( 1, -1)));
  float lo = min(m, min(min(nw, ne), min(sw, se)));
  float hi = max(m, max(max(nw, ne), max(sw, se)));
  if (hi - lo < max(0.024, hi * 0.115)) {
    pixel = vec4(center, 1.0);
    return;
  }
  vec2 direction = vec2(nw + sw - ne - se, nw + ne - sw - se);
  float softness = max(0.008, (nw + ne + sw + se) * 0.028);
  direction = clamp(direction / (min(abs(direction.x), abs(direction.y)) + softness), vec2(-6.0), vec2(6.0)) * uTexel;
  // Reuse the filtered display color when the tone cache is available.
  vec3 a = (edgeColor(vUv - direction * 0.162) + edgeColor(vUv + direction * 0.162)) * 0.5;
  vec3 b = a * 0.5 + (edgeColor(vUv - direction * 0.495) + edgeColor(vUv + direction * 0.495)) * 0.25;
  float ba = luma(b);
  pixel = vec4(ba < lo || ba > hi ? a : b, 1.0);
}`;

/**
 * Create HDR render target + quarter-res Depth SSAO + restrained Dual Kawase Bloom + AgX/FXAA pipeline.
 * @param {WebGL2RenderingContext} gl
 * @param {(v: string, f: string, u: string[]) => { p: WebGLProgram, u: Record<string, WebGLUniformLocation | null> }} program
 */
export function createPostProcess(gl, program, advanced = false) {
  gl.getExtension('EXT_color_buffer_float');
  gl.getExtension('EXT_color_buffer_half_float');

  const testTarget = (/** @type {number} */ internalFormat, /** @type {number} */ format, /** @type {number} */ type) => {
    const tex = gl.createTexture();
    const fbo = gl.createFramebuffer();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, internalFormat, 2, 2, 0, format, type, null);
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    const ok = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.deleteFramebuffer(fbo);
    gl.deleteTexture(tex);
    return ok;
  };

  const hdrSpec = testTarget(gl.R11F_G11F_B10F, gl.RGB, gl.UNSIGNED_INT_10F_11F_11F_REV)
    ? { internalFormat: gl.R11F_G11F_B10F, format: gl.RGB, type: gl.UNSIGNED_INT_10F_11F_11F_REV, isHdr: true }
    : testTarget(gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT)
      ? { internalFormat: gl.RGBA16F, format: gl.RGBA, type: gl.HALF_FLOAT, isHdr: true }
      : { internalFormat: gl.RGBA8, format: gl.RGBA, type: gl.UNSIGNED_BYTE, isHdr: false };

  // SwiftShader can lose separate READ/DRAW bindings when Chrome switches GPU
  // contexts between a multisample draw and its resolve. Use the existing FXAA
  // fallback there. Never query or stall the GPU in the frame loop.
  const supportedSamples = (() => {
    if (advanced) {
      const info = gl.getExtension('WEBGL_debug_renderer_info');
      if (info && /SwiftShader/i.test(gl.getParameter(info.UNMASKED_RENDERER_WEBGL))) return [];
    }
    try {
      const colors = Array.from(gl.getInternalformatParameter(gl.RENDERBUFFER, hdrSpec.internalFormat, gl.SAMPLES) ?? []);
      const depths = Array.from(gl.getInternalformatParameter(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, gl.SAMPLES) ?? []);
      return [4, 2].filter(n => colors.includes(n) && depths.includes(n));
    } catch { return []; }
  })();

  /** @typedef {ReturnType<typeof program>['u']} Uniforms */

  // A compact viewport never needs the AO or multilevel Bloom programs.
  // Keep each linked program across later size, AA and quality transitions.
  /** @param {string} fragment @param {string[]} names @param {(u:Uniforms)=>void} configure */
  function pass(fragment, names, configure) {
    /** @type {ReturnType<typeof program> | undefined} */
    let linked;
    return () => {
      const first = !linked;
      linked ??= program(FULLSCREEN_VERTEX, fragment, names);
      gl.useProgram(linked.p);
      if (first) configure(linked.u);
      return linked.u;
    };
  }

  /** @param {boolean} paired */
  function occlusionPrograms(paired) {
    const first = program(FULLSCREEN_VERTEX, filterFragment(paired ? BLOOM_PREFILTER_FRAGMENT : '', SSAO_FRAGMENT),
      ['uDepth', 'uStep', 'uTangent', 'uClip', 'uSource', 'uTexel', 'uParams']);
    let last;
    try {
      last = program(FULLSCREEN_VERTEX, filterFragment(paired ? BLOOM_UP_FRAGMENT : '', SSAO_BLUR_FRAGMENT),
        ['uAo', 'uDepth', 'uStep', 'uClip', 'uSource', 'uDetail', 'uTexel', 'uBlend']);
    } catch (error) {
      gl.deleteProgram(first.p);
      throw error;
    }
    gl.useProgram(first.p);
    gl.uniform1i(first.u.uDepth, 2);
    if (paired) {
      gl.uniform1i(first.u.uSource, 0);
      gl.uniform3f(first.u.uParams, 1.35, 0.35, 0.0);
    }
    gl.useProgram(last.p);
    gl.uniform1i(last.u.uDepth, 2);
    gl.uniform1i(last.u.uAo, 3);
    if (paired) {
      gl.uniform1i(last.u.uSource, 0);
      gl.uniform1i(last.u.uDetail, 1);
      gl.uniform1f(last.u.uBlend, 0.52);
    }
    return { first, last, paired };
  }

  /** @type {ReturnType<typeof occlusionPrograms> | undefined} */
  let separate;
  /** @type {ReturnType<typeof occlusionPrograms> | undefined} */
  let filters;
  let pairUnsupported = false;
  const prefilter = pass(filterFragment(BLOOM_PREFILTER_FRAGMENT), ['uSource', 'uTexel', 'uParams'], u => {
    gl.uniform1i(u.uSource, 0);
    gl.uniform3f(u.uParams, 1.35, 0.35, 0.0);
  });
  const down = pass(BLOOM_DOWN_FRAGMENT, ['uSource', 'uTexel'], u => gl.uniform1i(u.uSource, 0));
  const up = pass(filterFragment(BLOOM_UP_FRAGMENT), ['uSource', 'uDetail', 'uTexel', 'uBlend'], u => {
    gl.uniform1i(u.uSource, 0);
    gl.uniform1i(u.uDetail, 1);
  });
  const hdrUniforms = ['uSource', 'uBloom', 'uAo', 'uExposure', 'uBloomStrength', 'uAoStrength'];
  /** @param {Uniforms} u */
  function hdrSamplers(u) {
    gl.uniform1i(u.uSource, 0);
    gl.uniform1i(u.uBloom, 1);
    gl.uniform1i(u.uAo, 2);
  }
  const tone = pass(toneFragment(advanced), [...hdrUniforms, 'uOutputScale','uDepth','uClip'], u=>{
    hdrSamplers(u);
    if(u.uDepth)gl.uniform1i(u.uDepth,4);
  });
  const fxaaHeader = PRESENT_HEADER + 'uniform vec2 uTexel;\n';
  const cachedFxaa = pass(fxaaHeader + CACHED_PROBES + FXAA, ['uTexel', 'uToneCache'], u => gl.uniform1i(u.uToneCache, 3));
  const directFxaa = pass(fxaaHeader + DIRECT_PROBES + FXAA, [...hdrUniforms, 'uTexel'], hdrSamplers);
  tone();

  const whiteTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, whiteTex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255]));

  /** @typedef {{fbo: WebGLFramebuffer | null, tex: WebGLTexture | null, w: number, h: number, valid: boolean}} Mip */
  /** @returns {Mip} */
  const createMip = () => ({ fbo: null, tex: null, w: 0, h: 0, valid: false });
  const bloom = {
    nearMip: createMip(),
    middleMip: createMip(),
    farMip: createMip(),
    upMiddle: createMip(),
    upNear: createMip(),
    ready: false,
  };
  const ssao = {
    pair: false,
    raw: createMip(),
    blur: createMip(),
    ready: false,
  };
  const toneCache = createMip();
  const sampleAttachments = [gl.COLOR_ATTACHMENT0, gl.DEPTH_ATTACHMENT];
  const depthAttachment = [gl.DEPTH_ATTACHMENT];

  /** @returns {{resolve:WebGLFramebuffer|null, color:WebGLTexture|null, depthTex:WebGLTexture|null,
   * msaa:WebGLFramebuffer|null, sampleColor:WebGLRenderbuffer|null, sampleDepth:WebGLRenderbuffer|null}} */
  const emptyTargets = () => ({
    resolve: null, color: null, depthTex: null, msaa: null, sampleColor: null, sampleDepth: null,
  });
  const scene = {
    compact: false,
    reduced: false, viewWidth: 0, viewHeight: 0,
    effects: false,
    width: 0, height: 0, mode: '', samples: 0, valid: false,
    ...emptyTargets(),
  };

  function configureTex(/** @type {WebGLTexture | null} */ tex, /** @type {number} */ w, /** @type {number} */ h,
    /** @type {number} */ internalFormat, /** @type {number} */ format, /** @type {number} */ type, filter = /** @type {number} */ (gl.LINEAR)) {
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, null);
  }

  function ensureMip(/** @type {Mip} */ mip, /** @type {number} */ w, /** @type {number} */ h,
    internalFormat = /** @type {number} */ (hdrSpec.internalFormat), format = /** @type {number} */ (hdrSpec.format), type = /** @type {number} */ (hdrSpec.type)) {
    if (mip.w === w && mip.h === h) return mip.valid;
    mip.fbo ??= gl.createFramebuffer();
    mip.tex ??= gl.createTexture();
    mip.w = w; mip.h = h;
    if (!mip.fbo || !mip.tex) return rejectMip(mip);
    configureTex(mip.tex, w, h, internalFormat, format, type, gl.LINEAR);
    gl.bindFramebuffer(gl.FRAMEBUFFER, mip.fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, mip.tex, 0);
    mip.valid = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    return mip.valid || rejectMip(mip);
  }

  /** Remember the failed size. Do not retry a full-screen cache every frame.
   * @param {Mip} mip */
  function rejectMip(mip) {
    const { w, h } = mip;
    releaseMip(mip);
    mip.w = w;
    mip.h = h;
    return false;
  }

  /** @param {Mip} mip */
  function releaseMip(mip) {
    if (!mip.fbo && !mip.tex && !mip.w && !mip.h) return;
    gl.deleteFramebuffer(mip.fbo);
    gl.deleteTexture(mip.tex);
    Object.assign(mip, createMip());
  }

  function releaseSamples() {
    gl.deleteFramebuffer(scene.msaa);
    gl.deleteRenderbuffer(scene.sampleColor);
    gl.deleteRenderbuffer(scene.sampleDepth);
    scene.msaa = scene.sampleColor = scene.sampleDepth = null;
    scene.samples = 0;
  }

  function release() {
    releaseSamples();
    gl.deleteFramebuffer(scene.resolve);
    gl.deleteTexture(scene.color);
    gl.deleteTexture(scene.depthTex);
    Object.assign(scene, emptyTargets(), { valid: false, width: 0, height: 0, mode: '' });
    for (const mip of [bloom.nearMip, bloom.middleMip, bloom.farMip, bloom.upMiddle, bloom.upNear,
      ssao.raw, ssao.blur, toneCache]) releaseMip(mip);
    ssao.pair = ssao.ready = bloom.ready = false;
  }

  // The default framebuffer includes depth and can still display the
  // scene. Free partial allocations and retry on the next size or resume.
  function rejectScene() {
    const { width, height, mode } = scene;
    release();
    Object.assign(scene, { width, height, mode });
    return null;
  }

  /** @param {Mip} target @param {WebGLTexture|null} tex */
  function pairTarget(target, tex) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, target.fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, tex, 0);
    gl.drawBuffers(tex ? [gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1] : [gl.COLOR_ATTACHMENT0]);
    return !tex || gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
  }

  /** @param {number} width @param {number} height @param {boolean} compact @param {boolean} effects */
  function configureEffects(width, height, compact, effects) {
    // Detach before resizing either texture: a half-resized framebuffer
    // isn't necessarily complete. Keep the two independent paths as fallback.
    if (ssao.pair) {
      pairTarget(ssao.raw, null);
      pairTarget(ssao.blur, null);
      ssao.pair = false;
    }
    const w4 = Math.max(2, width >> 2), h4 = Math.max(2, height >> 2);
    const w8 = Math.max(2, width >> 3), h8 = Math.max(2, height >> 3);
    bloom.ready = effects && ensureMip(bloom.nearMip, w4, h4);
    ssao.ready = false;
    if (!effects) releaseMip(bloom.nearMip);
    if (effects && !compact) {
      bloom.ready = ensureMip(bloom.middleMip, w8, h8) &&
        ensureMip(bloom.farMip, Math.max(2, w8 >> 1), Math.max(2, h8 >> 1)) &&
        ensureMip(bloom.upMiddle, w8, h8) && ensureMip(bloom.upNear, w4, h4) && bloom.ready;
      ssao.ready = ensureMip(ssao.raw, w4, h4, gl.R8, gl.RED, gl.UNSIGNED_BYTE) &&
        ensureMip(ssao.blur, w4, h4, gl.R8, gl.RED, gl.UNSIGNED_BYTE);
      if (!filters && !pairUnsupported && ssao.ready && bloom.ready) {
        try { filters = occlusionPrograms(true); }
        catch { pairUnsupported = true; }
      }
      if (filters && ssao.ready && bloom.ready) {
        ssao.pair = pairTarget(ssao.raw, bloom.nearMip.tex) && pairTarget(ssao.blur, bloom.upNear.tex);
        if (!ssao.pair) {
          pairTarget(ssao.raw, null);
          pairTarget(ssao.blur, null);
        }
      }
    } else {
      for (const mip of [bloom.middleMip, bloom.farMip, bloom.upMiddle, bloom.upNear, ssao.raw, ssao.blur]) releaseMip(mip);
    }
  }

  function attachBuffer(/** @type {WebGLRenderbuffer | null} */ buf, /** @type {number} */ attachment, /** @type {number} */ fmt, /** @type {number} */ w, /** @type {number} */ h, samples = 0) {
    gl.bindRenderbuffer(gl.RENDERBUFFER, buf);
    if (samples) gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, fmt, w, h);
    else gl.renderbufferStorage(gl.RENDERBUFFER, fmt, w, h);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, attachment, gl.RENDERBUFFER, buf);
  }

  function bindTex(/** @type {number} */ slot, /** @type {WebGLTexture | null} */ tex) {
    gl.activeTexture(gl.TEXTURE0 + slot);
    gl.bindTexture(gl.TEXTURE_2D, tex);
  }

  /** Reuse a complete, matching tone target only. Resize and manual AA use the regular path.
   * @param {number} width @param {number} height @param {string} aa */
  function sceneScale(width, height, aa, requested = 1) {
    return aa === 'fxaa' && toneCache.valid && toneCache.w === width && toneCache.h === height ? requested : 1;
  }

  /** @param {number} width @param {number} height @param {string} aa @param {boolean} compact @param {boolean} effects */
  function beginScene(width, height, aa, compact, effects, scale = 1) {
    const mode = aa || 'off';
    const sizeChanged = scene.width !== width || scene.height !== height;
    const effectsChanged = scene.compact !== compact || scene.effects !== effects;
    if (sizeChanged || scene.mode !== mode || effectsChanged) {
      if (sizeChanged || scene.mode !== mode) releaseSamples();
      // On a downsize, discard the larger old targets before allocating the
      // next multisample pair. Neither attachment carries data across frames.
      const shrinking = sizeChanged && scene.width * scene.height > width * height;
      if (mode === 'off' || shrinking) releaseMip(toneCache);
      if (shrinking && scene.depthTex) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, scene.resolve);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, null, 0);
        gl.deleteTexture(scene.depthTex);
        scene.depthTex = null;
      }
      scene.compact = compact;
      scene.effects = effects;
      scene.width = width; scene.height = height; scene.mode = mode;
      if (sizeChanged) {
        scene.resolve ??= gl.createFramebuffer();
        scene.color ??= gl.createTexture();
        if (!scene.resolve || !scene.color) return rejectScene();
        configureTex(scene.color, width, height, hdrSpec.internalFormat, hdrSpec.format, hdrSpec.type, gl.LINEAR);
        gl.bindFramebuffer(gl.FRAMEBUFFER, scene.resolve);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, scene.color, 0);
      } else if (!scene.valid) return null;
      if (sizeChanged || effectsChanged) configureEffects(width, height, compact, effects);
      if (supportedSamples.length && !scene.samples && (mode === 'msaa' || mode === 'msaa2')) {
        scene.msaa = gl.createFramebuffer();
        scene.sampleColor = gl.createRenderbuffer();
        scene.sampleDepth = gl.createRenderbuffer();
        gl.bindFramebuffer(gl.FRAMEBUFFER, scene.msaa);
        for (const count of supportedSamples) {
          if (!scene.msaa || !scene.sampleColor || !scene.sampleDepth) break;
          if (mode === 'msaa2' && count > 2) continue;
          attachBuffer(scene.sampleColor, gl.COLOR_ATTACHMENT0, hdrSpec.internalFormat, width, height, count);
          attachBuffer(scene.sampleDepth, gl.DEPTH_ATTACHMENT, gl.DEPTH_COMPONENT24, width, height, count);
          if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE) {
            scene.samples = count;
            break;
          }
        }
        if (!scene.samples) releaseSamples();
      }
      // MSAA already supplies per-sample depth. The resolve target only
      // needs a full-sized depth texture for SSAO or single-sample drawing.
      const needsDepth = !scene.samples || ssao.ready;
      if (sizeChanged || needsDepth !== Boolean(scene.depthTex)) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, scene.resolve);
        if (needsDepth) {
          scene.depthTex ??= gl.createTexture();
          if (!scene.depthTex) return rejectScene();
          configureTex(scene.depthTex, width, height, gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, gl.NEAREST);
          gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.NONE);
        } else if (scene.depthTex) {
          gl.deleteTexture(scene.depthTex);
          scene.depthTex = null;
        }
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, scene.depthTex, 0);
        scene.valid = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
        if (!scene.valid) return rejectScene();
      }
      // Link while configuring the targets, before submitting any scene
      // draws. Subsequent visits and automatic scale changes reuse the links.
      if (bloom.ready) {
        if (!ssao.pair) prefilter();
        if (!compact) { down(); up(); }
      }
      if (ssao.ready && !ssao.pair) separate ??= occlusionPrograms(false);
      if (mode !== 'off') {
        if (ensureMip(toneCache, width, height, gl.RGB10_A2, gl.RGBA, gl.UNSIGNED_INT_2_10_10_10_REV)) cachedFxaa();
        else directFxaa();
      }
    }
    if (!scene.valid) return null;
    scene.reduced = scale < 1;
    scene.viewWidth = Math.max(1, Math.round(width * scale));
    scene.viewHeight = Math.max(1, Math.round(height * scale));
    gl.bindFramebuffer(gl.FRAMEBUFFER, scene.samples ? scene.msaa : scene.resolve);
    gl.viewport(0, 0, scene.viewWidth, scene.viewHeight);
    return scene;
  }

  /**
   * @param {number} width @param {number} height
   * @param {number} exposure @param {number} bloomStrength @param {number} aoStrength
   * @param {boolean} direct
   */
  function drawPresent(width, height, exposure, bloomStrength, aoStrength, direct, outputScale = 1, near=0, far=0) {
    const u = direct ? directFxaa() : tone();
    if (direct) gl.uniform2f(u.uTexel, 1 / width, 1 / height);
    else gl.uniform1f(u.uOutputScale, outputScale);
    if(u.uClip) {
      bindTex(4,near>0?scene.depthTex:whiteTex);
      gl.uniform2f(u.uClip,near,far);
    }
    gl.uniform1f(u.uExposure, exposure);
    gl.uniform1f(u.uBloomStrength, bloomStrength);
    gl.uniform1f(u.uAoStrength, aoStrength);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }

  /**
   * @param {number} width @param {number} height @param {string} aa
   * @param {{ tangent?: number[], near?: number, far?: number }} camera
   * @param {number} exposure @param {number} bloomStrength @param {number} aoStrength
   */
  function present(width, height, aa, camera, exposure = 0.95, bloomStrength = 0.09, aoStrength = 0.45, daylight=false) {
    if (!scene.valid) return false;
    const runSsao = ssao.ready && aoStrength > 0.01 && Array.isArray(camera?.tangent);
    const fxaa=aa!=='off',useToneCache=fxaa&&toneCache.valid;
    const focus=daylight&&advanced&&runSsao&&!scene.reduced&&(useToneCache||!fxaa);
    const nearFocus=focus ? camera.near??.56 : 0, farFocus=focus ? camera.far??1200 : 0;
    const aoPass=()=>ssao.pair && filters ? filters : (separate ??= occlusionPrograms(false));
    const commands={
      resolve() {
        if (scene.samples) {
          // Initialize the destination while bound to both targets. ANGLE can
          // otherwise alias the read attachment during lazy clearing after resize.
          gl.bindFramebuffer(gl.FRAMEBUFFER, scene.resolve);
          gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
          gl.bindFramebuffer(gl.READ_FRAMEBUFFER, scene.msaa);
          gl.blitFramebuffer(0, 0, width, height, 0, 0, width, height,
            gl.COLOR_BUFFER_BIT | (runSsao ? gl.DEPTH_BUFFER_BIT : 0), gl.NEAREST);
        } else if (!runSsao) {
          gl.invalidateFramebuffer(gl.FRAMEBUFFER, depthAttachment);
        }

        gl.disable(gl.DEPTH_TEST);
        gl.bindVertexArray(null);
      },
      upscale() {
        // Keep UVs aligned with the original HDR texture. Tone-map just the
        // rendered rectangle, then scale it without sampling its unused border.
        const { viewWidth, viewHeight } = scene;
        gl.bindFramebuffer(gl.FRAMEBUFFER, toneCache.fbo);
        gl.viewport(0, 0, width, height);
        gl.enable(gl.SCISSOR_TEST);
        gl.scissor(0, 0, viewWidth, viewHeight);
        bindTex(0, scene.color);
        bindTex(1, whiteTex);
        bindTex(2, whiteTex);
        drawPresent(width, height, exposure, 0, 0, false);
        gl.disable(gl.SCISSOR_TEST);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, toneCache.fbo);
        gl.blitFramebuffer(0, 0, viewWidth, viewHeight, 0, 0, width, height, gl.COLOR_BUFFER_BIT, gl.LINEAR);
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
      },
      occlusion() {
        const tangent = /** @type {number[]} */ (camera.tangent);
        const near = camera.near ?? 0.56, far = camera.far ?? 1200;
        const {first,paired}=aoPass();
        gl.bindFramebuffer(gl.FRAMEBUFFER, ssao.raw.fbo);
        gl.viewport(0, 0, ssao.raw.w, ssao.raw.h);
        gl.useProgram(first.p);
        bindTex(2, scene.depthTex);
        gl.uniform2f(first.u.uStep, 1 / ssao.raw.w, 1 / ssao.raw.h);
        gl.uniform2f(first.u.uTangent, tangent[0], tangent[1]);
        gl.uniform2f(first.u.uClip, near, far);
        if (paired) {
          bindTex(0, scene.color);
          gl.uniform2f(first.u.uTexel, 1 / width, 1 / height);
        }
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      },
      blur() {
        const {last,paired}=aoPass();
        const near=camera.near ?? .56, far=camera.far ?? 1200;
        gl.bindFramebuffer(gl.FRAMEBUFFER, ssao.blur.fbo);
        gl.useProgram(last.p);
        bindTex(3, ssao.raw.tex);
        gl.uniform2f(last.u.uStep, 1 / ssao.blur.w, 1 / ssao.blur.h);
        gl.uniform2f(last.u.uClip, near, far);
        if (paired) {
          gl.viewport(0, 0, ssao.blur.w, ssao.blur.h);
          bindTex(0, bloom.upMiddle.tex);
          bindTex(1, bloom.nearMip.tex);
          gl.uniform2f(last.u.uTexel, 1 / bloom.upMiddle.w, 1 / bloom.upMiddle.h);
        }
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      },
      prefilter() {
        gl.bindFramebuffer(gl.FRAMEBUFFER, bloom.nearMip.fbo);
        gl.viewport(0, 0, bloom.nearMip.w, bloom.nearMip.h);
        const u = prefilter();
        bindTex(0, scene.color);
        gl.uniform2f(u.uTexel, 1 / width, 1 / height);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      },
      downHalf() {
        downsample(down(), bloom.nearMip, bloom.middleMip);
      },
      downQuarter() {
        downsample(down(), bloom.middleMip, bloom.farMip);
      },
      upHalf() {
        upsample(up(), bloom.farMip, bloom.middleMip, bloom.upMiddle, 0.55);
      },
      upFull() {
        upsample(up(), bloom.upMiddle, bloom.nearMip, bloom.upNear, 0.52);
      },
      tone() {
        const presentAoStrength = runSsao ? aoStrength : 0;
        const presentBloomStrength = bloom.ready ? bloomStrength : 0;
        gl.viewport(0, 0, width, height);
        bindTex(0, scene.color);
        bindTex(1, bloom.ready ? (scene.compact ? bloom.nearMip.tex : bloom.upNear.tex) : whiteTex);
        bindTex(2, runSsao ? ssao.blur.tex : whiteTex);
        if (useToneCache) {
          gl.bindFramebuffer(gl.FRAMEBUFFER, toneCache.fbo);
          drawPresent(width, height, exposure, presentBloomStrength, presentAoStrength, false, toneCacheScale,nearFocus,farFocus);
          bindTex(3, toneCache.tex);
        } else {
          gl.bindFramebuffer(gl.FRAMEBUFFER, null);
          drawPresent(width, height, exposure, presentBloomStrength, presentAoStrength, fxaa,1,nearFocus,farFocus);
        }
      },
      fxaa() {
        gl.bindFramebuffer(gl.FRAMEBUFFER,null);
        gl.uniform2f(cachedFxaa().uTexel, 1 / width, 1 / height);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      },
    };
    if(advanced){
      const graph=presentationGraph({ao:runSsao,paired:ssao.pair,bloom:bloom.ready,
        compact:scene.compact,reduced:scene.reduced,fxaa:useToneCache,focus});
      lastPasses=graph.steps;
      graph.execute(commands,retire);
    } else {
      commands.resolve();
      retire('samples');
      if(scene.reduced)commands.upscale();
      else {
        const pair=runSsao&&ssao.pair;
        if(runSsao)commands.occlusion();
        if(runSsao&&!pair)commands.blur();
        if(bloom.ready){
          if(!pair)commands.prefilter();
          if(!scene.compact){
            commands.downHalf();
            commands.downQuarter();
            commands.upHalf();
            if(pair)commands.blur();
            else commands.upFull();
          }
        }
        commands.tone();
        if(useToneCache)commands.fxaa();
      }
    }
    gl.enable(gl.DEPTH_TEST);
    return true;
  }

  /** @type {readonly string[]} */
  let lastPasses=[];
  /** @param {string} key */
  function retire(key){
    if(key==='samples' && scene.samples) gl.invalidateFramebuffer(gl.READ_FRAMEBUFFER,sampleAttachments);
  }

  /** @param {Uniforms} u @param {Mip} src @param {Mip} dst */
  function downsample(u, src, dst) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, dst.fbo);
    gl.viewport(0, 0, dst.w, dst.h);
    bindTex(0, src.tex);
    gl.uniform2f(u.uTexel, 1 / src.w, 1 / src.h);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }

  /** @param {Uniforms} u @param {Mip} src @param {Mip} detail @param {Mip} dst @param {number} blend */
  function upsample(u, src, detail, dst, blend) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, dst.fbo);
    gl.viewport(0, 0, dst.w, dst.h);
    bindTex(0, src.tex);
    bindTex(1, detail.tex);
    gl.uniform2f(u.uTexel, 1 / src.w, 1 / src.h);
    gl.uniform1f(u.uBlend, blend);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }

  return {
    hdrSpec,
    release,
    sceneScale,
    beginScene,
    present,
    get passes(){return lastPasses;},
    get samples() { return scene.samples; },
  };
}
