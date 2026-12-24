// @ts-check
import { getPreferences } from '../core/state.js';
import { equippedParts, roomBudgetState } from '../core/ride-services.js';
import { budgetClassFor } from '../data/solo-budget.js';
import tuning190 from './tuning-rules.js';

/** @typedef {Pick<import('../race/time-trial.js').TimeTrial, 'bike'|'rider'|'entryVehicle'>} BudgetTrial */
/** @typedef {ReturnType<typeof tuning190.summarize> & {limit:number|null, over:number}} Budget */

export function selectedBudgetClass() {
  return budgetClassFor(getPreferences()?.soloBudget);
}

/** Keep the previewed part and return as few other slots as possible to stock.
 * For equal numbers of changes, give up the smallest total price.
 * @param {string} vehicle @param {Record<string,string>} parts
 * @param {string} keep @param {number|null} limit
 * @returns {{parts:Record<string,string>, removed:string[], total:number} | null}
 */
export function budgetSwap(vehicle, parts, keep, limit) {
  if (limit === null) return null;
  const { items, total, illegal } = tuning190.summarize(vehicle, parts);
  if (illegal || total <= limit) return null;
  const removable = items.filter(item => item.slot !== keep && item.price > 0);
  let result = null;
  for (let mask = 1; mask < 2 ** removable.length; mask++) {
    const removed = removable.filter((_, index) => mask & (1 << index));
    const price = total - removed.reduce((sum, item) => sum + item.price, 0);
    if (price > limit || result && (removed.length > result.removed.length ||
        removed.length === result.removed.length && price <= result.total)) continue;
    const revised = tuning190.sanitize(vehicle, parts);
    for (const { slot } of removed) revised[slot] = 'stock';
    result = { parts: revised, removed: removed.map(item => item.slot), total: price };
  }
  return result;
}

/** @param {BudgetTrial} trial @param {string} [vehicle] */
export function selectedParts(trial, vehicle = trial.rider.vehicle) {
  if (vehicle === 'bike') return trial.bike;
  if (trial.rider.vehicle === vehicle && trial.rider.tuning?.parts) return trial.rider.tuning.parts;
  return equippedParts(vehicle);
}

/** @param {Pick<BudgetTrial,'entryVehicle'|'bike'>} trial @param {string | number} [mode]
 * @param {Record<string,string>} [parts] @returns {Budget} */
export function soloBudget(trial, mode = getPreferences()?.soloBudget ?? 'open', parts) {
  const limit = tuning190.budgetLimit(mode), vehicle = trial.entryVehicle;
  const equipped = vehicle === 'bike' ? trial.bike : equippedParts(vehicle);
  const build = tuning190.summarize(vehicle, parts ?? equipped);
  return { ...build, limit, over: limit === null ? 0 : Math.max(0, build.total - limit) };
}

/** @param {BudgetTrial} trial @returns {Budget} */
export function workshopBudget(trial) {
  const room = roomBudgetState();
  if (!room) return soloBudget(trial);
  const vehicle = trial.rider.vehicle;
  const build = tuning190.summarize(vehicle, selectedParts(trial, vehicle));
  const limit = tuning190.currentRoomBudget(room);
  return { ...build, limit, over: limit === null ? 0 : Math.max(0, build.total - limit) };
}
