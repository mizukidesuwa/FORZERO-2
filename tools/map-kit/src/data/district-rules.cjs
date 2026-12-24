// @ts-check
'use strict';

const DISTRICT_CHASE_RULES = Object.freeze({
  id: 'district-chase',
  revision: '1',
  format: 'district-chase',
  players: 2,
  rounds: 2,
  headStartMs: 4000,
  durationMs: 85_000,
  clueMs: 3000,
  revealDistance: 28,
  catchDistance: 3.2,
  catchHeight: 1.6,
  sightHeight: 1.1,
  sightStep: .7,
  roomSettings: Object.freeze({
    vehicleRule: 'bike', windSpeed: 0, windDir: 0, windMode: 'steady',
    traffic: 'off', collision: false, tuningSeconds: 0, budget: 'open', blind: false,
  }),
});

/** @param {string} id @param {string} revision */
function districtRules(id, revision) {
  return id === DISTRICT_CHASE_RULES.id && revision === DISTRICT_CHASE_RULES.revision ? DISTRICT_CHASE_RULES : null;
}

module.exports = { DISTRICT_CHASE_RULES, districtRules };
