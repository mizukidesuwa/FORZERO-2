// @ts-check

import { clamp, mix, transform } from '../core/math.js';
import { bikeLampMounts, localLampLight as rules } from '../data/ride-presentation.js';

const slots = rules.streetLimit + 2;
const range = rules.radius + rules.transition;
const rangeSquared = range * range;
const block = `
layout(std140) uniform RidingLights {
  vec4 uLightSite[${slots}];
  vec4 uLightRgb[${slots}];
  vec4 uLightLens[${slots}];
  vec4 uStreetLightBounds;
};`;

export const LOCAL_LIGHT_FRAGMENT = `${block}
uniform int uStreetLightCount;
vec3 streetLightAt(vec3 world, vec3 normal) {
  vec3 light = vec3(0.0);
  if (any(lessThan(world.xz, uStreetLightBounds.xy)) || any(greaterThan(world.xz, uStreetLightBounds.zw))) return light;
  const float radiusSquared = ${rules.radius * rules.radius};
  for (int i = 0; i < uStreetLightCount; ++i) {
    vec3 delta = uLightSite[i].xyz - world;
    float d2 = dot(delta, delta);
    if (d2 >= radiusSquared) continue;
    float facing = max(dot(normal, delta) * inversesqrt(max(d2, 0.01)), 0.0);
    float fall = 1.0 - d2 / radiusSquared;
    light += uLightRgb[i].rgb * (0.18 + 0.82 * facing) * fall * fall / (1.0 + 0.075 * d2);
  }
  return light;
}`;

const GLOW_VERTEX = `#version 300 es
precision highp float;
${block}
uniform mat4 uVp;
uniform vec3 uEye, uRight, uUp;
out vec2 vCorner;
out vec3 vRadiance;
void main() {
  vec3 center = uLightSite[gl_InstanceID].xyz;
  vec4 lens = uLightLens[gl_InstanceID];
  vec3 toEye = uEye - center;
  float distanceToEye = max(length(toEye), 0.01);
  toEye /= distanceToEye;
  float facing = dot(lens.xyz, lens.xyz) > 0.0 ? smoothstep(-0.05, 0.55, dot(toEye, lens.xyz)) : 1.0;
  vCorner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
  float radius = lens.w + min(distanceToEye * 0.0016, 0.055);
  vec3 point = center + toEye * lens.w + (uRight * vCorner.x + uUp * vCorner.y) * radius;
  gl_Position = uVp * vec4(point, 1.0);
  vRadiance = uLightRgb[gl_InstanceID].rgb * facing * (1.0 - smoothstep(32.0, 75.0, distanceToEye));
}`;

const GLOW_FRAGMENT = `#version 300 es
precision highp float;
in vec2 vCorner;
in vec3 vRadiance;
out vec4 pixel;
void main() {
  float d = dot(vCorner, vCorner);
  float edge = (1.0 - smoothstep(0.0, 1.0, d));
  float lens = edge * (0.28 + 0.72 * (1.0 - smoothstep(0.05, 0.30, d)));
  pixel = vec4(vRadiance, lens);
}`;

/** @typedef {{ rider: { vehicle: string, brake?: number, brakeDeceleration?: number }, pose: { heading: number }, root: Float32Array, firstPerson: boolean }} LampRider */
/** @typedef {{ eye: number[], right: number[], up: number[], vp: Float32Array }} LampCamera */
/** @typedef {(vertex: string, fragment: string, uniforms: string[]) => { p: WebGLProgram, u: Record<string, WebGLUniformLocation | null> }} Program */

