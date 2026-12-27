// shunde2 · 栖霭湖山道
import { ROAD_Y, TAU, WATER_Y, clamp, lerpPoint, mix, normalize, random, randomSource, range, rgb, tint } from '../../core/math.js';
import { SceneShape, Shape } from '../../core/shape.js';
import { resetChart } from '../../core/canvas-size.js';
import { borrowChannels, createChannelStream, packChannels } from '../../core/mesh-channels.js';
import { isSurfaceWorker, requestSurfaceMeshes } from './shunde2/surface-worker.js';
import { emitShallows, shoreline } from './shunde2/shore.js';
import { gateMeadow } from './shunde2-meadow.js';
import { worldState } from '../../core/state.js';
import { shunde2English, shunde2Names as names } from '../../data/shunde2-places.js';
import { shunde2Road, shunde2SeedRoutes } from '../../data/shunde2-road.js';
import {
  emitAzaleaBed, emitCanalBridge, emitDeciduous, emitLakeGarden, emitLeapingCarp, emitMergeHatching,
  emitMountainTree, emitPagoda, emitPagodaBase,
  emitParkBackdropBuilding, emitParkBackdropHill, emitParkBackdropHouse, emitParkBench, emitParkDirectionSign, emitParkGate, emitRailFence,
  emitSedgeBank, emitTrailPost, emitWoodlandFloor, pagodaPalettes,
} from '../assets/index.js';
import { OBSTACLE_MARGIN } from '../collision-index.js';
import {
  ROAD_CELL, addLampSite, along, campusFixtures, campusFootprint, closeToBlock, courseFrame, emitTerrain, foliage, indexFootprint, indexStreets, masonry,
  namedSign, placeTravelSign, plate, pointDistance, putObstacle, road, scenery, streetCell, treeSites, travelTable, water,
} from '../geometry.js';
import { createShunde2Courses } from './shunde2/courses.js';
import { shunde2Backdrop, shunde2Detail, shunde2LakeSculpture, shunde2Neighborhoods } from './shunde2/details.js';
import { buildRoadCoverage, dryVergeEdges, emitRoadVerge, materialLookup } from './shunde2/road-mesh.js';
import { groundCover } from '../../data/map-assets.js';
import { registerCampus } from '../registry.js';
import { cacheLastElevation } from '../query.js';
import { buildShunde2Network } from './shunde2/workshop.js';
import {
  park2Bounds, park2Bridge, park2BridgePath, park2BridgeRoad, park2CanalPoly, park2FootPath, park2FootStart, park2Gate,
  park2LakeCenter, park2LakePoly, park2LocalRoads, park2Path, park2ReferenceDistance, park2ReferenceLength, park2RingPoly, park2RoadAnchor,
  park2RoadDistance, park2WestWalk,
  park2RoutePts, park2Taiping, park2Qingyun, shunde2CampusInfo as shunde2Info,
} from './shunde2/layout.js';

const spawnAt = (x, z) => {
  let best = null, bd = Infinity;
  for (const row of park2Path.rows) {
    const d = (row.p[0] - x) ** 2 + (row.p[2] - z) ** 2;
    if (d < bd) { bd = d; best = row; }
  }
  const f = courseFrame(park2Path, best.distance);
  return { position: [f.p[0], park2Height(f.p[0], f.p[2]) + ROAD_Y, f.p[2]], heading: Math.atan2(f.f[2], f.f[0]) };
};
export const shunde2CampusInfo = { ...shunde2Info };
export {
  park2Path, park2FootPath, park2RoutePts, park2Bounds, park2Qingyun,
  park2LakePoly, park2CanalPoly, park2Gate, park2Taiping, park2Bridge, park2BridgePath,
};

const park2Segments = indexStreets([park2Path]);
const park2BridgeSegments = indexStreets([park2BridgePath]);
const park2WestWalkSegments = indexStreets([park2WestWalk]);
const localRoadRefs = park2LocalRoads.map(({ name, path }) => ({ name, path, segments: indexStreets([path]) }));
const gardenStreet = park2LocalRoads.find(({ name }) => name === names.gardenStreet).path;
const mergePath = park2LocalRoads.find(({ name }) => name === names.bridgeTurn).path;
const park2RidingPaths = [park2Path, park2BridgePath, park2WestWalk, ...park2LocalRoads.map(({ path }) => path)];

