// @ts-check
import { TAU, WATER_Y, cross, normalize, randomSource, subtract } from '../core/math.js';
import { campusEdges } from '../data/campus-survey.js';
import { emitCampusStreetLife, emitStreetCrown, emitTransitBay } from '../world/assets/index.js';
import { along, courseFrame, transitSites } from '../world/geometry.js';
import { getCampusProvider } from '../world/registry.js';
import { Shape } from '../core/shape.js';
import { buildingAt, cityWallAt, rideElevation, surfaceKindAt, terrainMeshHeight, waterHazardAt } from '../world/query.js';

/**
 * @typedef {'boulder' | 'fernShrub' | 'meadowGrass' | 'wildflowers' | 'roadPebbles' | 'trailBollard'} PropKind
 * @typedef {{ x: number, z: number, r: number }} TreeSite
 * @typedef {{ low: [number, number, number], high: [number, number, number] }} PropBounds
 * @typedef {{ kind: PropKind|'street'|'tower', mesh: any, count: number, bounds: PropBounds, castsShadow: boolean, isFoliage: boolean,
 *   instances:Float32Array, extent: ReturnType<typeof propExtent>, selected?:Uint32Array, visible:number }} PropBatch
 */

const CELL_SIZE = 96;

/** Keep full-sized roadside solids on economy settings. Only the small
 * decorative plants use density thinning. */
function streetEntries() {
  /** @type {Map<string,Shape>} */
  const shapes=new Map();
  /** @type {Map<string,{far:boolean,avenue:boolean,leaves:boolean,shape:Shape, raw:number[], bounds:PropBounds}>} */
  const groups=new Map();
  for(const {mode,index,x,z,yaw,accent,scale=1,y=0} of transitSites) {
    const life=['tower','plane','rack','shelter','notice','locker','seat','parterre'].includes(mode);
    const leaves=mode==='crown', avenue=leaves||mode==='plane';
    const variation=leaves?index:['tower','skyline','plane','rack'].includes(mode)?index%3:0;
    const key=mode+variation;
    let shape=shapes.get(key);
    if(!shape) {
      shape=new Shape();
      if (mode==='plane') Object.assign(shape,{lodEllipsoids:[]});
      if(leaves)emitStreetCrown({index:variation},{scenery:shape});
      else if(life)emitCampusStreetLife({mode,index:variation},{scenery:shape});
      else emitTransitBay({x:0,z:0,yaw:0,index:variation,mode,accent},{scenery:shape});
      shapes.set(key,shape);
    }
    const cell=key+':'+Math.floor(x/campusEdges.cell)+':'+Math.floor(z/campusEdges.cell);
    let group=groups.get(cell);
    if(!group) {
      group={shape,leaves,far:mode==='tower'||mode==='skyline'||avenue||mode==='shops',avenue,raw:[],
        bounds:{low:[x,0,z],high:[x,mode==='tower'?76:mode==='skyline'?50:avenue?23:7,z]}};
      groups.set(cell,group);
    }
    group.raw.push(x,y,z,scale,-yaw,0,1,group.far ? 5 : 2);
    const {low,high}=group.bounds;
    high[1]=Math.max(high[1],y+(avenue?14*scale:0));
    const r=mode==='tower'?22:mode==='skyline'?18:avenue?9*scale:mode==='shops'?13:7;
    low[0]=Math.min(low[0],x-r);low[2]=Math.min(low[2],z-r);
    high[0]=Math.max(high[0],x+r);high[2]=Math.max(high[2],z+r);
  }
  return Array.from(groups.values(),({shape,raw,bounds,far,avenue,leaves})=>({shape,bounds,avenue,
    kind:far?/** @type {const} */('tower'):/** @type {const} */('street'),castsShadow:true,isFoliage:leaves,instances:new Float32Array(raw)}));
}

/** @type {Record<PropKind, number>} */
const SPACING = {
  boulder: 1.55,
  fernShrub: 1.60,
  meadowGrass: 0.78,
  wildflowers: 1.15,
  roadPebbles: 1.25,
  trailBollard: 14.0,
};

