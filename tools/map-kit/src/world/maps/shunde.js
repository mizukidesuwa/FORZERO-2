import { signCanvas } from '../../core/canvas.js';
import {
  ROAD_Y, TAU, UP, WATER_Y, rgb, clamp, cross, lerpPoint, mix, normalize, random, range, scale, subtract,
} from '../../core/math.js';
import { Shape } from '../../core/shape.js';
import { worldState } from '../../core/state.js';
import { treeBlocks } from '../collision-index.js';
import {
  addLampSite, bench, campusFixtures, cityVehicles, closeToBlock, courseFrame, emitTerrain, foliage,
  masonry, nearestPathSpot, offsetVertex, palm, pavement, placeTravelSign, plate, road,
  scenery, signs, street, streetCell, streetGapSquared, treeSites, water,
} from '../geometry.js';
import { registerCampus } from '../registry.js';
import { cacheLastElevation } from '../query.js';
import { emitShundeGateDetails } from '../assets/campus-v220.js';
import { emitTrailPost } from '../assets/street-furniture.js';
import { emitParkShuttleVehicle } from '../assets/traffic-vehicles.js';
import {
  emitAzaleaBed, emitDeciduous, emitLakeGarden, emitMountainTree, emitPagoda, emitParkBackdropBuilding,
  emitReedClump, emitWaterBasin, pagodaPalettes,
} from '../assets/index.js';
import { shundeGateDetailStyle, shundeLakeStyle, shundeSummitStyle } from '../../data/map-assets.js';

import { buildGuihaiGallery, buildOrchidIsland, islandTop, onGardenPath } from './shunde/gardens.js';
import { lakeApproach } from './shunde-lotus.js';
import { orchidIsland, orchidIslandRim } from './shunde/layout.js';
import { buildSummitTerrace, onSummitTerrace, summitCenter, summitGroundWeight } from './shunde/overlook.js';
import { createShundeCourses, parkStops } from './shunde/courses.js';
import {
  mountainDown, mountainIndex, mountainRoadByPath, mountainRoads, mountainUp, parkBounds,
  parkHills, parkNodes, parkPath, parkPavilion, parkSegments, parkSpline, parkTower,
  pavilionDeckY, pavilionRim, pavilionWalk, pavilionWalkIndex, shundeCampusInfo, shundeHighRiskShortcuts,
} from './shunde/layout.js';

export {
  mountainDown, mountainIndex, mountainRoadByPath, mountainRoads, mountainUp, parkBounds,
  parkHills, parkNodes, parkPath, parkPavilion, parkSegments, parkSpline, parkTower,
  pavilionDeckY, pavilionRim, pavilionWalk, pavilionWalkIndex, shundeCampusInfo, shundeHighRiskShortcuts, parkStops,
};

export function bridgeAxis(x, z) { return (x - 153) * .6 - (z - 186) * .8; }
export function onBridgeAxis(x, z) { return Math.abs((x - 153) * .8 + (z - 186) * .6) < 8; }
export function parkBridgeHeight(x, z) {
  if (!onBridgeAxis(x, z)) return 0;
  const a = Math.abs(bridgeAxis(x, z));
  if (a >= 42) return 0;
  return .86 * (1 + Math.cos(Math.PI * a / 42));
}
export function pavilionWalkY(distance) {
  const t = clamp((distance - 5.5) / 32, 0, 1);
  return mix(ROAD_Y, pavilionDeckY, t * t * (3 - 2 * t));
}
export function parkPavilionDeck(x, z) {
  if (x < parkPavilion[0] - 6.3 || x > parkNodes[30][0] + pavilionWalk.width ||
      z < parkNodes[30][1] - pavilionWalk.width || z > parkPavilion[1] + 6.3) return null;
  if (Math.abs(x - parkPavilion[0]) <= 6.3 && Math.abs(z - parkPavilion[1]) <= 6.3 && pointInPoly2D(x, z, pavilionRim)) return pavilionDeckY;
  let distance = null, best = pavilionWalk.width ** 2;
  for (const { x: ax, z: az, dx, dz, ratio, row } of pavilionWalkIndex.get(streetCell(x, z)) ?? []) {
    const tx = x - ax, tz = z - az, t = clamp((tx * dx + tz * dz) * ratio, 0, 1);
    const gap = (tx - dx * t) ** 2 + (tz - dz * t) ** 2;
    if (gap > best) continue;
    best = gap;
    distance = mix(pavilionWalk.rows[row - 1].distance, pavilionWalk.rows[row].distance, t);
  }
  return distance === null ? null : pavilionWalkY(distance);
}
function onOrchidIsland(x, z) {
  return Math.abs(x - orchidIsland[0]) < 13 && Math.abs(z - orchidIsland[1]) < 9 && pointInPoly2D(x, z, orchidIslandRim);
}
export const parkHeight = cacheLastElevation((x, z) => {
  if (onOrchidIsland(x, z)) return islandTop;
  const deck = parkPavilionDeck(x, z);
  return deck === null ? parkBridgeHeight(x, z) + mountainHeight(x, z) : deck - ROAD_Y;
});
export function parkWidth(x, z) {
  if (onBridgeAxis(x, z)) return 3.35 + .8 * clamp((Math.abs(bridgeAxis(x, z)) - 36) / 13, 0, 1);
  return 4.15 - 1.13 * Math.max(0, 1 - Math.abs(z - 166) / 44) * clamp((-x - 80) / 45, 0, 1);
}
export function parkPaved(x, z, margin = 0) {
  if (Math.abs(x) <= 21 - margin && Math.abs(z) <= 26 - margin) return true;
  const width = parkWidth(x, z) - margin;
  return parkSegments.get(streetCell(x, z))?.some(seg => streetGapSquared(seg, x, z) <= width * width) ?? false;
}
export function parkFixture(x, z, margin, y, scene = worldState) {
  const obs = scene.ridingObstacles;
  const candidates = obs?.region === 'shunde' ? obs.buildings.get(streetCell(x, z)) : null;
  return candidates?.find(({ part }) => y < part.height && closeToBlock(x, z, part, part.collisionPadding ?? margin))?.lot;
}
export function pointInPoly2D(x, z, poly) {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const xi = poly[i][0], zi = poly[i][1], xj = poly[j][0], zj = poly[j][1];
    if (((zi > z) !== (zj > z)) && (x < (xj - xi) * (z - zi) / (zj - zi) + xi)) inside = !inside;
  }
  return inside;
}
export function parkBridgeSide(x, z) { return (x - 153) * .8 + (z - 186) * .6; }
export function parkBridgeRailBlocked(x, z) {
  const along = Math.abs(bridgeAxis(x, z)), side = Math.abs(parkBridgeSide(x, z));
  return along < 36.5 && side >= 3.01 && side <= 4.35 && !parkPaved(x, z, .34);
}
export function parkInWater(x, z) {
  if (onOrchidIsland(x, z)) return false;
  const along = bridgeAxis(x, z), side = parkBridgeSide(x, z);
  if (Math.abs(along) < 40 && Math.abs(side) < 3.05) return false;
  if (parkPaved(x, z, .05)) return false;
  if (parkPavilionDeck(x, z) !== null) return false;
  if (x >= parkWaterBounds.minX && x <= parkWaterBounds.maxX && z >= parkWaterBounds.minZ && z <= parkWaterBounds.maxZ && pointInPoly2D(x, z, parkWaterPoly)) return true;
  if (Math.abs(along) < 39 && side > 3.1) {
    const crossing = clamp((39 - Math.abs(along)) / 9, 0, 1);
    const outerWater = 3.5 + crossing * (44 + 28 * Math.cos(along * .052) + 8 * Math.sin(along * .094));
    if (side < outerWater) return true;
  }
  return false;
}
export function parkMountainDropOff(x, z, prevY = null) {
  const h = parkHeight(x, z), elev = prevY !== null ? Math.max(prevY, h) : h;
  if (elev <= 2.4 || onSummitTerrace(x, z)) return false;
  if (parkPaved(x, z, -.5)) return false;
  if (parkPavilionDeck(x, z) !== null) return false;
  const near = mountainRoadAt(x, z);
  if (near && near.gap <= near.lane.path.width + 4.2) return false;
  const sc = shundeShortcutSample(x, z);
  if (sc && sc.gap <= sc.cut.width * .5 + 3.5) return false;
  return true;
}
const rejoinPaths = [parkPath, mountainUp, mountainDown];
export function parkNearestRoad(x, z) {
  return nearestPathSpot(rejoinPaths, x, z, parkHeight);
}
export function parkSurfaceKind(x, z) {
  if (parkPaved(x, z) || parkPavilionDeck(x, z) !== null || onSummitTerrace(x, z) || onGardenPath(x, z)) return 'paved';
  const branch = mountainRoadAt(x, z);
  if (branch && branch.gap <= branch.lane.path.width) return mountainIsGravel(branch.lane, branch.distance) ? 'gravel' : 'paved';
  const sc = shundeShortcutAt(x, z);
  if (sc) return sc.firm ? 'paved' : 'gravel';
  return 'grass';
}
export function parkRideable(x, z, skipHazard = false, scene = worldState) {
  if (x < -185 || x > 505 || z < -76 || z > 332) return false;
  if (parkBridgeRailBlocked(x, z)) return false;
  if (!skipHazard && parkInWater(x, z)) return false;
  if (!skipHazard && parkMountainDropOff(x, z)) return false;
  if (parkFixture(x, z, .28, parkHeight(x, z), scene)) return false;
  if (treeBlocks(x, z, .28, scene)) return false;
  if (parkPaved(x, z, .1)) return true;
  const branch = mountainRoadAt(x, z, true);
  if (branch && branch.gap <= branch.lane.path.width) return true;
  if (shundeShortcutAt(x, z)) return true;
  if (((x - parkTower[0]) / 21) ** 2 + ((z - parkTower[1]) / 19) ** 2 < 1) return false;
  for (const [hx, hz, rx, rz] of parkHills) {
    if (((x - hx) / (rx * .88)) ** 2 + ((z - hz) / (rz * .88)) ** 2 < 1) return false;
  }
  return true;
}
export function parkFirmSurface(x, z) {
  return parkSurfaceKind(x, z) === 'paved';
}

