// @ts-check

import { mix } from '../core/math.js';

/** @typedef {{ buildingAt: (x: number, z: number, margin: number, y: number) => unknown }} SightQuery */
/** @typedef {{ revealDistance: number, catchHeight: number, sightStep: number, sightHeight: number }} SightRules */

/**
 * @param {readonly number[]} from
 * @param {readonly number[]} to
 * @param {SightRules} rules
 * @param {SightQuery} query
 * @returns {{distance: number, visible: boolean}}
 */
export function chaseContact(from, to, rules, query) {
  const distance = Math.hypot(to[0] - from[0], to[2] - from[2]);
  if (distance > rules.revealDistance || Math.abs(to[1] - from[1]) > rules.catchHeight) {
    return { distance, visible: false };
  }
  const steps = Math.max(2, Math.ceil(distance / rules.sightStep));
  for (let i = 1; i < steps; i++) {
    const t = i / steps;
    const x = mix(from[0], to[0], t), z = mix(from[2], to[2], t);
    const y = mix(from[1], to[1], t) + rules.sightHeight;
    if (query.buildingAt(x, z, 0, y)) return { distance, visible: false };
  }
  return { distance, visible: true };
}
