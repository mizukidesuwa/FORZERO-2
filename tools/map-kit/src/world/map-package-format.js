// @ts-check
import { isRetiredMapId } from '../data/maps.js';
import {
  legacyMapPackageVersion,
  legacyMapAssetCatalogVersion,
  mapAssetCatalogVersion,
  mapAssetDefinitions,
  mapAuthoringLimits as limits,
  mapPackageFormat,
  mapPackageVersion,
  mapTerrainAppearance,
  mapTrafficBarrierTypes,
  mapTrafficDirections,
  mapTrafficVehicleKinds,
  trafficMapPackageVersion,
} from '../data/map-authoring.js';

/** @typedef {import('../data/maps.cjs').MapBounds} Bounds */
/** @typedef {[number, number]} Point */
/** @typedef {{ id: string, halfWidth: number, surface: 'paved' | 'gravel', points: Point[] }} MapRoad */
/** @typedef {{ road: string, start: number, end: number }} MapSection */
/** @typedef {{ at: number, name: string, halfWidth: number }} MapGate */
/** @typedef {{ id: string, name: string, description: string, sections: MapSection[], gates: MapGate[], flyover?: true }} MapCourse */
/** @typedef {typeof legacyMapAssetCatalogVersion | 2 | 3 | 4 | 5 | 6 | 7 | 8 | typeof mapAssetCatalogVersion} AssetVersion */
/** @typedef {{ x: number, z: number, yaw: number }} AssetPlacement */
/** @typedef {AssetPlacement & { width: number, collides: boolean }} SolidAssetPlacement */
/** @typedef {'sash-window'|'canted-bay'|'stepped-gable'} FacadeAssetId */
/** @typedef {(AssetPlacement & {id:FacadeAssetId, y:number, width:number, height:number, collides:false}) | (AssetPlacement & {id:"street-frontage",y:number,width:number,height:number,finish:"brick"|"stone"|"steel",collides:false}) | (AssetPlacement & {id:"boundary-rail",width:number,collides:true}) | (SolidAssetPlacement & ({ id: 'barrier', kind: 'works' | 'clearance' } | { id: 'quarry-block', depth: number, height: number } | { id: 'masonry-arch', depth: number, height: number, bays: number } | { id: 'stone-parapet', depth: number, height: number } | { id: 'cliff-outcrop', depth: number, height: number })) | (AssetPlacement & { id: 'park-bench' | 'street-lamp' | 'reed-clump', collides: false }) | (AssetPlacement & { id: 'road-chevron', count: number, spacing: number, collides: false }) | (AssetPlacement & {id:'tree-planter'|'campus-portal'|'park-pavilion'|'flowering-tree',collides:true}) | (AssetPlacement & {id:'hillside-tree'|'coastal-palm'|'mountain-pine',height:number,collides:true}) | (AssetPlacement & {id:'valve-tower',height:number,radius:number,collides:true}) | (AssetPlacement & {id:'brick-chimney',height:number,width:number,collides:true}) | (AssetPlacement & {id:'timber-jetty',length:number,width:number,collides:boolean}) | (AssetPlacement & {id:'colonial-house',width:number,depth:number,height:number,style:'brick'|'ochre'|'stone',collides:true}) | (AssetPlacement & {id:'tree-grove',radius:number,height:number,density:number,collides:true}) | (AssetPlacement & {id:'trail-arch',width:number,height:number,collides:true}) | (AssetPlacement & {id:'cycle-footbridge',span:number,collides:true}) | (AssetPlacement & {id:'rock-bench'|'transfer-plant'|'portal-crane'|'sawtooth-hall'|'lock-gate'|'campus-arcade'|'cycle-shelter',scale:number,collides:boolean})} MapAsset */
/** @typedef {{ point: Point, heading: number }} MapSpawn */
/** @typedef {Bounds & { level: number }} MapWater */
/** @typedef {import('../data/courier-sites.js').CourierSite} CourierSite */
/** @typedef {'forward' | 'reverse' | 'both'} TrafficDirection */
/** @typedef {'bike' | 'shared' | 'ebike' | 'shuttle' | 'car' | 'service' | 'cab' | 'bus'} TrafficVehicleKind */
/** @typedef {'panel' | 'ballast'} TrafficBarrierType */
/** @typedef {{ id: string, road: string, direction: TrafficDirection, vehicleKinds: TrafficVehicleKind[] }} MapTrafficRoute */
/** @typedef {{ id: string, route: string, fraction: number, initialBarrierType: TrafficBarrierType }} MapTrafficWork */
/** @typedef {{ leftHand: boolean, routes: MapTrafficRoute[], works: MapTrafficWork[] }} MapTraffic */
/**
 * @typedef {object} MapPackage
 * @property {typeof mapPackageFormat} format
 * @property {typeof legacyMapPackageVersion | typeof mapPackageVersion | typeof trafficMapPackageVersion} schemaVersion
 * @property {AssetVersion} assetVersion
 * @property {string} id
 * @property {string} mapRevision
 * @property {string} name
 * @property {string} station
 * @property {Bounds} bounds
 * @property {number} rotation
 * @property {{columns: number, rows: number, heights: number[], color: string}} terrain
 * @property {MapSpawn} spawn
 * @property {MapSpawn[]} resetPoints
 * @property {MapRoad[]} roads
 * @property {MapCourse[]} courses
 * @property {MapAsset[]} assets
 * @property {{version: number, music?: string, ambient?: string}} [audio]
 * @property {CourierSite[]} [courierSites]
 * @property {MapWater[]} [water]
 * @property {Bounds[]} [cliffs]
 * @property {MapTraffic} [traffic]
 */

