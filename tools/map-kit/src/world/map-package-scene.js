// @ts-check
import { frontageMaterial as finish, groundCover, londonBoundaryRail } from '../data/map-assets.js';
import { add, clamp, mix, ROAD_Y, scale, WATER_Y } from '../core/math.js';
import { flyoverClearance } from '../data/traffic.js';
import { terrainStepRules } from '../data/surfaces.js';
import { facadeMaterials, mapAuthoringLimits as limits, mapColliderMargin, mapTerrainAppearance, mapTrafficSiteRules } from '../data/map-authoring.js';
import {
  emitRockBench, emitTransferPlant, emitPortalCrane, emitSawtoothHall, emitLockGate, emitCampusArcade, emitCycleShelter,
  emitFloweringTree, emitMountainTree, emitMasonryArch, emitStoneParapet,
  emitColonialHouse, emitTreeGrove, emitCliffOutcrop, emitCoastalPalm, emitTrailArch, emitRoadChevron,
  emitValveTower, emitBrickChimney, emitTimberJetty, emitMountainPine, emitParkBackdropHill,
  emitReedClump, emitParkPavilion, emitFrontageCourse, emitBoundaryRail, emitSashWindow, emitCantedBay, emitSteppedGable,
  createCycleFootbridge, emitCycleFootbridge, emitCampusPortal, emitBarrier, emitParkBench, emitQuarryBlock, emitStreetLamp, emitStreetTreeBed,
} from './assets/index.js';
import {
  addLampSite, along, courseFrame, foliage, campusFootprint, closeToBlock, emitTerrain, indexFootprint, indexStreets, joinTrack,
  makeCourse, nearestPathSpot, offsetVertex, ribbon, road, scenery, street, streetCell, streetGapSquared, treeSites, water,
} from './geometry.js';
import { MapPackageError } from './map-package-format.js';
import { courseDeckRiseAt } from './query.js';

/** @typedef {import('./map-package-format.js').MapPackage} MapPackage */
/** @typedef {import('./map-package-format.js').MapAsset} MapAsset */
/** @typedef {import('./map-package-format.js').MapSpawn} MapSpawn */
/** @typedef {ReturnType<typeof street>} RoadPath */
/** @typedef {{scenery: Pick<typeof scenery, 'box' | 'quad' | 'tube' | 'triangle'>, foliage: Pick<typeof foliage, 'ellipsoid'|'tube'|'triangle'>, footprint?: (x: number, z: number, width: number, depth: number, yaw: number, height: number) => void, lamp?: (position: number[]) => void, treeSite?: (x: number, z: number, radius: number) => void, groundOffset?: (x: number, z: number) => number}} MapAssetSinks */

/** @param {MapAsset} spec @param {MapAssetSinks} sinks */
function emitMapAsset(spec, sinks) {
  switch (spec.id) {
    case 'rock-bench': return emitRockBench(spec,sinks);
    case 'transfer-plant': return emitTransferPlant(spec,sinks);
    case 'portal-crane': return emitPortalCrane(spec,sinks);
    case 'sawtooth-hall': return emitSawtoothHall(spec,sinks);
    case 'cycle-shelter': return emitCycleShelter(spec,sinks);
    case 'campus-arcade': return emitCampusArcade(spec,sinks);
    case 'lock-gate': return emitLockGate(spec,sinks);
    case 'sash-window': return emitSashWindow({...spec,...facadeMaterials},{masonry:sinks.scenery});
    case 'canted-bay': return emitCantedBay({...spec,...facadeMaterials,projection:Math.min(1.5,spec.width*.2)},{masonry:sinks.scenery});
    case 'stepped-gable': return emitSteppedGable({...spec,...facadeMaterials},{masonry:sinks.scenery});
    case 'boundary-rail': {
      const {x,z,width,yaw}=spec, dx=Math.cos(yaw)*width/2,dz=-Math.sin(yaw)*width/2;
      sinks.footprint?.(x,z,width,.39,yaw,londonBoundaryRail.height);
      return emitBoundaryRail({from:[x-dx,z-dz],to:[x+dx,z+dz],style:londonBoundaryRail,endPost:true},sinks);
    }
    case 'colonial-house': return emitColonialHouse(spec, sinks);
    case 'tree-grove': return emitTreeGrove(spec, sinks);
    case 'cliff-outcrop': return emitCliffOutcrop(spec, sinks);
    case 'coastal-palm': return emitCoastalPalm(spec, sinks);
    case 'trail-arch': return emitTrailArch(spec, sinks);
    case 'road-chevron': return emitRoadChevron(spec, sinks);
    case 'valve-tower': return emitValveTower(spec, sinks);
    case 'brick-chimney': return emitBrickChimney(spec, sinks);
    case 'timber-jetty': return emitTimberJetty(spec, sinks);
    case 'mountain-pine': return emitMountainPine(spec, sinks);
    case 'hillside-tree':
      return emitMountainTree(
        { x: spec.x, y: 0, z: spec.z, height: spec.height, roadside: true, withTrunk: true },
        {
          scenery: sinks.scenery,
          foliage: sinks.foliage,
          trunkFootprint: (root, top, radius) =>
            sinks.footprint?.(root[0], root[2], Math.max(0.38, radius * 2.1), Math.max(0.38, radius * 2.1), 0, Math.max(2.2, top[1])),
        },
      );
    case 'masonry-arch': return emitMasonryArch(spec, sinks);
    case 'stone-parapet': return emitStoneParapet(spec, sinks);
    case 'flowering-tree':
      sinks.footprint?.(spec.x, spec.z, .46, .46, 0, 2.4);
      return emitFloweringTree({ ...spec, y: 0, size: 1 }, sinks);
    case 'reed-clump': return emitReedClump({ ...spec, y: -.08 }, sinks);
    case 'park-pavilion': return emitParkPavilion(spec, sinks);
    case 'campus-portal': return emitCampusPortal(spec,sinks);
    case 'tree-planter': return emitStreetTreeBed(spec,sinks);
    case 'barrier': return emitBarrier(spec, sinks);
    case 'quarry-block': return emitQuarryBlock(spec, sinks);
    // lift() adds the centre elevation once. Feet only need the difference.
    case 'park-bench': return emitParkBench(spec, {scenery:sinks.scenery,groundAt:sinks.groundOffset});
    case 'street-lamp': return emitStreetLamp({ ...spec, direction: [Math.cos(spec.yaw), 0, -Math.sin(spec.yaw)] }, sinks);
  }
}

