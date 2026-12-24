// @ts-check
import { clamp, mix } from '../core/math.js';
import { axleRules, chassis, rideAssists, suspension, traction as rules } from '../data/dynamics.js';
import { terrainContactRules } from '../data/surfaces.js';

/** @typedef {keyof typeof chassis} Vehicle
 * @typedef {import('../data/ride-controls.js').RideMode} RideMode
 * @typedef {{ travel:number, rate:number, contact:number, brakeUse:number }} Axle
 * @typedef {{front:Axle, rear:Axle}} Suspension
 * @typedef {{vehicle:Vehicle, speed:number, throttle:number, brake:number, yawRate:number, steering:number,
 *  suspension?:Suspension, stand?:number, tuck?:number,
 *  heading:number, lean:number, slip:number, gripLoad?:number, skill?:string, powerSlip?:number, cadence?:number,
 *  frontLoad?:number, lateralSpeed?:number, lateralForce?:number, rearSlip?:number, frontSlip?:number,
 *  rearGrip?:number, frontGrip?:number, pivotTime?:number, gear?:number, shift?:number, rpm?:number,
 *  frontLift?:number, rearLift?:number, tip?:number, chairRoll?:number, tipTimer?:number, brakeLock?:number,
 *  crashTime?:number, airtime?:number, airPitch?:number, airYaw?:number,
 *  heldGas?:boolean, heldBrake?:boolean, heldTurn?:number, footStep?:number, accel?:number, slideAngle?:number, liftVelocity?:number,
 *  frontSlipAngle?:number, rearSlipAngle?:number, leftWheelSpeed?:number, rightWheelSpeed?:number, wheelTurn?:number}} Body
 * @typedef {{yaw:number, steer:number, dt:number, velocity:number, grounded:boolean, rideMode:RideMode,
 *   front:number, rear:number, previousSpeed:number, asymmetry:number, brake:boolean, gas:boolean,
 *   loose:boolean, grass:number, gravity:boolean, wheelLoad:number, boosting:boolean}} Step
 */
/** @param {number} rate @param {number} dt */
const blend = (rate, dt) => 1 - Math.exp(-rate * dt);
/** @param {number} angle */
const wrap = angle => Math.atan2(Math.sin(angle), Math.cos(angle));

/** Torque multiplier at the crank or automatic gearbox. @param {Body} b @param {number} dt */
export function transmission(b, dt) {
  const speed = Math.abs(b.speed);
  if (b.vehicle === 'bike') {
    const cadence = b.cadence ?? 0;
    return 1 - .12 * clamp((cadence - 160) / 65, 0, 1);
  }
  if (b.vehicle !== 'trail') return 1;
  const gear = b.gear ?? 0;
  b.shift = Math.max(0, (b.shift ?? 0) - dt);
  if (b.shift === 0) {
    const up = speed > (rules.gears[gear + 1] ?? Infinity);
    const down = gear > 0 && speed < rules.gears[gear] - rules.downshiftGap;
    b.gear = gear + Number(up) - Number(down);
    if (b.gear !== gear) b.shift = rules.shiftTime;
  }
  const revs = clamp((speed + (b.skill === '降档增压' ? 2.2 : 0)) / (rules.gears[(b.gear ?? 0) + 1] ?? 23), 0, 1);
  b.rpm = 1300 + 8200 * revs;
  return (1 - .12 * (1 - revs) ** 2) * (b.shift > 0 ? .6 : 1);
}

/** Capture the inputs on the actual take-off step, before the next input sample.
 * @param {Body} b @param {boolean} gas @param {boolean} brake @param {number} steer */
export function beginFlight(b, gas, brake, steer) {
  b.heldGas = Boolean(gas);
  b.heldBrake = Boolean(brake);
  b.heldTurn = Math.sign(steer);
}

/** @param {Body} b */
function endFlight(b) {
  b.airtime = b.airPitch = b.airYaw = b.heldTurn = 0;
  b.heldGas = b.heldBrake = false;
}

/** A frontal stop cancels forward motion. A slide or missed trick can roll out.
 * @param {Body} b @param {number} retained */
