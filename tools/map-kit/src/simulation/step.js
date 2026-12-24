// @ts-check
import { PHYSICS_STEP } from '../core/clock.js';
import { climateAt, rideWeather } from '../data/weather.js';
import { moveCyclist } from '../ride/physics.js';

/** @typedef {ReturnType<typeof import('../world/query.js').createWorldQuery>} WorldQuery */
/** @typedef {import('../world/ride-environment.js').RideEnvironment} RideEnvironment */
/** @typedef {ReturnType<typeof import('../ride/physics.js').makeCyclist>} Rider */
/** @typedef {{gas?:boolean, brake?:boolean, left?:boolean, right?:boolean, sprint?:boolean, steering?:number, gasPressure?:number, brakePressure?:number, digitalBrake?:boolean, brakePress?:number}} DriveInput */

/** One authoritative tick for live play and batch simulation.
 * @param {Rider} rider @param {DriveInput} input @param {WorldQuery} query
 * @param {RideEnvironment|null} environment @param {number} clock
 * @param {ReturnType<typeof import('../world/traffic.js').makeTrafficFormation>} actors
 * @param {import('../world/ride-environment.js').RideWind|null} wind
 * @param {ReturnType<typeof import('../ride/live-physics-context.js').capturePhysicsStep>} context
 * @param {number} [skyClock] Local free-ride weather time in seconds.
 */
export function stepRider(rider, input, query, environment, clock, actors, wind, context, skyClock=clock) {
  if (context.weather === rideWeather.cycle) {
    context = { ...context, weather: { ...rideWeather.cycle, ...climateAt(skyClock) } };
  }
  return moveCyclist(rider, input, PHYSICS_STEP, query.campus === 'szu', wind, clock, actors, query, environment, context);
}

/** The fractional carry belongs to this rider. Preserve sample timestamps across frame boundaries.
 * @param {{accumulator:number, step:(input:DriveInput)=>void, phase?:string, paused?:boolean}} simulation
 * @param {number} dt @param {DriveInput | ((offset:number)=>DriveInput)} input
 */
export function advanceSimulation(simulation, dt, input) {
  if (simulation.paused || simulation.phase === 'done' || !Number.isFinite(dt) || dt <= 0) return;
  const carried = simulation.accumulator;
  const available = carried + dt;
  const ticks = Math.floor((available + 1e-9) / PHYSICS_STEP);
  simulation.accumulator = Math.max(0, available - ticks * PHYSICS_STEP);
  const sample = typeof input === 'function' ? input : () => input;
  for (let tick = 1; tick <= ticks && simulation.phase !== 'done'; tick++) {
    simulation.step(sample(tick * PHYSICS_STEP - carried));
  }
}
