// @ts-check
import { terrainFieldLayout } from '../data/display-resolution.js';

export const groundNoiseShader = `
float noise(vec2 p) {
  vec2 f = fract(p);
  vec2 s = f * f * (3.0 - 2.0 * f);
  return texture(uGroundNoise, (floor(p) + s + 0.5) / 512.0).r;
}`;

export const terrainFieldShader = `
vec4 terrainFieldAt(vec2 p) {
  float h = noise(p * 0.055);
  vec2 relief = h - vec2(noise((p + vec2(1.6, 0.0)) * 0.055),
                          noise((p + vec2(0.0, 1.6)) * 0.055));
  float macro = noise(p * 0.030) * 0.65 + noise(p * 0.072 + vec2(17.3, 9.1)) * 0.35;
  return vec4(relief, macro, noise(p * 0.14));
}`;

/** Cache the stationary inputs to the terrain material on a world-aligned lattice.
 * Moving light, shadows, face normals, weather and rider contact still use the current frame.
 * @param {WebGL2RenderingContext} gl
 * @param {(v:string, f:string, uniforms:string[]) => {p:WebGLProgram,u:Record<string, WebGLUniformLocation|null>}} program
 * @param {WebGLTexture} noiseTexture
 */
export function createTerrainField(gl, program, noiseTexture) {
  const { size, metersPerTexel } = terrainFieldLayout;
  const span = size * metersPerTexel;
  const texture = gl.createTexture(), target = gl.createFramebuffer();
  if (!texture || !target) {
    gl.deleteTexture(texture);
    gl.deleteFramebuffer(target);
    return null;
  }
  gl.bindTexture(gl.TEXTURE_2D, texture);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, size, size);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.bindFramebuffer(gl.FRAMEBUFFER, target);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);
  const ready = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  if (!ready) {
    gl.deleteFramebuffer(target);
    gl.deleteTexture(texture);
    return null;
  }
  const vertex = `#version 300 es
    void main() {
      vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
      gl_Position = vec4(2.0 * p - 1.0, 0.0, 1.0);
    }`;
  const fragment = `#version 300 es
    precision highp float;
    uniform sampler2D uGroundNoise;
    uniform vec2 uOrigin;
    out vec4 field;
    ${groundNoiseShader}
    ${terrainFieldShader}
    void main() {
      vec4 value = terrainFieldAt(uOrigin + gl_FragCoord.xy * ${metersPerTexel.toFixed(4)});
      // Smoothstep interpolated noise changes by at most 1.5 * 1.6 * .055 per axis.
      field = vec4(value.xy * 3.0 + 0.5, value.zw);
    }`;
  let bake;
  try {
    bake = program(vertex, fragment, ['uOrigin', 'uGroundNoise']);
  } catch {
    gl.deleteFramebuffer(target);
    gl.deleteTexture(texture);
    return null;
  }
  const domain = new Float32Array([Infinity, Infinity, 1 / span]);
  return {
    texture, domain,
    /** @param {number[]} eye */
    update(eye) {
      const margin = span / 4;
      if (eye[0] >= domain[0] + margin && eye[0] <= domain[0] + span - margin &&
          eye[2] >= domain[1] + margin && eye[2] <= domain[1] + span - margin) return;
      domain[0] = Math.floor(eye[0] / metersPerTexel) * metersPerTexel - span / 2;
      domain[1] = Math.floor(eye[2] / metersPerTexel) * metersPerTexel - span / 2;
      gl.bindFramebuffer(gl.FRAMEBUFFER, target);
      gl.viewport(0, 0, size, size);
      gl.useProgram(bake.p);
      gl.activeTexture(gl.TEXTURE4);
      gl.bindTexture(gl.TEXTURE_2D, noiseTexture);
      gl.uniform1i(bake.u.uGroundNoise, 4);
      gl.uniform2f(bake.u.uOrigin, domain[0], domain[1]);
      gl.bindVertexArray(null);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    },
  };
}
