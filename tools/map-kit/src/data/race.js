// @ts-check
export const MEDAL_LABELS = { author: '紫牌', gold: '金牌', silver: '银牌', bronze: '铜牌', '': '' };
export const courseVariantRules = { laps: [1, 2, 3], loopTolerance: .6 };

export const benchmarkRules = {
  step: .034, startOffset: 5.2, stockBikeSpeed: 11.55,
  // Keep the medal ghost's gravel pace in m/s independent of workshop upgrades.
  stockBikeGravelSpeed: 8.778,
  poweredSpeedScale: .96, bikeAcceleration: 4.86, poweredAcceleration: 4.34, braking: 6.85,
};

export const recordRules = {
  minTime: 4000, medalOrder: ['gold', 'silver', 'bronze'],
  checkpointHeightTolerance: .95,
  poweredMedalScales: [.985, 1.12, 1.30], authorScale: .90,
};

export const rivalRules = { defaultRoadHalf: 3.25, minimumGrade: .022 };