function parkRideLocation(x, z, landmarkAt) {
  if (onGardenPath(x, z)) return { roadName: '桂海芳丛游廊' };
  if (onSummitTerrace(x, z)) return { roadName: '神步山观景台' };
  if (parkPavilionDeck(x, z) !== null && !parkPaved(x, z)) return { roadName: '湖心亭', surface: 'plank' };
  const shortcut = shundeShortcutAt(x, z);
  if (shortcut) return { roadName: shortcut.name };
  const branch = mountainRoadAt(x, z, true);
  if (branch && branch.gap <= branch.lane.path.width + 2.5) {
    return { roadName: branch.lane.path === mountainUp ? '神步山上山道' : '神步山下山道' };
  }
  if (Math.abs(bridgeAxis(x, z)) < 40 && Math.abs(parkBridgeSide(x, z)) < 6) return { roadName: '九孔伏波桥' };
  return { roadName: landmarkAt('shunde', x, z, 42) ?? (parkPaved(x, z, -2) ? '青云湖环线' : '顺峰山公园') };
}

registerCampus('shunde', {
  buildScene: buildParkWorld,
  rideLocationAt: parkRideLocation,
  pitchRemoteRiders: true,
  getCourses: () => shundeCourses,
  getReplayPaths: () => [parkPath, ...mountainRoads.map(road => road.path), pavilionWalk],
  parkPath,
  timingSpan: (frame) => ({ half: parkWidth(frame.p[0], frame.p[2]) - .24 }),
  safeToRide: (x, z, _exploring, skipHazard, scene) => parkRideable(x, z, skipHazard, scene),
  surfaceAt: (x, z) => parkFirmSurface(x, z),
  surfaceKindAt: (x, z) => parkSurfaceKind(x, z),
  detailAt(x,z,kind) {
    if (kind === 'paved' && (onSummitTerrace(x,z) || onGardenPath(x,z))) return 'tiles';
    if (kind !== 'gravel') return;
    const cut = shundeShortcutAt(x,z);
    if (cut && !cut.firm) return 'shoulder';
  },
  buildingAt: parkFixture,
  rideElevation: (x, z) => parkHeight(x, z),
  riderGrade: (position, heading) => {
    const [x, , z] = position, dx = .5 * Math.cos(heading), dz = .5 * Math.sin(heading);
    return parkHeight(x + dx, z + dz) - parkHeight(x - dx, z - dz);
  },
  waterHazardAt: (x, z) => parkInWater(x, z),
  getRejoinPaths: () => rejoinPaths,
  nearestSafeRoad: parkNearestRoad,
  cliffHazardAt: (x, z, y) => parkMountainDropOff(x, z, y),
  raiseMesh: (shape) => {
    const v = shape.vertices;
    for (let i = 0; i < v.length; i += 11) v[i + 1] += parkHeight(v[i], v[i + 2]);
  },
  getReflectionBounds: () => parkReflectionBounds,
});