/** @type {Record<PropKind, number>} */
const DEFAULT_CELL_LIMITS = {
  boulder: 26,
  fernShrub: 32,
  meadowGrass: 140,
  wildflowers: 60,
  roadPebbles: 42,
  trailBollard: 10,
};

/** @type {Record<PropKind, number>} */
const UCL_CELL_LIMITS = {
  boulder: 14,
  fernShrub: 18,
  meadowGrass: 68,
  wildflowers: 30,
  roadPebbles: 20,
  trailBollard: 6,
};

/**
 * Compute outward triangle normal for crisp LMD faceted geometry.
 * @param {number[]} a
 * @param {number[]} b
 * @param {number[]} c
 */
function faceNormal(a, b, c) {
  return normalize(cross(subtract(b, a), subtract(c, a)));
}

/**
 * Emit a half-buried chiseled boulder with darkened grounded base facets.
 */
function createBoulderPrototype() {
  const shape = new Shape();
  const emitLobe = (/** @type {number} */ ox, /** @type {number} */ oz, /** @type {number} */ rx, /** @type {number} */ ry, /** @type {number} */ rz, /** @type {number} */ twist) => {
    const sides = 6;
    const baseRing = [];
    const midRing = [];
    for (let i = 0; i < sides; i++) {
      const a = (i / sides) * TAU + twist;
      const wob = 0.85 + 0.22 * Math.sin(i * 2.3 + twist * 3.0);
      baseRing.push([ox + Math.cos(a) * rx * wob, -0.22 * ry, oz + Math.sin(a) * rz * wob]);
      const a2 = a + 0.24;
      const wob2 = 0.70 + 0.18 * Math.cos(i * 1.9 - twist);
      midRing.push([ox + Math.cos(a2) * rx * wob2, ry * (0.46 + 0.14 * (i % 2)), oz + Math.sin(a2) * rz * wob2]);
    }
    const peak = [ox + rx * 0.06, ry * 0.76, oz - rz * 0.06];
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      const cSide = i % 2 === 0 ? '#4d4942' : '#45413a';
      const cTop = i % 2 === 0 ? '#7e786d' : '#736d62';
      shape.triangle(baseRing[i], baseRing[j], midRing[j], cSide, faceNormal(baseRing[i], baseRing[j], midRing[j]));
      shape.triangle(baseRing[i], midRing[j], midRing[i], '#393630', faceNormal(baseRing[i], midRing[j], midRing[i]));
      shape.triangle(midRing[i], midRing[j], peak, cTop, faceNormal(midRing[i], midRing[j], peak));
    }
  };
  emitLobe(0, 0, 0.45, 0.29, 0.39, 0.18);
  emitLobe(0.24, 0.09, 0.25, 0.18, 0.23, 1.42);
  return shape;
}

/**
 * Emit a layered LMD hillside bush / low fern cluster in warm sunlit olive hues.
 */
function createFernShrubPrototype() {
  const shape = new Shape();
  const emitLobe = (/** @type {number} */ ox, /** @type {number} */ oy, /** @type {number} */ oz,
    /** @type {number} */ rx, /** @type {number} */ ry, /** @type {number} */ rz, /** @type {number} */ yaw, /** @type {string} */ topCol) => {
    const sides = 5;
    const base = [];
    const ring = [];
    for (let i = 0; i < sides; i++) {
      const a = yaw + (i / sides) * TAU;
      base.push([ox + Math.cos(a) * rx * 0.88, oy - ry * 0.42, oz + Math.sin(a) * rz * 0.88]);
      const a2 = a + 0.28;
      ring.push([ox + Math.cos(a2) * rx * 0.78, oy + ry * 0.22, oz + Math.sin(a2) * rz * 0.78]);
    }
    const peak = [ox, oy + ry * 0.72, oz];
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      shape.triangle(base[i], base[j], ring[j], '#344722', faceNormal(base[i], base[j], ring[j]));
      shape.triangle(base[i], ring[j], ring[i], '#2c3e1c', faceNormal(base[i], ring[j], ring[i]));
      shape.triangle(ring[i], ring[j], peak, topCol, faceNormal(ring[i], ring[j], peak));
    }
  };
  emitLobe(0, 0.14, 0, 0.43, 0.28, 0.39, 0.2, '#597036');
  emitLobe(0.23, 0.10, 0.11, 0.30, 0.21, 0.28, 1.3, '#647c3e');
  emitLobe(-0.21, 0.09, -0.13, 0.27, 0.20, 0.26, 2.4, '#4e6330');
  return shape;
}

