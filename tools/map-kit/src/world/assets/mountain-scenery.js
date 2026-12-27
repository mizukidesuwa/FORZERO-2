// @ts-check
import { clamp, cross, lerpPoint, subtract, TAU } from '../../core/math.js';
import {
  brickChimneyStyle,
  cliffOutcropStyle,
  colonialHouseStyle,
  mountainPineStyle,
  roadChevronStyle,
  timberJettyStyle,
  trailArchStyle,
  valveTowerStyle,
} from '../../data/map-authoring.js';
import { emitMountainTree } from './trees.js';

/**
 * @typedef {{ box(center: number[], size: number[], color: string, yaw?: number): void, quad(a: number[], b: number[], c: number[], d: number[], color: string, normal?: number[]): void, triangle(a: number[], b: number[], c: number[], color: string, normal?: number[]): void, tube(a: number[], b: number[], r1: number, r2: number, color: string, sides?: number, capped?: boolean): void }} ScenerySink
 * @typedef {{ ellipsoid(center: number[], radii: number[], color: string, lon?: number, lat?: number, roll?: number, yaw?: number): void, triangle(a: number[], b: number[], c: number[], color: string, normal?: number[]): void }} FoliageSink
 * @typedef {(x: number, z: number, width: number, depth: number, yaw: number, height: number) => void} FootprintSink
 * @typedef {(x: number, z: number, radius: number) => void} TreeSiteSink
 */

/** @param {number} a @param {number} b @param {number} [c] */
function hash01(a, b, c = 0) {
  const v = Math.sin(a * 12.9898 + b * 78.233 + c * 37.719) * 43758.5453;
  return v - Math.floor(v);
}

/** @param {number[]} a @param {number[]} b @param {number[]} c */
function faceNormal(a, b, c) {
  const n = cross(subtract(b, a), subtract(c, a));
  const len = Math.hypot(n[0], n[1], n[2]);
  return len > 1e-6 ? [n[0] / len, n[1] / len, n[2] / len] : [0, 1, 0];
}

/**
 * Radial stone surround with dark glazing. The local frame looks out of the wall,
 * with its origin at the spring line (or the centre of a circular gable light).
 * @param {ScenerySink} scenery
 * @param {(u:number, y:number, out:number) => number[]} pt
 * @param {number[]} normal
 * @param {number} radius
 * @param {number} rim
 * @param {string} glass
 * @param {boolean} [round]
 */
function emitFanlight(scenery, pt, normal, radius, rim, glass, round = false) {
  const center = pt(0, 0, 0.046);
  let inner = pt(radius, 0, 0.046), outer = pt(radius + rim, 0, 0.065);
  for (let i = 1; i <= (round ? 12 : 6); i++) {
    const a = Math.PI * i / 6, c = Math.cos(a), s = Math.sin(a);
    const next = pt(radius * c, radius * s, 0.046);
    const edge = pt((radius + rim) * c, (radius + rim) * s, 0.065);
    const key = !round && (i === 3 || i === 4);
    scenery.triangle(center, inner, next, glass, normal);
    scenery.quad(inner, outer, edge, next, key ? colonialHouseStyle.trim : colonialHouseStyle.quoin, normal);
    inner = next;
    outer = edge;
  }
}