/** Three paired bays with suspended stone pendants and a swept tile ridge. */
export function parkGateModel() {
  const stone = '#bda990', trim = '#efdbb3', roof = '#9e482b', beam = '#7e4534';
  for (const z of [-19, -7, 7, 19]) for (const x of [-1.8, 1.8]) {
    const h = Math.abs(z) === 7 ? 14.3 : 10.7;
    masonry.box([x, .22, z], [1.75, .44, 1.75], stone);
    masonry.box([x, .62, z], [1.44, .36, 1.44], trim);
    masonry.tube([x, .8, z], [x, h, z], .66, .57, trim, 10, false);
    masonry.tube([x, .8, z], [x, 1.28, z], .75, .61, '#ae9a7e', 8, false);
    masonry.tube([x, h-2.1, z], [x, h-1.47, z], .59, .94, stone, 8, false);
    masonry.box([x,h-1.44,z],[1.48,.29,1.48],beam);
    campusFixtures.push({ name: '牌坊石柱', x, z, w: 1.0, depth: 1.0, height: h, c: 1, s: 0, obstacleMargin: .04, collisionPadding: .04 });
  }
  for (const [z, w, h] of [[-13, 12, 9.2], [0, 14, 13.2], [13, 12, 9.2]]) {
    masonry.box([0, h + .35, z], [5.2, .30, w + 1.12], beam);
    for (const end of [-1,1]) {
      const edge = z + end * (w / 2 + .68);
      masonry.tube([0,h+2.51,edge],[0,h+3.47,edge + end * .61],.27,.10,'#b78a4e',6);
    }
    for (const x of [-1.8, 1.8]) {
      masonry.box([x, h - .35, z], [.98, 1.45, w], stone);
      masonry.box([x, h - 1.24, z], [1.22, .28, w + .45], trim);
      for (let i = -2; i <= 2; i++) {
        const u = z + i * w / 5.4;
        masonry.box([x, h + .5, u], [1.88, .32, .48], trim);
        masonry.box([x, h + .22, u], [1.51, .34, .35], stone);
        if (i === 0) continue;
        masonry.tube([x, h - 2.32, u], [x, h - 1.26, u], .15, .26, trim, 8);
        masonry.tube([x, h - 2.08, u], [x, h - 1.94, u], .24, .24, stone, 8);
      }
      for (const end of [-1, 1]) {
        const edge = z + end * (w / 2 - .54);
        masonry.tube([x, h - 2.8, edge], [x, h - 1.18, edge - end * 1.58], .20, .30, stone, 8);
      }
    }
    for (const side of [-1, 1]) {
      for (let i = 0; i < 8; i++) {
        const tile = (j, x, rise) => {
          const t = side * (j / 4 - 1);
          return [side*x, h + rise + t**4 * .29 * x, z + t * (w / 2 + .48 + x * .34)];
        };
        const profile = [[.18,2.45],[1.82,1.11],[3.24,.71],[3.24,.50],[2.31,.33]];
        for (let j = 1; j < profile.length; j++) {
          const a = tile(i, ...profile[j-1]), b = tile(i+1, ...profile[j-1]), d = tile(i, ...profile[j]);
          const color = j === 4 ? beam : j === 3 ? '#d5974a' : i % 2 ? roof : '#b7673f';
          masonry.quad(a,b,tile(i+1,...profile[j]),d,color,normalize(cross(subtract(b,a),subtract(d,a))));
        }
      }
    }
    masonry.box([0, h + 2.61, z], [.46, .39, w + 1.9], trim);
  }
  const inscription = signCanvas(512, 90, (ctx, w, h) => {
    ctx.fillStyle = '#994c34'; ctx.fillRect(0, 0, w, h); ctx.textAlign = 'center'; ctx.fillStyle = '#f0cf77';
    ctx.font = 'bold 62px serif'; ctx.fillText('顺 峰 山 公 园', w / 2, 68);
  });
  for (const side of [-1, 1]) plate(inscription, [side * 2.32, 12.8, 0], 6, 1.08, side * Math.PI / 2);
}

export function bridgePoint(t, side, y) { return [153 + t * .6 + side * .8, y, 186 - t * .8 + side * .6]; }

export function parkBridge() {
  for (const side of [-1, 1]) {
    const v = (t, y) => bridgePoint(t, side * 3.35, y);
    for (let span = 0; span < 9; span++) {
      const start = -27 + span * 6;
      for (let i = 0; i < 10; i++) {
        const sec = j => {
          const t = start + j * .6, [x, , z] = v(t, 0), top = parkHeight(x, z) + .035;
          return [v(t, -.40 + Math.sin(j * Math.PI / 10) * (top + .18)), v(t, top)];
        };
        const [a, b] = sec(i), [c, d] = sec(i + 1);
        const n = [.8 * side, 0, .6 * side];
        const edge = q => [q[0]+n[0]*.04, q[1], q[2]+n[2]*.04];
        const trim = q => [q[0]+n[0]*.04, q[1]+.19, q[2]+n[2]*.04];
        masonry.quad(a, c, d, b, '#988f7e', n);
        masonry.quad(edge(a),edge(c),trim(c),trim(a),i%2 ? '#d9ccb2' : '#bfb59e',n);
        const inner = q => [q[0]-n[0]*3.35, q[1], q[2]-n[2]*3.35];
        masonry.quad(a,c,inner(c),inner(a),'#756e63',[0,-1,0]);
      }
    }
    for (let t = -36; t <= 36; t += 3) {
      const [x, , z] = v(t, 0), y = parkHeight(x, z);
      masonry.box([x, y + .52, z], [.32, 1.08, .32], '#d2ceba', Math.atan2(.8,.6));
      masonry.tube(v(t,y+1.06),v(t,y+1.24),.25,.10,'#b9ad95',4);
      if (t === 36) break;
      const next = v(t + 3, 0), h = parkHeight(next[0], next[2]);
      for (const level of [.36, .85]) masonry.tube(v(t, y + level), v(t + 3, h + level), .10, .10, '#d5d0bf', 5, false);
    }
  }
}

