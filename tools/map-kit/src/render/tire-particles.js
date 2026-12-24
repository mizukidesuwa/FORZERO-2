// @ts-check

import { tirePresentation as rules } from '../data/ride-presentation.js';

const stateSize = 12;
const UPDATE_VERTEX = `#version 300 es
precision highp float;
layout(location=0) in vec4 aPosition;
layout(location=1) in vec4 aVelocity;
layout(location=2) in vec4 aStyle;
uniform float uStep;
uniform vec4 uEmit0, uEmit1;
uniform ivec4 uSpawn;
uniform vec2 uHeading;
uniform float uSpeed, uSeed;
out vec4 pPosition;
out vec4 pVelocity;
out vec4 pStyle;
float randomValue(float seed) {
  return fract(sin(seed * 12.9898) * 43758.5453);
}
void main() {
  int slot = (gl_VertexID - uSpawn.x + ${rules.particleLimit}) % ${rules.particleLimit};
  if (slot < uSpawn.y) {
    vec4 contact = slot < uSpawn.z ? uEmit0 : uEmit1;
    float seed = float(gl_VertexID) + uSeed * 131.0;
    bool isSplash = contact.w == 4.0;
    bool wet = contact.w == 2.0 || isSplash;
    bool grit = contact.w == 3.0 && randomValue(seed) < 0.31;
    float pSeed = randomValue(seed + 7.0);
    bool isMist = wet && pSeed < 0.70;
    bool isDrop = wet && !isMist;
    float life = isMist ? 0.28 + randomValue(seed + 1.0) * 0.22
      : isDrop ? 0.22 + randomValue(seed + 1.0) * 0.18
      : grit ? 0.24 + randomValue(seed + 1.0) * 0.20 : 0.48 + randomValue(seed + 1.0) * 0.42;
    vec2 side = vec2(uHeading.y, -uHeading.x);
    float back = (isMist ? 0.25 : 0.15) + randomValue(seed + 2.0) * min(isMist ? 4.2 : 3.5, uSpeed * (isMist ? 0.30 : 0.25));
    float lateral = (randomValue(seed + 3.0) - 0.5) * (isMist ? 1.15 : isDrop ? (isSplash ? 2.40 : 1.50) : 1.65);
    vec2 p = contact.xz + side * ((randomValue(seed + 4.0) - 0.5) * 0.09);
    vec2 v = -uHeading * back + side * lateral;
    float up = isMist ? (0.18 + randomValue(seed + 5.0) * 0.26 + (isSplash ? 0.12 : 0.0))
      : isDrop ? (isSplash ? (0.65 + randomValue(seed + 5.0) * 0.55) : (0.28 + randomValue(seed + 5.0) * 0.34))
      : grit ? (1.05 + randomValue(seed + 5.0) * 1.75) : (0.39 + randomValue(seed + 5.0) * 0.66);
    float radius = isMist ? 0.056 + randomValue(seed + 6.0) * 0.042
      : isDrop ? 0.009 + randomValue(seed + 6.0) * 0.009
      : grit ? 0.010 + randomValue(seed + 6.0) * 0.020 : 0.061 + randomValue(seed + 6.0) * 0.071;
    pPosition = vec4(p.x, contact.y + (isMist ? 0.04 : 0.025), p.y, 0.0);
    pVelocity = vec4(v.x, up, v.y, life);
    float styleKind = isMist ? 2.0 : isDrop ? 4.0 : grit ? 3.0 : 1.0;
    pStyle = vec4(styleKind, contact.y, radius, pSeed);
    gl_Position = vec4(0.0);
    return;
  }
  float kind = aStyle.x;
  float age = aPosition.w + uStep;
  vec3 p = aPosition.xyz, v = aVelocity.xyz;
  if (age < aVelocity.w) {
    float dust = 1.0 - step(1.5, kind);
    float mist = step(1.5, kind) * (1.0 - step(2.5, kind));
    float drag = mix(mix(1.7, 3.1, dust), 3.1, mist);
    float gravity = mix(mix(-8.2, 0.22, dust), -1.4, mist);
    v.xz *= max(0.0, 1.0 - drag * uStep);
    v.y += gravity * uStep;
    p += v * uStep;
    if (p.y < aStyle.y) {
      p.y = aStyle.y;
      v.y = max(0.0, -v.y * 0.22);
      v.xz *= 0.68;
    }
  }
  pPosition = vec4(p, age);
  pVelocity = vec4(v, aVelocity.w);
  pStyle = aStyle;
  gl_Position = vec4(0.0);
}`;
const UPDATE_FRAGMENT = `#version 300 es
precision highp float;
void main() {}`;

