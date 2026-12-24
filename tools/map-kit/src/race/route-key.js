// @ts-check
import { normalizeRouteSpec } from './route-code.js';

/**
 * Compute an 8-character FNV-1a hex digest for a string.
 * @param {string} text
 * @returns {string}
 */
function hashText(text) {
  let hash = 2166136261;
  for (const symbol of text) hash = Math.imul(hash ^ symbol.charCodeAt(0), 16777619);
  return (hash >>> 0).toString(16).padStart(8, '0');
}

/**
 * @param {unknown} value
 * @returns {Record<string, any> | null}
 */
function routeInput(value) {
  if (!value || typeof value !== 'object') return null;
  const raw = /** @type {Record<string, any>} */ (value);
  if (raw.schemaVersion && raw.campus && raw.source) return raw;
  return {
    schemaVersion: 1,
    campus: raw.campus,
    source: raw.seed ? 'seed' : raw.edges?.length ? 'network' : 'fixed',
    id: raw.id,
    seed: raw.seed,
    networkRevision: raw.networkRevision,
    edges: raw.edges,
    variant: raw.variant,
    layout: raw.layout,
  };
}

/**
 * Build a stable canonical string identifying route geometry and variant.
 * @param {unknown} input
 * @returns {string | null}
 */
export function canonicalRouteKey(input) {
  const route = normalizeRouteSpec(routeInput(input));
  if (!route) return null;
  const payload = route.source === 'fixed' ? route.id : route.source === 'seed' ? route.seed : route.networkRevision;
  const edges = route.edges.map(edge => `${edge.id}:${edge.direction}`).join(',');
  return [route.schemaVersion, route.campus, route.source, payload, route.variant.direction, route.variant.laps, edges].join('|');
}

export { hashText as routeHash };
