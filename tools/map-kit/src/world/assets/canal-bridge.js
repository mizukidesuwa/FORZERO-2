// @ts-check
import { ROAD_Y, WATER_Y, lerpPoint, mix, normalize, scale, subtract, cross } from '../../core/math.js';

/**
 * @typedef {{ from:number, to:number, postStep:number, beamStep:number, postWidth:number, height:number,
 *   curbOffset:number, curbDrop:number, curbRadius:number, railOffset:number, railRadius:number }} Rail
 * @typedef {{ stations:readonly number[], capInset:number }} Supports
 * @typedef {{ p:number[], side:number[] }} Frame
 * @typedef {Pick<import('../../core/shape.js').Shape,'tube'|'box'|'quad'>} Masonry
 * @typedef {(x:number, z:number, width:number, depth:number, yaw:number, top:number, base:number)=>void} Footprint
 */

/**
 * Open stone arches and pierced parapets follow the road's existing vertical
 * profile. The roadway itself is emitted by the shared road coverage mesh.
 * @param {{ rail:Rail, supports:Supports }} spec
 * @param {{ masonry:Masonry, frameAt:(d:number)=>Frame, heightAt:(d:number)=>number, footprint:Footprint }} sinks
 */
export function emitCanalBridge({ rail, supports }, { masonry, frameAt, heightAt, footprint }) {
  const { from, to, postStep, beamStep, postWidth, height, curbOffset, curbDrop, curbRadius, railOffset, railRadius } = rail;
  const { stations, capInset } = supports;
  const ashlar = '#a89e88', shadow = '#706e62', cap = '#dec99c', bronze = '#5a766c';
  /** @param {number} d */
  const section = d => {
    const { p, side } = frameAt(d), deck = heightAt(d);
    /** @param {number} s @param {number} y */
    const point = (s, y) => [p[0] + side[0] * s, y, p[2] + side[2] * s];
    return { point, side, deck, yaw:Math.atan2(-side[2], side[0]) };
  };

  for (const d of stations) {
    const { point, deck, yaw } = section(d);
    // A level pier reaching the station's deck height can poke through
    // the descending lane at its far edge. Finish inside the buried cap.
    const foot = WATER_Y - .5, pierTop = deck - capInset;
    masonry.box(point(0, (foot + pierTop) / 2), [curbOffset * 2, pierTop - foot, 1.04], ashlar, yaw);
    masonry.box(point(0, WATER_Y), [curbOffset * 2 + .5, .74, 1.46], shadow, yaw);
    masonry.box(point(0, deck - capInset), [curbOffset * 2 + .23, .38, 1.33], cap, yaw);
  }

  // A single elliptical soffit spans the full width. Leave the water visible
  // through each bay and divide the ring into alternating granite voussoirs.
  const limits = [from, ...stations, to], out = curbOffset - .06;
  for (let i = 1; i < limits.length; i++) {
    const start = limits[i - 1], end = limits[i];
    const steps = 2 * Math.ceil((end - start) / 3);
    /** @param {number} k */
    const ring = k => {
      const angle = k * Math.PI / steps;
      const frame = section(mix(start, end, (1 - Math.cos(angle)) / 2));
      const spring = WATER_Y + .17;
      const lower = mix(spring, frame.deck - capInset - .44, Math.sin(angle));
      return { ...frame, lower };
    };
    let a = ring(0);
    for (let k = 1; k <= steps; k++) {
      const b = ring(k);
      const near = a.point(-out, a.lower), far = a.point(out, a.lower), next = b.point(out, b.lower);
      masonry.quad(far, near, b.point(-out, b.lower), next, shadow,
        normalize(cross(subtract(next, near), subtract(far, near))));
      for (const sign of [-1, 1]) {
        const [l, r] = sign === 1 ? [a, b] : [b, a], side = out * sign;
        const n = scale(a.side, sign);
        masonry.quad(l.point(side, l.lower), r.point(side, r.lower),
          r.point(side, r.lower + .27), l.point(side, l.lower + .27), k % 2 ? cap : '#c8ba9f', n);
        masonry.quad(l.point(side, l.lower + .27), r.point(side, r.lower + .27),
          r.point(side, r.deck - .09), l.point(side, l.deck - .09), ashlar, n);
      }
      a = b;
    }
  }

  for (let d = from; d < to; d += beamStep) {
    const d2 = Math.min(to, d + beamStep);
    const a = section(d), b = section(d2);
    const y1 = a.deck + ROAD_Y, y2 = b.deck + ROAD_Y;
    for (const sign of [-1, 1]) {
      const s = sign * curbOffset, offset = sign * railOffset;
      const p1 = a.point(s, y1 - curbDrop), p2 = b.point(s, y2 - curbDrop);
      masonry.tube(p1, p2, curbRadius, curbRadius, ashlar, 4, d === from || d2 === to);
      const dx = p2[0] - p1[0], dz = p2[2] - p1[2];
      footprint((p1[0] + p2[0]) / 2, (p1[2] + p2[2]) / 2,
        Math.hypot(dx, dz), 2 * curbRadius, -Math.atan2(dz, dx),
        Math.max(y1, y2) - ROAD_Y + height + railRadius, Math.min(p1[1], p2[1]) - curbRadius);
      const topA = a.point(offset, a.deck + height), topB = b.point(offset, b.deck + height);
      const lowA = a.point(offset, a.deck + .23), lowB = b.point(offset, b.deck + .23);
      masonry.tube(topA, topB, railRadius, railRadius, cap, 6, false);
      masonry.tube(lowA, lowB, .052, .052, bronze, 4, false);
      if (d2 - d >= beamStep) {
        const left = lerpPoint(lowA, topA, .5), right = lerpPoint(lowB, topB, .5);
        const loop = [lerpPoint(left, right, .10), lerpPoint(topA, topB, .5),
          lerpPoint(left, right, .90), lerpPoint(lowA, lowB, .5)];
        for (let j = 0; j < 4; j++) masonry.tube(loop[j], loop[(j + 1) % 4], .041, .041, bronze, 4, false);
      }
      const main = (d - from) % postStep === 0;
      const width = main ? postWidth * 1.23 : postWidth * .82;
      masonry.box(a.point(offset, a.deck + height * .5), [width, height, width], main ? ashlar : cap, a.yaw);
      if (main) masonry.box(a.point(offset, a.deck + height - .03), [width + .08, .18, width + .08], cap, a.yaw);
      if (d2 === to) masonry.box(b.point(offset, b.deck + height * .5), [postWidth, height, postWidth], ashlar, b.yaw);
    }
  }
}