/**
 * Emit a complete watertight Hong Kong colonial / waterworks building with pitched tiled roof.
 * @param {{ x: number, z: number, width: number, depth: number, height?: number, style?: 'brick' | 'ochre' | 'stone', yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitColonialHouse(
  { x, z, width, depth, height = 6.5, style = 'brick', yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  /** @param {number} nu @param {number} ny @param {number} nv */
  const dir = (nu, ny, nv) => [nu * cos + nv * sin, ny, nv * cos - nu * sin];

  const plinthH = 0.55;
  const roofH = clamp(Math.min(width, depth) * 0.24, 1.35, Math.max(1.35, height * 0.34));
  const wallTop = Math.max(2.6, height - roofH);
  const wallCol = colonialHouseStyle.walls[style] ?? colonialHouseStyle.walls.brick;
  const hall = colonialHouseStyle.hall;
  const isHall = style === 'brick' && width >= hall.minWidth && depth >= hall.minDepth && wallTop >= hall.minWall;

  // Grounded granite plinth and main masonry body.
  scenery.box(pt(0, (plinthH - 0.28) * 0.5, 0), [width + 0.34, plinthH + 0.28, depth + 0.34], colonialHouseStyle.plinth, yaw);
  scenery.box(pt(0, (plinthH + wallTop) * 0.5, 0), [width, wallTop - plinthH, depth], wallCol, yaw);
  scenery.box(pt(0, wallTop - 0.09, 0), [width + 0.24, 0.18, depth + 0.24], colonialHouseStyle.trim, yaw);

  // Granite corner quoins for crisp silhouette edges.
  for (const su of [-1, 1]) {
    for (const sv of [-1, 1]) {
      scenery.box(
        pt(su * (width * 0.5 - 0.14), (plinthH + wallTop - 0.18) * 0.5, sv * (depth * 0.5 - 0.14)),
        [0.42, wallTop - plinthH - 0.18, 0.42],
        colonialHouseStyle.quoin,
        yaw,
      );
    }
  }

  // Facade windows along front/back and sides.
  const floors = isHall ? 1 : Math.max(1, Math.min(3, Math.round((wallTop - plinthH - 0.5) / 2.25)));
  const floorSpan = (wallTop - plinthH - 0.45) / floors;
  const frontBays = Math.max(1, Math.min(5, Math.floor((width - 1.4) / 2.3)));
  const sideBays = Math.max(1, Math.min(4, Math.floor((depth - 1.4) / 2.3)));

  /** @param {number} u @param {number} yc @param {number} v @param {boolean} zFace @param {number} sign @param {boolean} [door] */
  const emitOpening = (u, yc, v, zFace, sign, door = false) => {
    const n = zFace ? dir(0, 0, sign) : dir(sign, 0, 0);
    const r = isHall ? (door ? 0.85 : 0.64) : 0.50;
    const head = isHall ? wallTop - r - 0.62 : door ? Math.min(plinthH + 1.88, wallTop - 0.28) : yc + Math.min(0.69, floorSpan * 0.29);
    const bottom = door ? plinthH : isHall ? plinthH + 0.60 : yc - Math.min(0.69, floorSpan * 0.29);
    const h = head - bottom;
    /** @param {number} du @param {number} dy @param {number} out */
    const wp = (du, dy, out) => zFace
      ? pt(u + sign * du, head + dy, v + sign * out)
      : pt(u + sign * out, head + dy, v - sign * du);
    /** @param {number} l @param {number} b @param {number} r @param {number} t @param {number} out @param {string} col */
    const panel = (l, b, r, t, out, col) => {
      scenery.quad(wp(l, b, out), wp(r, b, out), wp(r, t, out), wp(l, t, out), col, n);
    };
    const trim = colonialHouseStyle.quoin;
    panel(-r - 0.14, -h, r + 0.14, isHall ? 0 : 0.12, 0.025, trim);
    panel(-r, -h, r, 0, 0.046, door ? colonialHouseStyle.shutter : colonialHouseStyle.glass);
    if (isHall) {
      emitFanlight(scenery, wp, n, r, 0.14, colonialHouseStyle.fanlight);
      panel(-r - 0.20, -0.065, r + 0.20, 0.035, 0.082, colonialHouseStyle.trim);
      if (door) {
        panel(-r, -h * 0.22, r, 0, 0.055, colonialHouseStyle.glass);
        panel(-r, -h * 0.22 - 0.04, r, -h * 0.22 + 0.04, 0.060, trim);
      }
    } else if (!door) {
      for (const s of [-1, 1]) panel(s * 0.77 - 0.115, -h, s * 0.77 + 0.115, 0, 0.062, colonialHouseStyle.shutter);
    }
    panel(-0.033, -h, 0.033, 0, 0.067, door ? colonialHouseStyle.eaves : trim);
    if (!door) panel(-r, -h * 0.43 - 0.034, r, -h * 0.43 + 0.034, 0.073, trim);
    const span = r * 2 + 0.42;
    if (door) {
      scenery.box(wp(0, -h - 0.11, 0.14), zFace ? [span, 0.22, 0.32] : [0.32, 0.22, span], colonialHouseStyle.sill, yaw);
    } else {
      // Fold the sill back to the wall. Its rear face is entirely inside the masonry.
      const l = -span * 0.5, r = span * 0.5, b = -h - 0.11, t = -h;
      panel(l, b, r, t, 0.18, colonialHouseStyle.sill);
      scenery.quad(wp(l,t,0.18), wp(r,t,0.18), wp(r,t,0), wp(l,t,0), trim, [0,1,0]);
      scenery.quad(wp(l,b,0), wp(r,b,0), wp(r,b,0.18), wp(l,b,0.18), colonialHouseStyle.plinth, [0,-1,0]);
      for (const s of [-1, 1]) {
        const a = wp(s*r,b,0.18), b0 = wp(s*r,b,0), c = wp(s*r,t,0), d = wp(s*r,t,0.18);
        const norm = zFace ? dir(s * sign, 0, 0) : dir(0, 0, -s * sign);
        if (s > 0) scenery.quad(a, b0, c, d, trim, norm);
        else scenery.quad(d, c, b0, a, trim, norm);
      }
    }
  };

  for (let f = 0; f < floors; f++) {
    const yc = plinthH + 0.25 + floorSpan * (f + 0.52);
    for (let b = 0; b < frontBays; b++) {
      const u = ((b + 0.5) / frontBays - 0.5) * (width - 1.5);
      for (const s of [-1, 1]) {
        emitOpening(u, yc, s * depth * 0.5, true, s, f === 0 && s === 1 && b === Math.floor(frontBays / 2));
        if (isHall && b > 0) {
          const pier = (b / frontBays - 0.5) * (width - 1.5);
          scenery.box(pt(pier, (wallTop + plinthH) * 0.5, s * depth * 0.5),
            [0.32, wallTop - plinthH, 0.20], brickChimneyStyle.brickDark, yaw);
        }
      }
    }
    for (let b = 0; b < sideBays; b++) {
      const v = ((b + 0.5) / sideBays - 0.5) * (depth - 1.5);
      const entry = isHall && sideBays % 2 === 1 && b === Math.floor(sideBays / 2);
      for (const s of [-1, 1]) emitOpening(s * width * 0.5, yc, v, false, s, entry);
    }
  }

  // A slate gable over the engine hall, hipped tile roofs over residences.
  const oh = 0.45;
  const hw = width * 0.5 + oh, hd = depth * 0.5 + oh;
  const fl = pt(-hw, wallTop, hd), fr = pt(hw, wallTop, hd);
  const br = pt(hw, wallTop, -hd), bl = pt(-hw, wallTop, -hd);
  const soffitN = dir(0, -1, 0);
  scenery.quad(fl, bl, br, fr, colonialHouseStyle.eaves, soffitN);

  if (isHall) {
    const rl = pt(-hw, height, 0), rr = pt(hw, height, 0);
    scenery.quad(fl, fr, rr, rl, colonialHouseStyle.slate, faceNormal(fl, fr, rr));
    scenery.quad(br, bl, rl, rr, colonialHouseStyle.slateDark, faceNormal(br, bl, rl));
    scenery.box(pt(0, height, 0), [hw * 2 + 0.14, 0.18, 0.28], colonialHouseStyle.slateDark, yaw);
    for (const sign of [-1, 1]) {
      const n = dir(sign, 0, 0);
      const a = pt(sign * hw, wallTop, sign * hd), b = pt(sign * hw, wallTop, -sign * hd);
      const crown = pt(sign * hw, height, 0);
      scenery.triangle(a, b, crown, wallCol, n);
      const center = wallTop + roofH * 0.36;
      const r = roofH * 0.19;
      /** @param {number} u @param {number} dy @param {number} [out] */
      const light = (u, dy, out = 0.08) => pt(sign * (hw + out), center + dy, -sign * u);
      emitFanlight(scenery, light, n, r, 0.14, colonialHouseStyle.fanlight, true);
      scenery.quad(light(-r,-0.03), light(r,-0.03), light(r,0.03), light(-r,0.03), colonialHouseStyle.trim, n);
      scenery.quad(light(-0.03,-r), light(0.03,-r), light(0.03,r), light(-0.03,r), colonialHouseStyle.trim, n);
      for (const eave of [a, b]) scenery.tube(eave, crown, 0.10, 0.10, colonialHouseStyle.sill, 4, false);
    }
  } else if (width >= depth) {
    const ridgeHalf = Math.max(0.35, (width - depth * 0.62) * 0.5);
    const rl = pt(-ridgeHalf, height, 0), rr = pt(ridgeHalf, height, 0);
    scenery.quad(fl, fr, rr, rl, colonialHouseStyle.roof, faceNormal(fl, fr, rr));
    scenery.quad(br, bl, rl, rr, colonialHouseStyle.roofDark, faceNormal(br, bl, rl));
    scenery.triangle(bl, fl, rl, colonialHouseStyle.roofDark, faceNormal(bl, fl, rl));
    scenery.triangle(fr, br, rr, colonialHouseStyle.roof, faceNormal(fr, br, rr));
    scenery.box(pt(0, height + 0.03, 0), [ridgeHalf * 2 + 0.24, 0.14, 0.24], colonialHouseStyle.ridge, yaw);
  } else {
    const ridgeHalf = Math.max(0.35, (depth - width * 0.62) * 0.5);
    const rf = pt(0, height, ridgeHalf), rb = pt(0, height, -ridgeHalf);
    scenery.quad(fr, br, rb, rf, colonialHouseStyle.roof, faceNormal(fr, br, rb));
    scenery.quad(bl, fl, rf, rb, colonialHouseStyle.roofDark, faceNormal(bl, fl, rf));
    scenery.triangle(fl, fr, rf, colonialHouseStyle.roof, faceNormal(fl, fr, rf));
    scenery.triangle(br, bl, rb, colonialHouseStyle.roofDark, faceNormal(br, bl, rb));
    scenery.box(pt(0, height + 0.03, 0), [0.24, 0.14, ridgeHalf * 2 + 0.24], colonialHouseStyle.ridge, yaw);
  }
  if (!isHall) {
    // Start in the wall volume so the stack also meets steep roofs at its low corner.
    const u = width >= depth ? width * 0.23 : -width * 0.16;
    const v = width >= depth ? -depth * 0.16 : depth * 0.23;
    scenery.box(pt(u, wallTop + roofH * 0.5 + 0.26, v), [0.53, roofH + 0.52, 0.53], colonialHouseStyle.quoin, yaw);
    scenery.box(pt(u, height + 0.58, v), [0.64, 0.12, 0.64], colonialHouseStyle.eaves, yaw);
  }

  footprint?.(x, z, width, depth, yaw, height);
}

