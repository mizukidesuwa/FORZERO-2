// @ts-check

/** Shared road-network turn cue, reroute, and waypoint advance thresholds. */
export const navigationRules = Object.freeze({
  reroute: 28,
  nearTurn: 17,
  advance: 3,
  turnNow: 12,
  turnLead: 6,
  turnMin: 52,
  turnMax: 135,
  turnAngle: 0.38,
});
