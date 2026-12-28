// @ts-check
import { distantDetail } from '../data/map-assets.js';

/** @typedef {{low: number[], high: number[]}} Bounds */
/** @typedef {[{bounds: Bounds, distantEntry?: Entry}, ...unknown[]]} Entry */

/** @param {number[]} plane @param {number[]} low @param {number[]} high */
function outsidePlane(plane, low, high) {
  const x = plane[0], y = plane[1], z = plane[2];
  return x * (x >= 0 ? high[0] : low[0]) + y * (y >= 0 ? high[1] : low[1]) +
    z * (z >= 0 ? high[2] : low[2]) + plane[3] < -.001;
}

/** @param {number[][]} planes @param {Bounds} bounds @param {number} count @returns {boolean} */
export function seesBounds(planes, { low, high }, count = planes.length) {
  for (let i = 0; i < count; i++) if (outsidePlane(planes[i], low, high)) return false;
  return true;
}

/** @param {Entry} entry @param {number[] | null} eye */
function selectLevel(entry, eye) {
  const { bounds, distantEntry } = entry[0];
  if (eye && distantEntry) {
    const dx = Math.max(0, bounds.low[0] - eye[0], eye[0] - bounds.high[0]);
    const dz = Math.max(0, bounds.low[2] - eye[2], eye[2] - bounds.high[2]);
    if (dx * dx + dz * dz > distantDetail.distance ** 2) return distantEntry;
  }
  return entry;
}

/** Linear query for one-off or mutable lists.
 * @param {Entry[]} entries @param {number[][]} planes @param {number[] | null} eye
 * @param {Entry[]} result @param {(bounds:Bounds)=>boolean} [hidden] @returns {Entry[]}
 */
export function visibleStatic(entries, planes, eye = null, result = [], hidden) {
  let used = 0;
  for (let i = 0; i < entries.length; i++) {
    const entry = entries[i];
    if (seesBounds(planes, entry[0].bounds) && !hidden?.(entry[0].bounds)) result[used++] = selectLevel(entry, eye);
  }
  result.length = used;
  return result;
}
