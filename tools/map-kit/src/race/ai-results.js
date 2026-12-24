// @ts-check
import { scheduleSave } from '../core/ride-services.js';
import { bindGameplayProfile } from '../core/gameplay-profiles.js';
import { recordKey } from './records.js';
import { aiRank, knownAiDifficulty } from './rivals.js';

/** @typedef {import('./time-trial.js').TimeTrial} TimeTrial */
/** @typedef {import('../core/browser-storage.js').PlayerStorage} PlayerStorage */

/** @param {TimeTrial['event']} event @param {string} vehicle @param {unknown} difficulty @param {'team' | 'duel'} mode */
const keyFor = (event, vehicle, difficulty, mode) =>
  `szu-litchi-ai-wins:${recordKey(event, vehicle)}:${mode}:${knownAiDifficulty(difficulty)}`;

/** @param {PlayerStorage | null} storage @param {string} key */
function readWins(storage, key) {
  try {
    const wins = Number(storage?.getItem(key));
    return Number.isSafeInteger(wins) && wins > 0 ? wins : 0;
  } catch {
    return 0;
  }
}

/** @param {TimeTrial['event']} event @param {string} vehicle @param {unknown} difficulty @param {PlayerStorage | null} [storage] */
export function aiWins(event, vehicle, difficulty, storage = bindGameplayProfile().storage) {
  return readWins(storage, keyFor(event, vehicle, difficulty, 'team')) + readWins(storage, keyFor(event, vehicle, difficulty, 'duel'));
}

/** @param {TimeTrial} trial */
export function recordAiWin(trial) {
  if (trial.unranked || trial.online || trial.opponent || trial.practice || aiRank(trial)?.rank !== 1) return null;
  const { event, rider: { vehicle }, aiDifficulty } = trial;
  const storage = trial.attemptProfile?.storage ?? bindGameplayProfile().storage;
  // Keep old counters readable on import. New wins only increment the team counter.
  const teamKey = keyFor(event, vehicle, aiDifficulty, 'team');
  const teamWins = readWins(storage, teamKey) + 1;
  try { storage?.setItem(teamKey, String(teamWins)); } catch {}
  scheduleSave();
  return teamWins + readWins(storage, keyFor(event, vehicle, aiDifficulty, 'duel'));
}
