// @ts-check
import { worldState } from './state.js';

/** @typedef {import('../race/time-trial.js').TimeTrial} Trial */
/** @typedef {import('../race/ride-launch.js').RoomBuild} RoomBuild */
/** @typedef {import('../ride/rider-contact.js').ContactPeer} ContactPeer */
/** @typedef {import('../ride/rider-contact.js').SendRiderContact} SendContact */
/** @typedef {Parameters<typeof import('../data/tuning-190.cjs').currentRoomBudget>[0]} BudgetState */
/** @typedef {Readonly<Record<string,readonly {id:string, gates:readonly {p:number[]}[]}[]>>} CourseIndex */
/** @typedef {Readonly<Record<string,{bounds?:import('../data/maps.cjs').MapBounds}>>} CampusIndex */
/** @typedef {{profileId:string, key:string}} RecordNotice */
/** @typedef {RecordNotice & {run:import('../race/personal-results.js').ScoredRun, error:unknown}} SaveFailure */
/** @typedef {RecordNotice & {compacted:boolean}} RecordCommit */

/** Only this adapter sees the live objects. Read values at call time across room, profile and map changes.
 * @type {{
 *   race:Trial|null, onlineRoom:{state?:BudgetState & {collision?:boolean, rideModeRule?:string}}|null,
 *   vehicleTunings:Record<string,Readonly<Record<string,string>>>|null,
 *   driverProfile:ReturnType<typeof import('../ride/vehicles.js').readDriverProfile>|null,
 *   coursesByCampus:CourseIndex|null, campuses:CampusIndex|null,
 *   hooks:{
 *     playSound:((sound:string)=>void)|null, scheduleSave:(()=>void)|null,
 *     onlineRoundBuild:(()=>RoomBuild|null)|null, refreshBicycleModels:(()=>void)|null,
 *     onlineRiderPoses:((at:number)=>ContactPeer[])|null, sendOnlineRiderContact:SendContact|null,
 *     onSaveWriteFailed?:(notice:SaveFailure)=>void, onRecordCommitted?:(notice:RecordCommit)=>void,
 *     makeSeedCourse:typeof import('../world/seed-courses.js').makeSeedCourse|null
 *   }
 * }} */
const live = worldState;

export const scheduleSave = () => live.hooks.scheduleSave?.();
/** @param {string} sound */
export const playRideSound = sound => live.hooks.playSound?.(sound);
/** @param {SaveFailure} notice */
export const reportSaveFailure = notice => live.hooks.onSaveWriteFailed?.(notice);
/** @param {RecordCommit} notice */
export const reportRecordCommit = notice => live.hooks.onRecordCommitted?.(notice);
/** @param {Trial} trial */
export function refreshLiveBicycle(trial) {
  if (live.race === trial) live.hooks.refreshBicycleModels?.();
}

export const hasOnlineRoom = () => Boolean(live.onlineRoom);
export const onlineRoundBuild = () => live.hooks.onlineRoundBuild?.() ?? null;
export const roomCollision = () => live.onlineRoom ? Boolean(live.onlineRoom.state?.collision) : null;
export const roomRideModeRule = () => live.onlineRoom?.state?.rideModeRule;
export const physicsSound = () => live.hooks.playSound;
export const contactSender = () => live.hooks.sendOnlineRiderContact ?? undefined;
/** @param {number} now @param {{phase?:string}|null} [trial] */
export function onlineRiderSample(now, trial = live.race) {
  if (!live.onlineRoom || !trial || trial !== live.race || (trial.phase !== 'race' && trial.phase !== 'free')) return null;
  return live.hooks.onlineRiderPoses?.(now) ?? [];
}

/** @param {string} vehicle */
export function equippedParts(vehicle) {
  const parts = live.vehicleTunings?.[vehicle];
  return parts ? { ...parts } : null;
}

/** @returns {BudgetState|null} */
export function roomBudgetState() {
  const state = live.onlineRoom?.state;
  if (!state) return null;
  const { budget, budgetRule, blind, phase, tuning, round } = state;
  return { budget, budgetRule:budgetRule && typeof budgetRule === 'object' ? {...budgetRule} : budgetRule,
    blind, phase, tuning:tuning && {budget:tuning.budget}, round:round && {budget:round.budget} };
}

export function driverAppearance() {
  const profile = live.driverProfile;
  return profile && { ...profile, look:{...profile.look} };
}

export const canRideFreely = () => !live.onlineRoom && (!live.race || live.race.phase === 'free');
export const liveEventSeed = () => live.race?.event?.seed ?? live.race?.event?.id;
export function courierRider() {
  const rider = live.race?.rider;
  if (!rider) return null;
  const { vehicle, bike, tuning, position, collisionCount } = rider;
  return { vehicle, bike:{roadSpeed:bike?.roadSpeed}, tuning:{roadSpeed:tuning?.roadSpeed}, position:[...position], collisionCount };
}
export function recordContext() {
  const race = live.race;
  if (!race?.event) return null;
  const { event, recordEnvironment, sessionRecords } = race;
  return {
    event:{ campus:event.campus, id:event.id, variant:event.variant && {...event.variant} }, recordEnvironment,
    sessionRecords: sessionRecords && {
      get: sessionRecords.get.bind(sessionRecords),
      [Symbol.iterator]: sessionRecords[Symbol.iterator].bind(sessionRecords),
    },
  };
}

export const courseIndex = () => live.coursesByCampus;
export const campusIndex = () => live.campuses;
/** @param {string} campus @param {string} seed */
export function replaySeedCourse(campus, seed) {
  const current = worldState.seedCourses?.[campus];
  return current?.seed === seed ? current : live.hooks.makeSeedCourse?.(seed, campus);
}
