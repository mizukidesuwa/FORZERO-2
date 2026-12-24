// @ts-check
import { cross, normalize, subtract, tint } from '../../core/math.js';

import { frontageMaterial } from '../../data/map-assets.js';
import { emitFrontageCourse } from './frontage-course.js';

/** @typedef {Pick<import('../../core/shape.js').Shape, 'box' | 'quad' | 'triangle' | 'vertex' | 'indices'>} BackdropMesh */
/** @typedef {{x:number,z:number,width:number,depth:number,height:number,color:string,yaw?:number,base?:number}} Lot */

/**
 * A distant continuous ridgeline with two peaks, a saddle and buried foothills.
 * @param {{ x: number, z: number, rx: number, rz: number, height: number, color: string, yaw?: number, axis?: "x" | "z", towards?: {x:number,z:number} }} spec
 * @param {{ scenery: Pick<import('../../core/shape.js').Shape, 'vertex' | 'indices'> }} sinks
 */
export function emitParkBackdropHill({ x, z, rx, rz, height, color, yaw = 0, axis, towards }, { scenery }) {
  const phase = (Math.abs(x * 13 + z * 7) % 19) * .35;
  const ridged = Boolean(towards);
  const c = Math.cos(yaw), s = Math.sin(yaw);
  const alongZ = axis ? axis === 'z' : rz > rx;
  const ridgeHeight = ridged ? height * (height > 78 ? 1.05 : 1.26) : height * (height > 78 ? 1.38 : 1.65);
  // On the opposite shore the eye follows contours for hundreds of metres.
  // Resolve the watershed and its nearer shoulder, then bury the last strip.
  const stations = ridged
    ? Array.from({ length: 33 }, (_, i) => (i - 16) / 16)
    : [-1, -.82, -.61, -.42, -.20, .02, .23, .43, .61, .82, 1];
  const dx = (towards?.x ?? x) - x, dz = (towards?.z ?? z) - z;
  const visible = alongZ ? dx * c - dz * s : dx * s + dz * c;
  const crossSection = ridged ? (visible > 0 ? [-.64, 0, .19, .58, 1] : [-1, -.58, -.19, 0, .64])
    : [-1, -.51, 0, .51, 1];
  const terrainType = Math.abs(x + z) % 3;
  const peakA = -.52 + .55 * Math.sin(phase * 1.8);
  const peakB = .36 + .32 * Math.cos(phase * 1.3);
  /** @param {number} n @param {number} s */
  const gauss = (n, s) => Math.exp(-n * n / (s * s));
  /** @param {number} u @param {number} v */
  const hillPoint = (u, v) => {
    const taper = Math.max(0, 1 - Math.abs(u) ** 2.25);
    const width = .12 + .88 * Math.sqrt(taper);
    const spine = .22 * Math.sin(phase + u * 3.6) + .065 * Math.sin(u * 8 - phase);
    const k = Math.abs(v);
    let across, elevation;
    if (ridged) {
      // A broad, offset saddle runs between two rounded tops. Drainage lines
      // splay out towards the foot. Keep the toes inside the authored envelope.
      const gully = u * (12.5 + terrainType) + phase + v * 2.7;
      const face = Math.sin(gully) * .67 + Math.sin(gully * 1.78 - phase) * .33;
      const shoulder = .27 + .24 * gauss(u + .49, .57) + .54 * gauss(u - peakA * .60, .51)
        + .38 * gauss(u - peakB, .35) + .07 * Math.sin(phase + u * 8.5);
      const crown = .031 * Math.sin(u * 21 + phase) + .015 * Math.sin(u * 43 + phase * 3.6);
      const back = visible * v < 0;
      const domed = (1 - v*v) ** 2;
      const end = Math.max(0, 1 - u*u) ** .77;
      elevation = -3 + ridgeHeight * end * (back ? (1 - (v / .64) ** 2) * (shoulder + crown)
        : domed * (shoulder + crown) + k * (1-k) * face * .59);
      across = (v * (.77 + .086 * face) + spine * (1 - v*v)) * width;
    } else {
      const mass = .29 + (.52 + .08 * terrainType) * gauss(u - peakA, .43 + .05 * terrainType)
        + (.31 + .14 * (2 - terrainType)) * gauss(u - peakB, .22 + .04 * terrainType)
        + .12 * Math.sin(u * 8 + phase) + .052 * Math.sin(u * 19 + phase * .60);
      const crest = ridgeHeight * (.035 + taper * mass);
      const spur = .10 * Math.sin(phase + u * 11 + (v < 0 ? -1 : 1) * .82);
      const rib = (1 - k) * (1 + k * (.38 + spur * 4));
      elevation = -3 + crest * Math.max(0, rib) + k * (1-k) * crest * Math.sin(phase + u*8.2 + k*1.4) * .20;
      across = (v + spine * (1 - k)) * width;
    }
    const a = (alongZ ? across : u) * rx, b = (alongZ ? u : across) * rz;
    return [x + a*c + b*s, elevation, z - a*s + b*c];
  };
  const grid = stations.map(u => crossSection.map(v => {
    const p = hillPoint(u, v), step = .015;
    const du = subtract(hillPoint(u + step, v), hillPoint(u - step, v));
    const dv = subtract(hillPoint(u, v + step), hillPoint(u, v - step));
    const normal = normalize(alongZ ? cross(du, dv) : cross(dv, du));
    const bank = ridged
      ? .083 * Math.sin(u * 19.6 + phase + v * 1.2) + .055 * Math.sin(u * 11.3 - v * 4) - .10
      : Math.sin(u * 8.2 + phase + v * 2.6) * .035;
    const base = tint(color, .87 + .15 * (1 - Math.abs(v)) + bank);
    const crest = Math.max(0, 1 - Math.abs(v) * 1.65) * Math.max(0, Math.min(1, (p[1] / ridgeHeight - .27) * 2.1));
    return scenery.vertex(p, normal, [base[0] + crest * .038, base[1] + crest * .020, base[2] + crest * .020]);
  }));
  for (let row = 1; row < grid.length; row++) {
    for (let col = 1; col < crossSection.length; col++) {
      const a = grid[row - 1][col - 1], b = grid[row][col - 1], c = grid[row][col], d = grid[row - 1][col];
      if (alongZ) scenery.indices.push(a, b, c, a, c, d);
      else scenery.indices.push(a, c, b, a, d, c);
    }
  }
}