/**
 * Emit a deterministic cluster of sculpted hillside broadleaf trees grounded per-tree on slopes.
 * @param {{ x: number, z: number, radius?: number, height?: number, density?: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, foliage: FoliageSink, footprint?: FootprintSink | null, treeSite?: TreeSiteSink | null, groundOffset?: (tx: number, tz: number) => number }} sinks
 */
export function emitTreeGrove(
  { x, z, radius = 7, height = 6.5, density = 5, yaw = 0 },
  { scenery, foliage, footprint = null, treeSite = null, groundOffset = () => 0 },
) {
  const count = clamp(Math.round(density), 3, 7);
  /** @type {{ tx: number, tz: number }[]} */
  const placed = [];
  for (let i = 0; i < count; i++) {
    const rFrac = i === 0 ? 0.08 * hash01(x, z, i + 1) : 0.40 + 0.52 * Math.sqrt(i / Math.max(1, count - 1));
    const angle = yaw + i * 2.399963229728653 + (hash01(x, z, i + 7) - 0.5) * 0.45;
    let tx = x + Math.cos(angle) * radius * rFrac;
    let tz = z + Math.sin(angle) * radius * rFrac;
    // Push apart slightly if two stems fall too close.
    for (const prev of placed) {
      const dx = tx - prev.tx, dz = tz - prev.tz, d = Math.hypot(dx, dz);
      if (d < 2.2) {
        const push = (2.2 - d) + 0.2;
        const a = d > 1e-4 ? Math.atan2(dz, dx) : angle;
        tx += Math.cos(a) * push;
        tz += Math.sin(a) * push;
      }
    }
    placed.push({ tx, tz });
    const hScale = i === 0 ? 0.96 + hash01(x, z, 3) * 0.18 : 0.72 + hash01(tx, tz, i + 11) * 0.42;
    const th = clamp(height * hScale, 2.6, 11);
    const ty = groundOffset(tx, tz);
    emitMountainTree(
      { x: tx, y: ty, z: tz, height: th, roadside: true, withTrunk: true },
      {
        scenery,
        foliage,
        trunkFootprint: (root, top, trunkRadius) =>
          footprint?.(root[0], root[2], Math.max(0.38, trunkRadius * 2.1), Math.max(0.38, trunkRadius * 2.1), 0, ty + Math.max(2.2, top[1] - ty)),
      },
    );
    treeSite?.(tx, tz, th * 0.45);
  }

  // Two low grounded forest-floor mossy boulders at grove core.
  for (let s = 0; s < 2; s++) {
    const a = yaw + s * 2.4 + hash01(x, z, s + 31) * 1.1;
    const bx = x + Math.cos(a) * Math.min(2.2, radius * 0.28);
    const bz = z + Math.sin(a) * Math.min(2.2, radius * 0.28);
    const by = groundOffset(bx, bz);
    scenery.box([bx, by + 0.08, bz], [0.85 + s * 0.25, 0.36, 0.68], s === 0 ? '#68645b' : '#585c49', yaw + a);
  }
}

