// @ts-check
'use strict';
const districtRuleCatalog = require('./district-rules.cjs');
const districtSceneCatalog = require('./district-scenes.cjs');
const { DISTRICT_CHASE_RULES } = districtRuleCatalog;

const ONLINE_CHASE_RULES = Object.freeze({
  rounds: 3,
  headStartMs: 6000,
  durationMs: 120_000,
  catchDistance: 3.5,
  catchHeight: 1.6,
  sightHeight: 1.1,
  sightStep: .7,
  lockDurationMs: 650,
  immediateCatchDistance: .85,
  freshPoseMs: 650,
  lockSampleGapMs: 450,
  cloakDurationMs: 4500,
  cloakCooldownMs: 22_000,
  revealDistance: 55,
  terrorDistance: 85,
  pingIntervalMs: 4000,
  pingFadeMs: 4200,
  pointsPerCatch: 2,
  sweepBonus: 1,
  survivePoints: 3,
  halfSurviveMs: 60_000,
  halfSurvivePoints: 1,
});

/** @param {string} format */
function isChaseFormat(format) {
  return format === 'chase' || format === DISTRICT_CHASE_RULES.format;
}

const ALL_ROUND_VEHICLES = Object.freeze(/** @type {const} */ (['bike','ebike','chair','trail']));
const ROOM_ROUNDS = Object.freeze({bo1:1, bo3:3, league:5, random:3, triathlon:ALL_ROUND_VEHICLES.length,
  chase:ONLINE_CHASE_RULES.rounds, [DISTRICT_CHASE_RULES.format]:DISTRICT_CHASE_RULES.rounds});

/** @typedef {keyof typeof ROOM_ROUNDS} RoomFormat */
/** @typedef {'lobby'|'tuning'|'race'|'between'|'done'} RoomPhase */
/** @typedef {{number:number, id:string}} RoundIdentity */
/** @type {Readonly<Record<RoomPhase,readonly RoomPhase[]>>} */
const ROOM_TRANSITIONS = {
  lobby:['tuning','race'], tuning:['race','done'], race:['between','done'], between:['tuning','race','done'], done:['lobby'],
};

/** @param {RoomPhase} from @param {RoomPhase} to */
function canChangeRoomPhase(from, to) {
  return Object.hasOwn(ROOM_TRANSITIONS, from) && ROOM_TRANSITIONS[from].includes(to);
}

/** @param {RoundIdentity} round */
function roundCommandFields(round) {
  return {round:round.number, roundId:round.id};
}

/** Only clients without negotiated round identity may omit roundId.
 * @param {{phase:RoomPhase,round?:RoundIdentity|null}} room
 * @param {{roundIdentity?:boolean}} player @param {{round?:unknown,roundId?:unknown}} body */
function isCurrentRound(room,player,body) {
  return room.phase === 'race' && !!room.round && body.round === room.round.number &&
    (body.roundId === room.round.id || (body.roundId === undefined && !player.roundIdentity));
}

/** @param {unknown} value @returns {value is Record<string,unknown>} */
function isRecord(value) {
  return !!value && typeof value === 'object' && !Array.isArray(value);
}

/** @param {unknown} rule @returns {rule is 'free'|'standard'|'advanced'|'pro'} */
function isRideModeRule(rule) {
  return rule === 'free' || rule === 'standard' || rule === 'advanced' || rule === 'pro';
}

const roomWeatherIds = Object.freeze(['day','sunset','night','rain','cycle','cloudy','overcast','heavy']);
/** @typedef {Readonly<{minute:number,period:'fixed'|'6'|'24'|'48'|'96'}>} SkySetting */
/** Only a deterministic time can be shared by a room or recorded ride.
 * @param {unknown} value @returns {value is SkySetting} */
function isSkySetting(value) {
  return isRecord(value) && Object.keys(value).length===2 &&
    typeof value.minute==='number' && Number.isInteger(value.minute) && value.minute>=0 && value.minute<1440 &&
    typeof value.period==='string' && ['fixed','6','24','48','96'].includes(value.period);
}