export class MapPackageError extends Error {
  /** @param {string} path @param {string} reason */
  constructor(path, reason) {
    super(path + ': ' + reason);
    this.name = 'MapPackageError';
    this.path = path;
  }
}

/** @param {string} path @param {string} reason @returns {never} */
function fail(path, reason) {
  throw new MapPackageError(path, reason);
}

/** @param {unknown} value @param {string} path @returns {Record<string, unknown>} */
function object(value, path) {
  if (value === null || typeof value !== 'object' || Array.isArray(value)) return fail(path, 'expected an object');
  return /** @type {Record<string, unknown>} */ (value);
}

/** @param {unknown} value @param {string} path @param {number} min @param {number} max @returns {unknown[]} */
function array(value, path, min, max) {
  if (!Array.isArray(value) || value.length < min || value.length > max) return fail(path, 'expected ' + min + '–' + max + ' items');
  return value;
}

/** @param {unknown} value @param {string} path @param {number} min @param {number} max */
function number(value, path, min, max) {
  if (typeof value !== 'number' || !Number.isFinite(value) || value < min || value > max) return fail(path, 'expected a number between ' + min + ' and ' + max);
  return value;
}

/** @param {unknown} value @param {string} path @param {number} max */
function label(value, path, max = limits.label) {
  if (typeof value !== 'string' || !value.trim() || value.length > max || /[\u0000-\u001f\u007f-\u009f]/u.test(value)) return fail(path, 'invalid text');
  return value.trim();
}

/** @param {unknown} value @param {string} path @param {RegExp} [pattern] @param {number} [max] */
function identifier(value, path, pattern = /^[a-z][a-z0-9-]*$/, max = limits.id) {
  const text = label(value, path, max);
  if (!pattern.test(text)) return fail(path, 'invalid ID or revision');
  return text;
}

/** @param {unknown} value @param {string} path @param {Bounds} bounds @returns {Point} */
function point(value, path, bounds) {
  const [x, z] = array(value, path, 2, 2);
  return [number(x, path + '[0]', bounds.minX, bounds.maxX), number(z, path + '[1]', bounds.minZ, bounds.maxZ)];
}

/** @param {unknown} value @param {string} path @param {Bounds} bounds @returns {MapSpawn} */
function spawn(value, path, bounds) {
  const source = object(value, path);
  return { point: point(source.point, path + '.point', bounds), heading: number(source.heading ?? 0, path + '.heading', -limits.maxAngle, limits.maxAngle) };
}

