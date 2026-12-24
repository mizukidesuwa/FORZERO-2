// @ts-check

export const LEGACY_RIDE_RULES_REVISION = '2.6.6';
export const RIDE_RULES_REVISION = 'ride-controls-v8';
export const KNOWN_RIDE_RULES_REVISIONS = Object.freeze([
  LEGACY_RIDE_RULES_REVISION,
  'ride-controls-v1',
  'ride-controls-v2',
  'ride-controls-v3',
  'ride-controls-v4',
  'ride-controls-v5',
  'ride-controls-v6',
  'ride-controls-v7',
  RIDE_RULES_REVISION,
]);

export const rideModeNames = Object.freeze({
  standard: '标准驾驶', advanced: '进阶驾驶', pro: '专业驾驶',
});

/** @typedef {keyof typeof rideModeNames} RideMode */

/** A host's explicit selection applies for this room only. A saved v7 checkbox
 * can still be read, but never overrides a driver's explicit three-way choice.
 * @param {{rideMode?:unknown,advancedRide?:boolean}|null|undefined} preferences
 * @param {unknown} [rule]
 * @returns {RideMode} */
export function selectedRideMode(preferences, rule) {
  if (rule === 'standard' || rule === 'advanced' || rule === 'pro') return rule;
  const mode = preferences?.rideMode;
  if (mode === 'standard' || mode === 'advanced' || mode === 'pro') return mode;
  return preferences?.advancedRide === true ? 'advanced' : 'standard';
}

/** @param {unknown} revision */
export function isKnownRideRulesRevision(revision) {
  return typeof revision === 'string' && KNOWN_RIDE_RULES_REVISIONS.includes(revision);
}

/** @param {unknown} revision */
export function isLegacyRideRulesRevision(revision) {
  return isKnownRideRulesRevision(revision) && revision !== RIDE_RULES_REVISION;
}

export const corneringPhysics = Object.freeze({
  flipLeanFloor: .04,
  flipLeanFull: .26,
  flipYawRateScale: .72,
  flipLeanRateScale: .84,
  saturationStart: .90,
  saturationSpan: .12,
  saturationCapGain: .10,
  understeerStart: 1.0,
  understeerSlope: .14,
  understeerFloor: .72,
  overLimitScrub: 2.1,
  chairOverLimitScrub: 1.1,
  trailBrakeMin: .08,
  trailBrakePeak: .28,
  trailBrakeMax: .46,
  trailLeanFade: .24,
  trailTurnInBonus: .09,
  highLeanBrakeStart: .44,
  highLeanBrakePenalty: .38,
  highLeanBrakeSlip: .16,
  pedalPulseAmp: .075,
  pedalPulseLowSpeed: 5.5,
  wetCombinedStart: .52,
  wetCombinedGripLoss: .34,
  wetCombinedSlipGain: .42,
  landingStabilityCap: .30,
});

/**
 * Per-vehicle chassis handling profile differentiating inertia, lean capacity,
 * steering authority, braking base, and short wind-gust susceptibility.
 * @typedef {{ speedNorm: number, steerRateLow: number, steerRateHigh: number,
 *   centerRateLow: number, centerRateHigh: number, yawLow: number, yawHigh: number,
 *   yawGain: number, leanGain: number, maxLean: number, leanGravity: number,
 *   brakeBase: number, windGustScale: number, flipYawScale: number, flipLeanScale: number }} VehicleHandlingProfile
 */

/** @type {Readonly<Record<'bike' | 'ebike' | 'chair' | 'trail', VehicleHandlingProfile>>} */
export const vehicleHandling = Object.freeze({
  chair: Object.freeze({
    speedNorm: 11.5, steerRateLow: 16.5, steerRateHigh: 12.0, centerRateLow: 22.0, centerRateHigh: 18.5,
    yawLow: 1.85, yawHigh: 1.40, yawGain: 18.5, leanGain: 10.0, maxLean: 0, leanGravity: 16.1,
    brakeBase: 10.3, windGustScale: 1.0, flipYawScale: .90, flipLeanScale: .95,
  }),
  ebike: Object.freeze({
    speedNorm: 14.5, steerRateLow: 14.2, steerRateHigh: 9.8, centerRateLow: 19.5, centerRateHigh: 16.8,
    yawLow: 1.75, yawHigh: 1.32, yawGain: 15.6, leanGain: 9.4, maxLean: .384, leanGravity: 16.1,
    brakeBase: 9.5, windGustScale: .92, flipYawScale: .74, flipLeanScale: .84,
  }),
  bike: Object.freeze({
    speedNorm: 14.5, steerRateLow: 15.8, steerRateHigh: 10.8, centerRateLow: 20.5, centerRateHigh: 17.8,
    yawLow: 1.78, yawHigh: 1.36, yawGain: 16.8, leanGain: 10.6, maxLean: .419, leanGravity: 16.1,
    brakeBase: 9.2, windGustScale: 1.0, flipYawScale: .78, flipLeanScale: .88,
  }),
  trail: Object.freeze({
    speedNorm: 23.0, steerRateLow: 14.8, steerRateHigh: 8.2, centerRateLow: 19.0, centerRateHigh: 14.8,
    yawLow: 1.82, yawHigh: 1.12, yawGain: 12.8, leanGain: 7.4, maxLean: .628, leanGravity: 12.5,
    brakeBase: 8.8, windGustScale: .80, flipYawScale: .62, flipLeanScale: .70,
  }),
});

