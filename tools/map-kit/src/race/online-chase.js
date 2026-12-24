// @ts-check
import { clamp } from '../core/math.js';
import { startingMapId } from '../data/maps.js';
import { districtChaseRules, isChaseFormat, onlineChaseRules } from '../data/modes.js';
import { createWorldQuery } from '../world/query.js';
import { chaseContact } from './chase-contact.js';
import { evaluateDistrictChase } from './district-chase.js';

/**
 * @typedef {'hunter' | 'runner'} OnlineChaseRole
 * @typedef {'far' | 'near' | 'locked'} OnlineChaseProximity
 * @typedef {{ id: string, name: string, position: number[], heading: number, speed?: number, poseAt?: number }} OnlineChaseRemoteRider
 * @typedef {{ id: string, name: string, position: number[], heading: number, speed: number, atMs: number, landmark: string | null }} OnlineChaseCachedPing
 * @typedef {OnlineChaseCachedPing & { ageMs: number, fadeMs: number, role: OnlineChaseRole }} OnlineChaseRadarPing
 * @typedef {{ lastAt?: number, byId?: Map<string, OnlineChaseCachedPing> }} OnlineChasePingCache
 * @typedef {{ landmarkAt?: ((campus: string, x: number, z: number) => string | null) | null, pingCache?: OnlineChasePingCache | null,
 *   query?: import('./chase-contact.js').SightQuery, district?: import('./district-chase.js').DistrictChaseContext | null }} OnlineChaseEvalOptions
 * @typedef {{
 *   active: false,
 *   phase: string,
 *   hunterId: string | null,
 *   role: OnlineChaseRole,
 * }} OnlineChaseInactiveSnapshot
 * @typedef {{
 *   active: true,
 *   phase: 'count' | 'race',
 *   role: OnlineChaseRole,
 *   hunterId: string,
 *   caughtMap: Record<string, number>,
 *   isCaught: boolean,
 *   selfCaughtAt: number | null,
 *   totalRunners: number,
 *   caughtCount: number,
 *   remainingRunners: number,
 *   retiredIds: ReadonlySet<string>,
 *   countdownMs: number,
 *   elapsedMs: number,
 *   remainingMs: number,
 *   headStartRemainingMs: number,
 *   hunterLocked: boolean,
 *   cloakActiveMs: number,
 *   cloakCooldownMs: number,
 *   settledReason: string | null,
 * }} OnlineChaseActiveSnapshot
 * @typedef {OnlineChaseInactiveSnapshot | OnlineChaseActiveSnapshot} OnlineChaseSnapshot
 * @typedef {OnlineChaseRemoteRider & { chaseRole?: OnlineChaseRole, chaseDistance?: number, tagLabel?: string }} OnlineChaseVisibleRider
 * @typedef {{
 *   snap: OnlineChaseSnapshot | null,
 *   visibleRiders: OnlineChaseVisibleRider[],
 *   radarPings: OnlineChaseRadarPing[],
 *   proximity: OnlineChaseProximity,
 *   nearestDistance: number,
 *   catchCandidate: { id: string, name: string, distance: number } | null,
 *   lockMs?: number,
 *   district?: import('./district-chase.js').DistrictChaseView,
 * }} OnlineChasePeerEvaluation
 * @typedef {{id: string, at: number, heldMs: number}} ChaseLock
 */

/** @param {ChaseLock | null} previous @param {OnlineChasePeerEvaluation['catchCandidate']} candidate @param {number} now */
export function advanceOnlineChaseLock(previous, candidate, now) {
  if (!candidate) return null;
  const delta = previous?.id === candidate.id ? now - previous.at : Infinity;
  const continuous = previous && delta >= 0 && delta <= onlineChaseRules.lockSampleGapMs;
  const heldMs = continuous ? previous.heldMs + delta : 0;
  return {
    id: candidate.id, at: now, heldMs,
    ready: candidate.distance <= onlineChaseRules.immediateCatchDistance || heldMs >= onlineChaseRules.lockDurationMs,
  };
}

/**
 * Return true when the active online session is configured for 1vN Chase format.
 * @param {any} session
 * @returns {boolean}
 */
export function isOnlineChaseRoom(session) {
  return isChaseFormat(session?.state?.format);
}

/**
 * Determine the current or upcoming hunter player id from room rotation state.
 * @param {any} state
 * @returns {string | null}
 */
export function onlineChaseNextHunterId(state) {
  if (!isChaseFormat(state?.format)) return null;
  if (state.phase === 'race' && state.round?.chase?.hunterId) return state.round.chase.hunterId;
  if (Object.hasOwn(state, 'nextHunterId')) return state.nextHunterId;
  const list = state.roster?.length ? state.roster : state.players;
  if (!list?.length) return null;
  const idx = (state.history?.length ?? 0) % list.length;
  return list[idx].id;
}

