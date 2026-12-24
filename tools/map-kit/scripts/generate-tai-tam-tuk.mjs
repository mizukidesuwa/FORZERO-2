import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFile, writeFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';
import { PHYSICS_STEP } from '../src/core/clock.js';
import { clamp, subtract } from '../src/core/math.js';
import { readShapeGeometry } from '../src/core/shape.js';
import { setActiveCampus, setStorage } from '../src/core/state.js';
import { cycleBridgeStyle } from '../src/data/map-authoring.js';
import { MAX_SPRINT_SPEED } from '../src/data/vehicles.js';
import { courseIsLoop, getCourseVariant } from '../src/race/course-variants.js';
import { crossesRaceLine, medalName } from '../src/race/records.js';
import { stepRivals } from '../src/race/rivals.js';
import { TimeTrial } from '../src/race/time-trial.js';
import { createCycleFootbridge } from '../src/world/assets/index.js';
import { along, courseFrame, foliage, indexStreets, joinTrack, lampSites, plannedSpeed, pointDistance, road, scenery,
  street, streetCell, terrain, treeSites, water } from '../src/world/geometry.js';
import { parseMapPackage } from '../src/world/map-package-format.js';
import { createMapPackageScene } from '../src/world/map-package-scene.js';
import { installMapPackage } from '../src/world/map-packages.js';
import { createWorldQuery } from '../src/world/query.js';
import { buildRidingScene, coursesByCampus } from '../src/world/scene-builder.js';

const output = new URL('../src/world/maps/packs/tai-tam-tuk.json', import.meta.url);
const bounds = { minX: -200, maxX: 200, minZ: -240, maxZ: 240 };
const columns = 77, rows = 93;
const dx = 400 / (columns - 1), dz = 480 / (rows - 1);
const roadBuffer = 8;
const crest = 8, summit = 50, pool = 1.5;
const damWest = [-89, 116], damEast = [22, 145], pass = [46, -156], cove = [-119, 87];
const bridge = { id: 'cycle-footbridge', x: 114, z: 94, yaw: Math.atan2(2, 5), span: 34 };
const bridgeModel = createCycleFootbridge(bridge);
const stationFloor = .72;
const waterBox = { minX: -126, maxX: 100, minZ: -177, maxZ: 151, level: .02 };
// Adjoining water rectangles share edges with the reservoir and the outer sea skirt.
const sea = [
  { ...bounds, maxX: waterBox.minX, level: .02 },
  { ...bounds, minX: waterBox.maxX, level: .02 },
  { ...bounds, minX: waterBox.minX, maxX: waterBox.maxX, minZ: waterBox.maxZ, level: .02 },
];
const round = (n, digits = 2) => Number(n.toFixed(digits));
const saturate = n => clamp(n, 0, 1);
const ease = n => { const t = saturate(n); return t * t * (3 - 2 * t); };
const mix = (a, b, t) => a + (b - a) * t;
const yawOf = ([x, , z]) => -Math.atan2(z, x);
function offset(path, d, lateral = 0) {
  const { p, side, f } = courseFrame(path, d);
  return { x: round(p[0] + side[0] * lateral), z: round(p[2] + side[2] * lateral), yaw: round(yawOf(f), 5) };
}
function lane(id, surface, halfWidth, points) {
  return { id, surface, halfWidth, points, path: street(points, halfWidth) };
}

// Three aligned spline knots keep even the interpolated first and last 16 m
// on the common tangent (Catmull–Rom uses the neighbouring knot as well).
function approach(point, step, entering) {
  const knots = entering ? [-3, -2, -1, 0] : [0, 1, 2, 3];
  return knots.map(t => point.map((n, axis) => round(n + t * step[axis], 4)));
}
const westStep = [8.5, .425], eastStep = [7.6, 3.8], passStep = [-2.38, 8.16], coveStep = [-6.8, 5.1];

// The dam crests toward the reservoir. The eastern drive doubles round a single
// headland, then climbs the back of the ridge to the saddle above the inlet.
const dam = lane('bowed-granite-dam', 'paved', 3.8, [
  ...approach(damWest, westStep, false), [-37, 120.3], [-13, 128], ...approach(damEast, eastStep, true),
]);
const coast = lane('tai-tam-corniche', 'paved', 4, [
  ...approach(damEast, eastStep, false), [63, 184], [82, 202], [108, 207],
  ...[[-18, 103], [-10, 100.5], [-4.1, 95.5], [-1, 89.3], [-.1, 85.4], [0, 82], [0, 79], [0, 76], [0, 72], [0, 65], [0, 53]]
    .map(([u, v]) => bridgePoint(u, v)), [126, 124], [114, 94], [102, 64], [78, 44], [49, 31], [34, 10],
  [39, -13], [62, -33], [83, -54], [85, -80], [77, -104], [84, -128], [107, -141],
  [132, -135], [147, -114], [153, -84], [153, -51], [159, -29], [174, -18],
  [187, -31], [185, -61], [177, -105], [167, -146], [143, -180], [128, -208], [102, -222],
  [71, -224], [44, -216], [17, -218], [-9, -210], [-21, -194], [-15, -181], [5, -179], [29, -190], [49, -189], ...approach(pass, passStep, true),
]);
const forest = lane('parker-fire-trail', 'gravel', 3, [
  ...approach(pass, passStep, false), [29, -128], [15, -136], [4, -148], [-20, -162], [-43, -191], [-68, -213], [-97, -208], [-124, -207], [-152, -215], [-178, -201], [-184, -175], [-178, -141], [-173, -121], [-157, -115],
  [-141, -130], [-124, -151], [-98, -164], [-71, -166], [-54, -156], [-54, -138],
  [-73, -115], [-85, -89], [-77, -70], [-58, -63], [-42, -75], [-31, -92],
  [-16, -107], [0, -113], [14, -103], [13, -88], [-2, -72], [-25, -48],
  [-35, -24], [-60, -12], [-88, -16], [-114, -36], [-138, -60], [-156, -67],
  [-172, -51], [-170, -24], [-179, 1], [-183, 29], [-169, 45], [-149, 40], [-129, 26], [-113, 29], [-99, 45], [-96, 60], ...approach(cove, coveStep, true),
]);
const palm = lane('west-cove-approach', 'paved', 3.9, [
  ...approach(cove, coveStep, false), [-153, 108], [-173, 119], [-181, 147], [-170, 176], [-141, 189], [-116, 195],
  [-89, 211], [-56, 222], [-22, 216], [0, 198], [-2, 181], [-27, 168], [-58, 171],
  [-85, 174], [-110, 160], [-129, 138], [-126, 121], ...approach(damWest, westStep, true),
]);
const half = bridge.span / 2;
const toeU = half - .9, toeV = cycleBridgeStyle.rampLength + 4;
function bridgePoint(u, v) {
  const [x,, z] = bridgeModel.point(u, 0, v);
  return [round(x, 6), round(z, 6)];
}
const ramp = [[toeU, toeV], [half, cycleBridgeStyle.rampLength], [half, 45], [half, 34], [half, 18], [half, 8], [half, 2],
  [half - .55, .68], [half - 2, 0], [half - 6, 0]];
const fly = lane('station-flyover', 'paved', bridgeModel.w, [
  ...ramp.map(([u, v]) => [-u, v]), [0, 0], ...ramp.toReversed(),
].map(([u, v]) => bridgePoint(u, v)));
// Each arm butts against the outer edge of the landing at one end and the
// edge of the marked carriageway at the other. No ground ribbon crosses either.
const arm = [[coast.halfWidth, 77], [6.5, 77], [9, 77], [12, 76.5], [15, 74], [toeU, 70], [toeU, 64], [toeU, 58], [toeU, toeV]];
const court = lane('pump-yard-drive', 'paved', bridgeModel.w, arm.map(([u, v]) => bridgePoint(-u, v)));
const eastYard = lane('pump-yard-east-drive', 'paved', bridgeModel.w, arm.toReversed().map(([u, v]) => bridgePoint(u, v)));
const lanes = [dam, coast, forest, palm, fly, court, eastYard];
const roadIndex = indexStreets(lanes.map(l => l.path), 38);

function nearest(index, x, z, skip) {
  let distance = Infinity, station = 0, path;
  for (const seg of index.get(streetCell(x, z)) ?? []) {
    if (skip?.(seg)) continue;
    const vx = x - seg.x, vz = z - seg.z;
    const t = saturate((vx * seg.dx + vz * seg.dz) * seg.ratio);
    const gap = Math.hypot(vx - t * seg.dx, vz - t * seg.dz);
    if (gap >= distance) continue;
    distance = gap;
    path = seg.path;
    station = mix(path.rows[seg.row - 1].distance, path.rows[seg.row].distance, t);
  }
  return { distance, station, path };
}
const edgeGap = (x, z) => {
  const hit = nearest(roadIndex, x, z);
  return hit.distance - (hit.path?.width ?? 0);
};
const roadAt = (l, p) => pointDistance(l.path, p);

// Ease the vertical curves over the outer 12% of each grade. Level benches
// carry the dam, both ramp feet, the viaduct, cottages and the summit belvedere.
function profile(stops) {
  return d => {
    for (let i = 1; i < stops.length; i++) {
      const [end, hi] = stops[i], [start, lo] = stops[i - 1];
      if (d > end) continue;
      const t = saturate((d - start) / (end - start)), k = .12;
      const u = t < k ? t * t / (2 * k) : t > 1 - k ? 1 - k - (1 - t) ** 2 / (2 * k) : t - k / 2;
      return mix(lo, hi, u / (1 - k));
    }
    return stops.at(-1)[1];
  };
}
const coastProfile = profile([[0, crest], [26, crest], [169, stationFloor], [279, stationFloor], [420, 10.5], [509, 10.5], [691, 23], [755, 25.4], [860, 32.4], [coast.path.length - 24, summit]]);
const trailProfile = profile([[0, summit], [42, summit], [170, 42], [212, 42], [332, 33],
  [419, 35], [552, 26.8], [595, 25], [680, 19.7], [712, 19.7], [798, 17.8], [forest.path.length - 30, 5.4]]);