export function recoverImpact(b, retained) {
  b.speed = Math.max(0, b.speed) * retained;
  if (b.crashTime) return;
  // An impact interrupts the slide, not the bank. The normal lean filter
  // follows the remaining speed and steering back to balance.
  releaseGrip(b);
  b.crashTime = rules.recovery;
}

/** @param {Body} b */
function releaseGrip(b) {
  b.lateralSpeed = b.lateralForce = b.slideAngle = b.frontSlip = b.rearSlip = b.brakeLock = 0;
  b.suspension = undefined;
  endFlight(b);
  b.tipTimer = b.pivotTime = b.footStep = b.accel = b.slip = b.yawRate = b.gripLoad = 0;
  b.frontLoad = chassis[b.vehicle].front;
}

/** Integrate an individual damper at the simulation tick. Positive travel is
 * compression. A wheel at full droop cannot contribute cornering force.
 * @param {Axle} axle @param {number} gap @param {number} landing
 * @param {number} transfer @param {number} stroke @param {number} omega
 * @param {number} damping @param {number} dt */
function spring(axle, gap, landing, transfer, stroke, omega, damping, dt) {
  const extension = clamp(gap / terrainContactRules.contactTravel, 0, 1);
  const target = stroke * (transfer * axleRules.brakingStiffness - extension * .5);
  const velocity = axle.rate + landing * omega * stroke;
  axle.rate = velocity + dt * (omega * omega * (target - axle.travel) - 2 * damping * omega * velocity);
  axle.travel = clamp(axle.travel + axle.rate * dt, -stroke * .5, stroke * .5);
  if (Math.abs(axle.travel) === stroke * .5 && axle.rate * axle.travel > 0) axle.rate = 0;
  axle.contact = 1 - axleRules.travelLoss * extension +
    clamp(axle.rate / (omega * stroke), -axleRules.maxDampingLoss, axleRules.maxCompressionGain);
  axle.brakeUse = 0;
}

/** @param {Body} b @param {number} dt
 * @param {string|undefined} springType
 * @param {import('./terrain-contact.js').TerrainContact|undefined} contact */
export function updateSuspension(b, dt, springType, contact) {
  const state = b.suspension ??= {
    front:{travel:0, rate:0, contact:1, brakeUse:0}, rear:{travel:0, rate:0, contact:1, brakeUse:0},
  };
  const profile = suspension[b.vehicle], car = chassis[b.vehicle];
  const scale = springType === 'soft' ? axleRules.softRate : springType === 'stiff' ? axleRules.stiffRate : 1;
  const transfer = (b.frontLoad ?? car.front) - car.front;
  const stroke = profile.travel / scale, omega = profile.omega * scale;
  spring(state.front, contact?.frontGap ?? 0, contact?.front ? contact.landing : 0,
    transfer, stroke, omega, profile.damping, dt);
  spring(state.rear, contact?.rearGap ?? 0, contact?.rear ? contact.landing : 0,
    -transfer, stroke, omega, profile.damping, dt);
  return state;
}

/** @param {number} value @param {number} low @param {number} high */
const ramp = (value, low, high) => clamp((value - low) / (high - low), 0, 1);

/** Split brake pressure between axles and cap each axle's longitudinal
 * acceleration by normal load and remaining traction during cornering.
 * @param {Axle} axle @param {number} demand @param {number} normal
 * @param {number} grip @param {number} lateral @param {number} lock */
function brakeAtAxle(axle, demand, normal, grip, lateral, lock) {
  if (!normal) return 0;
  const limit = grip * axle.contact;
  const available = normal * Math.sqrt(Math.max(.05, limit * limit - lateral * lateral));
  // Lateral load already reduces available braking. Use the whole contact
  // budget to convert the brake request back to a longitudinal fraction.
  axle.brakeUse = demand / Math.max(.05, normal * limit);
  const slip = clamp((demand / Math.max(.05, available) - axleRules.lockThreshold) * 2, 0, 1);
  return Math.min(demand, available) * (1 - slip * lock * axleRules.brakeSlideLoss);
}

