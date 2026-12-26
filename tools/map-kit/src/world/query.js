// @ts-check
import { mapDefinition } from '../data/maps.js';
import { CITY_ASPHALT } from '../core/math.js';
import { getActiveCampus, worldState } from '../core/state.js';
import { sampleMeshSurface } from './mesh-surface.js';
import { getCampusProvider } from './registry.js';
import { streetCell, trunkInCell } from './spatial-grid.js';

/** @typedef {Pick<typeof worldState,'activeCampus'|'indexedRoads'|'groundSurfaces'|'ridingObstacles'> & {fixtures?:unknown[]}} SceneQueries */

/**
 * Reuse consecutive samples from one immutable height field. Movement,
 * cliff and obstacle checks can ask for exactly the same ground coordinate.
 * @param {(x: number, z: number) => number} sample
 * @returns {(x: number, z: number) => number}
 */
export function cacheLastElevation(sample) {
  /** @type {number | undefined} */
  let lastX;
  let lastZ = 0, height = 0;
  return (x, z) => {
    if (Object.is(x, lastX) && Object.is(z, lastZ)) return height;
    height = sample(x, z);
    lastX = x;
    lastZ = z;
    return height;
  };
}

/** @param {number} x @param {number} z */
export function safeToRide(x, z, exploring = false, skipHazard = false, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.safeToRide ? p.safeToRide(x, z, exploring, skipHazard) : false;
}

/** @param {number} x @param {number} z */
export function surfaceAt(x, z, exploring = false, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.surfaceAt ? p.surfaceAt(x, z, exploring) : false;
}

/** @param {number} x @param {number} z */
export function surfaceKindAt(x, z, exploring = false, campus = getActiveCampus()) {
  return providerSurfaceKind(getCampusProvider(campus), x, z, exploring);
}

/** @param {ReturnType<typeof getCampusProvider>} provider @param {number} x @param {number} z @param {boolean} exploring @param {SceneQueries} [scene] */
function providerSurfaceKind(provider, x, z, exploring, scene = worldState) {
  return provider?.surfaceKindAt?.(x, z, exploring, scene) ?? (provider?.surfaceAt?.(x, z, exploring, scene) ? 'paved' : 'grass');
}

/** @param {number} x @param {number} z */
export function buildingAt(x, z, margin = .38, y = 0, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.buildingAt ? p.buildingAt(x, z, margin, y) : null;
}

/** @param {number} x @param {number} z */
export function cityWallAt(x, z, y = 0, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.cityWallAt ? p.cityWallAt(x, z, y) : false;
}

/** @param {number} x @param {number} z */
export function rideElevation(x, z, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.rideElevation ? p.rideElevation(x, z) : terrainMeshHeight(x, z, campus) ?? 0;
}

/** World-space height sampled from the rendered terrain, when available. @param {number} x @param {number} z */
export function terrainMeshHeight(x, z, campus = getActiveCampus()) {
  const revision = mapDefinition(campus)?.mapRevision ?? null;
  return revisionMeshHeight(campus, revision, x, z, getCampusProvider(campus, revision));
}

// Consumed immediately by revisionMeshHeight. No reference escapes into a
// camera, physics step or another map revision.
const heightSample={height:0,hard:false};

/** @param {SceneQueries} scene @param {string} campus @param {string | null} revision */
function revisionObstacles(scene, campus, revision) {
  const obstacles = /** @type {ReturnType<typeof import('./collision-index.js').indexRidingObstacles> | null} */ (scene.ridingObstacles);
  return obstacles && obstacles.region === campus && obstacles.mapRevision === revision ? obstacles : null;
}

/**
 * @param {string} campus @param {string | null} revision @param {number} x @param {number} z
 * @param {ReturnType<typeof getCampusProvider>} provider @param {SceneQueries} [scene]
 * @returns {number | null}
 */
