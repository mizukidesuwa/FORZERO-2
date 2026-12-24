// @ts-check
import { checkpointRecordKey, courseMedalThresholds } from './records.js';
import { validSoloBuild } from '../data/solo-budget.js';
import { commitGroupedPersonalResult, earnedMedal, validResultTiming } from './personal-results.js';

/** @typedef {import('./personal-results.js').ScoredRun} ScoredRun */
/** @typedef {import('./score-group.js').CompetitionConditions & {
 *  attemptId:string, routeRef:import('./route-code.js').RouteRef|null, parts:Record<string,string>, gameVersion?:string
 * }} LaunchEvidence */

/** Only frozen launch evidence determines the record group. Validate before attaching a medal.
 * @param {{event:import('./time-trial.js').TimeTrial['event'], launch:LaunchEvidence,
 * run:Pick<ScoredRun,'time'|'splits'|'vehicle'|'samples'|'environment'> & Partial<Pick<ScoredRun,'score'|'medals'>>, limit:number, bestRun:ScoredRun|null,
 * storage:import('../core/gameplay-profiles.js').GameplayProfile['storage']}} input
 */
export function settlePersonalRecord({ event, launch, run, limit, bestRun, storage }) {
  const { time } = run;
  if (!launch.routeRef || time > limit || !validResultTiming(time, run.splits, event.gates.length)) return null;
  const { attemptId, mapId, mapRevision, routeKey, routeRef, layout, environmentKey, vehicle, parts, rulesRevision, gameVersion } = launch;
  const { budgetClass = 'open' } = launch;
  if (!validSoloBuild(vehicle, parts, budgetClass)) return null;
  const medalEnvironmentKey = environmentKey;
  const standardCourse = !event.variant || (event.variant.direction !== 'reverse' && (event.variant.laps ?? 1) === 1);
  run.score = Object.freeze({
    schemaVersion: 1, personalEligible: true, attemptId, mapId, mapRevision, routeKey, routeRef, layout, environmentKey, vehicle, parts, rulesRevision,
    ...(event.networkEdges ? {raceMetres:event.length} : {}),
    budgetClass, medalEnvironmentKey, ...(typeof gameVersion === 'string' ? { gameVersion } : {}),
  });
  const medal = standardCourse ? earnedMedal(attemptId, time, courseMedalThresholds(event, vehicle)) : null;
  run.medals = medal ? [medal] : [];
  const key = checkpointRecordKey(event, vehicle, environmentKey, rulesRevision, budgetClass);
  const outcome = commitGroupedPersonalResult({
    storage,
    key,
    incomingRun: /** @type {ScoredRun} */ (run),
    inMemoryBest: bestRun,
    currentEvent: event,
  });
  return { key, outcome };
}