/** @param {WebGL2RenderingContext} gl @param {Program} program */
export function createLocalLights(gl, program) {
  const buffer = gl.createBuffer();
  const boundsOffset = slots * 12;
  const packet = new Float32Array(boundsOffset + 4);
  const binding = 0;
  gl.bindBuffer(gl.UNIFORM_BUFFER, buffer);
  gl.bufferData(gl.UNIFORM_BUFFER, packet, gl.DYNAMIC_DRAW);
  gl.bindBufferBase(gl.UNIFORM_BUFFER, binding, buffer);
  gl.bindBuffer(gl.UNIFORM_BUFFER, null);

  /** @param {WebGLProgram} shader */
  function connect(shader) {
    const index = gl.getUniformBlockIndex(shader, 'RidingLights');
    if (index !== gl.INVALID_INDEX) gl.uniformBlockBinding(shader, index, binding);
  }

  const glow = program(GLOW_VERTEX, GLOW_FRAGMENT, ['uVp', 'uEye', 'uRight', 'uUp']);
  connect(glow.p);
  let streetCount = 0, glowCount = 0;

  /**
   * @param {number} index
   * @param {readonly number[]} at
   * @param {readonly number[]} color
   * @param {number} strength
   * @param {readonly number[]} direction
   * @param {number} lens
   */
  function write(index, at, color, strength, direction, lens) {
    packet.set([at[0], at[1], at[2], 0], index * 4);
    packet.set([color[0] * strength, color[1] * strength, color[2] * strength, 0], (slots + index) * 4);
    packet.set([direction[0], direction[1], direction[2], lens], (2 * slots + index) * 4);
  }

  /**
   * @param {number[][]} sites
   * @param {readonly number[]} position
   * @param {string} weather
   * @param {LampRider | undefined} frame
   */
  function update(sites, position, weather, frame, rainLevel=0) {
    streetCount = 0;
    glowCount = 0;
    const level = weather==='cycle' || (weather==='rain' && rainLevel>0) ? rainLevel : rules.weather[/** @type {keyof typeof rules.weather} */ (weather)] ?? 0;
    if (!level) return;
    const nearby = [];
    for (const site of sites) {
      const dx = site[0] - position[0], dz = site[2] - position[2];
      const distanceSquared = dx * dx + dz * dz;
      if (distanceSquared < rangeSquared) nearby.push({ site, distanceSquared });
    }
    nearby.sort((a, b) => a.distanceSquared - b.distanceSquared);
    streetCount = Math.min(rules.streetLimit, nearby.length);
    let minX = Infinity, minZ = Infinity, maxX = -Infinity, maxZ = -Infinity;
    for (let i = 0; i < streetCount; i++) {
      const { site, distanceSquared } = nearby[i];
      const strength = clamp((range - Math.sqrt(distanceSquared)) / rules.transition, 0, 1) * level;
      write(i, site, rules.streetColor, strength, [0, 0, 0], rules.streetLens);
      minX = Math.min(minX, site[0]);
      minZ = Math.min(minZ, site[2]);
      maxX = Math.max(maxX, site[0]);
      maxZ = Math.max(maxZ, site[2]);
    }
    if (streetCount) {
      const radius = rules.radius;
      packet.set([minX - radius, minZ - radius, maxX + radius, maxZ + radius], boundsOffset);
    }
    glowCount = streetCount;
    if (frame && !frame.firstPerson) {
      const { rider, pose, root } = frame;
      const mount = bikeLampMounts[rider.vehicle] ?? bikeLampMounts.bike;
      const forward = [Math.cos(pose.heading), 0, Math.sin(pose.heading)];
      const brake = clamp(Math.max(rider.brake ?? 0, (rider.brakeDeceleration ?? 0) / 6), 0, 1);
      const rear = rules.rearColor.map((value, index) => mix(value, rules.brakeColor[index], brake));
      write(glowCount++, transform(root, mount.front), rules.frontColor, level, forward, rules.frontLens);
      write(glowCount++, transform(root, mount.rear), rear, Math.max(level, brake * .78),
        [-forward[0], 0, -forward[2]], rules.rearLens);
    }
    if (glowCount) {
      gl.bindBuffer(gl.UNIFORM_BUFFER, buffer);
      gl.bufferSubData(gl.UNIFORM_BUFFER, 0, packet);
      gl.bindBuffer(gl.UNIFORM_BUFFER, null);
    }
  }

  /** @param {LampCamera} camera */
  function draw(camera) {
    if (!glowCount) return;
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE);
    gl.depthMask(false);
    gl.useProgram(glow.p);
    gl.uniformMatrix4fv(glow.u.uVp, false, camera.vp);
    gl.uniform3fv(glow.u.uEye, camera.eye);
    gl.uniform3fv(glow.u.uRight, camera.right);
    gl.uniform3fv(glow.u.uUp, camera.up);
    gl.bindVertexArray(null);
    gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, glowCount);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
  }

  return { connect, update, draw, get streetCount() { return streetCount; } };
}
