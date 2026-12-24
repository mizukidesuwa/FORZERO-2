// @ts-check
import sharedRules from './shared-rules.cjs';
import { mapDefinition } from './maps.js';

export const routeRules = sharedRules.ROUTE_RULES;
export const workshopDurationMs = sharedRules.workshopDurationMs;

// All distances are metres along the race line. Turn bands are in degrees.
export const workshopGates = Object.freeze({
  pitch: 126, spacing: 45, endGap: 40, longest: 250,
  sample: 2, straight: 5, corner: 12, merge: 12, clearance: 5, minDeflection: 2,
  exitBands: [
    {below:30,min:8,max:12,target:11}, {below:65,min:12,max:18,target:16.5},
    {below:135,min:15,max:25,target:20}, {below:Infinity,min:20,max:30,target:25},
  ],
  pitchTolerance: .35, exitReward: 4, turnWeight: 1/21, offsetCost: .22,
  bendWeight: .08, apexWeight: .5, bendCost: 6, detourCost: 5, longGapCost: 2,
  blockSaving: 42, blockRatio: .65, loopSearch: 55, endSearch: 18,
});
/** @type {readonly import('./maps.cjs').RouteSource[]} */
export const routeSources = Object.freeze(['fixed', 'seed', 'network']);
export const routeDirections = Object.freeze(['forward', 'reverse']);

/** @param {unknown} value */
export function routeCampus(value) {
  const campus = String(value ?? '').trim().toLowerCase();
  return mapDefinition(campus) ? campus : null;
}

/** @param {string} campus @param {string | null} [mapRevision] */
export function routeNetworkRevision(campus, mapRevision) {
  return mapDefinition(campus, mapRevision)?.workshop?.revision ?? null;
}