/** @param {unknown} value @param {number} index @param {Bounds} bounds @param {AssetVersion} version @returns {MapAsset} */
function asset(value, index, bounds, version) {
  const path = 'assets[' + index + ']';
  const source = object(value, path);
  const id = source.id;
  const facade = id === 'street-frontage' || id === 'sash-window' || id === 'canted-bay' || id === 'stepped-gable';
  const scaledProp = id === 'rock-bench' || id === 'transfer-plant' || id === 'portal-crane' || id === 'sawtooth-hall' || id === 'lock-gate' || id === 'campus-arcade' || id === 'cycle-shelter';
  if (!scaledProp && !facade && id !== 'colonial-house' && id !== 'tree-grove' && id !== 'cliff-outcrop' && id !== 'coastal-palm' && id !== 'trail-arch' && id !== 'road-chevron' && id !== 'valve-tower' && id !== 'brick-chimney' && id !== 'timber-jetty' && id !== 'mountain-pine' && id !== 'hillside-tree' && id !== 'masonry-arch' && id !== 'stone-parapet' && id !== 'flowering-tree' && id !== 'reed-clump' && id !== 'park-pavilion' && id !== 'boundary-rail' && id !== 'barrier' && id !== 'quarry-block' && id !== 'park-bench' && id !== 'street-lamp' && id !== 'tree-planter' && id !== 'cycle-footbridge' && id !== 'campus-portal') {
    return fail(path + '.id', 'unknown public asset ' + String(id).slice(0, limits.id));
  }
  const { since, parameters } = mapAssetDefinitions[id];
  if (version < since) return fail(path + '.id', id + ' requires public asset catalogue version ' + since);
  const [x, z] = point([source.x, source.z], path + '.position', bounds);
  const yaw = number(source.yaw ?? parameters.yaw.default, path + '.yaw', parameters.yaw.min, parameters.yaw.max);
  if (scaledProp) {
    const rules = mapAssetDefinitions[id].parameters;
    const collides = source.collides ?? rules.collides.default;
    if (typeof collides !== 'boolean') return fail(path+'.collides','expected boolean');
    return {id,x,z,yaw,collides,scale:number(source.scale ?? rules.scale.default,path+'.scale',rules.scale.min,rules.scale.max)};
  }
  if (facade) {
    const rules=mapAssetDefinitions[id].parameters;
    if (source.collides != null && source.collides !== false) return fail(path+'.collides','expected false for decorative asset');
    const dims={
      y:number(source.y??rules.y.default,path+'.y',rules.y.min,rules.y.max),
      width:number(source.width,path+'.width',rules.width.min,rules.width.max),
      height:number(source.height,path+'.height',rules.height.min,rules.height.max)};
    if(id==='street-frontage') {
      const finish=source.finish??mapAssetDefinitions[id].parameters.finish.default;
      if(finish!=='brick'&&finish!=='stone'&&finish!=='steel') return fail(path+'.finish','expected brick, stone or steel');
      return {id,x,z,yaw,...dims,finish,collides:false};
    }
    return {id,x,z,yaw,...dims,collides:false};
  }
  if(id==='boundary-rail') {
    const rule=mapAssetDefinitions[id].parameters.width;
    if(source.collides!=null&&source.collides!==true) return fail(path+'.collides','expected true for solid rail');
    return {id,x,z,yaw,width:number(source.width,path+'.width',rule.min,rule.max),collides:true};
  }
  if (id === 'hillside-tree' || id === 'coastal-palm' || id === 'mountain-pine') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const rule = mapAssetDefinitions[id].parameters.height;
    return { id, x, z, yaw, height: number(source.height ?? rule.default, path + '.height', rule.min, rule.max), collides: true };
  }
  if (id === 'valve-tower') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const { height, radius } = mapAssetDefinitions[id].parameters;
    return {
      id, x, z, yaw, collides: true,
      height: number(source.height ?? height.default, path + '.height', height.min, height.max),
      radius: number(source.radius ?? radius.default, path + '.radius', radius.min, radius.max),
    };
  }
  if (id === 'brick-chimney') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const { height, width } = mapAssetDefinitions[id].parameters;
    return {
      id, x, z, yaw, collides: true,
      height: number(source.height ?? height.default, path + '.height', height.min, height.max),
      width: number(source.width ?? width.default, path + '.width', width.min, width.max),
    };
  }
  if (id === 'timber-jetty') {
    const { length, width, collides: collisionRule } = mapAssetDefinitions[id].parameters;
    const collides = source.collides ?? collisionRule.default;
    if (typeof collides !== 'boolean') return fail(path + '.collides', 'expected a boolean');
    return {
      id, x, z, yaw, collides,
      length: number(source.length ?? length.default, path + '.length', length.min, length.max),
      width: number(source.width ?? width.default, path + '.width', width.min, width.max),
    };
  }
  if (id === 'colonial-house') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const { width, depth, height, style } = mapAssetDefinitions[id].parameters;
    const houseStyle = source.style ?? style.default;
    if (houseStyle !== 'brick' && houseStyle !== 'ochre' && houseStyle !== 'stone') {
      return fail(path + '.style', 'expected brick, ochre or stone');
    }
    return {
      id, x, z, yaw, collides: true, style: houseStyle,
      width: number(source.width, path + '.width', width.min, width.max),
      depth: number(source.depth, path + '.depth', depth.min, depth.max),
      height: number(source.height ?? height.default, path + '.height', height.min, height.max),
    };
  }
  if (id === 'tree-grove') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const { radius, height, density } = mapAssetDefinitions[id].parameters;
    const treeCount = number(source.density ?? density.default, path + '.density', density.min, density.max);
    if (!Number.isInteger(treeCount)) return fail(path + '.density', 'expected an integer');
    return {
      id, x, z, yaw, collides: true, density: treeCount,
      radius: number(source.radius ?? radius.default, path + '.radius', radius.min, radius.max),
      height: number(source.height ?? height.default, path + '.height', height.min, height.max),
    };
  }
  if (id === 'trail-arch') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    const { width, height } = mapAssetDefinitions[id].parameters;
    return {
      id, x, z, yaw, collides: true,
      width: number(source.width ?? width.default, path + '.width', width.min, width.max),
      height: number(source.height ?? height.default, path + '.height', height.min, height.max),
    };
  }
  if (id === 'road-chevron') {
    if (source.collides != null && source.collides !== false) return fail(path + '.collides', 'expected false for decorative asset');
    const { count, spacing } = mapAssetDefinitions[id].parameters;
    const postCount = number(source.count ?? count.default, path + '.count', count.min, count.max);
    if (!Number.isInteger(postCount)) return fail(path + '.count', 'expected an integer');
    return {
      id, x, z, yaw, collides: false, count: postCount,
      spacing: number(source.spacing ?? spacing.default, path + '.spacing', spacing.min, spacing.max),
    };
  }
  if (id === 'flowering-tree' || id === 'park-pavilion' || id === 'tree-planter' || id === 'campus-portal' || id === 'cycle-footbridge') {
    if (source.collides != null && source.collides !== true) return fail(path + '.collides', 'expected true for solid asset');
    if (id !== 'cycle-footbridge') return {id,x,z,yaw,collides:true};
    const rule=mapAssetDefinitions[id].parameters.span;
    return {id,x,z,yaw,collides:true,span:number(source.span ?? rule.default,path+'.span',rule.min,rule.max)};
  }
  if (id === 'park-bench' || id === 'street-lamp' || id === 'reed-clump') {
    if (source.collides != null && source.collides !== false) return fail(path + '.collides', 'expected false for decorative asset');
    return { id, x, z, yaw, collides: false };
  }
  const { width: widthRule, collides: collisionRule } = mapAssetDefinitions[id].parameters;
  const width = number(source.width, path + '.width', widthRule.min, widthRule.max);
  const collides = source.collides ?? collisionRule.default;
  if (typeof collides !== 'boolean') return fail(path + '.collides', 'expected a boolean');
  if (id === 'quarry-block' || id === 'cliff-outcrop') {
    const { depth, height } = mapAssetDefinitions[id].parameters;
    return { id, x, z, width, yaw, collides,
      depth: number(source.depth, path + '.depth', depth.min, depth.max),
      height: number(source.height, path + '.height', height.min, height.max) };
  }
  if (id === 'masonry-arch') {
    const { depth, height, bays } = mapAssetDefinitions[id].parameters;
    const bayCount = number(source.bays ?? bays.default, path + '.bays', bays.min, bays.max);
    if (!Number.isInteger(bayCount)) return fail(path + '.bays', 'expected an integer');
    return { id, x, z, width, yaw, collides,
      depth: number(source.depth ?? depth.default, path + '.depth', depth.min, depth.max),
      height: number(source.height, path + '.height', height.min, height.max),
      bays: bayCount };
  }
  if (id === 'stone-parapet') {
    const { depth, height } = mapAssetDefinitions[id].parameters;
    return { id, x, z, width, yaw, collides,
      depth: number(source.depth ?? depth.default, path + '.depth', depth.min, depth.max),
      height: number(source.height ?? height.default, path + '.height', height.min, height.max) };
  }
  const kind = source.kind ?? mapAssetDefinitions.barrier.parameters.kind.default;
  if (kind !== 'works' && kind !== 'clearance') return fail(path + '.kind', 'expected works or clearance');
  return { id, x, z, width, yaw, kind, collides };
}

