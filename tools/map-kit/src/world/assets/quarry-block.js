// @ts-check
import { quarryBlockStyle as style } from '../../data/map-authoring.js';

/**
 * Emits a cut stone block at ground level with an optional oriented collision footprint.
 * @param {{x: number, z: number, width: number, depth: number, height: number, yaw?: number}} spec
 * @param {{scenery: {quad(a: number[], b: number[], c: number[], d: number[], color: string, normal: number[]): void}, footprint?: (x: number, z: number, width: number, depth: number, yaw: number, height: number) => void}} sinks
 */
export function emitQuarryBlock({ x, z, width, depth, height, yaw = 0 }, { scenery, footprint }) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  const bevel = Math.min(width, depth, height) * style.bevelFraction;

  /** @param {number} y @param {number} inset */
  const ring = (y, inset) => {
    const w = width / 2 - inset, d = depth / 2 - inset;
    return [[-w, -d], [-w, d], [w, d], [w, -d]].map(([u, v]) =>
      [x + u * cos + v * sin, y, z - u * sin + v * cos]);
  };

  const base = ring(-style.groundInset, 0);
  const shoulder = ring(height - bevel, 0);
  const top = ring(height, bevel);
  const normals = [[-1, 0], [0, 1], [1, 0], [0, -1]];
  for (const [i, [u, v]] of normals.entries()) {
    const next = (i + 1) % normals.length;
    const nx = u * cos + v * sin, nz = v * cos - u * sin;
    scenery.quad(base[i], base[next], shoulder[next], shoulder[i], style.wall, [nx, 0, nz]);
    scenery.quad(shoulder[i], shoulder[next], top[next], top[i], style.bevel,
      [nx * Math.SQRT1_2, Math.SQRT1_2, nz * Math.SQRT1_2]);
  }
  scenery.quad(top[0], top[1], top[2], top[3], style.top, [0, 1, 0]);
  footprint?.(x, z, width, depth, yaw, height);
}
