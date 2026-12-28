import { ROAD_Y, TAU, UP } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { worldState } from '../core/state.js';
import { courseFrame } from './geometry.js';
import { rideElevation } from './query.js';
import { puddleCourseStations, puddleRadius } from '../data/environment.js';

const puddleCache = new Map();
export function rainPuddleSites(campus, coursesMap = worldState.coursesByCampus) {
  if (puddleCache.has(campus)) return puddleCache.get(campus);
  const sites = [];
  for (const [id, ...stations] of puddleCourseStations[campus] ?? []) {
    const path = coursesMap?.[campus]?.find(event => event.id === id)?.path;
    if (!path) continue;
    for (const fraction of stations) {
      const { p: [x, , z] } = courseFrame(path, path.length * fraction);
      const r = puddleRadius.base + (sites.length % puddleRadius.repeats) * puddleRadius.spread;
      sites.push({ x, z, r, r2: r * r });
    }
  }
  puddleCache.set(campus, sites);
  return sites;
}

export function rainPuddleShape(campus) {
  const shape = new Shape();
  const segments = 12;
  for (const { x, z, r } of rainPuddleSites(campus)) {
    const vertex = (dx, dz, offset = 0) => [x + dx, rideElevation(x + dx, z + dz, campus) + ROAD_Y + .007 + offset, z + dz];
    const center = vertex(0, 0, .001);
    const seed = Math.abs(Math.sin(x * .37 + z * .71));
    const tone = seed > .5 ? '#4c5960' : '#455158';
    const inner = [];
    const outer = [];
    for (let i = 0; i < segments; i++) {
      const a = i * TAU / segments;
      const ca = Math.cos(a), sa = Math.sin(a);
      const organic = .86 + .12 * Math.sin(i * 2.1 + x * .45) + .06 * Math.cos(i * 3.4 - z * .35);
      const ir = r * organic;
      const or = ir + .26;
      const ou = or / r;
      inner.push({ p: vertex(ca * ir, sa * ir, .001), uv: [ca * organic, sa * organic] });
      outer.push({ p: vertex(ca * or, sa * or, 0), uv: [ca * ou, sa * ou] });
    }
    const pushTri = (a, b, c, uvA, uvB, uvC) => {
      shape.triangle(a, b, c, tone, UP, [uvA, uvB, uvC]);
    };
    for (let i = 0; i < segments; i++) {
      const next = (i + 1) % segments;
      const i0 = inner[i], i1 = inner[next];
      const o0 = outer[i], o1 = outer[next];
      pushTri(center, i1.p, i0.p, [0, 0], i1.uv, i0.uv);
      pushTri(i0.p, i1.p, o1.p, i0.uv, i1.uv, o1.uv);
      pushTri(i0.p, o1.p, o0.p, i0.uv, o1.uv, o0.uv);
    }
  }
  return shape;
}