/** @param {unknown} value @param {number} index @param {Bounds} bounds @returns {MapRoad} */
function road(value, index, bounds) {
  const path = 'roads[' + index + ']';
  const source = object(value, path);
  const id = identifier(source.id, path + '.id');
  const halfWidth = number(source.halfWidth, path + '.halfWidth', limits.minRoadHalfWidth, limits.maxRoadHalfWidth);
  const surface = source.surface;
  if (surface !== 'paved' && surface !== 'gravel') return fail(path + '.surface', 'expected paved or gravel');
  const points = array(source.points, path + '.points', 2, limits.roadNodes).map((item, i) => point(item, path + '.points[' + i + ']', bounds));
  for (let i = 1; i < points.length; i++) {
    if (Math.hypot(points[i][0] - points[i - 1][0], points[i][1] - points[i - 1][1]) < limits.minRoadNodeSeparation) {
      return fail(path + '.points[' + i + ']', 'adjacent road nodes need at least ' + limits.minRoadNodeSeparation + ' m separation');
    }
  }
  return { id, halfWidth, surface, points };
}

/** @param {unknown} value @param {number} index @param {ReadonlySet<string>} roadIds @returns {MapCourse} */
function course(value, index, roadIds) {
  const path = 'courses[' + index + ']';
  const source = object(value, path);
  const id = identifier(source.id, path + '.id');
  const name = label(source.name, path + '.name');
  const description = source.description == null || source.description === '' ? '' : label(source.description, path + '.description', limits.description);
  const sections = array(source.sections, path + '.sections', 1, limits.sections).map((item, i) => {
    const at = path + '.sections[' + i + ']';
    const section = object(item, at);
    const road = identifier(section.road, at + '.road');
    if (!roadIds.has(road)) return fail(at + '.road', 'unknown road ' + road);
    const start = number(section.start ?? 0, at + '.start', 0, 1), end = number(section.end ?? 1, at + '.end', 0, 1);
    if (start === end) return fail(at, 'road section has zero length');
    return { road, start, end };
  });
  const gates = array(source.gates, path + '.gates', 2, limits.gates).map((item, i) => {
    const atPath = path + '.gates[' + i + ']';
    const gate = object(item, atPath);
    return { at: number(gate.at, atPath + '.at', 0, 1), name: label(gate.name, atPath + '.name'),
      halfWidth: number(gate.halfWidth ?? limits.defaultGateHalfWidth, atPath + '.halfWidth', limits.minGateHalfWidth, limits.maxGateHalfWidth) };
  });
  if (gates[0].at !== 0 || gates.at(-1)?.at !== 1 || gates.some((gate, i) => i > 0 && gate.at <= gates[i - 1].at)) {
    return fail(path + '.gates', 'gates must increase from 0 to 1');
  }
  if (source.flyover !== undefined && typeof source.flyover !== 'boolean') {
    return fail(path + '.flyover', 'expected a boolean');
  }
  return { id, name, description, sections, gates, ...(source.flyover === true && { flyover: /** @type {const} */ (true) }) };
}