/**
 * Emit a 7-blade creased V-fold meadow grass clump readable at chase-cam distance.
 */
function createMeadowGrassPrototype() {
  const shape = new Shape();
  const blades = 7;
  for (let i = 0; i < blades; i++) {
    const a = (i / blades) * TAU + (i % 2) * 0.26;
    const ca = Math.cos(a), sa = Math.sin(a);
    const px = -sa, pz = ca;
    const r0 = 0.03 + (i % 3) * 0.025;
    const reach = 0.22 + (i % 3) * 0.065;
    const h = 0.27 + (i % 3) * 0.065;
    const w = 0.068 + (i % 2) * 0.015;
    const pLeft = [ca * r0 - px * w, -0.04, sa * r0 - pz * w];
    const pRight = [ca * r0 + px * w, -0.04, sa * r0 + pz * w];
    const mid = [ca * (r0 + reach * 0.45), h * 0.46, sa * (r0 + reach * 0.45)];
    const tip = [ca * (r0 + reach), h, sa * (r0 + reach)];
    const nL = normalize([ca * 0.28 - px * 0.35, 0.90, sa * 0.28 - pz * 0.35]);
    const nR = normalize([ca * 0.28 + px * 0.35, 0.90, sa * 0.28 + pz * 0.35]);
    const colA = i % 2 === 0 ? '#657e39' : '#587131';
    const colB = i % 2 === 0 ? '#748e42' : '#657e38';
    shape.triangle(pLeft, mid, tip, colA, nL);
    shape.triangle(mid, pRight, tip, colB, nR);
  }
  return shape;
}

/**
 * Emit a delicate LMD hillside wildflower cluster on slim meadow stems.
 */
function createWildflowersPrototype() {
  const shape = new Shape();
  const flowers = [
    { ox: 0.00, oz: 0.00, h: 0.42, tiltX: 0.04, tiltZ: -0.03, petal: '#efe5ca', scale: 0.088 },
    { ox: 0.14, oz: 0.08, h: 0.36, tiltX: 0.09, tiltZ: 0.05, petal: '#e5c65b', scale: 0.078 },
    { ox: -0.11, oz: 0.11, h: 0.39, tiltX: -0.06, tiltZ: 0.08, petal: '#d9a1b3', scale: 0.076 },
    { ox: -0.06, oz: -0.13, h: 0.34, tiltX: -0.05, tiltZ: -0.07, petal: '#e9dec0', scale: 0.070 },
  ];
  for (let i = 0; i < flowers.length; i++) {
    const f = flowers[i];
    const stemBaseL = [f.ox - 0.022, -0.03, f.oz - 0.015];
    const stemBaseR = [f.ox + 0.022, -0.03, f.oz + 0.015];
    const head = [f.ox + f.tiltX, f.h, f.oz + f.tiltZ];
    shape.triangle(stemBaseL, stemBaseR, head, '#556e32', normalize([0.2, 0.96, 0.2]));

    // Subtle basal leaf near stem foot
    const la = i * 1.65;
    shape.triangle(
      [f.ox, 0.02, f.oz],
      [f.ox + Math.cos(la) * 0.13, 0.14, f.oz + Math.sin(la) * 0.13],
      [f.ox + Math.cos(la + 0.45) * 0.09, 0.09, f.oz + Math.sin(la + 0.45) * 0.09],
      '#647f3a',
      [0, 1, 0],
    );

    // 4-petal low-poly blossom cup facing slightly upward
    const center = [head[0], head[1] - 0.012, head[2]];
    for (let p = 0; p < 4; p++) {
      const a0 = (p / 4) * TAU + i * 0.4;
      const a1 = a0 + 0.68;
      const tipA = a0 + 0.34;
      const p0 = [head[0] + Math.cos(a0) * f.scale * 0.55, head[1] + 0.012, head[2] + Math.sin(a0) * f.scale * 0.55];
      const p1 = [head[0] + Math.cos(a1) * f.scale * 0.55, head[1] + 0.012, head[2] + Math.sin(a1) * f.scale * 0.55];
      const pTip = [head[0] + Math.cos(tipA) * f.scale, head[1] + 0.024, head[2] + Math.sin(tipA) * f.scale];
      shape.triangle(center, p0, pTip, f.petal, [0, 1, 0]);
      shape.triangle(center, pTip, p1, f.petal, [0, 1, 0]);
    }
  }
  return shape;
}

