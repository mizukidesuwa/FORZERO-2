// @ts-check
import { bindGameplayProfile, getGameplayProfileId } from '../core/gameplay-profiles.js';
import { sessionSeed } from '../data/traffic-session.js';
import { liveTide } from '../world/traffic.js';
import { RIDE_RULES_REVISION } from '../data/ride-controls.js';
import { selectedBudgetClass, soloBudget } from '../ride/budget.js';
import { budgetClassFor } from '../data/solo-budget.js';
import { makeCyclist } from '../ride/physics.js';
import { tuning190 } from '../ride/tuning-rules.js';
import { buildBike, buildVehicleTuning, vehicleChoices } from '../ride/vehicles.js';
import { routeRefForCourse } from '../world/route-resolver.js';
import { courseLayoutFingerprint } from './route-layout.js';
import { raceEnvironmentKey } from './environment-key.js';

/** @typedef {import('./time-trial.js').TimeTrial} Trial */
/** @typedef {ReturnType<Trial['captureStartEnvironment']>} Environment */
/** @typedef {{vehicle:string, bike:Trial['bike'], tuning:ReturnType<typeof buildVehicleTuning> | null, illegal:boolean, over:number}} RoomBuild */
/** @typedef {{options?:Parameters<Trial['captureStartEnvironment']>[0], practice?:{fromGate:number,toGate:number},
 * mode?:string, snapshot?:import('./gameplay-session.js').GameplayFields, profileId?:string, storyBudget?:number,
 * launch?:{vehicle:string, parts:Record<string,string>, environment:Environment}}} LaunchRequest */

/** @param {Environment} environment */
function freezeLaunchEnvironment(environment) {
  const wind = environment.wind;
  return Object.freeze({ ...environment, wind: wind ? Object.freeze({ ...wind, vector: Object.freeze([...wind.vector]) }) : null });
}

/** Validate before replacing an active attempt. No timers, storage writes or UI callbacks.
 * @param {Trial} race
 * @param {LaunchRequest} request
 * @param {()=>RoomBuild | null} [roomBuild]
 */
export function prepareRideLaunch(race, {
  options, practice, mode = 'time-trial', snapshot = {}, profileId = getGameplayProfileId(),
  launch, storyBudget,
} = {}, roomBuild) {
  race.startFailure = null;
  const event = race.event;
  if (race.worldQuery.available === false) return { reason: /** @type {const} */ ('map-revision-unavailable') };
  const challenge = mode === 'challenge' ? launch : undefined;
  if (mode === 'challenge' && (!challenge?.environment || !challenge.parts || !Object.hasOwn(vehicleChoices, challenge.vehicle) || practice || race.online)) return { reason: /** @type {const} */ ('invalid-challenge') };
  const startEnvironment = race.captureStartEnvironment(options);
  // The challenge shares track conditions. Handling remains the rider's choice.
  let environment = challenge ? freezeLaunchEnvironment({ ...challenge.environment, rideMode: startEnvironment.rideMode }) : startEnvironment;
  let environmentKey = raceEnvironmentKey(event, environment);
  const budgetClass = storyBudget === undefined ? selectedBudgetClass() : budgetClassFor(storyBudget);
  if (!race.hasCompatibleOpponents(environmentKey, budgetClass)) {
    race.startFailure = 'environment';
    return { reason: /** @type {const} */ ('environment-mismatch') };
  }
  const build = challenge || practice ? null : roomBuild?.() ?? null;
  const vehicle = challenge ? challenge.vehicle : build?.vehicle ?? race.entryVehicle;
  const challengeParts = challenge ? tuning190.sanitize(vehicle, challenge.parts) : null;
  if (challenge && challengeParts && (Object.keys(challengeParts).length !== Object.keys(challenge.parts).length ||
      Object.entries(challengeParts).some(([slot, part]) => challenge.parts[slot] !== part) ||
      tuning190.summarize(vehicle, challengeParts).illegal)) return { reason: /** @type {const} */ ('invalid-challenge') };
  const bike = challengeParts && vehicle === 'bike'
    ? buildBike(challengeParts.tyres, challengeParts.gears, challengeParts.brakes, challengeParts.frame, challengeParts.sprint)
    : { ...(build?.bike ?? race.bike) };
  const tuning = challengeParts && vehicle !== 'bike' ? buildVehicleTuning(vehicle, challengeParts) : build?.tuning;
  const rider = makeCyclist(event, bike, vehicle, tuning, race.worldQuery);
  const parts = tuning190.sanitize(vehicle, vehicle === 'bike' ? rider.bike : rider.tuning.parts);
  const budget = challenge ? null : build ?? soloBudget(race, budgetClass, parts);
  if (budget?.over) return { reason: /** @type {const} */ ('budget-exceeded') };
  if (storyBudget !== undefined && budget?.illegal) return { reason: /** @type {const} */ ('story-illegal-parts') };
  if (!challenge && race.randomTraffic && environment.trafficMode !== 'off') {
    const nonce = crypto.getRandomValues(new Uint32Array(1))[0];
    environment = Object.freeze({...environment,trafficSeed:sessionSeed(liveTide(),nonce)});
    environmentKey = raceEnvironmentKey(event,environment);
  }
  const route = routeRefForCourse(event);
  const layout = route?.route.layout ?? courseLayoutFingerprint(event);
  const profile = bindGameplayProfile(profileId);
  return {
    profileId, profile, event, rider, challenge: Boolean(challenge), environment, environmentKey, illegal: Boolean(budget?.illegal),
    snapshot: {
      ...snapshot, mapId: event.campus, mapRevision: route?.route.mapRevision ?? null, routeKey: route?.key ?? null,
      layout, environmentKey, vehicle, parts, rulesRevision: RIDE_RULES_REVISION, routeRef: route?.route ?? null,
      ...(!challenge && { budgetClass }),
      ...(storyBudget !== undefined && { storyBudget }),
    },
  };
}