const coveProfile = profile([[0, 5.4], [55, 5.4], [190, 12], [310, 14], [420, crest]]);
const profiles = new Map([[dam.path, () => crest], [coast.path, coastProfile],
  [forest.path, trailProfile], [palm.path, coveProfile], [fly.path, () => stationFloor], [court.path, () => stationFloor], [eastYard.path, () => stationFloor]]);
const lookout = { id: 'park-pavilion', x: 57, z: -150, yaw: .25 };
const [portalX,, portalZ] = bridgeModel.point(29, 0, 24);
const portal = { id: 'campus-portal', x: round(portalX), z: round(portalZ), yaw: bridge.yaw };
const houses = [
  // Pump hall, engineer's annex and the keeper's two cottages, on opposite sides of the yard.
  [162, 111, 16, 9, 7.5, 'brick', .38], [150, 85, 10, 7, 5.2, 'stone', .38],
  [83, 103, 8, 6, 4.6, 'ochre', .34], [91, 122, 9, 6, 4.7, 'brick', .52],
  // Mid-slope cottages face west across the needle of water to the scar.
  [116, -88, 9, 6, 5.5, 'ochre', 1.38], [113, -67, 8, 6, 4.8, 'stone', 1.57],
  [114, -47, 8, 6, 4.5, 'brick', 1.73],
  // Low boathouse by the water, paired cottages and the forestry store.
  [-75, 56, 12, 7, 4.5, 'ochre', -.48], [-81, 81.5, 8, 6, 4.4, 'stone', -.45],
  [-133, 63, 9, 6, 4.8, 'ochre', -.7], [-151, 72, 7, 5, 4, 'stone', -.64],
].map(([x, z, width, depth, height, style, yaw]) => ({ id: 'colonial-house', x, z, width, depth, height, style, yaw }));

// A variable-width valley measured normal to its thalweg. Rounded ends and
// asymmetric tributary mouths give one continuous shoreline inside the water plane.
const thalweg = street([[44, -128], [47, -103], [39, -83], [19, -51], [4, -25],
  [-3, 4], [-20, 29], [-47, 43], [-53, 67], [-38, 87], [-32, 114], [-32, 124]], 1);
const lakeIndex = indexStreets([thalweg], 83);
const lakeWidths = [[0, 6], [34, 16], [91, 13], [137, 23], [174, 12], [220, 27], [258, 16], [310, 34], [370, 25]];
const widthAt = profile(lakeWidths);
const swell = (x, z, cx, cz, rx, rz) => Math.exp(-(((x - cx) / rx) ** 2 + ((z - cz) / rz) ** 2));
// Tai Tam Country Park's rain-cut catchment is compressed into a broken
// rim and shorter spurs. These heights are designed for the riding scale.
// https://www.afcd.gov.hk/english/country/cou_vis/cou_vis_cou/cou_vis_cou_tt/cou_vis_cou_tt.html
const ridges = [
  // crest x, z, half width, length, rise, eastward drift per metre south
  [-109, -235, 61, 78, 46, -.32], [-42, -239, 49, 56, 48, .45],
  [25, -238, 49, 44, 33, -.2], [142, -229, 56, 90, 34, -.24],
  [-154, -162, 28, 52, 21, .19], [-115, -87, 48, 93, 18, -.35],
  [-35, -134, 47, 61, 17, .33], [111, -169, 46, 56, 16, -.38],
  [-131, 4, 42, 57, 13, .59], [144, 35, 48, 75, 12, .53],
];
function watershed(x, z) {
  let ridge = 0;
  for (const [cx, cz, rx, rz, rise, drift] of ridges) {
    const u = Math.abs((x - cx - drift * (z - cz)) / rx), v = Math.abs((z - cz) / rz);
    ridge = Math.max(ridge, rise * (1 - Math.max(u, v, .75 * (u + v))));
  }
  const cut = 11 * swell(x, z, -125 + 14 * Math.sin(z / 19), -109, 9, 88)
    + 9 * swell(x, z, -51 + 12 * Math.sin(z / 15), -95, 8, 72)
    + 7 * swell(x, z, 117 + 10 * Math.sin(z / 12), -197, 8, 56);
  return ridge - cut;
}
function bedrock(x, z, detail = 0) {
  const relief = 6 + 40 * swell(x, z, -104, -153, 102, 121) + 50 * swell(x, z, 135, -194, 82, 113)
    + 20 * swell(x, z, 22, -209, 77, 66) + 18 * swell(x, z, -178, 11, 50, 74)
    + 13 * swell(x, z, -40, 202, 68, 47) + 2.3 * Math.sin(z / 23 + x / 36) + 1.6 * Math.cos(x / 20 - z / 46);
  const ravine = 14 * Math.tanh((x + 93 + 16 * Math.sin(z / 25)) / 3.1) * swell(x, z, -94, -103, 35, 95);
  const spur = 18 * Math.tanh((z + 176 - x * .29) / 3.4) * swell(x, z, -26, -178, 77, 30);
  const upland = relief + ravine + spur + detail * watershed(x, z);
  const { distance, station } = nearest(lakeIndex, x, z);
  if (!Number.isFinite(distance)) return upland;
  // Side arms cut into the old river valley. Keep the dry tips above water
  // between them, including the landing at the boathouse.
  const mouths = 19 * swell(x, z, -39, 13, 29, 8) + 16 * swell(x, z, -18, 74, 25, 10)
    + 14 * swell(x, z, 49, -67, 25, 9) - 8 * swell(x, z, -18, -10, 16, 16);
  const bank = distance - widthAt(station) - detail * mouths;
  const waterbed = Math.max(-8.5, bank * .11 - 3.8 * ease(-bank / 14)) + 10 * ease((bank - 6) / 11);
  return mix(waterbed, upland, ease((bank - 5) / 30));
}

