// @ts-check
import sharedRules from './shared-rules.cjs';

/** @typedef {keyof typeof vehicleChoices} VehicleId */

export const TYRE_RADIUS = .347;
export const WHEEL_TEETH_RATIO = 2.14;

export const bicycleBase = {
  roadSpeed: 11.85, sprintSpeed: 15.35, grassSpeed: 7.15,
  roadGrip: 11.15, grassGrip: 6.62,
};

export const MAX_ROAD_SPEED = bicycleBase.roadSpeed;
export const MAX_SPRINT_SPEED = bicycleBase.sprintSpeed;
export const MAX_GRASS_SPEED = bicycleBase.grassSpeed;

export const RIDER_SKIN_HIP = sharedRules.SKIN_CONSTANTS.riderHip;
/** @satisfies {Record<VehicleId, {hip: readonly number[], scale: number}>} */
export const vehicleSkinMounts = Object.freeze({
  bike: Object.freeze({ hip: RIDER_SKIN_HIP, scale: 1 }),
  ebike: Object.freeze({ hip: Object.freeze([-.240, .871, 0]), scale: 1 }),
  chair: Object.freeze({ hip: Object.freeze([-.120, .660, 0]), scale: .92 }),
  trail: Object.freeze({ hip: Object.freeze([-.270, .843, 0]), scale: 1 }),
});

// Sole contacts at the top surfaces of the deck, footrest and pegs. Chair controls are asymmetric.
export const riderContacts = Object.freeze({
  ebike: { sole:[.089,.3865,.066] },
  chair: { sole:[.415,.158,.109], left:[.11,.75,-.275], right:[.213,.822,.269] },
  trail: { sole:[-.183,.412,.158] },
});

export const poweredDefaults = {
  grassRolling: 2.15, grassSlowdown: 3.25, brakeTurnLoss: .145,
};

export const vehicleChoices = {
  bike: { name: '自行车', race: true },
  ebike: {
    name: '新国标电动车', race: true, roadSpeed: 48 / 3.6, grassSpeed: 29 / 3.6,
    force: 1.10, roadGrip: 11.4, grassGrip: 7.8, rolling: 1.04, recordLimit: 12 * 60000, recordInterval: 95,
  },
  chair: {
    name: '电动轮椅', race: true, roadSpeed: 36 / 3.6, grassSpeed: 22.5 / 3.6,
    force: .96, roadGrip: 10.4, grassGrip: 7.4, rolling: 1.06, recordLimit: 15 * 60000, recordInterval: 110,
  },
  trail: {
    name: '越野小摩托', race: true, roadSpeed: 76 / 3.6, grassSpeed: 46 / 3.6,
    force: 1.46, roadGrip: 13.65, grassGrip: 9.80, rolling: 1.02, grassRolling: 1.42, grassSlowdown: 3.05,
  },
};

/** @satisfies {Record<Exclude<VehicleId, 'bike'>, {ratio:number, grip:number, rolling:number, force:number, slowdown:number, brake:number}>} */
export const poweredGravel = {
  trail: { ratio: .87, grip: .42, rolling: .24, force: 5.05, slowdown: 1.55, brake: .92 },
  ebike: { ratio: .85, grip: .42, rolling: .36, force: 4.55, slowdown: 1.95, brake: .84 },
  chair: { ratio: .85, grip: .38, rolling: .45, force: 4.15, slowdown: 2.25, brake: .78 },
};