/** Check the room envelope before changing local state. Routes and skins have separate validators.
 * @param {unknown} state @param {number} protocol @returns {boolean} */
function validRoomSnapshot(state, protocol) {
  if (!isRecord(state) || state.protocol !== protocol || !isRideModeRule(state.rideModeRule) ||
      typeof state.weather!=='string' || !roomWeatherIds.includes(state.weather) || (state.sky!=null && !isSkySetting(state.sky)) ||
      typeof state.phase !== 'string' || !Object.hasOwn(ROOM_TRANSITIONS,state.phase) ||
      typeof state.format !== 'string' || !Object.hasOwn(ROOM_ROUNDS,state.format) ||
      typeof state.matchId !== 'string' || !state.matchId || !isRecord(state.route) ||
      !Array.isArray(state.players) || !Array.isArray(state.history) ||
      !Array.isArray(state.standing) || !Array.isArray(state.winners)) return false;
  const ids = new Set();
  for (const player of state.players) {
    if (!isRecord(player) || typeof player.id !== 'string' || !player.id || ids.has(player.id)) return false;
    ids.add(player.id);
  }
  const {round,tuning,phase} = state;
  if (phase === 'tuning') return round === null && isRecord(tuning) && Number.isFinite(tuning.endsAt);
  if (tuning != null) return false;
  if (phase === 'lobby') return round === null;
  // A departure during tuning can finish the match before any round was started.
  if (phase === 'done' && round === null) return true;
  if (!isRecord(round) || typeof round.number !== 'number' || !Number.isSafeInteger(round.number) ||
      round.number < 1 || round.id !== state.matchId + ':' + round.number ||
      typeof round.goAt !== 'number' || typeof round.deadline !== 'number' ||
      !Number.isFinite(round.goAt) || !Number.isFinite(round.deadline) || round.deadline <= round.goAt ||
      !Array.isArray(round.results) || !isRecord(round.builds)) return false;
  return phase !== 'race' || !isChaseFormat(state.format) || (isRecord(round.chase) &&
    typeof round.chase.hunterId === 'string' && isRecord(round.chase.caught));
}

/**
 * @typedef {import('./maps.cjs').RouteSource} RouteSource
 * @typedef {{ id: string, direction: 1 | -1 }} RouteEdge
 * @typedef {{ direction: 'forward'|'reverse', laps: number }} RouteVariant
 * @typedef {{schemaVersion:number, campus:string, source:RouteSource, id:string|null, seed:string|null,
 *   networkRevision:string|null, edges:readonly RouteEdge[], variant:Readonly<RouteVariant>,
 *   layout?:string, mapRevision?:string}} RouteRef
 */
const ROUTE_RULES = Object.freeze({
  schemaVersion: 1,
  codePrefix: 'R',
  maxCodeLength: 12288,
  maxEdges: 1024,
  maxWorkshopLength: 20000,
  workshopPaceKph: 18,
  workshopLaps: 3,
  workshopTimeMs: 60 * 60_000,
  maxEdgeIdLength: 48,
  maxLaps: 9,
  maxRouteIdLength: 64,
  maxSeedLength: 16,
  maxNetworkRevisionLength: 40,
});

/** Full race distance in metres, including repeats. Older rooms have no distance.
 * @param {number} [metres] @returns {number} Deadline relative to the start, in ms. */
function workshopDurationMs(metres = 0) {
  const bounded = Math.min(ROUTE_RULES.maxWorkshopLength * ROUTE_RULES.workshopLaps, Math.max(0, Math.round(metres*1000)/1000));
  return Math.max(ROUTE_RULES.workshopTimeMs, Math.ceil(bounded * 60 / (1000 * ROUTE_RULES.workshopPaceKph)) * 60_000);
}

const maps = require('./maps.cjs');
const skinV2 = require('./skin-v2.cjs');

/** @param {Record<string, any>} source */
function parseSkinV2(source) {
  return skinV2.parse(source,{
    id:new RegExp(SKIN_CONSTANTS.skinIdPattern),retired:SKIN_CONSTANTS.retiredIds,
    vehicles:SKIN_CONSTANTS.vehicles,defaults:SKIN_CONSTANTS.proportionDefaults,envelope:skinModelEnvelope,
  });
}