const drawVertex = (softSpray=false) => `#version 300 es
precision highp float;
layout(location=0) in vec4 aPosition;
layout(location=1) in vec4 aVelocity;
layout(location=2) in vec4 aStyle;
uniform mat4 uVp;
uniform vec3 uRight, uUp, uEye;
out vec2 vCorner;
out float vFade;
flat out float vKind;
flat out float vSeed;
void main() {
  float t = aPosition.w / max(aVelocity.w, 0.001);
  vCorner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
  vKind = aStyle.x;
  vSeed = aStyle.w;
  vFade = (1.0 - smoothstep(0.42, 1.0, t)) * (1.0 - smoothstep(18.0, 38.0, distance(aPosition.xyz, uEye)));
  if (t >= 1.0) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    return;
  }
  float dust = 1.0 - step(1.5, vKind);
  float mist = step(1.5, vKind) * (1.0 - step(2.5, vKind));
  float drop = step(3.5, vKind);
  float r = aStyle.z * (1.0 + t * (dust * 1.45 + mist * 0.55));
  ${softSpray ? `// Keep spray close to the contact patch and fade before it reaches the camera.
  vFade *= 1.0 - (mist + drop) * (0.62 + 0.38 * smoothstep(0.14, 0.58, t));
  r *= 1.0 - 0.23 * mist;` : ''}
  float height = r * (1.0 + drop * 0.25);
  vec3 world = aPosition.xyz + uRight * (vCorner.x * r) + uUp * (vCorner.y * height);
  gl_Position = uVp * vec4(world, 1.0);
}`;
const DRAW_FRAGMENT = `#version 300 es
precision highp float;
in vec2 vCorner;
in float vFade;
flat in float vKind, vSeed;
uniform vec3 uFill;
out vec4 pixel;
void main() {
  float d2 = dot(vCorner, vCorner);
  float rim = 1.0 - smoothstep(0.24, 1.0, d2);
  if (vKind < 1.5) {
    float soft = 0.62 + 0.38 * sqrt(max(0.0, 1.0 - d2));
    float facet = smoothstep(-0.65, 0.7, vCorner.y + 0.38 * vCorner.x);
    vec3 dirt = mix(vec3(0.30, 0.19, 0.105), vec3(0.70, 0.51, 0.29), facet);
    pixel = vec4(dirt * uFill * soft, rim * vFade * (0.19 + vSeed * 0.18));
  } else if (vKind < 2.5) {
    float mist = exp(-d2 * 3.1) * rim;
    pixel = vec4(uFill * vec3(0.76, 0.81, 0.85), mist * vFade * (0.16 + vSeed * 0.09));
  } else if (vKind < 3.5) {
    float angular = 1.0 - smoothstep(0.55, 0.73, max(abs(vCorner.x + vCorner.y * 0.37), abs(vCorner.y)));
    pixel = vec4(mix(vec3(0.22, 0.15, 0.10), vec3(0.64, 0.51, 0.38), step(-0.18, vCorner.y)) * uFill,
      angular * vFade * 0.82);
  } else {
    pixel = vec4(uFill * vec3(0.86, 0.91, 0.95), rim * vFade * 0.48);
  }
}`;

/** @typedef {{ eye: number[], right: number[], up: number[], vp: Float32Array }} ParticleCamera */
/** @typedef {(vertex: string, fragment: string, uniforms: string[], feedback?: string[]) => { p: WebGLProgram, u: Record<string, WebGLUniformLocation | null> }} Program */