/**
 * Emit a multi-faceted sculptural LMD granite crag / outcrop embedded into terrain slopes.
 * @param {{ x: number, z: number, width: number, depth: number, height: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitCliffOutcrop(
  { x, z, width, depth, height, yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];

  /** @param {number} ox @param {number} oz @param {number} rx @param {number} ry @param {number} rz @param {number} twist @param {boolean} mossyTop */
  const emitPrism = (ox, oz, rx, ry, rz, twist, mossyTop) => {
    const sides = 5;
    /** @type {number[][]} */
    const base = [];
    /** @type {number[][]} */
    const shoulder = [];
    for (let i = 0; i < sides; i++) {
      const a = (i / sides) * TAU + twist;
      const wob = 0.86 + 0.24 * Math.sin(i * 2.7 + twist * 2.1);
      base.push(pt(ox + Math.cos(a) * rx * wob, -0.45, oz + Math.sin(a) * rz * wob));
      const a2 = a + 0.22;
      const wob2 = 0.62 + 0.20 * Math.cos(i * 1.9 - twist);
      shoulder.push(pt(ox + Math.cos(a2) * rx * wob2, ry * (0.64 + 0.14 * (i % 2)), oz + Math.sin(a2) * rz * wob2));
    }
    const peak = pt(ox + rx * 0.08, ry, oz - rz * 0.06);
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      const sideCol = i % 2 === 0 ? cliffOutcropStyle.mid : cliffOutcropStyle.shadow;
      const capCol = mossyTop && i % 2 === 0 ? cliffOutcropStyle.moss : cliffOutcropStyle.top;
      scenery.triangle(base[i], shoulder[j], base[j], cliffOutcropStyle.base, faceNormal(base[i], shoulder[j], base[j]));
      scenery.triangle(base[i], shoulder[i], shoulder[j], sideCol, faceNormal(base[i], shoulder[i], shoulder[j]));
      scenery.triangle(shoulder[i], peak, shoulder[j], capCol, faceNormal(shoulder[i], peak, shoulder[j]));
    }
  };

  const fracture = hash01(x, z) - 0.5;
  emitPrism(0, 0, width * 0.44, height, depth * 0.44, 0.25 + fracture, true);
  emitPrism(-width * 0.24, depth * 0.14, width * 0.28, height * (0.72 + fracture * 0.18), depth * 0.30, 1.35, false);
  emitPrism(width * 0.22, -depth * 0.16, width * 0.25, height * (0.56 - fracture * 0.18), depth * 0.26, 2.45, true);

  footprint?.(x, z, width * 0.9, depth * 0.9, yaw, height);
}

