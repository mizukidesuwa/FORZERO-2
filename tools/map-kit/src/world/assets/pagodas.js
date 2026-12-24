// @ts-check
// 栖霭湖双塔。檐角和壁面共享同一圈定位点，远看各层仍有清晰的出挑。
import { TAU, normalize, tint } from '../../core/math.js';

/** @typedef {Pick<import('../../core/shape.js').Shape,'box'|'tube'|'quad'|'triangle'>} Masonry */
/** @typedef {{ wall:string, trim:string, eave:string, spire:string }} Palette */
export const pagodaPalettes = {
  taiping: { wall: '#caac80', trim: '#99593c', eave: '#39494a', spire: '#bf873c' },
  qingyun: { wall: '#f4e6c9', trim: '#b04732', eave: '#335353', spire: '#d19947' },
};

/**
 * @param {{ x:number, z:number, base:number }} spec
 * @param {{ masonry:Masonry, concrete?:string, plinth?:string }} sinks
 */
export function emitPagodaBase(spec, { masonry, concrete = '#8b8574', plinth = '#9b9483' }) {
  const { x, z, base } = spec;
  for (const dz of [-3.2, 3.2]) for (const dx of [-3.2, 3.2]) {
    masonry.box([x + dx, base - .05, z + dz], [1.7, 1.5, 1.7], concrete);
  }
  masonry.tube([x, base - .8, z], [x, base + .72, z], 4.6, 4.6, plinth, 8);
}

/**
 * @param {{ x:number, z:number, base:number, floors?:number }} spec
 * @param {{ masonry:Masonry, palette:Palette, directions?:number }} sinks
 */
export function emitPagoda(spec, { masonry, palette, directions = 8 }) {
  const { x, z, base, floors = 7 } = spec;
  const { wall, trim, eave, spire } = palette;
  const underside = tint(trim, .73);
  const step = TAU / directions, half = step / 2;
  const faces = Array.from({ length: directions }, (_, k) => {
    const angle = k * step + half;
    const c = Math.cos(angle), s = Math.sin(angle);
    /** @param {number} radius @param {number} y @param {number} span */
    const point = (radius, y, span) => {
      const across = radius * Math.sin(half) * span, out = radius * Math.cos(half);
      return [x + c * out - s * across, y, z + s * out + c * across];
    };
    return { c, s, point };
  });
  let y = base;
  for (let i = 0; i < floors; i++) {
    const r = 3.3 - .27 * i, h = 2.9 - .16 * i;
    const rim = y + h, next = i === floors - 1 ? .28 : r - .27;
    const lift = r * .12, reach = r * 1.34;
    for (const { point, c, s } of faces) {
      const outward = [c, 0, s];
      // Project the openings onto the octagon itself. Each face gets one arch
      // and a continuous sill without hidden box backs or exposed end caps.
      const floor = y + h * .11, head = rim - h * .16;
      masonry.quad(point(r, y, 1), point(r, y, -1), point(r, floor, -1), point(r, floor, 1), trim, outward);
      masonry.quad(point(r, floor, 1), point(r, floor, -1), point(r, head, -1), point(r, head, 1), wall, outward);
      masonry.quad(point(r, head, 1), point(r, head, -1), point(r, rim, -1), point(r, rim, 1), trim, outward);
      const opening = r + .036, jamb = y + h * .58, sill = y + h * .21;
      const a = point(opening, jamb, -.34), b = point(opening, jamb, .34);
      masonry.quad(point(opening, sill, .34), point(opening, sill, -.34), a, b, '#342d27', outward);
      masonry.triangle(b, a, point(opening, jamb + .14 * h, 0), '#342d27', outward);

      // Fold at the middle of every eave. Only the tips rise, so the edges
      // swoop upward even in silhouette from the opposite bank.
      const crown = rim + (i === floors - 1 ? 1.14 : .44);
      for (const side of [-1, 1]) {
        const tip = point(reach, rim + lift, side), mid = point(reach, rim, 0);
        const root = point(next, crown, side), back = point(next, crown, 0);
        const pitch = (crown - rim - lift * .5) / ((reach - next) * Math.cos(half));
        const tilt = -side * lift / (reach * Math.sin(half));
        const n = normalize([c * pitch - s * tilt, 1, s * pitch + c * tilt]);
        const low = point(reach, rim + lift - .12, side), lip = point(reach, rim - .12, 0);
        const end = point(r, rim - .12, side), center = point(r, rim - .12, 0);
        if (side === 1) {
          masonry.quad(mid, back, root, tip, eave, n);
          masonry.quad(low, lip, mid, tip, trim, outward);
          masonry.quad(low, end, center, lip, underside, [0, -1, 0]);
        } else {
          masonry.quad(tip, root, back, mid, eave, n);
          masonry.quad(lip, low, tip, mid, trim, outward);
          masonry.quad(lip, center, end, low, underside, [0, -1, 0]);
        }
      }
    }
    y = rim + (i === floors - 1 ? 1.14 : .44);
  }
  masonry.tube([x, y, z], [x, y + 2.6, z], .32, .04, spire, directions);
  for (const h of [.22, .72, 1.15]) {
    masonry.tube([x, y + h, z], [x, y + h + .18, z], .57 - h * .17, .22, spire, directions);
  }
}
