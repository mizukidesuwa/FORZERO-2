// @ts-check
import tuning from './tuning-190.cjs';

/** The chosen cap is the competition class, even when the fitted parts cost less.
 * @typedef {'400' | '700' | 'open'} BudgetClass
 */
export const soloBudgetClasses = Object.freeze(/** @type {const} */ (['400', '700', 'open']));

/** @param {unknown} value @returns {value is BudgetClass} */
export function isBudgetClass(value) {
  return soloBudgetClasses.some(entry => entry === value);
}

/** @param {unknown} selection @returns {BudgetClass} */
export function budgetClassFor(selection) {
  const normalized = tuning.normalizeBudget(selection);
  return isBudgetClass(normalized) ? normalized : 'open';
}

/** Reject incomplete or unknown slots before the workshop's stock fallback can hide them.
 * @param {string} vehicle @param {unknown} parts @returns {parts is Record<string,string>}
 */
export function hasExactParts(vehicle, parts) {
  if (!Object.hasOwn(tuning.prices, vehicle) || !parts || typeof parts !== 'object' || Array.isArray(parts)) return false;
  const equipped = /** @type {Record<string, unknown>} */ (parts);
  const clean = tuning.sanitize(vehicle, equipped);
  return Object.keys(clean).length === Object.keys(equipped).length &&
    Object.entries(clean).every(([slot, part]) => Object.hasOwn(equipped, slot) && equipped[slot] === part);
}

/** @param {string} vehicle @param {unknown} parts @param {unknown} budgetClass */
export function validSoloBuild(vehicle, parts, budgetClass) {
  return isBudgetClass(budgetClass) && hasExactParts(vehicle, parts) && !tuning.violation(vehicle, parts, budgetClass);
}
