// @ts-check
import { courseVariantRules } from '../data/race.js';

/** @typedef {{ supportsReverse?:boolean, gates:ReadonlyArray<{p:readonly number[]}> }} Course */
/** @typedef {import('./route-code.js').RouteVariant} Variant */

/** @param {Course} event */
export function courseIsLoop(event) {
  const first = event.gates[0], last = event.gates.at(-1);
  if (!first || !last) return false;
  const a = first.p, b = last.p;
  return Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) <= courseVariantRules.loopTolerance;
}

/** @param {(Course & {baseCourse?:Course})|null|undefined} event */
export function courseSupportsReverse(event) {
  const base = event?.baseCourse ?? event;
  return !!base && base.supportsReverse !== false;
}

/** @param {Partial<Variant>} [variant] */
export function courseVariantSuffix({ direction, laps = 1 } = {}) {
  return (direction === 'reverse' ? ':rev' : '') + (laps > 1 ? ':' + laps + 'lap' : '');
}

/** @param {Course} base @param {Partial<Variant>} [options] @returns {Variant} */
export function resolveCourseVariant(base, { direction, laps = 1 } = {}) {
  return {
    direction: direction === 'reverse' && courseSupportsReverse(base) ? 'reverse' : 'forward',
    laps: courseIsLoop(base) && courseVariantRules.laps.includes(laps) ? laps : 1,
  };
}
