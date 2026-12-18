// @ts-check
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import '../../../FORZERO-6/src/world/bundled-maps.js';
import { COUNTDOWN_TICKS, PHYSICS_STEP, STEP_MS } from '../../../FORZERO-6/src/core/clock.js';
import { clamp, subtract } from '../../../FORZERO-6/src/core/math.js';
import { setActiveCampus } from '../../../FORZERO-6/src/core/state.js';
import {
  axleRules,
  chassis,
  contactMaterials,
  rideAssists,
  suspension,
  traction,
} from '../../../FORZERO-6/src/data/dynamics.js';
import {
  brakingControls,
  corneringPhysics,
  gamepadControls,
  keyboardSteering,
  RIDE_RULES_REVISION,
  rideFeedback,
  touchPedals,
  touchSteering,
  vehicleHandling,
  wallSlidePhysics,
} from '../../../FORZERO-6/src/data/ride-controls.js';
import {
  grassSlowdownScale,
  surfacePhysics,
  terrainContactRules,
  terrainStepRules,
  uphillSpeedScale,
  windPhysics,
} from '../../../FORZERO-6/src/data/surfaces.js';
import { skillPhysics } from '../../../FORZERO-6/src/data/vehicle-skills.js';
import { rideWeather } from '../../../FORZERO-6/src/data/weather.js';
import { buildBike, stockBike } from '../../../FORZERO-6/src/ride/vehicles.js';
import { createRideSimulation } from '../../../FORZERO-6/src/simulation/ride.js';
import { along, courseFrame } from '../../../FORZERO-6/src/world/geometry.js';
import { createRideEnvironment } from '../../../FORZERO-6/src/world/ride-environment.js';
import { buildRidingScene, coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { captureSimulationWorld } from '../../../FORZERO-6/src/world/simulation-world.js';
import { hkSections } from '../../../FORZERO-6/lab/hong-kong.js';

import { lowerDeviceEventsToDriveInputs, serializeRiderStep } from './input-layers.mjs';

const REPO_ROOT = resolve(import.meta.dirname, '../..');
const FORZERO6_ROOT = resolve(REPO_ROOT, '../FORZERO-6');
const OUT_DIR = resolve(REPO_ROOT, 'baselines/hk-dam-r5');

const HASHED_SOURCE_FILES = [
  'src/core/clock.js',
  'src/data/ride-controls.js',
  'src/data/dynamics.js',
  'src/data/vehicles.js',
  'src/data/parts.js',
  'src/data/surfaces.js',
  'src/data/weather.js',
  'src/data/vehicle-skills.js',
  'src/ride/vehicles.js',
  'src/ride/control-state.js',
  'src/ride/physics.js',
  'src/ride/dynamics.js',
  'src/ride/terrain-contact.js',
  'src/ride/wheel-contact.js',
  'src/simulation/step.js',
  'src/simulation/ride.js',
  'src/world/query.js',
  'src/world/maps/packs/tai-tam-tuk.json',
];

function cloneValue(v) {
  if (v === null || v === undefined || typeof v !== 'object') return v;
  if (Array.isArray(v)) return v.map(cloneValue);
  if (v.id && v.campus && v.path && v.gates) {
    return { _eventRef: true, id: v.id, campus: v.campus, mapRevision: v.mapRevision ?? null };
  }
  const out = {};
  for (const [k, val] of Object.entries(v)) {
    out[k] = cloneValue(val);
  }
  return out;
}

/**
 * Wraps world.query in a read-only recording proxy without changing return values or side effects.
 * @param {ReturnType<typeof captureSimulationWorld>['query']} baseQuery
 */
function createRecordingQuery(baseQuery) {
  let currentTick = -1;
  /** @type {Map<number, Array<{ fn: string, args: unknown[], ret: unknown }>>} */
  const callsByTick = new Map();

  function record(fn, args, ret) {
    let bucket = callsByTick.get(currentTick);
    if (!bucket) {
      bucket = [];
      callsByTick.set(currentTick, bucket);
    }
    bucket.push({ fn, args: args.map(cloneValue), ret: cloneValue(ret) });
  }

  const wrapped = {};
  for (const [key, val] of Object.entries(baseQuery)) {
    if (typeof val === 'function') {
      wrapped[key] = (...args) => {
        const ret = val(...args);
        record(key, args, ret);
        return ret;
      };
    } else {
      wrapped[key] = val;
    }
  }

  return {
    query: wrapped,
    setTick(tick) { currentTick = tick; },
    getCalls(tick) { return callsByTick.get(tick) ?? []; },
  };
}

async function collectProvenance() {
  const git = (...args) => execFileSync('git', args, { cwd: FORZERO6_ROOT, encoding: 'utf8' }).trim();
  const commit = git('rev-parse', 'HEAD');
  const branch = git('rev-parse', '--abbrev-ref', 'HEAD');
  const porcelain = git('status', '--porcelain');
  const dirtyFiles = porcelain ? porcelain.split(/\r?\n/).filter(Boolean) : [];
  const fileHashes = {};
  for (const rel of HASHED_SOURCE_FILES) {
    const buf = await readFile(join(FORZERO6_ROOT, rel));
    fileHashes[rel] = createHash('sha256').update(buf).digest('hex');
  }
  return {
    forzero6Root: '../FORZERO-6',
    gitBranch: branch,
    gitCommit: commit,
    dirtyWorktreeCount: dirtyFiles.length,
    dirtyFilesSampleNote: 'FORZERO-6 has uncommitted 6.0.5+ working-tree changes; exact fileHashes below uniquely identify the referenced source state.',
    fileHashes,
  };
}

function buildStandardEvents(world, event) {
  const prefs = { rideMode: 'standard', traffic: 'off', windSpeed: 0, collision: true };
  const simDay = createRideSimulation({
    world, event, vehicle: 'bike', parts: {},
    environment: createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather: 'day' }),
  });
  const simRain = createRideSimulation({
    world, event, vehicle: 'bike', parts: {},
    environment: createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather: 'rain' }),
  });
  const path = event.path;
  let index = 0;
  const events = [{ seq: 0, tMs: 0, type: 'key_down', code: 'KeyW', note: 'Launch from dam west spawn' }];
  let seq = 1;
  let activeKey = null;
  let gasOn = true;
  let brakeOn = false;
  let lastBrakeEvent = null;
  let steerReleaseTick = -1;
  let nextSteerTick = 220;
  let stopStartTick = null;

  for (let tick = 0; tick < 3600; tick++) {
    const tMs = Math.round(tick * 1000 / 120);
    const r = simRain.rider;
    const p = [
      (simDay.rider.position[0] + simRain.rider.position[0]) * 0.5,
      0,
      (simDay.rider.position[2] + simRain.rider.position[2]) * 0.5,
    ];
    const hAvg = Math.atan2(
      Math.sin(simDay.rider.heading) + Math.sin(simRain.rider.heading),
      Math.cos(simDay.rider.heading) + Math.cos(simRain.rider.heading)
    );
    let closest = Infinity;
    for (let i = Math.max(0, index - 7); i < Math.min(path.rows.length, index + 76); i++) {
      const q = path.rows[i].p;
      const d2 = (p[0] - q[0]) ** 2 + (p[2] - q[2]) ** 2;
      if (d2 < closest) { closest = d2; index = i; }
    }
    const progress = path.rows[index].distance;

    if (activeKey && tick >= steerReleaseTick) {
      events.push({ seq: seq++, tMs, type: 'key_up', code: activeKey });
      activeKey = null;
    }

    if (progress >= 170 && stopStartTick === null) {
      stopStartTick = tick;
      if (gasOn) { events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyW' }); gasOn = false; }
      if (!brakeOn) {
        lastBrakeEvent = { seq: seq++, tMs, type: 'key_down', code: 'KeyS' };
        events.push(lastBrakeEvent);
        brakeOn = true;
      }
      if (lastBrakeEvent) lastBrakeEvent.note = 'Brake to full stop after bend exit';
      if (activeKey) { events.push({ seq: seq++, tMs, type: 'key_up', code: activeKey }); activeKey = null; }
    }

    if (stopStartTick !== null) {
      if (simDay.rider.speed === 0 && simRain.rider.speed === 0 && brakeOn) {
        events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyS' });
        brakeOn = false;
        const uStart = tMs + 250;
        events.push({ seq: seq++, tMs: uStart, type: 'key_down', code: 'KeyW', note: 'Start U-turn (~180 deg left)' });
        events.push({ seq: seq++, tMs: uStart + 20, type: 'key_down', code: 'KeyA' });
        events.push({ seq: seq++, tMs: uStart + 520, type: 'key_up', code: 'KeyW' });
        events.push({ seq: seq++, tMs: uStart + 1150, type: 'key_down', code: 'KeyW' });
        events.push({ seq: seq++, tMs: uStart + 1500, type: 'key_up', code: 'KeyW' });
        events.push({ seq: seq++, tMs: uStart + 2120, type: 'key_up', code: 'KeyA' });
        events.push({ seq: seq++, tMs: uStart + 2220, type: 'key_down', code: 'KeyW', note: 'Ride back along road after U-turn' });
        events.push({ seq: seq++, tMs: uStart + 2920, type: 'key_up', code: 'KeyW' });
        break;
      }
    } else {
      const speedCap = (progress >= 88 && progress <= 145) ? 7.8 : (progress > 145 ? 8.4 : 12.0);
      if (r.speed > speedCap && !brakeOn) {
        if (gasOn) { events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyW' }); gasOn = false; }
        lastBrakeEvent = { seq: seq++, tMs, type: 'key_down', code: 'KeyS' };
        events.push(lastBrakeEvent);
        brakeOn = true;
      } else if (brakeOn && r.speed <= speedCap - 0.8) {
        events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyS' });
        brakeOn = false;
        if (!gasOn) { events.push({ seq: seq++, tMs, type: 'key_down', code: 'KeyW' }); gasOn = true; }
      }

      if (!activeKey && tick >= nextSteerTick) {
        const fwd = along(path, Math.min(event.length, progress + 6.5));
        const target = subtract(fwd, p);
        let delta = Math.atan2(target[2], target[0]) - hAvg;
        delta = Math.atan2(Math.sin(delta), Math.cos(delta));
        if (Math.abs(delta) > 0.04) {
          const code = delta > 0 ? 'KeyD' : 'KeyA';
          const holdMs = Math.min(440, Math.max(95, Math.round(Math.abs(delta) * 720)));
          events.push({ seq: seq++, tMs, type: 'key_down', code });
          activeKey = code;
          steerReleaseTick = tick + Math.round(holdMs * 120 / 1000);
          nextSteerTick = steerReleaseTick + 32;
        }
      }
    }

    const curInputs = lowerDeviceEventsToDriveInputs({ events }, tick + 1);
    simDay.step(curInputs[tick]);
    simRain.step(curInputs[tick]);
  }

  const endMs = events.at(-1).tMs + 300;
  const totalTicks = Math.ceil(endMs * 120 / 1000);
  return {
    schema: 'forzero-device-events-v1',
    source: 'scripted',
    rideMode: 'standard',
    tickHz: 120,
    stepMs: STEP_MS,
    deadzoneApplied: false,
    keyboardRampApplied: false,
    brakePressureFilterApplied: false,
    totalTicks,
    note: 'Scripted keyboard timeline on Hong Kong Tai Tam dam & tai-tam-corniche bend (launch -> corner -> brake_to_stop -> u_turn).',
    events,
  };
}

function buildAdvancedEvents(world, event) {
  const prefs = { rideMode: 'advanced', traffic: 'off', windSpeed: 0, collision: true };
  const simDay = createRideSimulation({
    world, event, vehicle: 'bike', parts: {},
    environment: createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather: 'day' }),
  });
  const simRain = createRideSimulation({
    world, event, vehicle: 'bike', parts: {},
    environment: createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather: 'rain' }),
  });
  const path = event.path;
  let index = 0;
  const events = [{ seq: 0, tMs: 0, type: 'key_down', code: 'KeyW', note: 'Launch in advanced mode' }];
  let seq = 1;
  let activeKey = null;
  let gasOn = true;
  let brakeOn = false;
  let steerReleaseTick = -1;
  let nextSteerTick = 220;
  let stopStartTick = null;
  let endMs = 18000;

  for (let tick = 0; tick < 2600; tick++) {
    const tMs = Math.round(tick * 1000 / 120);
    const r = simRain.rider;
    const p = [
      (simDay.rider.position[0] + simRain.rider.position[0]) * 0.5,
      0,
      (simDay.rider.position[2] + simRain.rider.position[2]) * 0.5,
    ];
    const hAvg = Math.atan2(
      Math.sin(simDay.rider.heading) + Math.sin(simRain.rider.heading),
      Math.cos(simDay.rider.heading) + Math.cos(simRain.rider.heading)
    );
    let closest = Infinity;
    for (let i = Math.max(0, index - 7); i < Math.min(path.rows.length, index + 76); i++) {
      const q = path.rows[i].p;
      const d2 = (p[0] - q[0]) ** 2 + (p[2] - q[2]) ** 2;
      if (d2 < closest) { closest = d2; index = i; }
    }
    const progress = path.rows[index].distance;

    if (activeKey && tick >= steerReleaseTick) {
      events.push({ seq: seq++, tMs, type: 'key_up', code: activeKey });
      activeKey = null;
    }

    if (progress >= 145 && stopStartTick === null) {
      stopStartTick = tick;
      if (gasOn) { events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyW' }); gasOn = false; }
      if (!brakeOn) { events.push({ seq: seq++, tMs, type: 'key_down', code: 'KeyS', note: 'Digital brake to stop in advanced mode' }); brakeOn = true; }
      if (activeKey) { events.push({ seq: seq++, tMs, type: 'key_up', code: activeKey }); activeKey = null; }
    }

    if (stopStartTick !== null) {
      if (simDay.rider.speed === 0 && simRain.rider.speed === 0 && brakeOn) {
        endMs = tMs;
        break;
      }
    } else {
      const speedCap = progress >= 85 ? 7.6 : 12.0;
      if (r.speed > speedCap && !brakeOn) {
        if (gasOn) { events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyW' }); gasOn = false; }
        events.push({ seq: seq++, tMs, type: 'key_down', code: 'KeyS' });
        brakeOn = true;
      } else if (brakeOn && r.speed <= speedCap - 0.8) {
        events.push({ seq: seq++, tMs, type: 'key_up', code: 'KeyS' });
        brakeOn = false;
        if (!gasOn) { events.push({ seq: seq++, tMs, type: 'key_down', code: 'KeyW' }); gasOn = true; }
      }

      if (!activeKey && tick >= nextSteerTick) {
        const fwd = along(path, Math.min(event.length, progress + 6.5));
        const target = subtract(fwd, p);
        let delta = Math.atan2(target[2], target[0]) - hAvg;
        delta = Math.atan2(Math.sin(delta), Math.cos(delta));
        if (Math.abs(delta) > 0.04) {
          const code = delta > 0 ? 'KeyD' : 'KeyA';
          const holdMs = Math.min(400, Math.max(90, Math.round(Math.abs(delta) * 650)));
          events.push({ seq: seq++, tMs, type: 'key_down', code });
          activeKey = code;
          steerReleaseTick = tick + Math.round(holdMs * 120 / 1000);
          nextSteerTick = steerReleaseTick + 32;
        }
      }
    }

    const curInputs = lowerDeviceEventsToDriveInputs({ events }, tick + 1);
    simDay.step(curInputs[tick]);
    simRain.step(curInputs[tick]);
  }

  const totalTicks = Math.ceil(endMs * 120 / 1000) + 1;
  return {
    schema: 'forzero-device-events-v1',
    source: 'scripted',
    rideMode: 'advanced',
    tickHz: 120,
    stepMs: STEP_MS,
    deadzoneApplied: false,
    keyboardRampApplied: false,
    brakePressureFilterApplied: false,
    totalTicks,
    note: 'Scripted advanced-mode keyboard timeline exercising digitalBrake ramp & axleBraking through damEast corner and full stop.',
    events,
  };
}

function runScenario({ world, event, rideMode, weather, inputs }) {
  const prefs = { rideMode, traffic: 'off', windSpeed: 0, collision: true };
  const environment = createRideEnvironment({ campus: event.campus, id: event.id }, prefs, null, null, { weather });

  // Run 1: raw world (unproxied)
  const simRaw = createRideSimulation({ world, event, vehicle: 'bike', parts: {}, environment });
  const rawTrace = [];
  for (let i = 0; i < inputs.length; i++) {
    simRaw.step(inputs[i]);
    rawTrace.push(serializeRiderStep(i, simRaw.rider));
  }

  // Run 2: proxied world.query to capture exact query stream
  const recorder = createRecordingQuery(world.query);
  const proxiedWorld = Object.freeze({ query: recorder.query, actors: world.actors });
  recorder.setTick(-1);
  const simProxied = createRideSimulation({ world: proxiedWorld, event, vehicle: 'bike', parts: {}, environment });
  const queryLogs = [{ tick: -1, calls: recorder.getCalls(-1) }];
  const proxiedTrace = [];
  for (let i = 0; i < inputs.length; i++) {
    recorder.setTick(i);
    simProxied.step(inputs[i]);
    proxiedTrace.push(serializeRiderStep(i, simProxied.rider));
    queryLogs.push({ tick: i, calls: recorder.getCalls(i) });
  }

  assert.deepEqual(proxiedTrace, rawTrace, `Query recording proxy altered simulation for ${rideMode}/${weather}`);
  return { trace: rawTrace, queryLogs };
}

function analyzeStandardTrace(trace, weather) {
  let maxSpeed = 0;
  let minCornerSpeed = Infinity;
  let peakSlip = 0;
  let offroadTicks = 0;
  let puddleTicks = 0;
  let hazardTicks = 0;
  let crashTicks = 0;
  let stopTick = null;
  let stopHeading = null;
  let bendEntryTick = null;
  let bendApexTick = null;
  let bendExitTick = null;
  let damExitTick = null;

  for (const row of trace) {
    if (row.speed > maxSpeed) maxSpeed = row.speed;
    if (row.slip > peakSlip) peakSlip = row.slip;
    if (row.surfaceKind !== 'paved') offroadTicks++;
    if (row.inPuddle) puddleTicks++;
    if (row.hazard !== null) hazardTicks++;
    if (row.crashTime > 0) crashTicks++;

    if (damExitTick === null && row.position[0] >= 28.8) damExitTick = row.tick;
    if (bendEntryTick === null && row.position[0] >= 44.0) bendEntryTick = row.tick;
    if (bendApexTick === null && row.position[2] >= 170.0) bendApexTick = row.tick;
    if (bendExitTick === null && row.position[2] >= 186.0) bendExitTick = row.tick;

    if (bendEntryTick !== null && row.tick <= 2400 && row.speed < minCornerSpeed) {
      minCornerSpeed = row.speed;
    }
    if (row.tick >= 2300 && row.tick <= 2800 && row.speed === 0 && stopTick === null) {
      stopTick = row.tick;
      stopHeading = row.heading;
    }
  }

  const endRow = trace.at(-1);
  const uturnDeltaRad = stopHeading === null ? 0 : Math.atan2(
    Math.sin(endRow.heading - stopHeading),
    Math.cos(endRow.heading - stopHeading)
  );

  return {
    weather,
    totalTicks: trace.length,
    durationSec: +(trace.length * PHYSICS_STEP).toFixed(4),
    maxSpeed,
    minCornerSpeed,
    peakSlip,
    offroadTicks,
    puddleTicks,
    hazardTicks,
    crashTicks,
    damExitTick,
    bendEntryTick,
    bendApexTick,
    bendExitTick,
    stopTick,
    stopHeadingRad: stopHeading,
    uturnDeltaRad,
    uturnDeltaDeg: +(uturnDeltaRad * 180 / Math.PI).toFixed(2),
    finalPosition: endRow.position,
    finalSpeed: endRow.speed,
    finalHeadingRad: endRow.heading,
    finalTravel: endRow.travel,
  };
}

function toJsonl(rows) {
  return rows.map(r => JSON.stringify(r)).join('\n') + '\n';
}

async function main() {
  await mkdir(OUT_DIR, { recursive: true });
  const provenance = await collectProvenance();

  const campus = 'tai-tam-tuk';
  const section = hkSections.dam;
  const event = coursesByCampus[campus].find(e => e.id === section.course);
  assert.ok(event, `Missing course ${section.course}`);
  assert.equal(event.mapRevision, '5', 'Expected Hong Kong map revision 5');
  assert.equal(RIDE_RULES_REVISION, 'ride-controls-v8', 'Expected ride-controls-v8');

  setActiveCampus(campus);
  buildRidingScene(campus);
  const world = captureSimulationWorld(campus, event.mapRevision);

  const builtBike = buildBike();
  assert.deepEqual(builtBike, stockBike, 'buildBike() default must match stockBike');

  const paramsPayload = {
    schema: 'forzero-params-v1',
    provenance: {
      gitCommit: provenance.gitCommit,
      rideRulesRevision: RIDE_RULES_REVISION,
      campus,
      courseId: event.id,
      mapRevision: event.mapRevision,
    },
    clock: { PHYSICS_STEP, STEP_MS, COUNTDOWN_TICKS },
    course: {
      id: event.id,
      name: event.name,
      campus,
      mapRevision: event.mapRevision,
      spawn: event.spawn,
      heading: event.heading,
      length: event.length,
      startDistance: section.start,
    },
    stockBike,
    builtDefaultBike: builtBike,
    controls: {
      RIDE_RULES_REVISION,
      vehicleHandling,
      corneringPhysics,
      brakingControls,
      wallSlidePhysics,
      keyboardSteering,
      touchSteering,
      touchPedals,
      gamepadControls,
      rideFeedback,
    },
    dynamics: {
      chassis,
      suspension,
      rideAssists,
      axleRules,
      traction,
      contactMaterials,
    },
    surfaces: {
      surfacePhysics,
      terrainStepRules,
      terrainContactRules,
      windPhysics,
      derivedChecks: {
        uphillGrade08Scale1: uphillSpeedScale(0.08, 1),
        grassSlowdown12m5m: grassSlowdownScale(12, 5),
      },
    },
    skillPhysics,
    weather: rideWeather,
  };
  await writeFile(join(OUT_DIR, 'params.json'), JSON.stringify(paramsPayload, null, 2) + '\n');

  // 1. Standard maneuver
  const standardEvents = buildStandardEvents(world, event);
  const standardInputs = lowerDeviceEventsToDriveInputs(standardEvents, standardEvents.totalTicks);
  await writeFile(join(OUT_DIR, 'device_events.json'), JSON.stringify(standardEvents, null, 2) + '\n');
  await writeFile(join(OUT_DIR, 'drive_inputs.jsonl'), toJsonl(standardInputs));

  const stdDay = runScenario({ world, event, rideMode: 'standard', weather: 'day', inputs: standardInputs });
  const stdRain = runScenario({ world, event, rideMode: 'standard', weather: 'rain', inputs: standardInputs });

  await writeFile(join(OUT_DIR, 'trace-standard-day.jsonl'), toJsonl(stdDay.trace));
  await writeFile(join(OUT_DIR, 'queries-standard-day.jsonl'), toJsonl(stdDay.queryLogs));
  await writeFile(join(OUT_DIR, 'trace-standard-rain.jsonl'), toJsonl(stdRain.trace));
  await writeFile(join(OUT_DIR, 'queries-standard-rain.jsonl'), toJsonl(stdRain.queryLogs));

  const stdDaySummary = analyzeStandardTrace(stdDay.trace, 'day');
  const stdRainSummary = analyzeStandardTrace(stdRain.trace, 'rain');

  for (const s of [stdDaySummary, stdRainSummary]) {
    assert.equal(s.offroadTicks, 0, `${s.weather} drifted off paved road`);
    assert.equal(s.hazardTicks, 0, `${s.weather} triggered hazard`);
    assert.equal(s.crashTicks, 0, `${s.weather} triggered crash`);
    assert.ok(s.maxSpeed > 8, `${s.weather} did not reach > 8 m/s`);
    assert.ok(s.stopTick !== null, `${s.weather} did not reach zero speed during brake_to_stop`);
    assert.ok(Math.abs(s.uturnDeltaRad) >= 2.95, `${s.weather} U-turn rotation too small: ${s.uturnDeltaDeg} deg`);
  }

  // 2. Advanced maneuver (digitalBrake + axleBraking)
  const advEvents = buildAdvancedEvents(world, event);
  const advInputs = lowerDeviceEventsToDriveInputs(advEvents, advEvents.totalTicks);
  await writeFile(join(OUT_DIR, 'device_events-advanced.json'), JSON.stringify(advEvents, null, 2) + '\n');
  await writeFile(join(OUT_DIR, 'drive_inputs-advanced.jsonl'), toJsonl(advInputs));

  const advDay = runScenario({ world, event, rideMode: 'advanced', weather: 'day', inputs: advInputs });
  const advRain = runScenario({ world, event, rideMode: 'advanced', weather: 'rain', inputs: advInputs });

  await writeFile(join(OUT_DIR, 'trace-advanced-day.jsonl'), toJsonl(advDay.trace));
  await writeFile(join(OUT_DIR, 'queries-advanced-day.jsonl'), toJsonl(advDay.queryLogs));
  await writeFile(join(OUT_DIR, 'trace-advanced-rain.jsonl'), toJsonl(advRain.trace));
  await writeFile(join(OUT_DIR, 'queries-advanced-rain.jsonl'), toJsonl(advRain.queryLogs));

  for (const [label, tr] of [['advanced-day', advDay.trace], ['advanced-rain', advRain.trace]]) {
    const offroad = tr.filter(r => r.surfaceKind !== 'paved').length;
    const hazards = tr.filter(r => r.hazard !== null).length;
    const crashes = tr.filter(r => r.crashTime > 0).length;
    assert.equal(offroad, 0, `${label} drifted off paved road`);
    assert.equal(hazards, 0, `${label} triggered hazard`);
    assert.equal(crashes, 0, `${label} triggered crash`);
    assert.equal(tr.at(-1).speed, 0, `${label} did not stop cleanly`);
  }

  // Landmarks along the dam & bend
  const landmarks = {
    spawn: { s: 0, p: event.spawn, heading: event.heading },
    damEast: { s: 100, p: courseFrame(event.path, 100).p },
    bendEntry: { tick: stdDaySummary.bendEntryTick, p: stdDay.trace[stdDaySummary.bendEntryTick].position },
    bendApex: { tick: stdDaySummary.bendApexTick, p: stdDay.trace[stdDaySummary.bendApexTick].position },
    bendExit: { tick: stdDaySummary.bendExitTick, p: stdDay.trace[stdDaySummary.bendExitTick].position },
    brakeStopDay: { tick: stdDaySummary.stopTick, p: stdDay.trace[stdDaySummary.stopTick].position },
    brakeStopRain: { tick: stdRainSummary.stopTick, p: stdRain.trace[stdRainSummary.stopTick].position },
  };

  const finalPosDelta = Math.hypot(
    stdDaySummary.finalPosition[0] - stdRainSummary.finalPosition[0],
    stdDaySummary.finalPosition[1] - stdRainSummary.finalPosition[1],
    stdDaySummary.finalPosition[2] - stdRainSummary.finalPosition[2]
  );

  const brakeStopEvent = standardEvents.events.find(e => e.note?.startsWith('Brake to full stop'));
  const uturnEvent = standardEvents.events.find(e => e.note?.startsWith('Start U-turn'));
  assert.ok(brakeStopEvent && uturnEvent, 'Expected brake_to_stop and u_turn marker events');
  const brakeStartTick = Math.ceil(brakeStopEvent.tMs / STEP_MS);
  const uturnStartTick = Math.ceil(uturnEvent.tMs / STEP_MS);

  const manifest = {
    schema: 'forzero-hk-dam-baseline-v1',
    createdAt: new Date().toISOString(),
    provenance,
    reference: {
      campus,
      courseId: event.id,
      courseName: event.name,
      mapRevision: event.mapRevision,
      section: section.label,
      startDistance: section.start,
      vehicle: 'bike',
      parts: {},
      rideRulesRevision: RIDE_RULES_REVISION,
      physicsStepSec: PHYSICS_STEP,
      stepMs: STEP_MS,
      environment: {
        traffic: 'off',
        windSpeed: 0,
        collision: true,
        weathers: ['day', 'rain'],
      },
    },
    inputLayerSpec: {
      layerA: 'device_events.json / device_events-advanced.json (time zero at simulation start tMs=0, deterministic ordering by tMs then seq, deadzoneApplied=false, keyboardRampApplied=false, brakePressureFilterApplied=false)',
      layerB: 'drive_inputs.jsonl / drive_inputs-advanced.jsonl (120 Hz sampled DriveInput, deadzoneApplied=true, keyboardRampApplied=true, brakePressureFilterApplied=false; brakePress counter increments on false->true rising edge)',
    },
    queryRecordingNotes: [
      'world.query calls are logged per tick (tick -1 = makeCyclist initialization).',
      'rainPuddleAt(campus, x, z, weather.rain) in FORZERO-6/src/world/environment.js is pure campus course-station math outside world.query and must be replicated separately in P0.',
    ],
    queryCapabilities: Object.keys(world.query).filter(k => typeof world.query[k] === 'function'),
    landmarks,
    segmentsStandard: {
      launch: { startTick: 0, endTick: stdDaySummary.damExitTick },
      corner: { startTick: stdDaySummary.bendEntryTick, endTick: stdDaySummary.bendExitTick },
      brake_to_stop: { startTick: brakeStartTick, endTickDay: stdDaySummary.stopTick, endTickRain: stdRainSummary.stopTick },
      u_turn: { startTick: uturnStartTick, endTick: stdDaySummary.totalTicks - 1 },
    },
    summaries: {
      standardDay: stdDaySummary,
      standardRain: stdRainSummary,
      dryVsRainComparison: {
        peakSlipDelta: +(stdRainSummary.peakSlip - stdDaySummary.peakSlip).toFixed(4),
        stopTickDelta: stdRainSummary.stopTick - stdDaySummary.stopTick,
        finalPositionDeltaMeters: +finalPosDelta.toFixed(4),
      },
      advancedDay: {
        totalTicks: advDay.trace.length,
        maxSpeed: Math.max(...advDay.trace.map(r => r.speed)),
        peakSlip: Math.max(...advDay.trace.map(r => r.slip)),
        finalSpeed: advDay.trace.at(-1).speed,
      },
      advancedRain: {
        totalTicks: advRain.trace.length,
        maxSpeed: Math.max(...advRain.trace.map(r => r.speed)),
        peakSlip: Math.max(...advRain.trace.map(r => r.slip)),
        finalSpeed: advRain.trace.at(-1).speed,
      },
    },
    unverifiedItems: [
      'Human-operated real input trace on Hong Kong dam (current baseline uses scripted deterministic Layer-A keyboard events)',
      'P0 C++ headless replay parity against this baseline',
      'Real Windows GPU / iOS / Android hardware rendering and frame-pacing parity',
    ],
  };

  await writeFile(join(OUT_DIR, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');

  console.log('Exported baseline to', OUT_DIR);
  console.log('standard day :', { maxSpeed: +stdDaySummary.maxSpeed.toFixed(2), peakSlip: +stdDaySummary.peakSlip.toFixed(4), stopTick: stdDaySummary.stopTick, uturnDeg: stdDaySummary.uturnDeltaDeg, offroad: stdDaySummary.offroadTicks });
  console.log('standard rain:', { maxSpeed: +stdRainSummary.maxSpeed.toFixed(2), peakSlip: +stdRainSummary.peakSlip.toFixed(4), stopTick: stdRainSummary.stopTick, uturnDeg: stdRainSummary.uturnDeltaDeg, offroad: stdRainSummary.offroadTicks });
  console.log('advanced day/rain ticks:', advDay.trace.length, 'final speeds:', advDay.trace.at(-1).speed, advRain.trace.at(-1).speed);
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