function revisionMeshHeight(campus, revision, x, z, provider, scene = worldState) {
  const obstacles = revisionObstacles(scene, campus, revision);
  if (obstacles) {
    return sampleMeshSurface(obstacles.ground, x, z, heightSample)?.height ?? null;
  }
  return provider?.terrainMeshHeight?.(x, z) ?? null;
}

/** @param {readonly number[]} position */
export function onCampusGround([x, y, z], campus = getActiveCampus()) {
  return [x, y + rideElevation(x, z, campus), z];
}

/** @param {readonly number[]} position @param {number} heading */
export function riderGrade(position, heading, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.riderGrade ? p.riderGrade(position, heading) : 0;
}

/** @param {number} x @param {number} z */
export function waterHazardAt(x, z, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.waterHazardAt ? p.waterHazardAt(x, z) : false;
}

/** @param {number} x @param {number} z */
export function nearestSafeRoad(x, z, campus = getActiveCampus(), /** @type {number|undefined} */ y=undefined) {
  const p = getCampusProvider(campus);
  return p?.nearestSafeRoad ? p.nearestSafeRoad(x, z, y) : null;
}

/** @param {number} x @param {number} z */
export function flyoverAt(x, z, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.flyoverAt ? p.flyoverAt(x, z) : null;
}

/** @param {number} x @param {number} z */
export function cliffHazardAt(x, z, y = 0, campus = getActiveCampus()) {
  const p = getCampusProvider(campus);
  return p?.cliffHazardAt ? p.cliffHazardAt(x, z, y) : null;
}

/** @typedef {{id?: string, campus?: string, mapRevision?: string | null, flyover?: boolean}} CourseGroundReference */

/**
 * The deck query returns a world-space height. Course vertices already carry
 * their road offset, so store only the lift above the local road.
 * @param {{deckAligned?: (f:readonly number[],x:number,z:number)=>boolean, flyoverAt?: (x: number, z: number, courseId?: string) => number | null, rideElevation?: (x: number, z: number) => number} | null} surfaces
 * @param {readonly number[]} point
 * @param {CourseGroundReference | null} [event]
 * @param {readonly number[]} [forward]
 */
export function courseDeckRiseAt(surfaces, [x, , z], event, forward) {
  if (forward && surfaces?.deckAligned?.(forward,x,z)===false) return 0;
  const height = event?.flyover ? surfaces?.flyoverAt?.(x, z, event.id) : null;
  return height == null ? 0 : Math.max(0, height - ((surfaces?.rideElevation?.(x, z) ?? 0) + CITY_ASPHALT));
}

/**
 * @param {CourseGroundReference | null | undefined} event @param {readonly number[]} p
 * @param {number | null | undefined} [rise] @returns {number[]}
 */
export function courseGround(event, p, rise) {
  return createWorldQuery(event?.campus, event?.mapRevision).courseGround(event, p, rise);
}

/**
 * Bind every spatial lookup to one registered map revision. The live terrain
 * index is shared only when its map and revision match this query.
 * @param {string} [campus] @param {string | null} [mapRevision]
 * @param {SceneQueries} [scene]
 */