const SKIN_ID_LIMIT = 48;
const SKIN_CONSTANTS = Object.freeze({
  retiredIds: Object.freeze(['yellow-orb', 'forzero-club-rider']),
  schemaVersion: 1,
  rig: 'shared-rider-v1',
  maxAccessories: 6,
  maxTriangleBudget: 4000,
  maxModelParts: 72,
  maxIdLength: SKIN_ID_LIMIT,
  skinIdPattern: `^[a-z0-9][a-z0-9_-]{0,${SKIN_ID_LIMIT-1}}$`,
  maxLabelLength: 64,
  maxPaletteEntries: 16,
  maxUnresolvedEntries: 12,
  maxSpecBytes: 50_000,
  modelAnchors: Object.freeze(['body', 'head', 'neck', 'back', 'leftHand', 'rightHand', 'leftFoot', 'rightFoot']),
  partIdPattern: '^[a-z][a-z0-9_-]{0,31}$',
  materialPattern: '^[a-z][a-zA-Z0-9_-]{0,23}$',
  forbiddenPartPattern: 'helmet|backpack',
  coordinateRange: Object.freeze([-2.5, 2.5]),
  sizeRange: Object.freeze([.004, 1.2]),
  radiusRange: Object.freeze([.004, .45]),
  modelTriangleCosts: Object.freeze({ ellipsoid: 288, tube: 40, box: 12, 'bevel-box': 44 }),
  classes: Object.freeze(['palette', 'accessory', 'model']),
  headModes: Object.freeze(['separate', 'integrated']),
  limbModes: Object.freeze(['full', 'simplified', 'hidden']),
  animationProfiles: Object.freeze(['seated', 'seated-soft', 'upright']),
  vehicles: Object.freeze(['bike', 'ebike', 'chair', 'trail']),
  accessories: Object.freeze(['eye', 'belly', 'scarf', 'vest', 'tail', 'antenna']),
  proportionRules: Object.freeze({
    heightScale: Object.freeze([0.94, 1.06]),
    bodyWidthScale: Object.freeze([0.88, 1.14]),
    bodyDepthScale: Object.freeze([0.88, 1.14]),
    headWidthScale: Object.freeze([0.90, 1.12]),
    headHeightScale: Object.freeze([0.90, 1.12]),
    limbRadiusScale: Object.freeze([0.85, 1.12]),
    handScale: Object.freeze([0.85, 1.15]),
    footScale: Object.freeze([0.85, 1.15]),
    neckWidthScale: Object.freeze([0.88, 1.14]),
    neckLengthScale: Object.freeze([0.04, 0.22]),
  }),
  proportionDefaults: Object.freeze({
    heightScale: 1,
    bodyWidthScale: 1,
    bodyDepthScale: 1,
    headWidthScale: 1,
    headHeightScale: 1,
    limbRadiusScale: 1,
    handScale: 1,
    footScale: 1,
    neckWidthScale: 1,
    neckLengthScale: 0.08,
  }),
  boundsRules: Object.freeze({
    width: Object.freeze([0.76, 1.10]),
    height: Object.freeze([1.42, 1.92]),
    depth: Object.freeze([0.60, 0.96]),
  }),
  geometryRules: Object.freeze({
    depth: Object.freeze([0.45, 0.96]),
    height: Object.freeze([1.08, 1.90]),
    width: Object.freeze([0.40, 1.10]),
    bodySpan: Object.freeze([0.26, 0.78]),
    headSpan: Object.freeze([0.18, 0.56]),
    bodyEllipsoid: Object.freeze([
      Object.freeze([0.15, 0.27]), Object.freeze([0.21, 0.35]), Object.freeze([0.14, 0.29]),
    ]),
    bodyBox: Object.freeze([
      Object.freeze([0.30, 0.54]), Object.freeze([0.42, 0.70]), Object.freeze([0.28, 0.58]),
    ]),
    headEllipsoid: Object.freeze([
      Object.freeze([0.11, 0.22]), Object.freeze([0.11, 0.22]), Object.freeze([0.11, 0.22]),
    ]),
    headBox: Object.freeze([
      Object.freeze([0.22, 0.44]), Object.freeze([0.22, 0.44]), Object.freeze([0.22, 0.44]),
    ]),
    bodyCenter: Object.freeze([
      Object.freeze([-0.35, 0.15]), Object.freeze([1.05, 1.30]), Object.freeze([-0.10, 0.10]),
    ]),
    headCenter: Object.freeze([
      Object.freeze([-0.05, 0.20]), Object.freeze([1.45, 1.72]), Object.freeze([-0.10, 0.10]),
    ]),
    hipOffset: Object.freeze({ xFactor: 0.72, xMinimum: 0.76, yFactor: 0.75, zFactor: 0.72 }),
  }),
  riderHip: Object.freeze([-0.222, 0.990, 0]),
});