/** @param {Body} b @param {Suspension} state @param {RideMode} mode
 * @param {number} demand @param {number} frontGrip @param {number} rearGrip
 * @param {boolean} frontLoaded @param {boolean} rearLoaded */
export function axleBraking(b, state, mode, demand, frontGrip, rearGrip, frontLoaded, rearLoaded) {
  const assist = rideAssists[mode];
  const load = b.frontLoad ?? chassis[b.vehicle].front;
  const lateral = Math.abs(b.lateralForce ?? 0);
  // Metered braking follows the current axle loads. Overbraking restores
  // the fixed split, so the unloaded wheel can still lock.
  const balance = frontLoaded && rearLoaded && mode !== 'standard'
    ? 1 - ramp(b.brake, axleRules.balanceLimit, 1) : 0;
  const bias = mix(suspension[b.vehicle].brakeBias, load, balance);
  const front = brakeAtAxle(state.front, demand * bias, frontLoaded ? load : 0, frontGrip, lateral, assist.brakeLock);
  const rear = brakeAtAxle(state.rear, demand * (1 - bias), rearLoaded ? 1 - load : 0, rearGrip, lateral, assist.brakeLock);
  return mix(demand, front + rear, assist.gripBlend * clamp(b.speed / 2, 0, 1));
}

/** A relocation discards the old pose immediately. @param {Body} b */
export function clearMotion(b) {
  releaseGrip(b);
  b.frontLift = b.rearLift = b.chairRoll = b.crashTime = b.lean = 0;
}

// A driven rear wheel on loose ground can break away even when the governor
// has cut extra thrust. Counter-steering or lifting closes the slide.
 /** @param {Body} b @param {boolean} loose @param {number} power */
function trailPower(b, loose, power) {
  const throttle = b.throttle * clamp((Math.abs(b.steering) - .27) * 1.65, 0, 1);
  const boost = b.skill === '火箭爆发' ? .83 : (b.powerSlip ?? 0) * 3.6;
  const excess = b.vehicle === 'bike' && !loose ? 0 : clamp(power - .72, 0, .35);
  return throttle * clamp(boost + excess, 0, 1) * (loose ? 1 : .48);
}

/** Preserve the initial response over small bumps. A take-off input saturates
 * at the trim limit, while a fresh input can turn through a complete rotation.
 * @param {number} angle @param {number} active @param {number} held @param {number} step
 * @param {number} limit @param {number} assist @param {number} dt */
function airAngle(angle, active, held, step, limit, assist, dt) {
  if (active) return wrap(angle + active * step);
  if (!held) return wrap(angle * Math.exp(-assist * dt));
  const trim = clamp(angle + held * step, -limit, limit);
  return Math.abs(angle) <= limit ? trim : mix(angle, trim, blend(rules.trimResponse, dt));
}

/** Resolve velocities in the body frame, in metres per second. Flight carries the launch
 * direction independently of the visual attitude and the landing direction.
 * @param {Body} b @param {Step} s */
