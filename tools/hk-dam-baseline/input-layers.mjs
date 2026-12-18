// @ts-check
import { clamp } from '../../../FORZERO-6/src/core/math.js';
import { PHYSICS_STEP, STEP_MS } from '../../../FORZERO-6/src/core/clock.js';
import { gamepadControls, touchSteering } from '../../../FORZERO-6/src/data/ride-controls.js';
import { rampKeyboardSteering } from '../../../FORZERO-6/src/ride/control-state.js';

const nz = v => (v === 0 ? 0 : v);

/**
 * Canonical per-step physics snapshot (normalizes -0 to +0 for JSONL round-trip identity).
 * @param {number} tick
 * @param {Record<string, any>} rider
 */
export function serializeRiderStep(tick, rider) {
  const c = rider.terrainContact ?? null;
  return {
    tick,
    t: nz(tick * PHYSICS_STEP),
    position: [nz(rider.position[0]), nz(rider.position[1]), nz(rider.position[2])],
    speed: nz(rider.speed),
    lateralSpeed: nz(rider.lateralSpeed ?? 0),
    heading: nz(rider.heading),
    steering: nz(rider.steering),
    throttle: nz(rider.throttle),
    brake: nz(rider.brake),
    brakeHeldFromMotion: Boolean(rider.brakeHeldFromMotion),
    stationaryBrake: nz(rider.stationaryBrake ?? 0),
    yawRate: nz(rider.yawRate),
    lean: nz(rider.lean),
    slip: nz(rider.slip),
    gripLoad: nz(rider.gripLoad ?? 0),
    dynamicLoad: nz(rider.dynamicLoad ?? 0),
    frontLoad: nz(rider.frontLoad ?? 0),
    rearLoad: nz(rider.rearLoad ?? 0),
    frontSlip: nz(rider.frontSlip ?? 0),
    rearSlip: nz(rider.rearSlip ?? 0),
    slideAngle: nz(rider.slideAngle ?? 0),
    surfaceKind: rider.surfaceKind,
    paved: Boolean(rider.paved),
    wheelMaterials: rider.wheelMaterials ? [...rider.wheelMaterials] : null,
    frontMaterialGrip: nz(rider.frontMaterialGrip ?? 1),
    rearMaterialGrip: nz(rider.rearMaterialGrip ?? 1),
    inPuddle: Boolean(rider.inPuddle),
    puddleDepth: nz(rider.puddleDepth ?? 0),
    hazard: rider.hazard ?? null,
    crashTime: nz(rider.crashTime ?? 0),
    travel: nz(rider.travel),
    terrainContact: c ? {
      front: Boolean(c.front),
      rear: Boolean(c.rear),
      groundedSupport: Boolean(c.groundedSupport),
      overDeck: Boolean(c.overDeck),
      pitch: nz(c.pitch),
      verticalSpeed: nz(c.verticalSpeed),
      offset: nz(c.offset),
      frontGap: nz(c.frontGap),
      rearGap: nz(c.rearGap),
      centerSurface: c.centerSurface,
      frontSurface: c.frontSurface ?? null,
      rearSurface: c.rearSurface ?? null,
      landing: nz(c.landing),
    } : null,
  };
}

export const DRIVE_CODES = new Map([
  ['KeyW', 'gas'], ['ArrowUp', 'gas'],
  ['KeyS', 'brake'], ['ArrowDown', 'brake'],
  ['KeyA', 'left'], ['ArrowLeft', 'left'],
  ['KeyD', 'right'], ['ArrowRight', 'right'],
  ['ShiftLeft', 'sprint'], ['ShiftRight', 'sprint'],
]);

/**
 * Deterministic Layer-A (raw device events) -> Layer-B (per-tick DriveInput) lowering.
 * Mirrors FORZERO-6/src/ui/drive-input.js semantics without DOM or wall-clock dependencies:
 * - Events are ordered by (tMs, seq).
 * - Keyboard steering tracks keyboardAxis transitions with steerSince timestamps and applies
 *   rampKeyboardSteering(keyboardAxis, tMs - steerSince) at each physics step.
 * - Optional gamepad raw axis/trigger events apply gamepadControls deadZone and triggerThreshold.
 * - brakePress increments on each false -> true rising edge of input.brake.
 *
 * @param {{
 *   stepMs?: number,
 *   events: Array<{
 *     seq?: number,
 *     tMs: number,
 *     type: 'key_down' | 'key_up' | 'gamepad',
 *     code?: string,
 *     axis?: number,
 *     gasTrigger?: number,
 *     brakeTrigger?: number,
 *     sprint?: boolean,
 *   }>
 * }} deviceLog
 * @param {number} totalTicks
 */
