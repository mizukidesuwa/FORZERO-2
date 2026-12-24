// @ts-check
import { rideFeedback } from './ride-controls.js';

export const bicycleMotion = Object.freeze({
  maxForkTravel: .058,
  brakeDive: 1.10,
  impactTravel: 1.20,
  cornerShoulderRoll: .28,
  tuckReach: .105,
  tuckPitch: -.36,
  standRise: .165,
  brakeShift: .080,
  brakeRelief: .16,
  landingFlex: 1.35,
  fullBrakePitch: rideFeedback.brakePitchMax,
});

// In grip space +X is forward and +Z is the right-hand side.
export const firstPersonGrip = Object.freeze({
  palm: [-.012,.009,0], elbow: [-.21,-.135,.14], wristRange: .115,
  stickBase: -.011, stickLength: .062, stickAngle: .48,
});

export const speedDial = Object.freeze({
  center: [.068,.043,0], pitch: .76, arc: 2.16, maxKmh: 100,
});

export const roadsideReplay = Object.freeze({
  settledRoll: .005,
  seconds: 8, samplesPerSecond: 15, minimumSeconds: 1,
  shotSeconds: 3.8, eyeHeight: 1.42, shoulder: 4.4,
});

/** @type {Readonly<Record<string, readonly (readonly [number, number])[]>>} */
export const tireContacts = Object.freeze({
  bike: [[-.62, 0], [.65, 0]],
  ebike: [[-.63, 0], [.69, 0]],
  trail: [[-.68, 0], [.751, 0]],
  chair: [[-.15, -.325], [-.15, .325]],
});

export const tirePresentation = Object.freeze({
  particleLimit: 128,
  maxSpawnPerWheel: 5,
  dryMinSpeed: 3.2,
  sprayMinSpeed: 4.0,
  rateAtSpeed: 12,
  maxBurstRate: 72,
  markMinSpeed: 4.0,
  markSlip: .18,
  markDeceleration: 3.2,
  markBrake: .62,
  markSpacing: .23,
  markJoinLimit: 1.30,
  markLimit: 320,
  markLifetime: 7,
  markLift: .013,
  markHalfWidth: .035,
  maxStep: .05,
});

/** @type {Readonly<Record<string, { front: readonly number[], rear: readonly number[] }>>} */
export const bikeLampMounts = Object.freeze({
  bike: { front: [.559, 1.002, 0], rear: [-.435, .872, 0] },
  ebike: { front: [.862, .635, 0], rear: [-.786, .532, 0] },
  trail: { front: [.620, .824, 0], rear: [-.81, .68, 0] },
  chair: { front: [.48, .46, 0], rear: [-.34, .61, 0] },
});

export const localLampLight = Object.freeze({
  streetLimit: 4,
  radius: 9.5,
  transition: 4,
  weather: { day: 0, rain: 0, sunset: .38, night: 1 },
  streetColor: [1.38, .76, .33],
  frontColor: [3.1, 2.9, 2.35],
  rearColor: [.95, .056, .031],
  brakeColor: [4.4, .19, .064],
  streetLens: .14,
  frontLens: .072,
  rearLens: .045,
  headlightSpeedScale: .004,
  headlightSprintPitch: .03,
});