function makeCauseway(l, start, end, panels, side, toe, top, foot) {
  const structures = [];
  const at = d => offset(l.path, d, side * toe);
  for (let i = 0; i < panels; i++) {
    const a = at(mix(start, end, i / panels)), b = at(mix(start, end, (i + 1) / panels));
    const yaw = -Math.atan2(b.z - a.z, b.x - a.x);
    // Recess the outer cornice below the crest so the lake is visible beyond
    // the parapet. Stagger adjoining coping courses to avoid coplanar seams.
    const coping = top - 3.2 + (i % 2) * .03;
    structures.push({ id: 'masonry-arch', x: round((a.x + b.x) / 2), z: round((a.z + b.z) / 2),
      yaw: round(yaw, 5), width: round(Math.hypot(b.z - a.z, b.x - a.x) - .08), depth: 8,
      height: round(coping - foot), bays: 3, collides: true, foundation: foot, coping });
  }
  return structures;
}
const viaductStart = 428, viaductEnd = 489;
const walls = [
  ...makeCauseway(dam, 17, dam.path.length - 15, 6, -1, 17.3, crest, -.65),
  ...makeCauseway(dam, 17, dam.path.length - 15, 6, 1, 17.3, crest, pool),
  ...makeCauseway(coast, viaductStart, viaductEnd, 4, -1, 17.3, 10.5, 2.4),
];
function boxGap(x, z, spec) {
  const c = Math.cos(spec.yaw), s = Math.sin(spec.yaw);
  const u = Math.abs((x - spec.x) * c - (z - spec.z) * s) - spec.width / 2;
  const v = Math.abs((x - spec.x) * s + (z - spec.z) * c) - spec.depth / 2;
  return Math.hypot(Math.max(0, u), Math.max(0, v));
}
// The tors on the exposed headlands and the three rock cuts have individual
// ledges. Smaller weathered stones below them use existing hillside shelves.
const tors = [
  [-148, -191, 11, 5, 8, .58], [-109, -131, 13, 5.5, 9.4, -.26], [-75, -143, 11, 5, 6.8, .41],
  [-61, -85, 8, 5, 7, 1.2], [-28, -141, 11, 5, 7.4, -.61],
  [-78, -41, 12, 5, 8.8, .89], [-176, -80, 13, 6, 7.8, .12], [-151, 3, 9, 5, 6.5, .3],
  [27, 47, 10, 6, 6.8, -.4], [82, -159, 9, 4, 6.6, .65], [121, -117, 11, 5, 7.2, -.76],
  [149, -8, 9, 5, 8, .32], [134, -159, 9, 4.6, 9, .56],
].map(([x, z, width, depth, height, yaw]) => ({ id: 'cliff-outcrop', x, z, width, depth, height, yaw, collides: true }));
const chimney = { id: 'brick-chimney', x: 169.5, z: 116.5, yaw: .38, height: 13.5, width: 2.5, collides: true };
const jetty = { id: 'timber-jetty', x: -52.8, z: 55, yaw: 1.47, width: 3, length: 12, collides: false };
function local(p, x, z) {
  const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
  return [(x - p.x) * c - (z - p.z) * s, (x - p.x) * s + (z - p.z) * c];
}
const seabed = (x, z) => -1.85 + .42 * Math.sin(x / 27 + z / 44);
function coastalShelf(x, z, height, roadEdge) {
  const west = x - bounds.minX, east = bounds.maxX - x, south = bounds.maxZ - z;
  const tide = ease((roadEdge - roadBuffer) / 8);
  const widthW = 34 + 9 * Math.sin(z / 37) + 5 * Math.cos(z / 19) + tide * 34 * swell(x, z, -187, -95, 34, 12);
  const widthE = 30 + 10 * Math.sin(z / 49) + 4 * Math.cos(z / 17) + tide * 52 * swell(x, z, 182, 29, 42, 16);
  const widthS = 36 + 11 * Math.sin(x / 39) + 6 * Math.cos(x / 24) + tide * 49 * swell(x, z, 38, 220, 22, 46);
  const shore = Math.min(west / widthW, east / widthE, south / widthS);
  if (shore >= 1) return height;
  const roadShelf = (1 - ease((roadEdge - 6) / 12)) * ease(Math.min(west, east, south) / 5.2);
  return mix(seabed(x, z), height, Math.max(roadShelf, ease((shore - .16) / .84)));
}
function benchLevel(house) {
  if (house.z < 0) return 16;
  if (house.x < 0) return 4.7;
  return stationFloor;
}
function makeTerrain() {
  const heights = [];
  for (let r = 0; r < rows; r++) for (let col = 0; col < columns; col++) {
    const x = bounds.minX + col * dx, z = bounds.minZ + r * dz;
    const underSpan = Math.abs((x - bridge.x) * Math.cos(bridge.yaw) - (z - bridge.z) * Math.sin(bridge.yaw)) < 12;
    const near = nearest(roadIndex, x, z, seg => underSpan && seg.path === fly.path);
    // An 8 m buffer covers the diagonal of every grid cell touched by a
    // carriageway. Preserve the roadbed and the individual stone foundations.
    const edge = near.path ? near.distance - near.path.width : Infinity;
    let y = bedrock(x, z, ease((edge - roadBuffer) / 8));
    if (near.path) {
      y = mix(profiles.get(near.path)(near.station), y, ease((edge - 7.5) / (y < 1 ? 9 : 17)));
    }
    y = mix(summit, y, ease(Math.max((Math.hypot(x - lookout.x, z - lookout.z) - 15.5) / 7, (z + 139) / 10)));
    // Dry tailrace continues beyond the outer arch footing and below the approach road.
    y = mix(pool, y, ease((Math.hypot((x + 41) / 49, (z - 147) / 14) - .72) / .39));
    // Feather the undeveloped coast first. Small level foundations on that
    // coast remain intact up to their toes and can blend back into the shore.
    y = coastalShelf(x, z, y, edge);
    for (const rock of tors) {
      const gap = boxGap(x, z, rock);
      if (gap < 13) y = mix(Math.max(1, bedrock(rock.x, rock.z) - 1.2), y, ease((gap - 7.5) / 5.5));
    }
    y = mix(stationFloor, y, ease((Math.hypot(x - portal.x, z - portal.z) - 10) / 5));
    for (const wall of walls) {
      // Bed the center and outer toes. The landward half of the arch is
      // embedded in the earthfill and carries the granite shoulder above it.
      y = mix(wall.foundation, y, ease((boxGap(x, z, wall) - 6.5) / 4));
    }
    // Bed the wet-end piles in a gentle shingle shelf. Inland it rises to
    // meet the first plank, then blends into the boathouse terrace.
    const [ju, jv] = local(jetty, x, z);
    const berthGap = Math.hypot(Math.max(0, Math.abs(ju) - 3), Math.max(-5 - jv, jv - jetty.length - 2, 0));
    const bank = .12 - .17 * jv - .42 * ju * (1 - ease((jv - 1) / 4));
    y = mix(bank, y, ease(berthGap / 7));
    y = mix(stationFloor, y, ease((Math.hypot(x - chimney.x, z - chimney.z) - 5.7) / 4));
    const [bu, bv] = local(bridge, x, z);
    const yardGap = Math.hypot(Math.max(0, Math.abs(bu) - 24), Math.max(-13 - bv, bv - 82, 0));
    y = mix(stationFloor, y, ease(yardGap / 13));
    for (const house of houses) y = mix(benchLevel(house), y, ease((boxGap(x, z, house) - 7.3) / 7));
    if (near.path) y = mix(profiles.get(near.path)(near.station), y, ease((edge - 6) / 1.3));
    // No developed terrace owns an outer boundary vertex.
    const rim = Math.min(x - bounds.minX, bounds.maxX - x, bounds.maxZ - z);
    heights.push(mix(seabed(x, z), y, ease(rim / 5.2)));
  }
  fairInlet(heights);
  fairRoadbed(heights);
  return { columns, rows, heights: heights.map(h => round(h)), color: '#698867' };
}
function fairInlet(heights) {
  // At the foot of the lookout the 50 m descent meets two roads. On a
  // fixed-diagonal grid a single abrupt ledge alternates dark and bright
  // facets. Relax only the free vertices between those roadbeds.
  const cuts = [];
  for (let r = 1; r < rows - 1; r++) for (let c = 1; c < columns - 1; c++) {
    const x = bounds.minX + c * dx, z = bounds.minZ + r * dz;
    const weight = ease((1 - Math.hypot((x - 39) / 45, (z + 119) / 25)) * 3);
    if (weight && Math.hypot(x - lookout.x, z - lookout.z) > 15.5 && edgeGap(x, z) > roadBuffer) cuts.push([r * columns + c, weight]);
  }
  for (let pass = 0; pass < 5; pass++) {
    const h = heights.slice();
    for (const [i, weight] of cuts) {
      const average = (h[i - 1] + h[i + 1] + h[i - columns] + h[i + columns]) / 4;
      heights[i] = mix(h[i], average, .73 * weight);
    }
  }
}

// The game interpolates two planes per grid cell. A smooth spline grade alone
// can still twist the inside wheel track on a sharp bend. Project the three
// vertex elevations of each road triangle onto its permitted slope interval.
function fairRoadbed(heights) {
  const triangles = new Map();
  for (const l of lanes) {
    const n = Math.ceil(l.path.length / .2);
    for (let j = 0; j <= n; j++) {
      const station = l.path.length * j / n;
      if (l === fly && station > 19 && station < l.path.length - 19) continue; // Only the landings touch the roadbed.
      const { p, f, side } = courseFrame(l.path, station);
      for (let u = -l.halfWidth - .25; u <= l.halfWidth + .3; u += .25) {
        const gx = (p[0] + u * side[0] - bounds.minX) / dx, gz = (p[2] + u * side[2] - bounds.minZ) / dz;
        const col = Math.floor(gx), r = Math.floor(gz), upper = gx - col >= gz - r;
        const i = r * columns + col, key = 2 * i + Number(upper);
        const angle = Math.atan2(f[2], f[0]);
        let tri = triangles.get(key);
        if (!tri) {
          tri = { i, upper, lo: angle, hi: angle, limit: l === forest ? .116 : .075 };
          triangles.set(key, tri);
        }
        const theta = tri.lo + Math.atan2(Math.sin(angle - tri.lo), Math.cos(angle - tri.lo));
        tri.lo = Math.min(tri.lo, theta); tri.hi = Math.max(tri.hi, theta);
      }
    }
  }
  const constraints = [];
  for (const { i, upper, lo, hi, limit } of triangles.values()) {
    const indices = [i, upper ? i + 1 : i + columns, i + columns + 1];
    for (const theta of [lo, (lo + hi) / 2, hi]) {
      for (const [angle, bound] of [[theta, limit], [theta + Math.PI / 2, .0097]]) {
        const x = Math.cos(angle) / dx, z = Math.sin(angle) / dz;
        const a = upper ? -x : -z, c = upper ? z : x, b = -a - c;
        constraints.push({ indices, a, b, c, bound, denom: a * a + b * b + c * c });
      }
    }
  }
  for (let pass = 0; pass < 1300; pass++) {
    let worst = 0;
    for (const { indices: [i, j, k], a, b, c, bound, denom } of constraints) {
      const slope = a * heights[i] + b * heights[j] + c * heights[k];
      const error = slope - clamp(slope, -bound, bound);
      if (!error) continue;
      worst = Math.max(worst, Math.abs(error));
      const step = error / denom;
      heights[i] -= step * a; heights[j] -= step * b; heights[k] -= step * c;
    }
    if (worst < .00006) break;
  }
}