export function lakePavilion(x, z) {
  const rimPoint = ([px, pz], y) => [px, y, pz];
  for (let i = 0; i < pavilionRim.length; i++) {
    const a = pavilionRim[i], b = pavilionRim[(i + 1) % pavilionRim.length];
    masonry.triangle([x, pavilionDeckY, z], rimPoint(b, pavilionDeckY), rimPoint(a, pavilionDeckY), '#d4caba');
    masonry.quad(rimPoint(a, 1.3), rimPoint(b, 1.3), rimPoint(b, pavilionDeckY), rimPoint(a, pavilionDeckY), '#ac9a7e');
  }
  masonry.tube([x, -.28, z], [x, 1.3, z], 4.8, 5.4, '#a9967b', 8);
  for (let k = 0; k < 8; k++) {
    const a = k * Math.PI / 4, dx = 4.4 * Math.cos(a), dz = 4.4 * Math.sin(a);
    const px = x + dx, pz = z + dz;
    masonry.tube([px, pavilionDeckY, pz], [px, 5.9, pz], .24, .23, '#964d3b', 8);
    campusFixtures.push({ name: '湖心亭柱', x: px, z: pz, w: .48, depth: .48, height: 5.9, c: 1, s: 0 });
  }
  for (const [y, r, ridge] of [[5.8,6.5,2.64],[7.65,4.35,.23]]) {
    const point = (i, radius, h) => [x + radius*Math.cos(i*Math.PI/8), y+h, z + radius*Math.sin(i*Math.PI/8)];
    masonry.tube(point(0,0,0),point(0,0,.23),r*.84,r*.84,'#814838',8);
    for(let i=0;i<16;i++) {
      const rim = k => point(k, k%2 ? r*.9 : r, k%2 ? .16 : .69);
      const a = rim(i), b = rim(i+1), c = point(i+1,ridge,2.1), d = point(i,ridge,2.1);
      const low = p => [p[0],p[1]-.16,p[2]];
      masonry.quad(a,d,c,b,'#3f6e65',normalize(cross(subtract(d,a),subtract(b,a))));
      masonry.quad(a,b,low(b),low(a),'#dcac52',normalize([a[0]-x,0,a[2]-z]));
      masonry.quad(low(b),point(i+1,r*.79,.11),point(i,r*.79,.11),low(a),'#87513d',[0,-1,0]);
      if (i%2===0) masonry.tube(a,d,.09,.05,'#9da677',5,false);
    }
  }
  masonry.tube([x,9.65,z],[x,10.57,z],.29,.06,'#ba914e',8);
}

export function buildPavilionWalk() {
  const w = pavilionWalk.width, step = 1.25;
  const shoreEnd = pavilionWalk.length - 4.95;
  let previous = courseFrame(pavilionWalk, 0);
  for (let i = 1; i <= Math.ceil(shoreEnd / step); i++) {
    const distance = Math.min(i * step, shoreEnd), f = courseFrame(pavilionWalk, distance);
    const a = pavilionWalkY(Math.min((i - 1) * step, shoreEnd)) + .004, b = pavilionWalkY(distance) + .004;
    const span = (inner, outer, color) => pavement.quad(offsetVertex(previous, inner, a), offsetVertex(f, inner, b),
      offsetVertex(f, outer, b), offsetVertex(previous, outer, a), color);
    span(-w + .10, w - .10, i % 2 ? '#a3825e' : '#9b7955');
    span(-w, -w + .10, '#d3ba8c');
    span(w - .10, w, '#d3ba8c');
    if (i % 4 === 0 && distance > 6) {
      for (const side of [-.92, .92]) {
        const [x, , z] = offsetVertex(f, side, b);
        masonry.box([x, (b - .3) / 2, z], [.19, b + .3, .19], '#705d4a');
      }
    }
    previous = f;
  }
}

export const parkFrames = Array.from({ length: Math.ceil(parkPath.length / 1.8) + 1 }, (_, i) =>
  courseFrame(parkPath, Math.min(parkPath.length, i * 1.8), true));

export function parkEdges(frame) {
  const [x, , z] = frame.p, w = parkWidth(x, z), y = parkBridgeHeight(x, z);
  const alongBridge = bridgeAxis(x, z);
  const crossing = onBridgeAxis(x, z) ? clamp((39 - Math.abs(alongBridge)) / 9, 0, 1) : 0;
  const outerWater = 3.5 + crossing * (44 + 28 * Math.cos(alongBridge * .052) + 8 * Math.sin(alongBridge * .094));
  const inner = w + 2.3 + Math.max(0, 1 - Math.hypot(x, z) / 78) * 26;
  return {
    left: offsetVertex(frame, -w, y + ROAD_Y), right: offsetVertex(frame, w, y + ROAD_Y),
    bank: offsetVertex(frame, -inner, WATER_Y), crossing, outerWater,
  };
}
export const parkEdgesList = parkFrames.map(parkEdges);
export const parkWaterPoly = parkEdgesList.filter((_, i) => i % 2 === 0).map(e => [e.bank[0], e.bank[2]]);
export const parkWaterBounds = (() => {
  let minX = Infinity, maxX = -Infinity, minZ = Infinity, maxZ = -Infinity;
  for (const [x, z] of parkWaterPoly) { if (x < minX) minX = x; if (x > maxX) maxX = x; if (z < minZ) minZ = z; if (z > maxZ) maxZ = z; }
  return { minX, maxX, minZ, maxZ };
})();
export const parkReflectionBounds = (() => {
  const cells = new Map(), step = 28, center = [-7, WATER_Y, 168];
  const mark = (x, z) => {
    const key = Math.floor(x / step) * 4096 + Math.floor(z / step);
    let b = cells.get(key);
    if (!b) cells.set(key, b = { minX: x, maxX: x, minZ: z, maxZ: z });
    else { b.minX = Math.min(b.minX, x); b.maxX = Math.max(b.maxX, x); b.minZ = Math.min(b.minZ, z); b.maxZ = Math.max(b.maxZ, z); }
  };
  for (let i = 1; i < parkFrames.length; i++) {
    const a = parkEdgesList[i - 1], b = parkEdgesList[i];
    for (const t of [.18, .42, .66, .86, .99]) {
      const pa = lerpPoint(center, a.bank, t), pb = lerpPoint(center, b.bank, t);
      mark(pa[0], pa[2]); mark(pb[0], pb[2]);
    }
    if (a.crossing > 0 || b.crossing > 0) {
      for (const t of [.05, .35, .65, .95]) {
        const ea = lerpPoint(a.bank, offsetVertex(parkFrames[i - 1], a.outerWater, WATER_Y), t);
        const eb = lerpPoint(b.bank, offsetVertex(parkFrames[i], b.outerWater, WATER_Y), t);
        mark(ea[0], ea[2]); mark(eb[0], eb[2]);
      }
    }
  }
  return Array.from(cells.values(), ({ minX, maxX, minZ, maxZ }) => ({
    x: (minX + maxX) / 2, z: (minZ + maxZ) / 2,
    low: [minX - .5, WATER_Y, minZ - .5], high: [maxX + .5, WATER_Y, maxZ + .5],
  }));
})();

