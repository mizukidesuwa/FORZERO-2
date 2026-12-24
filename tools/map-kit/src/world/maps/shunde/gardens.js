import { ROAD_Y, WATER_Y } from '../../../core/math.js';
import { emitParkBench, emitFloweringTree, emitReedClump } from '../../assets/index.js';
import { courseFrame, offsetVertex, ribbon, streetCell, streetGapSquared } from '../../geometry.js';
import { guihaiWalk, guihaiIndex, orchidIsland, orchidIslandRim } from './layout.js';

export function onGardenPath(x, z) {
  return guihaiIndex.get(streetCell(x, z))?.some(s => streetGapSquared(s, x, z) <= guihaiWalk.width ** 2) ?? false;
}

export function buildGuihaiGallery({ pavement, scenery, masonry, campusFixtures, placeTravelSign }) {
  const path = guihaiWalk;
  ribbon(pavement, path, -path.width, path.width, ROAD_Y + .001, '#a59d8e', 0, path.length);
  for (const side of [-1, 1]) {
    ribbon(pavement, path, side * 1.7, side * 1.85, ROAD_Y + .003, '#c4bba3', 0, path.length);
  }
  const section = (d, side, y) => offsetVertex(courseFrame(path, d), side, y);
  for (let d = 19; d < 43; d += 4) {
    for (const s of [-1, 1]) {
      const [x, , z] = section(d, s * 1.96, 0);
      masonry.tube([x, -.03, z], [x, .3, z], .27, .24, '#b5ae9d', 8);
      masonry.tube([x, .3, z], [x, 3.12, z], .16, .14, '#884937', 8);
      campusFixtures.push({ x, z, name: '桂海芳丛廊柱', w: .46, depth: .46, height: 3.12, c: 1, s: 0 });
      if (d === 39) continue;
      scenery.tube(section(d, s * 1.96, 2.91), section(d + 4, s * 1.96, 2.91), .13, .13, '#924e37', 6);
      for (let j = 0; j < 4; j++) {
        const a = d + j, b = a + 1;
        masonry.quad(section(a, 0, 3.97), section(b, 0, 3.97), section(b, s * 2.6, 3.04),
          section(a, s * 2.6, 3.04), '#536761', [0, .94, s * .34]);
        masonry.tube(section(a, 0, 4), section(a, s * 2.62, 3.07), .055, .067, '#778178', 5, false);
      }
      scenery.tube(section(d, s * 2.61, 3.04), section(d + 4, s * 2.61, 3.04), .085, .085, '#a88c64', 6);
    }
    if (d === 39) continue;
    scenery.tube(section(d, 0, 4), section(d + 4, 0, 4), .14, .14, '#82938a', 8);
    const [x, , z] = section(d + 2, 1.48, 0);
    scenery.tube([x, 2.95, z], [x, 3.43, z], .028, .028, '#776349', 5);
    scenery.tube([x, 2.58, z], [x, 2.98, z], .21, .21, '#b95139', 8);
    scenery.tube([x, 2.52, z], [x, 2.6, z], .13, .20, '#cfad64', 8);
  }
  const f = courseFrame(path, 50), [bx, , bz] = offsetVertex(f, -3.1, 0);
  emitParkBench({ x: bx, z: bz, yaw: -Math.atan2(f.f[2], f.f[0]) }, { scenery });
  const start = courseFrame(path, 9), [x, , z] = offsetVertex(start, 2.35, 0);
  placeTravelSign(x, z, '桂海芳丛', '粤剧大观园 · 游廊', -Math.atan2(start.f[2], start.f[0]));
}

export const islandTop = .57;
export function buildOrchidIsland({ terrain, foliage, scenery, campusFixtures }) {
  const [cx, cz] = orchidIsland;
  for (let i = 0; i < orchidIslandRim.length; i++) {
    const a = orchidIslandRim[i], b = orchidIslandRim[(i + 1) % orchidIslandRim.length];
    const topA = [a[0], islandTop, a[1]], topB = [b[0], islandTop, b[1]];
    terrain.triangle([cx, islandTop, cz], topB, topA, '#779561');
    terrain.quad(topA, topB, [b[0], -.2, b[1]], [a[0], -.2, a[1]], '#878161');
    if (i % 3 === 0) emitReedClump({ x: a[0], z: a[1], y: WATER_Y - .10, yaw: i }, { foliage });
  }
  for (const [dx, dz, size, angle] of [[-6,0,1.04,1],[0,-3,1.24,2.5],[4,2,.94,4.6],[-2,3.7,.84,.1],[6.5,-2,.78,3.4]]) {
    emitFloweringTree({ x: cx + dx, z: cz + dz, y: islandTop, size, yaw: angle }, { scenery, foliage });
    campusFixtures.push({ name: '紫荆树干', x: cx + dx, z: cz + dz, w: .46 * size, depth: .46 * size,
      height: islandTop + 2.4 * size, c: 1, s: 0 });
  }
}
