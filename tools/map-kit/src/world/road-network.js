// @ts-check
import { mix, normalize, scale, subtract } from '../core/math.js';
import { along, section } from './geometry.js';

/**
 * @typedef {ReturnType<typeof import('./geometry.js').travelTable>} RoadPath
 * @typedef {readonly [RoadPath, string, ...string[]]} NetworkRoad
 * @typedef {{id: string, from: string, to: string, path: RoadPath, name: string, start: number, end: number,
 *   span: number, entry: number[], exit: number[], workshopOnly: boolean}} NetworkEdge
 * @param {Record<string, readonly number[]>} points
 * @param {readonly NetworkRoad[]} roadSpecs
 * @param {Record<string, string>} endpoints
 * @param {number} minimum
 * @param {number} maximum
 * @param {readonly NetworkRoad[]} [workshopRoads]
 * @param {number} [minSpan] Minimum span in metres, including short links between paired carriageways.
 */
export function seedRoadNetwork(points, roadSpecs, endpoints, minimum, maximum, workshopRoads = [], minSpan = 8) {
  /** @type {Map<string, NetworkEdge[]>} */
  const edges = new Map(Object.keys(points).map(id => [id, []]));
  /** @type {Map<string, NetworkEdge>} */
  const byId = new Map();
  let edgeIndex = 0;
  for (const [index, [path, name, ...stops]] of [...roadSpecs, ...workshopRoads].entries()) {
    const workshopOnly = index >= roadSpecs.length;
    for (let i = 1; i < stops.length; i++) {
      const from = stops[i - 1], to = stops[i];
      const departures = edges.get(from), arrivals = edges.get(to);
      if (!departures || !arrivals) throw new Error('Missing network junction: ' + from + ' → ' + to);
      const { start, end } = section(path, points[from], points[to]);
      const span = Math.abs(end - start);
      if (span < minSpan) continue;
      const nearA = normalize(subtract(along(path, mix(start, end, .08)), along(path, start)));
      const nearB = normalize(subtract(along(path, end), along(path, mix(start, end, .92))));
      const forwardId = `e${edgeIndex}`, reverseId = `e${edgeIndex}r`;
      const forward = { id: forwardId, from, path, start, end, to, name, span, entry: nearA, exit: nearB, workshopOnly };
      const reverse = { id: reverseId, from: to, path, start: end, end: start, to: from, name, span, entry: scale(nearB, -1), exit: scale(nearA, -1), workshopOnly };
      departures.push(forward); arrivals.push(reverse);
      byId.set(forwardId, forward); byId.set(reverseId, reverse);
      edgeIndex++;
    }
  }
  const edgeById = (/** @type {string} */ id, direction = 1) => {
    if (typeof id !== 'string') return null;
    if (direction === 1) return byId.get(id) ?? null;
    if (id.endsWith('r')) return byId.get(id.slice(0, -1)) ?? null;
    return byId.get(`${id}r`) ?? null;
  };
  return { points, edges, endpoints, minimum, maximum, edgeById, edgeIds: Object.freeze([...byId.keys()]) };
}