// The stone edging shares vertices with the walk, including the slopes of
// the bridge. It uses part of the paving rather than a second raised kerb.
function parkWalkSection(a, b) {
  const al = lerpPoint(a.left, a.right, .037), ar = lerpPoint(a.right, a.left, .037);
  const bl = lerpPoint(b.left, b.right, .037), br = lerpPoint(b.right, b.left, .037);
  road.quad(a.left, b.left, bl, al, '#cbb99d');
  road.quad(al, bl, br, ar, '#aa9580');
  road.quad(ar, br, b.right, a.right, '#cbb99d');
}

// A buried skirt joins the meadow, with no underside to draw.
// Tilt the shoulder so adjacent plants overlap without a row of pointed tips.
function parkThicket(x, z, size, yaw) {
  const sides = 5, width = size * 1.71, height = size * (1.02 + .32 * Math.cos(7 * yaw));
  const top = foliage.vertex([x + .19 * width, height, z], UP, rgb('#809858'));
  for (let i = 0; i < sides; ++i) {
    const angle = i * TAU / sides + yaw, dx = Math.cos(angle), dz = Math.sin(angle);
    const radius = width * (1 + .15 * Math.cos(2 * angle - 2 * yaw));
    const rise = height * (.61 + .14 * dz);
    foliage.vertex([x + radius * dx, -.35, z + radius * dz], [dx, 0, dz], rgb('#385d4b'));
    foliage.vertex([x + .74 * radius * dx, rise, z + .74 * radius * dz],
      [.8 * dx, .6, .8 * dz], rgb(i % 2 ? '#52794c' : '#72934d'));
  }
  for (let i = 0; i < sides; ++i) {
    const a = top + 1 + 2*i, b = top + 1 + 2*((i+1)%sides);
    foliage.indices.push(a, a+1, b, b, a+1, b+1, top, b+1, a+1);
  }
}

// The smaller lobes overlap a full-size crown. Give them one equatorial
// ring, retaining both tips, the leaf palette and each cluster's placement.
// Leave the large crowns and the main silhouette at their original detail.
const parkLeaves = {
  ellipsoid(centre, radii, color, sides, bands, roll, yaw) {
    const small = bands === 3 && radii[0] * radii[1] * radii[2] <= 3;
    foliage.ellipsoid(centre, radii, color, sides, small ? 2 : bands, roll, yaw);
  },
};
function lakeTree(x, z, size, variant = 0) {
  emitDeciduous({ x, z, size, variant }, { scenery, foliage: parkLeaves, treeSites, range });
}

