// @ts-check

/** Wall-clock seconds for stepping and pause detection. HUD deadlines use rAF milliseconds. */
export const frameTiming = Object.freeze({
  maxFreeStep: .16,
  pauseAfter: 1,
  hudMs: 30,
  mapMs: 30,
  minimapMs: 48,
  slowMs: 100,
  severeMs: 250,
});

// The presentation deadline never replaces the physics or input clock.
export const touchTiming = Object.freeze({
  high: 60, low: 30, slackMs: 1.25, windowMs: 650,
  pressureMs: 22, fallbackMs: 25, recoverMs: 18.5,
  stableMs: 6000, probeMs: 12000, retryMs: 30000, reportMs: 5000,
});

/** @param {unknown} value @returns {'auto'|'30'|'60'|'unlimited'} */
export function frameLimit(value) {
  return value === '30' || value === '60' || value === 'unlimited' ? value : 'auto';
}