/**
 * Emit low clustered roadside pebbles/gravel chips breaking the asphalt-to-grass edge.
 */
function createRoadPebblesPrototype() {
  const shape = new Shape();
  const stones = [
    { ox: 0.00, oz: 0.00, r: 0.17, h: 0.10, yaw: 0.3, col: '#787166' },
    { ox: 0.21, oz: 0.07, r: 0.12, h: 0.07, yaw: 1.4, col: '#696258' },
    { ox: -0.17, oz: 0.12, r: 0.10, h: 0.06, yaw: 2.5, col: '#847c70' },
  ];
  for (const s of stones) {
    const sides = 4;
    const ring = [];
    for (let i = 0; i < sides; i++) {
      const a = s.yaw + (i / sides) * TAU;
      ring.push([s.ox + Math.cos(a) * s.r, -0.02, s.oz + Math.sin(a) * s.r]);
    }
    const top = [s.ox, s.h, s.oz];
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      shape.triangle(ring[i], ring[j], top, s.col, faceNormal(ring[i], ring[j], top));
    }
  }
  return shape;
}

/**
 * Emit a low chamfered park timber trail bollard with warm cream collar and dark iron cap.
 */
function createTrailBollardPrototype() {
  const shape = new Shape();
  const emitSegment = (/** @type {number} */ y0, /** @type {number} */ y1, /** @type {number} */ w0, /** @type {number} */ w1, /** @type {string} */ col) => {
    const p0 = [[-w0, y0, -w0], [w0, y0, -w0], [w0, y0, w0], [-w0, y0, w0]];
    const p1 = [[-w1, y1, -w1], [w1, y1, -w1], [w1, y1, w1], [-w1, y1, w1]];
    for (let i = 0; i < 4; i++) {
      const j = (i + 1) % 4;
      shape.quad(p0[i], p0[j], p1[j], p1[i], col, faceNormal(p0[i], p0[j], p1[j]));
    }
  };
  emitSegment(-0.06, 0.14, 0.059, 0.056, '#473526');
  emitSegment(0.14, 0.48, 0.056, 0.054, '#6e533c');
  emitSegment(0.48, 0.55, 0.056, 0.056, '#e4cfa0');
  emitSegment(0.55, 0.62, 0.054, 0.052, '#6e533c');
  emitSegment(0.62, 0.68, 0.054, 0.036, '#383e3c');
  shape.quad([-0.036, 0.68, -0.036], [0.036, 0.68, -0.036], [0.036, 0.68, 0.036], [-0.036, 0.68, 0.036], '#383e3c', [0, 1, 0]);
  return shape;
}

/**
 * Generate the deterministic positions once for a seeded scene revision.
 * @param {string} campus
 * @param {TreeSite[]} treeSites
 */
