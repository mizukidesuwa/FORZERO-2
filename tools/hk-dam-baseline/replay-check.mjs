// @ts-check
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import '../../../FORZERO-6/src/world/bundled-maps.js';
import { PHYSICS_STEP } from '../../../FORZERO-6/src/core/clock.js';
import { setActiveCampus } from '../../../FORZERO-6/src/core/state.js';
import { createRideSimulation } from '../../../FORZERO-6/src/simulation/ride.js';
import { createRideEnvironment } from '../../../FORZERO-6/src/world/ride-environment.js';
import { buildRidingScene, coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { captureSimulationWorld } from '../../../FORZERO-6/src/world/simulation-world.js';

import { lowerDeviceEventsToDriveInputs, serializeRiderStep } from './input-layers.mjs';

const REPO_ROOT = resolve(import.meta.dirname, '../..');
const FORZERO6_ROOT = resolve(REPO_ROOT, '../FORZERO-6');
const BASELINE_DIR = resolve(REPO_ROOT, 'baselines/hk-dam-r5');

export const TOLERANCES = Object.freeze({
  position: { limit: 1e-3, unit: 'm', basis: '0.1 cm spatial parity across 120 Hz integration' },
  speed: { limit: 1e-3, unit: 'm/s', basis: '1 mm/s forward speed parity' },
  lateralSpeed: { limit: 1e-3, unit: 'm/s', basis: '1 mm/s lateral slip speed parity' },
  heading: { limit: 1e-4, unit: 'rad', basis: '0.0057 deg yaw parity' },
  steering: { limit: 1e-3, unit: 'norm', basis: '0.1% steering axis parity' },
  throttle: { limit: 1e-3, unit: 'norm', basis: '0.1% throttle filter parity' },
  brake: { limit: 1e-3, unit: 'norm', basis: '0.1% brake filter parity' },
  stationaryBrake: { limit: 1e-3, unit: 's', basis: '1 ms stationary brake hold timer' },
  yawRate: { limit: 1e-3, unit: 'rad/s', basis: 'yaw rate parity' },
  lean: { limit: 1e-3, unit: 'rad', basis: 'lean angle parity' },
  slip: { limit: 1e-3, unit: 'norm', basis: 'slip ratio parity' },
  gripLoad: { limit: 1e-3, unit: 'norm', basis: 'grip load parity' },
  dynamicLoad: { limit: 1e-3, unit: 'norm', basis: 'dynamic load parity' },
  frontLoad: { limit: 1e-3, unit: 'norm', basis: 'front axle load parity' },
  rearLoad: { limit: 1e-3, unit: 'norm', basis: 'rear axle load parity' },
  frontSlip: { limit: 1e-3, unit: 'norm', basis: 'front slip parity' },
  rearSlip: { limit: 1e-3, unit: 'norm', basis: 'rear slip parity' },
  slideAngle: { limit: 1e-4, unit: 'rad', basis: 'slide angle parity' },
  frontMaterialGrip: { limit: 1e-3, unit: 'scale', basis: 'front material grip scale' },
  rearMaterialGrip: { limit: 1e-3, unit: 'scale', basis: 'rear material grip scale' },
  puddleDepth: { limit: 1e-3, unit: 'norm', basis: 'puddle depth parity' },
  crashTime: { limit: 1e-3, unit: 's', basis: 'crash recovery timer parity' },
  travel: { limit: 5e-3, unit: 'm', basis: '5 mm cumulative distance parity' },
  'terrainContact.pitch': { limit: 1e-3, unit: 'rad', basis: 'terrain pitch parity' },
  'terrainContact.verticalSpeed': { limit: 1e-3, unit: 'm/s', basis: 'vertical suspension speed parity' },
  'terrainContact.offset': { limit: 1e-3, unit: 'm', basis: 'chassis offset parity' },
  'terrainContact.frontGap': { limit: 1e-3, unit: 'm', basis: 'front wheel ground gap parity' },
  'terrainContact.rearGap': { limit: 1e-3, unit: 'm', basis: 'rear wheel ground gap parity' },
  'terrainContact.landing': { limit: 1e-3, unit: 'norm', basis: 'landing impulse parity' },
});

const EXACT_FIELDS = [
  'brakeHeldFromMotion',
  'surfaceKind',
  'paved',
  'wheelMaterials',
  'inPuddle',
  'hazard',
  'terrainContact.front',
  'terrainContact.rear',
  'terrainContact.groundedSupport',
  'terrainContact.overDeck',
  'terrainContact.centerSurface',
  'terrainContact.frontSurface',
  'terrainContact.rearSurface',
];

function getField(obj, path) {
  const parts = path.split('.');
  let cur = obj;
  for (const p of parts) {
    if (cur == null) return undefined;
    cur = cur[p];
  }
  return cur;
}

function wrapAngleDiff(a, b) {
  let d = a - b;
  while (d > Math.PI) d -= 2 * Math.PI;
  while (d < -Math.PI) d += 2 * Math.PI;
  return d;
}

/**
 * Step-by-step comparison returning null when identical within tolerance,
 * or the first divergent tick with input context and error magnitudes.
 * @param {Array<Record<string, any>>} candidate
 * @param {Array<Record<string, any>>} baseline
 * @param {Array<Record<string, any>> | null} [inputs]
 */
export function compareTraces(candidate, baseline, inputs = null) {
  const len = Math.min(candidate.length, baseline.length);
  for (let i = 0; i < len; i++) {
    const c = candidate[i];
    const b = baseline[i];
    const diffs = [];

    for (const field of EXACT_FIELDS) {
      const cv = getField(c, field);
      const bv = getField(b, field);
      if (JSON.stringify(cv) !== JSON.stringify(bv)) {
        diffs.push({
          field,
          expected: bv,
          actual: cv,
          error: 'discrete_mismatch',
          tolerance: 'exact match required',
        });
      }
    }

    for (const [field, spec] of Object.entries(TOLERANCES)) {
      const cv = getField(c, field);
      const bv = getField(b, field);
      if (field === 'position') {
        if (!Array.isArray(cv) || !Array.isArray(bv) || cv.length !== 3 || bv.length !== 3) {
          diffs.push({ field, expected: bv, actual: cv, error: 'shape_mismatch', tolerance: `${spec.limit} ${spec.unit}` });
          continue;
        }
        const dist = Math.hypot(cv[0] - bv[0], cv[1] - bv[1], cv[2] - bv[2]);
        if (!Number.isFinite(dist) || dist > spec.limit) {
          diffs.push({
            field,
            expected: bv,
            actual: cv,
            error: dist,
            tolerance: `${spec.limit} ${spec.unit} (${spec.basis})`,
          });
        }
      } else {
        const err = field === 'heading'
          ? Math.abs(wrapAngleDiff(cv, bv))
          : Math.abs(cv - bv);
        if (!Number.isFinite(err) || err > spec.limit) {
          diffs.push({
            field,
            expected: bv,
            actual: cv,
            error: err,
            tolerance: `${spec.limit} ${spec.unit} (${spec.basis})`,
          });
        }
      }
    }

    if (diffs.length > 0) {
      return {
        tick: i,
        tSec: b.t ?? i * PHYSICS_STEP,
        previousInput: i > 0 && inputs ? inputs[i - 1] : null,
        currentInput: inputs ? inputs[i] : null,
        diffs,
      };
    }
  }

  if (candidate.length !== baseline.length) {
    return {
      tick: len,
      tSec: len * PHYSICS_STEP,
      previousInput: len > 0 && inputs ? inputs[len - 1] : null,
      currentInput: null,
      diffs: [{
        field: 'length',
        expected: baseline.length,
        actual: candidate.length,
        error: Math.abs(candidate.length - baseline.length),
        tolerance: 'exact tick count match',
      }],
    };
  }
  return null;
}

async function readJsonl(filePath) {
  const raw = await readFile(filePath, 'utf8');
  return raw.trim().split(/\r?\n/).filter(Boolean).map(line => JSON.parse(line));
}

function valuesMatch(a, b) {
  if (a === b) return true;
  if (typeof a === 'number' && typeof b === 'number') {
    if (Number.isNaN(a) && Number.isNaN(b)) return true;
    return Math.abs(a - b) <= 1e-12;
  }
  if (Array.isArray(a) && Array.isArray(b)) {
    return a.length === b.length && a.every((v, idx) => valuesMatch(v, b[idx]));
  }
  if (a && b && typeof a === 'object' && typeof b === 'object') {
    if (b._eventRef && a.id === b.id && a.campus === b.campus) {
      return (a.mapRevision ?? null) === b.mapRevision;
    }
    const ka = Object.keys(a), kb = Object.keys(b);
    return ka.length === kb.length && ka.every(k => Object.hasOwn(b, k) && valuesMatch(a[k], b[k]));
  }
  return false;
}

/**
 * Pure recorded-query playback oracle: answers every world.query call solely from queries-*.jsonl
 * without touching any live FORZERO-6 map geometry.
 */
function createQueryPlaybackOracle(queryLogs, campus, mapRevision, methodNames) {
  const byTick = new Map(queryLogs.map(entry => [entry.tick, entry.calls]));
  /** @type {number | null} */
  let currentTick = null;
  let cursor = 0;

  function consume(fn, args) {
    assert.ok(currentTick !== null, 'Oracle tick not initialized');
    const calls = byTick.get(currentTick) ?? [];
    assert.ok(cursor < calls.length, `Unexpected extra world.query.${fn} call at tick ${currentTick}`);
    const expected = calls[cursor++];
    assert.equal(expected.fn, fn, `Query order mismatch at tick ${currentTick} call #${cursor - 1}`);
    assert.ok(
      valuesMatch(args, expected.args),
      `Query args mismatch at tick ${currentTick} (${fn}): got ${JSON.stringify(args)}, expected ${JSON.stringify(expected.args)}`
    );
    return Array.isArray(expected.ret) ? [...expected.ret] : expected.ret;
  }

  const query = {
    campus,
    mapRevision,
    available: true,
    hasSurfaceKinds: true,
  };
  for (const fn of methodNames) {
    query[fn] = (...args) => consume(fn, args);
  }

  return {
    query,
    setTick(tick) {
      if (currentTick !== null) {
        const prevCalls = byTick.get(currentTick) ?? [];
        assert.equal(cursor, prevCalls.length, `Unconsumed query calls at tick ${currentTick}: ${prevCalls.length - cursor} left`);
      }
      currentTick = tick;
      cursor = 0;
    },
    assertDone() {
      if (currentTick !== null) {
        const prevCalls = byTick.get(currentTick) ?? [];
        assert.equal(cursor, prevCalls.length, `Unconsumed query calls at final tick ${currentTick}`);
      }
    },
  };
}

async function verifyAllBaselines() {
  const manifest = JSON.parse(await readFile(join(BASELINE_DIR, 'manifest.json'), 'utf8'));

  // 1. Source file hashes
  for (const [rel, expectedHash] of Object.entries(manifest.provenance.fileHashes)) {
    const buf = await readFile(join(FORZERO6_ROOT, rel));
    const actualHash = createHash('sha256').update(buf).digest('hex');
    assert.equal(actualHash, expectedHash, `FORZERO-6 file hash drifted: ${rel}`);
  }
  console.log(`[OK] Verified ${Object.keys(manifest.provenance.fileHashes).length} FORZERO-6 source hashes`);

  // 2. Layer-A -> Layer-B deterministic lowering check
  for (const [evName, inName] of [
    ['device_events.json', 'drive_inputs.jsonl'],
    ['device_events-advanced.json', 'drive_inputs-advanced.jsonl'],
  ]) {
    const devLog = JSON.parse(await readFile(join(BASELINE_DIR, evName), 'utf8'));
    const recordedInputs = await readJsonl(join(BASELINE_DIR, inName));
    const relowered = lowerDeviceEventsToDriveInputs(devLog, devLog.totalTicks);
    assert.deepEqual(relowered, recordedInputs, `Layer-A lowering mismatch for ${evName}`);
  }
  console.log('[OK] Verified Layer-A -> Layer-B deterministic input lowering (standard + advanced)');

  // Prepare live FORZERO-6 world
  const campus = manifest.reference.campus;
  setActiveCampus(campus);
  buildRidingScene(campus);
  const event = coursesByCampus[campus].find(e => e.id === manifest.reference.courseId);
  assert.ok(event, 'Missing reference course in FORZERO-6');
  const world = captureSimulationWorld(campus, manifest.reference.mapRevision);

  const scenarios = [
    { name: 'standard-day', rideMode: 'standard', weather: 'day', inputsFile: 'drive_inputs.jsonl', traceFile: 'trace-standard-day.jsonl', queriesFile: 'queries-standard-day.jsonl' },
    { name: 'standard-rain', rideMode: 'standard', weather: 'rain', inputsFile: 'drive_inputs.jsonl', traceFile: 'trace-standard-rain.jsonl', queriesFile: 'queries-standard-rain.jsonl' },
    { name: 'advanced-day', rideMode: 'advanced', weather: 'day', inputsFile: 'drive_inputs-advanced.jsonl', traceFile: 'trace-advanced-day.jsonl', queriesFile: 'queries-advanced-day.jsonl' },
    { name: 'advanced-rain', rideMode: 'advanced', weather: 'rain', inputsFile: 'drive_inputs-advanced.jsonl', traceFile: 'trace-advanced-rain.jsonl', queriesFile: 'queries-advanced-rain.jsonl' },
  ];

  for (const sc of scenarios) {
    const inputs = await readJsonl(join(BASELINE_DIR, sc.inputsFile));
    const baselineTrace = await readJsonl(join(BASELINE_DIR, sc.traceFile));
    const queryLogs = await readJsonl(join(BASELINE_DIR, sc.queriesFile));
    const prefs = { rideMode: sc.rideMode, traffic: 'off', windSpeed: 0, collision: true };
    const env = createRideEnvironment({ campus, id: event.id }, prefs, null, null, { weather: sc.weather });

    // 3. Live FORZERO-6 self-replay
    const liveSim = createRideSimulation({ world, event, vehicle: 'bike', parts: {}, environment: env });
    const liveTrace = [];
    for (let i = 0; i < inputs.length; i++) {
      liveSim.step(inputs[i]);
      liveTrace.push(serializeRiderStep(i, liveSim.rider));
    }
    assert.deepEqual(liveTrace, baselineTrace, `Live FORZERO-6 self-replay diverged for ${sc.name}`);
    assert.equal(compareTraces(liveTrace, baselineTrace, inputs), null);

    // 4. Pure recorded-query playback oracle replay (no live map query!)
    const oracle = createQueryPlaybackOracle(queryLogs, campus, manifest.reference.mapRevision, manifest.queryCapabilities);
    const oracleWorld = Object.freeze({ query: oracle.query, actors: [] });
    oracle.setTick(-1);
    const oracleSim = createRideSimulation({ world: oracleWorld, event, vehicle: 'bike', parts: {}, environment: env });
    const oracleTrace = [];
    for (let i = 0; i < inputs.length; i++) {
      oracle.setTick(i);
      oracleSim.step(inputs[i]);
      oracleTrace.push(serializeRiderStep(i, oracleSim.rider));
    }
    oracle.assertDone();
    assert.deepEqual(oracleTrace, baselineTrace, `Oracle query-playback replay diverged for ${sc.name}`);
    console.log(`[OK] ${sc.name}: live replay (${inputs.length} ticks) & recorded-query oracle replay exact match`);
  }
}

async function runSelfTest() {
  const baseline = await readJsonl(join(BASELINE_DIR, 'trace-standard-day.jsonl'));
  const inputs = await readJsonl(join(BASELINE_DIR, 'drive_inputs.jsonl'));

  // Perturb numeric field at tick 512
  const perturbedNumeric = structuredClone(baseline);
  perturbedNumeric[512].speed += 0.015;
  const numericDiff = compareTraces(perturbedNumeric, baseline, inputs);
  assert.ok(numericDiff, 'Self-test failed to detect numeric perturbation');
  assert.equal(numericDiff.tick, 512, 'Self-test numeric tick mismatch');
  assert.ok(numericDiff.diffs.some(d => d.field === 'speed'), 'Self-test missed speed field');

  // Perturb discrete field at tick 1700
  const perturbedDiscrete = structuredClone(baseline);
  perturbedDiscrete[1700].surfaceKind = 'grass';
  const discreteDiff = compareTraces(perturbedDiscrete, baseline, inputs);
  assert.ok(discreteDiff, 'Self-test failed to detect discrete perturbation');
  assert.equal(discreteDiff.tick, 1700, 'Self-test discrete tick mismatch');
  assert.ok(discreteDiff.diffs.some(d => d.field === 'surfaceKind'), 'Self-test missed surfaceKind field');

  console.log('[OK] Self-test passed: first-divergence detector pinpointed tick 512 (speed) and tick 1700 (surfaceKind)');
}

async function main() {
  const args = process.argv.slice(2);
  const opt = name => args.find(a => a.startsWith('--' + name + '='))?.slice(name.length + 3);
  const comparePath = opt('compare');
  const baselinePath = opt('baseline') ?? join(BASELINE_DIR, 'trace-standard-day.jsonl');
  const inputsPath = opt('inputs') ?? join(BASELINE_DIR, 'drive_inputs.jsonl');

  if (comparePath) {
    const candidate = await readJsonl(resolve(comparePath));
    const baseline = await readJsonl(resolve(baselinePath));
    const inputs = await readJsonl(resolve(inputsPath)).catch(() => null);
    const diff = compareTraces(candidate, baseline, inputs);
    if (!diff) {
      console.log(`[OK] Candidate matches baseline within tolerance (${baseline.length} ticks)`);
      return;
    }
    console.error('[DIFF] First divergence detected:');
    console.error(JSON.stringify(diff, null, 2));
    process.exit(1);
  }

  await verifyAllBaselines();
  if (args.includes('--self-test')) {
    await runSelfTest();
  }
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
