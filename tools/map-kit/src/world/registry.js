// @ts-check
import { mapContentKey } from '../core/content-identity.js';
import { mapDefinition } from '../data/maps.js';

/** @typedef {import('../data/maps.cjs').MapBounds} MapBounds */
/** @typedef {{ length?: number, width?: number, rows: readonly { p: readonly number[] }[] }} ReplayPath */
/**
 * With immutableLayout, building footprints and replay paths remain
 * fixed throughout the lifetime of the registered revision.
 * @typedef {Record<string, any> & {
 *   inBounds?: (x: number, z: number) => boolean,
 *   detailAt?: (x: number, z: number, kind: string, scene: import('./query.js').SceneQueries) => string | undefined,
 *   visualSolids?: boolean,
 *   buildSteps?: () => Generator<void,void,void>,
 *   floatTerrain?: boolean,
 *   terrainGrid?: import('./mesh-surface.js').HeightGrid,
 *   immutableLayout?: boolean,
 *   getReplayPaths?: () => Iterable<ReplayPath>,
 *   getRejoinPaths?: () => Iterable<ReplayPath>,
 *   rivalPaved?: (x:number,z:number,margin:number) => boolean,
 *   rejoinUsesSpawns?: boolean,
 *   roadsideHalfWidth?: (path: ReplayPath, distance: number) => number,
 *   refineCourses?: () => void,
 *   rideElevation?: (x: number, z: number) => number,
 * }} CampusProvider
 */
/** One deterministic emitter for synchronous callers and resumable travel.
 * Yield only after completing all references to the last solid batch.
 * @param {()=>Generator<void,void,void>} buildSteps */
export function stagedScene(buildSteps) {
  return {buildSteps, buildScene() {
    const steps=buildSteps();
    while(!steps.next().done) { /* synchronous scene */ }
  }};
}

const unversioned = '';
/** @type {Map<string, Map<string, Readonly<CampusProvider>>>} */
const campusProviders = new Map();
/** @type {Map<string, ReturnType<typeof makeMapView>>} */
const mapViews = new Map();

/** @param {string} id @param {CampusProvider} provider @param {string | null} [mapRevision] */
export function registerCampus(id, provider, mapRevision) {
  const revision = mapRevision ?? mapDefinition(id)?.mapRevision ?? unversioned;
  if (revision && !mapDefinition(id, revision)) throw new Error('Undeclared map revision: ' + mapContentKey(id, revision));
  let versions = campusProviders.get(id);
  if (!versions) campusProviders.set(id, versions = new Map());
  if (versions.has(revision)) throw new Error('Map provider already registered: ' + mapContentKey(id, revision));
  const installed = Object.freeze({ ...provider });
  versions.set(revision, installed);
  return installed;
}

/** @param {string} id @param {string | null} [mapRevision] */
export function getCampusProvider(id, mapRevision) {
  const revision = mapRevision ?? mapDefinition(id)?.mapRevision ?? unversioned;
  return campusProviders.get(id)?.get(revision) ?? null;
}

/** @param {string} id @param {string} revision */
export function unregisterCampus(id, revision) {
  const versions = campusProviders.get(id);
  if (!versions?.delete(revision)) return;
  if (!versions.size) campusProviders.delete(id);
  mapViews.delete(mapContentKey(id, revision));
}

/**
 * @param {Readonly<MapBounds>} bounds
 * @param {number} rotation
 * @param {number} width
 * @param {number} height
 * @param {number} [padding]
 */
export function createMapProjection(bounds, rotation, width, height, padding = 0) {
  const { minX, maxX, minZ, maxZ } = bounds;
  const c = Math.cos(rotation), s = Math.sin(rotation);
  /** @param {number} x @param {number} z */
  const rotate = (x, z) => [c * x + s * z, c * z - s * x];
  const corners = [rotate(minX, minZ), rotate(minX, maxZ), rotate(maxX, minZ), rotate(maxX, maxZ)];
  const left = Math.min(...corners.map(([x]) => x)), right = Math.max(...corners.map(([x]) => x));
  const top = Math.min(...corners.map(([, z]) => z)), bottom = Math.max(...corners.map(([, z]) => z));
  const scale = Math.max(.01, Math.min((width - 2 * padding) / (right - left), (height - 2 * padding) / (bottom - top)));
  const dx = (width - (right - left) * scale) / 2, dy = (height - (bottom - top) * scale) / 2;
  return Object.freeze({
    /** @param {readonly number[]} position */
    project: ([x, , z]) => {
      const [u, v] = rotate(x, z);
      return [dx + (u - left) * scale, dy + (v - top) * scale];
    },
    /** @param {number} pixelX @param {number} pixelY */
    unproject: (pixelX, pixelY) => {
      const u = left + (pixelX - dx) / scale, v = top + (pixelY - dy) / scale;
      return [c * u - s * v, s * u + c * v];
    },
  });
}

/** @param {Readonly<import('../data/maps.cjs').MapDefinition>} definition @param {Readonly<CampusProvider>} provider */
function makeMapView(definition, provider) {
  const { id, mapRevision, display, labels } = definition;
  const snapshot = () => Object.freeze(Array.from(provider.getReplayPaths?.() ?? [], path =>
    Object.freeze(path.rows.map(({ p }) => Object.freeze([...p])))));
  // Survey charts use their own plan. Only a replay needs a frozen copy
  // of every street. Mutable maps must still snapshot on first resolution.
  let polylines = provider.immutableLayout ? null : snapshot();
  return Object.freeze({
    mapId: id, mapRevision, name: display.name, bounds: display.bounds,
    get polylines() { return polylines ??= snapshot(); },
    rideElevation: provider.rideElevation,
    /** @param {number} width @param {number} height @param {number} [padding] */
    projection: (width, height, padding) => createMapProjection(display.bounds, labels.rotation ?? 0, width, height, padding),
  });
}

/** Open an isolated read-only view of one installed revision. @param {string} mapId @param {string} mapRevision */
export function resolveMap(mapId, mapRevision) {
  const definition = mapDefinition(mapId, mapRevision), provider = getCampusProvider(mapId, mapRevision);
  if (!definition || !provider?.rideElevation) return null;
  const key = mapContentKey(mapId, mapRevision);
  let view = mapViews.get(key);
  if (!view) mapViews.set(key, view = makeMapView(definition, provider));
  return view;
}