function placeRoadsideProps(campus, treeSites) {
  const rand = randomSource(40417 + campus.length * 131);
  const cellLimits = campus === 'ucl' ? UCL_CELL_LIMITS : DEFAULT_CELL_LIMITS;
  const prototypes = propPrototypes ??= createPropPrototypes();
  const grass = prototypes.find(p=>p.kind==='meadowGrass');

  /** @type {Map<string, Record<PropKind, number[]>>} */
  const cellBuckets = new Map();
  /** @type {Map<string, PropBounds>} */
  const cellBounds = new Map();
  /** @type {Record<PropKind, Set<number>>} */
  const used = {
    boulder: new Set(),
    fernShrub: new Set(),
    meadowGrass: new Set(),
    wildflowers: new Set(),
    roadPebbles: new Set(),
    trailBollard: new Set(),
  };

  const getCellRecord = (/** @type {string} */ key) => {
    let record = cellBuckets.get(key);
    if (!record) {
      record = {
        boulder: [], fernShrub: [], meadowGrass: [], wildflowers: [], roadPebbles: [], trailBollard: [],
      };
      cellBuckets.set(key, record);
    }
    return record;
  };

  const placeProp = (/** @type {PropKind} */ kind, /** @type {number} */ x, /** @type {number} */ z, /** @type {number} */ scale, /** @type {number | null} */ fixedYaw = null) => {
    const cx = Math.floor(x / CELL_SIZE);
    const cz = Math.floor(z / CELL_SIZE);
    const bucketKey = `${cx},${cz}`;
    const cellRecord = getCellRecord(bucketKey);
    if (cellRecord[kind].length / 8 >= cellLimits[kind]) return false;

    const spacing = SPACING[kind];
    const spacingKey = Math.round(x / spacing) * 16384 + Math.round(z / spacing);
    if (used[kind].has(spacingKey)) return false;

    if (surfaceKindAt(x, z, false, campus) !== 'grass') return false;
    if (waterHazardAt(x, z, campus)) return false;

    const y = terrainMeshHeight(x, z, campus) ?? rideElevation(x, z, campus);
    if (!Number.isFinite(y) || y < -0.02 || (campus === 'shunde2' && y <= WATER_Y + 0.14)) return false;
    const solid=buildingAt(x, z, 0.95, y, campus);
    if (solid) {
      // Open railings can specify the reach of their ground-level feet.
      // Use the swept grass radius so an unrelated building setback cannot
      // remove a safe tuft and advance the rest of the seeded sequence.
      if (kind!=='meadowGrass'||!grass||solid.grassFootingRadius===undefined) return false;
      const radius=propExtent(grass.shape).radius*scale+solid.grassFootingRadius;
      if (buildingAt(x,z,radius,y,campus)) return false;
    }
    if (cityWallAt(x, z, y, campus)) return false;

    const h0 = rideElevation(x - 0.5, z, campus), h1 = rideElevation(x + 0.5, z, campus);
    const h2 = rideElevation(x, z - 0.5, campus), h3 = rideElevation(x, z + 0.5, campus);
    if (Math.hypot(h1 - h0, h3 - h2) > 1.35) return false;

    used[kind].add(spacingKey);
    const yaw = fixedYaw !== null ? fixedYaw : rand() * TAU;
    const phase = rand() * TAU;
    const tint = 0.90 + rand() * 0.18;
    const isFoliage = (kind === 'boulder' || kind === 'roadPebbles' || kind === 'trailBollard') ? 0.0 : 1.0;
    const py = y - (kind === 'boulder' ? 0.06 : 0.02);
    cellRecord[kind].push(x, py, z, scale, yaw, phase, tint, isFoliage);

    const boundKey = `${kind}:${bucketKey}`;
    let bounds = cellBounds.get(boundKey);
    const pad = scale * 0.9 + 0.6;
    if (!bounds) {
      bounds = {
        low: [x - pad, py - 0.4, z - pad],
        high: [x + pad, py + scale + 0.6, z + pad],
      };
      cellBounds.set(boundKey, bounds);
    } else {
      bounds.low[0] = Math.min(bounds.low[0], x - pad);
      bounds.low[1] = Math.min(bounds.low[1], py - 0.4);
      bounds.low[2] = Math.min(bounds.low[2], z - pad);
      bounds.high[0] = Math.max(bounds.high[0], x + pad);
      bounds.high[1] = Math.max(bounds.high[1], py + scale + 0.6);
      bounds.high[2] = Math.max(bounds.high[2], z + pad);
    }
    return true;
  };

  /** Emit a substantive multi-piece corner / tree-foot storytelling anchor cluster. */
  const emitStoryCluster = (/** @type {number} */ cx, /** @type {number} */ cz, /** @type {number} */ sizeBias) => {
    const a = rand() * TAU;
    const hasRock = placeProp('boulder', cx, cz, (0.90 + rand() * 0.58) * sizeBias);
    const hasShrub = placeProp('fernShrub', cx + Math.cos(a) * 0.72, cz + Math.sin(a) * 0.72, (0.85 + rand() * 0.52) * sizeBias);
    if (!hasRock && !hasShrub) return;
    if (rand() < 0.72) {
      placeProp('boulder', cx - Math.cos(a + 0.5) * 0.62, cz - Math.sin(a + 0.5) * 0.62, (0.56 + rand() * 0.36) * sizeBias);
    }
    if (hasShrub && rand() < 0.55) {
      const b2 = a + 1.55;
      placeProp('fernShrub', cx + Math.cos(b2) * 0.84, cz + Math.sin(b2) * 0.84, (0.64 + rand() * 0.36) * sizeBias);
    }
    for (let t = 0; t < 2; t++) {
      const ta = a + 0.9 + t * 1.6 + (rand() - 0.5) * 0.45;
      const tr = 0.50 + rand() * 0.48;
      placeProp('meadowGrass', cx + Math.cos(ta) * tr, cz + Math.sin(ta) * tr, (0.90 + rand() * 0.42) * sizeBias);
    }
    if (rand() < 0.72) {
      const fa = a + 2.35;
      const fr = 0.52 + rand() * 0.45;
      placeProp('wildflowers', cx + Math.cos(fa) * fr, cz + Math.sin(fa) * fr, (0.88 + rand() * 0.34) * sizeBias);
    }
  };

  /** Probe outward from inside a road sample to locate the exact non-grass -> grass transition. */
  const findExactGrassBorder = (/** @type {number} */ sx, /** @type {number} */ sz, /** @type {number} */ dx, /** @type {number} */ dz) => {
    let prevD = 0.0;
    let prevIsGrass = surfaceKindAt(sx, sz, false, campus) === 'grass';
    for (let d = 0.4; d <= 4.8; d += 0.4) {
      const isGrass = surfaceKindAt(sx + dx * d, sz + dz * d, false, campus) === 'grass';
      if (!prevIsGrass && isGrass) {
        let lo = prevD, hi = d;
        for (let step = 0; step < 3; step++) {
          const mid = (lo + hi) * 0.5;
          if (surfaceKindAt(sx + dx * mid, sz + dz * mid, false, campus) === 'grass') hi = mid;
          else lo = mid;
        }
        return { x: sx + dx * hi, z: sz + dz * hi, d: hi };
      }
      prevD = d;
      prevIsGrass = isGrass;
    }
    return null;
  };

  const provider = getCampusProvider(campus);
  const paths = provider?.getReplayPaths?.() ?? [];
  for (const path of paths) {
    if (!path.length || !path.width) continue;
    let lastCluster = -Infinity;
    for (let d = 8; d + 7 < path.length; d += 8) {
      const { p, f, side } = courseFrame(path, d);
      const before = along(path, d - 7), after = along(path, d + 7);
      const ax = p[0] - before[0], az = p[2] - before[2];
      const bx = after[0] - p[0], bz = after[2] - p[2];
      const bend = Math.atan2(ax * bz - az * bx, ax * bx + az * bz);
      const cluster = Math.abs(bend) > .19 && d - lastCluster > 27;
      if (!cluster && rand() > .09) continue;
      const sign = cluster ? -Math.sign(bend) : rand() < .5 ? 1 : -1;
      const dx = side[0] * sign, dz = side[2] * sign;
      const edge = Math.max(.1, (provider?.roadsideHalfWidth?.(path, d) ?? path.width) - .9);
      const border = findExactGrassBorder(p[0] + dx * edge, p[2] + dz * edge, dx, dz);
      if (!border) continue;
      if (cluster) {
        lastCluster = d;
        emitStoryCluster(border.x + dx * 1.7, border.z + dz * 1.7, 1);
        if (rand() < .16) placeProp('trailBollard', border.x + dx * .70, border.z + dz * .70, .98, Math.atan2(f[2], f[0]));
      } else {
        placeProp('meadowGrass', border.x + dx * .55, border.z + dz * .55, .94);
      }
    }
  }

  // 2. Anchor tree trunks naturally into terrain instead of floating open-turf dots
  for (let i = 0; i < treeSites.length; i++) {
    const site = treeSites[i];
    const a = rand() * TAU;
    placeProp('meadowGrass', site.x + Math.cos(a) * 0.48, site.z + Math.sin(a) * 0.48, 0.92 + rand() * 0.36);
    placeProp('meadowGrass', site.x - Math.cos(a + 0.9) * 0.56, site.z - Math.sin(a + 0.9) * 0.56, 0.88 + rand() * 0.34);
    if (rand() < 0.12) {
      const r = 0.68 + rand() * 0.45;
      emitStoryCluster(site.x + Math.cos(a + 1.6) * r, site.z + Math.sin(a + 1.6) * r, 0.92);
    }
  }

  const entries = [];
  for (const [bucketKey, record] of cellBuckets.entries()) {
    for (const proto of prototypes) {
      const raw = record[proto.kind];
      if (!raw.length) continue;
      const bounds = cellBounds.get(`${proto.kind}:${bucketKey}`);
      if (!bounds) continue;
      entries.push({ ...proto, instances: new Float32Array(raw), bounds });
    }
  }
  return [...entries,...streetEntries()];
}

