// @ts-check
import { WATER_Y, mix } from '../../../core/math.js';
import { shunde2Road } from '../../../data/shunde2-road.js';

/** @typedef {number[]} Point */
/** @typedef {Point[]} Contour */

/** @param {Point} a @param {Point} b @param {Point} p */
const turn = (a, b, p) => (b[0]-a[0])*(p[1]-a[1]) - (b[1]-a[1])*(p[0]-a[0]);

/**
 * Both recorded banks run counterclockwise in x,z and cross twice at the
 * canal mouth. Splice their exterior arcs so foam never crosses open water.
 * @param {Contour} lake @param {Contour} canal
 * @returns {Contour}
 */
export function shoreline(lake, canal) {
  const cuts = [];
  for (const [i, a] of lake.entries()) {
    const b = lake[(i + 1) % lake.length];
    for (const [j, c] of canal.entries()) {
      const d = canal[(j + 1) % canal.length];
      const before = turn(c, d, a), after = turn(c, d, b);
      if (before * after >= 0 || turn(a, b, c) * turn(a, b, d) >= 0) continue;
      const t = before / (before - after);
      cuts.push({ i, j, p: [mix(a[0], b[0], t), mix(a[1], b[1], t)] });
    }
  }
  const [entry, exit] = cuts;
  if (cuts.length !== 2 || entry.j >= exit.j) throw Error('Expected a single canal mouth at Qiai Lake');
  return [...lake.slice(0, entry.i + 1), entry.p, ...canal.slice(entry.j + 1, exit.j + 1),
    exit.p, ...lake.slice(exit.i + 1)];
}

/**
 * Use shared inner vertices along the angle bisectors. Limit the inset at
 * narrow promontories by the shorter adjacent reach to avoid folded quads.
 * @param {Contour} bank
 * @param {(poly: Contour) => Point[][]} triangulate
 * @param {Pick<import('../../../core/shape.js').Shape, 'triangle'>} water
 * @returns {void}
 */
export function emitShallows(bank, triangulate, water) {
  const { shallows, neckFraction, foamUv, deepUv } = shunde2Road.shoreline;
  const inner = bank.map(([x, z], i) => {
    const [ax, az] = bank[(i + bank.length - 1) % bank.length];
    const [bx, bz] = bank[(i + 1) % bank.length];
    const left = Math.hypot(x - ax, z - az), right = Math.hypot(bx - x, bz - z);
    const nx = (az - z) / left + (z - bz) / right;
    const nz = (x - ax) / left + (bx - x) / right;
    const inset = Math.min(shallows, neckFraction * Math.min(left, right)) / Math.hypot(nx, nz);
    return [x + nx * inset, z + nz * inset];
  });
  /** @param {Point} p */
  const lift = p => [p[0], WATER_Y, p[1]];
  const up = [0, 1, 0], color = '#6caa99';
  for (let i = 0; i < bank.length; i++) {
    const j = (i + 1) % bank.length;
    const a = lift(bank[i]), b = lift(bank[j]), c = lift(inner[j]), d = lift(inner[i]);
    water.triangle(a, c, b, color, up, [[foamUv, 0], [deepUv, 0], [foamUv, 0]]);
    water.triangle(a, d, c, color, up, [[foamUv, 0], [deepUv, 0], [deepUv, 0]]);
  }
  for (const [a, b, c] of triangulate(inner)) {
    water.triangle(lift(a), lift(c), lift(b), color, up, [[deepUv, 0], [deepUv, 0], [deepUv, 0]]);
  }
}
