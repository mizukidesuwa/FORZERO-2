// @ts-check

import { ROAD_Y, clamp, dot, mix, randomSource } from '../core/math.js';
import { along } from '../world/geometry.js';
import { createWorldQuery } from '../world/query.js';

/**
 * @typedef {{ id: string, from: string, to: string, path: unknown, start: number, end: number, span: number, entry: number[], exit: number[] }} EvadeEdge
 * @typedef {{ points: Record<string, readonly number[]>, edges: Map<string, EvadeEdge[]>,
 *   navigationEdgeIds?: readonly string[], elevated?: (edge:EvadeEdge)=>boolean }} EvadeNetwork
 * @typedef {{ position: number[], heading: number, speed: number, travel: number, steering: number, progressRatio: number, escaped: boolean }} EvaderPose
 */

/** @param {string} edgeId */
function baseEdgeId(edgeId) {
  return edgeId.endsWith('r') ? edgeId.slice(0, -1) : edgeId;
}

/**
 * Create a dynamic road-network evader for solo Shadow Chase so the runner
 * actively picks intersections away from the hunter instead of replaying a fixed loop.
 * @param {{
 *   network: EvadeNetwork,
 *   campus: string,
 *   startPos: readonly number[],
 *   targetSpeed: number,
 *   maxMs: number,
 *   seed?: number,
 *   query?: ReturnType<typeof createWorldQuery>,
 * }} options
 */
export function createNetworkEvader({ network, campus, startPos, targetSpeed, maxMs, seed = 1, query = createWorldQuery(campus) }) {
  const rng = randomSource(seed || 1);
  const speed = Math.max(4.5, targetSpeed);
  const limitMs = Math.max(15_000, maxMs);

  let startNode = null;
  let bestD2 = Infinity;
  // Snap to the same connected roads as guidance. A nearer isolated
  // walkway can otherwise trap the runner in a few metres of backtracking.
  const navigable = network.navigationEdgeIds && new Set(network.navigationEdgeIds);
  for (const [id, pt] of Object.entries(network.points ?? {})) {
    const outgoing = network.edges?.get(id);
    if (!outgoing?.length || (navigable && !outgoing.some(edge => navigable.has(edge.id)))) continue;
    const d2 = (pt[0] - startPos[0]) ** 2 + (pt[1] - startPos[2]) ** 2;
    if (d2 < bestD2) {
      bestD2 = d2;
      startNode = id;
    }
  }
  if (!startNode) return null;

  /** @type {string[]} */
  const recent = [];
  let elapsedMs = 0;
  let totalTravel = 0;

  /**
   * @param {string} nodeId
   * @param {EvadeEdge | null} prevEdge
   * @param {readonly number[] | null | undefined} hunterPos
   * @returns {EvadeEdge | null}
   */
  function pickNextEdge(nodeId, prevEdge, hunterPos) {
    const outgoing = network.edges.get(nodeId) ?? [];
    if (!outgoing.length) return null;
    const candidates = prevEdge && outgoing.length > 1
      ? outgoing.filter(edge => !(edge.to === prevEdge.from && edge.from === prevEdge.to))
      : outgoing;
    const pool = candidates.length ? candidates : outgoing;
    const origin = network.points[nodeId];
    let hx = 0, hz = 0, hunterDist = Infinity;
    if (origin && hunterPos) {
      const dx = hunterPos[0] - origin[0], dz = hunterPos[2] - origin[1];
      hunterDist = Math.hypot(dx, dz);
      if (hunterDist > 1) { hx = dx / hunterDist; hz = dz / hunterDist; }
    }
    const closeWeight = hunterDist < 50 ? 2.1 : 1.3;
    const turnWeight = hunterDist < 50 ? 1.15 : .55;

    let chosen = pool[0];
    let bestScore = -Infinity;
    for (const edge of pool) {
      const nextPt = network.points[edge.to];
      let awayScore = 0;
      if (origin && nextPt && hunterDist > 1) {
        const ex = nextPt[0] - origin[0], ez = nextPt[1] - origin[1];
        const elen = Math.hypot(ex, ez) || 1;
        awayScore = -((ex / elen) * hx + (ez / elen) * hz);
      }
      const turnBreak = prevEdge ? 1 - Math.max(-1, dot(prevEdge.exit, edge.entry)) : 0;
      const repeatPenalty = recent.includes(baseEdgeId(edge.id)) ? 1.6 : 0;
      const score = awayScore * closeWeight + turnBreak * turnWeight - repeatPenalty + (rng() - .5) * .22;
      if (score > bestScore) {
        bestScore = score;
        chosen = edge;
      }
    }
    return chosen;
  }

  let currentEdge = pickNextEdge(startNode, null, startPos);
  if (!currentEdge) return null;
  recent.push(baseEdgeId(currentEdge.id));
  let edgeDist = 0;

  /** @param {EvadeEdge} edge @param {number} dist @returns {EvaderPose} */
  function samplePose(edge, dist) {
    const span = Math.max(1, edge.span);
    const u = clamp(dist / span, 0, 1);
    const p = along(edge.path, mix(edge.start, edge.end, u));
    const pPrev = along(edge.path, mix(edge.start, edge.end, Math.max(0, u - .02)));
    const pNext = along(edge.path, mix(edge.start, edge.end, Math.min(1, u + .02)));
    const heading = Math.atan2(pNext[2] - pPrev[2], pNext[0] - pPrev[0]);
    const pAhead = along(edge.path, mix(edge.start, edge.end, Math.min(1, u + .06)));
    const hAhead = Math.atan2(pAhead[2] - p[2], pAhead[0] - p[0]);
    const delta = Math.atan2(Math.sin(hAhead - heading), Math.cos(hAhead - heading));
    const y = query.courseGround({flyover:network.elevated?.(edge)},[p[0],ROAD_Y,p[2]])[1];
    return {
      position: [p[0], y, p[2]],
      heading,
      speed,
      travel: totalTravel,
      steering: clamp(delta * 2.2, -.85, .85),
      progressRatio: clamp(elapsedMs / limitMs, 0, 1),
      escaped: elapsedMs >= limitMs,
    };
  }

  /**
   * @param {number} stepMs
   * @param {readonly number[] | null | undefined} hunterPos
   * @param {boolean} [countElapsed]
   * @returns {EvaderPose | null}
   */
  function advance(stepMs, hunterPos, countElapsed = true) {
    if (!currentEdge) return null;
    const dtSec = Math.max(0, stepMs) / 1000;
    if (countElapsed) elapsedMs += Math.max(0, stepMs);
    let remaining = speed * dtSec;
    totalTravel += remaining;
    while (remaining > 0 && currentEdge) {
      const leftOnEdge = currentEdge.span - edgeDist;
      if (remaining < leftOnEdge) {
        edgeDist += remaining;
        remaining = 0;
      } else {
        remaining -= leftOnEdge;
        const next = pickNextEdge(currentEdge.to, currentEdge, hunterPos);
        if (!next) {
          edgeDist = currentEdge.span;
          remaining = 0;
        } else {
          currentEdge = next;
          edgeDist = 0;
          recent.push(baseEdgeId(next.id));
          if (recent.length > 3) recent.shift();
        }
      }
    }
    return samplePose(currentEdge, edgeDist);
  }

  return {
    advance,
    currentPose: () => (currentEdge ? samplePose(currentEdge, edgeDist) : null),
  };
}