/**
 * Build a read-only Online Chase round snapshot at the given monotonic timestamp.
 * @param {any} session
 * @param {number} [now]
 * @returns {OnlineChaseSnapshot | null}
 */
export function onlineChaseSnapshot(session, now = performance.now()) {
  if (!isOnlineChaseRoom(session)) return null;
  const state = session.state;
  const round = state.round;
  const chase = round?.chase;
  if (state.phase !== 'race' || !round || !chase) {
    return {
      active: false,
      phase: state.phase,
      hunterId: onlineChaseNextHunterId(state),
      role: onlineChaseNextHunterId(state) === session.id ? 'hunter' : 'runner',
    };
  }
  const serverNow = now + (session.serverOffset ?? 0);
  const countdownMs = Math.max(0, round.goAt - serverNow);
  const elapsedMs = Math.max(0, serverNow - round.goAt);
  const rules = state.format===districtChaseRules.format ? districtChaseRules : onlineChaseRules;
  const headStartMs = chase.headStartMs ?? rules.headStartMs;
  const durationMs = chase.durationMs ?? rules.durationMs;
  const headStartRemainingMs = Math.max(0, headStartMs - elapsedMs);
  const remainingMs = Math.max(0, durationMs - elapsedMs);
  /** @type {OnlineChaseRole} */
  const role = chase.hunterId === session.id ? 'hunter' : 'runner';
  /** @type {Record<string, number>} */
  const caughtMap = chase.caught ?? {};
  const isCaught = role === 'runner' && caughtMap[session.id] !== undefined;
  /** @type {string[]} */
  const rosterIds = state.roster?.length ? state.roster.map((/** @type {any} */ p) => p.id) : state.players.map((/** @type {any} */ p) => p.id);
  const runners = rosterIds.filter(id => id !== chase.hunterId);
  /** @type {{ id: string, retired?: boolean, ms: number | null }[]} */
  const results = round.results ?? [];
  const retiredIds = new Set(results.filter(result => result.retired || result.ms === null).map(result => result.id));
  const remainingRunners = runners.filter(id => !retiredIds.has(id) && caughtMap[id] === undefined).length;
  const caughtCount = Object.keys(caughtMap).length;
  const selfCloak = role === 'runner' && state.format === 'chase' ? chase.cloaks?.[session.id] ?? null : null;
  const cloakActiveMs = selfCloak ? Math.max(0, selfCloak.until - serverNow) : 0;
  const cloakCooldownMs = selfCloak ? Math.max(0, selfCloak.readyAt - serverNow) : 0;
  return {
    active: true,
    phase: countdownMs > 0 ? 'count' : 'race',
    role,
    hunterId: chase.hunterId,
    caughtMap,
    isCaught,
    selfCaughtAt: isCaught ? caughtMap[session.id] : null,
    totalRunners: Math.max(1, runners.length),
    caughtCount,
    remainingRunners,
    retiredIds,
    countdownMs,
    elapsedMs,
    remainingMs,
    headStartRemainingMs,
    hunterLocked: countdownMs === 0 && role === 'hunter' && headStartRemainingMs > 0,
    cloakActiveMs,
    cloakCooldownMs,
    settledReason: chase.settledReason ?? null,
  };
}

/**
 * Compute asymmetric 3D visibility, proximity radar rings, and tag detection
 * for Online Chase without mutating game physics or DOM.
 * @param {any} session
 * @param {readonly number[] | null | undefined} selfPos
 * @param {readonly OnlineChaseRemoteRider[] | null | undefined} remoteRiders
 * @param {number} now
 * @param {OnlineChaseEvalOptions} [options]
 * @returns {OnlineChasePeerEvaluation}
 */
