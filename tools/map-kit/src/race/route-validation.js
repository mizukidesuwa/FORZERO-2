// @ts-check
import { normalizeRouteSpec } from './route-code.js';
import { routeNetworkRevision } from '../data/routes.js';

/**
 * @typedef {Readonly<import('./route-code.js').RouteRef>} Route
 * @typedef {{from:string, to:string, length?:number, span?:number}} Edge
 * @typedef {{revision?:string, minimum?:number, maximum?:number, edgeById:(id:string,direction:1|-1)=>Edge|null}} Network
 * @typedef {{networkFor?:Record<string,Network>|((campus:string,mapRevision?:string)=>Network|null)|null,
 *   expectedRevision?:string|((campus:string,mapRevision?:string)=>string|null)|null}} ValidationOptions
 * @typedef {{valid:false, route:null, error:string}} InvalidRoute
 * @typedef {InvalidRoute | {valid:true, route:Route, length:null, error:null} |
 *   {valid:true, route:Route, length:number, network:Network, error:null}} Validation
 */

/** @param {string} message @returns {InvalidRoute} */
function fail(message) { return { valid: false, route: null, error: message }; }

/** @param {unknown} input @param {ValidationOptions} [options] @returns {Validation} */
export function validateRouteRef(input, {
  networkFor = null,
  expectedRevision = null,
} = {}) {
  const route = normalizeRouteSpec(input);
  if (!route) return fail('路线引用格式无效。');
  if (route.source !== 'network') return { valid: true, route, length: null, error: null };

  const network = typeof networkFor === 'function' ? networkFor(route.campus, route.mapRevision) : networkFor?.[route.campus];
  const revision = typeof expectedRevision === 'function'
    ? expectedRevision(route.campus, route.mapRevision)
    : expectedRevision ?? network?.revision ?? routeNetworkRevision(route.campus, route.mapRevision);
  if (revision && route.networkRevision !== revision) return fail('道路网络版本不匹配。');
  if (!network || typeof network.edgeById !== 'function') return fail('本机没有这张道路网络。');

  let total = 0;
  let previousTo = null;
  for (const ref of route.edges) {
    const edge = network.edgeById(ref.id, ref.direction);
    if (!edge) return fail(`道路边不存在：${ref.id}`);
    if (previousTo !== null && edge.from !== previousTo) return fail('道路边未首尾连接。');
    const length = Number(edge.length ?? edge.span);
    if (!Number.isFinite(length) || length <= 0) return fail('道路边长度无效。');
    total += length;
    previousTo = edge.to;
  }
  const minimum = Number(network.minimum ?? 0), maximum = Number(network.maximum ?? Infinity);
  if (total < minimum || total > maximum) return fail('路线长度超出道路网络范围。');
  return { valid: true, route, length: total, network, error: null };
}

/** @param {unknown} input @param {ValidationOptions} [options] @returns {string|null} */
export function routeValidationError(input, options = {}) {
  return validateRouteRef(input, options).error;
}

