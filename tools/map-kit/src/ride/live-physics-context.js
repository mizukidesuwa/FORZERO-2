// @ts-check
import { getPreferences } from '../core/state.js';
import { contactSender, equippedParts, onlineRiderSample, physicsSound, roomCollision, roomRideModeRule } from '../core/ride-services.js';
import { selectedRideMode } from '../data/ride-controls.js';
import { knownWeather, rideWeather } from '../data/weather.js';
import { getActiveWeatherId } from '../world/weather.js';

/** @typedef {import('../world/ride-environment.js').RideEnvironment} RideEnvironment */
/** @typedef {{phase: string}} PhysicsSession */
/** @typedef {import('./rider-contact.js').ContactPeer} PhysicsPose */

export function vehicleCollisionEnabled() {
  return roomCollision() ?? Boolean(getPreferences()?.collision);
}

/** @param {string} vehicle */
export function selectedVehicleParts(vehicle) {
  return equippedParts(vehicle);
}

/** @param {number} now @param {PhysicsSession | null} [race] @returns {PhysicsPose[] | null} */
export function sampleOnlineRiders(now, race) {
  return onlineRiderSample(now, race);
}

/** @param {RideEnvironment | null} environment @param {PhysicsSession | null} [race] */
export function capturePhysicsStep(environment, race) {
  const now = performance.now();
  return {
    now,
    weather: rideWeather[environment ? knownWeather(environment.weather) : getActiveWeatherId()],
    rideMode: environment ? selectedRideMode(environment) : selectedRideMode(getPreferences(), roomRideModeRule()),
    collision: environment?.collision ?? vehicleCollisionEnabled(),
    onlinePoses: sampleOnlineRiders(now, race),
    sendOnlineRiderContact: contactSender(),
    playSound: physicsSound(),
  };
}
