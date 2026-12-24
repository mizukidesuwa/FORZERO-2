// @ts-check
import sharedRules from '../data/shared-rules.cjs';
import { readSeedCode } from './seed-code.js';
import {
  routeCampus, routeNetworkRevision, routeRules,
} from '../data/routes.js';
import { supportsRouteSource } from '../data/maps.js';

const {
  ROUTE_NETWORK_PATTERN: NETWORK_PATTERN,
  ROUTE_TOKEN_PATTERN: TOKEN_PATTERN,
  encodeCanonicalRouteCode,
  normalizeRouteDirection: normalizeDirection,
  routeEnvelope,
  parseCanonicalRouteCode,
} = sharedRules;

/**
 * @typedef {ReturnType<typeof routeCampus> & string} RouteCampus
 * @typedef {import('../data/shared-rules.cjs').RouteRef} RouteRef
 * @typedef {RouteRef['source']} RouteSource
 * @typedef {RouteRef['variant']['direction']} RouteDirection
 * @typedef {RouteRef['edges'][number]} RouteEdge
 * @typedef {RouteRef['variant']} RouteVariant
 */

/**
 * @param {unknown} value
 * @param {RouteCampus} campus
 * @param {string | undefined} mapRevision
 * @returns {string | null}
 */
function normalizeSeed(value, campus, mapRevision) {
  if (typeof value !== 'string') return null;
  const seed = readSeedCode(value, campus, mapRevision);
  return seed && seed.length <= routeRules.maxSeedLength ? seed : null;
}

/**
 * @param {RouteRef} route
 * @returns {Readonly<RouteRef>}
 */
function freezeRoute(route) {
  for (const edge of route.edges) Object.freeze(edge);
  Object.freeze(route.edges);
  if (route.variant) Object.freeze(route.variant);
  return Object.freeze(route);
}

/**
 * Convert a route-like object to the small, serializable RouteRef contract.
 * This function deliberately does not inspect a map.  Map connectivity and
 * length checks belong to the resolver/validation layer.
 * @param {unknown} input
 * @returns {Readonly<RouteRef> | null}
 */
export function normalizeRouteSpec(input) {
  const envelope = routeEnvelope(input);
  if (!envelope) return null;
  const { raw, route } = envelope;
  const { campus, source, mapRevision } = route;
  if (!supportsRouteSource(campus, source, mapRevision)) return null;
  if (source === 'fixed') {
    if (typeof raw.id !== 'string' || !TOKEN_PATTERN.test(raw.id) || raw.id.length > routeRules.maxRouteIdLength) return null;
    route.id = raw.id;
  } else if (source === 'seed') {
    route.seed = normalizeSeed(raw.seed ?? raw.id, campus, mapRevision);
    if (!route.seed) return null;
    route.id = typeof raw.id === 'string' && TOKEN_PATTERN.test(raw.id) ? raw.id : `seed-${route.seed}`;
  } else {
    const rev = typeof raw.networkRevision === 'string' ? raw.networkRevision : routeNetworkRevision(campus, mapRevision);
    route.networkRevision = rev;
    if (!rev || !NETWORK_PATTERN.test(rev) || rev.length > routeRules.maxNetworkRevisionLength) return null;
  }
  if (raw.layout !== undefined) {
    if (typeof raw.layout !== 'string' || !/^[0-9a-f]{8}$/i.test(raw.layout)) return null;
    route.layout = raw.layout.toLowerCase();
  }
  return freezeRoute(route);
}

/**
 * Parse the compact `R1.campus.source.payload.direction.laps[.edges]` form.
 * @param {unknown} text
 * @param {string} [mapRevision]
 * @returns {Readonly<RouteRef> | null}
 */
export function parseRouteCode(text, mapRevision) {
  return parseCanonicalRouteCode(text, routeCampus, normalizeRouteSpec, mapRevision, routeRules);
}

/**
 * Encode a route spec into a shareable `R1...` code string.
 * @param {unknown} input
 * @returns {string | null}
 */
export function encodeRouteCode(input) {
  return encodeCanonicalRouteCode(normalizeRouteSpec(input), routeRules);
}

/**
 * @param {unknown} input
 * @returns {boolean}
 */
export function isValidRouteSpec(input) {
  return normalizeRouteSpec(input) !== null;
}

export { normalizeDirection as normalizeRouteDirection };