function createPropPrototypes() {
  return [
    { kind: /** @type {const} */ ('boulder'), shape: createBoulderPrototype(), castsShadow: true, isFoliage: false },
    { kind: /** @type {const} */ ('fernShrub'), shape: createFernShrubPrototype(), castsShadow: true, isFoliage: true },
    { kind: /** @type {const} */ ('meadowGrass'), shape: createMeadowGrassPrototype(), castsShadow: false, isFoliage: true },
    { kind: /** @type {const} */ ('wildflowers'), shape: createWildflowersPrototype(), castsShadow: false, isFoliage: true },
    { kind: /** @type {const} */ ('roadPebbles'), shape: createRoadPebblesPrototype(), castsShadow: false, isFoliage: false },
    { kind: /** @type {const} */ ('trailBollard'), shape: createTrailBollardPrototype(), castsShadow: true, isFoliage: false },
  ];
}
/** @type {ReturnType<typeof createPropPrototypes> | undefined} */
let propPrototypes;
/** @type {WeakMap<object, ReturnType<typeof placeRoadsideProps>>} */
const placements = new WeakMap();
/** @type {WeakMap<Shape, ReturnType<typeof propExtent>>} */
const extents = new WeakMap();

/** The shader rotates around Y and sways foliage.
 * Include the pivot and the entire sweep, even for asymmetric prototypes.
 * @param {Shape} shape */
