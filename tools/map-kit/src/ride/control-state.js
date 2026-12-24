// @ts-check

import { brakingControls, keyboardSteering } from '../data/ride-controls.js';
import { clamp, mix } from '../core/math.js';

/** @typedef {{ steering?: number, left?: boolean, right?: boolean }} SteeringInput */
/** @typedef {{ brake: number, speed: number, stationaryBrake: number, brakeHeldFromMotion?: boolean, brakePress?: number, brakeDeceleration?: number }} BrakeState */
/** @typedef {{ brake?: boolean, brakePress?: number, brakePressure?: number, digitalBrake?: boolean }} BrakeInput */

/** @param {number} axis @param {number} heldMs */
export function rampKeyboardSteering(axis, heldMs) {
  const { precisionMs, precisionSteer, fullSteerMs } = keyboardSteering;
  const light = clamp(heldMs / precisionMs, 0, 1) * precisionSteer;
  const held = clamp((heldMs - precisionMs) / (fullSteerMs - precisionMs), 0, 1);
  return axis * (light + (1 - precisionSteer) * held);
}

/** @param {SteeringInput} input @returns {number} */
export function steeringAxis(input) {
  const axis = input.steering;
  if (typeof axis === 'number' && Number.isFinite(axis)) return clamp(axis, -1, 1);
  return Number(Boolean(input.right)) - Number(Boolean(input.left));
}

/**
 * @param {BrakeState} rider
 * @param {BrakeInput} input
 * @param {number} dt
 * @param {import('../data/ride-controls.js').RideMode} [mode]
 */
export function updateBrakePressure(rider, input, dt, mode = 'standard') {
  const { engageRate, releaseRate, forwardStopSpeed, initialBite } = brakingControls;
  if (!input.brake || (input.brakePress !== undefined && rider.brakePress !== input.brakePress)) {
    rider.brakeHeldFromMotion = false;
    rider.stationaryBrake = 0;
  }
  rider.brakePress = input.brakePress;
  rider.brakeDeceleration = 0;
  const pressure = input.brake ? clamp(input.brakePressure ?? 1, 0, 1) : 0;
  /** @type {number} */
  let rate = input.brake ? engageRate : releaseRate;
  if (mode !== 'standard' && input.brake && input.digitalBrake && rider.speed > forwardStopSpeed) {
    if (rider.brake < brakingControls.digitalLightEnd) rate = brakingControls.digitalLightRate;
    else if (rider.brake < brakingControls.digitalFirmEnd) rate = brakingControls.digitalFirmRate;
    else if (rider.brake < brakingControls.digitalThresholdEnd) rate = brakingControls.digitalThresholdRate;
  }
  rider.brake = mix(rider.brake, pressure, 1 - Math.exp(-rate * dt));
  if (input.brake && rider.speed > forwardStopSpeed && !rider.brakeHeldFromMotion) {
    rider.brakeHeldFromMotion = true;
    rider.brake = Math.max(initialBite * pressure, rider.brake);
  }
}

/**
 * @param {BrakeState} rider
 * @param {number} deceleration
 * @param {number} dt
 */
export function applyBraking(rider, deceleration, dt) {
  const { forwardStopSpeed, reverseHoldSeconds, maxReverseSpeed, reverseAcceleration } = brakingControls;
  if (rider.brakeHeldFromMotion) {
    const previous = rider.speed;
    rider.speed = Math.max(0, previous - Math.max(0, deceleration) * dt);
    if (rider.speed <= forwardStopSpeed) rider.speed = 0;
    rider.brakeDeceleration = Math.max(0, (previous - rider.speed) / dt);
    return;
  }
  if (rider.speed > 0) rider.speed = 0;
  rider.stationaryBrake += dt;
  if (rider.stationaryBrake > reverseHoldSeconds) {
    rider.speed = Math.max(-maxReverseSpeed, rider.speed - rider.brake * reverseAcceleration * dt);
  }
}