/** @param {WebGL2RenderingContext} gl @param {Program} program @param {boolean} [softSpray] */
export function createTireParticles(gl, program, softSpray=false) {
  const update = program(UPDATE_VERTEX, UPDATE_FRAGMENT, ['uStep', 'uEmit0', 'uEmit1', 'uSpawn', 'uHeading', 'uSpeed', 'uSeed'],
    ['pPosition', 'pVelocity', 'pStyle']);
  const draw = program(drawVertex(softSpray), DRAW_FRAGMENT, ['uVp', 'uRight', 'uUp', 'uEye', 'uFill']);
  const feedback = gl.createTransformFeedback();
  const emissions = [new Float32Array(4), new Float32Array(4)];
  const queued = [0, 0];
  const slots = Array.from({ length: 2 }, () => {
    const buffer = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.bufferData(gl.ARRAY_BUFFER, rules.particleLimit * stateSize * Float32Array.BYTES_PER_ELEMENT, gl.DYNAMIC_COPY);
    const vaos = [0, 1].map(divisor => {
      const vao = gl.createVertexArray();
      gl.bindVertexArray(vao);
      for (let i = 0; i < 3; i++) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, 4, gl.FLOAT, false, stateSize * 4, i * 16);
        gl.vertexAttribDivisor(i, divisor);
      }
      return vao;
    });
    return { buffer, updateVao: vaos[0], drawVao: vaos[1] };
  });
  gl.bindVertexArray(null);
  gl.bindBuffer(gl.ARRAY_BUFFER, null);
  let read = 0, writeAt = 0, count = 0, sequence = 0, lastAlive = -Infinity, heading = 0, speed = 0;

  function reset() {
    read = writeAt = count = sequence = 0;
    queued.fill(0);
    lastAlive = -Infinity;
  }

  /** @param {number} clock */
  function begin(clock) {
    if (clock >= lastAlive) {
      writeAt = 0;
      count = 0;
    }
  }

  /**
   * @param {number} wheel
   * @param {number} amount
   * @param {readonly number[]} point
   * @param {number} direction
   * @param {number} velocity
   * @param {boolean} wet
   * @param {boolean} gravel
   * @param {boolean} [puddleSplash]
   */
  function spawn(wheel, amount, point, direction, velocity, wet, gravel, puddleSplash = false) {
    queued[wheel] = amount;
    emissions[wheel].set([point[0], point[1], point[2], puddleSplash ? 4 : wet ? 2 : gravel ? 3 : 1]);
    heading = direction;
    speed = velocity;
  }

  /** @param {ParticleCamera} camera @param {number} step @param {number} clock @param {number[]} fill */
  function render(camera, step, clock, fill) {
    const emit = queued[0] + queued[1];
    if (emit) {
      count = Math.min(rules.particleLimit, Math.max(count, writeAt + emit));
      lastAlive = clock + .9;
    }
    if (!count || clock >= lastAlive) return;

    if (step > 0) {
      const next = 1 - read;
      gl.useProgram(update.p);
      gl.uniform1f(update.u.uStep, step);
      gl.uniform4i(update.u.uSpawn, writeAt, emit, queued[0], 0);
      if (emit) {
        gl.uniform4fv(update.u.uEmit0, emissions[0]);
        gl.uniform4fv(update.u.uEmit1, emissions[1]);
        gl.uniform2f(update.u.uHeading, Math.cos(heading), Math.sin(heading));
        gl.uniform1f(update.u.uSpeed, speed);
        gl.uniform1f(update.u.uSeed, sequence);
        sequence = (sequence + 1) % 4096;
        writeAt = (writeAt + emit) % rules.particleLimit;
        queued.fill(0);
      }
      gl.bindVertexArray(slots[read].updateVao);
      gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, feedback);
      gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, slots[next].buffer);
      gl.enable(gl.RASTERIZER_DISCARD);
      gl.beginTransformFeedback(gl.POINTS);
      gl.drawArrays(gl.POINTS, 0, count);
      gl.endTransformFeedback();
      gl.disable(gl.RASTERIZER_DISCARD);
      gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, null);
      gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);
      read = next;
    }

    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    gl.useProgram(draw.p);
    gl.uniformMatrix4fv(draw.u.uVp, false, camera.vp);
    gl.uniform3fv(draw.u.uRight, camera.right);
    gl.uniform3fv(draw.u.uUp, camera.up);
    gl.uniform3fv(draw.u.uEye, camera.eye);
    gl.uniform3fv(draw.u.uFill, fill);
    gl.bindVertexArray(slots[read].drawVao);
    gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, count);
    gl.bindVertexArray(null);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
  }

  return { begin, reset, spawn, render,
    visible: (/** @type {number} */ clock) => queued[0] + queued[1] > 0 || (count > 0 && clock < lastAlive) };
}