export function buildParkWorld() {
  emitTerrain(terrain => {
    terrain.quad([-850, -.18, -620], [850, -.18, -620], [850, -.18, 900], [-850, -.18, 900], '#96aa73');
  });
  const { foamUv, deepUv } = shundeLakeStyle;
  const opening = (x,z) => Math.abs(parkBridgeSide(x,z)) < 10 ? clamp((39-Math.abs(bridgeAxis(x,z))) / 9, 0, 1) : 0;
  emitWaterBasin({bank:parkWaterPoly, ...shundeLakeStyle}, {water, opening});
  const lakeTint = rgb('#6caa99');
  for (let i = 1; i < parkFrames.length; i++) {
    const a = parkEdgesList[i - 1], b = parkEdgesList[i];
    parkWalkSection(a, b);
    const rim = (p) => [p[0], -.003, p[2]];
    if (a.crossing < .99 || b.crossing < .99) pavement.quad(rim(a.left), rim(b.left), b.bank, a.bank, '#849b6e');
    if (a.crossing > 0 || b.crossing > 0) {
      const extent = (f, e) => offsetVertex(f, e.outerWater, WATER_Y);
      const channel = p => water.vertex(p, UP, lakeTint, mix(foamUv,deepUv,opening(p[0],p[2])), 0);
      const start = channel(a.bank);
      channel(b.bank);
      water.vertex(extent(parkFrames[i], b), UP, lakeTint, foamUv, 0);
      water.vertex(extent(parkFrames[i - 1], a), UP, lakeTint, foamUv, 0);
      water.indices.push(start, start + 1, start + 2, start, start + 2, start + 3);
    }
  }
  pavement.quad([-21, .027, -26], [21, .027, -26], [21, .027, 26], [-21, .027, 26], '#c8bcaa');
  // Plant at sheltered coves. Keep the gate sightline and both crossings open.
  for (const index of [4, 8, 12, 16, 29, 31]) {
    const station = parkPath.rows[index * 24].distance;
    const bank = (a,depth) => {
      const f = courseFrame(parkPath,station+a*19);
      const [x,,z] = parkEdges(f).bank;
      return [x-f.side[0]*(depth+1.2),WATER_Y,z-f.side[2]*(depth+1.2)];
    };
    const [x,,z] = bank(0,1);
    if (parkInWater(x,z)) emitLakeGarden({bank,index,angle:0},{scenery});
    for (const shift of [-3.2, -1.1, .7, 3.1]) {
      const frame = courseFrame(parkPath, station + shift);
      const { bank } = parkEdges(frame);
      const x = bank[0] - frame.side[0] * .4, z = bank[2] - frame.side[2] * .4;
      if (parkInWater(x, z)) emitReedClump({ x, y: WATER_Y - .12, z, yaw: station + shift }, { foliage });
    }
  }
  parkGateModel();
  emitShundeGateDetails({ center: [0, 0], style: shundeGateDetailStyle }, { pavement, scenery, lamp: addLampSite });
  parkBridge();
  const [tx, tz] = parkTower;
  scenery.ellipsoid([tx, -1, tz], [26, 14, 23], '#678553', 18, 8);
  emitPagoda({x:tx,z:tz,base:12.9,floors:7}, {masonry,palette:pagodaPalettes.qingyun});
  buildPavilionWalk();
  lakePavilion(...parkPavilion);
  for (const [x, z, rx, rz, h] of parkHills) {
    scenery.ellipsoid([x, -3, z], [rx, h, rz], '#738e63', 12, 6);
    const toParkX = 120 - x, toParkZ = 120 - z, toParkLen = Math.hypot(toParkX, toParkZ) || 1;
    for (let k = 0; k < 54; k++) {
      const angle = random() * TAU, r = Math.sqrt(random()) * .98, w = 4 + random() * 3, hh = 3 + random() * 2;
      const ca = Math.cos(angle), sa = Math.sin(angle);
      // Thin the distant crowns after drawing their positions so the rest
      // of the park keeps the original random sequence and tree colliders.
      if (k % 3 === 2 || r > .28 && (ca * toParkX + sa * toParkZ) / toParkLen < -.18) continue;
      const cx = x + ca * r * rx, cz = z + sa * r * rz, cy = -3 + h * Math.sqrt(1 - r * r);
      foliage.ellipsoid([cx, cy, cz], [w, hh, 5.4], k % 2 ? '#65855c' : '#779263', 5, 3);
    }
  }
  for (let i = 0; i < 36; i++) {
    const x = -280 + i * 14 + random() * 7, z = -93 - random() * 58, h = 9 + random() * 23;
    const w = 6 + random() * 7;
    emitParkBackdropBuilding({x,z,width:w,depth:9,height:h,color:i % 3 ? '#b7bab0' : '#aca998'}, {scenery});
  }
  for (let i = 0; i < 165; i++) {
    const a = TAU * i / 165, r = 1 + random() * .18;
    const x = 5 + Math.cos(a) * 218 * r, z = 148 + Math.sin(a) * 211 * r;
    const s = 3 + random() * 3;
    const branch = mountainRoadAt(x, z);
    if (!branch || branch.gap > branch.lane.path.width + 7)
      parkThicket(x, z, s, a);
  }
  buildGuihaiGallery({ pavement, scenery, masonry, campusFixtures, placeTravelSign });
  emitTerrain(terrain => buildOrchidIsland({ terrain, foliage, scenery, campusFixtures }), scenery);
  placeTravelSign(12, 5, '牌坊广场', '站点旅行', Math.PI / 2);
  for (const [index, caption] of [[4, '桂海芳丛'], [20, '伏波桥'], [29, '青云塔山脚']]) {
    const f = courseFrame(parkPath, parkPath.rows[index * 24].distance - 14);
    const [x, , z] = offsetVertex(f, 5.4, 0);
    if (parkHeight(x, z) === 0) placeTravelSign(x, z, caption, '青云湖环线', Math.atan2(-f.f[0], -f.f[2]));
  }
  for (const [x, z, s] of [[151, 94, 2.2], [137.5, 88.5, 2.35], [136, 87.8, 2.5], [129, 82.6, 2.0]]) {
    lakeTree(x, z, s);
  }
  for (let d = 24; d < parkPath.length - 22; d += 7.8) {
    const f = courseFrame(parkPath, d), [x, , z] = f.p;
    if (Math.hypot(x, z) < 33 || onBridgeAxis(x, z) && Math.abs(bridgeAxis(x, z)) < 47) continue;
    const shaded = x < -88 || x > 35 && z < 104, gap = shaded ? 1 : 3;
    // Keep the gaps between the palms open to the lake and put the beds
    // behind the seating. The base is just above the lowered meadow.
    if (!shaded && Math.round(d / 7.8) % 6 === 0) {
      for (const shift of [-2.2, 1.9]) {
        const frame = courseFrame(parkPath, d + shift);
        const [px,,pz] = offsetVertex(frame, parkWidth(x,z) + 4.1 + .24*shift, 0);
        if (shundeShortcutAt(px,pz,-3) || mountainRoadAt(px,pz) || onGardenPath(px,pz)) continue;
        emitAzaleaBed({x:px,y:-.16,z:pz,size:1.27+.28*Math.cos(d+shift),
          yaw:Math.atan2(frame.f[2],frame.f[0]),flowering:shift<0}, {foliage});
      }
    }
    if (shaded && Math.cos(d * .085) < .46) {
      const [px,,pz] = offsetVertex(f, parkWidth(x,z) + 1.6, 0);
      if (!shundeShortcutAt(px,pz,-2) && !mountainRoadAt(px,pz) && !onGardenPath(px,pz)) {
        emitAzaleaBed({x:px,y:-.16,z:pz,size:.97,yaw:Math.atan2(f.f[2],f.f[0]),flowering:d<300}, {foliage});
      }
    }
    if (Math.round(d / 7.8) % gap === 0) {
      const p = offsetVertex(f, parkWidth(x, z) + 2.6 + random() * 2, 0);
      if (Math.hypot(p[0] - tx, p[2] - tz) > 20 && !mountainRoadAt(p[0], p[2]) && !shundeShortcutAt(p[0], p[2], -2)) {
        if (shaded) lakeTree(p[0], p[2], 1.05 + random() * .35);
        else palm(p[0], p[2], 1.03, true);
      }
    }
    if (Math.round(d / 7.8) % 6 === 0) {
      const p = offsetVertex(f, parkWidth(x, z) + 1.6, 0);
      if (!shundeShortcutAt(p[0], p[2], -2)) bench(p[0], p[2], -Math.atan2(f.f[2], f.f[0]));
    }
    if (shaded && Math.round(d / 7.8) % 2 === 0) {
      const p = offsetVertex(f, -parkWidth(x, z) - 1.24, 0);
      if (!shundeShortcutAt(p[0], p[2], -2)) lakeTree(p[0], p[2], .89, 2);
    }
  }
  buildMountainWorld();
  buildParkTraffic();
  lakeApproach({scenery,bank(station,depth) {
    const frame=courseFrame(parkPath,station), {bank}=parkEdges(frame);
    return [bank[0]-frame.side[0]*depth,WATER_Y,bank[2]-frame.side[2]*depth];
  }});
}

export function parkShuttleModel(paint) {
  const m = new Shape();
  emitParkShuttleVehicle({ paint }, { shape: m });
  return m;
}

export function buildParkTraffic() {
  const models = ['#5c9a79', '#d8ad4d', '#5e8fb2'].map(parkShuttleModel);
  for (let i = 0; i < 6; i++) {
    const dir = i % 2 ? 1 : -1;
    cityVehicles.push({
      path: parkPath, model: models[i % models.length], direction: dir,
      offset: dir * 1.55, start: (i + .25) / 6 * parkPath.length, speed: 6.4 + (i % 3) * .85, halfL: 1.92, halfW: .76,
    });
  }
}

export function mountainRoadAt(x, z, fitWidth = false) {
  let best = null, bestScore = Infinity;
  for (const segment of mountainIndex.get(streetCell(x, z)) ?? []) {
    const dx = x - segment.x, dz = z - segment.z;
    const t = clamp((dx * segment.dx + dz * segment.dz) * segment.ratio, 0, 1);
    const gap = (dx - segment.dx * t) ** 2 + (dz - segment.dz * t) ** 2;
    const score = fitWidth ? Math.sqrt(gap) - segment.path.width : gap;
    if (score >= bestScore) continue;
    bestScore = score; best = { segment, t, gap };
  }
  if (!best) return null;
  const { segment: { path, row }, t, gap } = best;
  return {
    lane: mountainRoadByPath.get(path), distance: mix(path.rows[row - 1].distance, path.rows[row].distance, t),
    gap: Math.sqrt(gap),
  };
}

