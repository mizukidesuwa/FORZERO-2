// @ts-check
import { ROAD_Y } from '../core/math.js';
import { chaseContact } from './chase-contact.js';

/** @typedef {import('../data/district-scenes.cjs').DistrictScene} DistrictScene */
/** @typedef {typeof import('../data/district-rules.cjs').DISTRICT_CHASE_RULES} DistrictChaseRules */
/** @typedef {{buildingAt: (x: number, z: number, margin: number, y: number) => unknown, rideElevation: (x: number, z: number) => number}} DistrictWorldQuery */
/** @typedef {{scene: Readonly<DistrictScene>, rules: DistrictChaseRules, query: DistrictWorldQuery}} DistrictChaseContext */
/** @typedef {{triggered: boolean, clueId: string | null, zones: DistrictScene['zones']}} DistrictChaseView */
/** @typedef {import('./online-chase.js').OnlineChaseActiveSnapshot} ChaseSnapshot */
/** @typedef {import('./online-chase.js').OnlineChaseRemoteRider} RemoteRider */
/** @typedef {import('./online-chase.js').OnlineChasePeerEvaluation} PeerEvaluation */

/**
 * @param {DistrictChaseContext} context
 */
export function districtChaseSpawn({ scene, query }) {
  const { x, z, heading } = scene.start;
  return { position: [x, ROAD_Y + query.rideElevation(x, z), z], heading };
}

/**
 * @param {DistrictChaseContext} context
 * @param {readonly number[]} from
 * @param {readonly number[]} to
 * @returns {{distance: number, visible: boolean}}
 */
export function districtChaseContact({rules,query},from,to) {
  return chaseContact(from, to, rules, query);
}

/**
 * @param {DistrictChaseContext} context
 * @param {ChaseSnapshot} snap
 * @param {{id:string,ms:number} | null | undefined} trigger
 * @param {readonly number[] | null | undefined} selfPos
 * @param {readonly RemoteRider[] | null | undefined} remoteRiders
 * @returns {PeerEvaluation}
 */
export function evaluateDistrictChase(context,snap,trigger,selfPos,remoteRiders) {
  const {scene,rules} = context;
  const playing = snap.phase==='race' && !snap.hunterLocked && !snap.isCaught && snap.remainingMs>0;
  const remote = playing ? remoteRiders?.find(r=>!snap.retiredIds.has(r.id)) : null;
  const contact = selfPos && remote ? districtChaseContact(context,selfPos,remote.position) : null;
  const clueId = trigger && snap.role==='hunter' && snap.elapsedMs-trigger.ms<rules.clueMs ? trigger.id : null;
  return {
    snap,
    district:{triggered:Boolean(trigger),clueId,zones:scene.zones},
    visibleRiders:remote && contact?.visible?[remote]:[],
    radarPings:[],
    proximity:contact?.visible?'locked':'far',
    nearestDistance:contact?.distance??Infinity,
    catchCandidate:snap.role==='hunter' && remote && contact?.visible && contact.distance<=rules.catchDistance
      ? {id:remote.id,name:remote.name,distance:contact.distance} : null,
  };
}