function section(l, from = 0, to = l.path.length) {
  return { road: l.id, path: l.path, start: from, end: to };
}
function course(id, name, description, sections, checkpoints, halfWidth) {
  const path = joinTrack(sections, []);
  return { id, name, description,
    sections: sections.map(s => ({ road: s.road, start: s.start / s.path.length, end: s.end / s.path.length })),
    gates: checkpoints.map(([p, name, width = halfWidth]) => ({ name, halfWidth: width, at: Array.isArray(p) ? pointDistance(path, p) / path.length : p })),
  };
}
// Share road landmarks, not fractions: each race starts at a different distance.
// Allow room to drift back onto the road on either approach to the switchbacks.
const northInlet = [[107, -141], '北湾坡道', 3.25];
const eastBluff = [[186, -45], '东崖直道', 3.25];
const westRidge = [[-9, -210], '西脊弯道', 3.25];
const pineRidge = [[-124, -207], '松林山脊', 2.8];
const northTrail = [[-71, -166], '北坡林径', 2.8];
const fernValley = [[-85, -89], '蕨谷'];
const westTrail = [[-138, -60], '西坡林径', 2.8];
const westBay = [[-169, 45], '西湾林隙'];
const courses = [
  course('tai-tam-endurance', '大潭山海综合耐力赛', '自花岗岩弧坝出发，穿过抽水站桥下，沿临水公路爬上望塘亭。翻过柏架山鞍部，循石峡林道下到棕榈湾，再绕南岬回坝冲线。',
    [section(dam, 24), section(coast), section(forest), section(palm), section(dam, 0, 24)],
    [[0, '坝上发车'], [[114, 94], '抽水站桥下'], [[83, -54], '拱廊临湾'], northInlet, [[153, -84], '山腰别舍'],
      eastBluff, westRidge, [pass, '望塘亭'], pineRidge, [[-157, -115], '鹰嘴折弯'], northTrail, fernValley,
      [[0, -113], '石门峡'], westTrail, westBay, [cove, '棕榈湾林务站'], [[-164, 181], '棕榈湾南坡', 3.25],
      [[-56, 222], '南岬'], [[-27, 168], '回坝路', 3.25], [1, '石坝终点']], 2.7),
  course('corniche-road-gp', '大潭海滨公路竞速', '离开坝顶，看水湾在弯外展开。穿桥后绕过石拱栈道和半山别舍，沿东脊越过最后一道坡顶。',
    [section(dam, 14), section(coast, 0, coast.path.length - 15)],
    [[0, '花岗岩坝'], [[114, 94], '抽水站桥下'], [[34, 10], '海岬'], [[83, -54], '花岗岩拱廊'],
      northInlet, [[153, -84], '半山别舍'], eastBluff, [[143, -180], '东脊'], westRidge, [1, '柏架垭口']], 2.7),
  course('parker-lmd-downhill', '柏架山林道速降', '从望塘亭外的林门入山。西崖下的鹰嘴弯收紧，石门峡豁然开朗；穿过林荫与山涧，抵达棕榈湾的林务站。',
    [section(forest, 16, forest.path.length - 12)], [[0, '望塘亭林门'], pineRidge, [[-173, -121], '鹰嘴崖'],
      northTrail, fernValley, [[0, -113], '石门峡'], [[-60, -12], '旧防火径'], westTrail, westBay, [1, '林务站']], 2.45),
  { ...course('pumping-station-flyover', '抽水站跨线天桥', '从机房庭院的西坡上桥，在百年泵房前横跨下沉的公路，再沿东坡下到值房。',
    [section(court, court.path.length - 7), section(fly), section(eastYard, 0, 7)], [[0, '泵房西院'], [.5, '天桥桥心'], [1, '值房东院']], 1.45), flyover: true },
];
const courierSites = [
  ['dam-keeper', '坝顶巡检处', '大潭笃水坝', 1, '花岗岩坝'], ['pump-hall', '红砖泵房', '1907 抽水站', 1, '抽水站桥下'],
  ['station-yard', '值房东院', '1907 抽水站', 3, '值房东院'], ['cottages', '半山邮亭', '大潭道', 1, '半山别舍'],
  ['watchman', '望塘亭', '柏架山', 2, '望塘亭林门'], ['granite-cut', '石门峡工棚', '柏架山', 2, '石门峡'],
  ['forestry', '西湾林务站', '棕榈湾', 2, '林务站'], ['south-cape', '南岬巡护点', '南岬', 0, '南岬'],
].map(([id, name, district, index, gateName]) => ({
  id, name, district, courseId: courses[index].id,
  gateIndex: courses[index].gates.findIndex(gate => gate.name === gateName),
}));
function location(l, d) {
  const { x, z, yaw } = offset(l.path, d);
  return { point: [x, z], heading: -yaw };
}
const base = { format: 'forzero-map', schemaVersion: 2, assetVersion: 7, id: 'tai-tam-tuk', mapRevision: '5',
  name: '香港 · 大潭笃水塘 & 柏架山道', station: '大潭笃水塘 · 百年抽水站', bounds, terrain: makeTerrain(),
  roads: lanes.map(({ id, surface, halfWidth, points }) => ({ id, surface, halfWidth, points })),
  courses, spawn: location(coast, 230), resetPoints: [location(dam, 28), location(coast, 665), location(forest, 21),
    location(forest, 683), location(palm, 32), location(court, court.path.length - 7)], water: [waterBox, ...sea],
  cliffs: [{ minX: -199, maxX: -194, minZ: -200, maxZ: -132 }], courierSites };