/** Only a trusted build can supply a replacement. Package JSON never supplies
 * callbacks, and the physics pass still uses the original asset definitions.
 * @typedef {(spec:Readonly<MapAsset>, sinks:{
 * scenery: Pick<import('../core/shape.js').Shape, 'indices'|'vertex'> & {vertices:ArrayLike<number>},
 * groundAt:(x:number,z:number)=>number, lamp:(position:number[])=>void
 * })=>boolean} DecorationRenderer
 */
/** @param {MapPackage} pack @param {{decorate?:DecorationRenderer}} [options] */
export function createMapPackageScene(pack, {decorate} = {}) {
  const { bounds, terrain, roads, courses, spawn, resetPoints, assets, courierSites = [], water: ponds = [], cliffs = [] } = pack;
  const { minX, maxX, minZ, maxZ } = bounds;
  const { rows, columns, heights, color } = terrain;
  const dx = (maxX - minX) / (columns - 1), dz = (maxZ - minZ) / (rows - 1);
  /** @param {number} column @param {number} row */
  const height = (column, row) => heights[row * columns + column];

  /** @param {number} x @param {number} z */
  function rideElevation(x, z) {
    const gx = clamp((x - minX) / dx, 0, columns - 1), gz = clamp((z - minZ) / dz, 0, rows - 1);
    const column = Math.min(columns - 2, Math.floor(gx)), row = Math.min(rows - 2, Math.floor(gz));
    const u = gx - column, v = gz - row;
    const a = height(column, row), b = height(column + 1, row);
    const c = height(column + 1, row + 1), d = height(column, row + 1);
    return u >= v ? a + u * (b - a) + v * (c - b) : a + v * (d - a) + u * (c - d);
  }

  /** @param {number} x @param {number} z */
  const inside = (x, z) => x >= minX && x <= maxX && z >= minZ && z <= maxZ;
  const belowBoundary = heights.reduce((lowest, h) => Math.min(lowest, h), Infinity) - ROAD_Y;
  const lanes = roads.map(spec => ({ ...spec, path: street(spec.points, spec.halfWidth) }));
  if (lanes.reduce((sum, lane) => sum + lane.path.length, 0) > limits.roadMeters) throw new MapPackageError('roads', 'total paved and gravel length exceeds ' + limits.roadMeters + ' m');
  for (const lane of lanes) {
    if (lane.path.rows.some((/** @type {{ p: number[] }} */ { p: [x, , z] }) => !inside(x, z))) throw new MapPackageError(lane.id, 'smoothed road leaves map bounds');
  }
  const paths = lanes.map(lane => lane.path);
  const laneById = new Map(lanes.map(lane => [lane.id, lane]));
  const streetIndex = indexStreets(paths);
  const terrainSurface = new Map(lanes.map(lane => [lane.path, lane.surface]));
  const assetsAtHeight = assets.map(spec => ({ spec, y: rideElevation(spec.x, spec.z) }));
  /** @type {ReturnType<typeof campusFootprint>[]} */
  const footprints = [];
  /** @type {Map<ReturnType<typeof campusFootprint>, ReturnType<typeof createCycleFootbridge>>} */
  const pierBridges = new Map();
  const bridges = assets.flatMap(spec => spec.id === 'cycle-footbridge' ? [createCycleFootbridge(spec,rideElevation)] : []);
  for(const bridge of bridges) {
    for(const side of [-1,1]) for(const v of [-bridge.w,bridge.run+4]) {
      const [x,,z]=bridge.point(side*(bridge.half+bridge.w),0,v);
      if(!inside(x,z)) throw new MapPackageError('cycle-footbridge','place both ramps within the map bounds');
    }
    for (const pier of bridge.piers) {
      const footprint = campusFootprint(pier.x, pier.z, pier.width, pier.depth, bridge.yaw, pier.high);
      footprints.push(footprint);
      pierBridges.set(footprint, bridge);
    }
  }
  /** @param {number} x @param {number} z */
  function flyoverAt(x,z) {
    for(const bridge of bridges){const y=bridge.deckAt(x,z);if(y!==null)return y;}
    return null;
  }
  const surfaces = { flyoverAt, rideElevation };
  /** @param {{spec:MapAsset,y:number}} item @param {typeof footprints} output */
  function drawFootprints({ spec, y }, output) {
    if (!spec.collides || spec.id === 'cycle-footbridge') return;
    emitMapAsset(spec, {
      scenery: { box() {}, quad() {}, tube() {}, triangle() {} },
      foliage: { ellipsoid() {}, tube() {}, triangle() {} },
      groundOffset: (tx, tz) => rideElevation(tx, tz) - y,
      footprint: (x, z, w, depth, yaw, top) => output.push(campusFootprint(x, z, w, depth, yaw, y + top)),
    });
  }

  for (const item of assetsAtHeight) drawFootprints(item, footprints);

  // Check every course sample without scanning all lots. The active riding
  // scene later builds its own index, so discard these buckets after validation.
  /** @type {Map<number, typeof footprints> | null} */
  let probeIndex = new Map();
  for (const lot of footprints) indexFootprint(probeIndex, lot, lot, mapColliderMargin);
  /** @param {number} x @param {number} z @param {number} [margin] @param {number} [y] */
  const buildingAt = (x, z, margin = .38, y = rideElevation(x, z)) =>
    (probeIndex && margin <= mapColliderMargin ? probeIndex.get(streetCell(x, z)) : footprints)?.find(lot => {
      if ((lot.height ?? Infinity) + .2 < y || !closeToBlock(x, z, lot, margin)) return false;
      const deck = pierBridges.get(lot)?.deckAt(x, z);
      return deck == null || y < deck - flyoverClearance.deckTolerance;
    }) ?? null;
  /** @param {import('../data/maps.cjs').MapBounds} box @param {number} x @param {number} z */
  const contains = (box, x, z) => x >= box.minX && x <= box.maxX && z >= box.minZ && z <= box.maxZ;
  /** @param {number} x @param {number} z @param {number | null} [deck] */
  const waterHazardAt = (x, z, deck = null) => ponds.some(pond => contains(pond, x, z) &&
    rideElevation(x, z) < pond.level && (deck === null || deck <= pond.level));
  /** @param {number} x @param {number} z @param {number} [_y] @param {number | null} [deck] */
  const cliffHazardAt = (x, z, _y = 0, deck = null) => !inside(x, z) ||
    ((deck === null || deck <= rideElevation(x, z) + flyoverClearance.accessHeight) &&
      cliffs.some(region => contains(region, x, z)));
  /** @param {number} x @param {number} z */
  const safeToRide = (x, z, _exploring = false, skipHazard = false) => inside(x, z) &&
    !buildingAt(x, z, mapColliderMargin) && (skipHazard || (!waterHazardAt(x, z) && !cliffHazardAt(x, z)));

  /** @param {number} x @param {number} z @returns {'paved' | 'gravel' | 'grass'} */
  function surfaceKindAt(x, z) {
    let closest = Infinity;
    /** @type {'paved' | 'gravel' | 'grass'} */
    let surface = 'grass';
    for (const segment of streetIndex.get(streetCell(x, z)) ?? []) {
      const distance = streetGapSquared(segment, x, z);
      if (distance > segment.path.width ** 2 || distance >= closest) continue;
      closest = distance;
      surface = terrainSurface.get(segment.path) ?? 'grass';
    }
    return surface === 'grass' && bridges.some(bridge=>bridge.landingAt(x,z)) ? 'paved' : surface;
  }

  /** @param {MapSpawn} item @param {string} path */
  function spawnLocation(item, path) {
    const [x, z] = item.point;
    if (!safeToRide(x, z) || surfaceKindAt(x, z) === 'grass') throw new MapPackageError(path, 'place this point on an open road surface');
    return { p: [x, rideElevation(x, z) + ROAD_Y, z], heading: item.heading };
  }
  const arrival = spawnLocation(spawn, 'spawn');
  const recovery = [arrival, ...resetPoints.map((item, i) => spawnLocation(item, 'resetPoints[' + i + ']'))];

  /** @param {number} x @param {number} z */
  function nearestSafeRoad(x, z) {
    const nearest = nearestPathSpot(paths, x, z, rideElevation);
    if (nearest && safeToRide(nearest.p[0], nearest.p[2])) return nearest;
    return recovery.reduce((best, item) => Math.hypot(x - item.p[0], z - item.p[2]) < Math.hypot(x - best.p[0], z - best.p[2]) ? item : best);
  }

  let courseMeters = 0;
  const events = courses.map(course => {
    const sections = course.sections.map(part => {
      const lane = laneById.get(part.road);
      if (!lane) throw new MapPackageError(course.id, 'unknown road ' + part.road);
      return { path: lane.path, start: part.start * lane.path.length, end: part.end * lane.path.length };
    });
    const totalLength = sections.reduce((sum, part) => sum + Math.abs(part.end - part.start), 0);
    if (totalLength > limits.maxCourseLength) throw new MapPackageError(course.id, 'course exceeds ' + limits.maxCourseLength + ' m');
    courseMeters += totalLength;
    if (courseMeters > limits.totalCourseMeters) throw new MapPackageError('courses', 'total course length exceeds ' + limits.totalCourseMeters + ' m');
    for (let i = 1; i < sections.length; i++) {
      const previous = sections[i - 1], current = sections[i];
      const a = along(previous.path, previous.end), b = along(current.path, current.start);
      if (Math.hypot(a[0] - b[0], a[2] - b[2]) > limits.sectionConnection) {
        throw new MapPackageError(course.id + '.sections[' + i + ']', 'section endpoints do not connect within ' + limits.sectionConnection + ' m');
      }
    }
    const path = joinTrack(sections, []);
    if (path.length < limits.minCourseLength) throw new MapPackageError(course.id, 'course requires at least ' + limits.minCourseLength + ' m');
    if (course.flyover) {
      const { probeSpacing, maxStepUp } = terrainStepRules;
      let lastHeight = null, hasRaisedDeck = false;
      for (let i = 0, count = Math.ceil(path.length / probeSpacing); i <= count; i++) {
        const point = along(path, path.length * i / count);
        const [x, , z] = point;
        const rise = courseDeckRiseAt(surfaces, point, course);
        const y = rideElevation(x, z) + ROAD_Y + rise, deck = flyoverAt(x, z);
        if (cliffHazardAt(x, z, y, deck) || waterHazardAt(x, z, deck) || buildingAt(x, z, mapColliderMargin, y) ||
            (lastHeight !== null && Math.abs(y - lastHeight) > maxStepUp)) {
          throw new MapPackageError(course.id, 'deck course must follow connected ramps and clear all obstacles');
        }
        hasRaisedDeck ||= rise > maxStepUp;
        lastHeight = y;
      }
      if (!hasRaisedDeck) throw new MapPackageError(course.id, 'deck course must use a raised bridge');
    } else if (path.rows.some((/** @type {{ p: number[] }} */ { p: [x, , z] }) => !safeToRide(x, z))) {
      throw new MapPackageError(course.id, 'course centerline crosses an obstacle or map boundary');
    }
    for (let i = 1; i < course.gates.length; i++) {
      if ((course.gates[i].at - course.gates[i - 1].at) * path.length < limits.minGateSpacing) {
        throw new MapPackageError(course.id + '.gates[' + i + ']', 'timing gates must be at least ' + limits.minGateSpacing + ' m apart');
      }
    }
    const event = makeCourse(course.id, course.name, course.description, path,
      course.gates.map(gate => [gate.at, gate.name, gate.halfWidth]), path.length,
      { campus: pack.id, mapRevision: pack.mapRevision, flyover: course.flyover, surfaces, bounds });
    /** @param {readonly number[]} origin @param {readonly number[]} forwardTangent */
    const safeStartApproach = (origin, forwardTangent) => {
      for (const backOffset of [1.6, 5.2]) {
        const [x, , z] = add(origin, scale(forwardTangent, -backOffset));
        const deck = course.flyover ? flyoverAt(x, z) : null;
        const ok = inside(x, z) && (deck === null
          ? safeToRide(x, z) && surfaceKindAt(x, z) !== 'grass'
          : !waterHazardAt(x, z, deck) && !cliffHazardAt(x, z, deck, deck) && !buildingAt(x, z, mapColliderMargin, deck));
        if (!ok) return false;
      }
      return true;
    };
    const firstFrame = courseFrame(path, 0);
    if (!safeStartApproach(firstFrame.p, firstFrame.f)) {
      throw new MapPackageError(course.id, 'allow room for a paved or gravel start approach');
    }
    const lastFrame = courseFrame(path, path.length);
    return Object.assign(event, {
      supportsReverse: safeStartApproach(lastFrame.p, scale(lastFrame.f, -1)),
    });
  });

  const eventById = new Map(events.map(event => [event.id, event]));
  for (const [i, site] of courierSites.entries()) {
    const gate = eventById.get(site.courseId)?.gates[site.gateIndex];
    if (!gate || gate.rise > flyoverClearance.accessHeight || !safeToRide(gate.p[0], gate.p[2]) || surfaceKindAt(gate.p[0], gate.p[2]) === 'grass') {
      throw new MapPackageError('courierSites[' + i + '].gateIndex', 'use an open paved or gravel ground-level gate');
    }
  }

  probeIndex = null;

  /** @param {import('./map-package-format.js').MapWater} pond */
  const isReflectivePond = pond => Math.abs(pond.level - WATER_Y) <= 0.15;
  /** @type {{ x: number, z: number, low: [number, number, number], high: [number, number, number] }[]} */
  const reflectionBounds = [];
  for (const pond of ponds) {
    if (!isReflectivePond(pond)) continue;
    for (let x = pond.minX; x < pond.maxX; x += 95) {
      for (let z = pond.minZ; z < pond.maxZ; z += 95) {
        const x2 = Math.min(pond.maxX, x + 95), z2 = Math.min(pond.maxZ, z + 95);
        reflectionBounds.push({
          x: (x + x2) * 0.5, z: (z + z2) * 0.5,
          low: [x - 0.5, WATER_Y, z - 0.5], high: [x2 + 0.5, WATER_Y, z2 + 0.5],
        });
      }
    }
  }

  const detailedTerrain = rows > 33 || columns > 33;
  const useMarkedRoadUvs = detailedTerrain || pack.assetVersion >= 7;
  /** @param {number} length */
  const sectionCount = length => Math.max(1, Math.ceil(length / .72));
  /** @param {number} halfWidth */
  const stripCount = halfWidth => {
    const n = Math.max(4, Math.ceil((halfWidth * 2) / 1.6));
    return n + n % 2;
  };
  // The native writer reserves contiguous storage before tessellating. A
  // skipped flyover span can leave part of this upper bound unused.
  const roadCapacity = { vertices: 0, indices: 0 };
  for (const lane of lanes) {
    const spans = sectionCount(lane.path.length);
    const strips = useMarkedRoadUvs ? stripCount(lane.halfWidth) : 1;
    roadCapacity.vertices += spans * strips * (useMarkedRoadUvs ? 6 : 4);
    roadCapacity.indices += spans * strips * 6;
  }
  // Use one metre per texel only if the whole terrain and guard band fit.
  // Coarse grids and oversized worlds keep their original ground material.
  const span = Math.max(maxX - minX, maxZ - minZ) + 2 * groundCover.margin;
  const size = span <= groundCover.compactSize ? groundCover.compactSize : groundCover.size;
  const cover = detailedTerrain && span <= size ? {
    x: (minX + maxX - size) / 2, z: (minZ + maxZ - size) / 2, size, shoulders: true,
  } : undefined;
  const flyoverRoadIds = new Set(courses.filter(course => course.flyover).flatMap(course => course.sections.map(part => part.road)));
  const laneIndexById = new Map(lanes.map((lane, index) => [lane.id, index]));

  /** @typedef {{ point: [number, number], forward: [number, number], offset: number }} TrafficArrowPreview */
  /** @typedef {{ id: string, road: string, laneIndex: number, direction: 'forward'|'reverse'|'both', vehicleKinds: string[], length: number, arrows: TrafficArrowPreview[] }} TrafficRoutePreview */
  /** @typedef {{ id: string, route: string, road: string, laneIndex: number, fraction: number, at: number, anchor: [number, number, number], forward: [number, number, number], laneOffset: number, cones: { distance: number, offset: number, point: [number, number, number] }[], barrier: { distance: number, offset: number, point: [number, number, number], forward: [number, number, number], initialBarrierType: 'panel'|'ballast', initialBarrierTypeId: 1|2 } }} TrafficWorkPreview */
  /** @type {{ leftHand: boolean, routes: TrafficRoutePreview[], works: TrafficWorkPreview[] } | null} */
  let trafficAuthoring = null;
  if (pack.traffic) {
    const handSign = pack.traffic.leftHand ? -1 : 1;
    /** @type {TrafficRoutePreview[]} */
    const routePreviews = [];
    /** @type {Map<string, TrafficRoutePreview>} */
    const routePreviewById = new Map();
    for (let i = 0; i < pack.traffic.routes.length; i++) {
      const route = pack.traffic.routes[i];
      const laneIndex = laneIndexById.get(route.road);
      if (laneIndex === undefined) throw new MapPackageError(`traffic.routes[${i}].road`, 'unknown road ' + route.road);
      const lane = lanes[laneIndex];
      const path = lane.path;
      if (path.length < mapTrafficSiteRules.minRouteLength) {
        throw new MapPackageError(`traffic.routes[${i}].road`, `road length must be at least ${mapTrafficSiteRules.minRouteLength} m (actual ${path.length.toFixed(1)} m)`);
      }
      if (flyoverRoadIds.has(lane.id)) {
        throw new MapPackageError(`traffic.routes[${i}].road`, 'flyover deck road cannot host ground-layer traffic (ambiguous layer)');
      }
      const probeHalf = lane.halfWidth * 0.75;
      for (let d = 0, count = Math.ceil(path.length / 2); d <= count; d++) {
        const frame = courseFrame(path, path.length * d / count);
        for (const offset of [-probeHalf, 0, probeHalf]) {
          const [x, , z] = offsetVertex(frame, offset, 0);
          if (flyoverAt(x, z) !== null) {
            throw new MapPackageError(`traffic.routes[${i}].road`, 'road crosses a bridge/underpass zone; layer cannot be uniquely determined');
          }
          if (waterHazardAt(x, z)) {
            throw new MapPackageError(`traffic.routes[${i}].road`, 'traffic route intersects a water hazard');
          }
          if (cliffHazardAt(x, z)) {
            throw new MapPackageError(`traffic.routes[${i}].road`, 'traffic route intersects a cliff hazard');
          }
        }
      }
      const arrowOffset = lane.halfWidth * 0.45;
      const sampleCount = Math.max(1, Math.floor(path.length / 28));
      /** @type {TrafficArrowPreview[]} */
      const arrows = [];
      const directions = route.direction === 'both' ? [1, -1] : [route.direction === 'forward' ? 1 : -1];
      for (const dir of directions) {
        const offset = dir * handSign * arrowOffset;
        for (let s = 0; s < sampleCount; s++) {
          const dist = path.length * (s + 0.5) / sampleCount;
          const frame = courseFrame(path, dist);
          const [x, , z] = offsetVertex(frame, offset, 0);
          arrows.push({ point: [x, z], forward: [frame.f[0] * dir, frame.f[2] * dir], offset });
        }
      }
      const previewRoute = {
        id: route.id,
        road: route.road,
        laneIndex,
        direction: route.direction,
        vehicleKinds: [...route.vehicleKinds],
        length: path.length,
        arrows,
      };
      routePreviews.push(previewRoute);
      routePreviewById.set(route.id, previewRoute);
    }

    /** @type {TrafficWorkPreview[]} */
    const workPreviews = [];
    for (let i = 0; i < pack.traffic.works.length; i++) {
      const work = pack.traffic.works[i];
      const route = routePreviewById.get(work.route);
      if (!route) throw new MapPackageError(`traffic.works[${i}].route`, 'unknown traffic route ' + work.route);
      if (route.direction !== 'both') {
        throw new MapPackageError(`traffic.works[${i}].route`, 'work site requires a two-way (both) traffic route');
      }
      const lane = lanes[route.laneIndex];
      const path = lane.path;
      if (lane.halfWidth < mapTrafficSiteRules.minWorkHalfWidth) {
        throw new MapPackageError(`traffic.works[${i}].route`, `work site requires road halfWidth >= ${mapTrafficSiteRules.minWorkHalfWidth} m (actual ${lane.halfWidth} m)`);
      }
      const at = path.length * work.fraction;
      if (at < mapTrafficSiteRules.workEndMargin || path.length - at < mapTrafficSiteRules.workEndMargin) {
        throw new MapPackageError(`traffic.works[${i}].fraction`, `work site needs at least ${mapTrafficSiteRules.workEndMargin} m from both road ends (at ${at.toFixed(1)} m of ${path.length.toFixed(1)} m)`);
      }
      const anchorFrame = courseFrame(path, at);
      const curbLane = lane.halfWidth - mapTrafficSiteRules.curbInset;
      const laneOffset = handSign * curbLane;
      const barrierDist = at - mapTrafficSiteRules.coneCount * mapTrafficSiteRules.coneSpacing - mapTrafficSiteRules.barrierLead;
      const lastConeDist = at - mapTrafficSiteRules.coneCount * mapTrafficSiteRules.coneSpacing;
      const approachStart = at - mapTrafficSiteRules.workApproach;
      const approachEnd = at + mapTrafficSiteRules.workRecovery;
      const sampleDistances = [];
      for (let d = approachStart; d <= approachEnd; d += mapTrafficSiteRules.workSampleStep) {
        sampleDistances.push(d);
      }
      sampleDistances.push(approachStart, barrierDist, lastConeDist, at, approachEnd);
      for (const d of sampleDistances) {
        const frame = courseFrame(path, d);
        if (frame.f[0] * anchorFrame.f[0] + frame.f[2] * anchorFrame.f[2] < mapTrafficSiteRules.workStraightDot) {
          throw new MapPackageError(`traffic.works[${i}].fraction`, 'work site requires a straight approach segment (bend too sharp)');
        }
      }
      // Fine-step clearance check so thin transverse obstacles (e.g. 0.4 m barrier) cannot fall between samples.
      for (let d = approachStart; d <= approachEnd; d += 0.5) {
        const frame = courseFrame(path, d);
        for (const offset of [-curbLane, 0, curbLane]) {
          const [x, , z] = offsetVertex(frame, offset, 0);
          if (flyoverAt(x, z) !== null) {
            throw new MapPackageError(`traffic.works[${i}].fraction`, 'work site overlaps a bridge/underpass zone');
          }
          if (waterHazardAt(x, z) || cliffHazardAt(x, z)) {
            throw new MapPackageError(`traffic.works[${i}].fraction`, 'work site overlaps a water or cliff hazard');
          }
        }
        for (const offset of [laneOffset, 0, -handSign * lane.halfWidth * 0.5]) {
          const [x, , z] = offsetVertex(frame, offset, 0);
          if (buildingAt(x, z, mapColliderMargin)) {
            throw new MapPackageError(`traffic.works[${i}].fraction`, 'work site approach or bypass lane is blocked by an obstacle');
          }
        }
      }
      const [ax, , az] = offsetVertex(anchorFrame, laneOffset, 0);
      for (const other of workPreviews) {
        if (Math.hypot(ax - other.anchor[0], az - other.anchor[2]) < mapTrafficSiteRules.workSeparation) {
          throw new MapPackageError(`traffic.works[${i}].fraction`, `work sites must be at least ${mapTrafficSiteRules.workSeparation} m apart`);
        }
      }
      const cones = [];
      for (let k = 0; k < mapTrafficSiteRules.coneCount; k++) {
        const dist = at - (k + 1) * mapTrafficSiteRules.coneSpacing;
        const offset = handSign * (curbLane - (mapTrafficSiteRules.coneCount - 1 - k) * mapTrafficSiteRules.coneTaper);
        const frame = courseFrame(path, dist);
        const [cx, , cz] = offsetVertex(frame, offset, 0);
        cones.push({ distance: dist, offset, point: [cx, rideElevation(cx, cz) + ROAD_Y, cz] });
      }
      const barrierDistance = at - mapTrafficSiteRules.coneCount * mapTrafficSiteRules.coneSpacing - mapTrafficSiteRules.barrierLead;
      const barrierFrame = courseFrame(path, barrierDistance);
      const [bx, , bz] = offsetVertex(barrierFrame, laneOffset, 0);
      workPreviews.push({
        id: work.id,
        route: work.route,
        road: lane.id,
        laneIndex: route.laneIndex,
        fraction: work.fraction,
        at,
        anchor: [ax, rideElevation(ax, az) + ROAD_Y, az],
        forward: [anchorFrame.f[0], 0, anchorFrame.f[2]],
        laneOffset,
        cones,
        barrier: {
          distance: barrierDistance,
          offset: laneOffset,
          point: [bx, rideElevation(bx, bz) + ROAD_Y, bz],
          forward: [barrierFrame.f[0], 0, barrierFrame.f[2]],
          initialBarrierType: work.initialBarrierType,
          initialBarrierTypeId: work.initialBarrierType === 'ballast' ? 2 : 1,
        },
      });
    }
    trafficAuthoring = { leftHand: pack.traffic.leftHand, routes: routePreviews, works: workPreviews };
  }

  function buildScene() {
    // Terrain and road triangle writers synchronously copy every channel.
    // Reuse one normal in precisely the same cross / normalize order.
    const n = [0, 0, 0];
    /** @param {number[]} a @param {number[]} b @param {number[]} c */
    function triangleNormal(a, b, c, up = false) {
      const bx = b[0]-a[0], by = b[1]-a[1], bz = b[2]-a[2];
      const cx = c[0]-a[0], cy = c[1]-a[1], cz = c[2]-a[2];
      const x = by*cz-bz*cy, y = bz*cx-bx*cz, z = bx*cy-by*cx;
      const inv = 1 / Math.max(Math.hypot(x,y,z), 1e-8);
      const scale = up && y*inv < 0 ? -inv : inv;
      n[0] = x*scale; n[1] = y*scale; n[2] = z*scale;
      return n;
    }
    for (const pond of ponds) {
      const { minX, minZ, maxX, maxZ, level } = pond;
      if (isReflectivePond(pond)) {
        water.triangle([minX, level, minZ], [minX, level, maxZ], [maxX, level, maxZ], mapTerrainAppearance.water, [0, 1, 0]);
        water.triangle([minX, level, minZ], [maxX, level, maxZ], [maxX, level, minZ], mapTerrainAppearance.water, [0, 1, 0]);
      } else {
        scenery.quad([minX, level, minZ], [minX, level, maxZ], [maxX, level, maxZ], [maxX, level, minZ], mapTerrainAppearance.water);
      }
    }
    if (reflectionBounds.length > 0 && useMarkedRoadUvs) {
      const seaPad = 1100;
      const seaColor = mapTerrainAppearance.water;
      /** @param {number} ax @param {number} bx @param {number} az @param {number} bz */
      const emitSeaStrip = (ax, bx, az, bz) => {
        water.triangle([ax, WATER_Y, az], [ax, WATER_Y, bz], [bx, WATER_Y, bz], seaColor, [0, 1, 0]);
        water.triangle([ax, WATER_Y, az], [bx, WATER_Y, bz], [bx, WATER_Y, az], seaColor, [0, 1, 0]);
      };
      emitSeaStrip(minX - seaPad, maxX + seaPad, minZ - seaPad, minZ);
      emitSeaStrip(minX - seaPad, maxX + seaPad, maxZ, maxZ + seaPad);
      emitSeaStrip(minX - seaPad, minX, minZ, maxZ);
      emitSeaStrip(maxX, maxX + seaPad, minZ, maxZ);

      const cx = (minX + maxX) * 0.5, cz = (minZ + maxZ) * 0.5;
      const spanX = maxX - minX, spanZ = maxZ - minZ;
      /** @type {[number, number, number, number, number, string, number, 'x' | 'z'][]} */
      const distantRidges = [
        [cx - spanX * 0.65, minZ - 290, 210, 110, 86, '#6b8178', 0.14, 'x'],
        [cx + spanX * 0.05, minZ - 320, 250, 120, 108, '#657c75', -0.08, 'x'],
        [maxX + 270, minZ - 190, 190, 105, 74, '#6f857b', -0.52, 'x'],
        [maxX + 340, cz + spanZ * 0.10, 115, 220, 52, '#6c837c', 0.18, 'z'],
        [maxX + 280, maxZ + 270, 175, 95, 42, '#667d78', 0.48, 'x'],
        [cx - spanX * 0.10, maxZ + 340, 230, 105, 44, '#647b77', -0.10, 'x'],
        [minX - 280, maxZ + 250, 180, 100, 48, '#687f79', -0.44, 'x'],
        [minX - 330, cz - spanZ * 0.05, 115, 230, 68, '#6a8078', -0.15, 'z'],
      ];
      for (const [hx, hz, rx, rz, height, col, yaw, axis] of distantRidges) {
        emitParkBackdropHill({ x: hx, z: hz, rx, rz, height, color: col, yaw, axis }, { scenery });
      }
    }
    emitTerrain(mesh => {
      for (let row = 0; row < rows - 1; row++) for (let column = 0; column < columns - 1; column++) {
        const x = minX + column * dx, z = minZ + row * dz;
        const a = [x, height(column, row), z], b = [x + dx, height(column + 1, row), z];
        const c = [x + dx, height(column + 1, row + 1), z + dz], d = [x, height(column, row + 1), z + dz];
        mesh.triangle(a, d, c, color, triangleNormal(a, d, c));
        mesh.triangle(a, c, b, color, triangleNormal(a, c, b));
      }
    });
    const roadSurface = {
      /** @param {number[]} a @param {number[]} b @param {number[]} c @param {number[]} d @param {string} color */
      quad(a, b, c, d, color) {
        const withHeight = (/** @type {number[]} */ [x, y, z]) => [x, y + rideElevation(x, z), z];
        road.quad(withHeight(a), withHeight(b), withHeight(c), withHeight(d), color);
      },
    };
    if (useMarkedRoadUvs) {
      /** @param {ReturnType<typeof courseFrame>} frame @param {number} offset
       * @param {number} lift @param {number[]} point */
      const liftRoad = (frame, offset, lift, point) => {
        offsetVertex(frame, offset, lift, point);
        point[1] += rideElevation(point[0], point[2]);
      };
      let p00 = [0,0,0], p10 = [0,0,0], p11 = [0,0,0], p01 = [0,0,0];
      /** @type {[number, number][]} */
      const first = [[0,0], [0,0], [0,0]];
      /** @type {[number, number][]} */
      const second = [first[0], first[2], [0,0]];
      const gravelEndpoints = lanes
        .filter(item => item.surface === 'gravel')
        .flatMap(item => {
          const [sx, , sz] = along(item.path, 0);
          const [ex, , ez] = along(item.path, item.path.length);
          return [
            { x: sx, z: sz, halfWidth: item.halfWidth },
            { x: ex, z: ez, halfWidth: item.halfWidth },
          ];
        });
      /** @param {readonly number[]} pt */
      const matchingGravelWidth = pt => gravelEndpoints.find(ep => Math.hypot(pt[0] - ep.x, pt[2] - ep.z) <= limits.sectionConnection)?.halfWidth ?? null;
      for (const lane of lanes) {
        const len = lane.path.length;
        const sections = sectionCount(len);
        const strips = stripCount(lane.halfWidth);
        const markedPaved = lane.surface === 'paved' && lane.halfWidth >= 2.6;
        const roadOffsetY = ROAD_Y + (lane.surface === 'paved' ? 0.012 : 0.005);
        const isFlyoverLane = flyoverRoadIds.has(lane.id);
        const startGravelHalf = lane.surface === 'paved' ? matchingGravelWidth(along(lane.path, 0)) : null;
        const endGravelHalf = lane.surface === 'paved' ? matchingGravelWidth(along(lane.path, len)) : null;
        /** @param {number} d */
        const halfWidthAt = d => {
          let w = lane.halfWidth;
          if (startGravelHalf !== null && d < 6.0) {
            const t = d / 6.0;
            w = mix(startGravelHalf, w, t * t * (3 - 2 * t));
          }
          if (endGravelHalf !== null && len - d < 6.0) {
            const t = (len - d) / 6.0;
            w = mix(endGravelHalf, w, t * t * (3 - 2 * t));
          }
          return w;
        };
        /** @param {number} d @param {boolean} inApron */
        const vAt = (d, inApron) => (inApron ? -2.0 : markedPaved ? d + 1.01 : lane.surface === 'paved' ? -2.0 : -1.0);
        const surfaceColor = mapTerrainAppearance[lane.surface];
        let a = courseFrame(lane.path, 0), da = 0;
        for (let i = 1; i <= sections; i++) {
          const db = mix(0, len, i / sections);
          const b = courseFrame(lane.path, db);
          if (isFlyoverLane) {
            const mx = (a.p[0] + b.p[0]) * 0.5, mz = (a.p[2] + b.p[2]) * 0.5;
            if (flyoverAt(mx, mz) !== null || bridges.some(br => br.landingAt(mx, mz))) {
              a = b;
              da = db;
              continue;
            }
          }
          const dMid = (da + db) * 0.5;
          const inApron = (startGravelHalf !== null && dMid < 3.5) || (endGravelHalf !== null && len - dMid < 3.5);
          const va = vAt(da, inApron), vb = vAt(db, inApron);
          const wa = halfWidthAt(da), wb = halfWidthAt(db);
          liftRoad(a, -wa, roadOffsetY, p00);
          liftRoad(b, -wb, roadOffsetY, p10);
          first[0][1] = second[2][1] = va;
          first[1][1] = first[2][1] = vb;
          for (let s = 0; s < strips; s++) {
            const u0 = -1 + (2 * s) / strips, u1 = -1 + (2 * (s + 1)) / strips;
            liftRoad(b, u1 * wb, roadOffsetY, p11);
            liftRoad(a, u1 * wa, roadOffsetY, p01);
            first[0][0] = first[1][0] = u0;
            first[2][0] = second[2][0] = u1;
            road.triangle(p00, p10, p11, surfaceColor, triangleNormal(p00, p10, p11, true), first);
            road.triangle(p00, p11, p01, surfaceColor, triangleNormal(p00, p11, p01, true), second);
            // Adjacent strips share their elevated edge.
            const prevA = p00, prevB = p10;
            p00 = p01; p10 = p11;
            p01 = prevA; p11 = prevB;
          }
          a = b;
          da = db;
        }
      }
    } else {
      for (const lane of lanes) {
        ribbon(roadSurface, lane.path, -lane.halfWidth, lane.halfWidth, ROAD_Y, mapTerrainAppearance[lane.surface], 0, lane.path.length);
      }
    }
    for (const bridge of bridges) emitCycleFootbridge(bridge, { scenery, insetPiers: useMarkedRoadUvs });
    for (const item of assetsAtHeight) drawPlacement(item,scenery,foliage,treeSites,addLampSite);
  }

  /** Share the exact placement and lift with isolated authoring meshes.
   * @param {{spec:MapAsset,y:number}} item
   * @param {Pick<import('../core/shape.js').Shape, 'box'|'tube'|'triangle'|'quad'|'vertex'|'indices'> & {vertices:ArrayLike<number>}} scenery
   * @param {Pick<import('../core/shape.js').Shape, 'ellipsoid'|'tube'|'triangle'>} foliage
   * @param {typeof treeSites} sites @param {typeof addLampSite} lamp
   */
  function drawPlacement({spec,y}, scenery, foliage, sites, lamp) {
    if (decorate && !spec.collides && (spec.id === 'park-bench' || spec.id === 'street-lamp' || spec.id === 'road-chevron')
        && decorate(spec, { scenery, groundAt:rideElevation, lamp })) return;
    if (spec.id === 'hillside-tree' || spec.id === 'flowering-tree') {
      sites.push({ x: spec.x, z: spec.z, r: spec.id === 'hillside-tree' ? spec.height * 0.45 : 2.1, color: 0 });
    }
    /** @param {number[]} p */
    const lift = ([x, base, z]) => [x, y + base, z];
    if(spec.id==='street-frontage') {
      const {x,z,yaw,width,height}=spec,c=Math.cos(yaw),s=Math.sin(yaw);
      const face={normal:[s,0,c],point:(/** @type {number} */ u,/** @type {number} */ h,/** @type {number} */ v)=>
        [x+u*c+v*s,h+y+spec.y,z-u*s+v*c]};
      const {family,color}={brick:{family:finish.sash,color:'#a07863'},stone:{family:finish.stone,color:'#c4b8a1'},
        steel:{family:finish.steel,color:'#aaa89d'}}[spec.finish];
      emitFrontageCourse({face,left:-width/2,right:width/2,base:0,top:height,bays:Math.max(1,Math.round(width/2.8)),
        floors:Math.max(1,Math.round(height/3.15)),family,color,offset:0},{masonry:scenery});
      return;
    }
    emitMapAsset(spec, {
      lamp: position => lamp(lift(position)),
      treeSite: (tx, tz, radius) => sites.push({ x: tx, z: tz, r: radius, color: 0 }),
      groundOffset: (tx, tz) => rideElevation(tx, tz) - y,
      foliage: {
        ellipsoid(p,r,color,lon,lat,roll,yaw) { foliage.ellipsoid(lift(p),r,color,lon,lat,roll,yaw); },
        tube(a,b,r1,r2,color,sides,capped) { foliage.tube(lift(a),lift(b),r1,r2,color,sides,capped); },
        triangle(a,b,c,color,normal) { foliage.triangle(lift(a),lift(b),lift(c),color,normal); },
      },
      scenery: {
        box(center, size, color, yaw, roll) { scenery.box(lift(center), size, color, yaw, roll); },
        triangle(a,b,c,color,normal) { scenery.triangle(lift(a),lift(b),lift(c),color,normal); },
        quad(a, b, c, d, color, normal) { scenery.quad(lift(a), lift(b), lift(c), lift(d), color, normal); },
        tube(a, b, r1, r2, color, sides, capped) { scenery.tube(lift(a), lift(b), r1, r2, color, sides, capped); },
      },
    });
  }

  /** Draw into private buffers without touching the live scene.
   * @param {number} index @param {import('../core/shape.js').Shape} mesh */
  function drawAsset(index, mesh) {
    const item = assetsAtHeight[index];
    if (item.spec.id === 'cycle-footbridge') {
      const bridge = createCycleFootbridge(item.spec,rideElevation);
      emitCycleFootbridge(bridge,{scenery:mesh,insetPiers:useMarkedRoadUvs});
      return bridge.piers.map(pier => campusFootprint(pier.x,pier.z,pier.width,pier.depth,bridge.yaw,pier.high));
    }
    drawPlacement(item,mesh,mesh,[],()=>{});
    /** @type {typeof footprints} */
    const solids = [];
    drawFootprints(item,solids);
    return solids;
  }


  return {
    arrival,
    events,
    authoring: { lanes, footprints, bridges, traffic: trafficAuthoring, drawAsset, roadCapacity },
    provider: {
      // Verge masks need the authored road coordinates before GPU narrowing.
      visualSolids: true, visualRoads: !cover?.shoulders,
      groundCover: cover,
      buildScene, getCourses: () => events, getReplayPaths: () => paths, getBuildings: () => footprints,
      rejoinUsesSpawns: true,
      getSpawnPoints: () => recovery.map(({ p, heading }, i) => ({ position: p, heading, name: i ? '复位点 ' + i : pack.station })),
      buildingAt, safeToRide, inBounds: inside, surfaceKindAt, flyoverAt, courierSites, waterHazardAt, cliffHazardAt,
      rivalLineAt: (/** @type {number} */ x, /** @type {number} */ z, /** @type {boolean} */ followsDeck) => {
        const deck = followsDeck ? flyoverAt(x, z) : null;
        return deck === null ? !followsDeck && safeToRide(x, z) :
          !waterHazardAt(x, z, deck) && !cliffHazardAt(x, z, deck, deck) && !buildingAt(x, z, mapColliderMargin, deck);
      },
      surfaceAt: (/** @type {number} */ x, /** @type {number} */ z) => surfaceKindAt(x, z) === 'paved',
      // The rectangular map ends at the terrain edge. A sloping edge must
      // still trigger recovery when crossed in an uphill direction.
      rideElevation: (/** @type {number} */ x, /** @type {number} */ z) => inside(x, z) ? rideElevation(x, z) : belowBoundary,
      raiseMesh: (/** @type {{vertices: number[]}} */ { vertices }) => {
        for (let i = 0; i < vertices.length; i += 11) vertices[i + 1] += rideElevation(vertices[i], vertices[i + 2]);
      },
      terrainMeshHeight: (/** @type {number} */ x, /** @type {number} */ z) => inside(x, z) ? rideElevation(x, z) : null,
      nearestSafeRoad,
      getReflectionBounds: () => reflectionBounds,
      riderGrade: (/** @type {number[]} */ [x, y, z], /** @type {number} */ heading) => {
        const a = Math.cos(heading) * .5, b = Math.sin(heading) * .5;
        const deck=flyoverAt(x,z);
        if(deck!==null && Math.abs(deck-y)<=flyoverClearance.deckTolerance)
          return (flyoverAt(x+a,z+b)??deck)-(flyoverAt(x-a,z-b)??deck);
        return rideElevation(x + a, z + b) - rideElevation(x - a, z - b);
      },
    },
  };
}