export function wheelDynamics(b, s) {
  const { dt, velocity: v, rideMode } = s, car = chassis[b.vehicle];
  const assist = rideAssists[rideMode];
  const axle = b.suspension;
  const chair = b.vehicle === 'chair';
  const [back, front] = terrainContactRules.axles[b.vehicle];
  const wheelbase = front - back;
  if (b.crashTime) {
    b.crashTime = b.crashTime <= dt + 1e-9 ? 0 : b.crashTime - dt;
    b.speed = s.previousSpeed * Math.exp(-rules.recoveryDrag * dt);
    const t = clamp((rules.recovery - b.crashTime) / rules.steeringRecovery, 0, 1);
    const rolling = s.grounded ? clamp(b.speed / rules.walkSpeed, 0, 1) : 0;
    const yaw = s.yaw * rolling * t * t * (3 - 2 * t);
    b.yawRate = rolling ? mix(b.yawRate, yaw, blend(car.response, dt)) : 0;
    b.slip = 0;
    b.frontLift = (b.frontLift ?? 0) * Math.exp(-10 * dt);
    b.rearLift = (b.rearLift ?? 0) * Math.exp(-12 * dt);
    if (chair) b.chairRoll = (b.chairRoll ?? 0) * Math.exp(-7 * dt);
    return;
  }
  if (!s.grounded) {
    b.airtime = (b.airtime ?? 0) + dt;
    const authority = clamp((b.airtime - rules.trickDelay) * rules.trickRamp, 0, 1);
    // Ramping up a held key or a touch axis is not a second press. Release
    // each action independently so a turn cannot unlock a held throttle.
    if (!s.gas) b.heldGas = false;
    if (!s.brake) b.heldBrake = false;
    if (Math.sign(s.steer) !== b.heldTurn) b.heldTurn = 0;
    const pitch = Number(Boolean(s.gas && !b.heldGas)) - Number(Boolean(s.brake && !b.heldBrake));
    const trim = Number(Boolean(b.heldGas)) - Number(Boolean(b.heldBrake));
    b.airPitch = airAngle(b.airPitch ?? 0, pitch, trim, authority * rules.airPitch * dt, rules.trimPitch, assist.airReturn, dt);
    b.airYaw = airAngle(b.airYaw ?? 0, b.heldTurn ? 0 : s.steer, b.heldTurn ? s.steer : 0,
      authority * rules.airYaw * dt, rules.trimYaw, assist.airReturn, dt);
    b.lateralSpeed = (b.lateralSpeed ?? 0) * Math.exp(-terrainContactRules.airDrag * dt);
    b.yawRate *= Math.exp(-16 * dt);
    b.gripLoad = 0;
    return;
  }
  const accel = (b.speed - s.previousSpeed) / dt;
  b.accel = mix(b.accel ?? 0, clamp(accel, -15, 13), blend(17, dt));
  const cog = car.cog + assist.gripBlend * ((b.stand ?? 0) * axleRules.standingRise - (b.tuck ?? 0) * axleRules.tuckedDrop);
  const load = clamp(car.front - cog * b.accel / (9.81 * wheelbase), .045, .955);
  b.frontLoad = mix(b.frontLoad ?? car.front, load, blend(12, dt));
  const brakeDemand = b.brake * clamp(v / 2, 0, 1);
  const angle = Math.abs(b.lean);
  const rearPower = b.throttle * Math.max(0, b.accel) / Math.max(3, s.rear);
  const manual = rideMode !== 'standard';
  const transfer = b.frontLoad - car.front;
  const frontScale = clamp(1 + transfer * .48, .72, 1.2);
  const rearScale = clamp(1 - transfer * (manual ? axleRules.loadSensitivity : .8), .6, 1.25);
  // A shared longitudinal/lateral budget on each axle. ABS can only release pressure.
  const frontUse = axle?.front.brakeUse ?? 0, rearUse = axle?.rear.brakeUse ?? 0;
  const speedBlend = assist.gripBlend * clamp(v / 2, 0, 1);
  const assistedLock = clamp((brakeDemand * 9.4 / Math.max(1, s.front) - .86) * 1.6, 0, 1);
  const lock = mix(assistedLock, clamp((Math.max(frontUse, rearUse) - axleRules.lockThreshold) * 2, 0, 1), speedBlend);
  b.brakeLock = mix(b.brakeLock ?? 0, lock * assist.brakeLock, blend(21, dt));
  // A rear lock should not spend the front contact's remaining grip.
  const frontDemand = mix(brakeDemand * (.55 + angle * .45) + b.brakeLock * .16, frontUse, speedBlend);
  const driveSlip = trailPower(b, s.loose, rearPower);
  const rearDemand = mix(brakeDemand * (.43 + b.frontLoad * .29), rearUse, speedBlend) + rearPower * .62 +
    (b.powerSlip ?? 0) + (s.boosting ? .19 * Math.abs(b.steering) : 0);
  const airborneGrip = s.gravity ? 1 - rules.gravityLift : 1;
  const capacity = (/** @type {number} */ longitudinal) => Math.sqrt(Math.max(.10, 1 - longitudinal ** 2));
  b.frontGrip = s.front * frontScale * capacity(frontDemand) * airborneGrip * mix(1, axle?.front.contact ?? 1, speedBlend);
  b.rearGrip = s.rear * rearScale * capacity(rearDemand) * airborneGrip * mix(1, axle?.rear.contact ?? 1, speedBlend);
  const speed = Math.max(2, v);
  const side = b.lateralSpeed ?? 0;
  b.rearSlipAngle = Math.atan2(side + back * b.yawRate, speed);
  b.frontSlipAngle = Math.atan2(side + front * b.yawRate, speed) - Math.atan2(s.yaw * wheelbase, speed);
  const desired = Math.abs(s.yaw) * v;
  const frontExcess = clamp((desired / Math.max(1, b.frontGrip) - .90) * 1.3, 0, 1);
  // Brake torque acts on a lighter rear wheel as the front loads up.
  const brakingSlip = manual ? Math.max(0, transfer) * Math.min(1, rearUse) * axleRules.brakeSlip : 0;
  const rearExcess = clamp(brakingSlip + (desired / Math.max(1, b.rearGrip) - .88) * 1.6 +
    (b.powerSlip ?? 0) + Math.max(0, rearDemand - .91) +
    Math.max(0, Math.abs(b.rearSlipAngle) - Math.abs(Math.atan2(back * b.yawRate, speed)) - .05) * (s.loose ? 1.35 : .5) +
    driveSlip * .32, 0, 1);
  b.frontSlip = mix(b.frontSlip ?? 0, frontExcess, blend(15, dt));
  b.rearSlip = mix(b.rearSlip ?? 0, rearExcess, blend(assist.slipRate, dt));
  const weight = clamp((v - 1.4) / 4.2, 0, 1);
  const overload = clamp(Math.max(0, b.rearSlip - b.frontSlip * .7) + driveSlip, 0, 1) * weight;
  const turn = clamp(s.yaw, -b.frontGrip / speed, b.frontGrip / speed);
  const steerBalance = mix(s.yaw, turn, weight) * (1 - .1 * b.frontSlip + overload * car.slide * assist.yawGain);
  const counter = Math.sign(side) === Math.sign(s.steer);
  const traction = (counter ? 1.45 : 1) * assist.selfAlign;
  const correcting = clamp(side * traction * .20, -.72, .72) * weight;
  const walking = v < .13 && !chair && !s.gas;
  b.pivotTime = walking && s.steer ? (b.pivotTime ?? 0) + dt : 0;
  const pivot = clamp((b.pivotTime - rules.walkDelay) * 5, 0, 1);
  b.footStep = pivot * (.78 + .22 * Math.sin(b.pivotTime * 12));
  const lowYaw = walking ? car.pivot * s.steer * pivot * (.38 + .62 * b.footStep)
    : steerBalance * (chair ? 1 : clamp(v / rules.walkSpeed, 0, 1));
  const split = s.asymmetry * (chair ? .8 : 0) * clamp(v / 3, 0, 1);
  const yaw = lowYaw + correcting + split;
  const response = car.response * (manual ? axleRules.steerResponse : 1);
  b.yawRate = mix(b.yawRate, yaw, blend(response * (1 - .22 * overload), dt));
  if (chair) {
    b.wheelTurn = (b.wheelTurn ?? 0) + b.yawRate * dt;
    b.leftWheelSpeed = b.speed + rules.track * b.yawRate / 2;
    b.rightWheelSpeed = b.speed - rules.track * b.yawRate / 2;
    b.yawRate = (b.leftWheelSpeed - b.rightWheelSpeed) / rules.track;
  }
  // Axle force follows the steering request with finite relaxation. A saturated
  // rear contact produces an outward velocity until re-grip or counter-steering.
  const available = (b.frontGrip * b.frontLoad + b.rearGrip * (1 - b.frontLoad)) * s.wheelLoad;
  const inertia = b.speed * b.yawRate;
  const damp = (s.loose ? assist.loose : assist.damping) * (counter ? 1.55 : 1) *
    (1 - overload * (manual ? axleRules.slidingLoss : .8));
  const steerScrub = clamp(b.frontSlipAngle * Math.sign(s.yaw) * -1, 0, .45);
  // The front contact follows steering before the whole chassis has rotated.
  const demand = manual ? mix(inertia, turn * b.speed, b.frontLoad) : inertia;
  const rearShare = manual ? 1 - b.frontLoad : 1;
  const target = demand * (1 - overload * rearShare * .92 - steerScrub * b.frontSlip * .21) - side * damp;
  const maxForce = available * (1 - .23 * b.rearSlip * rearShare);
  const rearBreakaway = driveSlip * Math.sign(s.yaw) * weight * assist.powerSlide;
  b.lateralForce = mix(b.lateralForce ?? 0, clamp(target, -maxForce, maxForce), blend(car.response * (manual ? axleRules.forceResponse : .89), dt));
  // Grass also resists motion across the tread, including under power.
  const grassDrag = side * s.grass * axleRules.grassResistance;
  const lateral = side + dt * (b.lateralForce - inertia - rearBreakaway - grassDrag);
  const maxSide = v * Math.sin(rules.maxSlide);
  b.lateralSpeed = clamp(lateral, -maxSide, maxSide) * mix(Math.exp(-24 * dt), 1, weight);
  b.slideAngle = Math.atan2(b.lateralSpeed, speed);
  b.gripLoad = Math.abs(inertia) / Math.max(.1, available);
  b.slip = Math.max(b.slip, Math.abs(b.slideAngle), b.rearSlip * .73, b.frontSlip * .72, b.brakeLock);
  b.frontLift = mix(b.frontLift ?? 0, clamp((b.accel + (s.boosting ? 1.4 : 0) * clamp(1 - v / 8, 0, 1) - car.wheelie) * .085, 0, .44), blend(10, dt));
  b.rearLift = mix(b.rearLift ?? 0, clamp((-b.accel - car.stop) * .085, 0, .34), blend(12, dt));
  const roll = chair ? Math.sign(inertia) * clamp((Math.abs(inertia) - 7.2) * .12, 0, .65) : 0;
  b.chairRoll = mix(b.chairRoll ?? 0, roll, blend(7, dt));
  const tipAngle = rideMode === 'pro' && !chair ? rules.proTwoWheelTipAngle : assist.tipAngle;
  const tipping = v > 5 && (Math.abs(b.slideAngle) > tipAngle ||
    (chair && Math.abs(b.chairRoll) > .45 && Math.abs(b.steering) > .9));
  b.tipTimer = tipping ? (b.tipTimer ?? 0) + dt : Math.max(0, (b.tipTimer ?? 0) - dt * 3);
  if (b.tipTimer >= rules.tipTime) recoverImpact(b, rules.slideRetention);
}

/** @param {Body} b @param {number} stability @param {number} impact */
export function settleFlight(b, stability, impact) {
  if (!b.airtime) return;
  const yaw = b.airYaw ?? 0, pitch = b.airPitch ?? 0;
  if (b.airtime > rules.trickDelay && b.speed > 2) {
    const side = b.lateralSpeed ?? 0;
    const error = Math.max(Math.abs(yaw), Math.abs(pitch)) - rules.crashAngle - stability;
    if (error > 0) {
      // The flight path still points forward. A bad landing scrubs speed
      // without steering the camera through the failed trick.
      b.heading = wrap(b.heading + Math.atan2(side, b.speed));
      recoverImpact(b, mix(rules.landingRetention, rules.landingMinRetention, clamp(error / 2, 0, 1)));
    } else {
      b.heading = wrap(b.heading + yaw);
      b.lateralSpeed = side * Math.cos(yaw) - b.speed * Math.sin(yaw);
      b.speed = b.speed * Math.cos(yaw) + side * Math.sin(yaw);
      if (impact > rules.landingSpeed) b.liftVelocity = Math.min(2.4, impact * rules.rebound * (1 - stability));
    }
  }
  endFlight(b);
}