function propExtent({vertices}) {
  let radius = 0, bottom = 0, top = 0;
  for (let i = 0; i < vertices.length; i += 11) {
    radius = Math.max(radius, Math.hypot(vertices[i], vertices[i+2]));
    bottom = Math.min(bottom, vertices[i+1]);
    top = Math.max(top, vertices[i+1]);
  }
  // Maximum gust is 1.4 times the (0.030, 0.018) horizontal offset.
  return { radius: radius + .05, bottom, top };
}

/** @param {number[][]} planes @param {Float32Array} data @param {number} at
 * @param {PropBatch['extent']} extent */
function intersects(planes,data,at,extent) {
  const x=data[at], y=data[at+1], z=data[at+2], scale=data[at+3];
  const bottom=y+extent.bottom*scale-.001, top=y+extent.top*scale+.001, r=extent.radius*scale+.001;
  for (let i = 0; i < planes.length; i++) {
    const p = planes[i], a = p[0], b = p[1], c = p[2];
    if (a*x + c*z + b*(b > 0 ? top : bottom) + p[3] + (Math.abs(a)+Math.abs(c))*r < -.001) return false;
  }
  return true;
}

/** Fixed placement order, one shared prefix for both passes. A prop behind
 * the camera may still cast a shadow into the view. Never use density to
 * replace a culled instance with one outside the original prefix.
 * @param {(mesh:any, values:Float32Array, count:number)=>void} upload */
