// Dimensions for the mesh baker. Pace constants are used only for course metadata.
import skinRules from './skin-rules.cjs';

export const TYRE_RADIUS = .347;
export const RIDER_SKIN_HIP = skinRules.SKIN_CONSTANTS.riderHip;
export const trailHip = [-.270, .843, 0];
export const trailSole = [-.183, .412, .158];

export const bicycleBase = { roadGrip: 11.15 };
export const trailBase = { roadSpeed: 76 / 3.6, grassSpeed: 46 / 3.6, force: 1.46, roadGrip: 13.65 };
