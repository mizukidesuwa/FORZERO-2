import { clamp, ROAD_Y } from '../../../core/math.js';
import { shundeSummitStyle as style } from '../../../data/map-assets.js';
import { emitParkBench, emitParkPavilion } from '../../assets/index.js';
import { courseFrame, offsetVertex } from '../../geometry.js';
import { mountainUp } from './layout.js';

const frame = courseFrame(mountainUp, mountainUp.length - style.stationFromEnd);
export const summitCenter = offsetVertex(frame, style.offset, style.floor);
const yaw = -Math.atan2(frame.f[2], frame.f[0]);

function local(x, z) {
  const dx = x - frame.p[0], dz = z - frame.p[2];
  return [dx * frame.f[0] + dz * frame.f[2], dx * frame.side[0] + dz * frame.side[2]];
}

function point(u, v, y) {
  return [frame.p[0] + frame.f[0] * u + frame.side[0] * v, y,
    frame.p[2] + frame.f[2] * u + frame.side[2] * v];
}

export function summitGroundWeight(x, z) {
  if (Math.abs(x - summitCenter[0]) > 19 || Math.abs(z - summitCenter[2]) > 19) return 0;
  const [u, v] = local(x, z);
  const gap = Math.hypot(u, v - clamp(v, mountainUp.width + 2, style.offset));
  const t = clamp((style.gradingRadius + style.gradingFeather - gap) / style.gradingFeather, 0, 1);
  return t * t * (3 - 2 * t);
}

export function onSummitTerrace(x, z) {
  if (Math.abs(x - summitCenter[0]) > 12 || Math.abs(z - summitCenter[2]) > 12) return false;
  const [u, v] = local(x, z);
  const dx = Math.abs(u), dz = Math.abs(v - style.offset);
  // Flat-sided octagon, with its vertices on the local axes.
  const inDeck = Math.max(dx, dz) + (Math.SQRT2 - 1) * Math.min(dx, dz) <= style.radius;
  return inDeck || (v >= mountainUp.width - .2 && v <= style.offset && dx <= style.entryHalfWidth);
}

export function buildSummitTerrace({ masonry, pavement, scenery, campusFixtures }) {
  const [x, y, z] = summitCenter, top = y + ROAD_Y;
  for (let i = 0; i < 8; i++) {
    const a = i * Math.PI / 4, b = (i + 1) * Math.PI / 4;
    const rim = (angle, r, h) => point(Math.cos(angle) * r, style.offset + Math.sin(angle) * r, h);
    const A = rim(a, style.radius, top), B = rim(b, style.radius, top);
    const innerA = rim(a, style.radius - .34, top), innerB = rim(b, style.radius - .34, top);
    masonry.quad(A, B, rim(b, style.radius, y - .55), rim(a, style.radius, y - .55), '#a3957c');
    pavement.quad(A, innerA, innerB, B, '#cbbb9c');
    pavement.triangle([x, top, z], innerB, innerA, i % 2 ? '#afaa96' : '#b6af9c');
  }
  const w = style.entryHalfWidth;
  // Tuck the flagstones under the on-road crown and just over the terrace joint.
  for (let i = 0; i < 6; i++) {
    const v = mountainUp.width - .2 + i * .57, end = v + .57;
    pavement.quad(point(-w, v, top + .001), point(-w, end, top + .001),
      point(w, end, top + .001), point(w, v, top + .001), i % 2 ? '#b3aa94' : '#c1b69e');
  }
  emitParkPavilion({ x, z, y: top, yaw }, { scenery: masonry,
    footprint: (px, pz, w, depth, angle, height) => campusFixtures.push({
      name: '观景亭柱', x: px, z: pz, w, depth, height, yaw: angle, c: 1, s: 0,
    }),
  });
  for (const side of [-1, 1]) {
    const [bx, , bz] = point(side * 2.9, style.offset + 1.65, y);
    emitParkBench({ x: bx, y: top, z: bz, yaw: yaw + side * Math.PI / 3 }, { scenery });
  }
}