/** Count validated primitives using the same costs as Shape and the LAN admission gate.
 * @param {readonly {primitive:string}[]} parts @returns {number}
 */
function skinTriangleCount(parts) {
  const costs = /** @type {Record<string,number>} */ (SKIN_CONSTANTS.modelTriangleCosts);
  return parts.reduce((sum, p) => sum + (Object.hasOwn(p,'v2') ? skinV2.cost(p) : costs[p.primitive]), 0);
}

/**
 * @typedef {'ellipsoid' | 'tube' | 'box' | 'bevel-box'} SkinPrimitiveKind
 * @typedef {object} SkinModelPrimitive
 * @property {string} id
 * @property {SkinPrimitiveKind} primitive
 * @property {string} material
 * @property {boolean} [v2]
 * @property {string} [bind]
 * @property {number} [intensity]
 * @property {string} [finish]
 * @property {number} [sides]
 * @property {any} [geometry]
 * @property {any[]} [chain]
 * @property {string} [anchor]
 * @property {number[]} [center]
 * @property {number[]} [size]
 * @property {number[]} [from]
 * @property {number[]} [to]
 * @property {number} [radius]
 * @property {number} [radius2]
 * @property {number} yaw
 * @property {number} roll
 * @typedef {{ low: number[], high: number[] }} SkinPartBounds
 */

/**
 * @param {'ellipsoid' | 'box' | 'bevel-box'} primitive
 * @param {number[]} scaledSize
 * @param {number} yaw
 * @param {number} roll
 * @returns {number[]}
 */
function rotatedSkinHalfExtents(primitive, scaledSize, yaw, roll) {
  const [x, y, z] = scaledSize;
  const cosYaw = Math.cos(yaw), sinYaw = Math.sin(yaw);
  const cosRoll = Math.cos(roll), sinRoll = Math.sin(roll);
  // Shape uses placement(center, 0, yaw, roll): roll about Z, then yaw about Y.
  const rows = [
    [cosYaw * cosRoll, -cosYaw * sinRoll, sinYaw],
    [sinRoll, cosRoll, 0],
    [-sinYaw * cosRoll, sinYaw * sinRoll, cosYaw],
  ];
  return rows.map(([rx, ry, rz]) => primitive === 'ellipsoid'
    ? Math.hypot(rx * x, ry * y, rz * z)
    : (Math.abs(rx * x) + Math.abs(ry * y) + Math.abs(rz * z)) * 0.5);
}

/**
 * Compute the scaled model and part bounds used by both skin validators.
 * @param {readonly SkinModelPrimitive[]} parts
 * @param {Readonly<Record<string, number>>} proportions
 * @returns {SkinPartBounds & { partBounds: Map<string, SkinPartBounds> }}
 */