/** @param {Record<string, unknown>} source @param {string} path @param {Bounds} bounds */
function hazardBounds(source, path, bounds) {
  const region = {
    minX: number(source.minX, path + '.minX', bounds.minX, bounds.maxX),
    maxX: number(source.maxX, path + '.maxX', bounds.minX, bounds.maxX),
    minZ: number(source.minZ, path + '.minZ', bounds.minZ, bounds.maxZ),
    maxZ: number(source.maxZ, path + '.maxZ', bounds.minZ, bounds.maxZ),
  };
  if (region.maxX - region.minX < limits.minHazardSpan || region.maxZ - region.minZ < limits.minHazardSpan) {
    return fail(path, 'both axes need at least ' + limits.minHazardSpan + ' m');
  }
  return region;
}

/** @param {Record<string, unknown>} data @param {Bounds} bounds @param {MapCourse[]} courses */
function versionTwoFields(data, bounds, courses) {
  const coursesById = new Map(courses.map(item => [item.id, item]));
  const courierSites = array(data.courierSites ?? [], 'courierSites', 0, limits.courierSites).map((value, i) => {
    const path = 'courierSites[' + i + ']';
    const source = object(value, path);
    const courseId = identifier(source.courseId, path + '.courseId');
    const course = coursesById.get(courseId);
    if (!course) return fail(path + '.courseId', 'unknown course ' + courseId);
    const gateIndex = number(source.gateIndex, path + '.gateIndex', 0, course.gates.length - 1);
    if (!Number.isInteger(gateIndex)) return fail(path + '.gateIndex', 'expected a gate index');
    return {
      id: identifier(source.id, path + '.id'), name: label(source.name, path + '.name'),
      district: label(source.district ?? 'Map delivery', path + '.district'), courseId, gateIndex,
    };
  });
  if (new Set(courierSites.map(site => site.id)).size !== courierSites.length) {
    return fail('courierSites', 'duplicate destination ID');
  }
  const water = array(data.water ?? [], 'water', 0, limits.hazardRegions).map((value, i) => {
    const path = 'water[' + i + ']';
    const source = object(value, path);
    return { ...hazardBounds(source, path, bounds), level: number(source.level, path + '.level', -limits.terrainHeight, limits.terrainHeight) };
  });
  const cliffs = array(data.cliffs ?? [], 'cliffs', 0, limits.hazardRegions).map((value, i) => {
    const path = 'cliffs[' + i + ']';
    return hazardBounds(object(value, path), path, bounds);
  });
  return { courierSites, water, cliffs };
}

/** @param {unknown} value @returns {value is Record<string, unknown>} */
const isPlainObject = value => value !== null && typeof value === 'object' && !Array.isArray(value);

/**
 * Diff raw parsed JSON against the canonical validated package and asset definitions
 * without maintaining a separate hardcoded top-level/nested key whitelist.
 * @typedef {{ path: string, key: string, parent: Record<string, unknown>, expected: string[] }} UnsupportedFieldDetail
 * @param {unknown} raw
 * @param {MapPackage} [normalized]
 * @returns {UnsupportedFieldDetail[]}
 */