/**
 * Keep the same four wall planes for the close and distant houses. The facade
 * finish reads bay and floor counts from UVs even when seen from the hills.
 * @param {Lot} lot @param {number} side
 */
function wallFace({ x, z, yaw = 0, width, depth, base = 0 }, side) {
  const angle = yaw + side * Math.PI / 2, c = Math.cos(angle), s = Math.sin(angle);
  const out = (side % 2 ? width : depth) / 2;
  /** @param {number} u @param {number} y @param {number} v */
  const point = (u, y, v = 0) => [x + u * c + (out + v) * s, base + y, z - u * s + (out + v) * c];
  return { point, half:(side % 2 ? depth : width) / 2, normal:[s, 0, c] };
}

/**
 * @param {Lot} spec
 * @param {{ scenery: BackdropMesh }} sinks
 */
export function emitParkBackdropBuilding(spec, { scenery }) {
  const { width, depth, height, color, yaw = 0 } = spec;
  const floors = Math.round(height / 3.3);
  const { point:p } = wallFace(spec, 0);
  const w = width / 2;
  for (let side = 0; side < 4; side++) {
    const face = wallFace(spec, side);
    emitFrontageCourse({ face, left:-face.half, right:face.half, base:-.15, top:height, floors,
      bays:Math.round(face.half * .72), family:side % 2 || floors < 5 ? frontageMaterial.gallery : frontageMaterial.steel,
      color, offset:0 }, { masonry:scenery });
  }
  const a = p(-w, height), b = p(w, height), c = p(w, height, -depth), d = p(-w, height, -depth);
  if (floors < 5) {
    const e = p(-w * .52, height + depth * .27, -depth / 2);
    const f = p(w * .52, height + depth * .27, -depth / 2);
    const tile = width % 2 ? '#7f5948' : '#475c5b';
    /** @param {number[]} x @param {number[]} y @param {number[]} z */
    const slope = (x, y, z) => normalize(cross(subtract(y, x), subtract(z, x)));
    scenery.quad(a, b, f, e, tile, slope(a, b, f));
    scenery.quad(c, d, e, f, tile, slope(c, d, e));
    scenery.triangle(b, c, f, tile, slope(b, c, f));
    scenery.triangle(d, a, e, tile, slope(d, a, e));
    return;
  }
  scenery.quad(a, b, c, d, '#b9baa4');
  // A stair and lift core projects through the parapet. Balconies under
  // separate slabs on taller blocks break up the repeated pane grids.
  const sign = floors % 2 ? 1 : -1;
  const core = floors >= 8 ? height + 3.1 : height + 1.6;
  scenery.box(p(w * .38 * sign, core / 2, -depth + .75), [width * .31, core, depth * .43], '#d5c7ac', yaw);
  const face = wallFace(spec, 0), left = w * (-.53 + sign * .32), right = w * (.53 + sign * .32);
  const h = height + .36, out = Math.min(depth * .18, 2.3);
  emitFrontageCourse({face, left, right, base:-.15, top:h, floors, bays:Math.max(2, Math.round(w * .35)),
    family:frontageMaterial.gallery, color:'#ddcfb6', offset:out}, { masonry:scenery });
  scenery.quad(p(left, -.15), p(left, -.15, out), p(left, h, out), p(left, h), '#8d978d', wallFace(spec, 3).normal);
  scenery.quad(p(right, -.15, out), p(right, -.15), p(right, h), p(right, h, out), '#8d978d', wallFace(spec, 1).normal);
  scenery.quad(p(left, h, out), p(right, h, out), p(right, h), p(left, h), '#e0d3bc');
  scenery.quad(p(left, height), p(left, h), p(right, h), p(right, height), '#afaa95', wallFace(spec, 2).normal);
}

