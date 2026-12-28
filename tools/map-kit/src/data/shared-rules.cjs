// @ts-check
'use strict';
/** @param {unknown} value @returns {value is Record<string,unknown>} */
function isRecord(value) {
  return !!value && typeof value === 'object' && !Array.isArray(value);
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
  // Serialized by the workshop exporter. The game calculates the deadline.
  workshopPaceKph: 18,
  workshopLaps: 3,
  workshopTimeMs: 60 * 60_000,
  maxEdgeIdLength: 48,
  maxLaps: 9,
  maxRouteIdLength: 64,
  maxSeedLength: 16,
  maxNetworkRevisionLength: 40,
});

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

module.exports = {
  ROUTE_RULES,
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
};