/**
 * Emit a deterministic curved subtropical Hong Kong coastal palm.
 * @param {{ x: number, z: number, height?: number, yaw?: number }} spec
 * @param {{ scenery: Pick<ScenerySink, 'tube'>, foliage: FoliageSink, footprint?: FootprintSink | null, treeSite?: TreeSiteSink | null }} sinks
 */
export function emitCoastalPalm(
  { x, z, height = 6.5, yaw = 0 },
  { scenery, foliage, footprint = null, treeSite = null },
) {
  const s = height / 6.0;
  const leanX = Math.cos(yaw) * 0.75 * s, leanZ = -Math.sin(yaw) * 0.75 * s;
  const base = [x, -0.05, z];
  const top = [x + leanX, height * 0.86, z + leanZ];
  let prev = base;
  const steps = 6;
  for (let i = 1; i <= steps; i++) {
    const u = i / steps;
    const next = lerpPoint(base, top, u);
    next[0] -= Math.sin(Math.PI * u) * leanX * 0.35;
    next[2] -= Math.sin(Math.PI * u) * leanZ * 0.35;
    const col = i % 2 === 0 ? '#85785d' : '#786c52';
    scenery.tube(prev, next, (0.19 - u * 0.07) * s, (0.18 - u * 0.07) * s, col, 6, false);
    prev = next;
  }
  foliage.ellipsoid(top, [0.34 * s, 0.40 * s, 0.34 * s], '#5d7442', 6, 4);
  const fronds = 10;
  for (let i = 0; i < fronds; i++) {
    const bearing = yaw + i * 2.399963229728653;
    const dx = Math.cos(bearing), dz = Math.sin(bearing);
    const sx = -dz, sz = dx;
    const reach = (2.0 + 0.65 * hash01(x, z, i + 1)) * s;
    const arch = 0.58 + (i % 3) * 0.14;
    const origin = [top[0], top[1] + (i % 3) * 0.07 * s, top[2]];
    /** @param {number} t */
    const pt = t => [
      origin[0] + dx * t * reach,
      origin[1] + (Math.sin(t * Math.PI) * arch - t * t * 0.68) * s,
      origin[2] + dz * t * reach,
    ];
    for (let j = 0; j < 5; j++) {
      const t0 = j / 5, t1 = (j + 1) / 5;
      const a = pt(t0), b = pt(t1);
      const w = Math.pow(Math.sin(Math.PI * t1), 0.78) * 0.44 * s;
      const mid = lerpPoint(a, b, 0.7);
      const colL = i % 2 === 0 ? '#648144' : '#7b9350';
      const colR = i % 3 === 0 ? '#556f3c' : '#6e8949';
      foliage.triangle(a, b, [mid[0] + sx * w, mid[1] - 0.14 * s, mid[2] + sz * w], colL, [0.06, 0.96, 0.18]);
      foliage.triangle(b, a, [mid[0] - sx * w, mid[1] - 0.18 * s, mid[2] - sz * w], colR, [-0.12, 0.95, -0.18]);
    }
  }
  footprint?.(x, z, 0.42, 0.42, 0, height * 0.86);
  treeSite?.(x, z, 2.0 * s);
}

/**
 * Emit a Hong Kong country park timber-and-granite trailhead archway with open center passage.
 * @param {{ x: number, z: number, width?: number, height?: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitTrailArch(
  { x, z, width = 7.2, height = 4.6, yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  const postU = width * 0.5 - 0.42;
  const beamBase = height - 0.82;
  for (const s of [-1, 1]) {
    const u = s * postU;
    const [px, , pz] = pt(u, 0, 0);
    scenery.box(pt(u, 0.32, 0), [0.84, 0.96, 0.84], trailArchStyle.plinth, yaw);
    scenery.box(pt(u, (0.80 + beamBase) * 0.5, 0), [0.46, beamBase - 0.80, 0.46], trailArchStyle.timber, yaw);
    footprint?.(px, pz, 0.84, 0.84, yaw, height);
  }
  scenery.box(pt(0, beamBase + 0.22, 0), [width + 0.56, 0.42, 0.58], trailArchStyle.timber, yaw);
  scenery.box(pt(0, beamBase + 0.22, 0), [width * 0.62, 0.34, 0.66], trailArchStyle.sign, yaw);
  // Pitched country-park roof cap above cross-beam.
  const hw = width * 0.5 + 0.58, hd = 0.95;
  const y0 = beamBase + 0.42, yTop = height + 0.22;
  const fl = pt(-hw, y0, hd), fr = pt(hw, y0, hd), br = pt(hw, y0, -hd), bl = pt(-hw, y0, -hd);
  const rl = pt(-hw + 0.25, yTop, 0), rr = pt(hw - 0.25, yTop, 0);
  scenery.quad(fl, fr, rr, rl, trailArchStyle.roof, faceNormal(fl, fr, rr));
  scenery.quad(br, bl, rl, rr, trailArchStyle.roofDark, faceNormal(br, bl, rl));
  scenery.triangle(bl, fl, rl, trailArchStyle.roofDark, faceNormal(bl, fl, rl));
  scenery.triangle(fr, br, rr, trailArchStyle.roof, faceNormal(fr, br, rr));
}

/**
 * Emit a decorative row of high-contrast mountain-road corner apex chevron boards along local X.
 * @param {{ x: number, z: number, count?: number, spacing?: number, yaw?: number }} spec
 * @param {{ scenery: Pick<ScenerySink, 'box' | 'triangle'> }} sinks
 */
