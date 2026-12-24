// @ts-check
// 栖霭湖雾楹门。六列十二柱，明间净轴宽 17.5 m，保留原有柱脚和灯位。
import { cross, normalize, subtract } from '../../core/math.js';

/**
 * @typedef {Pick<import('../../core/shape.js').Shape, 'box'|'tube'|'quad'|'triangle'>} MasonrySink
 * @typedef {{ name: string, x: number, z: number, w: number, depth: number, height: number, c: number, s: number }} CampusFixture
 */

/**
 * Emit the five openings, paired stone columns and glazed roofs of Wuying Gate.
 * @param {{ x?: number, z?: number, yaw?: number, base?: number }} spec
 * @param {{ masonry: MasonrySink, campusFixtures: CampusFixture[], lamp?: (position: number[]) => void }} sinks
 */
export function emitParkGate(spec, { masonry, campusFixtures, lamp }) {
  const { x = 0, z = 0, yaw = 0, base = 0 } = spec;
  const stone = '#b6a68e', trim = '#edd7ae', roof = '#2e5955', wood = '#9d402d', gold = '#daa24c';
  const c = Math.cos(yaw), s = Math.sin(yaw);
  /** @param {number} dx @param {number} dy @param {number} dz */
  const at = (dx, dy, dz) => [x + dx * c + dz * s, base + dy, z - dx * s + dz * c];
  /** @param {number} dx @param {number} dy @param {number} dz @param {number[]} size @param {string} color */
  const block = (dx, dy, dz, size, color) => masonry.box(at(dx, dy, dz), size, color, yaw);
  for (const gz of [-22, -14.5, -8.75, 8.75, 14.5, 22]) {
    const tall = Math.abs(gz) <= 8.75;
    const h = tall ? 19 : 14.6;
    for (const gx of [-2.4, 2.4]) {
      const [px, , pz] = at(gx, 0, gz);
      block(gx, .23, gz, [2.2, .62, 2.2], '#81776a');
      block(gx, .79, gz, [1.89, .5, 1.89], stone);
      masonry.tube(at(gx, 1.04, gz), at(gx, 1.35, gz), 1.02, .82, trim, 8, false);
      masonry.tube(at(gx, 1.35, gz), at(gx, h, gz), .82, .72, trim, 8, false);
      masonry.tube(at(gx, h - 1.9, gz), at(gx, h - 1.45, gz), .82, 1.1, gold, 8, false);
      block(gx, h - 1.13, gz, [1.93, .64, 1.93], wood);
      campusFixtures.push({ name: '牌坊龙柱', x: px, z: pz, w: 2.2, depth: 2.2, height: base + h, c: 1, s: 0 });
      if (tall) {
        const lampZ = gz - Math.sign(gz) * .94;
        block(gx, 2.65, lampZ, [.39, .68, .29], '#ffce76');
        for (const y of [2.26, 3.04]) block(gx, y, lampZ, [.51, .11, .32], wood);
        lamp?.(at(gx, 2.65, lampZ));
      }
    }
    block(0, h - .35, gz, [6.4, .69, 1.06], wood);
  }
  // Tie the side openings into the tall centre bay and the outer pavilions.
  for (const gz of [-11.625, 11.625]) for (const gx of [-2.4, 2.4]) {
    block(gx, 11.3, gz, [1.08, 1.14, 5.75], wood);
    block(gx, 11.98, gz, [1.62, .24, 5.75], roof);
    block(gx, 10.61, gz, [1.26, .24, 5.75], gold);
  }

  for (const [gz, w, h] of [[-18.2, 7.3, 15.6], [0, 17.5, 20.2], [18.2, 7.3, 15.6]]) {
    block(0, h + .43, gz, [6.35, .54, w + 1.65], '#704431');
    block(0, h + 2.65, gz, [.51, .39, w + 2.2], gold);
    for (const side of [-1, 1]) {
      const gx = 2.4 * side;
      block(gx, h - .59, gz, [1.18, 1.59, w + 1.1], wood);
      block(gx, h - 1.44, gz, [1.46, .26, w + 1.32], trim);
      for (let i = -2; i <= 2; i++) block(gx, h + .15, gz + i * w / 5, [2.12, .48, .48], gold);

      // Bend the eave profile twice, with the greatest lift at the hip ends.
      /** @param {number} t @param {number} reach @param {number} rise */
      const edge = (t, reach, rise) => at(side * reach, h + rise + t ** 4 * reach * .31,
        gz + t * (w / 2 + .63 + reach * .32));
      const ribs = [[.18, 2.64], [2.1, 1.12], [3.84, .67], [3.84, .43], [3.1, .36]];
      for (let i = 0; i < 8; i++) {
        const t = side * (i / 4 - 1), next = t + side * .25;
        for (let j = 1; j < ribs.length; j++) {
          const [u, y] = ribs[j - 1], [v, y2] = ribs[j];
          const a = edge(t, u, y), b = edge(next, u, y), d = edge(t, v, y2);
          const color = j < 3 ? (i % 2 ? roof : '#396860') : j === 3 ? gold : wood;
          masonry.quad(a, b, edge(next, v, y2), d, color, normalize(cross(subtract(b, a), subtract(d, a))));
        }
      }
      const end = gz + side * (w / 2 + .63);
      masonry.tube(at(0, h + 2.7, end), at(0, h + 3.38, end + side * .74), .32, .10, gold, 6);
    }
  }
  // A cutout of the two peaks against a recessed turquoise plaque.
  for (const side of [-1, 1]) {
    block(side * 2.4, 17.81, 0, [1.09, 1.15, 17.5], wood);
    block(side * 3, 17.72, 0, [.34, 2.23, 8.2], gold);
    block(side * 3.18, 17.72, 0, [.09, 1.91, 7.88], '#244748');
    const n = [side * c, 0, -side * s];
    for (const [z0, w, h] of [[-1.15, 1.84, 18.48], [1.26, 1.73, 18.03]]) {
      masonry.triangle(at(side * 3.25, 17.09, side * (z0 + w)), at(side * 3.25, 17.09, side * (z0 - w)),
        at(side * 3.25, h, side * z0), gold, n);
    }
  }
}
