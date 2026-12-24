// @ts-check
import { clamp, ROAD_Y } from '../core/math.js';

export const weatherTraction = {
  dry: { wetness: 0, gripScale: 1, brakeScale: 1, rain: false },
  rain: { wetness: 1.0, gripScale: .78, brakeScale: .82, rain: true },
};

export const surfacePhysics = {
  uphill: { lossPerGrade: 1.25, maxLoss: .22, comparisonGrade: .08 },
  paved: { force: 5.28, overspeedSlowdown: 3.75 },
  grass: { bicycleForce: 4.28, poweredForce: 3.85 },
  grassShoulder: Object.freeze({
    graceSeconds: .55, graceDistance: 4.5, minPenalty: .16, recoveryDelay: .30, recoveryRate: 2.5,
    slowdownScale: 1.08, cutStartMeters: 2, cutFullMeters: 8,
    referenceSpeed: 11.85, extraSlowdown: .65, maxExtraSlowdown: 2,
  }),
  bicycleGravel: {
    sprintSpeedScale: 1.14,
    rollingBlend: .36, gripBlend: .40, force: 4.82,
    slowdownMin: 1.55, slowdownMax: 2.15, grassSlowdownMin: 2.35, grassSlowdownRange: 2.0,
    sprintForceScale: .68, sprintDrainScale: 1.18,
  },
  puddle: { gripScale: .63, slipAdded: .11, splashMinSpeed: 2, entryTime: .11, exitTime: .35 },
};

/**
 * Climbing parts reduce the uphill speed loss. Gravity still acts on acceleration.
 * @param {number} grade Rise divided by horizontal distance.
 * @param {number} [lossScale] Fraction of the usual uphill loss.
 * @returns {number}
 */
export function uphillSpeedScale(grade, lossScale = 1) {
  const { lossPerGrade, maxLoss } = surfacePhysics.uphill;
  return 1 - clamp(grade * lossPerGrade, 0, maxLoss) * lossScale;
}

/**
 * The shoulder keeps its normal ramp. Longer cuts lose excess speed faster,
 * with a smooth transition and a cap even during a boost.
 * @param {number} speed Forward speed in m/s.
 * @param {number} distance Accumulated grass travel in meters.
 * @returns {number}
 */
export function grassSlowdownScale(speed, distance) {
  const { cutStartMeters, cutFullMeters, slowdownScale, referenceSpeed, extraSlowdown, maxExtraSlowdown } = surfacePhysics.grassShoulder;
  const t = clamp((distance - cutStartMeters) / (cutFullMeters - cutStartMeters), 0, 1);
  const progress = t * t * (3 - 2 * t);
  const extra = Math.min(maxExtraSlowdown, extraSlowdown * (speed / referenceSpeed) ** 2);
  return slowdownScale * (1 + progress * extra);
}

// Step dimensions in world meters. Grade is rise divided by horizontal distance.
export const terrainStepRules = { maxStepUp: .40, probeSpacing: .10, refinementSpacing: .01, maxGrassUphillGrade: 1 };
export const terrainIndexCellLimit = 64;

// World meters, seconds, and radians. Axle offsets share the vehicle model's forward axis.
export const terrainContactRules = Object.freeze({
  axles: Object.freeze({ bike: [-.62, .65], ebike: [-.63, .69], trail: [-.68, .751], chair: [-.15, .449] }),
  gravity: 9.81,
  speedBump: {threshold:8, liftScale:.32, maxLift:1.7},
  pitchRate: 16,
  maxPitch: .48,
  contactTravel: .065,
  contactSlop: .002,
  restHeightEpsilon: 1e-6,
  pavedOffset: ROAD_Y + .002,
  looseOffset: -.006,
  offsetRate: 13,
  chassisClearance: .20,
  supportVelocityRate: 18,
  maxSupportSpeed: 3.0,
  landingSpeed: 3.2,
  airDrag: .09,
  oneWheelGrip: .55,
  slopeWindowMeters: .8,
  crestMaxUpSpeed: .15,
  lipMinGrade: .13,
  lipMinSpan: .65,
  lipSpeedScale: .90,
  lipMaxUpSpeed: 2.15,
  airPitchRate: 5.5,
  airPitchMaxRate: .96,
  landingSpeedLoss: .12,
  landingRecoveryTime: .32,
});

export const windPhysics = {
  gust: { frequencyA: .46, frequencyB: .93, phaseB: .71, angleMixB: .73, angleMixA: .27,
    angleDivisor: 15, strengthA: .145, strengthB: .075 },
  shelter: { distances: [7, 16], wallClearance: 2, terrainClearance: 2.5, exposure: .35, response: 5 },
  traction: { topSpeedEffect: .014, topSpeedMin: .78, topSpeedMax: 1.22,
    dragEffect: .055, dragMin: .52, dragMax: 1.85, sideGripLoss: .025, sideGripLossMax: .4 },
};