function makeAssets(ground) {
  const facings = walls.map(({ foundation, coping, ...asset }) => asset);
  const assets = [bridge, lookout, chimney, jetty, ...houses, ...facings, ...tors];
  const reserved = [];
  for (const h of [...houses, ...tors]) reserved.push({ ...h, radius: Math.hypot(h.width, h.depth) / 2 + .6 });
  reserved.push({ ...lookout, radius: 5 }, { ...chimney, radius: 2.2 });
  for (let v = -1; v <= jetty.length + 1; v += 2) reserved.push({
    x: jetty.x + Math.sin(jetty.yaw) * v, z: jetty.z + Math.cos(jetty.yaw) * v, radius: jetty.width / 2 + .6,
  });
  let seed = 190701;
  function random() { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 2 ** 32; }
  function free(p, radius) {
    return Math.abs(p.x) + radius < 199 && Math.abs(p.z) + radius < 239 && edgeGap(p.x, p.z) > radius + 1.4
      && bridgeModel.deckAt(p.x, p.z, 5.0 + radius) === null
      && (radius < 0.5 || Math.hypot(p.x - 155, p.z - 113) > 9.5)
      && reserved.every(a => Math.hypot(a.x - p.x, a.z - p.z) > a.radius + radius)
      && walls.every(w => boxGap(p.x, p.z, w) > radius + .3);
  }
  function put(id, p, spec, radius) {
    const item = { id, ...p, ...spec };
    assets.push(item);
    if (radius) reserved.push({ x: p.x, z: p.z, radius });
    return item;
  }
  // Match each railing chord to its arc. The 5.8 m offset leaves room for wheel and shoulder.
  for (const [l, from, to, n, sides] of [[dam, 8, dam.path.length - 7, 8, [-1, 1]],
    [coast, viaductStart, viaductEnd, 5, [-1]]]) {
    for (const side of sides) for (let i = 0; i < n; i++) {
      const a = offset(l.path, mix(from, to, i / n), side * 5.85), b = offset(l.path, mix(from, to, (i + 1) / n), side * 5.85);
      const yaw = round(-Math.atan2(b.z - a.z, b.x - a.x), 5), width = round(Math.hypot(b.x - a.x, b.z - a.z) - .15);
      put('stone-parapet', { x: round((a.x + b.x) / 2), z: round((a.z + b.z) / 2), yaw }, { width, depth: .55, height: 1.05 }, width / 2);
    }
  }
  // Divide each existing 8 m shoulder footprint into two 4 m terraces.
  // The inner flags back the parapet and the lower row bears on the arches.
  for (const [l, start, end, side, top] of [[dam, 17, dam.path.length - 15, -1, crest],
    [dam, 17, dam.path.length - 15, 1, crest], [coast, viaductStart, viaductEnd, -1, 10.5]]) {
    const n = Math.ceil((end - start) / 4);
    for (let i = 0; i < n; i++) {
      const a = offset(l.path, mix(start, end, i / n), side * 9.9);
      const b = offset(l.path, mix(start, end, (i + 1) / n), side * 9.9);
      const x = round((a.x + b.x) / 2), z = round((a.z + b.z) / 2);
      const yaw = round(-Math.atan2(b.z - a.z, b.x - a.x) + Math.PI / 2, 5);
      const depth = round(Math.hypot(b.x - a.x, b.z - a.z) + .08);
      for (const [u, cap] of [[2 * side, top + .28], [-2 * side, top - 1.8]]) {
        const p = { x: round(x + u * Math.cos(yaw), 5), z: round(z - u * Math.sin(yaw), 5), yaw };
        const height = round(cap + (i % 2) * .03 - ground(p.x, p.z));
        assert.ok(height >= .25, 'Shoulder below backing stone');
        const dimensions = { width: 4, depth, height, collides: true };
        if (height >= 3) put('masonry-arch', p, { ...dimensions, bays: 1 });
        else put('quarry-block', p, dimensions);
      }
      reserved.push({ x, z, radius: 2.5 });
    }
  }
  for (const d of [9, forest.path.length * .50, forest.path.length - 28]) {
    const p = offset(forest.path, d);
    put('trail-arch', p, { yaw: round(p.yaw + Math.PI / 2, 5), width: 10, height: 4.9 }, 5.2);
  }
  // Chevron rows follow the outside tangent at each selected apex.
  for (const [l, bends] of [[coast, [[82,202],[144,172],[78,44],[34,10],[85,-80],[107,-141],[153,-84],[174,-18],[143,-180],[-21,-194]]],
    [forest, [[-97,-208],[-178,-141],[-71,-166],[-85,-89],[-16,-107],[-25,-48],[-114,-36],[-170,-24]]],
    [palm, [[-181,147],[-56,222],[0,198],[-85,174]]]]) {
    for (const [i, bend] of bends.entries()) {
      const d = roadAt(l, bend), f = courseFrame(l.path, d - 4).f, g = courseFrame(l.path, d + 4).f;
      const side = Math.sign(f[2] * g[0] - f[0] * g[2]) || 1;
      const p = offset(l.path, d, side * (l.halfWidth + 3.4));
      put('road-chevron', p, { yaw: round(p.yaw + side * .87, 5), count: 2 + i % 2, spacing: 2.1 }, 2);
    }
  }
  put('campus-portal', portal, {}, 4.3);
  for (const [l, start, end, count, side] of [[dam, 8, 110, 8, 1], [coast, 183, 302, 9, 1], [coast, 425, 492, 5, 1],
    [coast, 638, 688, 4, -1], [coast, coast.path.length - 48, coast.path.length - 6, 3, 1], [forest, 33, 64, 3, -1], [palm, 9, 58, 5, -1], [court, court.path.length - 15, court.path.length - 5, 2, 1]]) {
    for (let i = 0; i < count; i++) {
      const flank = l === dam && i % 2 ? -side : side;
      const p = offset(l.path, mix(start, end, i / (count - 1)), flank * (l.halfWidth + (l === dam ? 1.02 : 2.2)));
      put('street-lamp', p, { yaw: round(p.yaw + flank * Math.PI / 2, 5) }, .23);
    }
  }

  // Leave the central sightline open between the two short parapets and seats.
  for (const side of [-1, 1]) {
    put('stone-parapet', { x: lookout.x + side * 4.8, z: -142.3, yaw: 0 }, { width: 5.6, depth: .55, height: .85 }, 2.9);
    put('park-bench', { x: lookout.x + side * 4.8, z: -144.5, yaw: 0 }, {}, 1.4);
    put('street-lamp', { x: lookout.x + side * 8, z: -145.5, yaw: side * 1.57 }, {}, .35);
    put('flowering-tree', { x: lookout.x + side * 4.1, z: -156.4, yaw: side * .7 }, {}, 2.2);
  }

  // Small groups share the same terraces, with the furniture facing the shore or courtyard.
  const gardens = [[151, 109, 29, 29], [88, 117, 21, 33], [116, -67, 20, 49], [-103, 73, 45, 29]];
  function scatter(id, count, zones, make, accept) {
    for (let i = 0; i < count; i++) {
      let placed = false;
      for (let attempt = 0; attempt < 24000; attempt++) {
        const [cx, cz, rx, rz] = zones[(i + Math.floor(attempt / 44)) % zones.length];
        const a = random() * Math.PI * 2, r = Math.sqrt(random());
        const p = { x: round(cx + rx * r * Math.cos(a)), z: round(cz + rz * r * Math.sin(a)), yaw: round(random() * Math.PI * 2, 5) };
        const [spec, radius] = make(i, p);
        if (!free(p, radius) || ground(p.x, p.z) < .18 || !accept(p, spec)) continue;
        put(id, p, spec, radius); placed = true; break;
      }
      assert.ok(placed, `No suitable site for ${id} ${i + 1}`);
    }
  }
  function grounded(p, w, d, inset) {
    const c = Math.cos(p.yaw), s = Math.sin(p.yaw), y = ground(p.x, p.z);
    for (const u of [-w / 2, -w / 4, 0, w / 4, w / 2]) for (const v of [-d / 2, 0, d / 2]) {
      if (Math.abs(ground(p.x + u * c + v * s, p.z - u * s + v * c) - y) > inset) return false;
    }
    return true;
  }
  // Two rows in the pump yard run parallel to the bridge ramps. Stagger
  // their crowns between lamp poles so the carriageway stays lit at night.
  for (const side of [-1, 1]) for (let v = 19.5; v < 65; v += 15) {
    const [x, z] = bridgePoint(side * 8.2, v);
    const p = { x: round(x), z: round(z), yaw: round(bridge.yaw - Math.PI / 2, 5) };
    assert.ok(free(p, 1.5) && grounded(p, 2.4, 1.4, .12), 'Pump yard tree bed clearance');
    put('tree-planter', p, {}, 1.5);
  }
  const highRidges = [[-143,-184,42,34],[-101,-142,31,26],[-57,-156,31,25],[8,-197,30,21],
    [74,-177,24,18],[135,-169,34,28],[111,-208,34,19],[-77,-223,65,13]];
  scatter('mountain-pine', 32, highRidges, () => [{ height: round(6.1 + random() * 4.1), collides: true }, 2.5],
    p => ground(p.x, p.z) >= 29 && edgeGap(p.x, p.z) > 10 && grounded(p, .75, .75, .3) && Math.hypot(p.x - lookout.x, p.z - lookout.z) > 15);
  scatter('boundary-rail', 10, gardens, i => [{ width: 4 + i % 4 }, 4], (p, s) => {
    const house = houses.reduce((a, b) => boxGap(p.x, p.z, a) < boxGap(p.x, p.z, b) ? a : b);
    const [u, v] = local(house, p.x, p.z);
    p.yaw = round(house.yaw + (Math.abs(u) > Math.abs(v) ? Math.PI / 2 : 0), 5);
    return grounded(p, s.width, .45, .12);
  });
  scatter('park-bench', 16, gardens, () => [{}, 1.3], p => {
    const [x, z] = p.z < 0 ? [39, -83] : p.x < 0 ? [jetty.x, jetty.z] : [bridge.x, bridge.z];
    p.yaw = round(Math.atan2(x - p.x, z - p.z), 5);
    return grounded(p, 2, .8, .12);
  });
  scatter('flowering-tree', 22, gardens, () => [{}, 2], p => grounded(p, .55, .55, .14));

  // A low boathouse terrace, upper granite shelves and sheltered reed beds require
  // different elevation bands. Walk the actual mesh contour to find the wet-bank plants.
  const shore = [];
  for (let z = -158; z < bounds.maxZ; z += .61) for (let x = bounds.minX; x < bounds.maxX; x += .67) {
    const y = ground(x, z);
    if (y >= .06 && y <= .42) shore.push({ x: round(x), z: round(z) });
  }
  function plantShore(id, count, rootRadius, target) {
    const candidates = shore.map(p => ({ ...p, key: random() })).sort((a, b) => a.key - b.key);
    let planted = 0;
    for (const { x, z } of candidates) {
      const p = { x, z, yaw: round(random() * 6.28, 5) };
      if (!target(p) || !free(p, rootRadius)) continue;
      put(id, p, id === 'coastal-palm' ? { height: round(5.1 + random() * 3.1) } : {}, rootRadius);
      if (++planted === count) break;
    }
    assert.equal(planted, count, id + ' shoreline sites');
  }
  const inland = p => p.x > waterBox.minX && p.x < waterBox.maxX && p.z <= waterBox.maxZ;
  plantShore('coastal-palm', 22, 2.5, p => inland(p) && p.z > -39 && grounded(p, .45, .45, .15));
  scatter('coastal-palm', 8, [[-118, 80, 26, 24], [-147, 112, 20, 15]],
    () => [{ height: round(6.2 + random() * 2.4) }, 2.5], p => edgeGap(p.x, p.z) < 10 && grounded(p, .45, .45, .15));
  const reedBeds = [[-63, 24], [-19, -4], [1, 33], [-27, 55], [-12, 86], [30, -42]];
  plantShore('reed-clump', 40, .63, p => reedBeds.some(([x, z]) => Math.hypot(p.x - x, p.z - z) < 13) && grounded(p, 1, .85, .13));
  plantShore('reed-clump', 8, .78, p => !inland(p) && grounded(p, 1, .85, .13));

  const bluffs = [[-104, -115, 61, 69], [-8, -151, 59, 44], [54, -51, 38, 66], [-157, 8, 36, 75],
    [149, -133, 44, 68], [-40, 16, 29, 32], [-146, 150, 42, 50]];
  scatter('cliff-outcrop', 34 - tors.length, bluffs, () => {
    const width = round(3.5 + random() * 5.6), depth = round(2.8 + random() * 2.2);
    return [{ width, depth, height: round(2.8 + random() * 5.2), collides: true }, Math.hypot(width, depth) / 2];
  }, (p, s) => grounded(p, s.width, s.depth, .42));
  // Granite boulders sit on rocky headlands rather than open roadside meadows.
  scatter('quarry-block', 28, tors.map(a => [a.x, a.z, 19, 19]), () => [{ width: round(1 + random()), depth: 1,
    height: round(.5 + random() * .7), collides: true }, 1.15], p => {
    const face = tors.reduce((a, b) => boxGap(p.x, p.z, a) < boxGap(p.x, p.z, b) ? a : b);
    p.yaw = round(face.yaw + (random() - .5) * .48, 5);
    return edgeGap(p.x, p.z) > 6 && grounded(p, 2, 1, .15);
  });
  const woods = [[-134, -177, 61, 48], [-75, -130, 74, 65], [-153, -73, 46, 64], [-128, 3, 66, 66],
    [-41, -72, 56, 70], [6, -192, 57, 44], [125, -167, 64, 66], [149, -18, 46, 84],
    [78, 42, 55, 46], [-147, 143, 50, 77], [-50, 188, 71, 43], [66, 180, 65, 48]];
  // Shorter open stands on windward shoulders, tall broadleaves in the
  // protected folds below the saddle. Each root follows the triangular mesh.
  scatter('tree-grove', 70, woods, (i, p) => {
    const exposure = ease((ground(p.x, p.z) - 25) / 24);
    const radius = round(6 + random() * 5.8);
    const height = round(8.1 + random() * 2.8 - 2.6 * exposure);
    const density = (i % 2 ? 6 : 5) - Math.round(exposure);
    return [{ radius, height, density }, radius + .6];
  }, (p, s) => {
    // Check the entire planting ring so that a slope-grounded tree cannot land in the inlet.
    for (let i = 0; i < 12; i++) {
      const a = i * Math.PI / 6;
      if (ground(p.x + s.radius * Math.cos(a), p.z + s.radius * Math.sin(a)) < .55) return false;
    }
    return ground(p.x, p.z) > 1.5;
  });
  // Tighten the canopy at selected descent turns, leaving windows onto the lake.
  const treeBends = [
    [forest, [[-178,-141],[-71,-166],[-73,-115],[-42,-75],[-2,-72],[-114,-36],[-170,-24],[-179,1],[-149,40],[-99,45]]],
    [coast, [[78,44],[83,-54],[147,-114],[153,-51],[174,-18],[177,-105],[143,-180]]],
    [palm, [[-181,147],[-89,211],[-27,168]]],
  ].flatMap(([l, bends]) => bends.map(bend => {
    const p = offset(l.path, roadAt(l, bend), 7);
    return [p.x, p.z, 17, 15];
  }));
  scatter('hillside-tree', 54, treeBends, () => [{ height: round(6.3 + 3.6 * random()) }, 1.7],
    p => edgeGap(p.x, p.z) < 8 && grounded(p, .5, .5, .2));
  return assets;
}
// Grid rows stay compact while road and asset entries can still be diffed individually.
function serialize(pack) {
  const lines = ['{'];
  const entries = Object.entries(pack);
  for (const [i, [key, value]] of entries.entries()) {
    const comma = i === entries.length - 1 ? '' : ',';
    if (key === 'terrain') {
      lines.push(`  "terrain": { "columns": ${columns}, "rows": ${rows}, "color": "${value.color}", "heights": [`);
      for (let row = 0; row < rows; row++) {
        lines.push(`    ${value.heights.slice(row * columns, (row + 1) * columns).join(',')}${row + 1 < rows ? ',' : ''}`);
      }
      lines.push(`  ] }${comma}`);
    } else if (Array.isArray(value)) {
      lines.push(`  "${key}": [`);
      for (const [j, item] of value.entries()) lines.push(`    ${JSON.stringify(item)}${j + 1 < value.length ? ',' : ''}`);
      lines.push(`  ]${comma}`);
    } else {
      lines.push(`  "${key}": ${JSON.stringify(value)}${comma}`);
    }
  }
  return [...lines, '}', ''].join('\n');
}