export function emitRoadChevron(
  { x, z, count = 3, spacing = 2.4, yaw = 0 },
  { scenery },
) {
  const n = clamp(Math.round(count), 1, 5);
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  /** @param {number} nu @param {number} ny @param {number} nv */
  const dir = (nu, ny, nv) => [nu * cos + nv * sin, ny, nv * cos - nu * sin];
  const frontN = dir(0, 0, 1), backN = dir(0, 0, -1);

  for (let i = 0; i < n; i++) {
    const u = (i - (n - 1) * 0.5) * spacing;
    scenery.box(pt(u, 0.65, 0), [0.09, 1.48, 0.09], roadChevronStyle.post, yaw);
    scenery.box(pt(u, 1.32, 0), [1.04, 0.62, 0.07], roadChevronStyle.board, yaw);
    for (const [sign, norm, col] of /** @type {const} */ ([[1, frontN, roadChevronStyle.chevron], [-1, backN, roadChevronStyle.chevronBack]])) {
      const v = sign * 0.042;
      const tip = pt(u + 0.24, 1.32, v);
      const top = pt(u - 0.22, 1.54, v);
      const bot = pt(u - 0.22, 1.10, v);
      const inner = pt(u - 0.02, 1.32, v);
      if (sign > 0) {
        scenery.triangle(bot, tip, inner, col, norm);
        scenery.triangle(inner, tip, top, col, norm);
      } else {
        scenery.triangle(tip, bot, inner, col, norm);
        scenery.triangle(tip, inner, top, col, norm);
      }
    }
  }
}

/**
 * Emit an octagonal granite reservoir dam sluice valve tower with flared plinth and conical dome.
 * @param {{ x: number, z: number, height?: number, radius?: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitValveTower(
  { x, z, height = 7.5, radius = 2.0, yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  const plinthTop = Math.min(1.6, height * 0.22);
  const shaftTop = height * 0.78;
  const coneTop = height;

  // Deeply inset flared granite plinth + octagonal masonry tower shaft.
  scenery.tube(pt(0, -2.5, 0), pt(0, plinthTop, 0), radius * 1.18, radius * 1.06, valveTowerStyle.plinth, 8, true);
  scenery.tube(pt(0, plinthTop - 0.05, 0), pt(0, shaftTop, 0), radius, radius * 0.94, valveTowerStyle.masonry, 8, true);
  scenery.tube(pt(0, shaftTop - 0.04, 0), pt(0, shaftTop + 0.28, 0), radius * 1.08, radius * 1.10, valveTowerStyle.cornice, 8, true);

  // Subtle vertical granite buttress ribs and recessed stone-framed arched openings on 4 cardinal faces.
  for (let i = 0; i < 4; i++) {
    const a = yaw + (i * Math.PI) / 2;
    const rc = Math.cos(a), rs = Math.sin(a);
    const rr = radius * 0.95;
    scenery.box([x + rr * rc, (plinthTop + shaftTop) * 0.5, z - rr * rs], [0.22, shaftTop - plinthTop - 0.12, 0.22], valveTowerStyle.rib, a);
    const oa = a + Math.PI / 4;
    const oc = Math.cos(oa), os = Math.sin(oa);
    const wy = plinthTop + (shaftTop - plinthTop) * 0.52;
    const wr = radius * 0.89;
    scenery.box([x + wr * oc, wy, z - wr * os], [0.16, (shaftTop - plinthTop) * 0.42, radius * 0.46], valveTowerStyle.recess, oa);
  }

  // Conical 8-sided roof + small bronze/granite finial.
  scenery.tube(pt(0, shaftTop + 0.26, 0), pt(0, coneTop - 0.25, 0), radius * 1.12, radius * 0.14, valveTowerStyle.dome, 8, true);
  scenery.box(pt(0, coneTop - 0.08, 0), [0.28, 0.42, 0.28], valveTowerStyle.finial, yaw);

  footprint?.(x, z, radius * 2.05, radius * 2.05, yaw, height);
}

/**
 * Emit a tapered 1907 Hong Kong pumping station red-brick chimney with granite banding.
 * @param {{ x: number, z: number, height?: number, width?: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitBrickChimney(
  { x, z, height = 14, width = 2.2, yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  const plinthH = clamp(height * 0.18, 1.8, 3.2);
  const shaftTop = height - 0.85;
  const baseR = width * 0.52;
  const topR = width * 0.31;

  // Granite foot, ventilated brick base, projecting sill for the stack.
  scenery.box(pt(0, -0.10, 0), [width * 1.15, 1.1, width * 1.15], brickChimneyStyle.plinth, yaw);
  scenery.box(pt(0, (plinthH + 0.45) * 0.5, 0), [width * 1.12, plinthH - 0.45, width * 1.12], brickChimneyStyle.brickDark, yaw);
  scenery.box(pt(0, plinthH + 0.12, 0), [width * 1.24, 0.26, width * 1.24], brickChimneyStyle.band, yaw);
  const ventR = Math.min(width * 0.19, plinthH * 0.22);
  const head = plinthH - ventR - 0.28;
  for (const [dx, dz] of [[0, 1], [1, 0], [0, -1], [-1, 0]]) {
    /** @param {number} u @param {number} y @param {number} d */
    const face = (u, y, d) => pt(dx * d + dz * u, y, dz * d - dx * u);
    const n = [dx * cos + dz * sin, 0, dz * cos - dx * sin];
    /** @param {number} u @param {number} dy @param {number} out */
    const vent = (u, dy, out) => face(u, head + dy, width * 0.56 + out);
    const bottom = 0.45 - head;
    scenery.quad(vent(-ventR, bottom, 0.046), vent(ventR, bottom, 0.046),
      vent(ventR, 0, 0.046), vent(-ventR, 0, 0.046), brickChimneyStyle.flue, n);
    emitFanlight(scenery, vent, n, ventR, 0.11, brickChimneyStyle.flue);

    // The square shaft flares at the crown and folds back inside the rim.
    /** @param {number} y0 @param {number} r0 @param {number} y1 @param {number} r1 @param {string} col */
    const course = (y0, r0, y1, r1, col) => {
      const a = face(-r0, y0, r0), b = face(r0, y0, r0), c = face(r1, y1, r1);
      scenery.quad(a, b, c, face(-r1, y1, r1), col, faceNormal(a, b, c));
    };
    course(plinthH + 0.25, baseR, shaftTop, topR, brickChimneyStyle.brick);
    course(shaftTop, topR, height - 0.34, topR * 1.25, brickChimneyStyle.brickDark);
    course(height - 0.34, topR * 1.25, height - 0.20, topR * 1.32, brickChimneyStyle.brick);
    course(height - 0.20, topR * 1.32, height, topR * 1.32, brickChimneyStyle.band);
    course(height, topR * 1.32, height, topR * 0.74, brickChimneyStyle.band);
    course(height, topR * 0.74, shaftTop, topR * 0.74, brickChimneyStyle.flue);
  }
  const bore = topR * 0.74;
  scenery.quad(pt(-bore, shaftTop, bore), pt(bore, shaftTop, bore),
    pt(bore, shaftTop, -bore), pt(-bore, shaftTop, -bore), brickChimneyStyle.flue, [0, 1, 0]);

  footprint?.(x, z, width * 1.15, width * 1.15, yaw, height);
}