export function createWorldQuery(campus = getActiveCampus(), mapRevision = null, scene = worldState) {
  const revision = mapRevision ?? mapDefinition(campus)?.mapRevision ?? null;
  const provider = getCampusProvider(campus, revision);
  /** @param {number} x @param {number} z */
  const meshHeight = (x, z) => revisionMeshHeight(campus, revision, x, z, provider, scene);
  /** @param {number} x @param {number} z */
  const elevation = (x, z) => provider?.rideElevation?.(x, z) ?? meshHeight(x, z) ?? 0;
  /** @param {number} x @param {number} z @param {string} [courseId] */
  const deckAt = (x, z, courseId) => provider?.flyoverAt?.(x, z, courseId) ?? null;
  const courseSurfaces = { deckAligned:provider?.deckAligned, flyoverAt: deckAt, rideElevation: elevation };
  /** @param {number} x @param {number} z */
  const materialAt = (x, z, exploring = false, onDeck = false) =>
    onDeck ? 'paved' : providerSurfaceKind(provider, x, z, exploring, scene);

  return {
    campus,
    mapRevision: revision,
    available: provider !== null,
    hasSurfaceKinds: Boolean(provider?.surfaceKindAt),
    inBounds: provider?.inBounds,
    /** @param {number} x @param {number} z */
    safeToRide: (x, z, exploring = false, skipHazard = false) => provider?.safeToRide?.(x, z, exploring, skipHazard, scene) ?? false,
    /** @param {number} x @param {number} z */
    surfaceAt: (x, z, exploring = false) => provider?.surfaceAt?.(x, z, exploring, scene) ?? false,
    surfaceKindAt: materialAt,
    /** @param {number} x @param {number} z @param {string} kind @param {boolean} deck */
    detailAt: (x, z, kind, deck) => deck ? undefined : provider?.detailAt?.(x, z, kind, scene),
    /** @param {CourseGroundReference} event @param {readonly number[]} position */
    courseSurfaceKind(event, [x, , z]) {
      const deck = event.flyover ? deckAt(x, z, event.id) : null;
      return materialAt(x, z, campus === 'szu', deck !== null && deck - CITY_ASPHALT >= elevation(x, z));
    },
    /** @param {number} x @param {number} z */
    buildingAt: (x, z, margin = .38, y = 0) => provider?.buildingAt?.(x, z, margin, y, scene) ?? null,
    /** @param {number} x @param {number} z */
    cityWallAt: (x, z, y = 0) => provider?.cityWallAt?.(x, z, y, scene) ?? false,
    /** Only the rendered revision has an index of trunks for camera clearance.
     * @param {number} x @param {number} z @param {number} margin */
    treeBlocks: (x, z, margin) => trunkInCell(revisionObstacles(scene, campus, revision)?.trees.get(streetCell(x,z)), x, z, margin),
    rideElevation: elevation,
    speedBumpAt: provider?.speedBumpAt,
    /** @param {number} x @param {number} z @param {readonly number[]} forward */
    trafficElevation: (x,z,forward)=>provider?.trafficElevation?.(x,z,forward)??elevation(x,z),
    terrainMeshHeight: meshHeight,
    /** @param {readonly number[]} position */
    onCampusGround: ([x, y, z]) => [x, y + elevation(x, z), z],
    /** @param {readonly number[]} position @param {number} heading */
    riderGrade: (position, heading) => provider?.riderGrade?.(position, heading) ?? 0,
    /** @param {number} x @param {number} z */
    waterHazardAt: (x, z, /** @type {number | null} */ deck = null) => provider?.waterHazardAt?.(x, z, deck) ?? false,
    /** @param {number} x @param {number} z */
    nearestSafeRoad: (x, z, /** @type {number|undefined} */ y=undefined) => provider?.nearestSafeRoad?.(x, z, y) ?? null,
    /** @param {number} x @param {number} z */
    flyoverAt: deckAt,
    /** @param {number} x @param {number} z @param {number} y */
    deckBlocked: (x, z, y) => provider?.deckBlocked?.(x, z, y, scene) ?? false,
    /** @param {number} x @param {number} z */
    cliffHazardAt: (x, z, y = 0, /** @type {number | null} */ deck = null) => provider?.cliffHazardAt?.(x, z, y, deck) ?? null,
    /** @param {CourseGroundReference | null | undefined} event @param {readonly number[]} p @param {number | null} [rise] @param {readonly number[]} [forward] */
    courseGround(event, p, rise, forward) {
      const [x, y, z] = p;
      const deck = rise ?? courseDeckRiseAt(courseSurfaces, p, event, forward);
      return [x, y + elevation(x, z) + deck, z];
    },
  };
}