function segmentBoxDistance(segment, lot) {
  const x = segment.x - lot.x;
  const z = segment.z - lot.z;
  const u = x * lot.c - z * lot.s;
  const v = x * lot.s + z * lot.c;
  const du = segment.dx * lot.c - segment.dz * lot.s;
  const dv = segment.dx * lot.s + segment.dz * lot.c;
  const w = lot.w / 2;
  const d = lot.depth / 2;
  let enter = 0;
  let leave = 1;
  for (const [origin, delta, extent] of [[u, du, w], [v, dv, d]]) {
    if (Math.abs(delta) < 1e-9) {
      if (Math.abs(origin) > extent) enter = Infinity;
      continue;
    }
    const a = (-extent - origin) / delta;
    const b = (extent - origin) / delta;
    enter = Math.max(enter, Math.min(a, b));
    leave = Math.min(leave, Math.max(a, b));
  }
  if (enter <= leave) return 0;

  const pointGap = (a, b) => Math.hypot(Math.max(0, Math.abs(a) - w), Math.max(0, Math.abs(b) - d));
  let distance = Math.min(pointGap(u, v), pointGap(u + du, v + dv));
  for (const a of [-w, w]) for (const b of [-d, d]) {
    const t = clamp(((a - u) * du + (b - v) * dv) * segment.ratio, 0, 1);
    distance = Math.min(distance, Math.hypot(u + t * du - a, v + t * dv - b));
  }
  return distance;
}

function checkJunctions(scene) {
  const h = scene.provider.rideElevation;
  for (const [incoming, outgoing, step, y] of [[palm, dam, westStep, crest], [dam, coast, eastStep, crest],
    [coast, forest, passStep, summit], [forest, palm, coveStep, 5.4]]) {
    const [x, z] = outgoing.points[0], length = Math.hypot(...step);
    assert.deepEqual(incoming.points.at(-1), [x, z]);
    for (let d = -16; d <= 16; d += .25) {
      const l = d < 0 ? incoming : outgoing, station = d < 0 ? l.path.length + d : d;
      const { p, f, side } = courseFrame(l.path, station);
      assert.ok(Math.hypot(p[0] - x - d * step[0] / length, p[2] - z - d * step[1] / length) < .0001 &&
        (f[0] * step[0] + f[2] * step[1]) / length > .999999, l.id + ' junction tangent');
      assert.equal(profiles.get(l.path)(station), y);
      for (const u of [-l.halfWidth, 0, l.halfWidth]) {
        assert.ok(Math.abs(h(p[0] + side[0] * u, p[2] + side[2] * u) - y) < .001, l.id + ' level junction bench');
      }
    }
  }
  for (let d = 195; d <= 251; d += .5) {
    const { p, side } = courseFrame(coast.path, d);
    for (const u of [-10, -4, 0, 4, 10]) {
      assert.ok(Math.abs(h(p[0] + side[0] * u, p[2] + side[2] * u) - stationFloor) < .001, 'Spawn shoulder or bridge cut');
    }
  }
}

function checkRoads(scene) {
  // 4.1.0 revision 3. Retain all 2,695 road-adjacent height samples including
  // the diagonal neighbours used by the wheel contact interpolation.
  const roadbed = base.terrain.heights.filter((_, i) =>
    edgeGap(bounds.minX + i % columns * dx, bounds.minZ + Math.floor(i / columns) * dz) <= roadBuffer);
  assert.equal(createHash('sha256').update(JSON.stringify(roadbed)).digest('hex'),
    'd2b4d13031cf867275ba4e54c7aecc6ed112c22c96947743e7fdddedc43cb9e0', 'Tai Tam revision 3 roadbed elevations');
  const { rideElevation: h, safeToRide, surfaceKindAt, flyoverAt, waterHazardAt } = scene.provider;
  const { footprints, bridges } = scene.authoring;
  const bridgePiers = new Set(bridges[0].piers.map(p => p.x + ',' + p.z));
  let clearance = Infinity;
  const stats = [];
  for (const l of scene.authoring.lanes) {
    const { path, id, halfWidth: w } = l;
    const deck = id === fly.id;
    const index = indexStreets([path], 32);
    for (const lot of footprints) {
      if (deck && bridgePiers.has(lot.x + ',' + lot.z)) continue;
      for (const seg of index.get(streetCell(lot.x, lot.z)) ?? []) {
        const gap = segmentBoxDistance(seg, lot) - w;
        assert.ok(gap >= 1, `${id} only ${round(gap, 3)} m from solid at ${lot.x},${lot.z}`);
        clearance = Math.min(clearance, gap);
      }
    }
    let grade = 0, crossfall = 0, atGrade, atCross;
    const n = Math.ceil(path.length / .16);
    for (let i = 0; i <= n; i++) {
      const d = path.length * i / n, { p, f, side } = courseFrame(path, d);
      const height = (offset, step = 0) => h(p[0] + side[0] * offset + f[0] * step, p[2] + side[2] * offset + f[2] * step);
      const onBridge = deck && flyoverAt(p[0], p[2]) !== null;
      for (const u of [-w, 0, w]) {
        const x = p[0] + side[0] * u, z = p[2] + side[2] * u;
        assert.ok(height(u) > .5 && !waterHazardAt(x, z), id + ' wet edge');
      }
      if (onBridge) continue;
      let g = 0, cross = 0;
      for (let track = 0; track <= 18; track++) {
        const u = w * (track / 9 - 1);
        g = Math.max(g, Math.abs(height(u, .025) - height(u, -.025)) / .05);
        cross = Math.max(cross, Math.abs(height(u + .025) - height(u - .025)) / .05);
      }
      if (g > grade) { grade = g; atGrade = [round(d), round(p[0]), round(p[2])]; }
      if (cross > crossfall) { crossfall = cross; atCross = [round(d), round(p[0]), round(p[2])]; }
    }
    assert.ok(grade <= (l.surface === 'gravel' ? .12 : .08), id + ' grade ' + grade + ' at ' + atGrade);
    assert.ok(crossfall <= .015, id + ' crossfall ' + crossfall + ' at ' + atCross);
    stats.push({ id, meters: round(path.length), grade: round(grade * 100), crossfall: round(crossfall * 100) });
  }
  console.table(stats);
  const crossing = bridges[0];
  let rampGrade = 0;
  for (const sign of [-1, 1]) {
    const u = sign * crossing.half;
    rampGrade = Math.max(rampGrade, (crossing.height(sign, crossing.w) - crossing.height(sign, crossing.run)) / (crossing.run - crossing.w));
    for (const v of [0, crossing.w, crossing.run / 2, crossing.run - .02]) {
      const [ax,, az] = crossing.point(u - crossing.w + .02, 0, v), [bx,, bz] = crossing.point(u + crossing.w - .02, 0, v);
      assert.ok(Math.abs(flyoverAt(ax, az) - flyoverAt(bx, bz)) < .001, 'Bridge crossfall');
    }
  }
  assert.ok(rampGrade <= .12, 'Catalog bridge approaches must meet the standard ramp slope');
  console.log('Manufactured bridge ramp grade ' + round(rampGrade * 100) + '%, level across its width.');
  for (const event of scene.events) {
    assert.equal(event.supportsReverse, true, event.id);
    for (const direction of ['forward', 'reverse']) {
      const { p, f, side, half } = getCourseVariant(event, { direction }).gates[0];
      for (let back = 0; back <= 6; back += .25) for (const u of [-half + .15, 0, half - .15]) {
        const x = p[0] - back * f[0] + u * side[0], z = p[2] - back * f[2] + u * side[2];
        assert.ok(safeToRide(x, z) && surfaceKindAt(x, z) !== 'grass' && (!event.flyover || flyoverAt(x, z) === null), event.id + ' ' + direction + ' approach');
      }
    }
  }
  for (const site of courierSites) {
    const gate = scene.events.find(e => e.id === site.courseId).gates[site.gateIndex];
    assert.ok(gate.rise <= 1.2 && safeToRide(gate.p[0], gate.p[2]) && surfaceKindAt(gate.p[0], gate.p[2]) !== 'grass');
  }
  console.log(`Minimum solid clearance ${round(clearance, 3)} m; eight 6 m approaches and eight courier gates clear.`);
}

