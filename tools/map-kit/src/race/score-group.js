// @ts-check
import { trafficGroup } from '../data/traffic-session.js';
import { isBudgetClass } from '../data/solo-budget.js';

/**
 * @typedef {Readonly<{
 *   mapId: string, mapRevision: string, routeKey: string, layout: string, vehicle: string,
 *   environmentKey: string, rulesRevision: string, budgetClass?: import('../data/solo-budget.js').BudgetClass
 * }>} CompetitionConditions
 */

/**
 * @param {'personal' | 'night' | 'budget-challenge'} purpose
 * @param {CompetitionConditions} conditions
 * @param {{ challengeId: string, budgetLimit: number }} [challenge]
 * @returns {string}
 */
export function scoreGroupKey(purpose, conditions, challenge) {
  const { mapId, mapRevision, routeKey, layout, vehicle, environmentKey, rulesRevision } = conditions;
  const shared = [purpose, mapId, routeKey, layout, vehicle, purpose==='budget-challenge'?environmentKey:trafficGroup(environmentKey), mapRevision, rulesRevision];
  // Existing eight-field keys remain the open class. File challenges have their own binding.
  if (purpose === 'personal' && conditions.budgetClass !== undefined && conditions.budgetClass !== 'open') {
    shared.push(conditions.budgetClass);
  }
  return 'race-group:1:' + JSON.stringify(challenge
    ? [...shared, challenge.challengeId, challenge.budgetLimit]
    : shared);
}

/** @param {'personal' | 'night'} purpose @param {string} value @returns {CompetitionConditions | null} */
export function readScoreGroupKey(purpose, value) {
  const prefix = 'race-group:1:';
  if (!value.startsWith(prefix)) return null;
  try {
    const fields = JSON.parse(value.slice(prefix.length));
    if (!Array.isArray(fields) || (fields.length !== 8 && !(purpose === 'personal' && fields.length === 9)) || fields[0] !== purpose ||
        fields.some(field => typeof field !== 'string' || !field.length)) return null;
    const [, mapId, routeKey, layout, vehicle, environmentKey, mapRevision, rulesRevision, budgetClass = 'open'] = fields;
    if (!isBudgetClass(budgetClass)) return null;
    const conditions = { mapId, routeKey, layout, vehicle, environmentKey, mapRevision, rulesRevision,
      ...(purpose === 'personal' && { budgetClass }) };
    return scoreGroupKey(purpose, conditions) === value ? conditions : null;
  } catch { return null; }
}

/** @param {string} value */
export function readPersonalGroupKey(value) {
  return readScoreGroupKey('personal', value);
}