export function findUnsupportedMapFieldDetails(raw, normalized = validateMapPackage(raw, { allowUnknownFields: true })) {
  /** @type {UnsupportedFieldDetail[]} */
  const details = [];
  /** @param {unknown} src @param {unknown} norm @param {string} path */
  const visit = (src, norm, path) => {
    if (Array.isArray(src) && Array.isArray(norm)) {
      const count = Math.min(src.length, norm.length);
      for (let i = 0; i < count; i++) visit(src[i], norm[i], `${path}[${i}]`);
      return;
    }
    if (!isPlainObject(src) || !isPlainObject(norm)) return;
    const isCourse = /^courses\[\d+\]$/.test(path);
    const isAsset = /^assets\[\d+\]$/.test(path);
    const assetId = isAsset && typeof norm.id === 'string' && Object.hasOwn(mapAssetDefinitions, norm.id)
      ? /** @type {keyof typeof mapAssetDefinitions} */ (norm.id)
      : null;
    const assetParams = assetId ? mapAssetDefinitions[assetId].parameters : null;
    const expected = assetParams
      ? Object.keys(assetParams)
      : [...Object.keys(norm), ...(isCourse && !Object.hasOwn(norm, 'flyover') ? ['flyover'] : [])];
    for (const key of Object.keys(src)) {
      if (Object.hasOwn(norm, key)) continue;
      // Source-only derived data. Never include it in the canonical room map.
      if (!path && key === 'lightingTransfer') continue;
      if (isCourse && key === 'flyover' && typeof src[key] === 'boolean') continue;
      if (assetParams && (key === 'id' || key === 'collides' || Object.hasOwn(assetParams, key))) continue;
      details.push({ path: path ? `${path}.${key}` : key, key, parent: src, expected });
    }
    for (const key of Object.keys(src)) {
      if (Object.hasOwn(norm, key)) visit(src[key], norm[key], path ? `${path}.${key}` : key);
    }
  };
  visit(raw, normalized, '');
  return details;
}

/** @param {unknown} raw @param {MapPackage} [normalized] */
export function findUnsupportedMapFields(raw, normalized = validateMapPackage(raw, { allowUnknownFields: true })) {
  return findUnsupportedMapFieldDetails(raw, normalized).map(item => item.path);
}

/** @param {string[]} paths */
export function formatUnsupportedFieldsMessage(paths) {
  const summary = paths.length > 8
    ? paths.slice(0, 8).join('、') + ` 等共 ${paths.length} 项`
    : paths.join('、');
  return `包含未接通或不支持的字段（为保护原稿，编辑器不会静默丢弃并导出）：${summary}`;
}

/** @param {unknown} value @param {ReadonlySet<string>} roadIds @returns {MapTraffic} */
function versionThreeTraffic(value, roadIds) {
  const source = object(value, 'traffic');
  if (typeof source.leftHand !== 'boolean') return fail('traffic.leftHand', 'expected a boolean');
  const directionSet = new Set(mapTrafficDirections);
  const kindSet = new Set(mapTrafficVehicleKinds);
  const barrierSet = new Set(mapTrafficBarrierTypes);
  /** @type {MapTrafficRoute[]} */
  const routes = array(source.routes, 'traffic.routes', 0, limits.trafficRoutes).map((item, i) => {
    const path = 'traffic.routes[' + i + ']';
    const r = object(item, path);
    const id = identifier(r.id, path + '.id');
    const roadId = identifier(r.road, path + '.road');
    if (!roadIds.has(roadId)) return fail(path + '.road', 'unknown road ' + roadId);
    const direction = r.direction;
    if (typeof direction !== 'string' || !directionSet.has(/** @type {TrafficDirection} */ (direction))) {
      return fail(path + '.direction', 'expected forward, reverse or both');
    }
    const rawKinds = array(r.vehicleKinds, path + '.vehicleKinds', 1, limits.trafficVehicleKinds);
    /** @type {TrafficVehicleKind[]} */
    const vehicleKinds = [];
    const seenKinds = new Set();
    for (let j = 0; j < rawKinds.length; j++) {
      const kind = rawKinds[j];
      if (typeof kind !== 'string' || !kindSet.has(/** @type {TrafficVehicleKind} */ (kind))) {
        return fail(path + '.vehicleKinds[' + j + ']', 'unsupported vehicle kind ' + String(kind).slice(0, limits.id));
      }
      if (seenKinds.has(kind)) return fail(path + '.vehicleKinds[' + j + ']', 'duplicate vehicle kind ' + kind);
      seenKinds.add(kind);
      vehicleKinds.push(/** @type {TrafficVehicleKind} */ (kind));
    }
    return { id, road: roadId, direction: /** @type {TrafficDirection} */ (direction), vehicleKinds };
  });
  if (new Set(routes.map(r => r.id)).size !== routes.length) return fail('traffic.routes', 'duplicate route ID');
  if (new Set(routes.map(r => r.road)).size !== routes.length) return fail('traffic.routes', 'duplicate road binding');
  const routeById = new Map(routes.map(r => [r.id, r]));
  /** @type {MapTrafficWork[]} */
  const works = array(source.works, 'traffic.works', 0, limits.trafficWorks).map((item, i) => {
    const path = 'traffic.works[' + i + ']';
    const w = object(item, path);
    const id = identifier(w.id, path + '.id');
    const routeId = identifier(w.route, path + '.route');
    const route = routeById.get(routeId);
    if (!route) return fail(path + '.route', 'unknown traffic route ' + routeId);
    if (route.direction !== 'both') return fail(path + '.route', 'work site requires a two-way (both) traffic route');
    const fraction = number(w.fraction, path + '.fraction', 0, 1);
    if (fraction <= 0 || fraction >= 1) return fail(path + '.fraction', 'expected a number strictly between 0 and 1');
    const initialBarrierType = w.initialBarrierType;
    if (typeof initialBarrierType !== 'string' || !barrierSet.has(/** @type {TrafficBarrierType} */ (initialBarrierType))) {
      return fail(path + '.initialBarrierType', 'expected panel or ballast');
    }
    return { id, route: routeId, fraction, initialBarrierType: /** @type {TrafficBarrierType} */ (initialBarrierType) };
  });
  if (new Set(works.map(w => w.id)).size !== works.length) return fail('traffic.works', 'duplicate work site ID');
  return { leftHand: source.leftHand, routes, works };
}