function checkScenery(scene, pack) {
  const h = scene.provider.rideElevation;
  for (const a of [...houses, ...walls, lookout, portal,
    { ...chimney, width: chimney.width * 1.15, depth: chimney.width * 1.15 }, ...pack.assets.filter(s => s.id === 'trail-arch' ||
      s.id === 'cliff-outcrop' || (s.id === 'stone-parapet' && Math.hypot(s.x - lookout.x, s.z - lookout.z) < 15))]) {
    const w = a.width ?? 8, d = a.depth ?? (['trail-arch', 'campus-portal'].includes(a.id) ? 1.2 : 8);
    const c = Math.cos(a.yaw), s = Math.sin(a.yaw), level = h(a.x, a.z);
    for (const u of [-w / 2, -w / 4, 0, w / 4, w / 2]) for (const v of [-d / 2, 0, d / 2]) {
      const delta = level - h(a.x + u * c + v * s, a.z - u * s + v * c);
      const supported = a.id === 'cliff-outcrop' ? delta <= .45 : a.id === 'masonry-arch' ? delta <= .22 : Math.abs(delta) <= .22;
      assert.ok(supported, `${a.id} at ${a.x},${a.z} foundation differs by ${round(delta)} m`);
    }
  }
  for (const wall of walls) {
    const base = h(wall.x, wall.z);
    assert.ok(Math.abs(base + wall.height - wall.coping) < .04, 'Arch cornice meets its stepped coping');
    if (wall.foundation === pool) assert.ok(Math.abs(base - pool) < .03 && !scene.provider.waterHazardAt(wall.x, wall.z), 'Dry tailrace');
  }
  assert.equal(h(lookout.x, lookout.z), summit);
  // The two western peaks and the east rim stand well above the pass, with
  // the saddle between them low enough to preserve a distinct skyline.
  for (const [x, z] of [[-109, -235], [-42, -239], [142, -229]]) {
    assert.ok(h(x, z) > summit + 20, 'Missing highland crest');
  }
  assert.ok(h(-70, -237) < summit + 8, 'Western saddle filled in');
  // Sightlines from standing height on the pavilion's lake-facing terrace.
  const eyeX = lookout.x, eyeZ = lookout.z + 11, eyeY = h(eyeX, eyeZ) + 1.65;
  for (const [x, z] of [damWest, [-37, 120], damEast, [-53, 55], [5, -15], [19, -51]]) {
    const target = Math.max(waterBox.level, h(x, z)) + .2;
    for (let i = 1; i < 200; i++) {
      const t = i / 200;
      assert.ok(h(mix(eyeX, x, t), mix(eyeZ, z, t)) < mix(eyeY, target, t), 'Terrain obscures the summit panorama');
    }
  }
  assert.ok(scene.provider.getReflectionBounds().length && scene.provider.waterHazardAt(-49, 55));
  const faces = { coast: 0, ravine: 0, summit: 0 };
  const heights = pack.terrain.heights;
  for (let r = 0; r < rows - 1; r++) for (let col = 0; col < columns - 1; col++) {
    const x = bounds.minX + (col + .5) * dx, z = bounds.minZ + (r + .5) * dz;
    if (edgeGap(x, z) < 7) continue;
    const i = r * columns + col, [a, b, c, d] = [heights[i], heights[i + 1], heights[i + columns + 1], heights[i + columns]];
    const zone = z < -145 ? 'summit' : x < -63 ? 'ravine' : 'coast';
    for (const slope of [Math.hypot((b - a) / dx, (c - b) / dz), Math.hypot((c - d) / dx, (d - a) / dz)]) if (slope > 1) faces[zone]++;
  }
  for (const count of Object.values(faces)) assert.ok(count >= 8, 'Missing exposed granite escarpment');
  console.log('Off-road terrain faces steeper than 45 degrees', faces);
}
function checkShoreline(scene, pack) {
  const { rideElevation: h, waterHazardAt } = scene.provider;
  for (const [i, a] of pack.water.entries()) {
    assert.equal(a.level, .02);
    for (const b of pack.water.slice(i + 1)) {
      assert.ok(Math.min(a.maxX, b.maxX) <= Math.max(a.minX, b.minX) ||
        Math.min(a.maxZ, b.maxZ) <= Math.max(a.minZ, b.minZ), 'Overlapping reflective water planes');
    }
  }
  for (let r = 0; r < rows; r++) for (let c = 0; c < columns; c++) {
    const x = bounds.minX + c * dx, z = bounds.minZ + r * dz, level = h(x, z);
    if (c === 0 || c === columns - 1 || r === rows - 1) {
      assert.ok(level >= -2.5 && level <= -1 && waterHazardAt(x, z), 'Exposed coastal map edge');
    }
    if (level < .02) assert.ok(waterHazardAt(x, z), 'Submerged terrain outside interior water');
    if (r === 0 && Math.abs(x) <= 150) assert.ok(level > 15, 'Northern highland ridgeline');
  }
  // Water follows the actual mesh edges, including its NW–SE diagonals.
  // The tributaries must reach the reservoir and the three coves the sea.
  const wet = new Uint8Array(rows * columns);
  function flood(start, region) {
    const pending = [start];
    while (pending.length) {
      const i = pending.pop();
      if (wet[i] || pack.terrain.heights[i] >= waterBox.level) continue;
      wet[i] = region;
      for (const j of [i - 1, i + 1, i - columns, i + columns, i - columns - 1, i + columns + 1]) {
        if (j >= 0 && j < wet.length && Math.abs(i % columns - j % columns) <= 1) pending.push(j);
      }
    }
  }
  const cell = (x, z) => Math.round((z - bounds.minZ) / dz) * columns + Math.round((x - bounds.minX) / dx);
  flood(0, 1);
  flood(cell(-49, 55), 2);
  assert.ok(pack.terrain.heights.every((v, i) => v >= waterBox.level || wet[i]), 'Isolated pool');
  for (const [x, z] of [[-187, -95], [182, 29], [38, 220]]) assert.equal(wet[cell(x, z)], 1, 'Closed sea cove');
  for (const [x, z] of [[-39, 13], [-18, 74], [49, -67]]) assert.equal(wet[cell(x, z)], 2, 'Closed reservoir inlet');
  assert.ok(!waterHazardAt(-18, -10), 'Headland between side arms submerged');
  const root = h(jetty.x, jetty.z);
  const bed = (u, v) => h(jetty.x + u * Math.cos(jetty.yaw) + v * Math.sin(jetty.yaw),
    jetty.z - u * Math.sin(jetty.yaw) + v * Math.cos(jetty.yaw));
  assert.ok(root > .02 && root < .5 && bed(-jetty.width / 2, 0) >= root + .52, 'Jetty foot must meet the dry bank');
  assert.ok(bed(0, jetty.length) < .02, 'Jetty head must reach open water');
  for (let v = .4; v <= jetty.length - .4; v += .2) for (const side of [-1, 1]) {
    const floor = bed(side * (jetty.width / 2 - .24), v);
    assert.ok(floor >= root - 3.2 && floor < root + .52, 'Jetty pile misses bed or deck is buried');
  }
}

function verifyCourseSurfaces(pack, events) {
  const query = createWorldQuery(pack.id, pack.mapRevision);
  assert.ok(courseIsLoop(events[0]), 'The endurance finish must close the loop');
  const expectedSurfaces = [['paved', 'gravel'], ['paved'], ['gravel'], ['paved']];
  for (const [i, event] of events.entries()) {
    const surfaces = new Set();
    for (let d = 0; d < event.length; d += 2) surfaces.add(query.courseSurfaceKind(event, along(event.path, d)));
    assert.deepEqual([...surfaces].sort(), expectedSurfaces[i].toSorted(), `${event.id} route surfaces`);
  }

  const [, lower, , upper] = events;
  const [x, , z] = upper.gates[1].p;
  const lift = query.flyoverAt(x, z) - query.rideElevation(x, z);
  assert.ok(Math.hypot(x - bridge.x, z - bridge.z) < .05 && lift >= 5.5, 'Flyover gate must cross above Tai Tam Road');
  assert.ok(query.safeToRide(x, z) && query.surfaceKindAt(x, z) === 'paved', 'Lower road must remain open under the deck');
  assert.ok(Math.hypot(x - lower.gates[1].p[0], z - lower.gates[1].p[2]) <= .31, 'Bridge and underpass gates must overlap in plan');
  for (const event of [lower, upper]) {
    const gate = event.gates[1];
    const [x, y, z] = query.courseGround(event, gate.p);
    const point = (height, offset) => [x + gate.f[0] * offset, height, z + gate.f[2] * offset];
    assert.ok(crossesRaceLine(gate, point(y, -.3), point(y, .3), event, query) > 0);
    const wrong = y + (event.flyover ? -lift : lift);
    assert.equal(crossesRaceLine(gate, point(wrong, -.3), point(wrong, .3), event, query), null);
  }
  console.log(`Crossing: separate timing gates at both levels, with ${round(lift, 2)} m from the lower road to the bridge deck.`);
}

