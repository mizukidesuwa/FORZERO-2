// @ts-check
export const CORNER_SPEED_LIMIT = 10.25;
export const MEDAL_LABELS = { author: '紫牌', gold: '金牌', silver: '银牌', bronze: '铜牌', '': '' };
export const MEDAL_RANKS = { author: 4, gold: 3, silver: 2, bronze: 1, '': 0 };

export const courseVariantRules = { laps: [1, 2, 3], loopTolerance: .6 };
export const rewindRules = Object.freeze({ seconds:5, samplesPerSecond:10, minimumSeconds:1 });

/** @typedef {'free'|'count'|'race'|'done'} TrialPhase */
/** @typedef {'reset'|'start'|'go'|'finish'} TrialEvent */
/** @type {Record<TrialPhase, Partial<Record<TrialEvent, TrialPhase>>>} */
const trialTransitions = {
  free: { start: 'count' }, count: { go: 'race', finish: 'done' }, race: { finish: 'done' }, done: {},
};

/** @param {TrialPhase|undefined} phase @param {TrialEvent} event @returns {TrialPhase|null} */
export function nextTrialPhase(phase, event) {
  if (event === 'reset') return 'free';
  const edges = phase && Object.hasOwn(trialTransitions, phase) && trialTransitions[phase];
  return edges && Object.hasOwn(edges, event) ? edges[event] ?? null : null;
}

export const rivalDrivers = [
  { name: '王牌', paint: 'red', lane: 0, target: 1, style: 'aggressive', apexBias: .85, defendGain: .75, skillAffinity: 1.0 },
  { name: '直道尾流', paint: 'shared', lane: 1.26, target: 1.03, style: 'drafter', apexBias: .58, defendGain: .42, skillAffinity: 1.08 },
  { name: '稳健学长', paint: 'bay', lane: -1.26, target: 1.06, style: 'steady', apexBias: .68, defendGain: .25, skillAffinity: .92 },
];
export const rivalStartProtection = 3;


export const benchmarkRules = {
  step: .034, startOffset: 5.2, tunedBikeSpeedScale: .975, stockBikeSpeed: 11.55,
  // Keep the medal ghost's gravel pace in m/s independent of workshop upgrades.
  stockBikeGravelSpeed: 8.778,
  poweredSpeedScale: .96, bikeAcceleration: 4.86, poweredAcceleration: 4.34, braking: 6.85,
};

export const recordRules = {
  minTime: 4000, maxBytes: 2200000, medalOrder: ['gold', 'silver', 'bronze'],
  checkpointHeightTolerance: .95,
  poweredMedalScales: [.985, 1.12, 1.30], authorScale: .90,
};

export const feedbackRules = {
  draftingBenefit: .14,
  looseSurfaceLoss: .08,
  headwindLoss: 22,
  collisionLossMs: 420,
};

export const workshopAdviceRules = {
  grade: .04,
  minimumDistance: .001,
  minimumShare: { gravel:.20, climb:.18 },
  parts: {
    bike: { gravel:['tyres','traction'], climb:['gears','short'] },
    trail: { gravel:['tyres','mud'], climb:['gears','climb'] },
    ebike: { gravel:['tyres','grip'], climb:['motor','torque'] },
    chair: { gravel:['wheels','outdoor'], climb:['motor','climb'] },
  },
};

export const draftingRules = {
  minSpeed: 4.5, minLeaderSpeed: 3, maxHeight: 1.5, minGap: 2, maxGap: 12, maxSide: 1.45, minHeadingDot: .88,
  chargeSeconds: 1.5, burstSeconds: 1.5, exitMargin: .85, exitHeadingDot: .78,
  minimumSideChange: .008, riderFront: .63, riderWakeHeight: .47,
  vehicles: {
    bike: { draftLimit: 1.045, drag: .76, burstLimit: 1.08, thrust: 1.30 },
    ebike: { draftLimit: 1.032, drag: .83, burstLimit: 1.07, thrust: 1.13 },
    chair: { draftLimit: 1.037, drag: .79, burstLimit: 1.075, thrust: 1.20 },
    trail: { draftLimit: 1.027, drag: .86, burstLimit: 1.06, thrust: 1.10 },
  },
};

export const rivalRules = {
  reaction: .16, reactionSpacing: .08,
  grid: {
    slots: [{ lead: 3.2, side: -1 }, { lead: 2.8, side: 1 }, { lead: 0, side: 1 }, { lead: 0, side: -1 }],
    lane: 1.8, sideGap: 1.45, rowGap: 2.8, edgeClearance: .12,
    fallbackRows: [1, -1, -2, -3, 2, 3, 4],
  },
  defaultRoadHalf: 3.25, laneClearance: 1.35, maxLane: 1.25,
  launchDistance: 24,
  difficulty: { standard: 1.04, strong: .965, elite: recordRules.authorScale, personal: recordRules.authorScale },
  behavior: {
    standard: {
      laneBias: .24, lineResponse: .16, curvePace: .90, mistake: .92,
      mistakePeriod: 13, followGain: 1.15, skillDelay: 3.0,
    },
    strong: {
      laneBias: -.10, lineResponse: .08, curvePace: .955, mistake: .975,
      mistakePeriod: 23, followGain: 1.6, skillDelay: .5,
    },
  },
  gridMerge: 34, maximumCurve: .17, minimumSkillSpeed: 3.5, minimumGrade: .022,
  skillPeriod: 90, straightWindow: 23, climbWindow: 17,
  skill: {
    bike: { name: '冲刺', rate: 1.15 }, ebike: { name: '电控助力', rate: 1.10 },
    chair: { name: '双电机爆发', rate: 1.13 }, trail: { name: '降档增压', rate: 1.11 },
  },
  maxHeight: 1.5, headingDot: .8, minFollowGap: -.15, maxFollowGap: 3.5, maxFollowSide: 1.18,
  yieldGap: .12, followGap: 1.1, followGain: 1.7,
  apexLookAheadMs: 950,
  apexTurnGain: 1.25,
  apexEntrySwing: .32,
  apexMaxOffset: .65,
  slingshotCutOffset: .85,
  defendDistance: 9.5,
  defendSideWindow: 1.35,
  defendMaxShift: .32,
  defendMinGap: 3.5,
  defendMinRoadHalf: 3.4,
  yieldSideShift: .38,
  contact: Object.freeze({
    minimumApproach: .45,
    fullImpactSpeed: 3,
    restitution: .18,
    sideKick: 3.8,
    maxImpulse: 6.2,
    speedScrub: .05,
    sideSpeedScrub: .28,
    maxSpeedLoss: .48,
    maxSpeedGain: .16,
    maxOffset: 2.4,
    springStiffness: 10,
    springDamping: 4.4,
    speedRecoveryRate: 1.8,
    shakeDecay: 4.5,
    cooldownMs: 750,
    pressMinSpeed: 4,
    pressMinRoadHalf: 2.5,
    pressMaxCurve: .14,
    pressMaxAhead: 1.25,
    pressMaxSide: 1.65,
  }),
  tactics: Object.freeze({
    minStartSeconds: 5.0,
    finalSprintMeters: 180,
    exitStraightSteer: .06,
    exitBoostRate: 1.035,
    exitBoostDurationMs: 1100,
    counterRate: 1.03,
    counterDurationMs: 1400,
    finalSprintRate: 1.045,
    cooldownMs: 11000,
    scheduleLeadMarginMs: 250,
  }),
};