export function mountainProfile(lane, d) {
  const keys = lane.profile;
  for (let i = 1; i < keys.length; i++) {
    const [to, high] = keys[i];
    if (d > to) continue;
    const [from, low] = keys[i - 1], u = clamp((d - from) / (to - from), 0, 1);
    const blend = .18;
    const weight = u < blend ? u * u / (2 * blend)
      : u > 1 - blend ? 1 - blend - (1 - u) ** 2 / (2 * blend) : u - blend / 2;
    return mix(low, high, weight / (1 - blend));
  }
  return keys.at(-1)[1];
}
export const mountainIsGravel = (lane, d) => lane.gravel.some(([from, to]) => d >= from && d < to);
export function mountainBase(x, z) {
  const r = ((x - 353) / 196) ** 2 + ((z - 76) / 151) ** 2;
  return 31 * Math.max(0, 1 - r) ** 1.55 * clamp((x - 195) / 53, 0, 1);
}

for (const cut of shundeHighRiskShortcuts) {
  let minX = Infinity, maxX = -Infinity, minZ = Infinity, maxZ = -Infinity, total = 0;
  const segs = [];
  for (let i = 0; i < cut.points.length; i++) {
    const [px, pz] = cut.points[i];
    if (px < minX) minX = px; if (px > maxX) maxX = px; if (pz < minZ) minZ = pz; if (pz > maxZ) maxZ = pz;
    if (i > 0) {
      const [ax, az] = cut.points[i - 1], dx = px - ax, dz = pz - az, len2 = dx * dx + dz * dz, len = Math.sqrt(len2) || 1;
      segs.push({ ax, az, dx, dz, len, invLen2: len2 > 0 ? 1 / len2 : 0, acc: total });
      total += len;
    }
  }
  cut._segs = segs; cut._total = total || 1;
  cut._bounds = { minX: minX - 12, maxX: maxX + 12, minZ: minZ - 12, maxZ: maxZ + 12 };
}

export function shundeShortcutSample(x, z) {
  let bestCut = null, bestD2 = Infinity, bestU = 0;
  for (const cut of shundeHighRiskShortcuts) {
    const b = cut._bounds;
    if (x < b.minX || x > b.maxX || z < b.minZ || z > b.maxZ) continue;
    for (const s of cut._segs) {
      const t = clamp(((x - s.ax) * s.dx + (z - s.az) * s.dz) * s.invLen2, 0, 1);
      const ox = x - (s.ax + s.dx * t), oz = z - (s.az + s.dz * t), d2 = ox * ox + oz * oz;
      if (d2 < bestD2) { bestD2 = d2; bestCut = cut; bestU = (s.acc + s.len * t) / cut._total; }
    }
  }
  return bestCut ? { cut: bestCut, gap: Math.sqrt(bestD2), u: bestU } : null;
}

export function shundeShortcutAt(x, z, margin = 0) {
  const hit = shundeShortcutSample(x, z);
  return hit && hit.gap <= hit.cut.width * .5 - margin ? hit.cut : null;
}

export function mountainHeight(x, z) {
  const base = mountainBase(x, z), near = mountainRoadAt(x, z);
  let roadH = base;
  if (near) {
    const { lane, distance, gap } = near, edge = lane.path.width;
    const w = clamp((gap - edge - 4.2) / 2.8, 0, 1);
    roadH = mix(mountainProfile(lane, distance), base, w * w * (3 - 2 * w));
  }
  const rw = near ? clamp((near.gap - near.lane.path.width - 4.2) / 2.2, 0, 1) : 1;
  if (rw > 0) {
    const sc = shundeShortcutSample(x, z);
    if (sc?.cut.profile && sc.gap <= sc.cut.width * .5 + 7.5) {
      const sh = mix(sc.cut.profile[0], sc.cut.profile[1], sc.u);
      const sw = clamp((sc.gap - sc.cut.width * .5 - 2.0) / 5.5, 0, 1);
      return mix(roadH, mix(sh, base, sw * sw * (3 - 2 * sw)), rw);
    }
  }
  const terrace = summitGroundWeight(x, z);
  if (terrace && (!near || near.gap > near.lane.path.width + .4)) return mix(roadH, shundeSummitStyle.floor, terrace);
  return roadH;
}

export function mountainGrade(x, z, dx, dz) {
  return mountainHeight(x + dx * .5, z + dz * .5) - mountainHeight(x - dx * .5, z - dz * .5);
}

export const {
  makeMountainCourse, makeParkEnduranceCourse, mountainCourses, parkCourse, parkEnduranceCourse, shundeCourses,
} = createShundeCourses({ mountainHeight, parkHeight });

