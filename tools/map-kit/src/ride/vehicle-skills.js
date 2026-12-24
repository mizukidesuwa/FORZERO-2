// @ts-check
import { TAU, clamp, mix } from '../core/math.js';
import { factoryMotor, rocketSkill, skillPhysics } from '../data/vehicle-skills.js';
import { TYRE_RADIUS, WHEEL_TEETH_RATIO } from '../data/vehicles.js';
import { steeringAxis } from './control-state.js';

/**
 * @typedef {import('../simulation/step.js').DriveInput} DriveInput
 * @typedef {{speed:number, brake:number, sprinting:boolean, paved:boolean, steering:number, bike:{gears:string},
 *   posture?:'stand'|'tuck'|'seated', tuck?:number, stand?:number, cadence?:number, pedalPhase?:number}} BicyclePosture
 * @typedef {Partial<Record<'midForce'|'slipScale'|'drain'|'recovery'|'forceAndLimit'|'overheatTime'|
 *   'regenRecovery'|'lowSpeedForce'|'limit',number>>} SkillTuning
 * @typedef {{vehicle:import('../data/vehicles.js').VehicleId,speed:number,energy:number,
 *   tuning?:{parts?:Record<string,string>,rocketBoost?:boolean,skillTuning?:SkillTuning}|null,
 *   skill?:string,skillHeld?:boolean,skillForce?:number,skillLimit?:number,skillYaw?:number,powerSlip?:number,
 *   regenDrag?:number,tractionPart?:string,gripLoad?:number,boostLocked?:boolean,boostBonus?:number,
 *   overheat?:number,overclockLocked?:boolean,rocketTime?:number}} SkillState
 */

/** @param {BicyclePosture} rider @param {DriveInput} input @param {number} grade @param {number} dt */
export function updateBicyclePosture(rider, input, grade, dt) {
  const speed = rider.speed, turn = steeringAxis(input) !== 0;
  const braking = input.brake || rider.brake > .2;
  const stand = rider.sprinting && !braking && speed < 9.5 && (grade > .025 || speed < 6.2 || turn);
  const alreadyLow = rider.posture === 'tuck';
  const tuck = rider.paved && !stand && !braking && !turn && Math.abs(rider.steering) < .25 &&
    speed > (alreadyLow ? 8.1 : 9.1) && (grade < -.018 && !input.gas || grade < .022 && (input.gas || rider.sprinting));
  const blend = 1 - Math.exp(-9 * dt);
  rider.posture = stand ? 'stand' : tuck ? 'tuck' : 'seated';
  rider.tuck = mix(rider.tuck ?? 0, tuck ? 1 : 0, blend);
  rider.stand = mix(rider.stand ?? 0, stand ? 1 : 0, blend);
  const ratio = WHEEL_TEETH_RATIO * (rider.bike.gears === 'short' ? .88 : rider.bike.gears === 'long' ? 1.12 : 1);
  const cadence = input.gas && !braking ? 60 * Math.max(0, speed) / (TAU * TYRE_RADIUS * ratio) : 0;
  rider.cadence = mix(rider.cadence ?? 0, cadence, blend);
  rider.pedalPhase = ((rider.pedalPhase ?? 0) - rider.cadence * (TAU / 60) * dt) % TAU;
}

/** @param {SkillState} rider @param {DriveInput} input @param {boolean} held @param {number} dt */
function updateRocketBoost(rider, input, held, dt) {
  const { boostTime, cooldownTime, force, limit } = skillPhysics.rocket;
  let remaining = rider.rocketTime ?? 0;
  if (remaining === 0 && held && !rider.skillHeld && input.gas && !input.brake) {
    remaining = boostTime + cooldownTime;
  }
  // Sample the middle of the physics step to keep floating point error from adding a tick.
  if (remaining - dt / 2 > cooldownTime) {
    rider.skill = rocketSkill.active;
    rider.skillForce = force;
    rider.skillLimit = limit;
  }
  remaining -= dt;
  rider.rocketTime = remaining > dt / 2 ? remaining : 0;
  rider.energy = Math.max(0, 1 - rider.rocketTime / cooldownTime);
}