/** @param {unknown} input */
function mapAudio(input) {
  const source = object(input, 'audio');
  if (source.version !== 1) return fail('audio.version', 'requires audio version 1');
  const {music, ambient} = source;
  if (music === undefined && ambient === undefined) return fail('audio', 'missing music or ambient');
  if (music !== undefined && (typeof music !== 'string' || !['firstlight','coastline','slipstream','reservoir'].includes(music))) {
    return fail('audio.music', 'unknown music ID');
  }
  if (ambient !== undefined && ambient !== 'ripples') return fail('audio.ambient', 'unknown ambient ID');
  return {version:1, ...(music !== undefined && {music}), ...(ambient !== undefined && {ambient})};
}

/** @param {unknown} input @param {{ allowUnknownFields?: boolean }} [options] @returns {MapPackage} */
export function validateMapPackage(input, { allowUnknownFields = false } = {}) {
  const data = object(input, 'map');
  if (Object.hasOwn(data, 'lightingTransfer')) {
    const field = data.lightingTransfer;
    if (typeof field !== 'string' || !field.length || field.length > limits.bytes ||
        field.length % 2 || /[^0-9a-f]/.test(field)) {
      return fail('lightingTransfer', 'expected a lowercase hexadecimal lighting cache');
    }
  }
  const schemaVersion = data.schemaVersion;
  if (data.format !== mapPackageFormat || (schemaVersion !== legacyMapPackageVersion && schemaVersion !== mapPackageVersion && schemaVersion !== trafficMapPackageVersion)) {
    return fail('schemaVersion', 'requires ' + mapPackageFormat + ' version ' + legacyMapPackageVersion + ', ' + mapPackageVersion + ' or ' + trafficMapPackageVersion);
  }
  if (schemaVersion === legacyMapPackageVersion && ['courierSites', 'water', 'cliffs'].some(key => Object.hasOwn(data, key))) {
    return fail('schemaVersion', 'courier sites and hazards require version ' + mapPackageVersion);
  }
  const assetVersion = data.assetVersion;
  if (assetVersion !== legacyMapAssetCatalogVersion && assetVersion !== 2 && assetVersion !== 3 && assetVersion !== 4 && assetVersion !== 5 && assetVersion !== 6 && assetVersion !== 7 && assetVersion !== 8 && assetVersion !== mapAssetCatalogVersion) {
    return fail('assetVersion', 'requires public asset catalogue version 1, 2, 3, 4, 5, 6, 7, 8 or ' + mapAssetCatalogVersion);
  }
  const id = identifier(data.id, 'id');
  if (isRetiredMapId(id)) fail('id', 'this ID belongs to an installed game map and is reserved');
  const mapRevision = identifier(data.mapRevision, 'mapRevision', /^[a-zA-Z0-9][a-zA-Z0-9._-]*$/, limits.revision);
  const name = label(data.name, 'name');
  const station = label(data.station, 'station');
  const box = object(data.bounds, 'bounds');
  const { mapCoordinate } = limits;
  const bound = (/** @type {string} */ key) => number(box[key], 'bounds.' + key, -mapCoordinate, mapCoordinate);
  const bounds = { minX: bound('minX'), maxX: bound('maxX'), minZ: bound('minZ'), maxZ: bound('maxZ') };
  if (bounds.maxX - bounds.minX < limits.minMapSpan || bounds.maxZ - bounds.minZ < limits.minMapSpan) {
    return fail('bounds', 'both axes need at least ' + limits.minMapSpan + ' m');
  }
  const rotation = number(data.rotation ?? 0, 'rotation', -limits.maxAngle, limits.maxAngle);
  const ground = object(data.terrain, 'terrain');
  const columns = number(ground.columns, 'terrain.columns', 2, limits.terrainGrid);
  const rows = number(ground.rows, 'terrain.rows', 2, limits.terrainGrid);
  if (!Number.isInteger(columns) || !Number.isInteger(rows)) return fail('terrain', 'grid sizes must be integers');
  const heights = array(ground.heights, 'terrain.heights', columns * rows, columns * rows)
    .map((value, i) => number(value, 'terrain.heights[' + i + ']', -limits.terrainHeight, limits.terrainHeight));
  const color = label(ground.color ?? mapTerrainAppearance.ground, 'terrain.color', 7);
  if (!/^#[0-9a-f]{6}$/i.test(color)) return fail('terrain.color', 'expected #RRGGBB');
  const roads = array(data.roads, 'roads', 1, limits.roads).map((value, index) => road(value, index, bounds));
  if (roads.reduce((sum, road) => sum + road.points.length, 0) > limits.totalRoadNodes) {
    return fail('roads', 'total road nodes exceed ' + limits.totalRoadNodes);
  }
  const roadIds = new Set(roads.map(road => road.id));
  if (roadIds.size !== roads.length) return fail('roads', 'duplicate road ID');
  const courses = array(data.courses, 'courses', 1, limits.courses).map((value, index) => course(value, index, roadIds));
  if (courses.reduce((sum, item) => sum + item.sections.length, 0) > limits.totalSections) {
    return fail('courses', 'total sections exceed ' + limits.totalSections);
  }
  if (courses.reduce((sum, item) => sum + item.gates.length, 0) > limits.totalGates) {
    return fail('courses', 'total gates exceed ' + limits.totalGates);
  }
  if (new Set(courses.map(course => course.id)).size !== courses.length) return fail('courses', 'duplicate course ID');
  const start = spawn(data.spawn, 'spawn', bounds);
  const resetPoints = array(data.resetPoints ?? [], 'resetPoints', 0, limits.resetPoints).map((value, i) => spawn(value, 'resetPoints[' + i + ']', bounds));
  const assets = array(data.assets ?? [], 'assets', 0, limits.assets).map((value, i) => asset(value, i, bounds, assetVersion));
  const hasTraffic = schemaVersion === trafficMapPackageVersion && Object.hasOwn(data, 'traffic') && data.traffic !== undefined;
  /** @type {MapPackage} */
  const result = {
    format: mapPackageFormat, schemaVersion, assetVersion,
    id, mapRevision, name, station, bounds, rotation, terrain: { columns, rows, heights, color },
    spawn: start, resetPoints, roads, courses, assets,
    ...(schemaVersion >= mapPackageVersion && versionTwoFields(data, bounds, courses)),
    ...(hasTraffic && { traffic: versionThreeTraffic(data.traffic, roadIds) }),
    ...(Object.hasOwn(data, 'audio') && { audio: mapAudio(data.audio) }),
  };
  if (!allowUnknownFields) {
    const details = findUnsupportedMapFieldDetails(data, result);
    if (details.length === 1 && details[0].path === 'traffic' && schemaVersion < trafficMapPackageVersion) {
      return fail('schemaVersion', 'traffic requires version ' + trafficMapPackageVersion);
    }
    if (details.length) {
      const paths = details.map(item => item.path);
      const error = /** @type {MapPackageError & { unsupportedFields?: string[], unsupportedDetails?: UnsupportedFieldDetail[] }} */ (
        new MapPackageError(paths[0], formatUnsupportedFieldsMessage(paths))
      );
      error.unsupportedFields = paths;
      error.unsupportedDetails = details;
      throw error;
    }
  }
  return result;
}

/** @param {string} text @param {{ allowUnknownFields?: boolean }} [options] @returns {MapPackage} */
export function parseMapPackage(text, options) {
  if (typeof text !== 'string' || text.length > limits.bytes || new TextEncoder().encode(text).length > limits.bytes) {
    return fail('map', 'file exceeds ' + limits.bytes + ' bytes');
  }
  let input;
  try { input = JSON.parse(text); }
  catch { return fail('map', 'invalid JSON'); }
  return validateMapPackage(input, options);
}