function skinModelEnvelope(parts, proportions) {
  const [hipX, hipY] = SKIN_CONSTANTS.riderHip;
  const { heightScale, bodyWidthScale, bodyDepthScale, headHeightScale, headWidthScale, limbRadiusScale } = proportions;
  const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
  /** @type {Map<string, SkinPartBounds>} */
  const partBounds = new Map();
  /** @param {number[]} coords */
  const point = ([x, y, z]) => [
    hipX + (x - hipX) * bodyDepthScale,
    hipY + (y - hipY) * heightScale,
    z * bodyWidthScale,
  ];
  /**
   * @param {string} id
   * @param {number[]} center
   * @param {number[]} extent
   */
  const include = (id, center, extent) => {
    const lo = center.map((value, axis) => value - extent[axis]);
    const hi = center.map((value, axis) => value + extent[axis]);
    for (let axis = 0; axis < 3; axis++) {
      low[axis] = Math.min(low[axis], lo[axis]);
      high[axis] = Math.max(high[axis], hi[axis]);
    }
    partBounds.set(id, { low: lo, high: hi });
  };
  for (const part of parts) {
    if (part.primitive === 'tube') {
      const from = point(part.from ?? [0, 0, 0]);
      const to = point(part.to ?? [0, 0, 0]);
      const baseRadius = part.radius ?? 0;
      const radius = Math.max(baseRadius, part.radius2 ?? baseRadius) * limbRadiusScale;
      include(part.id, from.map((value, axis) => (value + to[axis]) * 0.5),
        from.map((value, axis) => Math.abs(to[axis] - value) * 0.5 + radius));
      continue;
    }
    const isHead = /head|eye/i.test(part.id);
    const axisScale = [
      bodyDepthScale,
      heightScale * (isHead ? headHeightScale : 1),
      bodyWidthScale * (isHead ? headWidthScale : 1),
    ];
    const center = point(part.center ?? [0, 0, 0]);
    const scaledSize = (part.size ?? [0, 0, 0]).map((value, axis) => value * axisScale[axis]);
    include(part.id, center, rotatedSkinHalfExtents(part.primitive, scaledSize, part.yaw, part.roll));
  }
  return { low, high, partBounds };
}

const ROUTE_SOURCE_CODE = Object.freeze({ fixed: 'f', seed: 's', network: 'n' });
/** @type {Readonly<Record<string, 'fixed' | 'seed' | 'network'>>} */
const ROUTE_SOURCE_BY_CODE = Object.freeze({ f: 'fixed', s: 'seed', n: 'network' });
const ROUTE_TOKEN_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
const ROUTE_NETWORK_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]{0,39}$/;

/**
 * @param {unknown} value
 * @param {number} maxLength
 * @returns {string | null}
 */
function decodeRouteToken(value, maxLength) {
  if (typeof value !== 'string') return null;
  let decoded;
  try { decoded = decodeURIComponent(value); }
  catch { return null; }
  return decoded.length > 0 && decoded.length <= maxLength ? decoded : null;
}

/** @param {string} value @returns {string} */
function encodeRouteToken(value) {
  // Dot separates route fields and is left untouched by encodeURIComponent.
  return encodeURIComponent(value).replaceAll('.', '%2E');
}

/** @param {unknown} value @returns {'forward' | 'reverse' | null} */
function normalizeRouteDirection(value) {
  if (value === 'reverse' || value === -1 || value === '-1') return 'reverse';
  if (value === 'forward' || value === 1 || value === '1' || value == null) return 'forward';
  return null;
}

/** Read numeric fields without accepting booleans, arrays or object coercion.
 * @param {unknown} value */
function routeInteger(value) {
  return typeof value === 'number' || (typeof value === 'string' && /^\d+$/.test(value)) ? Number(value) : NaN;
}

/** Validate the common R1 fields before the caller checks its installed maps and source-specific payload.
 * @param {unknown} value @returns {{raw:Record<string,unknown>, route:RouteRef}|null} */