/** @param {SkillState} rider @param {DriveInput} input @param {number} dt @param {boolean} [grounded] */
export function updateVehicleSkill(rider, input, dt, grounded = true) {
  const held = Boolean(input.sprint), speed = Math.max(0, rider.speed);
  rider.skill = '';
  rider.skillForce = rider.skillLimit = rider.skillYaw = 1;
  rider.powerSlip = 0;
  const ebike = skillPhysics.ebike, chair = skillPhysics.chair;
  const tuning = rider.tuning, skillTuning = tuning?.skillTuning;
  const windingDown = rider.vehicle === 'ebike' && speed > ebike.regenSpeed && (!input.gas || input.brake);
  rider.regenDrag = windingDown ? ebike.regenDrag : 0;
  if (rider.vehicle === 'chair') {
    rider.skillYaw = mix(chair.lowSpeedYaw, 1, clamp((speed - chair.yawFadeStart) / chair.yawFadeRange, 0, 1));
  }
  if (rider.vehicle === 'trail') {
    const tractionPart = tuning?.rocketBoost ? 'rocket' : tuning?.parts?.traction ?? 'stock';
    if (rider.tractionPart !== tractionPart) {
      // Changing parts in free ride ends any charge or boost from the previous part.
      if (rider.tractionPart !== undefined) rider.boostBonus = 0;
      rider.tractionPart = tractionPart;
    }
  }
  if (tuning?.rocketBoost) {
    rider.boostBonus = 0;
    updateRocketBoost(rider, input, held, dt);
  } else if (rider.vehicle === 'trail') {
    const skill = skillPhysics.trail;
    if (rider.energy <= skill.minEnergy) rider.boostLocked = true;
    if (!held && rider.energy >= skill.rearmEnergy) rider.boostLocked = false;
    const active = !rider.boostLocked && held && input.gas && !input.brake && grounded && speed >= skill.minSpeed && rider.energy > skill.minEnergy;
    if (active) {
      rider.skill = '降档增压';
      const midFactor = 1 - clamp((speed - skill.midBandStart) / (skill.midBandEnd - skill.midBandStart), 0, 1);
      const rawForce = mix(skill.highForce, skill.midForce * (skillTuning?.midForce ?? 1), midFactor);
      const latLoad = clamp(rider.gripLoad ?? 0, 0, 1.2);
      const tractionAvail = 1 - clamp((latLoad - skill.lateralLoadStart) / (skill.lateralLoadFull - skill.lateralLoadStart), 0, 1);
      rider.skillForce = mix(1, rawForce, tractionAvail);
      rider.powerSlip = (1 - tractionAvail) * skill.powerSlipMax * (skillTuning?.slipScale ?? 1);
      rider.boostBonus = skill.boostLimitBonus;
      rider.energy -= skill.drain * (skillTuning?.drain ?? 1) * dt;
      if (rider.energy <= skill.minEnergy) rider.boostLocked = true;
    } else {
      rider.boostBonus = Math.max(0, (rider.boostBonus ?? 0) - skill.boostDecayRate * dt);
      rider.energy += skill.recovery * (skillTuning?.recovery ?? 1) * dt;
    }
  } else if (rider.vehicle === 'ebike') {
    const skill = ebike;
    // A hot swap in free ride must clear the previous controller's thermal lock.
    if (factoryMotor(rider)) {
      rider.overheat = rider.rocketTime = 0;
      rider.overclockLocked = false;
      rider.skillHeld = held;
      rider.energy = 1;
      if (windingDown) rider.skill = '动能回收';
      return;
    }
    rider.overheat = Math.max(0, (rider.overheat ?? 0) - dt);
    if (!held) rider.overclockLocked = false;
    if (held && input.gas && !input.brake && !rider.overclockLocked && rider.overheat === 0 && rider.energy > skill.minEnergy) {
      rider.skill = '超频'; rider.skillForce = rider.skillLimit = skill.forceAndLimit * (skillTuning?.forceAndLimit ?? 1);
      rider.energy -= skill.drain * dt * (skillTuning?.drain ?? 1);
      if (rider.energy <= skill.minEnergy) {
        rider.energy = 0; rider.overheat = skill.overheatTime * (skillTuning?.overheatTime ?? 1); rider.overclockLocked = true;
      }
    } else {
      const recovery = windingDown ? skill.regenRecovery * (skillTuning?.regenRecovery ?? 1) : held ? skill.heldRecovery : skill.recovery;
      rider.energy += recovery * dt;
      if (rider.overheat > 0) {
        rider.skill = '过热保护'; rider.skillForce = skill.overheatForce; rider.skillLimit = skill.overheatLimit;
      } else if (windingDown) rider.skill = '动能回收';
    }
  } else {
    const skill = chair;
    if (held && input.gas && !input.brake && rider.energy > skill.minEnergy) {
      rider.skill = '双电机爆发';
      const lowSpeedForce = skill.lowSpeedForce * (skillTuning?.lowSpeedForce ?? 1);
      rider.skillForce = mix(lowSpeedForce, skill.highSpeedForce, clamp(speed / skill.forceFadeSpeed, 0, 1));
      rider.skillLimit = skillTuning?.limit ?? skill.limit;
      rider.energy -= skill.drain * dt;
    } else rider.energy += skill.recovery * dt * (skillTuning?.recovery ?? 1);
  }
  rider.skillHeld = held;
  rider.energy = clamp(rider.energy, 0, 1);
}