/**
 * A grey-tile house. Occupied lots get wooden doors, red lintels and curved
 * fire walls. Give each wall its own stone plinth on sloping streets.
 * @param {Lot & {base:number, inhabited?:boolean}} spec
 * @param {{ scenery: BackdropMesh, groundAt?:(x:number,z:number)=>number }} sinks
 * @returns {number} Original solid envelope, including the ridge.
 */
export function emitParkBackdropHouse(spec, { scenery, groundAt }) {
  const { x, z, base, width, depth, height, color, yaw = 0, inhabited = false } = spec;
  const c = Math.cos(yaw), s = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const at = (u, y, v) => [x + u * c + v * s, base + y, z - u * s + v * c];
  const ridge = height + width * .19, peak = ridge - (inhabited ? .61 : 0);
  const tile = width % 3 ? '#34484b' : '#505348';
  const timber = width % 2 ? '#893d2a' : '#754035';
  for (let side = 0; side < 4; side++) {
    const face = wallFace(spec, side);
    const { point:p, normal:n, half:w } = face;
    const gable = side % 2 === 1;
    // The old envelope is fixed at the lowest corner. At Pinestring the
    // opposite corner can be 3.4 m higher, close to the eaves.
    /** @param {number} u */
    const ground = u => {
      const [x, , z] = p(u, 0);
      return groundAt ? groundAt(x, z) - base : 0;
    };
    const sill = Math.max(0, ground(-w), ground(-w / 2), ground(0), ground(w / 2), ground(w));
    const apron = Math.min(height - .16, sill + .43);
    const floors = height - apron >= 4.65 ? 2 : 1;
    const threshold = Math.max(.08, ground(0) + .03);
    const door = inhabited && !gable && height - threshold > 2.48;
    const bays = Math.max(2, Math.round(w * .78));
    const family = height - apron < 1.2 ? frontageMaterial.brickwork : frontageMaterial.gallery;
    scenery.quad(p(-w, -.14), p(w, -.14), p(w, apron), p(-w, apron), '#858175', n);
    const spans = door ? [[-w, -1.12], [1.12, w]] : [[-w, w]];
    for (const [left, right] of spans) {
      emitFrontageCourse({ face, left, right, base:apron, top:height, offset:0,
        bays:door ? Math.max(1, Math.round((w - 1.12) / 2.2)) : bays,
        floors, family, color }, { masonry:scenery });
    }
    if (door) {
      const lintel = Math.min(threshold + 2.71, height - .40);
      scenery.quad(p(-1.12, apron), p(1.12, apron), p(1.12, height), p(-1.12, height), color, n);
      scenery.quad(p(-1.05, threshold, .033), p(1.05, threshold, .033), p(1.05, lintel, .033), p(-1.05, lintel, .033), timber, n);
      for (const u of [-.43, .43]) {
        scenery.quad(p(u - .39, threshold + .1, .06), p(u + .39, threshold + .1, .06), p(u + .39, lintel - .29, .06),
          p(u - .39, lintel - .29, .06), '#49372d', n);
      }
      scenery.box(p(0, lintel, .15), [2.65, .20, .50], timber, yaw);
      scenery.quad(p(-.65, lintel - .21, .1), p(.65, lintel - .21, .1),
        p(.65, lintel - .09, .1), p(-.65, lintel - .09, .1), '#edbb64', n);
      // The principal entry faces the lane. Carved panels flank a red and
      // gilt lintel, with a small light under the projecting beam.
      if (side === 0) {
        for (const sign of [-1, 1]) {
          const a = sign * 1.08, b = a + .12;
          scenery.quad(p(a, threshold + .13, .09), p(b, threshold + .13, .09), p(b, lintel - .16, .09),
            p(a, lintel - .16, .09), '#ab3020', n);
          const u = sign * .43;
          for (const y of [threshold + .68, lintel - .59]) {
            scenery.quad(p(u - .39, y, .086), p(u + .39, y, .086),
              p(u + .39, y + .08, .086), p(u - .39, y + .08, .086), timber, n);
          }
        }
        if (width >= 11) {
          for (const u of [-1.18, 1.18]) {
            const loc = p(u, lintel - .39, .31);
            scenery.box(loc, [.32, .46, .32], '#cf482c', yaw + Math.PI / 4);
            scenery.quad(p(u - .05, lintel - .83, .33), p(u + .05, lintel - .83, .33),
              p(u + .05, lintel - .61, .33), p(u - .05, lintel - .61, .33), '#d59749', n);
          }
        }
      }
    }
    if (!gable) {
      const sign = side === 0 ? 1 : -1;
      const slope = (peak - height) / (depth / 2);
      const y = height - slope * .52;
      scenery.quad(p(-w, y, .52), p(w, y, .52), at(sign * w, peak, 0), at(-sign * w, peak, 0),
        tile, normalize([n[0] * slope, 1, n[2] * slope]));
      scenery.quad(p(-w, y - .17, .52), p(w, y - .17, .52), p(w, y, .52), p(-w, y, .52), timber, n);
      scenery.quad(p(w, y - .17, .52), p(-w, y - .17, .52), p(-w, height - .17), p(w, height - .17),
        '#533c30', [0, -1, 0]);
    } else if (!inhabited) {
      scenery.triangle(p(-w, height), p(w, height), p(0, ridge), color, n);
    } else {
      // The flattened shoulder and upswept centre form a Lingnan wok-ear gable.
      // Keep the cap inside the old height so it still matches camera collision.
      const rise = ridge - height;
      const profile = width <= 10
        ? [[-1, .24], [-.60, .45], [-.33, 1], [.33, 1], [.60, .45], [1, .24]]
        : [[-1, .24], [-.54, .35], [-.29, .88], [-.16, 1],
          [.16, 1], [.29, .88], [.54, .35], [1, .24]];
      const eye = height + rise * .42;
      scenery.quad(p(-.43, eye, .04), p(0, eye - .32, .04), p(.43, eye, .04), p(0, eye + .32, .04), timber, n);
      scenery.quad(p(-.27, eye, .07), p(0, eye - .21, .07), p(.27, eye, .07), p(0, eye + .21, .07), '#35332c', n);
      for (let i = 1; i < profile.length; i++) {
        const [a, ha] = profile[i - 1], [b, hb] = profile[i];
        const left = a * w, right = b * w, ya = height + rise * ha, yb = height + rise * hb;
        scenery.quad(p(left, height), p(right, height), p(right, yb - .16), p(left, ya - .16), color, n);
        scenery.quad(p(left, ya - .16), p(right, yb - .16), p(right, yb), p(left, ya), tile, n);
        scenery.quad(p(left, ya), p(right, yb), p(right, yb, -.19), p(left, ya, -.19), tile);
      }
    }
  }
  return base + ridge;
}
