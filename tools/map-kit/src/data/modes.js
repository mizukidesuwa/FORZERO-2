// @ts-check
import sharedRules from './shared-rules.cjs';
import districtScenesCatalog from './district-scenes.cjs';

export const launchModes = Object.freeze(/** @type {const} */ (['solo', 'team', 'chase']));

/** @param {unknown} value @returns {typeof launchModes[number]} */
export const knownLaunchMode = value => value === 'duel' ? 'team' : launchModes.find(mode => mode === value) ?? 'solo';

export const chaseRules = Object.freeze({
  storageKey: 'forzero-chase-v1',
  rulesRevision: 'v3',
  loopLaps: 2,
  rejoinPenaltyMs: 2000,
  pingFadeMs: 4200,
  sightHeight: 1.1,
  sightStep: .7,
  catchHeight: 1.6,
  immediateCatchDistance: .85,
  lockDurationMs: 650,
  difficulties: Object.freeze({
    standard: Object.freeze({
      countdownSec: 3,
      leadRatio: .09,
      leadMinSec: 1.5,
      leadMaxSec: 5,
      revealDistance: 28,
      catchDistance: 3.5,
    }),
    strong: Object.freeze({
      countdownSec: 3,
      leadRatio: .11,
      leadMinSec: 2,
      leadMaxSec: 7,
      revealDistance: 23,
      catchDistance: 3,
    }),
  }),
});

export const onlineChaseRules = sharedRules.ONLINE_CHASE_RULES;
export const districtChaseRules = sharedRules.DISTRICT_CHASE_RULES;
export const districtRules = sharedRules.districtRules;
export const {
  UCL_DISTRICT_SCENE, SZU_DISTRICT_SCENE, SHUNDE2_DISTRICT_SCENE,
  districtScene, districtScenes, districtSceneForMap, districtSceneReference, districtChaseZoneAt, registerDistrictScene,
} = districtScenesCatalog;
export const isChaseFormat = sharedRules.isChaseFormat;