export function evaluateOnlineChasePeers(session, selfPos, remoteRiders, now, {
  landmarkAt = null,
  pingCache = null,
  district = null,
  query,
} = {}) {
  const snap = onlineChaseSnapshot(session, now);
  const peers = remoteRiders?.filter(remote => remote.poseAt === undefined || now - remote.poseAt <= onlineChaseRules.freshPoseMs);
  if (snap?.active && session.state.format===districtChaseRules.format) {
    return district ? evaluateDistrictChase(district,snap,session.state.round.chase.trigger,selfPos,peers)
      : {snap,visibleRiders:[],radarPings:[],proximity:'far',nearestDistance:Infinity,catchCandidate:null};
  }
  if (!snap?.active || !selfPos) {
    return {
      snap,
      visibleRiders: remoteRiders ? [...remoteRiders] : [],
      radarPings: [],
      proximity: 'far',
      nearestDistance: Infinity,
      catchCandidate: null,
    };
  }

  const campus = session.course?.campus ?? session.state.route?.campus ?? startingMapId();
  const serverNow = now + (session.serverOffset ?? 0);
  const cloaks = session.state.round?.chase?.cloaks ?? {};
  const catchSight = { ...onlineChaseRules, revealDistance: onlineChaseRules.catchDistance };
  const caughtMap = snap.caughtMap;
  /** @type {OnlineChaseVisibleRider[]} */
  const visibleRiders = [];
  /** @type {OnlineChaseRadarPing[]} */
  const radarPings = [];
  let nearestDistance = Infinity;
  /** @type {{ id: string, name: string, distance: number } | null} */
  let catchCandidate = null;
  const pingDue = Boolean(pingCache && (now - (pingCache.lastAt ?? -Infinity) >= onlineChaseRules.pingIntervalMs));
  if (pingDue && pingCache) {
    pingCache.lastAt = now;
    pingCache.byId = new Map();
  }

  for (const remote of peers ?? []) {
    if (snap.retiredIds.has(remote.id)) continue;
    const dx = remote.position[0] - selfPos[0];
    const dz = remote.position[2] - selfPos[2];
    const dist = Math.hypot(dx, dz);

    if (snap.role === 'hunter') {
      if (caughtMap[remote.id] !== undefined) continue;
      if (dist < nearestDistance) nearestDistance = dist;
      const inReveal = dist <= onlineChaseRules.revealDistance;
      if (inReveal) {
        visibleRiders.push({
          ...remote,
          chaseRole: 'runner',
          chaseDistance: dist,
          tagLabel: `${remote.name} ${Math.round(dist)}m`,
        });
      }
      if (!snap.hunterLocked && dist <= onlineChaseRules.catchDistance &&
          chaseContact(selfPos, remote.position, catchSight, query ??= createWorldQuery(campus, session.course?.mapRevision)).visible) {
        if (!catchCandidate || dist < catchCandidate.distance) {
          catchCandidate = { id: remote.id, name: remote.name, distance: dist };
        }
      }
      let ping = pingCache?.byId?.get(remote.id);
      const cloaked = (cloaks[remote.id]?.until ?? -Infinity) > serverNow;
      if (!ping && pingDue && pingCache?.byId && !cloaked) {
        ping = {
          id: remote.id,
          name: remote.name,
          position: remote.position.slice(),
          heading: remote.heading,
          speed: remote.speed ?? 0,
          atMs: now,
          landmark: landmarkAt ? landmarkAt(campus, remote.position[0], remote.position[2]) : null,
        };
        pingCache.byId.set(remote.id, ping);
      }
      if ((ping && !cloaked) || inReveal) {
        const src = inReveal ? {
          id: remote.id,
          name: remote.name,
          position: remote.position.slice(),
          heading: remote.heading,
          speed: remote.speed ?? 0,
          atMs: now,
          landmark: ping?.landmark ?? null,
        } : /** @type {OnlineChaseCachedPing} */ (ping);
        radarPings.push({
          ...src,
          ageMs: inReveal ? 0 : Math.max(0, now - src.atMs),
          fadeMs: onlineChaseRules.pingFadeMs,
          role: 'runner',
        });
      }
    } else {
      if (remote.id === snap.hunterId) {
        if (dist < nearestDistance) nearestDistance = dist;
        if (dist <= onlineChaseRules.terrorDistance || snap.isCaught) {
          visibleRiders.push({
            ...remote,
            chaseRole: 'hunter',
            chaseDistance: dist,
            tagLabel: `捉人者 ${Math.round(dist)}m`,
          });
        }
        let ping = pingCache?.byId?.get(remote.id);
        if (!ping && pingDue && pingCache?.byId) {
          ping = {
            id: remote.id,
            name: remote.name,
            position: remote.position.slice(),
            heading: remote.heading,
            speed: remote.speed ?? 0,
            atMs: now,
            landmark: landmarkAt ? landmarkAt(campus, remote.position[0], remote.position[2]) : null,
          };
          pingCache.byId.set(remote.id, ping);
        }
        const src = dist <= onlineChaseRules.terrorDistance ? {
          id: remote.id,
          name: remote.name,
          position: remote.position.slice(),
          heading: remote.heading,
          speed: remote.speed ?? 0,
          atMs: now,
          landmark: ping?.landmark ?? null,
        } : ping;
        if (src) {
          radarPings.push({
            ...src,
            ageMs: dist <= onlineChaseRules.terrorDistance ? 0 : Math.max(0, now - src.atMs),
            fadeMs: onlineChaseRules.pingFadeMs,
            role: 'hunter',
          });
        }
      } else if (caughtMap[remote.id] === undefined) {
        visibleRiders.push({ ...remote, chaseRole: 'runner', chaseDistance: dist });
      }
    }
  }

  const revealCutoff = snap.role === 'hunter' ? onlineChaseRules.revealDistance : 28;
  const terrorCutoff = onlineChaseRules.terrorDistance;
  /** @type {OnlineChaseProximity} */
  const proximity = nearestDistance <= revealCutoff ? 'locked' : nearestDistance <= terrorCutoff ? 'near' : 'far';

  return {
    snap,
    visibleRiders,
    radarPings,
    proximity,
    nearestDistance: clamp(nearestDistance, 0, 9999),
    catchCandidate,
  };
}