/**
 * Emit a waterside timber-pile jetty extending along local +Z from v = 0 to v = length.
 * @param {{ x: number, z: number, length?: number, width?: number, yaw?: number }} spec
 * @param {{ scenery: ScenerySink, footprint?: FootprintSink | null }} sinks
 */
export function emitTimberJetty(
  { x, z, length = 12, width = 3.2, yaw = 0 },
  { scenery, footprint = null },
) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const pt = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  const deckY = 0.52;
  const hw = width * 0.5;
  const bents = Math.max(2, Math.round(length / 3.2));

  // Longitudinal timber stringers and side kerbs.
  for (const u of [-hw * 0.72, 0, hw * 0.72]) {
    scenery.box(pt(u, deckY - 0.14, length * 0.5), [0.18, 0.20, length], timberJettyStyle.beam, yaw);
  }
  for (const s of [-1, 1]) {
    scenery.box(pt(s * (hw - 0.10), deckY + 0.08, length * 0.5), [0.16, 0.14, length], timberJettyStyle.kerb, yaw);
  }

  // Cross bents with deep underwater timber piles + bollards at alternating bents.
  for (let i = 0; i <= bents; i++) {
    const v = 0.4 + ((length - 0.8) * i) / bents;
    for (const s of [-1, 1]) {
      const pu = s * (hw - 0.24);
      const topY = i === 0 || i === bents ? deckY + 0.42 : deckY - 0.02;
      scenery.tube(pt(pu, -3.2, v), pt(pu, topY, v), 0.14, 0.13, timberJettyStyle.pile, 6, true);
      if (i === bents) {
        scenery.tube(pt(pu, topY, v), pt(pu, topY + 0.16, v), 0.16, 0.11, timberJettyStyle.bollard, 6, true);
      }
    }
    scenery.box(pt(0, deckY - 0.24, v), [width - 0.15, 0.18, 0.20], timberJettyStyle.beam, yaw);
  }

  // Planked timber decking.
  const planks = Math.max(6, Math.round(length / 0.75));
  const step = length / planks;
  for (let i = 0; i < planks; i++) {
    const v = (i + 0.5) * step;
    scenery.box(
      pt(0, deckY, v),
      [width - 0.06, 0.09, step * 0.88],
      i % 2 === 0 ? timberJettyStyle.plankA : timberJettyStyle.plankB,
      yaw,
    );
  }

  const [cx, , cz] = pt(0, 0, length * 0.5);
  footprint?.(cx, cz, width, length, yaw, 1.1);
}

/**
 * Emit a layered conical mountain pine contrasting sharply with rounded broadleaf canopies.
 * @param {{ x: number, z: number, height?: number, yaw?: number }} spec
 * @param {{ scenery: Pick<ScenerySink, 'tube'>, foliage: FoliageSink, footprint?: FootprintSink | null, treeSite?: TreeSiteSink | null }} sinks
 */