export function pointInPoly2D(x, z, poly) {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if ((zi > z) !== (zj > z) && x < (xj - xi) * (z - zi) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}

// 2D 耳切三角剖分：把简单多边形拆成互不重叠的三角形（面积守恒，水面与校验共用）。
export function triangulatePoly2D(poly) {
  const n = poly.length;
  if (n < 3) return [];
  let area = 0;
  for (let i = 0; i < n; i++) {
    const a = poly[i], b = poly[(i + 1) % n];
    area += a[0] * b[1] - b[0] * a[1];
  }
  const idx = Array.from({ length: n }, (_, i) => i);
  if (area < 0) idx.reverse();
  const cross2 = (a, b, c) => (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
  const inTri = (p, a, b, c) =>
    cross2(a, b, p) >= -1e-9 && cross2(b, c, p) >= -1e-9 && cross2(c, a, p) >= -1e-9;
  const tris = [];
  let guard = n * n;
  while (idx.length > 3 && guard-- > 0) {
    let clipped = false;
    for (let i = 0; i < idx.length; i++) {
      const a = poly[idx[(i - 1 + idx.length) % idx.length]];
      const b = poly[idx[i]];
      const c = poly[idx[(i + 1) % idx.length]];
      if (cross2(a, b, c) <= 1e-6) continue;
      let hasInside = false;
      for (let j = 0; j < idx.length; j++) {
        if (j === i || j === (i - 1 + idx.length) % idx.length || j === (i + 1) % idx.length) continue;
        if (inTri(poly[idx[j]], a, b, c)) { hasInside = true; break; }
      }
      if (hasInside) continue;
      tris.push([a, b, c]);
      idx.splice(i, 1);
      clipped = true;
      break;
    }
    if (!clipped) break;
  }
  if (idx.length === 3) tris.push([poly[idx[0]], poly[idx[1]], poly[idx[2]]]);
  return tris;
}

// ---- 地形 ----
// 环线等高线距离：<0 在环内（往山顶升高），>0 在环外（往山脚降低）。
export function park2RingDist(x, z) {
  let inside = false, best = 1e9;
  const R = park2RingPoly;
  for (let i = 0; i < R.length; i++) {
    const a = R[i], c = R[(i + 1) % R.length];
    if ((a[1] > z) !== (c[1] > z) && x < (c[0] - a[0]) * (z - a[1]) / (c[1] - a[1]) + a[0]) inside = !inside;
    const dx = c[0] - a[0], dz = c[1] - a[1], l2 = dx * dx + dz * dz;
    let t = l2 > 0 ? ((x - a[0]) * dx + (z - a[1]) * dz) / l2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const d = Math.hypot(x - (a[0] + dx * t), z - (a[1] + dz * t));
    if (d < best) best = d;
  }
  return inside ? -best : best;
}

// 山体由叠岫岭外坡与绀汀塔低丘组成。
function taipingHill(x, z) {
  const r = Math.hypot(x - park2Taiping[0], z - park2Taiping[1]);
  if (r <= 20) return 46;
  if (r <= 150) {
    const u = (r - 20) / 130;
    return 46 - 14 * u * u * (3 - 2 * u);
  }
  const k = clamp(1 - (r - 150) / 210, 0, 1);
  return 32 * k * k * (3 - 2 * k);
}

function qingyunHill(x, z) {
  const qr = Math.hypot(x - park2Qingyun[0], z - park2Qingyun[1]);
  if (qr >= 40) return 0;
  const t = 1 - qr / 40;
  return 13 * t * t * (3 - 2 * t);
}

export function park2Mountain(x, z) {
  return Math.max(taipingHill(x, z), qingyunHill(x, z));
}

const park2LakeBBox = (() => {
  let minX = 1e9, maxX = -1e9, minZ = 1e9, maxZ = -1e9;
  for (const [x, z] of park2LakePoly) {
    minX = Math.min(minX, x); maxX = Math.max(maxX, x);
    minZ = Math.min(minZ, z); maxZ = Math.max(maxZ, z);
  }
  return { minX, maxX, minZ, maxZ };
})();

// 湖面 + 东北运河合并包围盒：反射/泛光按全部水体覆盖。
const park2WaterBBox = (() => {
  let minX = 1e9, maxX = -1e9, minZ = 1e9, maxZ = -1e9;
  for (const [x, z] of [...park2LakePoly, ...park2CanalPoly]) {
    minX = Math.min(minX, x); maxX = Math.max(maxX, x);
    minZ = Math.min(minZ, z); maxZ = Math.max(maxZ, z);
  }
  return { minX, maxX, minZ, maxZ };
})();
const park2Shoreline = shoreline(park2LakePoly, park2CanalPoly);

export function park2LakeDist(x, z) {
  const b = park2LakeBBox;
  const dx = Math.max(b.minX - x, 0, x - b.maxX);
  const dz = Math.max(b.minZ - z, 0, z - b.maxZ);
  const boxDistance = Math.hypot(dx, dz);
  const { exactTo, boxFrom, limit } = shunde2Road.shoreDistance;
  if (boxDistance >= boxFrom) return Math.min(boxDistance, limit);
  let inside = false, minSquared = Infinity, nearestX = 0, nearestZ = 0;
  const L = park2LakePoly;
  for (let i = 0; i < L.length; i++) {
    const a = L[i], c = L[(i + 1) % L.length];
    if ((a[1] > z) !== (c[1] > z) && x < (c[0] - a[0]) * (z - a[1]) / (c[1] - a[1]) + a[0]) inside = !inside;
    const dx = c[0] - a[0], dz = c[1] - a[1], l2 = dx * dx + dz * dz;
    let t = l2 > 0 ? ((x - a[0]) * dx + (z - a[1]) * dz) / l2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const px = x - (a[0] + dx * t), pz = z - (a[1] + dz * t);
    const squared = px * px + pz * pz;
    if (squared < minSquared) {
      minSquared = squared;
      nearestX = px; nearestZ = pz;
    }
  }
  const best = Math.hypot(nearestX, nearestZ);
  if (inside) return -best;
  // Fade to the cheaper far-field distance so the height stays continuous across the foothills.
  const fade = smoothWidth(clamp((boxDistance - exactTo) / (boxFrom - exactTo), 0, 1));
  return Math.min(limit, mix(best, boxDistance, fade));
}

export function park2BridgeArch(x, z) {
  if (Math.abs(x - park2Bridge[0]) > 8) return 0;
  const t = clamp((122 - z) / 68, 0, 1);
  return 3 * Math.sin(Math.PI * t);
}

export const park2FootRoadDist = (x, z) => park2FootSide(x, z).gap;

// ===== 高度系统：平滑山体 + 每条路的走廊（最近一条生效） =====
function nearestOnPath(path, segs, x, z) {
  const gx = Math.floor(x / ROAD_CELL), gz = Math.floor(z / ROAD_CELL);
  let best = null, bestT = 0, bd = Infinity;
  for (let dz = -1; dz <= 1; dz++) for (let dx = -1; dx <= 1; dx++) {
    const found = segs.get((gx + dx) * 4096 + (gz + dz));
    if (!found) continue;
    for (const seg of found) {
      const sx = x - seg.x, sz = z - seg.z;
      const t = clamp((sx * seg.dx + sz * seg.dz) * seg.ratio, 0, 1);
      const d2 = (sx - seg.dx * t) ** 2 + (sz - seg.dz * t) ** 2;
      if (d2 < bd) { bd = d2; best = seg; bestT = t; }
    }
  }
  if (!best) return null;
  const rows = path.rows;
  const d0 = rows[best.row - 1].distance, d1 = rows[best.row].distance;
  return { gap: Math.sqrt(bd), distance: d0 + (d1 - d0) * bestT };
}

// 阶段开关：先把路搭准，山体后做。true = 暂时关掉山。
export const park2MountainOff = false;
export function park2Pure(x, z) {
  const d = park2LakeDist(x, z);
  if (park2MountainOff) return park2BridgeArch(x, z);
  const kt = d <= 0 ? 0 : Math.min(1, d / 95);
  const tHill = taipingHill(x, z) * kt * kt * (3 - 2 * kt);
  const kq = d <= 0 ? 0 : Math.min(1, d / 24);
  const qHill = qingyunHill(x, z) * kq * kq * (3 - 2 * kq);
  return Math.max(tHill, qHill) + park2BridgeArch(x, z);
}

// 纵断面按设计写死（不让地形反推）：平段 0.9 → M 起爬升 → 环线 32（含并行路段对齐）→ 塔 46 → 下山
const park2RouteProfile = (() => {
  const n = Math.ceil(park2ReferenceLength) + 1;
  const t = new Float64Array(n);
  const keys = [[0, 0.9], [1694, 0.9], [2130, 32], [3105, 32], [3332, 46], [3470, 32], [n - 1, 32]];
  for (let i = 0; i < n; i++) {
    let j = 1;
    while (j < keys.length - 1 && i > keys[j][0]) j++;
    const [d0, h0] = keys[j - 1], [d1, h1] = keys[j];
    const u = d1 > d0 ? clamp((i - d0) / (d1 - d0), 0, 1) : 0;
    const sm = u * u * (3 - 2 * u);
    t[i] = h0 + (h1 - h0) * sm;
  }
  return t;
})();
function profileAt(table, distance, length) {
  const clamped = clamp(distance, 0, length);
  const i = Math.min(Math.floor(clamped), table.length - 2);
  const t = clamped - i;
  return table[i] + (table[i + 1] - table[i]) * t;
}
export const park2RouteHeightAt = (d) => profileAt(park2RouteProfile, park2ReferenceDistance(d), park2ReferenceLength);
export const park2FootHeightAt = (d) => park2RouteHeightAt(park2FootStart + d);

const bridgeSouthJoinD = pointDistance(park2Path, park2BridgeRoad.at(-1));
const bridgeSouthH = park2RouteHeightAt(bridgeSouthJoinD);
const park2BridgeProfile = (() => {
  const n = Math.ceil(park2BridgePath.length) + 1;
  const t = new Float64Array(n);
  const southZ = park2BridgeRoad.at(-1)[1];
  for (let i = 0; i < n; i++) {
    const p = along(park2BridgePath, Math.min(i, park2BridgePath.length));
    if (p[2] <= 122) {
      t[i] = 0.9 + park2BridgeArch(p[0], p[2]);
    } else {
      const u = clamp((p[2] - 122) / Math.max(1, southZ - 122), 0, 1);
      t[i] = 0.9 + (bridgeSouthH - 0.9) * (u * u * (3 - 2 * u));
    }
  }
  return t;
})();
export const park2BridgeHeightAt = (d) => profileAt(park2BridgeProfile, d, park2BridgePath.length);

function park2NorthLandingHeight(x, z, ground) {
  const { minZ, maxZ, innerMinZ, innerMaxZ, core, fullBlend, flatAt, bankFade } = shunde2Road.northLanding;
  const bankOffset = Math.abs(x - park2Bridge[0]);
  if (z <= minZ || z >= maxZ || bankOffset >= flatAt + bankFade) return ground;
  const near = park2BridgeNear(x, z);
  if (!near || near.gap <= core) return ground;
  // Keep the bridge crown for the fixed courses, and grade its flank down to the lake road.
  const window = smoothWidth(clamp(Math.min((z - minZ) / (innerMinZ - minZ),
    (maxZ - z) / (maxZ - innerMaxZ)), 0, 1));
  const profile = smoothWidth(clamp((near.gap - core) / (flatAt - core), 0, 1));
  const bank = 1 - smoothWidth(clamp((bankOffset - flatAt) / bankFade, 0, 1));
  const blend = smoothWidth(clamp((near.gap - core) / (fullBlend - core), 0, 1)) * window * bank;
  const landing = mix(park2BridgeHeightAt(near.distance), park2RouteHeightAt(0), profile);
  return mix(ground, landing, blend);
}

function southLandingBlend(x,z) {
  const {x:cx,z:cz,coreRadius,fadeRadius}=shunde2Road.southLanding;
  if (Math.abs(x-cx)>=fadeRadius||Math.abs(z-cz)>=fadeRadius) return 0;
  const distance=Math.hypot(x-cx,z-cz);
  return smoothWidth(clamp((fadeRadius-distance)/(fadeRadius-coreRadius),0,1));
}

function park2SouthLandingHeight(x,z,ground,blend) {
  if (blend===0) return ground;
  const lawn = shunde2Road.southLanding;
  const main = park2RoadNear(x, z), bridge = park2BridgeNear(x, z);
  const gap = Math.min(main?.gap ?? Infinity, bridge?.gap ?? Infinity);
  let margin = smoothWidth(clamp((gap - lawn.roadCore) / (lawn.roadFade - lawn.roadCore), 0, 1));
  const verge = lawn.westVerge;
  if (main && x < verge.maxX && z > verge.minZ && z < verge.maxZ) {
    // Carry the western road crown to its edge before grading the grass toward the junction.
    const edge = main.gap - park2WidthAt(main.distance) * .5;
    const vergeWindow = smoothWidth(clamp((verge.maxX - x) / (verge.maxX - verge.fullX), 0, 1)) *
      smoothWidth(clamp(Math.min((z - verge.minZ) / (verge.fullMinZ - verge.minZ),
        (verge.maxZ - z) / (verge.maxZ - verge.fullMaxZ)), 0, 1));
    margin = mix(margin, smoothWidth(clamp(edge / verge.width, 0, 1)), vergeWindow);
  }
  const height = lawn.height + (x - lawn.x) * lawn.gradeX + (z - lawn.z) * lawn.gradeZ;
  return mix(ground, height, blend * margin);
}

const switchbackLegs = (() => {
  const { from, apex, to } = shunde2Road.switchback;
  const stations = [from, apex, to].map(park2RoadDistance);
  return stations.slice(1).map((end, i) => {
    const start = stations[i];
    const points = park2Path.rows.filter(row => row.distance > start && row.distance < end).map(row => row.p);
    const path = travelTable([along(park2Path, start), ...points, along(park2Path, end)], park2Path.width);
    return { start, path, segments: indexStreets([path]) };
  });
})();

// Blending requires proximity to both legs. Outside the padded first leg
// the full query can only return the original ground height.
const switchbackBounds = (() => {
  let left=Infinity, top=Infinity, right=-Infinity, bottom=-Infinity;
  const pad=shunde2Road.switchback.blendOuter + .001;
  for (const {p} of switchbackLegs[0].path.rows) {
    left=Math.min(left,p[0]-pad); right=Math.max(right,p[0]+pad);
    top=Math.min(top,p[2]-pad); bottom=Math.max(bottom,p[2]+pad);
  }
  return {left,right,top,bottom};
})();

function park2SwitchbackHeight(x, z, ground) {
  const {left,right,top,bottom}=switchbackBounds;
  if (x<left || x>right || z<top || z>bottom) return ground;
  const { core, maxCoreFraction, blendInner, blendOuter } = shunde2Road.switchback;
  const [approach, exit] = switchbackLegs;
  const low = nearestOnPath(approach.path, approach.segments, x, z);
  const high = nearestOnPath(exit.path, exit.segments, x, z);
  if (!low || !high) return ground;
  const far = Math.max(low.gap, high.gap);
  if (far === 0 || far >= blendOuter) return ground;
  // Keep the surveyed centerlines, and blend the two elevations across the inside of the bend.
  const inBend = smoothWidth(clamp((blendOuter - far) / (blendOuter - blendInner), 0, 1));
  const gap = low.gap + high.gap;
  const coreWidth = Math.min(core, gap * maxCoreFraction);
  const across = smoothWidth(clamp((low.gap - coreWidth) / (gap - 2 * coreWidth), 0, 1));
  const lower = park2RouteHeightAt(approach.start + low.distance);
  const upper = park2RouteHeightAt(exit.start + high.distance);
  return mix(ground, mix(lower, upper, across), inBend);
}

// Bound the interpolated half-widths by rounding up to the next whole meter.
const mainCorridorHalfWidthCeiling = 1 + Math.floor(Math.max(...shunde2Detail.widthTransitions
  .flatMap(({ before, after }) => [before, after])) * 0.5);
const bridgeCorridorHalfWidthCeiling = 1 + Math.floor(Math.max(gardenStreet.width, park2BridgePath.width,
  park2BridgePath.width + shunde2Detail.bridgeApron.extraHalfWidth));

function roadCorridor(path, heightAt, widthAt, widthCeiling, shoulder, blend) {
  const maxGap = widthCeiling + shoulder + blend;
  return { path, heightAt, widthAt, shoulder, blend, maxGap, segments: indexStreets([path], maxGap) };
}
const mainCorridor = roadCorridor(park2Path, park2RouteHeightAt, d => park2WidthAt(d) * .5,
  mainCorridorHalfWidthCeiling, 3, shunde2Road.mainRoadBlend);
const bridgeCorridor = roadCorridor(park2BridgePath, park2BridgeHeightAt, park2BridgeHalfWidthAt,
  bridgeCorridorHalfWidthCeiling, 2, 18);

// A point within one road core takes that profile verbatim, however many
// distant slopes contribute outside the core. Certify this per cell: all
// possible core segments belong to one chainage cluster, and no bridge
// segment can be inside. A wider bend can contain a more distant segment
// without containing the nearest one, so a failed width test falls through.
const isolatedCore = (() => {
  const cells = indexStreets([park2Path], mainCorridorHalfWidthCeiling + mainCorridor.shoulder);
  const bridge = indexStreets([park2BridgePath], bridgeCorridorHalfWidthCeiling + bridgeCorridor.shoulder);
  const rows = park2Path.rows;
  for (const [key, entries] of cells) {
    const span = rows[entries.at(-1).row].distance - rows[entries[0].row-1].distance;
    if (bridge.has(key) || span >= shunde2Road.branchSpacing) cells.delete(key);
  }
  return cells;
})();

function coreHeight(x, z) {
  const candidates = isolatedCore.get(streetCell(x,z));
  if (!candidates) return null;
  let bestSq=Infinity, bestX=0, bestZ=0, bestRow=0, bestT=0;
  for (let i=0;i<candidates.length;i++) {
    const seg = candidates[i];
    const sx = x - seg.x, sz = z - seg.z;
    const t = clamp((sx*seg.dx + sz*seg.dz)*seg.ratio, 0, 1);
    const dx = sx - seg.dx*t, dz = sz - seg.dz*t;
    const sq=dx*dx+dz*dz;
    // Keep the exact original hypot comparison around ties (particularly
    // shared segment endpoints). Row order still wins an exact tie.
    if (bestRow) {
      const tolerance=32*Number.EPSILON*Math.max(1,bestSq);
      if (sq>bestSq+tolerance) continue;
      if (sq>=bestSq-tolerance && Math.hypot(dx,dz)>=Math.hypot(bestX,bestZ)) continue;
    }
    bestSq=sq; bestX=dx; bestZ=dz; bestRow=seg.row; bestT=t;
  }
  if (!bestRow) return null;
  const rows=park2Path.rows, gap=Math.hypot(bestX,bestZ);
  const distance=mix(rows[bestRow-1].distance,rows[bestRow].distance,bestT);
  return gap <= mainCorridor.widthAt(distance) + mainCorridor.shoulder ? park2RouteHeightAt(distance) : null;
}

// Reuse candidate storage across synchronous height queries. The callbacks read fixed road profiles.
const corridorCandidates = { gaps: [], distances: [], branches: [], count:0 };

function addCorridorBranches(corridor, x, z) {
  const { path, heightAt, widthAt, shoulder, blend, maxGap, segments } = corridor;
  const found = segments.get(streetCell(x, z));
  if (!found) return;
  const { gaps, distances, branches } = corridorCandidates;
  const rows = path.rows;
  let hits = 0;
  for (let i=0;i<found.length;i++) {
    const seg=found[i];
    const sx = x - seg.x, sz = z - seg.z;
    const t = clamp((sx * seg.dx + sz * seg.dz) * seg.ratio, 0, 1);
    const deltaX = sx - seg.dx * t, deltaZ = sz - seg.dz * t;
    if (Math.abs(deltaX) >= maxGap || Math.abs(deltaZ) >= maxGap) continue;
    const gap = Math.hypot(deltaX, deltaZ);
    if (gap >= maxGap) continue;
    const d0 = rows[seg.row - 1].distance, d1 = rows[seg.row].distance;
    const distance = d0 + (d1 - d0) * t;
    gaps[hits] = gap;
    distances[hits++] = distance;
  }
  // Match the previous gap-first sort and chainage tie break without allocating a record per hit.
  while (hits) {
    let closest = -1, gap = Infinity, distance = Infinity;
    for (let i = 0; i < hits; i++) {
      if (gaps[i] < gap || (closest >= 0 && gaps[i] === gap && distances[i] < distance)) {
        closest = i;
        gap = gaps[i];
        distance = distances[i];
      }
    }
    if (closest < 0) break;
    // Width depends on surveyed chainage. Evaluate it only for winners.
    // An ineligible winner cannot suppress its neighbours on a wider bend.
    const edge = widthAt(distance) + shoulder;
    if (gap >= edge + blend) {
      gaps[closest] = Infinity;
      continue;
    }
    const index=corridorCandidates.count++;
    const branch=branches[index] ??= {gap:0,edge:0,blend:0,height:0};
    branch.gap=gap; branch.edge=edge; branch.blend=blend; branch.height=heightAt(distance);
    for (let i = 0; i < hits; i++) {
      if (Math.abs(distances[i] - distance) < shunde2Road.branchSpacing) gaps[i] = Infinity;
    }
  }
}

// 湖滨主路山脚段的湖侧判定。
export function park2FootSide(x, z) {
  let best = 1e9, side = 0;
  const F = park2FootPath.rows;
  for (let i = 1; i < F.length; i++) {
    const [ax, , az] = F[i - 1].p, [bx, , bz] = F[i].p;
    const dx = bx - ax, dz = bz - az;
    const t = clamp(((x - ax) * dx + (z - az) * dz) / Math.max(dx * dx + dz * dz, 1e-8), 0, 1);
    const px = ax + dx * t, pz = az + dz * t;
    const d = Math.hypot(x - px, z - pz);
    if (d < best) { best = d; side = dx * (z - az) - dz * (x - ax); }
  }
  // side<0 表示在路的湖水一侧（北/西）
  return { gap: best, lakeSide: side < 0 };
}

function park2GroundHeight(x, z) {
  const core = coreHeight(x, z);
  if (core !== null) return core;
  corridorCandidates.count=0;
  addCorridorBranches(mainCorridor, x, z);
  addCorridorBranches(bridgeCorridor, x, z);
  const {branches,count}=corridorCandidates;
  let inside=0, single=0, sumW=0, sumH=0;
  for (let i=0;i<count;i++) {
    const c=branches[i];
    if (c.gap>c.edge) continue;
    inside++;
    single=c.height;
    const w=1/(0.002+c.gap*c.gap);
    sumW+=w; sumH+=w*c.height;
  }
  if (inside) return inside===1 ? single : sumH/sumW;
  const base = park2Pure(x, z);
  if (!count) return base;
  // 路堑封顶：靠近任一条路时，地面不得高于该路路面，且随离开路缘按 0.45 的坡度抬升。
  // 否则相邻且高差很大的两条路（例如环山道与东侧上山段）会把混合高度顶到低处路面之上，
  // 5 m 地形网格就会从路面里穿出来，表现为路面上跳动/闪烁的深色块。
  let cap=Infinity, maxInf=0;
  for (let i=0;i<count;i++) {
    const c=branches[i];
    const dOut = Math.max(0, c.gap - c.edge);
    if (c.gap<=c.edge+6.5 && c.height+dOut*.45<cap) cap=c.height+dOut*.45;
    const t = clamp(dOut / c.blend, 0, 1);
    const inf = 1 - t * t * (3 - 2 * t);
    if (inf <= 0) continue;
    if (inf > maxInf) maxInf = inf;
    const wt = inf / (0.5 + dOut * dOut);
    sumW += wt; sumH += wt * c.height;
  }
  if (!sumW) return base;
  const height=mix(base, sumH / sumW, maxInf);
  return cap<height ? cap : height;
}

// 叠岫塔山顶平台：塔基与塔前广场整平到 46 m，外侧 3.3 m 斜坡落回周边地面。
// 山顶主路路心距塔 11.2 m，位于平台影响范围之外，不影响路面高度。
const park2TaipingPad = { y: 46, inner: 7.5, outer: 10.8 };
export const park2Height = cacheLastElevation((x, z) => {
  const ground=park2GroundHeight(x,z);
  const landing=park2SouthLandingHeight(x,z,park2NorthLandingHeight(x,z,ground),southLandingBlend(x,z));
  const h=park2SwitchbackHeight(x,z,landing);
  if (Math.abs(x-park2Taiping[0])>park2TaipingPad.outer || Math.abs(z-park2Taiping[1])>park2TaipingPad.outer) return h;
  const pad = Math.hypot(x - park2Taiping[0], z - park2Taiping[1]);
  if (pad >= park2TaipingPad.outer) return h;
  const u = clamp((pad - park2TaipingPad.inner) / (park2TaipingPad.outer - park2TaipingPad.inner), 0, 1);
  return Math.max(h, mix(park2TaipingPad.y, h, u * u * (3 - 2 * u)));
});

export function park2RoadNear(x, z) { return nearestOnPath(park2Path, park2Segments, x, z); }

// 拱桥及引道的最近点。
export function park2BridgeNear(x, z) { return nearestOnPath(park2BridgePath, park2BridgeSegments, x, z); }

// ---- 水面与路面 ----
export function park2InWater(x, z) {
  const bounds = park2WaterBBox;
  if (x < bounds.minX || x > bounds.maxX || z < bounds.minZ || z > bounds.maxZ) return false;
  if (pointInPoly2D(x, z, park2LakePoly)) return true;
  return pointInPoly2D(x, z, park2CanalPoly) && park2SurfaceKind(x, z) === 'grass';
}

export const park2Width = () => park2Path.width;
const smoothWidth = (t) => t * t * (3 - 2 * t);

export function park2WidthAt(d) {
  const { widthTransitions } = shunde2Detail;
  const reference = park2ReferenceDistance(d);
  for (const { at, span, before, after } of widthTransitions) {
    if (reference <= at - span / 2) return before;
    if (reference < at + span / 2) return mix(before, after, smoothWidth((reference - at) / span + .5));
  }
  return widthTransitions.at(-1).after;
}

function park2BridgeHalfWidthAt(d) {
  const { length, extraHalfWidth } = shunde2Detail.bridgeApron;
  if (d < length) return mix(gardenStreet.width, park2BridgePath.width, smoothWidth(d / length));
  const southEdgeDistance = park2BridgePath.length - d;
  return park2BridgePath.width + extraHalfWidth * smoothWidth(clamp(1 - southEdgeDistance / length, 0, 1));
}

const wayfinding = shunde2Road.wayfinding;
export const park2DirectionSigns = wayfinding.signs.map((sign) => {
  const { road, at, direction = 1, lead = wayfinding.lead, toward, arrow } = sign;
  const path = road === 'main' ? park2Path : road === 'bridge' ? park2BridgePath
    : localRoadRefs.find(({ name }) => name === names[road]).path;
  const junction = road === 'main' && at.main !== undefined ? park2RoadDistance(at.main) : pointDistance(path, park2RoadAnchor(at));
  const distance = junction - direction * lead;
  const { p, f, side } = courseFrame(path, distance);
  const halfWidth = road === 'main' ? park2WidthAt(distance) * .5 : road === 'bridge' ? park2BridgeHalfWidthAt(distance) : path.width;
  const setback = direction * (halfWidth + wayfinding.setback);
  return {
    x: p[0] + side[0] * setback, z: p[2] + side[2] * setback, yaw: Math.atan2(-direction * f[0], -direction * f[2]),
    title: `${arrow} ${names[toward]}`, subtitle: shunde2English[names[toward]],
  };
});

const gravelStart = park2RoadDistance(shunde2Road.mountainGravel.from);
const gravelEnd = park2RoadDistance(shunde2Road.mountainGravel.to);
const asphalt = { kind: 'paved', color: shunde2Road.asphalt };
const gravel = { kind: 'gravel', color: shunde2Road.gravel, shoulder: shunde2Road.gravelShoulder };
const walkGravel = { kind: 'gravel', color: shunde2Road.footpath };
let roadCoverage, ridingMaterial;
function park2RoadCoverage() {
  return buildRoadCoverage([
    { path: park2Path, halfWidthAt: d => park2WidthAt(d) / 2, breaks: [gravelStart, gravelEnd],
      materialAt: d => d >= gravelStart && d < gravelEnd ? gravel : asphalt },
    { path: park2BridgePath, halfWidthAt: park2BridgeHalfWidthAt, materialAt: () => asphalt },
    { path: park2WestWalk, halfWidthAt: () => park2WestWalk.width, materialAt: () => walkGravel },
    ...park2LocalRoads.map(({ path, kind, step }) => ({
      path, step, markings: false, halfWidthAt: () => path.width, materialAt: () => kind === 'paved' ? asphalt : walkGravel,
    })),
  ], { heightAt: park2Height, step: shunde2Road.meshStep });
}

export function park2SurfaceKind(x, z) {
  if (!ridingMaterial) {
    const coverage=park2RoadCoverage();
    ridingMaterial=materialLookup(coverage.materials());
    // A cold query can precede a synchronous scene build. Share the cuts
    // for that job but never pin the construction polygons thereafter.
    if (typeof WeakRef==='function') roadCoverage=new WeakRef(coverage);
  }
  return ridingMaterial(x,z);
}
export function park2FirmSurface(x, z) { return park2SurfaceKind(x, z) === 'paved'; }

// Includes gravel. A nonzero margin is used for scenery setbacks.
export function park2Paved(x, z, margin = 0) {
  return margin ? park2RoadEdgeGap(x, z) <= -margin : park2SurfaceKind(x, z) !== 'grass';
}

function park2FixtureHit(fixture, x, z, margin, y) {
  if (y !== undefined && (y > (fixture.height ?? 4) + .2 || y < (fixture.base ?? -Infinity) - .2)) return false;
  if (fixture.radius === undefined) return closeToBlock(x, z, fixture, margin);
  return (x - fixture.x) ** 2 + (z - fixture.z) ** 2 < (fixture.radius + margin) ** 2;
}

export function park2Fixture(x, z, margin, y, scene = worldState) {
  const index = scene.ridingObstacles;
  if (index?.region === 'shunde2' && margin <= OBSTACLE_MARGIN) {
    const items=index.buildings.get(streetCell(x, z));
    if (!items) return null;
    for (let i=0;i<items.length;i++) {
      const part=items[i].part;
      if (park2FixtureHit(part, x, z, margin, y)) return part;
    }
    return null;
  }
  for (const fixture of scene.fixtures ?? campusFixtures) {
    if (park2FixtureHit(fixture, x, z, margin, y)) return fixture;
  }
  return null;
}

export function park2DropOff(x, z, previousY = null) {
  return previousY !== null && previousY - park2Height(x, z) >= shunde2Road.cliffDrop && !park2Paved(x, z);
}

function park2WithinBounds(x, z) {
  const b = park2Bounds;
  return x >= b.minX && x <= b.maxX && z >= b.minZ && z <= b.maxZ;
}

export function park2Rideable(x, z, skipHazard = false, scene = worldState) {
  if (!park2WithinBounds(x, z)) return false;
  if (!skipHazard && park2InWater(x, z)) return false;
  if (park2Fixture(x, z, .28, park2Height(x, z), scene)) return false;
  return true;
}

export function park2NearestRoad(x, z) {
  let best = null, bd = Infinity, bestPath = park2Path;
  for (const path of park2RidingPaths) {
    for (const row of path.rows) {
      const dx = row.p[0] - x, dz = row.p[2] - z, d = dx * dx + dz * dz;
      if (d < bd) { bd = d; best = row; bestPath = path; }
    }
  }
  const f = courseFrame(bestPath, best.distance);
  return { p: [f.p[0], park2Height(f.p[0], f.p[2]) + ROAD_Y, f.p[2]], heading: Math.atan2(f.f[2], f.f[0]) };
}

// ---- 水面反射包围盒 ----
export const park2ReflectionBounds = (() => {
  const cells = [], b = park2WaterBBox, step = 95;
  const minX = Math.floor(b.minX), maxX = Math.ceil(b.maxX);
  const minZ = Math.floor(b.minZ), maxZ = Math.ceil(b.maxZ);
  for (let x = minX; x < maxX; x += step) for (let z = minZ; z < maxZ; z += step) {
    const x2 = Math.min(maxX, x + step), z2 = Math.min(maxZ, z + step);
    cells.push({
      x: (x + x2) / 2, z: (z + z2) / 2,
      low: [x - .5, WATER_Y, z - .5], high: [x2 + .5, WATER_Y, z2 + .5],
    });
  }
  return cells;
})();

// ---- 植被：路缘行道树 + 山坡林（复用 trees.js 资产，跟随 build 随机流确定性摆放） ----
function park2RoadEdgeGap(x, z) {
  let gap = Infinity;
  const main = nearestOnPath(park2Path, park2Segments, x, z);
  if (main) gap = Math.min(gap, main.gap - park2WidthAt(main.distance) * .5);
  const walk = nearestOnPath(park2WestWalk, park2WestWalkSegments, x, z);
  if (walk) gap = Math.min(gap, walk.gap - park2WestWalk.width);
  const bridge = nearestOnPath(park2BridgePath, park2BridgeSegments, x, z);
  if (bridge) gap = Math.min(gap, bridge.gap - park2BridgeHalfWidthAt(bridge.distance));
  for (const { path, segments } of localRoadRefs) {
    const near = nearestOnPath(path, segments, x, z);
    if (near) gap = Math.min(gap, near.gap - path.width);
  }
  return gap;
}

export function shunde2LocalRoadNameAt(x, z) {
  if (!park2Paved(x, z)) return null;
  const { from, to } = shunde2Road.bridgeRail;
  const bridge = park2BridgeNear(x, z);
  if (bridge && bridge.distance >= from && bridge.distance <= to && bridge.gap <= park2BridgePath.width) return names.bridge;
  let label = null, closest = Infinity;
  for (const { name, path, segments } of localRoadRefs) {
    const near = nearestOnPath(path, segments, x, z);
    if (!near || near.gap > path.width || near.gap >= closest) continue;
    label = name;
    closest = near.gap;
  }
  return label;
}

function inSwitchbackBed(x, z) {
  const { minX, maxX, minZ, maxZ } = shunde2Road.switchback.ground;
  return x >= minX && x <= maxX && z >= minZ && z <= maxZ;
}

function park2VisualGround(x, z, shore = park2LakeDist(x, z)) {
  const { inset, shoreDepth } = shunde2Road.terrain;
  const bedInset = inSwitchbackBed(x, z) ? shunde2Road.switchback.ground.bedInset : 0;
  const h = Math.max(-.2, park2Height(x, z) - inset - bedInset);
  if (pointInPoly2D(x, z, park2CanalPoly)) return WATER_Y - .13;
  return shore < shoreDepth
    ? mix(WATER_Y - .13, h, smoothWidth(clamp(shore / shoreDepth, 0, 1)))
    : h;
}

// The planting pass borrows only these queries. Both the fixture index and
// the lazily evaluated height grid die with this synchronous build.
function createPlantingQueries() {
  const { step, east, south } = shunde2Road.terrain;
  const { minX, minZ } = park2Bounds;
  const width = (east-minX)/step+1;
  const samples = new Float64Array(width*((south-minZ)/step+1)).fill(NaN);
  const fixtures = new Map(), clearance = .9;
  let indexed = 0;

  function corner(x,z) {
    const i = (x-minX)/step + (z-minZ)/step*width;
    if (Number.isNaN(samples[i])) samples[i]=park2VisualGround(x,z);
    return samples[i];
  }

  function groundAt(x,z) {
    const x0 = minX + Math.floor((x - minX) / step) * step;
    const z0 = minZ + Math.floor((z - minZ) / step) * step;
    if (x0 < minX || z0 < minZ || x0 + step > east || z0 + step > south) return -.2;

    // Use the same diagonal as emitPark2Terrain, including where the road clips a facet.
    const u = (x - x0) / step, v = (z - z0) / step;
    const cornerHeight = u >= v ? corner(x0 + step, z0) : corner(x0, z0 + step);
    return corner(x0, z0) * (1 - Math.max(u, v)) +
      cornerHeight * Math.abs(u - v) + corner(x0 + step, z0 + step) * Math.min(u, v);
  }

  function plantable(x, z, margin = 2.4) {
    if (park2InWater(x, z)) return false;
    if (park2RoadEdgeGap(x, z) < margin) return false;
    if (park2DirectionSigns.some(sign => Math.hypot(x - sign.x, z - sign.z) < wayfinding.treeClearance)) return false;
    // Fixtures are appended in phases. Include new houses and rails on
    // their first query, without exposing trunks before planting finishes.
    while (indexed < campusFixtures.length) {
      const part = campusFixtures[indexed++];
      indexFootprint(fixtures, part, part, clearance);
    }
    const nearby = fixtures.get(streetCell(x,z));
    if (nearby) {
      const y = park2Height(x,z);
      for (const part of nearby) if (park2FixtureHit(part,x,z,clearance,y)) return false;
    }
    if (Math.hypot(x - park2Gate[0], z - park2Gate[1]) < 22) return false;
    if (Math.hypot(x - park2Taiping[0], z - park2Taiping[1]) < 13) return false;
    if (Math.hypot(x - park2Qingyun[0], z - park2Qingyun[1]) < 12) return false;
    if (Math.hypot(x - park2Bridge[0], z - park2Bridge[1]) < 10) return false;
    return true;
  }

  function treePlantable(x, z, margin) {
    const { benches, benchTreeClearance, viewOpenings } = shunde2Detail;
    return plantable(x, z, margin) &&
      !benches.some(bench => Math.hypot(x - bench.x, z - bench.z) < benchTreeClearance) &&
      !viewOpenings.some(poly => pointInPoly2D(x, z, poly));
  }

  return {groundAt,plantable,treePlantable};
}

function emitPark2Terrain(terrain, coverage, perimeter) {
  const { step, east, south, seam } = shunde2Road.terrain;
  const { minX, minZ } = park2Bounds;
  const vergeCells = new Map();
  const width = (east - minX) / step + 1;
  const verge = new Float32Array(width * ((south - minZ) / step + 1));
  for (const boundary of perimeter) for (const edge of dryVergeEdges(boundary, park2CanalPoly, pointInPoly2D)) {
    const [p, q] = edge, x = (p[0] + q[0]) * .5, z = (p[2] + q[2]) * .5;
    putObstacle(vergeCells, edge, x, z, (Math.abs(p[0] - q[0]) + step) * .5, (Math.abs(p[2] - q[2]) + step) * .5);
    // Splat the short segments into their four neighbours once. No edge scans
    // at clipped vertices and no hard streaks where a narrow fragment ends.
    const u = (x - minX) / step, v = (z - minZ) / step;
    for (let i = Math.floor(u); i <= Math.ceil(u); i++) for (let j = Math.floor(v); j <= Math.ceil(v); j++) {
      const index = i + j * width;
      const strength = 1 - Math.min(1, (u-i)**2 + (v-j)**2);
      verge[index] = Math.max(verge[index], strength * strength);
    }
  }
  const rows = [], colors = [];
  const distances = new Float64Array(verge.length);
  for (let z = minZ; z <= south; z += step) {
    const row = [];
    for (let x = minX; x <= east; x += step) {
      const shore = park2LakeDist(x, z);
      distances[rows.length * width + row.length] = shore;
      row.push([x, park2VisualGround(x, z, shore), z]);
    }
    rows.push(row);
  }
  const height = (i, j) => rows[clamp(j, 0, rows.length - 1)][clamp(i, 0, rows[0].length - 1)][1];
  // Bake riparian soil, exposed granite and sheltered hollows at grid nodes.
  // Clipped road facets interpolate the same field, retaining their exact heights.
  const { sand, rush, meadow, copse, granite, shoulder } = shunde2Road.shoreline;
  const vergeColor = rgb(shoulder);
  const blend = (a, b, t) => [mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)];
  for (const [j, row] of rows.entries()) {
    colors.push(row.map(([x, y, z], i) => {
      const left = height(i-1, j), right = height(i+1, j), back = height(i, j-1), front = height(i, j+1);
      const slope = Math.hypot(right - left, front - back) / (2 * step);
      const hollow = clamp((left + right + back + front - y * 4) * .20, -.4, 1);
      const drift = Math.sin(x * .063 + z * .024) * .6 + Math.cos(z * .10 - x * .042) * .4;
      const shade = clamp(.39 + drift * .46 + hollow * .4 + Math.min(y, 30) * .008, 0, 1);
      const shore = distances[j * width + i];
      if (shore < 3) return blend(rgb(sand), rgb(rush), clamp(shore / 3, 0, 1));
      let color = blend(rgb(meadow), rgb(copse), shade);
      if (shore < 18) color = blend(rgb(rush), color, (shore - 3) / 15);
      if (slope > .34) color = blend(color, rgb(granite), clamp((slope - .34) * 1.8, 0, 1));
      if (verge[j * width + i]) color = blend(color, rgb(shoulder), verge[j * width + i] * .72);
      return tint(color, 1 - .16 * hollow + .045 * Math.sin(z * .21 + x * .086));
    }));
  }
  for (let j = 1; j < rows.length; j++) for (let i = 1; i < rows[j].length; i++) {
    const a = rows[j - 1][i - 1], b = rows[j - 1][i], c = rows[j][i], d = rows[j][i - 1];
    if (Math.max(a[1], b[1], c[1], d[1]) <= -.2) continue;
    const cx = (a[0] + c[0]) / 2, cz = (a[2] + c[2]) / 2;
    const shore = park2LakeDist(cx, cz);
    if (shore < -step || (Math.max(a[1], b[1], c[1], d[1]) < WATER_Y && pointInPoly2D(cx, cz, park2CanalPoly))) continue;
    const gx = (height(i + 1, j - 1) - height(i - 1, j - 1)) / (2 * step);
    const gz = (height(i - 1, j + 1) - height(i - 1, j - 1)) / (2 * step);
    const normal = normalize([-gx, 1, -gz]);
    const ca = colors[j-1][i-1], cb = colors[j-1][i], cc = colors[j][i], cd = colors[j][i-1];
    const nearRoad = coverage.nearRoad(a[0],a[2],c[0],c[2]);
    const edges = vergeCells.get(streetCell(cx, cz));
    const outline = nearRoad || edges ? [[a[0],a[2]],[b[0],b[2]],[c[0],c[2]],[d[0],d[2]]] : null;
    // Keep the graded switchback bed contiguous beneath the road, including inside the bend.
    const fullTile = !nearRoad || inSwitchbackBed(cx, cz) || !coverage.cutsTile(outline);
    if (fullTile) {
      const first = terrain.vertex(a, normal, ca);
      terrain.vertex(d, normal, cd, 1, 0);
      terrain.vertex(c, normal, cc, 1, 1);
      terrain.vertex(b, normal, cb, 0, 1);
      terrain.indices.push(first, first+1, first+2, first, first+2, first+3);
    }
    if (fullTile && !edges) continue;
    // Keep clipped vertices on the original triangle plane so split edges meet.
    for (const [triangle, dx, dz] of [
      [[outline[0], outline[1], outline[2]], b[1] - a[1], c[1] - b[1]],
      [[outline[0], outline[2], outline[3]], c[1] - d[1], d[1] - a[1]],
    ]) {
      const groundAt = (x, z) => a[1] + (dx * (x - a[0]) + dz * (z - a[2])) / step;
      if (!fullTile) {
        for (const piece of coverage.uncovered(triangle)) {
          const first = terrain.vertices.length / 11;
          for (const [x, z] of piece) {
            const u = (x - a[0]) / step, v = (z - a[2]) / step;
            const soil = blend(blend(ca, cb, u), blend(cd, cc, u), v);
            terrain.vertex([x, groundAt(x, z), z], normal, soil);
          }
          for (let n = 2; n < piece.length; n++) terrain.indices.push(first, first+n, first+n-1);
        }
      }
      if (edges) {
        for (const edge of edges) emitRoadVerge(terrain, edge, triangle, groundAt, vergeColor, seam);
      }
    }
  }
}

let park2SurfaceMeshes, preparingSurfaces, workerFailed = false;

function buildSurfaceLayers(packed) {
  const coverage = roadCoverage?.deref() ?? park2RoadCoverage();
  roadCoverage=null;
  const materials = packed ? coverage.materials() : null;
  const surface = new SceneShape();
  // One triangle per clipped face plus junctions. This road layer is
  // editable through the apron pass, while the ground can stream directly.
  if (materials) surface.resizeVertices(0,materials.length/7*4);
  // Reserve the grid plus its road cuts and verges before the first quad.
  // Extra cuts can still grow the layer. Only the emitted prefix is packed.
  const grid = shunde2Road.terrain;
  const cols = Math.floor((grid.east - park2Bounds.minX) / grid.step);
  const rows = Math.floor((grid.south - park2Bounds.minZ) / grid.step);
  const capacity=cols * rows * grid.stagingVerticesPerTile;
  const ground=packed ? {
    ...createChannelStream(capacity), triangle:Shape.prototype.triangle, quad:Shape.prototype.quad,
  } : new SceneShape();
  if (!packed) ground.resizeVertices(0,capacity);
  const { minX, maxX, minZ, maxZ } = shunde2Backdrop.bounds;
  ground.quad([minX, -.2, minZ], [maxX, -.2, minZ], [maxX, -.2, maxZ], [minX, -.2, maxZ], '#96aa73');
  const perimeter = coverage.emit(surface, ground, shunde2Road.roadBedDepth);
  // The return bend rejoins a narrower marked lane. Grade the excess
  // asphalt into a stone apron without moving the drivable perimeter.
  const { count, step, stone } = shunde2Road.mergeApron;
  const [x, , z] = mergePath.rows.at(-1).p, reach = count * step;
  const v = surface.vertices, stoneColor = rgb(stone);
  for (let i = 0; i < v.length; i += 11) {
    if (v[i+10] !== -2 || Math.abs(v[i] - x) > reach + mergePath.width || Math.abs(v[i+2] - z) > reach + mergePath.width) continue;
    const t = smoothWidth(clamp(1 - (Math.hypot(v[i] - x, v[i+2] - z) - mergePath.width) / reach, 0, 1));
    for (let k = 0; k < 3; k++) v[i+6+k] = mix(v[i+6+k], stoneColor[k], t);
  }
  const deck={vertices:v,indices:new Uint32Array(surface.indices)};
  const layer=packed ? {...packChannels(deck),materials} : deck;
  if (packed) {
    v.buffer.transfer?.(0);
    surface.clearGeometry();
  }
  emitPark2Terrain(ground, coverage, perimeter);
  return [layer,packed ? ground.finish() : {vertices:ground.vertices,indices:new Uint32Array(ground.indices)}];
}

export function generatePark2SurfaceMeshes() {
  return buildSurfaceLayers(false);
}

export function preparePark2Layers() {
  return buildSurfaceLayers(true);
}

function installPark2Layers(layers) {
  ridingMaterial ??= materialLookup(layers[0].materials);
  park2SurfaceMeshes = layers.map(borrowChannels);
  roadCoverage = null;
}

function preparePark2Surfaces() {
  if (park2SurfaceMeshes || workerFailed) return null;
  if (!preparingSurfaces) {
    try {
      const request = requestSurfaceMeshes();
      if (!request) return null;
      preparingSurfaces = request.then(installPark2Layers)
        .catch(() => { workerFailed = true; })
        .finally(() => { preparingSurfaces = null; });
    } catch { workerFailed = true; return null; }
  }
  return preparingSurfaces;
}

function emitPark2Surfaces(ground) {
  if (!park2SurfaceMeshes) installPark2Layers(preparePark2Layers());
  road.appendPrepared(park2SurfaceMeshes[0]);
  ground.appendPrepared(park2SurfaceMeshes[1]);
}

function emitPark2RoadsideDetails(planting) {
  const ground = park2VisualGround;
  const grounded = ([x, y, z]) => [x, y + ground(x, z), z];
  const posts = new Set();
  const railSinks = {
    scenery: {
      box([x, y, z], [width, , depth], color, yaw) {
        const dx = width * .5 * Math.cos(yaw), dz = -width * .5 * Math.sin(yaw);
        scenery.tube(grounded([x - dx, y, z - dz]), grounded([x + dx, y, z + dz]),
          depth * .5, depth * .5, color, 4, false);
      },
      tube(a, b, ...args) {
        const key = `${a[0].toFixed(3)}:${a[2].toFixed(3)}`;
        if (posts.has(key)) return;
        posts.add(key);
        scenery.tube(grounded(a), grounded(b), ...args);
      },
    },
    footprint: (x, z, width, depth, yaw, height) => {
      const dx = width * .5 * Math.cos(yaw), dz = -width * .5 * Math.sin(yaw);
      const top = Math.max(ground(x, z), ground(x - dx, z - dz), ground(x + dx, z + dz)) + height;
      const { collisionDepth, endOverlap } = shunde2Road.rail;
      const landing=southLandingBlend(x,z);
      campusFixtures.push({
        ...campusFootprint(x,z,width+endOverlap*(1-landing),mix(Math.max(depth,collisionDepth),depth,landing),yaw,top),
        name: '山路护栏',
      });
    },
  };
  const { mountainRail, cliffRailJoins, benches, cliffRails } = shunde2Detail;
  const { step, clearance } = shunde2Road.rail;
  for (const path of [mountainRail, ...cliffRailJoins]) {
    for (let i = 1; i < path.length; i++) emitRailFence({ from: path[i - 1], to: path[i] }, railSinks);
  }
  for (const { from, to, side, setback = shunde2Road.rail.setback } of cliffRails) {
    const at = (ref) => {
      const d = park2RoadDistance(ref);
      const f = courseFrame(park2Path, d);
      const offset = side * (park2WidthAt(d) * .5 + setback);
      return [f.p[0] + f.side[0] * offset, f.p[2] + f.side[2] * offset];
    };
    let previous = at(from);
    for (let ref = from; ref < to; ref += step) {
      const next = at(Math.min(to, ref + step));
      if ([0, .25, .5, .75, 1].every(t => !park2Paved(mix(previous[0], next[0], t), mix(previous[1], next[1], t), -clearance))) {
        emitRailFence({ from: previous, to: next }, railSinks);
      }
      previous = next;
    }
  }
  emitMergeHatching(shunde2Road.mergeApron, { scenery, point(d, lateral) {
    const { p, side } = courseFrame(mergePath, mergePath.length - d);
    const x = p[0] + lateral * side[0], z = p[2] + lateral * side[2];
    return [x, park2Height(x, z) + ROAD_Y + .009, z];
  } });
  const benchSinks = { scenery, groundAt: planting.groundAt };
  for (const bench of benches) emitParkBench(bench, benchSinks);
  const signSinks = { scenery, namedSign, plate };
  for (const sign of park2DirectionSigns) emitParkDirectionSign({ ...sign, y: ground(sign.x, sign.z) }, signSinks);
  for (const d of [gravelStart, gravelEnd]) {
    const { p, side } = courseFrame(park2Path, d);
    const offset = park2WidthAt(d) / 2 + shunde2Road.gravelPostSetback;
    for (const sign of [-1, 1]) {
      const x = p[0] + side[0] * offset * sign, z = p[2] + side[2] * offset * sign;
      if (!park2Paved(x, z, -.3)) emitTrailPost({ x, y: ground(x, z), z, firm: false }, { masonry });
    }
  }
}

function emitPark2Blocks(clusters, colors, emitBuilding) {
  for (const { x, z, yaw, blocks } of clusters) {
    const c = Math.cos(yaw), s = Math.sin(yaw);
    for (const [index, [offset, width, depth, height, setback = 0]] of blocks.entries()) {
      const bx = x + offset * c - setback * s, bz = z + offset * s + setback * c;
      emitBuilding({ x: bx, z: bz, width, depth, height, yaw, base: park2VisualGround(bx, bz),
        color: colors[index % colors.length] }, { scenery });
    }
  }
}

function emitPark2Neighborhoods(planting) {
  const { houseColors } = shunde2Backdrop;
  for (const { name, lots } of shunde2Neighborhoods) {
    for (const [index, [x, z, width, depth, height, yaw]] of lots.entries()) {
      const c = Math.cos(yaw), s = Math.sin(yaw);
      let base = park2VisualGround(x, z);
      for (const u of [-width / 2, width / 2]) for (const v of [-depth / 2, depth / 2]) {
        base = Math.min(base, park2VisualGround(x + u * c + v * s, z - u * s + v * c));
      }
      const top = emitParkBackdropHouse({ x, z, base, width, depth, height, yaw, inhabited: true,
        color: houseColors[index % houseColors.length] }, { scenery, groundAt: planting.groundAt });
      campusFixtures.push({ name, ...campusFootprint(x, z, width, depth, yaw, top) });
    }
  }
}

function emitPark2Backdrop(planting, trunkFootprint) {
  const { hills, buildings, buildingColors, houses, houseColors, groveSeed, groves } = shunde2Backdrop;
  for (const hill of hills) emitParkBackdropHill({ ...hill, towards: shunde2LakeSculpture }, { scenery });
  emitPark2Blocks(buildings, buildingColors, emitParkBackdropBuilding);
  emitPark2Blocks(houses, houseColors, emitParkBackdropHouse);
  const random = randomSource(groveSeed);
  for (const { x, z, rx, rz, count, height: [min, max] } of groves) {
    for (let i = 0; i < count; i++) {
      const angle = random() * TAU, radius = Math.sqrt(random());
      const tx = x + Math.cos(angle) * radius * rx, tz = z + Math.sin(angle) * radius * rz;
      const solid = park2WithinBounds(tx, tz) && !park2InWater(tx, tz) && !park2Paved(tx, tz);
      const y = solid ? planting.groundAt(tx, tz) : park2VisualGround(tx, tz);
      emitMountainTree({ x: tx, y, z: tz, height: mix(min, max, random()), habitat: 'grove' },
        { scenery, foliage, trunkFootprint: solid ? trunkFootprint : undefined });
    }
  }
}

function plantPark2Margins(planting, trunkFootprint) {
  const { groves, seed, streetSpacing, streetOffset } = shunde2Backdrop.marginPlanting;
  const sample = randomSource(seed);
  function plant(x, z, height, withTrunk = true) {
    if (!planting.plantable(x, z, height * .52 + 1)) return;
    const y = planting.groundAt(x, z);
    emitMountainTree({ x, y, z, height, withTrunk, habitat: 'grove' }, { scenery, foliage, trunkFootprint });
  }
  for (const { x, z, rx, rz, count, height: [min, max] } of groves) {
    for (let i = 0; i < count; i++) {
      const angle = sample() * TAU, radius = Math.sqrt(sample());
      const tx = x + Math.cos(angle) * radius * rx, tz = z + Math.sin(angle) * radius * rz;
      const low = i % 4 === 0;
      plant(tx, tz, low ? mix(.65, 1.65, sample()) : mix(min, max, sample()), !low);
    }
  }
  for (let d = 2 * streetSpacing; d < gardenStreet.length - streetSpacing; d += streetSpacing) {
    const { p, side } = courseFrame(gardenStreet, d);
    for (const edge of [-1, 1]) {
      const offset = edge * (gardenStreet.width + streetOffset + sample() * 1.4);
      plant(p[0] + side[0] * offset, p[2] + side[2] * offset, mix(4.5, 7.2, sample()));
    }
  }
}

function plantPark2Lookouts(planting, trunkFootprint) {
  for (const { trees, rocks, shrubs = [] } of shunde2Detail.lookoutClusters) {
    for (const [x, z, size] of trees) {
      if (planting.plantable(x, z, 3)) plantPark2Canopy(planting, x, z, size, trunkFootprint, true);
    }
    for (const [x, z, size] of rocks) {
      if (planting.plantable(x, z, size + .35)) plantPark2Rock(planting, x, z, size);
    }
    for (const [x, z, size] of shrubs) plantPark2Shrub(planting, x, z, size);
  }
}

function park2TreeSinks(planting, x, z, trunkFootprint) {
  const y = planting.groundAt(x, z);
  const lift = ([x, height, z]) => [x, height + y, z];
  return {
    treeSites, range, trunkFootprint: (root, top, radius) => trunkFootprint(lift(root), lift(top), radius),
    scenery: {
      box: (p, ...args) => scenery.box(lift(p), ...args),
      ellipsoid: (p, ...args) => scenery.ellipsoid(lift(p), ...args),
      // Roots enter the ground, and the leader overlaps the fork and
      // crown. Keep both measured radii but skip the hidden end caps.
      tube: (a, b, r, tip, color, sides) => scenery.tube(lift(a), lift(b), r, tip, color, sides, false),
    },
    foliage: {
      ellipsoid: (p, ...args) => foliage.ellipsoid(lift(p), ...args),
    },
  };
}

function skipRetiredPalmPlacement() {
  // Keep the original size draw and the bearing and reach draws for each of the 12 fronds.
  for (let draws = 1 + 2 * 12; draws > 0; draws--) random();
}

function plantPark2Shore(planting) {
  const random = randomSource(46791);
  const { step, minOffset, maxOffset, minHeight, maxHeight } = shunde2Road.shorePlanting;
  for (const i of shunde2Detail.shorePlanting) {
    const [ax, az] = park2LakePoly[i], [bx, bz] = park2LakePoly[(i + 1) % park2LakePoly.length];
    const length = Math.hypot(bx - ax, bz - az);
    const dx = -(bz - az) / length, dz = (bx - ax) / length;
    const side = pointInPoly2D((ax + bx) / 2 + dx, (az + bz) / 2 + dz, park2LakePoly) ? -1 : 1;
    const count = Math.ceil(length / step);
    for (let j = 0; j < count; j++) {
      const t = (j + .22 + random() * .56) / count;
      const offset = side * mix(minOffset, maxOffset, random());
      const x = mix(ax, bx, t) + dx * offset, z = mix(az, bz, t) + dz * offset;
      const height = mix(minHeight, maxHeight, random());
      if (!planting.plantable(x, z, height * .65 + .35)) continue;
      if (j % 3 === 0) {
        plantPark2Rock(planting, x, z, height * .52);
        plantPark2Shrub(planting, x + dx * side * .8, z + dz * side * .8, height * .65);
      } else {
        plantPark2Shrub(planting, x, z, height);
        plantPark2Shrub(planting, x + (bx - ax) / length, z + (bz - az) / length, height * .74);
      }
    }
  }
}

function plantPark2Shrub(planting, x, z, height) {
  if (!planting.plantable(x, z, height * .65 + .35)) return;
  emitMountainTree({ x, y: planting.groundAt(x, z), z, height, withTrunk: false, habitat: 'bank' }, { scenery, foliage });
}

function plantPark2Canopy(planting, x, z, size, trunkFootprint, roadside = false) {
  const y = planting.groundAt(x, z);
  const habitat = y > 15 ? 'ridge' : park2LakeDist(x, z) < 55 ? 'bank' : 'grove';
  const compactBranches = roadside && habitat === 'grove';
  emitMountainTree({ x, y, z, height: size * 1.85, roadside, compactBranches, withTrunk: true, habitat },
    { scenery, foliage, trunkFootprint });
  treeSites.push({ x, z, r: size * .82, color: 0 });
}

// Spread the gate grove below the high leaders. Keep the ornamental tree's
// original measured stem and use its size draw to orient the two lower limbs.
function plantGardenTree(planting, x, z, size, crown, trunkFootprint) {
  const tree = park2TreeSinks(planting, x, z, trunkFootprint);
  const root = [x,.02,z], top = [x,2.45*size,z], wood = '#6d5d45';
  tree.scenery.tube(root, top, .13*size, .07*size, wood, 6, false);
  tree.trunkFootprint(root, top, .13*size);
  const yaw = size * 13, lean = Math.sin(yaw * 3);
  const point = (a,r,h) => [x + r*size*Math.cos(a),h*size,z + r*size*Math.sin(a)];
  tree.foliage.ellipsoid(point(yaw,.14,2.68),[.93*size,.8*size,.81*size],
    crown, 5, 3, .19*lean, yaw);
  for (const side of [-1,1]) {
    const angle = yaw + side*1.74;
    const elbow = point(angle,.42,1.65 + side*.13);
    const tip = point(angle+.19*lean,.89,2.15 + side*.21 + .12*lean);
    const fork = point(angle,0,1.23 + side*.09);
    tree.scenery.tube(fork,lerpPoint(fork,elbow,1.08),.092*size,.07*size,wood,4,false);
    tree.scenery.tube(lerpPoint(elbow,tip,-.08),tip,.073*size,.038*size,wood,4,false);
    tree.foliage.ellipsoid(tip,[.81*size,.51*size,.69*size],
      side < 0 ? '#48704a' : '#63854c', 5, 3, side*.21, -angle);
  }
  const y = planting.groundAt(x,z);
  for (let k=0;k<3;k++) {
    const [u,,v] = point(yaw + k*TAU/3,.38+.06*k,0);
    scenery.tube([u,planting.groundAt(u,v)-.07,v],[x,y+.26*size,z],.04*size,.113*size,wood,3,false);
  }
  const [u,,v] = point(yaw+.8,.56,0);
  const patch = { x:u, y:planting.groundAt(u,v), z:v, yaw, size:size*.41 };
  if (!planting.treePlantable(u,v,2.4*patch.size)) return;
  if (lean > .3) emitAzaleaBed({...patch,flowering:lean>.86},{foliage});
  else emitWoodlandFloor(patch,{foliage});
}

// 草甸在潮湿的浅湾连片，林下蕨丛疏密随坡向变化。两条局部随机流不影响树干位置。
function plantPark2Understory(planting) {
  const { reedSpacing, reedSeed, woodSeed, woodSpacing, bedSpacing } = shunde2Road.shoreline;
  const reed = randomSource(reedSeed), wood = randomSource(woodSeed);
  for (const [i, [ax, az]] of park2Shoreline.entries()) {
    const [bx, bz] = park2Shoreline[(i + 1) % park2Shoreline.length];
    const length = Math.hypot(bx - ax, bz - az), yaw = Math.atan2(bz - az, bx - ax);
    const c = (bx - ax) / length, s = (bz - az) / length;
    for (let d = 3 + 5 * reed(); d < length - 2; d += reedSpacing) {
      if (reed() < .34) continue;
      const scale = .90 + .56 * reed();
      for (const offset of [-2.6, 0, 2.4]) {
        const wet = 1.1 + 1.6 * reed(), x = ax + c * (d + offset) - s * wet, z = az + s * (d + offset) + c * wet;
        if (!park2InWater(x, z) || park2Paved(x, z, -3)) continue;
        emitSedgeBank({ x, y: WATER_Y, z, yaw, size: offset ? scale * .74 : scale }, { foliage });
        if (offset === 0 && i % 4 === 1 && park2InWater(x - 4*s, z + 4*c) && !park2Paved(x, z, -6)) {
          const bank = (a, depth) => [x + a*c*18 - s*depth, WATER_Y, z + a*s*18 + c*depth];
          emitLakeGarden({ bank, angle:0, index:i }, { scenery });
        }
      }
    }
  }
  // Plant in drifts at the foot of each slope. Keep every clump clear
  // of the next road and reject banks too steep to support its roots.
  for (let d = bedSpacing; d < park2Path.length; d += bedSpacing) {
    const { p, f, side } = courseFrame(park2Path, d);
    const phase = Math.sin(d * .043) + .7 * Math.sin(d * .075);
    // The approach lawn opens towards the arch. Leave the central sightline
    // and the existing wayfinding clear, with low groups outside the verge.
    if (Math.hypot(p[0]-park2Gate[0],p[2]-park2Gate[1]) < 90) {
      for (const sign of [-1,1]) {
        const wave = Math.cos(d*.19 + sign*1.31);
        if (wave < -.46) continue;
        const offset = sign * (park2WidthAt(d)*.5 + 4.5 + wave*1.74);
        const x = p[0]+side[0]*offset, z = p[2]+side[2]*offset;
        const size = 1.02 + .32*wave;
        if (!planting.treePlantable(x,z,2.4*size)) continue;
        const yaw = Math.atan2(f[2],f[0]) + .28*phase;
        emitAzaleaBed({x,y:planting.groundAt(x,z),z,size,yaw,flowering:wave>.65},{foliage});
      }
    }
    if (Math.abs(phase) < .54) continue;
    const dist = Math.sign(phase) * (park2WidthAt(d) * .5 + 2.6 + Math.abs(phase) * 1.34);
    const x = p[0] + side[0] * dist, z = p[2] + side[2] * dist;
    const size = .6 + .45 * Math.abs(phase);
    if (!planting.plantable(x, z, 2.3 * size)) continue;
    const y = planting.groundAt(x, z);
    if (y > 18 || [-1, 1].some(k => Math.abs(planting.groundAt(x + 2*k*f[0], z + 2*k*f[2]) - y) > .21)) continue;
    emitAzaleaBed({ x, y, z, size, yaw:Math.atan2(f[2], f[0]), flowering:phase > .86 }, { foliage });
  }
  for (let d = woodSpacing; d < park2Path.length; d += woodSpacing) {
    const { p, f, side } = courseFrame(park2Path, d);
    if (Math.sin(p[0] * .067 + p[2] * .09) < -.34 || wood() < .18) continue;
    const sign = wood() < .5 ? 1 : -1, root = park2WidthAt(d) * .5 + 2.3 + wood() * 2.7;
    for (const offset of [0, 1.44]) {
      const along = offset + wood(), across = sign * (root + wood());
      const x = p[0] + f[0] * along + side[0] * across, z = p[2] + f[2] * along + side[2] * across;
      const size = (offset ? .57 : .95) * (.75 + .60 * wood());
      if (!planting.plantable(x, z, size * 1.35)) continue;
      emitWoodlandFloor({ x, y: planting.groundAt(x, z), z, yaw: wood() * TAU, size }, { foliage });
    }
  }
}

// 陡壁脚下的碎石与岩块：把路堑边坡的硬三角面读成石坡
function plantPark2Rock(planting, x, z, size) {
  const centerY = park2VisualGround(x, z) + size * .34;
  const radiusY = size * .58;
  // Keep the same random draw for rejected stones so later planting is stable.
  const color = ['#8b8271', '#7d7667', '#968d79'][Math.floor(random() * 3)];
  if (centerY - radiusY > planting.groundAt(x, z)) return;

  foliage.ellipsoid([x, centerY, z], [size * 1.02, radiusY, size * .92], color, 6, 3);
  treeSites.push({ x, z, r: size * .9, color: 1 });
}

// ---- 场景 ----
export function buildShunde2World() {
  const planting = createPlantingQueries();
  const trunks = [];
  const trunkFootprint = ([x, base, z], [, top], radius) => {
    if (park2WithinBounds(x, z)) {
      trunks.push({ ...campusFootprint(x, z, radius * 2, radius * 2, 0, top), base, radius, kind: 'tree-trunk' });
    }
  };
  emitPark2Backdrop(planting, trunkFootprint);
  emitPark2Neighborhoods(planting);
  plantPark2Margins(planting, trunkFootprint);

  // 拼合湖与渠的外岸，再给浅滩和湖心同一条连续的材质边。
  emitShallows(park2Shoreline, triangulatePoly2D, water);
  const { x, z, yaw, size } = shunde2LakeSculpture;
  emitLeapingCarp({ x, y: WATER_Y, z, yaw, size }, { masonry });

  emitTerrain(emitPark2Surfaces);
  emitPark2RoadsideDetails(planting);

  // 路堑陡壁：沿盘山道与山脚路上坡侧向外扫到坡脚，堆碎石与岩块，降低大块草坡的“贴片感”
  const scatterPark2Rocks = (path, heightAt, step, maxOff) => {
    for (let d = 8; d < path.length - 8; d += step) {
      const f = courseFrame(path, d);
      const roadH = heightAt(d);
      for (const s of [1, -1]) {
        let base = 0;
        for (let off = path.width + 1.6; off <= path.width + maxOff; off += 1) {
          const x = f.p[0] + f.side[0] * off * s, z = f.p[2] + f.side[2] * off * s;
          if (park2InWater(x, z)) break;
          if (park2Height(x, z) - roadH >= 2.2) { base = off; break; }
        }
        if (!base) continue;
        for (let k = 0; k < 2; k++) {
          const off = base + k * 1.4;
          const x = f.p[0] + f.side[0] * off * s, z = f.p[2] + f.side[2] * off * s;
          if (!planting.plantable(x, z, .5)) continue;
          const x2 = f.p[0] + f.side[0] * (off + 1.2) * s, z2 = f.p[2] + f.side[2] * (off + 1.2) * s;
          if (park2Height(x2, z2) - park2Height(x, z) > 1.6) continue;
          if (k > 0 && random() < .55) continue;
          plantPark2Rock(planting, x, z, .7 + random() * .85);
        }
        break;
      }
    }
  };
  scatterPark2Rocks(park2Path, park2RouteHeightAt, 8, 13);
  const { treeSpacing } = shunde2Road;
  // Keep a slower rhythm around the lake and reserve denser shade for the mountain.
  for (let d = 26, i = 0; d < park2Path.length - 24; i++) {
    const f = courseFrame(park2Path, d);
    const mountain = d >= bridgeSouthJoinD;
    const side = i % 2 ? 1 : -1;
    const off = park2WidthAt(d) * .5 + 5.4 + random() * 3.0;
    const x = f.p[0] + f.side[0] * off * side, z = f.p[2] + f.side[2] * off * side;
    const lakeside = d >= park2FootStart && d < park2FootStart + park2FootPath.length && park2FootSide(x, z).lakeSide;
    d += mountain ? treeSpacing.mountain : treeSpacing.lake;
    if (lakeside || !planting.treePlantable(x, z, 4.0)) continue;
    const h = park2Height(x, z);
    if (!mountain && i % 5 === 0) skipRetiredPalmPlacement();
    else if (i % 3 === 0) {
      emitDeciduous({ x, z, size: .95 + random() * .28, variant: h > 34 ? 1 : 2 }, park2TreeSinks(planting, x, z, trunkFootprint));
    } else plantPark2Canopy(planting, x, z, 2.1 + random() * 1.6, trunkFootprint, true);
  }

  // 牌坊广场与北岸前景的疏林，避免出生长镜头是一片空草
  for (let i = 0; i < 260; i++) {
    const x = -70 + random() * 200, z = -46 + random() * 62;
    if (park2InWater(x, z)) continue;
    if (!planting.treePlantable(x, z, 3.4)) continue;
    if (random() < .34) skipRetiredPalmPlacement();
    else if (random() < .5) plantGardenTree(planting, x, z, 2 + random() * 1.3, random() < .5 ? '#6f8a4e' : '#7d9455', trunkFootprint);
    else plantPark2Canopy(planting, x, z, 2.2 + random() * 2.4, trunkFootprint, true);
  }

  // 盘山主路外侧的近景林带：填补路面两侧 8–22 m 的空白草坡
  for (let d = 20; d < park2Path.length - 20; d += treeSpacing.nearRoad) {
    const f = courseFrame(park2Path, d);
    for (const s of [1, -1]) {
      if (random() < .45) continue;
      const off = park2WidthAt(d) * .5 + 7 + random() * 13;
      const x = f.p[0] + f.side[0] * off * s, z = f.p[2] + f.side[2] * off * s;
      if (!planting.treePlantable(x, z, 3)) continue;
      if (random() < .22) plantPark2Canopy(planting, x, z, 2.0 + random() * 1.6, trunkFootprint);
      else plantPark2Canopy(planting, x, z, 2.6 + random() * 3.0, trunkFootprint, true);
    }
  }

  // 山坡散生林：低多边形树冠覆盖空坡，顺带遮住陡坡三角面
  for (let i = 0; i < treeSpacing.forestSamples; i++) {
    const x = -30 + random() * 640, z = 16 + random() * 830;
    if (park2Height(x, z) < 2.4) continue;
    if (!planting.treePlantable(x, z, 3.2)) continue;
    plantPark2Canopy(planting, x, z, 2.4 + random() * 3.1, trunkFootprint);
  }
  plantPark2Lookouts(planting, trunkFootprint);
  plantPark2Shore(planting);
  plantPark2Understory(planting);
  // Add collision after planting so it cannot alter the seeded layout.
  campusFixtures.push(...trunks);

  // 桥栏止于水岸外，北桥头留出弯接路。
  emitCanalBridge({ rail: shunde2Road.bridgeRail, supports: shunde2Road.bridgeSupports }, {
    masonry, frameAt: d => courseFrame(park2BridgePath, d), heightAt: park2BridgeHeightAt,
    footprint(x, z, width, depth, yaw, top, base) {
      campusFixtures.push({
        ...campusFootprint(x, z, width, depth, yaw, top), base, kind: 'bridge-rail', name: names.bridge,
      });
    },
  });

  // 两座塔
  for (const [xy, palette] of [[park2Taiping, pagodaPalettes.taiping], [park2Qingyun, pagodaPalettes.qingyun]]) {
    const base = park2Height(xy[0], xy[1]);
    emitPagodaBase({ x: xy[0], z: xy[1], base }, { masonry });
    emitPagoda({ x: xy[0], z: xy[1], base: base + .72, floors: 7 }, { masonry, palette });
  }

  // 牌坊与旅行站
  const gateBase = park2Height(park2Gate[0], park2Gate[1]);
  emitParkGate({ x: park2Gate[0], z: park2Gate[1], yaw: 0, base: gateBase }, { masonry, campusFixtures, lamp: addLampSite });
  placeTravelSign(park2Gate[0] + 10, park2Gate[1] - 8.5, names.station, names.map, Math.PI / 2);
  // Check the final road and trunk layout. These low, traversable flowers
  // do not reserve tree sites or participate in collision placement.
  gateMeadow({
    groundAt: planting.groundAt,
    clear: (x,z,r) => !park2InWater(x,z) && !park2Paved(x,z,-r-.9) &&
      !park2Fixture(x,z,r+.32,park2Height(x,z)),
  }, foliage);
}

// ---- 导览图 ----
export function shunde2Chart(width, height, dpr, compact, event, focus, exploring, labelText = value => value,view={zoom:1,x:0,y:0},canvas=document.createElement('canvas')) {
  const ctx = resetChart(canvas, Math.floor(width*dpr), Math.floor(height*dpr));
  if (!ctx) return null;
  ctx.scale(dpr, dpr);
  const pad = compact ? 8 : 24;
  const { minX, maxX, minZ, maxZ } = park2Bounds;
  const cx = (minX + maxX) / 2, cz = (minZ + maxZ) / 2;
  const midX=width*(view.zoom/2+view.x),midY=height*(view.zoom/2+view.y);
  const k = view.zoom*Math.min((width - 2 * pad) / (maxX - minX + 18), (height - 2 * pad) / (maxZ - minZ + 18));
  const project = ([x, , z]) => [midX + (x - cx) * k, midY + (z - cz) * k];
  const unproject = (x, y) => [(x - midX) / k + cx, (y - midY) / k + cz];
  ctx.fillStyle = '#304f40'; ctx.fillRect(0, 0, width, height);

  ctx.fillStyle = '#477e77';
  for (const poly of [park2LakePoly, park2CanalPoly]) {
    ctx.beginPath();
    poly.forEach((p, i) => {
      const [sx, sy] = project([p[0], 0, p[1]]);
      if (i === 0) ctx.moveTo(sx, sy); else ctx.lineTo(sx, sy);
    });
    ctx.closePath(); ctx.fill();
  }

  for (const roadPath of park2RidingPaths) {
    const lane = park2LocalRoads.find(({ path }) => path === roadPath);
    const gravel = roadPath === park2WestWalk || lane?.kind === 'gravel';
    ctx.strokeStyle = gravel ? shunde2Road.footpath : '#e2d5ab';
    ctx.lineWidth = (compact ? 1.7 : 3.4) * (gravel ? .65 : lane ? .8 : 1);
    ctx.beginPath();
    ctx.moveTo(...project(roadPath.rows[0].p));
    for (const r of roadPath.rows) ctx.lineTo(...project(r.p));
    ctx.stroke();
  }
  ctx.strokeStyle = shunde2Road.gravel;
  ctx.beginPath();
  ctx.moveTo(...project(along(park2Path, gravelStart)));
  for (let d = gravelStart + 3; d < gravelEnd; d += 3) ctx.lineTo(...project(along(park2Path, d)));
  ctx.lineTo(...project(along(park2Path, gravelEnd)));
  ctx.stroke();

  if (event && (!exploring || focus)) {
    ctx.strokeStyle = '#fff0b0'; ctx.lineWidth = compact ? 2 : 4.4;
    ctx.beginPath(); ctx.moveTo(...project(along(event.path, 0)));
    for (let d = 6; d <= event.length; d += 6) ctx.lineTo(...project(along(event.path, d)));
    ctx.stroke();
  }

  const [px, py] = project([park2Gate[0], 0, park2Gate[1]]);
  ctx.beginPath(); ctx.arc(px, py, compact ? 3 : 5, 0, TAU);
  ctx.fillStyle = '#ffe066'; ctx.fill();

  const landmark = shunde2LakeSculpture;
  const [lx, ly] = project([landmark.x, 0, landmark.z]);
  ctx.beginPath(); ctx.arc(lx, ly, compact ? 2 : 3, 0, TAU);
  ctx.fillStyle = '#e9bb7b'; ctx.fill();

  if (!compact) {
    ctx.font = 'bold 12px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#eafaec';
    const neighborhoods = shunde2Neighborhoods.map(({ name, label }) => [...label, name]);
    for (const [x, z, label] of [[...park2Gate, names.station], [...park2Qingyun, names.lakeTower],
      [...park2Taiping, names.ridgeTower], [...park2Bridge, names.bridge], [...park2LakeCenter, names.lake],
      [365, -25, names.neighborhood], [landmark.x, landmark.z + 29, landmark.name], ...neighborhoods]) {
      const [sx, sy] = project([x, 0, z]);
      ctx.fillText(labelText(label), sx, sy - 9);
    }
  }
  return { canvas, width, height, dpr, event, focus, exploring, project, unproject };
}

registerCampus('shunde2', {
  groundCover: groundCover.lake,
  // Margin groves include trunks outside the seeded micro-landscape list.
  // Merge their shade by minimum coverage without consuming a placement draw.
  *groundCoverTrees() {
    yield* treeSites;
    for (const lot of campusFixtures) {
      if (lot.kind === 'tree-trunk') yield { x: lot.x, z: lot.z, r: (lot.height - lot.base) * groundCover.lake.trunkScale };
    }
  },
  visualSolids: true,
  buildScene: buildShunde2World,
  prepareScene: preparePark2Surfaces,
  buildNetwork: buildShunde2Network,
  getSeedRoutes: () => shunde2SeedRoutes,
  pitchRemoteRiders: true,
  getCourses: getShunde2Courses,
  getReplayPaths: () => park2RidingPaths,
  roadsideHalfWidth: (path, d) => path === park2Path ? park2WidthAt(d) / 2 : path === park2BridgePath ? park2BridgeHalfWidthAt(d) : path.width,
  getSpawnPoints: () => shunde2SpawnPoints,
  chart: (width, height, dpr, compact, event, focused, exploring, _cityView, translate, view,canvas) =>
    shunde2Chart(width, height, dpr, compact, event, focused, exploring, translate,view,canvas),
  localRoadNameAt: shunde2LocalRoadNameAt,
  roadLabel: names.map,
  parkPath: park2Path,
  timingSpan: (frame) => ({ half: park2Width(frame.p[0], frame.p[2]) - .24 }),
  safeToRide: (x, z, _exploring, skipHazard, scene) => park2Rideable(x, z, skipHazard, scene),
  surfaceAt: (x, z) => park2FirmSurface(x, z),
  surfaceKindAt: (x, z) => park2SurfaceKind(x, z),
  detailAt(x,z,kind) {
    if (kind !== 'gravel') return;
    const main = nearestOnPath(park2Path, park2Segments, x, z);
    if (!main || main.distance < gravelStart || main.distance >= gravelEnd) return;
    const fraction = main.gap / (park2WidthAt(main.distance) * .5);
    if (fraction >= .81 && fraction <= 1) return 'shoulder';
  },
  inBounds: park2WithinBounds,
  buildingAt: park2Fixture,
  rideElevation: (x, z) => park2Height(x, z),
  riderGrade: (position, heading) => {
    const [x, , z] = position, dx = .5 * Math.cos(heading), dz = .5 * Math.sin(heading);
    return park2Height(x + dx, z + dz) - park2Height(x - dx, z - dz);
  },
  waterHazardAt: (x, z) => park2InWater(x, z),
  cliffHazardAt: park2DropOff,
  nearestSafeRoad: (x, z) => park2NearestRoad(x, z),
  raiseMesh: (shape) => {
    const v = shape.vertices;
    for (let i = 0; i < v.length; i += 11) v[i + 1] += park2Height(v[i], v[i + 2]);
  },
  getReflectionBounds: () => park2ReflectionBounds,
});

// ---- 赛道（4 条模块化赛道） ----
export let shunde2LakeCourse, shunde2ClimbCourse, shunde2DescentCourse, shunde2GrandCourse, shunde2Courses;
export { shunde2LakeCourse as park2Course };
function getShunde2Courses() {
  if (!shunde2Courses) {
    ({
      lakeCourse: shunde2LakeCourse,
      climbCourse: shunde2ClimbCourse,
      descentCourse: shunde2DescentCourse,
      grandCourse: shunde2GrandCourse,
      shunde2Courses,
    } = createShunde2Courses({ park2BridgePath, park2Height }));
  }
  return shunde2Courses;
}
if (!isSurfaceWorker()) getShunde2Courses();

// 自由骑行出生点。
export const shunde2SpawnPoints = [
  { name: names.station, position: [park2Gate[0], park2Height(park2Gate[0], park2Gate[1]) + ROAD_Y, park2Gate[1]], heading: Math.PI },
  { name: names.bridge, position: [park2Bridge[0], park2Height(park2Bridge[0], park2Bridge[1]) + ROAD_Y, park2Bridge[1]], heading: Math.PI / 2 },
  { name: names.climbFork, ...spawnAt(366.8, 227.5) },
  { name: names.midpoint, ...spawnAt(349, 556) },
];
shunde2CampusInfo.spawnPoints = shunde2SpawnPoints;