export function buildMountainWorld() {
  const step = 4, rows = [];
  for (let z = -92; z <= 232; z += step) {
    const row = [];
    for (let x = 30; x <= 542; x += step) row.push([x, mountainHeight(x, z) - .185, z]);
    rows.push(row);
  }
  emitTerrain(terrain => {
    for (let j = 1; j < rows.length; j++) for (let i = 1; i < rows[j].length; i++) {
      const a = rows[j - 1][i - 1], b = rows[j][i - 1], c = rows[j][i], d = rows[j - 1][i];
      if (Math.max(a[1], b[1], c[1], d[1]) <= -.18) continue;
      const n = normalize(cross(subtract(b, a), subtract(d, a)));
      if (n[1] < .76) {
        // Exposed cuts have a darker rock toe and lighter weathered bands above it.
        const band = Math.sin(a[1] * .58 + a[0] * .046 + a[2] * .019);
        const rock = band > .55 ? '#999076' : band < -.32 ? '#88846c' : '#928d73';
        const n1 = normalize(cross(subtract(b, a), subtract(c, a)));
        const n2 = normalize(cross(subtract(c, a), subtract(d, a)));
        // The original mountain is in the chunked scenery layer. UV (2,0)
        // identifies only the exposed cut faces for the rock finish.
        const mark = [[2,0],[2,0],[2,0]];
        terrain.triangle(a, b, c, rock, n1, mark);
        terrain.triangle(a, c, d, rock, n2, mark);
      } else {
        terrain.quad(a, b, c, d, n[1] < .85 ? '#7e865c' : '#82965e', n);
      }
    }
  }, scenery);

  const wood = '#7d6850';
  for (const lane of mountainRoads) {
    const { path } = lane, w = path.width;
    const edge = (d, s, y) => {
      const f = courseFrame(path, d), p = offsetVertex(f, s, y);
      p[1] += mountainHeight(p[0], p[2]);
      return p;
    };
    const crown = (d) => mountainIsGravel(lane, d) ? -.013 : ROAD_Y + .003;
    const stations = Array.from({ length: Math.ceil(path.length / 1.1) + 1 }, (_, i) => Math.min(i * 1.1, path.length));
    stations.push(...lane.gravel.flat());
    stations.sort((a, b) => a - b);
    for (let i = 1; i < stations.length; i++) {
      const a = stations[i - 1], b = stations[i], d = (a + b) / 2;
      if (b - a < .0001) continue;
      const gravel = mountainIsGravel(lane, d), y = crown(d), leftA = edge(a, -w, y), leftB = edge(b, -w, y);
      const rightA = edge(a, w, y), rightB = edge(b, w, y);
      const normal = normalize(cross(subtract(leftB, leftA), subtract(rightA, leftA)));
      const col = gravel ? (Math.floor(d / 3) % 3 === 0 ? '#ac956b' : '#a58b62') : lane.color;
      road.quad(leftA, leftB, rightB, rightA, col, normal[1] < 0 ? scale(normal, -1) : normal);
      if (gravel && (i & 1)) {
        for (const s of [-w + .32, w - .32]) scenery.box(edge(d, s, .013), [.12, .08, .20], (i >> 1) % 2 ? '#7f765d' : '#c7af80');
      }
    }
    const railZones = lane === mountainRoads[0] ? [[186, 239], [278, 345], [455, path.length - 11]] : [[19, 70], [113, 194], [273, 316]];
    for (const [from, to] of railZones) {
      for (let d = from; d <= to - 3.1; d += 3.1) for (const s of [-w, w]) {
        const low = edge(d, s, .025), high = edge(d, s, .73), next = edge(d + 3.1, s, .73);
        if (shundeShortcutAt(low[0], low[2], -1.45) || shundeShortcutAt(next[0], next[2], -1.45)) continue;
        scenery.box([low[0], (low[1] + high[1]) / 2, low[2]], [.15, .86, .15], wood);
        scenery.tube(high, next, .09, .09, wood, 5, d + 6.2 > to);
      }
    }
    for (let d = 25; d < path.length - 18; d += 7.3) {
      const f = courseFrame(path, d), side = (Math.round(d / 7.3) % 3) ? 1 : -1;
      const t = offsetVertex(f, side * (w + 4.5 + random() * 5), 0);
      plantMountainTree(t[0], t[2], 2.7 + random() * 3.3, rows, step);
    }
  }
  for (let i = 0; i < 620; i++) {
    const x = 105 + random() * 435, z = -82 + random() * 288, s = 2.8 + random() * 4;
    if (mountainBase(x, z) > 1.0) plantMountainTree(x, z, s, rows, step);
  }

  for (const [lane, d, label] of [[mountainRoads[0], 15, '神步山爬坡'], [mountainRoads[1], mountainDown.length - 13, '神步山下坡道'],
    [mountainRoads[0], mountainUp.length - 15, '神步山观景台'], [mountainRoads[1], 105, '碎石连弯 · 提前刹车']]) {
    const f = courseFrame(lane.path, d), [x, , z] = offsetVertex(f, lane.path.width + .85, 0);
    const start = scenery.vertices.length;
    const labels = signs.length;
    placeTravelSign(x, z, label, '顺峰山公园', Math.atan2(-f.f[0], -f.f[2]));
    const dy = mountainHeight(x, z);
    for (let i = start + 1; i < scenery.vertices.length; i += 11) scenery.vertices[i] += dy;
    for (const { shape } of signs.slice(labels)) for (let i = 1; i < shape.vertices.length; i += 11) shape.vertices[i] += dy;
  }
  buildSummitTerrace({ masonry, pavement, scenery, campusFixtures });
  buildShundeShortcutVisuals();
}

export function buildShundeShortcutVisuals() {
  for (const cut of shundeHighRiskShortcuts) {
    const strip = street(cut.points, cut.width), half = cut.width * .5, step = 1.4;
    const sample = (d, s) => {
      const f = courseFrame(strip, d), p = offsetVertex(f, s, ROAD_Y + (cut.firm ? .005 : .003));
      p[1] += parkHeight(p[0], p[2]);
      return p;
    };
    const count = Math.max(4, Math.ceil(strip.length / step));
    for (let i = 1; i <= count; i++) {
      const a = (i - 1) * strip.length / count, b = i * strip.length / count;
      const la = sample(a, -half), lb = sample(b, -half), rb = sample(b, half), ra = sample(a, half);
      const normal = normalize(cross(subtract(lb, la), subtract(ra, la)));
      const col = cut.firm ? '#8f8978' : (i % 2 ? '#b49768' : '#a88a5d');
      road.quad(la, lb, rb, ra, col, normal[1] < 0 ? scale(normal, -1) : normal);
    }
    for (const [px, pz] of cut.posts) {
      const h = parkHeight(px, pz);
      campusFixtures.push({ name: cut.name + '护桩', x: px, z: pz, w: .60, depth: .60, height: h + 1.05, yaw: 0, c: 1, s: 0 });
      emitTrailPost({ x: px, y: h, z: pz, firm: cut.firm }, { masonry });
    }
  }
}

function plantMountainTree(x, z, height, rows, step) {
  const near = mountainRoadAt(x, z);
  if (near && near.gap < near.lane.path.width + Math.max(2.8, height * .52)) return;
  if (Math.hypot(x - summitCenter[0], z - summitCenter[2]) < shundeSummitStyle.radius + height * .52 + 1) return;
  if (x < 194 && parkPaved(x, z, -4)) return;
  if (shundeShortcutAt(x, z, -2.2)) return;
  // Read the triangle actually sent to WebGL. The diagonal runs NW to SE.
  const gx = (x - rows[0][0][0]) / step, gz = (z - rows[0][0][2]) / step;
  const i = Math.floor(gx), j = Math.floor(gz);
  if (!rows[j + 1]?.[i + 1] || !rows[j]?.[i]) return;
  const u = gx - i, v = gz - j, a = rows[j][i][1], b = rows[j][i + 1][1];
  const c = rows[j + 1][i + 1][1], d = rows[j + 1][i][1];
  const dx = u >= v ? b - a : c - d, dz = u >= v ? c - b : d - a;
  if (Math.hypot(dx, dz) > shundeSummitStyle.maxTreeSlope * step) return;
  const y = Math.max(-.18, a + u * dx + v * dz);
  const roadside = Boolean(near && near.gap < 15);
  emitMountainTree({ x, y, z, height, roadside, habitat:y > 12 ? 'ridge' : 'grove' }, { scenery, foliage });
}