function routeEnvelope(value) {
  if (!isRecord(value) || typeof value.campus !== 'string') return null;
  const campus = value.campus.trim().toLowerCase();
  const schemaVersion = routeInteger(value.schemaVersion ?? ROUTE_RULES.schemaVersion);
  if (!campus || schemaVersion !== ROUTE_RULES.schemaVersion) return null;
  const edges = normalizeRouteEdges(value.edges);
  if (!edges) return null;
  const source = value.source ?? (edges.length || value.networkRevision ? 'network' : value.seed ? 'seed' : 'fixed');
  if (source !== 'fixed' && source !== 'seed' && source !== 'network') return null;
  if ((source === 'network') !== (edges.length > 0)) return null;
  const variant = value.variant ?? {};
  if (!isRecord(variant)) return null;
  const direction = normalizeRouteDirection(variant.direction ?? value.direction);
  const laps = routeInteger(variant.laps ?? value.laps ?? 1);
  if (!direction || !Number.isInteger(laps) || laps < 1 || laps > ROUTE_RULES.maxLaps) return null;
  const { mapRevision } = value;
  if (mapRevision !== undefined && (typeof mapRevision !== 'string' || !ROUTE_TOKEN_PATTERN.test(mapRevision))) return null;
  return { raw:value, route:{
    schemaVersion, campus, source, id:null, seed:null, networkRevision:null, edges, variant: { direction, laps },
    ...(mapRevision === undefined ? {} : { mapRevision }),
  }};
}

/** @param {unknown} value @returns {1 | -1 | null} */
function normalizeRouteEdgeDirection(value) {
  if (value === -1 || value === 'reverse' || value === '-1') return -1;
  if (value === 1 || value === 'forward' || value === '1' || value == null) return 1;
  return null;
}

/**
 * @param {unknown} edges
 * @param {{ maxEdges: number, maxEdgeIdLength: number }} [rules]
 * @returns {{ id: string, direction: 1 | -1 }[] | null}
 */
function normalizeRouteEdges(edges, rules = ROUTE_RULES) {
  if (edges == null) return [];
  if (!Array.isArray(edges) || edges.length > rules.maxEdges) return null;
  const normalized = [];
  for (const item of edges) {
    const id = typeof item === 'string' ? item : item?.id;
    const direction = normalizeRouteEdgeDirection(typeof item === 'string' ? 1 : item?.direction);
    if (!direction || typeof id !== 'string' || !ROUTE_TOKEN_PATTERN.test(id) ||
        id.length > rules.maxEdgeIdLength || id.includes('~')) {
      return null;
    }
    normalized.push({ id, direction });
  }
  return normalized;
}

/**
 * @param {string} value
 * @param {{ maxEdges: number, maxEdgeIdLength: number }} [rules]
 * @returns {{ id: string, direction: 1 | -1 }[] | null}
 */
function decodeRouteEdges(value, rules = ROUTE_RULES) {
  if (!value) return [];
  const parts = value.split(',');
  if (parts.length > rules.maxEdges) return null;
  return normalizeRouteEdges(parts.map(part => {
    const split = part.lastIndexOf('~');
    if (split <= 0) return null;
    const id = decodeRouteToken(part.slice(0, split), rules.maxEdgeIdLength);
    const direction = part.slice(split + 1);
    return id == null ? null : { id, direction };
  }), rules);
}

/**
 * @template T
 * @param {unknown} text
 * @param {(value: string) => string | null} resolveCampus
 * @param {(input: unknown) => T | null} normalizeRoute
 * @param {string | undefined} [mapRevision]
 * @param {{
 *   schemaVersion: number,
 *   codePrefix: string,
 *   maxCodeLength: number,
 *   maxRouteIdLength: number,
 *   maxSeedLength: number,
 *   maxNetworkRevisionLength: number,
 *   maxEdges: number,
 *   maxEdgeIdLength: number,
 * }} [rules]
 * @returns {T | null}
 */