export function lowerDeviceEventsToDriveInputs(deviceLog, totalTicks) {
  const stepMs = deviceLog.stepMs ?? STEP_MS;
  const events = deviceLog.events
    .map((e, idx) => ({ ...e, seq: e.seq ?? idx }))
    .sort((a, b) => (a.tMs - b.tMs) || (a.seq - b.seq));

  const keys = new Set();
  let pad = { steering: 0, gas: 0, brake: 0, sprint: false };
  let keyboardAxis = 0;
  let steerSince = 0;
  let brakePress = 0;
  let braking = false;
  let eventIdx = 0;

  function applyEvent(ev) {
    if (ev.type === 'key_down') {
      if (!ev.code || !DRIVE_CODES.has(ev.code)) {
        throw new Error(`Unsupported key code in device event: ${ev.code}`);
      }
      keys.add(ev.code);
    } else if (ev.type === 'key_up') {
      if (!ev.code || !DRIVE_CODES.has(ev.code)) {
        throw new Error(`Unsupported key code in device event: ${ev.code}`);
      }
      keys.delete(ev.code);
    } else if (ev.type === 'gamepad') {
      const raw = ev.axis ?? 0;
      const dead = gamepadControls.deadZone;
      const threshold = gamepadControls.triggerThreshold;
      const gas = ev.gasTrigger ?? 0;
      const brake = ev.brakeTrigger ?? 0;
      pad = {
        steering: Math.sign(raw) * clamp((Math.abs(raw) - dead) / (1 - dead), 0, 1),
        brake: brake > threshold ? clamp(brake, 0, 1) : 0,
        gas: gas > threshold ? clamp(gas, 0, 1) : 0,
        sprint: Boolean(ev.sprint),
      };
    } else {
      throw new Error(`Unsupported device event type: ${ev.type}`);
    }

    const actions = new Set(Array.from(keys, code => DRIVE_CODES.get(code)));
    const axis = Number(actions.has('right')) - Number(actions.has('left'));
    if (axis !== keyboardAxis) {
      keyboardAxis = axis;
      steerSince = ev.tMs;
    }

    const digitalBrake = actions.has('brake');
    const brakePressure = digitalBrake ? 1 : pad.brake;
    const nowBraking = brakePressure > 0;
    if (nowBraking && !braking) brakePress++;
    braking = nowBraking;
  }

  /** @type {Array<{
   *   tick: number, tMs: number,
   *   gas: boolean, gasPressure: number,
   *   brake: boolean, brakePressure: number, digitalBrake: boolean,
   *   steering: number, left: boolean, right: boolean,
   *   sprint: boolean, brakePress: number
   * }>} */
  const inputs = [];

  for (let tick = 0; tick < totalTicks; tick++) {
    const tMs = tick * stepMs;
    while (eventIdx < events.length && events[eventIdx].tMs <= tMs + 1e-9) {
      applyEvent(events[eventIdx]);
      eventIdx++;
    }
    const actions = new Set(Array.from(keys, code => DRIVE_CODES.get(code)));
    const sprint = actions.has('sprint') || pad.sprint;
    const digitalBrake = actions.has('brake');
    const brakePressure = digitalBrake ? 1 : pad.brake;
    const gasPressure = actions.has('gas') || (sprint && !brakePressure) ? 1 : pad.gas;
    const kbSteer = rampKeyboardSteering(keyboardAxis, Math.max(0, tMs - steerSince));
    const steering = clamp(pad.steering + kbSteer, -1, 1);

    inputs.push({
      tick,
      tMs,
      gas: gasPressure > 0,
      gasPressure,
      brake: brakePressure > 0,
      brakePressure,
      digitalBrake,
      steering,
      left: steering < 0,
      right: steering > 0,
      sprint,
      brakePress,
    });
  }

  return inputs;
}

export { touchSteering };