/**
 * Serialize validated traffic declarations into a deduplicated, C++-ready structure
 * reusing the existing scene lane path tables without repeating road polylines.
 * @param {MapPackage} pack
 * @param {ReturnType<typeof createMapPackageScene>} scene
 */
export function buildTrafficDetails(pack, scene) {
  if (!pack.traffic || !scene.authoring.traffic) return null;
  const { lanes, traffic } = scene.authoring;
  /** @type {Map<number, number>} */
  const pathIndexByLane = new Map();
  /** @type {{ road: string, surface: 'paved' | 'gravel', length: number, width: number, rows: number[] }[]} */
  const paths = [];
  /** @param {number} laneIndex */
  const internPath = laneIndex => {
    const existing = pathIndexByLane.get(laneIndex);
    if (existing !== undefined) return existing;
    const lane = lanes[laneIndex];
    const index = paths.length;
    pathIndexByLane.set(laneIndex, index);
    paths.push({
      road: lane.id,
      surface: lane.surface,
      length: lane.path.length,
      width: lane.halfWidth,
      rows: lane.path.rows.flatMap((/** @type {{ distance: number, p: number[] }} */ row) => {
        const [x, , z] = row.p;
        return [row.distance, x, scene.provider.rideElevation(x, z) + ROAD_Y, z];
      }),
    });
    return index;
  };
  const routes = traffic.routes.map(route => ({
    id: route.id,
    road: route.road,
    path: internPath(route.laneIndex),
    direction: route.direction,
    vehicleKinds: [...route.vehicleKinds],
  }));
  const works = traffic.works.map(work => ({
    id: work.id,
    route: work.route,
    road: work.road,
    path: internPath(work.laneIndex),
    fraction: work.fraction,
    at: work.at,
    initialBarrierType: work.barrier.initialBarrierType,
    initialBarrierTypeId: work.barrier.initialBarrierTypeId,
  }));
  return {
    schema: 1,
    leftHand: traffic.leftHand,
    paths,
    routes,
    works,
  };
}