function parseCanonicalRouteCode(text, resolveCampus, normalizeRoute, mapRevision, rules = ROUTE_RULES) {
  if (typeof text !== 'string' || text.length > rules.maxCodeLength) return null;
  const parts = text.trim().split('.');
  if (parts.length < 6 || parts.length > 7 || parts[0] !== `${rules.codePrefix}${rules.schemaVersion}`) return null;
  const campus = resolveCampus(parts[1]);
  const source = ROUTE_SOURCE_BY_CODE[parts[2]];
  if (!campus || !source) return null;
  const max = source === 'network' ? rules.maxNetworkRevisionLength : source === 'seed' ? rules.maxSeedLength : rules.maxRouteIdLength;
  const payload = decodeRouteToken(parts[3], max);
  const direction = normalizeRouteDirection(parts[4]);
  const laps = routeInteger(parts[5]);
  if (!payload || !direction || !Number.isInteger(laps)) return null;
  const edges = parts.length === 7 ? decodeRouteEdges(parts[6], rules) : [];
  if (!edges) return null;
  return normalizeRoute(source === 'fixed'
    ? { schemaVersion: rules.schemaVersion, campus, mapRevision, source, id: payload, edges, variant: { direction, laps } }
    : source === 'seed'
      ? { schemaVersion: rules.schemaVersion, campus, mapRevision, source, seed: payload, edges, variant: { direction, laps } }
      : { schemaVersion: rules.schemaVersion, campus, mapRevision, source, networkRevision: payload, edges, variant: { direction, laps } });
}

/**
 * @param {Readonly<RouteRef> | null} route
 * @param {{ schemaVersion: number, codePrefix: string, maxCodeLength: number }} [rules]
 * @returns {string | null}
 */
function encodeCanonicalRouteCode(route, rules = ROUTE_RULES) {
  if (!route) return null;
  const payload = route.source === 'fixed' ? route.id : route.source === 'seed' ? route.seed : route.networkRevision;
  if (!payload) return null;
  const edges = route.edges.length
    ? '.' + route.edges.map((/** @type {{ id: string, direction: 1 | -1 }} */ edge) => `${encodeRouteToken(edge.id)}~${edge.direction}`).join(',')
    : '';
  const code = `${rules.codePrefix}${route.schemaVersion}.${route.campus}.${ROUTE_SOURCE_CODE[route.source]}.${encodeRouteToken(payload)}.${route.variant.direction}.${route.variant.laps}${edges}`;
  return code.length <= rules.maxCodeLength ? code : null;
}

/** @param {any} spec @returns {string} */
function canonicalSkinText(spec) {
  return JSON.stringify({
    schemaVersion: spec.schemaVersion,
    id: spec.id,
    label: spec.label,
    class: spec.class,
    rig: spec.rig,
    palette: spec.palette,
    proportions: spec.proportions,
    headMode: spec.headMode,
    limbMode: spec.limbMode,
    animationProfile: spec.animationProfile,
    accessories: spec.accessories,
    allowedVehicles: spec.allowedVehicles,
    bounds: spec.bounds,
    triangleBudget: spec.triangleBudget,
    model: spec.model ?? null,
    unlock: spec.unlock ?? null,
  });
}

/** @param {any} spec @returns {string} */
function computeSkinSpecHash(spec) {
  let hash = 2166136261;
  for (const char of canonicalSkinText(spec)) {
    hash ^= char.codePointAt(0) ?? 0;
    hash = Math.imul(hash, 16777619) >>> 0;
  }
  return `fnv1a-${hash.toString(16).padStart(8, '0')}`;
}

module.exports = {
  roomWeatherIds, isSkySetting,
  MAX_SAVE_BYTES: 10_000_000,
  ONLINE_CHASE_RULES,
  ROOM_ROUNDS, ALL_ROUND_VEHICLES, canChangeRoomPhase, roundCommandFields, isCurrentRound, validRoomSnapshot, isRideModeRule,
  ...districtRuleCatalog,
  ...districtSceneCatalog,
  isChaseFormat,
  ROUTE_RULES, workshopDurationMs,
  ROUTE_SOURCE_CODE,
  ROUTE_SOURCE_BY_CODE,
  ROUTE_TOKEN_PATTERN,
  ROUTE_NETWORK_PATTERN,
  decodeRouteToken,
  encodeRouteToken,
  normalizeRouteDirection,
  normalizeRouteEdgeDirection,
  normalizeRouteEdges,
  routeEnvelope,
  decodeRouteEdges,
  parseCanonicalRouteCode,
  encodeCanonicalRouteCode,
  ...maps,
  SKIN_CONSTANTS, skinV2, parseSkinV2,
  skinTriangleCount,
  skinModelEnvelope,
  canonicalSkinText,
  computeSkinSpecHash,
};
