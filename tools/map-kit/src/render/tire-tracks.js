// @ts-check

import { tirePresentation as rules } from '../data/ride-presentation.js';

const TRACK_VERTEX = `#version 300 es
precision highp float;
layout(location=0) in vec4 aStart;
layout(location=1) in vec4 aEnd;
layout(location=2) in vec2 aStyle;
uniform mat4 uVp;
uniform vec3 uEye;
uniform float uClock;
out float vAcross, vStrength, vWet;
void main() {
  float along = float(gl_VertexID >> 1);
  vAcross = float(gl_VertexID & 1) * 2.0 - 1.0;
  vec3 p = mix(aStart.xyz, aEnd.xyz, along);
  vec2 delta = aEnd.xz - aStart.xz;
  vec2 side = normalize(vec2(-delta.y, delta.x));
  p.xz += side * (vAcross * aStyle.x);
  float age = uClock - aStart.w;
  float fade = 1.0 - smoothstep(${rules.markLifetime * .40}, ${rules.markLifetime.toFixed(1)}, age);
  vStrength = fade * aEnd.w * (1.0 - smoothstep(22.0, 45.0, length(p - uEye)));
  vWet = aStyle.y;
  gl_Position = fade > 0.0 ? uVp * vec4(p, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}`;

const TRACK_FRAGMENT = `#version 300 es
precision highp float;
in float vAcross, vStrength, vWet;
out vec4 pixel;
void main() {
  float edge = 1.0 - smoothstep(0.43, 1.0, abs(vAcross));
  vec3 color = mix(vec3(0.045, 0.033, 0.024), vec3(0.059, 0.070, 0.075), vWet);
  pixel = vec4(color, edge * vStrength);
}`;

/** @typedef {{ vp: Float32Array, eye: number[] }} TrackCamera */
/** @typedef {(vertex: string, fragment: string, uniforms: string[]) => { p: WebGLProgram, u: Record<string, WebGLUniformLocation | null> }} Program */

/** @param {WebGL2RenderingContext} gl @param {Program} program */
export function createTireTracks(gl, program) {
  const draw = program(TRACK_VERTEX, TRACK_FRAGMENT, ['uVp', 'uEye', 'uClock']);
  const vao = gl.createVertexArray(), buffer = gl.createBuffer();
  const words = 10;
  const bytes = words * Float32Array.BYTES_PER_ELEMENT;
  const row = new Float32Array(words);
  gl.bindVertexArray(vao);
  gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
  gl.bufferData(gl.ARRAY_BUFFER, rules.markLimit * bytes, gl.DYNAMIC_DRAW);
  for (const [index, size, offset] of [[0, 4, 0], [1, 4, 16], [2, 2, 32]]) {
    gl.enableVertexAttribArray(index);
    gl.vertexAttribPointer(index, size, gl.FLOAT, false, bytes, offset);
    gl.vertexAttribDivisor(index, 1);
  }
  gl.bindVertexArray(null);
  gl.bindBuffer(gl.ARRAY_BUFFER, null);
  let count = 0, cursor = 0, last = -Infinity;

  /** @param {readonly number[]} from @param {readonly number[]} to
   * @param {number} clock @param {number} strength @param {number} width @param {boolean} wet */
  function addMark(from, to, clock, strength, width, wet) {
    row.set([from[0], from[1], from[2], clock, to[0], to[1], to[2], strength, width, wet ? 1 : 0]);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.bufferSubData(gl.ARRAY_BUFFER, cursor * bytes, row);
    gl.bindBuffer(gl.ARRAY_BUFFER, null);
    cursor = (cursor + 1) % rules.markLimit;
    count = Math.min(count + 1, rules.markLimit);
    last = clock;
  }

  function reset() {
    cursor = count = 0;
    last = -Infinity;
  }

  /** @param {TrackCamera} camera @param {number} clock */
  function render(camera, clock) {
    if (!count || clock - last >= rules.markLifetime) return;
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    gl.useProgram(draw.p);
    gl.uniformMatrix4fv(draw.u.uVp, false, camera.vp);
    gl.uniform3fv(draw.u.uEye, camera.eye);
    gl.uniform1f(draw.u.uClock, clock);
    gl.bindVertexArray(vao);
    gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, count);
    gl.bindVertexArray(null);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
  }

  return { addMark, reset, render };
}
