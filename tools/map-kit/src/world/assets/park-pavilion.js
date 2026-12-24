// @ts-check
import { cross, normalize, subtract } from '../../core/math.js';

/** Open hexagonal timber pavilion with swept tile eaves. Place on a level terrace.
 * @param {{x:number, z:number, y?:number, yaw?:number}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape, 'tube' | 'triangle'>,
 * footprint?:(x:number,z:number,width:number,depth:number,yaw:number,top:number)=>void}} sinks
 */
export function emitParkPavilion({ x, z, y = 0, yaw = 0 }, { scenery, footprint }) {
  /** @param {number} i @param {number} radius @param {number} height */
  const point = (i, radius, height) => {
    const a = i * Math.PI / 6 - yaw;
    return [x + Math.cos(a) * radius, y + height, z + Math.sin(a) * radius];
  };
  /** @param {number[]} a @param {number[]} b @param {number[]} c @param {string} color */
  const tile = (a, b, c, color) => scenery.triangle(a, b, c, color,
    normalize(cross(subtract(b, a), subtract(c, a))));
  for (let i = 0; i < 12; i++) {
    const corner = i % 2 === 0, j = i + 1;
    // Midpoints fall inside the six corners and below the swept tips.
    const edge = point(i, corner ? 4.65 : 3.98, corner ? 3.94 : 3.53);
    const next = point(j, corner ? 3.98 : 4.65, corner ? 3.53 : 3.94);
    const hip = point(i, corner ? 2.48 : 2.15, 4.15);
    const nextHip = point(j, corner ? 2.15 : 2.48, 4.15);
    const peak = [x, y + 5.56, z];
    tile(edge, hip, next, '#486354');
    tile(hip, nextHip, next, '#486354');
    tile(hip, peak, nextHip, '#526f62');
    scenery.tube(edge, next, .105, .105, '#8d7451', 6, false);
    if (!corner) continue;
    const foot = point(i, 3.18, 0), cap = point(i, 3.18, 3.64);
    scenery.tube(foot, point(i, 3.18, .35), .34, .30, '#bdb296', 8);
    scenery.tube(point(i, 3.18, .32), cap, .205, .18, '#964e3c', 8);
    scenery.tube(cap, point(i + 2, 3.18, 3.64), .18, .18, '#884c38', 6);
    scenery.tube(edge, hip, .105, .095, '#829282', 6, false);
    scenery.tube(hip, peak, .095, .08, '#829282', 6, false);
    footprint?.(foot[0], foot[2], .56, .56, 0, cap[1]);
  }
  scenery.tube([x, y + 5.52, z], [x, y + 5.98, z], .25, .045, '#ac9460', 8);
}
