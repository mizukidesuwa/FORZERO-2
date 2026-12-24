// @ts-check
import { mapDefinition } from '../data/maps.js';
import { selectedBudgetClass } from '../ride/budget.js';
import { courseVariantSuffix } from './course-rules.js';
import { knownRaceEnvironmentKey } from './environment-key.js';
import { personalConditions, personalGroupConditions, personalGroupStorageKey } from './personal-results.js';

/** @typedef {{campus:string, id:string, mapRevision?:string, seed?:string|null, revision?:number|string,
 *   variant?:Partial<import('./route-code.js').RouteVariant>}} RecordCourse */

/** @param {RecordCourse} event @param {string} [vehicle] @returns {string} */
export function recordKey(event, vehicle = 'bike') {
  const prefix = mapDefinition(event.campus, event.mapRevision)?.recordPrefix;
  const key = event.seed ? 'seed-race:' + event.seed :
    prefix ? prefix + event.id :
    event.campus === 'szu' ? (event.id === 'ring' ? 'szu-yuehai-courses-4:ring' :
      'szu-yuehai-long-courses-' + (event.revision ?? 5) + ':' + event.id) :
      event.campus + ':' + event.id;
  return key + (vehicle === 'bike' ? '' : ':' + vehicle) + courseVariantSuffix(event.variant);
}

export const environmentRecordMarker = ':environment:';

/** @param {RecordCourse} event @param {string} vehicle @param {string | null} [environment] @returns {string} */
export function legacyCheckpointRecordKey(event, vehicle, environment = null) {
  const courseKey = 'checkpoints:' + recordKey(event, vehicle);
  return environment === null ? courseKey : courseKey + environmentRecordMarker + encodeURIComponent(environment);
}

/** An omitted environment addresses the historical, unscoped archive.
 * @param {RecordCourse} event @param {string} vehicle @param {string|null} [environment]
 * @param {string} [rulesRevision] @returns {string}
 * @param {import('../data/solo-budget.js').BudgetClass} [budgetClass]
 */
export function checkpointRecordKey(event, vehicle, environment = null, rulesRevision, budgetClass = selectedBudgetClass()) {
  const base = legacyCheckpointRecordKey(event, vehicle);
  const group = environment && personalConditions(event, vehicle, environment, rulesRevision, budgetClass);
  return group ? personalGroupStorageKey(base, group) : legacyCheckpointRecordKey(event, vehicle, environment);
}

/** @param {string} key @returns {string | null} */
export function checkpointRecordEnvironment(key) {
  if (!key.startsWith('checkpoints:')) return null;
  const group = personalGroupConditions(key);
  if (group) return knownRaceEnvironmentKey(group.environmentKey);
  const marker = key.lastIndexOf(environmentRecordMarker);
  if (marker < 0) return null;
  const encoded = key.slice(marker + environmentRecordMarker.length);
  try {
    const environment = knownRaceEnvironmentKey(decodeURIComponent(encoded));
    return environment && encodeURIComponent(environment) === encoded ? environment : null;
  } catch { return null; }
}
