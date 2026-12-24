// @ts-check
// Distances in metres, mass in kg including the rider, rates in radians/second.
export const chassis = Object.freeze({
  bike:  { mass: 87, front: .44, cog: .87, pivot: 1.09, response: 16, slide: .83, wheelie: 7.1, stop: 8.1 },
  ebike: { mass: 128, front: .47, cog: .68, pivot: .74, response: 14, slide: .72, wheelie: 7.4, stop: 9.6 },
  trail: { mass: 168, front: .46, cog: .72, pivot: .52, response: 12, slide: 1, wheelie: 7.6, stop: 8.3 },
  chair: { mass: 112, front: .31, cog: .46, pivot: 3.14, response: 18, slide: .91, wheelie: 6.8, stop: 10.8 },
});

// Axle travel in metres. Angular frequency (rad/s) and
// damping ratio are for the effective suspension including the rider and tyres.
export const suspension = Object.freeze({
  bike:  { travel:.075, omega:35, damping:.71, brakeBias:.70 },
  ebike: { travel:.062, omega:39, damping:.81, brakeBias:.69 },
  trail: { travel:.165, omega:25, damping:.64, brakeBias:.73 },
  chair: { travel:.040, omega:42, damping:.85, brakeBias:.40 },
});

export const rideAssists = Object.freeze({
  standard: { airReturn:3.4, brakeLock:.42, slipRate:12, yawGain:.40, selfAlign:1,    damping:8.5, loose:6.5, powerSlide:5.4, tipAngle:.76, gripBlend:0 },
  advanced: { airReturn:.7,  brakeLock:.82, slipRate:11, yawGain:.60, selfAlign:.45,  damping:7.5, loose:8.5, powerSlide:6.1, tipAngle:.60, gripBlend:.44 },
  pro:      { airReturn:0,   brakeLock:1,   slipRate:11, yawGain:.77, selfAlign:0,    damping:7.5, loose:8.5, powerSlide:6.1, tipAngle:.53, gripBlend:1 },
});

// Steering and tyre relaxation rates relative to the chassis response.
// Lateral damping is in 1/s. Loose surfaces dissipate more sideways motion.
export const axleRules = Object.freeze({
  // Manual brake leverage acts before tyre saturation and wheel lock.
  manualBrakeRatio:1.06,
  balanceLimit:.84, loadSensitivity:1.45, brakeSlip:4.8,
  grassResistance:1.2,
  steerResponse:1.52, forceResponse:2.15, slidingLoss:.38,
  loadDrag:.68, slideDrag:2.4,
  standingRise:.095, tuckedDrop:.14,
  stiffRate:1.23, softRate:.81, brakingStiffness:.44,
  brakeSlideLoss:.18, lockThreshold:.96,
  travelLoss:.32, maxDampingLoss:.24, maxCompressionGain:.08,
});
export const traction = Object.freeze({
  walkDelay: .22, walkSpeed: .67, track: .56, roadDrag: .0032,
  glueGrip: 1.35, glueWet: .34, glueRolling: 1.48,
  capacitorCharge: .12, gravityLift: .15, engineBrake: .53,
  gears: [0, 6, 10.5, 15, 19], shiftTime: .115, downshiftGap: 1.4,
  windPush: .026, reverseResponse: 1.25,
  maxSlide: 1.26, recovery: .5, tipTime: .46, proTwoWheelTipAngle: .69,
  steeringRecovery: .30, recoveryDrag: .48, slideRetention: .64, landingRetention: .68, landingMinRetention: .40,
  trimPitch: .18, trimYaw: .10, trimResponse: 5, trickRamp: 4,
  trickDelay: .18, airPitch: 3.95, airYaw: 3.25, crashAngle: 1.06,
  collisionSpeed: 11.7, rebound: .17, landingSpeed: 8,
});
export const contactMaterials = Object.freeze({
  road:     { grip: 1, wet: 1, rolling: 1, bump: 0, vibration: 0 },
  tiles:    { grip: .96, wet: .87, rolling: 1.06, bump: .10, vibration: .19 },
  shoulder: { grip: .84, wet: .88, rolling: 1.32, bump: .31, vibration: .68 },
  gravel:   { grip: 1, wet: .95, rolling: 1, bump: .18, vibration: .77 },
  grass:    { grip: 1, wet: .91, rolling: 1, bump: .24, vibration: .44 },
  mud:      { grip: .79, wet: .89, rolling: 1.55, bump: .22, vibration: .34 },
  curb:     { grip: .94, wet: .89, rolling: 1.1, bump: .54, vibration: .32 },
});
