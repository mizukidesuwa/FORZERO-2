import { mapDefinition } from '../data/maps.js';
import { getCourseVariant } from '../race/course-variants.js';
import { encodeRouteCode, normalizeRouteSpec, parseRouteCode } from '../race/route-code.js';
import { canonicalRouteKey } from '../race/route-key.js';
import { courseLayoutFingerprint } from '../race/route-layout.js';
import { validateRouteRef } from '../race/route-validation.js';
import { getCampusProvider } from './registry.js';

/**
 * Resolve a RouteRef against the installed revision, with optional alternate fixtures or generation providers.
 * @param {unknown} value
 * @param {{ coursesByCampus?: Record<string, any[]> | null,
 * makeSeedCourse?: typeof import('./seed-courses.js').makeSeedCourse | null,
 * networkFor?: typeof import('./seed-courses.js').networkForCampus | null,
 * makeNetworkCourse?: typeof import('./seed-courses.js').makeNetworkCourse | null,
 * expectedRevision?: string | null, mapRevision?: string }} [options]
 */
export function resolveRouteRef(value, {
  coursesByCampus = null,
  makeSeedCourse = null,
  networkFor = null,
  makeNetworkCourse = null,
  expectedRevision = null,
  mapRevision: requestedRevision,
} = {}) {
  const suppliedCode = typeof value === 'object' && value ? value.code : null;
  if (requestedRevision && value?.mapRevision && requestedRevision !== value.mapRevision) return null;
  const input = typeof value === 'string'
    ? parseRouteCode(value, requestedRevision)
    : normalizeRouteSpec(requestedRevision ? { ...value, mapRevision: requestedRevision } : value);
  if (!input) return null;
  const mapRevision = input.mapRevision ?? mapDefinition(input.campus)?.mapRevision;
  const route = normalizeRouteSpec({ ...input, mapRevision });
  const provider = getCampusProvider(route.campus, mapRevision);
  let base;
  if (route.source === 'network') {
    const validation = validateRouteRef(route, { networkFor, expectedRevision });
    if (!validation.valid || typeof makeNetworkCourse !== 'function') return null;
    base = makeNetworkCourse({ ...route, variant: { direction: 'forward', laps: 1 } }, validation.network);
  } else if (route.source === 'seed') {
    base = makeSeedCourse?.(route.seed, route.campus, mapRevision);
  } else {
    const activeRevision = mapDefinition(route.campus)?.mapRevision;
    const suppliedCourses = activeRevision === mapRevision ? coursesByCampus?.[route.campus] : null;
    const courses = suppliedCourses ?? provider?.getCourses?.() ?? [];
    base = courses.find(course => course.id === route.id);
  }
  if (!base || base.campus !== route.campus || (base.mapRevision && base.mapRevision !== mapRevision)) return null;
  const event = getCourseVariant(base, route.variant);
  const actualVariant = event.variant ?? { direction: 'forward', laps: 1 };
  if (actualVariant.direction !== route.variant.direction || actualVariant.laps !== route.variant.laps) return null;
  const layout = courseLayoutFingerprint(event);
  if (route.layout && route.layout !== layout) return null;
  const code = encodeRouteCode(route);
  if (suppliedCode && suppliedCode !== code) return null;
  return Object.freeze({
    route: normalizeRouteSpec({ ...route, layout }), event, code, key: canonicalRouteKey(route), layout, mapRevision,
  });
}

export function routeRefForCourse(event, variant = event?.variant ?? {}) {
  if (!event?.campus || !event.id) return null;
  const { direction = 'forward', laps = 1 } = variant;
  const course = getCourseVariant(event, { direction, laps });
  const actualVariant = course.variant ?? { direction: 'forward', laps: 1 };
  if (actualVariant.direction !== direction || actualVariant.laps !== laps) return null;
  const source = event.networkRevision && Array.isArray(event.networkEdges) ? 'network' : event.seed ? 'seed' : 'fixed';
  const route = normalizeRouteSpec({
    campus: event.campus, source, id: event.id, seed: event.seed,
    networkRevision: event.networkRevision, edges: event.networkEdges,
    variant: actualVariant, layout: courseLayoutFingerprint(course), mapRevision: event.mapRevision ?? mapDefinition(event.campus)?.mapRevision,
  });
  return route ? Object.freeze({ route, code: encodeRouteCode(route), key: canonicalRouteKey(route) }) : null;
}