export function emitMountainPine(
  { x, z, height = 7.5, yaw = 0 },
  { scenery, foliage, footprint = null, treeSite = null },
) {
  const s = height / 7.5;
  const trunkTop = height * 0.72;
  scenery.tube([x, -0.35, z], [x, trunkTop, z], 0.22 * s, 0.07 * s, mountainPineStyle.trunk, 6, false);

  const layers = 5;
  const lean = yaw + TAU * hash01(x, z, 41);
  const dx = Math.cos(lean) * 0.4 * s, dz = Math.sin(lean) * 0.4 * s;
  const colors = [
    mountainPineStyle.low,
    mountainPineStyle.low,
    mountainPineStyle.mid,
    mountainPineStyle.high,
    mountainPineStyle.crown,
  ];
  for (let l = 0; l < layers; l++) {
    const t = l / (layers - 1);
    const y0 = height * (0.28 + t * 0.50);
    const y1 = height * (0.50 + t * 0.46) + (l === layers - 1 ? 0.35 * s : 0);
    const r = (2.15 * (1 - t * 0.62) + (l % 2 === 0 ? 0.14 : -0.06)) * s;
    const sides = 6;
    const rot = lean + l * 0.78;
    const cx = x + dx * t, cz = z + dz * t;
    const col = colors[l];
    /** @type {number[][]} */
    const ring = [];
    for (let i = 0; i < sides; i++) {
      const a = rot + (i / sides) * TAU;
      const wob = 0.77 + 0.34 * hash01(x, z, l * 7 + i);
      const droop = (wob - 0.86) * s;
      ring.push([cx + Math.cos(a) * r * wob, y0 - droop, cz + Math.sin(a) * r * wob]);
    }
    const apex = [cx + dx * 0.25, y1, cz + dz * 0.25];
    const center = [cx, y0 - 0.30 * s, cz];
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      foliage.triangle(ring[i], apex, ring[j], col, faceNormal(ring[i], apex, ring[j]));
      foliage.triangle(ring[i], ring[j], center, mountainPineStyle.low, faceNormal(ring[i], ring[j], center));
    }
  }

  footprint?.(x, z, 0.44, 0.44, 0, trunkTop);
  treeSite?.(x, z, height * 0.34);
}

/** Low granite valve house. The base extends down into the dam apron.
 * @param {{x:number, y:number, z:number, yaw:number}} spec
 * @param {{scenery:ScenerySink}} sinks
 */
export function emitGraniteValveHouse({x,y:level,z,yaw}, {scenery:mesh}) {
  const c = Math.cos(yaw), s = -Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const point = (u,y,v) => [x + c*u - s*v, level + y, z + s*u + c*v];
  /** @param {number} u @param {number} y @param {number} v @param {number} w @param {number} h @param {number} d @param {string} col */
  const block = (u,y,v,w,h,d,col) => mesh.box(point(u,y,v),[w,h,d],col,yaw);
  block(0,-1.25,0,7.28,3.6,4.28,'#837865');
  block(0,.63,0,7.4,.16,4.4,'#ae9f82');
  const stones = ['#b8a78c','#a89a84','#b5a38f','#ae9f87'];
  for (let row=0; row<8; row++) {
    const y = .71 + (row + .5)*.41;
    block(0,y,0,7,.41,4,stones[row%4]);
    for (const side of [-1,1]) for (const end of [-1,1]) {
      const long = row%2 === 0;
      block(side*(long ? 3.16 : 3.32),y,end*(long ? 1.82 : 1.66),
            long ? .8 : .48,.405,long ? .48 : .8,'#cab999');
    }
  }
  block(0,4.08,0,7.22,.18,4.22,'#87765e');
  block(0,4.28,0,7.53,.22,4.53,'#dbc9a7');
  block(0,4.46,0,7.17,.14,4.17,'#6a6555');
  block(0,4.62,0,7.28,.18,4.28,'#b7ab92');
  // Outward-facing local bases for both long walls and both end walls.
  for (const [u,v] of [[0,1],[-1,0],[1,0],[0,-1]]) {
    const n = [c*u-s*v,0,s*u+c*v];
    for (const at of (v ? [-2.04,0,2.04] : [0])) {
      /** @param {number} a @param {number} h @param {number} d */
      const face = (a,h,d) => point(u*(3.5+d)+v*(at+a),2.86+h,v*(2+d)-u*(at+a));
      /** @param {number} a @param {number} h @param {number} d @param {number} w @param {number} b @param {number} t @param {string} col */
      const panel = (a,h,d,w,b,t,col) =>
        mesh.box(face(a,h,d),v?[w,b,t]:[t,b,w],col,yaw);
      emitFanlight(mesh,face,n,.51,.15,'#293f3c');
      panel(0,-.79,.025,1.03,1.58,.055,'#203b39');
      for (const side of [-1,1]) panel(.585*side,-.79,.041,.15,1.58,.14,'#d2c09e');
      for (let i=0; i<8; ++i) panel(0,-.17-.18*i,.074,.96,.076,.065,'#46665c');
      panel(0,-1.62,.075,1.46,.105,.25,'#d7c8af');
      panel(0,-.03,.084,1.08,.083,.09,'#ab9061');
    }
  }
}
