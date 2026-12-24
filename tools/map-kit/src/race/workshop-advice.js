// @ts-check
import { workshopAdviceRules } from '../data/race.js';
import { gearChoices, tyreChoices, vehicleTuningChoices } from '../data/parts.js';
import { tuning190 } from '../ride/tuning-rules.js';

/** @typedef {{gravelMs?: number, climbMs?: number}} RidingSamples */

/**
 * @param {{vehicle: string, parts: Record<string, string>, time: number, feedback: RidingSamples, limit: number | null}} run
 * @returns {{reason: 'gravel' | 'climb', slot: string, part:string, name: string, share: number, total: number, cap: number | null, excess: number} | null}
 */
export function workshopAdvice({ vehicle, parts, time, feedback, limit }) {
  const choices = /** @type {Record<string, typeof workshopAdviceRules.parts.bike>} */ (workshopAdviceRules.parts)[vehicle];
  if (!choices || !(time > 0)) return null;
  const actual = tuning190.sanitize(vehicle, parts);
  const cap = limit;
  const shares = { gravel:(feedback.gravelMs ?? 0) / time, climb:(feedback.climbMs ?? 0) / time };
  /** @type {('gravel' | 'climb')[]} */
  const reasons = ['gravel', 'climb'];
  for (const reason of reasons.sort((a,b) => shares[b] - shares[a])) {
    const [slot, part] = choices[reason];
    if (shares[reason] < workshopAdviceRules.minimumShare[reason] || actual[slot] === part) continue;
    const { total } = tuning190.summarize(vehicle, { ...actual, [slot]:part });
    const powered = /** @type {Record<string, {key: string, options: Record<string, {name: string} | undefined>}[]>} */ (vehicleTuningChoices);
    const options = /** @type {Record<string, {name: string}> | undefined} */ (
      vehicle === 'bike' ? (slot === 'tyres' ? tyreChoices : gearChoices) : powered[vehicle]?.find(item => item.key === slot)?.options
    );
    if (!options?.[part]) continue;
    return { reason, slot, part, name:options[part].name, share:Math.min(100, Math.round(shares[reason] * 100)),
      total, cap, excess:cap === null ? 0 : Math.max(0,total-cap) };
  }
  return null;
}