// Separating axes in plan. Shared strip edges are allowed at the precision
// of the uploaded float mesh, but two road faces cannot cover the same area.
function facesOverlap(a, b) {
  for (const face of [a, b]) for (let i = 0; i < 3; i++) {
    const [x, z] = face[i], [endX, endZ] = face[(i + 1) % 3];
    const nx = z - endZ, nz = endX - x;
    const project = ([u, v]) => nx * u + nz * v;
    const pa = a.map(project), pb = b.map(project);
    if (Math.min(Math.max(...pa), Math.max(...pb)) - Math.max(Math.min(...pa), Math.min(...pb)) <= .00005 * Math.hypot(nx, nz)) return false;
  }
  return true;
}
function checkStationMesh(pack) {
  const { vertices, indices } = readShapeGeometry(road);
  const faces = [];
  const bridgeFeet = [-1, 1].flatMap(sign => [-1, 1].map(edge => [sign * toeU + edge * bridgeModel.w, toeV]));
  const roadToeHeights = new Map();
  let clearance = Infinity;
  for (let i = 0; i < indices.length; i += 3) {
    const first = 11 * indices[i];
    const [u, v] = local(bridge, vertices[first], vertices[first + 2]);
    if (Math.abs(u) > 22 || v < -4 || v > 82) continue;
    const face = [], xs = [], zs = [], ys = [];
    for (let j = i; j < i + 3; j++) {
      const k = 11 * indices[j], x = vertices[k], z = vertices[k + 2];
      const uv = local(bridge, x, z);
      face.push(uv); xs.push(x); zs.push(z); ys.push(vertices[k + 1]);
      if (vertices[k + 10] >= 0) continue; // The marked highway is open beneath the span.
      assert.ok(uv[1] >= toeV - .00005 && Math.abs(uv[0]) >= coast.halfWidth - .00005, 'Yard road over landing or highway');
      for (const [n, [fu, fv]] of bridgeFeet.entries()) {
        if (Math.hypot(uv[0] - fu, uv[1] - fv) < .00005) roadToeHeights.set(n, vertices[k + 1]);
      }
    }
    faces.push({ face, lo: Math.min(...zs), hi: Math.max(...zs) });
    // Terrain is piecewise planar. Its maximum over every touched grid cell
    // bounds both terrain triangles, including the diagonal between wheel tracks.
    if (v < -2 || v > 71) continue;
    const col0 = Math.floor((Math.min(...xs) - bounds.minX) / dx), col1 = Math.ceil((Math.max(...xs) - bounds.minX) / dx);
    const row0 = Math.floor((Math.min(...zs) - bounds.minZ) / dz), row1 = Math.ceil((Math.max(...zs) - bounds.minZ) / dz);
    for (let r = row0; r <= row1; r++) for (let c = col0; c <= col1; c++) {
      clearance = Math.min(clearance, Math.min(...ys) - pack.terrain.heights[r * columns + c]);
    }
  }
  assert.equal(roadToeHeights.size, 4, 'Road mesh must meet both outside corners of each bridge landing');
  assert.ok(clearance > .01, 'Station embankment intersects the pavement');
  faces.sort((a, b) => a.lo - b.lo);
  for (const [i, a] of faces.entries()) {
    for (let j = i + 1; j < faces.length && faces[j].lo < a.hi; j++) {
      if (facesOverlap(a.face, faces[j].face)) assert.fail('Station road triangles overlap ' + JSON.stringify([a.face, faces[j].face]));
    }
  }
  // Check the emitted upper face of the landing against the adjoining road
  // corner, including the small height bias of the two surface materials.
  const deck = readShapeGeometry(scenery).vertices;
  for (const [i, [u, v]] of bridgeFeet.entries()) {
    const [x, z] = bridgePoint(u, v);
    let lip = Infinity;
    for (let k = 0; k < deck.length; k += 11) {
      if (deck[k + 4] > .99 && Math.hypot(deck[k] - x, deck[k + 2] - z) < .00005) {
        lip = Math.min(lip, Math.abs(deck[k + 1] - roadToeHeights.get(i)));
      }
    }
    assert.ok(lip < .02, 'Road and bridge landing must meet within 2 cm in height');
  }
  console.log(faces.length + ' station road triangles checked, minimum vertical terrain clearance ' + round(clearance, 3) + ' m.');
}

function verifyGeometry(pack, scene) {
  checkStationMesh(pack);
  const tally = id => pack.assets.filter(a => a.id === id).length;
  for (const [id, lo, hi] of [['tree-grove', 55, 75], ['cliff-outcrop', 28, 40], ['colonial-house', 10, 14],
    ['valve-tower', 0, 0], ['brick-chimney', 1, 1], ['timber-jetty', 1, 1], ['mountain-pine', 24, 32],
    ['coastal-palm', 22, 32], ['flowering-tree', 20, 28], ['reed-clump', 35, 640], ['trail-arch', 3, 4], ['road-chevron', 18, 26], ['street-lamp', 35, 640]]) {
    assert.ok(tally(id) >= lo && tally(id) <= hi, id + ' count ' + tally(id));
  }
  const trees = pack.assets.reduce((n, a) => n + (a.density ?? 0), 0);
  assert.ok(trees >= 300 && trees <= 410);
  assert.equal(lampSites.length, tally('street-lamp'));
  for (const root of treeSites) assert.ok(!scene.provider.waterHazardAt(root.x, root.z), 'Submerged tree anchor');
  assert.equal(treeSites.length, trees + tally('mountain-pine') + tally('hillside-tree') + tally('coastal-palm') + tally('flowering-tree'));
  const stats = {};
  for (const [name, shape] of Object.entries({ terrain, road, scenery, foliage, water })) {
    const { vertices, indices } = readShapeGeometry(shape);
    assert.ok(vertices.length && indices.length && vertices.every(Number.isFinite), name + ' invalid mesh');
    stats[name] = indices.length / 3;
  }
  const total = Object.values(stats).reduce((sum, n) => sum + n, 0);
  console.log('Full-detail triangles', stats, 'total', total);
  assert.equal(stats.terrain, (columns - 1) * (rows - 1) * 2);
  assert.equal(stats.water, 2 * pack.water.length + 8, 'Interior water rectangles and four outer sea strips');
  assert.ok(total <= 175_000, 'Triangle budget exceeded: ' + total);
  console.log(trees + ' grove trees, ' + treeSites.length + ' foliage anchors, ' + lampSites.length + ' registered lamps.');
}
async function verifyRaces(events, stationParking) {
  const range = [[2600, 3500], [1100, 1600], [1000, 1450], [25, 180]];
  const source = await readFile(new URL('./lib/drive-path.js', import.meta.url), 'utf8');
  let trial, mode;
  class AuditedTrial extends TimeTrial {
    constructor(event) {
      super(event);
      this.raceMode = mode;
      this.aiCount = 3;
      trial = this;
    }
  }
  // The production trial records every race rejoin, including water and cliff recovery.
  const ride = runInNewContext(`${source}\nrideTest;`, {
    TimeTrial: AuditedTrial, along, clamp, subtract, plannedSpeed, MAX_SPRINT_SPEED, medalName,
  });
  for (const [i, event] of events.entries()) {
    const [min, max] = range[i];
    assert.ok(event.length >= min && event.length <= max, `${event.id}: ${round(event.length)} m outside ${min}–${max} m`);
    const maxSeconds = Math.ceil(event.length / 5) + 30;
    const describe = run => `${event.id}: ${JSON.stringify(run)}`;
    for (const direction of ['forward', 'reverse']) {
      const route = getCourseVariant(event, { direction });
      mode = 'solo';
      const run = ride(route, false, maxSeconds);
      assert.equal(run.phase, 'done', describe(run));
      assert.equal(run.passed, route.gates.length, describe(run));
      assert.equal(trial.lastRejoin, -Infinity, event.id + ' solo rejoin');
      mode = 'team';
      const player = ride(route, false, maxSeconds);
      assert.equal(player.phase, 'done', describe(player));
      assert.equal(player.passed, route.gates.length, describe(player));
      assert.equal(trial.lastRejoin, -Infinity, event.id + ' team rejoin');
      assert.equal(trial.rivals.length, 3);
      // The game settles the player at the line. Clear the lane before timing the remaining riders.
      trial.rider.position = [...stationParking];
      for (let i = 0; i < 45 / PHYSICS_STEP && trial.rivals.some(actor => actor.finished === null); i++) {
        trial.trafficElapsed += PHYSICS_STEP;
        stepRivals(trial, PHYSICS_STEP);
        trial.elapsed += PHYSICS_STEP * 1000;
      }
      for (const actor of trial.rivals) {
        assert.ok(Number.isFinite(actor.finished) && actor.splits.length === route.gates.length,
          `${event.id} rival ${actor.name}: finish ${actor.finished}, ${actor.splits.length}/${route.gates.length} gates, progress ${actor.progress}/${event.length}, clock ${actor.clock}/${actor.run.time} ms`);
      }
      const finishes = trial.rivals.map(actor => round(actor.finished / 1000, 3)).join(', ');
      console.log(`${event.id} ${direction} (${round(event.length, 1)} m): solo ${run.elapsed/1000} s, team ${player.elapsed/1000} s, AI ${finishes} s.`);
    }
  }
}

const bare = createMapPackageScene({ ...base, assets: [bridge] });
const generated = { ...base, assets: makeAssets(bare.provider.rideElevation) };
const text = serialize(generated);
const bytes = Buffer.byteLength(text);
assert.ok(bytes <= 220_000, 'Package exceeds the 220,000-byte budget');
assert.equal(generated.courierSites.length, 8);
assert.ok(generated.assets.length >= 430 && generated.assets.length <= 600, 'Asset count ' + generated.assets.length);
const pack = parseMapPackage(text);
const scene = createMapPackageScene(pack);
console.log(`${pack.id}@${pack.mapRevision}: ${bytes} bytes, ${columns} × ${rows}, ${pack.assets.length} assets.`);
checkRoads(scene);
checkJunctions(scene);
checkScenery(scene, pack);
checkShoreline(scene, pack);
const storage = new Map();
setStorage({ getItem: key => storage.get(key) ?? null, setItem: (key, value) => storage.set(key, value) });
assert.equal(installMapPackage(text).id, pack.id);
setActiveCampus(pack.id);
buildRidingScene(pack.id);
verifyGeometry(pack, scene);
const events = coursesByCampus[pack.id];
verifyCourseSurfaces(pack, events);
await verifyRaces(events, scene.arrival.p);
if (process.argv.includes('--check')) {
  const current = (await readFile(output, 'utf8')).replaceAll('\r\n', '\n');
  assert.ok(current === text, 'Stale Tai Tam package. Run node scripts/generate-tai-tam-tuk.mjs to regenerate.');
  console.log('Verified src/world/maps/packs/tai-tam-tuk.json matches the generator.');
} else {
  await writeFile(output, text, 'utf8');
  console.log('Wrote src/world/maps/packs/tai-tam-tuk.json after all checks passed.');
}