export function createPropSelector(upload) {
  let staging = new Float32Array(0);
  /** @param {PropBatch} batch @param {number} density @param {number[][]} planes
   * @param {number[][] | null} shadow @param {number[]} eye @param {number} fadeEnd
   * @param {ReturnType<typeof import('./wall-visibility.js').createWallVisibility>['hidden']} [hidden] */
  return function select(batch, density, planes, shadow, eye, fadeEnd, hidden) {
    const {instances, extent, castsShadow, count} = batch;
    const limit = Math.ceil(count*density);
    let selected = batch.selected;
    let kept = 0, changed = false;
    for (let i = 0; i < limit; i++) {
      const p = i*8;
      const dx=eye[0]-instances[p], dz=eye[2]-instances[p+2];
      const cutoff=fadeEnd+(extent.radius*instances[p+3]+.001);
      if ((dx*dx + dz*dz > cutoff*cutoff || !intersects(planes,instances,p,extent) || hidden?.(instances,p,extent)) &&
          !(castsShadow && shadow && intersects(shadow,instances,p,extent))) continue;
      if ((selected ? selected[kept] : kept) !== i) {
        if (!selected) {
          selected = batch.selected = new Uint32Array(count);
          for (let j = 0; j < count; j++) selected[j] = j;
        }
        selected[kept] = i;
        changed = true;
      }
      kept++;
    }
    if (changed && selected && upload) {
      if (staging.length < instances.length) staging = new Float32Array(instances.length);
      for (let i = 0; i < kept; i++) {
        const source = selected[i]*8;
        for (let j = 0; j < 8; j++) staging[i*8+j] = instances[source+j];
      }
      upload(batch.mesh, staging, kept);
    }
    batch.visible = kept;
    return kept;
  };
}

/** Upload an independently disposable set of meshes for this renderer.
 * @param {any} gpu
 * @param {string} campus
 * @param {TreeSite[]} [treeSites]
 * @param {object | null} [layoutKey] Identity of the registered, seeded layout.
 * Omit for mutable placements or an alternative scene build.
 */
export function buildRoadsideProps(gpu, campus, treeSites = [], layoutKey = null) {
  let entries = layoutKey && placements.get(layoutKey);
  if (!entries) {
    entries = placeRoadsideProps(campus, treeSites);
    if (layoutKey) placements.set(layoutKey, entries);
  }
  const resources = gpu.instanceMeshes(entries);
  /** @type {PropBatch[]} */
  const batches = entries.map(({ kind, castsShadow, isFoliage, instances, bounds, shape }, i) => {
    let extent = extents.get(shape);
    if (!extent) extents.set(shape, extent = propExtent(shape));
    // Derive the outer test from the same swept volumes as the instance test.
    // An elevated curb or a scaled tree can extend beyond the authored cell.
    const {low,high} = bounds;
    for (let p=0;p<instances.length;p+=8) {
      const x=instances[p],y=instances[p+1],z=instances[p+2],s=instances[p+3],r=extent.radius*s+.001;
      low[0]=Math.min(low[0],x-r); high[0]=Math.max(high[0],x+r);
      low[1]=Math.min(low[1],y+extent.bottom*s-.001); high[1]=Math.max(high[1],y+extent.top*s+.001);
      low[2]=Math.min(low[2],z-r); high[2]=Math.max(high[2],z+r);
    }
    return { kind, castsShadow, isFoliage, count: instances.length / 8, bounds, mesh: resources.meshes[i],
      instances, extent, visible: instances.length / 8 };
  });
  // The stream uses one immutable VAO. Group identical opaque prototypes
  // once, retaining the original placement order within each prototype.
  if (resources.vao) batches.sort((a,b)=>a.mesh.offset-b.mesh.offset);
  return {
    batches, vao:resources.vao, select: createPropSelector(resources.updateInstances),
    dispose() {
      resources.dispose();
      batches.length = 0;
    },
  };
}