export const wallSlidePhysics = Object.freeze({
  deadStopImpact: .88,
  frontalThreshold: .74,
  scrapeDrag: 1.65,
  frontalMinScale: .36,
  frontalMaxScale: .68,
  impactCooldownMs: 180,
});

export const brakingControls = Object.freeze({
  engageRate: 18,
  // Keep short taps light. At 120 Hz a held key reaches 80% in about
  // 175 ms, with a gentler rise near the limit before full braking.
  digitalLightRate: 2.5,
  digitalFirmRate: 18,
  digitalThresholdRate: 12,
  digitalLightEnd: .38,
  digitalFirmEnd: .66,
  digitalThresholdEnd: .87,
  releaseRate: 24,
  initialBite: .24,
  forwardStopSpeed: .03,
  reverseHoldSeconds: .18,
  maxReverseSpeed: 2.18,
  reverseAcceleration: 2.35,
});

export const touchSteering = Object.freeze({
  fullMs: 155,
  reverseMs: 70,
  reverseWindowMs: 100,
  driftPx: 10,
  // Each axis has its own neutral range. A vertical drag never depends
  // on where within the pad the finger first landed.
  stick: Object.freeze({ deadZone:8, horizontal:36, vertical:28, minScale:.75, maxScale:1.35 }),
  // Fade only along the inner part of each button. The gap is neutral.
  transitionRatio: .3,
});

export const touchPedals = Object.freeze({ switchInset: 4, releaseMargin: 18 });

export const keyboardSteering = Object.freeze({ precisionMs: 90, precisionSteer: .36, fullSteerMs: 195 });

export const gamepadControls = Object.freeze({
  deadZone: .12,
  triggerThreshold: .04,
  vibrationIntervalMs: 100,
  vibrationDurationMs: 100,
  gravelVibration: .16,
  limitVibration: .27,
  impactVibration: .48,
});

export const rideFeedback = Object.freeze({
  steeringRate: 22,
  centeringRate: 26,
  brakePitchRate: 12,
  brakePitchMax: .04,
  brakeDecelerationAtFullPitch: 8,
  // Difference from static front axle load, as a fraction of total weight.
  loadResponse: { deadBand:.022, fullDive:.47, fullDrive:.28, driveLimit:.43, moving:1.5 },
  gravelVibrationRate: 8,
  gravelVibrationMax: .007,
  gravelVibrationFullSpeed: 10,
  gravelVibrationFrequency: 21,
  rollingAudio: Object.freeze({
    paved: Object.freeze({ gain: .035, frequency: 365, frequencyAtSpeed: 10 }),
    gravel: Object.freeze({ gain: .085, frequency: 500, frequencyAtSpeed: 35 }),
    grass: Object.freeze({ gain: .053, frequency: 225, frequencyAtSpeed: 0 }),
  }),
  gravelGrainBaseRate: 12,
  gravelGrainRateAtSpeed: 3,
  gravelGrainDepth: .45,
  slipGain: .095,
  audioFullSpeed: 12,
  surfaceMinimumSpeed: 1.2,
  slipFrequency: 760,
  slipFrequencyAtFullLoad: 600,
  gripWarningStart: .72,
  gripWarningFull: .88,
  gripOverload: .90,
  gripWarningFrequency: 305,
  gripWarningGain: .034,
  terrainImpact: Object.freeze({
    decayRate: 16, compressionMax: .037, vibrationMax: .008,
    edgeImpulse: .33, minimumSpeed: 3,
    edgeCompressionScale: .58, edgeGain: .043, edgeFrequency: 104,
    landingGain: .15, lightFrequency: 92, heavyFrequency: 61, landingNoiseGain: .12,
    landingNoiseFrequency: 480, landingAttack: .008, landingRelease: .024,
  }),
  soundNoiseSeed: 118583,
});

export const motorAudio = Object.freeze({
  ebike: { wave: 'sine', base: 104, speedPitch: 17, skillPitch: 64, slipPitch: 0, regenPitch: 36, gain: .035 },
  chair: { wave: 'triangle', base: 61, speedPitch: 7, skillPitch: 33, slipPitch: 0, regenPitch: 0, gain: .037 },
  trail: { wave: 'sawtooth', base: 33, speedPitch: 4.2, skillPitch: 18, slipPitch: 32, regenPitch: 0, gain: .049 },
});
